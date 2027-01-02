// A normal, unowned bottom window. Never reparent Explorer windows or change
// the system icon-visibility flag. Destroying our HWND uncovers the desktop.
struct DesktopOptions {
    bool enabled = false, independent = false, single = false, doubleBlank = true;
    bool search = true, dots = true;
    int files = 0, size = 1, blur = 0;
    wstring display;
    set<wstring> omitted;
    void load() {
        *this = {};
        for (auto &s : lines(dataDir / L"desktop.tsv")) {
            auto v = split(s, L'\t');
            if (v.size() == 2 && v[0] == L"hide")
                omitted.insert(v[1]);
            if (v.size() == 2 && v[0] == L"screen")
                display = v[1];
            if (v.size() != 10 || v[0] != L"v1")
                continue;
            enabled = v[1] == L"1";
            independent = v[2] == L"1";
            single = v[3] == L"1";
            doubleBlank = v[4] == L"1";
            search = v[5] == L"1";
            dots = v[6] == L"1";
            files = clamp(_wtoi(v[7].c_str()), 0, 2);
            size = clamp(_wtoi(v[8].c_str()), 0, 2);
            blur = clamp(_wtoi(v[9].c_str()), 0, 2);
        }
    }
    bool save() const {
        wstring s = L"v1";
        for (int i : array<int, 9>{enabled, independent, single, doubleBlank, search, dots, files, size, blur})
            s += L"\t" + to_wstring(i);
        s += L"\nscreen\t" + display + L"\n";
        for (auto &k : omitted)
            s += L"hide\t" + k + L"\n";
        return atomicWrite(dataDir / L"desktop.tsv", s);
    }
} deskOpt;
struct DesktopState {
    HWND hwnd = nullptr;
    HWINEVENTHOOK hook = nullptr;
    ULONG subscription = 0;
    unique_ptr<Renderer> canvas;
    Catalog layout;
    wstring profileId, folder, originKey, anchorKey;
    Keys files, items, watchedPaths;
    int page = 0, parentPage = 0, hot = -1;
    unsigned revision = 0, frames = 0;
    ULONGLONG lastFailure = 0;
    bool paused = false, clean = false, placing = false, pressed = false, dragging = false, extend = false;
    bool fileAgain = false, dirty = false;
    set<wstring> selected, prior;
    vector<set<wstring>> undo;
    P start{}, cursor{};
    future<Keys> worker;
    RECT area{};
    HMONITOR monitor = nullptr;
} desk;
inline static HWND desktopTarget = nullptr;
static constexpr UINT DeskFiles = WM_APP + 144, DeskSync = WM_APP + 145, DeskReset = WM_APP + 146;
static constexpr const wchar_t *desktopFilesKey = L"\x1e"
                                                  L"desktop";
