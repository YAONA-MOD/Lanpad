// The WinRT session, album decoder and audio endpoint live on one MTA worker.
// Event callbacks carry only a weak mailbox. No COM call waits on the UI thread.
namespace playing {
using namespace winrt::Windows::Media::Control;
using Session = GlobalSystemMediaTransportControlsSession;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Playback = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
using namespace std::chrono_literals;

struct Mailbox {
    std::atomic<bool> notificationsMuted{false};
    std::mutex lock;
    std::condition_variable ready;
    HWND sink = nullptr;
    bool dirty = true, metadata = true, visible = false, meter = false, stop = false, pending = false;
    Snapshot last;
    bool changedDevice = false;
    void alert(UINT event, WPARAM value, LPARAM extra = 0) {
        std::lock_guard guard(lock);
        if (!stop && visible && sink)
            PostMessageW(sink, event, value, extra);
    }
    struct Command {
        Action op;
        uint64_t revision;
        double target;
    };
    std::deque<Command> commands;
    void signal(bool reload) {
        std::lock_guard guard(lock);
        dirty = true;
        metadata |= reload;
        ready.notify_one();
    }
    void send(const Snapshot &data) {
        std::lock_guard guard(lock);
        last = data;
        if (!stop && !pending && sink)
            pending = !!PostMessageW(sink, Changed, 0, 0);
    }
};

template <typename Job> auto result(Job async) {
    if (async.wait_for(2500ms) == winrt::Windows::Foundation::AsyncStatus::Started) {
        async.Cancel();
        throw E_ABORT;
    }
    return async.GetResults();
}

// Listen to system changes without opening a playback or microphone stream.
struct AudioEvents final
    : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                   IMMNotificationClient, IAudioEndpointVolumeCallback> {
    std::weak_ptr<Mailbox> inbox;
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA n) override {
        if (n)
            if (auto box = inbox.lock())
                box->alert(Volume, unsigned(n->fMasterVolume * 100 + .5f), n->bMuted);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eMultimedia)
            if (auto box = inbox.lock()) {
                std::lock_guard guard(box->lock);
                box->changedDevice = box->dirty = true;
                box->ready.notify_one();
            }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
struct Output {
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices;
    Microsoft::WRL::ComPtr<IAudioMeterInformation> meter;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume;
    Microsoft::WRL::ComPtr<AudioEvents> events;
    using Notifications = winrt::Windows::UI::Notifications::ToastNotificationManagerForUser;
    Notifications::NotificationModeChanged_revoker quiet;
    explicit Output(const std::shared_ptr<Mailbox> &mail) {
        events = Microsoft::WRL::Make<AudioEvents>();
        events->inbox = mail;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&devices))))
            devices->RegisterEndpointNotificationCallback(events.Get());
        try {
            using namespace winrt::Windows::UI::Notifications;
            auto api = ToastNotificationManager::GetDefault();
            if (api) {
                mail->notificationsMuted = api.NotificationMode() != ToastNotificationMode::Unrestricted;
                quiet = api.NotificationModeChanged(
                    winrt::auto_revoke, [weak = events->inbox](auto const &sender, auto const &) noexcept {
                        try {
                            if (auto b = weak.lock()) {
                                bool muted = sender.NotificationMode() != ToastNotificationMode::Unrestricted;
                                b->notificationsMuted = muted;
                                b->alert(Quiet, muted);
                            }
                        } catch (...) {
                        }
                    });
            }
        } catch (...) {
        }
    }
    void detach() {
        if (volume)
            volume->UnregisterControlChangeNotify(events.Get());
        volume.Reset();
        meter.Reset();
        id.clear();
    }
    ~Output() {
        detach();
        if (devices)
            devices->UnregisterEndpointNotificationCallback(events.Get());
    }
    std::wstring name, id;
    double checkAt = 0;
    void refresh(bool active, bool peaks, bool reset) {
        if (reset)
            checkAt = 0;
        if (!peaks)
            meter.Reset();
        if (!devices)
            return;
        if (!active) {
            detach();
            checkAt = 0;
            return;
        }
        if (clock() < checkAt)
            return;
        checkAt = clock() + 2.;

        Microsoft::WRL::ComPtr<IMMDevice> device;
        if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) {
            detach();
            name.clear();
            id.clear();
            return;
        }
        LPWSTR p = nullptr;
        if (FAILED(device->GetId(&p)))
            return;
        std::wstring key = p;
        CoTaskMemFree(p);
        if (key == id && volume) {
            if (peaks && !meter)
                device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_INPROC_SERVER, nullptr,
                                 reinterpret_cast<void **>(meter.GetAddressOf()));
            return;
        }
        detach();
        if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                       reinterpret_cast<void **>(volume.GetAddressOf()))))
            volume->RegisterControlChangeNotify(events.Get());
        name.clear();
        id = key;
        Microsoft::WRL::ComPtr<IPropertyStore> props;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props))) {
            PROPVARIANT v{};
            if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
                name = v.pwszVal;
            PropVariantClear(&v);
        }
        meter.Reset();
        if (peaks)
            device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_INPROC_SERVER, nullptr,
                             reinterpret_cast<void **>(meter.GetAddressOf()));
    }
    float peak() {
        float amount = 0;
        if (meter && FAILED(meter->GetPeakValue(&amount))) {
            meter.Reset();
            return 0;
        }
        return std::clamp(std::sqrt(std::max(amount, 0.f)) * 1.35f, 0.f, 1.f);
    }
};

