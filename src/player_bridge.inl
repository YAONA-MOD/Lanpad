// Read only the public Now Playing controls of known Windows clients.
// Never fall back to a global media key: it can control another process.
using Access = Microsoft::WRL::ComPtr<IAccessible>;
struct Transport {
    Track track;
    Access toggle, next, previous;
    bool command(Action which) {
        auto target = which == Action::Toggle     ? toggle
                      : which == Action::Next     ? next
                      : which == Action::Previous ? previous
                                                  : Access{};
        VARIANT self{};
        self.vt = VT_I4;
        return target && target->accDoDefaultAction(self) == S_OK;
    }
};
static std::wstring trimField(std::wstring value) {
    auto n = value.find_first_not_of(L" \t\r\n");
    if (n == value.npos)
        return {};
    return value.substr(n, value.find_last_not_of(L" \t\r\n") - n + 1);
}
static std::wstring accessibleText(IAccessible *a, bool value = false) {
    VARIANT self{};
    self.vt = VT_I4;
    BSTR text = nullptr;
    auto hr = value ? a->get_accValue(self, &text) : a->get_accName(self, &text);
    std::wstring out;
    if (SUCCEEDED(hr) && text && SysStringLen(text) <= 300)
        out.assign(text, SysStringLen(text));
    SysFreeString(text);
    return trimField(out);
}
static double timeLabel(std::wstring text) {
    int m = 0, s = 0;
    wchar_t tail = 0;
    if (swscanf_s(text.c_str(), L"%d:%d%c", &m, &s, &tail, 1) == 2 && m >= 0 && m < 1440 && s >= 0 && s < 60)
        return m * 60. + s;
    return -1;
}
struct BarReader {
    Transport out;
    int budget = 96;
    LONG top = 0, limit = 0;
    bool found = false;
    std::vector<double> times;
    void visit(Access a, int depth) {
        if (!a || --budget < 0 || depth > 15)
            return;
        VARIANT self{}, role{};
        self.vt = VT_I4;
        long x = 0, y = 0, w = 0, h = 0;
        bool rect = SUCCEEDED(a->accLocation(&x, &y, &w, &h, self)) && w > 0 && h > 0;
        if (rect && (y + h < top || y > limit))
            return;
        a->get_accRole(self, &role);
        int type = role.vt == VT_I4 ? role.lVal : 0;
        VariantClear(&role);
        if (rect && y >= top &&
            ((type == ROLE_SYSTEM_PUSHBUTTON || type == ROLE_SYSTEM_GRAPHIC) ||
             type == ROLE_SYSTEM_STATICTEXT || type == ROLE_SYSTEM_LINK || type == ROLE_SYSTEM_SLIDER)) {
            auto name = accessibleText(a.Get());
            auto &t = out.track;
            if ((type == ROLE_SYSTEM_PUSHBUTTON || type == ROLE_SYSTEM_GRAPHIC)) {
                if (name == L"暂停" || name == L"播放" || name == L"Pause" || name == L"Play") {
                    found = true;
                    t.playing = name == L"暂停" || name == L"Pause";
                    out.toggle = a;
                } else if (name == L"上一曲" || name == L"上一首" || name == L"Previous")
                    out.previous = a;
                else if (name == L"下一曲" || name == L"下一首" || name == L"Next")
                    out.next = a;
            } else if (type == ROLE_SYSTEM_SLIDER && w > 320 && t.fraction < 0) {
                auto pct = accessibleText(a.Get(), true);
                wchar_t *last = nullptr;
                auto value = std::wcstod(pct.c_str(), &last);
                if (last != pct.c_str() && last && wcscmp(last, L"%") == 0 && value >= 0 && value <= 100)
                    t.fraction = value * .01;
            } else if (!name.empty()) {
                auto clockValue = timeLabel(name);
                if (clockValue >= 0)
                    times.push_back(clockValue);
                else if (type == ROLE_SYSTEM_STATICTEXT && t.title.empty())
                    t.title = name;
                else if (type == ROLE_SYSTEM_LINK && t.artist.empty())
                    t.artist = name;
            }
        }
        long count = 0;
        if (FAILED(a->get_accChildCount(&count)))
            return;
        for (long i = 1; i <= std::min(40L, count) && budget > 0; ++i) {
            VARIANT item{};
            item.vt = VT_I4;
            item.lVal = i;
            Microsoft::WRL::ComPtr<IDispatch> child;
            Access obj;
            if (SUCCEEDED(a->get_accChild(item, &child)) && child && SUCCEEDED(child.As(&obj)))
                visit(obj, depth + 1);
        }
    }
    bool read(HWND host, bool flutter) {
        HWND view = flutter ? GetWindow(host, GW_CHILD) : host;
        if (!view || IsHungAppWindow(host))
            return false;
        RECT rc{};
        if (!GetWindowRect(view, &rc) || rc.bottom <= rc.top)
            return false;
        top = rc.bottom - MulDiv(114, GetDpiForWindow(host), 96);
        limit = rc.bottom + 5;
        Access root;
        if (FAILED(AccessibleObjectFromWindow(view, DWORD(OBJID_CLIENT), IID_IAccessible,
                                              (void **)root.GetAddressOf())))
            return false;
        visit(root, 0);
        auto &t = out.track;
        if (!found || (!out.previous && !out.next))
            return false;
        t.toggle = !!out.toggle;
        t.previous = !!out.previous;
        t.next = !!out.next;
        if (times.size() == 2 && times[1] > 0 && times[0] <= times[1]) {
            t.position = times[0];
            t.duration = times[1];
            t.timed = true;
        }
        return true;
    }
};
static bool audioActive(DWORD pid) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                (void **)manager.GetAddressOf())) ||
        FAILED(manager->GetSessionEnumerator(&sessions)))
        return false;
    int count = 0;
    sessions->GetCount(&count);
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> base;
        ComPtr<IAudioSessionControl2> session;
        DWORD id = 0;
        AudioSessionState state{};
        if (SUCCEEDED(sessions->GetSession(i, &base)) && SUCCEEDED(base.As(&session)) &&
            session->GetProcessId(&id) == S_OK && id == pid && SUCCEEDED(base->GetState(&state)) &&
            state == AudioSessionStateActive)
            return true;
    }
    return false;
}
static std::wstring executable(HWND h, DWORD &pid) {
    GetWindowThreadProcessId(h, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return {};
    wchar_t path[2048]{};
    DWORD n = 2048;
    bool ok = QueryFullProcessImageNameW(process, 0, path, &n);
    CloseHandle(process);
    if (!ok)
        return {};
    auto base = PathFindFileNameW(path);
    CharLowerBuffW(base, DWORD(wcslen(base)));
    return base;
}
static std::vector<Transport> readPlayers() {
    struct Windows {
        std::vector<HWND> handles;
        static BOOL CALLBACK collect(HWND h, LPARAM user) {
            // Window class names change between Chromium, Qt and native clients.
            // Resolve only top-level candidate windows, then use an exact executable allowlist.
            RECT rc{};
            if (!GetWindow(h, GW_OWNER) && GetWindowRect(h, &rc) && rc.right - rc.left >= 240 &&
                rc.bottom - rc.top >= 55)
                reinterpret_cast<Windows *>(user)->handles.push_back(h);
            return TRUE;
        }
    } windows;
    EnumWindows(Windows::collect, LPARAM(&windows));
    std::set<DWORD> seen;
    std::vector<Transport> result;
    for (auto h : windows.handles) {
        DWORD pid = 0;
        auto file = executable(h, pid);
        if (file != L"bodian_pc.exe" && file != L"cloudmusic.exe" && file != L"qqmusic.exe" &&
            file != L"kugou.exe" && file != L"kwmusic.exe" && file != L"kuwo.exe" && file != L"sodamusic.exe" &&
            file != L"qishui.exe" && file != L"汽水音乐.exe")
            continue;
        if (!pid || seen.contains(pid))
            continue;
        bool bodian = file == L"bodian_pc.exe";
        BarReader reader;
        auto &t = reader.out.track;
        bool bar = reader.read(h, bodian);
        if (!bar) {
            if (bodian || !audioActive(pid))
                continue;
            t = {};
            wchar_t title[512]{};
            GetWindowTextW(h, title, 512);
            auto text = trimField(title);
            auto name = names[identify(file)];
            auto suffix = std::wstring(L" - ") + name;
            if (text.ends_with(suffix))
                text.resize(text.size() - suffix.size());
            if (text.starts_with(std::wstring(name) + L" - "))
                text.erase(0, wcslen(name) + 3);
            auto dash = text.find(L" - ");
            if (dash != text.npos) {
                t.title = trimField(text.substr(0, dash));
                t.artist = trimField(text.substr(dash + 3));
            }
            t.playing = true;
        }
        t.source = file;
        t.process = pid;
        t.available = t.bridge = true;
        t.captured = clock();
        seen.insert(pid);
        result.push_back(std::move(reader.out));
    }
    return result;
}
std::vector<Track> compatiblePlayers() {
    std::vector<Track> tracks;
    for (auto &p : readPlayers())
        tracks.push_back(p.track);
    return tracks;
}
