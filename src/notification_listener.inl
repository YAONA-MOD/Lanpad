namespace notices {
using namespace winrt::Windows::UI::Notifications;
using namespace winrt::Windows::UI::Notifications::Management;
using namespace std::chrono_literals;
using Status = UserNotificationListenerAccessStatus;

// The only caller is the explicit settings toggle on the UI thread.
void request(HWND owner, UINT_PTR token) {
    auto reply = [owner, token](Access status) {
        PostMessageW(owner, PermissionResult, token, LPARAM(status));
    };
    try {
        auto listener = UserNotificationListener::Current();
        if (!listener) {
            reply(Access::Unavailable);
            return;
        }
        if (listener.GetAccessStatus() == Status::Allowed) {
            reply(Access::Allowed);
            return;
        }
        auto job = listener.RequestAccessAsync();
        job.Completed([reply](auto const &result, auto) noexcept {
            try {
                reply(result.GetResults() == Status::Allowed ? Access::Allowed : Access::Denied);
            } catch (...) {
                reply(Access::Unavailable);
            }
        });
    } catch (...) {
        reply(Access::Unavailable);
    }
}
static int64_t stamp() {
    return winrt::clock::now().time_since_epoch().count();
}
static void run(const std::shared_ptr<Inbox> &box) {
    preview::Apartment apartment;
    auto listener = UserNotificationListener::Current();
    if (!listener || listener.GetAccessStatus() != Status::Allowed) {
        box->send({}, Access::Denied);
        return;
    }
    // Unpackaged Win32 processes may receive E_NOTFOUND on subscription even
    // when the user has granted access. Poll only as a fallback in that case.
    Filter filter(stamp());
    UserNotificationListener::NotificationChanged_revoker subscription;
    bool subscribed = false;
    try {
        subscription = listener.NotificationChanged(
            winrt::auto_revoke, [weak = std::weak_ptr<Inbox>(box)](auto const &, auto const &change) noexcept {
                try {
                    if (change.ChangeKind() != UserNotificationChangedKind::Added)
                        return;
                    if (auto box = weak.lock()) {
                        std::lock_guard guard(box->lock);
                        if (box->stop || box->added.size() >= 256)
                            return;
                        box->added.insert(change.UserNotificationId());
                        box->wake.notify_one();
                    }
                } catch (...) {
                }
            });
        subscribed = true;
    } catch (...) {
    }
    int failures = 0;
    for (;;) {
        std::set<unsigned> added;
        {
            std::unique_lock lock(box->lock);
            bool signaled = box->wake.wait_for(lock, subscribed ? 6s : 2s,
                                               [&] { return box->stop || !box->added.empty(); });
            if (box->stop)
                return;
            if (signaled)
                box->wake.wait_for(lock, 220ms, [&] { return box->stop; });
            if (box->stop)
                return;
            added.swap(box->added);
        }
        try {
            if (listener.GetAccessStatus() != Status::Allowed) {
                box->send({}, Access::Denied);
                return;
            }
            if (subscribed && added.empty())
                continue;
            auto now = stamp();
            filter.expire(now);
            Batch batch;
            auto collect = [&](const auto &item) {
                if (!item || !filter.accept(item.Id(), item.CreationTime().time_since_epoch().count(), now))
                    return;
                auto info = item.AppInfo();
                if (!info)
                    return;
                auto display = info.DisplayInfo();
                if (!display)
                    return;
                std::wstring app = display.DisplayName().c_str(), id = info.AppUserModelId().c_str();
                if (Filter::eligible(app, id))
                    batch.add({1, app});
            };
            if (subscribed) {
                for (auto id : added)
                    try {
                        collect(listener.GetNotification(id));
                    } catch (...) {
                    }
            } else {
                auto list = playing::result(listener.GetNotificationsAsync(NotificationKinds::Toast));
                if (!list)
                    throw E_PENDING;
                now = stamp();
                for (auto const &item : list)
                    try {
                        collect(item);
                    } catch (...) {
                    }
            }
            if (batch.count)
                box->send(batch);
            failures = 0;
        } catch (...) {
            if (++failures >= 3)
                throw;
        }
    }
}
std::shared_ptr<Inbox> listen(HWND window) {
    auto result = std::make_shared<Inbox>();
    result->sink = window;
    try {
        std::thread([box = result] {
            try {
                run(box);
            } catch (...) {
                box->send({}, Access::Unavailable);
            }
        }).detach();
    } catch (...) {
        result->send({}, Access::Unavailable);
    }
    return result;
}
} // namespace notices