static std::wstring field(winrt::hstring value) {
    std::wstring text(value.c_str(), std::min<size_t>(value.size(), 300));
    for (auto &ch : text)
        if (ch < 32)
            ch = L' ';
    return text;
}

static std::shared_ptr<preview::Image>
artwork(const GlobalSystemMediaTransportControlsSessionMediaProperties &p) {
    try {
        auto thumbnail = p.Thumbnail();
        if (!thumbnail)
            return {};
        auto stream = result(thumbnail.OpenReadAsync());
        if (!stream || !stream.Size() || stream.Size() > 12 * 1024 * 1024)
            return {};
        preview::Content decoded;
        preview::decode(decoded, stream, false, 288);
        if (!decoded.images.empty())
            return std::make_shared<preview::Image>(std::move(decoded.images.front()));
    } catch (...) {
    }
    return {};
}

static bool execute(const Session &session, const Track &track, const Mailbox::Command &cmd, double origin) {
    if (!session || !track.available || cmd.revision != track.revision)
        return false;
    using enum Action;
    switch (cmd.op) {
    case Previous:
        return track.previous && result(session.TrySkipPreviousAsync());
    case Next:
        return track.next && result(session.TrySkipNextAsync());
    case Toggle:
        if (!track.toggle)
            return false;
        if (session.GetPlaybackInfo().Controls().IsPlayPauseToggleEnabled())
            return result(session.TryTogglePlayPauseAsync());
        return track.playing ? result(session.TryPauseAsync()) : result(session.TryPlayAsync());
    case Seek:
        if (!track.seek || !std::isfinite(cmd.target))
            return false;
        return result(session.TryChangePlaybackPositionAsync(
            int64_t((origin + std::clamp(cmd.target, track.minSeek, track.maxSeek)) * 10000000.)));
    default:
        return false;
    }
}