static constexpr const wchar_t *deskOrder = L"desktop-order.tsv";
static Keys desktopDirs() {
    Keys paths;
    for (auto id : {&FOLDERID_Desktop, &FOLDERID_PublicDesktop}) {
        PWSTR s = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(*id, KF_FLAG_DONT_VERIFY, nullptr, &s))) {
            if (s && *s && !PathIsUNCW(s))
                paths.push_back(s);
            CoTaskMemFree(s);
        }
    }
    return paths;
}
static Keys desktopEntries(const Keys &paths) {
    Keys items;
    for (auto &base : paths) {
        WIN32_FIND_DATAW e{};
        HANDLE h =
            FindFirstFileExW((base + L"\\*").c_str(), FindExInfoBasic, &e, FindExSearchNameMatch, nullptr, 0);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if ((e.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) ||
                !wcscmp(e.cFileName, L".") || !wcscmp(e.cFileName, L".."))
                continue;
            items.push_back(wstring(1, (e.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 29 : 30) + base +
                            L"\\" + e.cFileName);
        } while (FindNextFileW(h, &e));
        FindClose(h);
    }
    sort(items.begin(), items.end(), [](auto &a, auto &b) {
        int n = StrCmpLogicalW(PathFindFileNameW(a.c_str()), PathFindFileNameW(b.c_str()));
        return n ? n < 0 : a < b;
    });
    return items;
}
static bool deskFile(const wstring &k) {
    return !k.empty() && (k.front() == 29 || k.front() == 30) && k != desktopFilesKey;
}
void deskReadFiles() {
    if (!desk.hwnd || deskOpt.files == 2 || desk.watchedPaths.empty())
        return;
    if (desk.worker.valid()) {
        desk.fileAgain = true;
        SetTimer(desk.hwnd, 2, 50, nullptr);
        return;
    }
    desk.worker = async(launch::async, desktopEntries, desk.watchedPaths);
    SetTimer(desk.hwnd, 2, 50, nullptr);
}
void deskWatch(Keys paths = {}) {
    if (desk.subscription)
        SHChangeNotifyDeregister(exchange(desk.subscription, 0));
    desk.files.clear();
    desk.watchedPaths.clear();
    if (deskOpt.files == 2 || !desk.hwnd || (test && paths.empty()))
        return;
    desk.watchedPaths = paths.empty() ? desktopDirs() : move(paths);
    vector<SHChangeNotifyEntry> entries;
    for (auto &s : desk.watchedPaths)
        if (auto pidl = ILCreateFromPathW(s.c_str()))
            entries.push_back({pidl, FALSE});
    if (!entries.empty())
        desk.subscription =
            SHChangeNotifyRegister(desk.hwnd, SHCNRF_ShellLevel | SHCNRF_InterruptLevel,
                                   SHCNE_CREATE | SHCNE_DELETE | SHCNE_RENAMEITEM | SHCNE_RENAMEFOLDER |
                                       SHCNE_MKDIR | SHCNE_RMDIR | SHCNE_UPDATEDIR,
                                   DeskFiles, int(entries.size()), entries.data());
    for (auto &e : entries)
        ILFree(const_cast<LPITEMIDLIST>(e.pidl));
    deskReadFiles();
}
void deskInvalidate() {
    if (desk.hwnd)
        InvalidateRect(desk.hwnd, nullptr, FALSE);
}
void deskChanged() {
    if (desk.hwnd && !desk.dirty) {
        desk.dirty = true;
        PostMessageW(desk.hwnd, DeskSync, 0, 0);
    }
}
bool desktopVisibleKey(const wstring &k) const {
    return cat.apps.contains(k) && !excluded(k) && !deskOpt.omitted.contains(k);
}
void deskLoadLayout() {
    auto &c = desk.layout;
    bool live = desk.profileId == profile;
    auto f = deskOpt.independent ? wstring(deskOrder) : desk.profileId + L"order.tsv";
    if (deskOpt.independent || !live) {
        error_code ec;
        if (!deskOpt.independent && !fs::is_regular_file(dataDir / f, ec))
            f = L"order.tsv";
        if (fs::is_regular_file(dataDir / f, ec)) {
            Catalog from;
            from.load(f);
            c.root = move(from.root);
            c.groups = move(from.groups);
            set<wstring> used(c.root.begin(), c.root.end());
            for (auto &[id, g] : c.groups)
                used.insert(g.items.begin(), g.items.end());
            for (auto &[k, app] : cat.apps)
                if (!used.contains(k))
                    c.root.push_back(k);
            return;
        }
    }
    c.root = cat.root;
    c.groups = cat.groups;
}
void deskView(bool resetSelection = false) {
    auto &c = desk.layout;
    auto &v = desk.items;
    v.clear();
    if (desk.folder == desktopFilesKey && deskOpt.files != 0)
        desk.folder.clear();
    if (!desk.folder.empty() && desk.folder != desktopFilesKey && !c.groups.contains(desk.folder))
        desk.folder.clear();
    if (desk.folder == desktopFilesKey)
        v = desk.files;
    else if (!desk.folder.empty()) {
        for (auto &k : c.groups.at(desk.folder).items)
            if (desktopVisibleKey(k))
                v.push_back(k);
        if (v.empty()) {
            desk.folder.clear();
            desk.page = desk.parentPage;
        }
    }
    if (desk.folder.empty()) {
        if (deskOpt.files == 0)
            v.push_back(desktopFilesKey);
        for (auto &k : c.root) {
            if (auto it = c.groups.find(k); it != c.groups.end()) {
                if (any_of(it->second.items.begin(), it->second.items.end(),
                           [&](auto &i) { return desktopVisibleKey(i); }))
                    v.push_back(k);
            } else if (desktopVisibleKey(k))
                v.push_back(k);
        }
        if (deskOpt.files == 1)
            v.insert(v.end(), desk.files.begin(), desk.files.end());
    }
    desk.hot = -1;
    if (resetSelection) {
        desk.selected.clear();
        desk.anchorKey.clear();
    } else if (desk.selected.size() > 8) {
        set<wstring> retained;
        for (auto &k : v)
            if (desk.selected.contains(k))
                retained.insert(k);
        desk.selected.swap(retained);
    } else
        erase_if(desk.selected, [&](auto &k) { return find(v.begin(), v.end(), k) == v.end(); });
    if (desk.canvas)
        desk.page = clamp(desk.page, 0, deskPages() - 1);
    deskInvalidate();
}
void desktopSync() {
    desk.dirty = false;
    if (!desk.canvas)
        return;
    if (desk.revision != generation || desk.canvas->iconStyle != iconMode ||
        desk.canvas->radiusPC != opt[Roundness]) {
        desk.canvas->icons.clear();
        desk.canvas->atlas.clear();
        desk.revision = generation;
    }
    deskLoadLayout();
    deskView();
}
void deskPlace() {
    if (!desk.hwnd || desk.placing)
        return;
    desk.placing = true;
    // Keep regular windows, including widgets, ahead of the desktop surface.
    if (IsIconic(desk.hwnd))
        ShowWindow(desk.hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(desk.hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    desk.placing = false;
}
static void CALLBACK desktopForeground(HWINEVENTHOOK, DWORD, HWND fg, LONG, LONG, DWORD, DWORD) {
    if (!desktopTarget || !fg)
        return;
    wchar_t cls[64]{};
    GetClassNameW(fg, cls, 64);
    if (fg == GetShellWindow() || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Progman") ||
        IsIconic(desktopTarget))
        PostMessageW(desktopTarget, WM_APP + 147, 0, 0);
}
void desktopClose() {
    desktopTarget = nullptr;
    if (desk.hook)
        UnhookWinEvent(exchange(desk.hook, nullptr));
    if (desk.subscription)
        SHChangeNotifyDeregister(exchange(desk.subscription, 0));
    desk.canvas.reset();
    if (desk.hwnd)
        DestroyWindow(exchange(desk.hwnd, nullptr));
    desk.pressed = desk.dragging = desk.dirty = desk.clean = false;
    desk.files.clear();
    desk.items.clear();
    desk.watchedPaths.clear();
    desk.selected.clear();
    desk.folder.clear();
    desk.originKey.clear();
    desk.layout = {};
    desk.page = 0;
    desk.hot = -1;
    desk.anchorKey.clear();
    desk.prior.clear();
}
static LRESULT CALLBACK desktopProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto *self = reinterpret_cast<Pad *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<Pad *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self && self->desk.hwnd == h) {
        try {
            return self->desktopMessage(h, msg, w, l);
        } catch (...) {
            ValidateRect(h, nullptr);
            PostMessageW(self->win, DeskReset, 1, 0);
            return 0;
        }
    }
    return DefWindowProcW(h, msg, w, l);
}
bool desktopStart() {
    desktopClose();
    if (!deskOpt.enabled || desk.paused || test)
        return true;
    try {
        detectScreens();
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
        for (auto &s : screens)
            if (deskOpt.display == s.szDevice)
                mon = MonitorFromRect(&s.rcMonitor, MONITOR_DEFAULTTOPRIMARY);
        if (!GetMonitorInfoW(mon, &mi))
            throw E_FAIL;
        desk.monitor = mon;
        desk.profileId = screenId(mi);
        desk.area = mi.rcWork;
        auto a = mi.rcWork;
        int width = a.right - a.left, height = a.bottom - a.top;
        if (width <= 0 || height <= 0)
            throw E_FAIL;
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"Lanpad.Native.Desktop.10";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = desktopProc;
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw E_FAIL;
        desk.hwnd =
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"岚 · 桌面",
                            WS_POPUP, a.left, a.top, width, height, nullptr, nullptr, wc.hInstance, this);
        if (!desk.hwnd)
            throw E_FAIL;
        desk.canvas = make_unique<Renderer>();
        auto &d = *desk.canvas;
        // Share the launcher's D3D device where possible, but keep separate
        // swap chains, targets, and D2D contexts for independent invalidation.
        auto saved = r.gpu ? LensPass::Programs{r.liquid.vs, r.liquid.ps, r.software} : programs;
        d.init(desk.hwnd, width, height, false, mon, r.gpu ? r.gpu.Get() : parked.Get(), &saved);
        d.theme = theme;
        d.wallpaper(4 + deskOpt.blur);
        desktopSync();
        deskWatch();
        deskView(true);
        paintDesktop();
        desktopTarget = desk.hwnd;
        desk.hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                    desktopForeground, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        deskPlace();
        if (!IsWindowVisible(desk.hwnd))
            throw E_FAIL;
        return true;
    } catch (...) {
        desktopClose();
        desk.paused = true;
        notice(L"桌面初始化失败，已保留 Windows 桌面");
        return false;
    }
}
void deskPause() {
    desk.paused = !desk.paused;
    desktopStart();
}
#include "desktop_paint.inl"
#include "desktop_input.inl"
#include "desktop_options.inl"
