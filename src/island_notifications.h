#pragma once
#include <algorithm>
#include <utility>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <set>
#include <string>

namespace notices {
constexpr UINT PermissionResult = WM_APP + 198, Changed = WM_APP + 199;
enum class Access { Unavailable, Denied, Allowed };
void request(HWND owner, UINT_PTR token);
struct Batch {
    unsigned count = 0;
    std::wstring app;
    void add(const Batch &b) {
        if (!b.count)
            return;
        if (!count)
            app = b.app;
        else if (app != b.app)
            app.clear();
        count = std::min(100u, count + b.count);
    }
    std::wstring label() const {
        if (count > 1)
            return (count >= 100 ? std::wstring(L"99+") : std::to_wstring(count)) + L" 条新通知";
        if (app.empty() || app.size() > 18)
            return L"有新通知";
        return app + L" · 新通知";
    }
};
// No notification body, visual binding, launch argument, or sender is requested.
// Identity and creation time are sufficient for de-duplication.
struct Filter {
    using Key = std::pair<unsigned, int64_t>;
    std::set<Key> seen;
    int64_t after;
    explicit Filter(int64_t start) : after(start) {}
    bool accept(unsigned id, int64_t created, int64_t now) {
        if (created <= after || created > now + 10000000LL || now - created > 80000000LL)
            return false;
        return seen.emplace(id, created).second;
    }
    void expire(int64_t now) {
        std::erase_if(seen,
                      [now](auto &k) { return now - k.second > 80000000LL || k.second > now + 10000000LL; });
    }
    static bool eligible(const std::wstring &app, const std::wstring &aumid) {
        if (app.empty() || aumid.empty() || app.size() > 120 || app.find_first_of(L"\t\r\n\\/:") != app.npos)
            return false;
        auto both = app + L" " + aumid;
        CharLowerBuffW(both.data(), DWORD(both.size()));
        for (auto token : {L"wechat", L"weixin", L"微信", L"lanpad", L"windows.shell", L"windows.actioncenter"})
            if (both.find(token) != both.npos)
                return false;
        return true;
    }
};
struct Inbox {
    std::mutex lock;
    std::condition_variable wake;
    HWND sink = nullptr;
    std::set<unsigned> added;
    bool stop = false, posted = false;
    Batch pending;
    Access state = Access::Allowed;
    void send(const Batch &batch, Access access = Access::Allowed) {
        std::lock_guard guard(lock);
        if (stop || !sink)
            return;
        state = access;
        if (access != Access::Allowed)
            pending = {};
        else
            pending.add(batch);
        if (!posted)
            posted = !!PostMessageW(sink, Changed, 0, 0);
    }
    void close() {
        std::lock_guard guard(lock);
        sink = nullptr;
        stop = true;
        pending = {};
        wake.notify_one();
    }
    Batch take(Access &status) {
        std::lock_guard guard(lock);
        posted = false;
        status = state;
        return std::exchange(pending, {});
    }
};
std::shared_ptr<Inbox> listen(HWND window);
} // namespace notices