static void listen(const std::shared_ptr<Mailbox> &box) {
    preview::Apartment apartment;
    auto notify = [weak = std::weak_ptr<Mailbox>(box)](bool reload) {
        return [weak, reload](auto const &, auto const &) noexcept {
            if (auto box = weak.lock())
                box->signal(reload);
        };
    };
    // A temporarily unavailable media session must not disable system volume events.
    Manager manager{nullptr};
    Manager::CurrentSessionChanged_revoker current;
    Manager::SessionsChanged_revoker sessions;
    Session session{nullptr};
    Session::MediaPropertiesChanged_revoker meta;
    Session::TimelinePropertiesChanged_revoker time;
    Session::PlaybackInfoChanged_revoker state;
    uint64_t serial = 0;
    double origin = 0, nextRead = 0;
    Output output(box);
    Snapshot snap;
    auto &track = snap.track;
    for (;;) {
        bool visible = false, meter = false, reload = false, changed = false, deviceChanged = false;
        std::deque<Mailbox::Command> commands;
        {
            std::unique_lock hold(box->lock);
            auto work = [&] { return box->stop || box->dirty || !box->commands.empty(); };
            if (box->visible && snap.unavailable)
                box->ready.wait_for(hold, 3000ms, work);
            else if (box->visible && track.playing)
                box->ready.wait_for(hold, box->meter ? 40ms : 1000ms, work);
            else
                box->ready.wait(hold, work);
            if (box->stop)
                return;
            visible = box->visible;
            meter = box->meter;
            reload = std::exchange(box->metadata, false);
            changed = std::exchange(box->dirty, false);
            deviceChanged = std::exchange(box->changedDevice, false);
            commands.swap(box->commands);
        }
        snap.failed = false;
        if (changed || !commands.empty() || snap.unavailable || clock() >= nextRead)
            try {
                nextRead = clock() + 3.;
                if (!manager) {
                    auto handle = result(Manager::RequestAsync());
                    if (!handle)
                        throw E_FAIL;
                    current = handle.CurrentSessionChanged(winrt::auto_revoke, notify(true));
                    sessions = handle.SessionsChanged(winrt::auto_revoke, notify(true));
                    manager = std::move(handle);
                }
                auto chosen = manager.GetCurrentSession();
                if (chosen != session) {
                    meta.revoke();
                    time.revoke();
                    state.revoke();
                    session = chosen;
                    track = {};
                    snap.levels = {};
                    origin = 0;
                    if (session) {
                        meta = session.MediaPropertiesChanged(winrt::auto_revoke, notify(true));
                        time = session.TimelinePropertiesChanged(winrt::auto_revoke, notify(false));
                        state = session.PlaybackInfoChanged(winrt::auto_revoke, notify(false));
                        reload = true;
                    }
                }
                if (session) {
                    if (reload || !track.revision) {
                        auto data = result(session.TryGetMediaPropertiesAsync());
                        if (!data)
                            throw E_PENDING;
                        auto title = field(data.Title()), artist = field(data.Artist());
                        if (artist.empty())
                            artist = field(data.AlbumArtist());
                        auto source = field(session.SourceAppUserModelId());
                        if (!track.revision || title != track.title || artist != track.artist ||
                            source != track.source) {
                            track = {};
                            track.revision = ++serial;
                            origin = 0;
                            track.title = title;
                            track.artist = artist;
                            track.source = source;
                            snap.levels = {};
                        }
                        track.art = artwork(data);
                    }
                    auto play = session.GetPlaybackInfo();
                    if (!play)
                        throw E_PENDING;
                    auto controls = play.Controls();
                    if (!controls)
                        throw E_PENDING;
                    auto status = play.PlaybackStatus();
                    track.playing = status == Playback::Playing;
                    track.available = status != Playback::Closed && status != Playback::Stopped &&
                                      (!track.title.empty() || track.playing);
                    track.toggle = controls.IsPlayPauseToggleEnabled() ||
                                   (track.playing ? controls.IsPauseEnabled() : controls.IsPlayEnabled());
                    track.previous = controls.IsPreviousEnabled();
                    track.next = controls.IsNextEnabled();
                    auto rate = play.PlaybackRate();
                    track.rate = rate && std::isfinite(rate.Value()) ? std::clamp(rate.Value(), 0., 8.) : 1.;
                    auto tl = session.GetTimelineProperties();
                    track.captured = clock();
                    track.seek = false;
                    if (tl) {
                        origin = Seconds(tl.StartTime()).count();
                        track.duration = std::max(0., Seconds(tl.EndTime()).count() - origin);
                        track.minSeek =
                            std::clamp(Seconds(tl.MinSeekTime()).count() - origin, 0., track.duration);
                        track.maxSeek =
                            std::clamp(Seconds(tl.MaxSeekTime()).count() - origin, 0., track.duration);
                        if (track.maxSeek == 0)
                            track.maxSeek = track.duration;
                        track.seek = controls.IsPlaybackPositionEnabled() && track.maxSeek > track.minSeek;
                        auto delta = Seconds(winrt::clock::now() - tl.LastUpdatedTime()).count();
                        track.position = std::max(0., Seconds(tl.Position()).count() - origin);
                        if (track.playing && delta > 0 && delta < 86400)
                            track.position += delta * track.rate;
                    }
                    for (auto &cmd : commands) {
                        if (!execute(session, track, cmd, origin))
                            snap.failed = true;
                        else if (cmd.op == Action::Seek) {
                            track.position = std::clamp(cmd.target, track.minSeek, track.maxSeek);
                            track.captured = clock();
                        }
                    }
                    if (!commands.empty())
                        box->signal(false);
                }
                snap.unavailable = false;
                changed = true;
            } catch (...) {
                if (!commands.empty())
                    snap.failed = true;
                else {
                    track = {};
                    snap.unavailable = true;
                }
                changed = true;
            }
        output.refresh(visible, meter && track.playing, deviceChanged);
        if (output.name != track.device) {
            track.device = output.name;
            changed = true;
        }
        if (visible && meter && track.playing) {
            auto levels = snap.levels;
            std::rotate(levels.begin(), levels.begin() + 1, levels.end());
            levels.back() = output.peak();
            if (levels != snap.levels) {
                snap.levels = levels;
                changed = true;
            }
        } else
            snap.levels = {};
        if (changed)
            box->send(snap);
    }
}
struct SystemController final : Controller {
    std::shared_ptr<Mailbox> box = std::make_shared<Mailbox>();
    std::thread worker;
    explicit SystemController(HWND sink) {
        box->sink = sink;
        worker = std::thread([mail = box] {
            try {
                listen(mail);
            } catch (...) {
                Snapshot s;
                s.unavailable = true;
                mail->send(s);
            }
        });
    }
    ~SystemController() override {
        {
            std::lock_guard guard(box->lock);
            box->stop = true;
            box->sink = nullptr;
        }
        box->ready.notify_one();
        worker.join();
    }
    bool notificationsMuted() const override { return box->notificationsMuted.load(); }
    Snapshot read() override {
        std::lock_guard guard(box->lock);
        box->pending = false;
        return box->last;
    }
    void command(Action op, uint64_t revision, double position) override {
        std::lock_guard guard(box->lock);
        if (box->commands.size() < 5)
            box->commands.push_back({op, revision, position});
        box->ready.notify_one();
    }
    void display(bool visible, bool meter) override {
        std::lock_guard guard(box->lock);
        if (visible == box->visible && meter == box->meter)
            return;
        box->visible = visible;
        box->meter = meter;
        box->dirty = true;
        box->ready.notify_one();
    }
};
std::unique_ptr<Controller> connect(HWND sink) {
    return std::make_unique<SystemController>(sink);
}
} // namespace playing
