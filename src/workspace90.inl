struct Placement90 {
    wstring app, device;
    RECT relative{};
    int ordinal = 0;
};
struct Desk90 {
    vector<Placement90> layout;
    Keys favorites;
    bool saved = false;
};
array<Desk90, 3> desks90;
int slot90 = 0, tries90 = 0;
vector<Placement90> pending90;

static RECT fromRelative90(RECT r, RECT work) {
    const int w = work.right - work.left, h = work.bottom - work.top;
    int width = clamp(MulDiv(r.right - r.left, w, 10000), min(180, w), w);
    int height = clamp(MulDiv(r.bottom - r.top, h, 10000), min(120, h), h);
    int x = work.left + clamp(MulDiv(r.left, w, 10000), 0, w - width);
    int y = work.top + clamp(MulDiv(r.top, h, 10000), 0, h - height);
    return {x, y, x + width, y + height};
}
static RECT toRelative90(RECT r, RECT work) {
    int w = max(1L, work.right - work.left), h = max(1L, work.bottom - work.top);
    return {MulDiv(r.left - work.left, 10000, w), MulDiv(r.top - work.top, 10000, h),
            MulDiv(r.right - work.left, 10000, w), MulDiv(r.bottom - work.top, 10000, h)};
}
bool usable90(const wstring &k) const {
    return cat.apps.contains(k) && !excluded(k);
}
bool saveDesks90() {
    wstring text;
    for (int i = 0; i < 3; i++) {
        auto &d = desks90[i];
        if (!d.saved)
            continue;
        auto key = to_wstring(i) + L"\t";
        text += key + L"S\n";
        for (auto &k : d.favorites)
            text += key + L"P\t" + k + L"\n";
        for (auto &v : d.layout) {
            auto &b = v.relative;
            text += key + L"W\t" + v.app + L"\t" + v.device + L"\t" + to_wstring(v.ordinal) + L"\t" +
                    to_wstring(b.left) + L"\t" + to_wstring(b.top) + L"\t" + to_wstring(b.right) + L"\t" +
                    to_wstring(b.bottom) + L"\n";
        }
    }
    return test || atomicWrite(dataDir / L"desks.tsv", text);
}
void readDesks90() {
    desks90 = {};
    for (auto &s : lines(dataDir / L"desks.tsv")) {
        auto v = split(s, L'\t');
        if (v.size() < 2 || v[0].size() != 1 || v[0][0] < '0' || v[0][0] > '2')
            continue;
        auto &d = desks90[v[0][0] - '0'];
        if (v[1] == L"S")
            d.saved = true;
        if (v.size() < 3 || !usable90(v[2]))
            continue;
        if (v[1] == L"P" && d.favorites.size() < 10)
            d.favorites.push_back(v[2]);
        if (v[1] == L"W" && v.size() == 9 && d.layout.size() < 16) {
            auto num = [&](int i) { return clamp(_wtoi(v[i].c_str()), -100000, 100000); };
            d.layout.push_back({v[2], v[3], {num(5), num(6), num(7), num(8)}, clamp(num(4), 0, 15)});
        }
    }
}
void snapshot90() {
    if (test)
        return;
    updateRunning(true);
    Desk90 d;
    d.saved = true;
    d.favorites = pins;
    set<HWND> seen;
    for (auto &[key, refs] : windows) {
        int n = 0;
        for (auto ref : refs) {
            if (!alive(ref) || !seen.insert(ref.h).second || d.layout.size() >= 16)
                continue;
            MONITORINFOEXW m = {sizeof(m)};
            RECT pos{};
            if (!GetMonitorInfoW(MonitorFromWindow(ref.h, MONITOR_DEFAULTTONEAREST), &m) ||
                !GetWindowRect(ref.h, &pos))
                continue;
            if (IsIconic(ref.h)) {
                WINDOWPLACEMENT wp = {sizeof(wp)};
                if (!GetWindowPlacement(ref.h, &wp))
                    continue;
                pos = wp.rcNormalPosition;
                OffsetRect(&pos, m.rcWork.left - m.rcMonitor.left, m.rcWork.top - m.rcMonitor.top);
            }
            d.layout.push_back({key, m.szDevice, toRelative90(pos, m.rcWork), n++});
        }
    }
    if (desks90[slot90].saved && !confirm90(L"覆盖这一组的窗口布局和 Dock 收藏？"))
        return;
    desks90[slot90] = move(d);
    notice(saveDesks90() ? L"已保存当前工作区" : L"保存失败");
}
static void place90(HWND h, RECT b) {
    if (IsIconic(h) || IsZoomed(h))
        ShowWindowAsync(h, SW_RESTORE);
    SetWindowPos(h, nullptr, b.left, b.top, b.right - b.left, b.bottom - b.top,
                 SWP_ASYNCWINDOWPOS | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}
void restore90() {
    updateRunning(true);
    erase_if(pending90, [&](auto &v) {
        if (!windows.contains(v.app) || screens.empty())
            return false;
        auto &list = windows.at(v.app);
        if (v.ordinal >= int(list.size()) || !alive(list[v.ordinal]))
            return false;
        auto work = screens.front().rcWork;
        for (auto &s : screens)
            if (v.device == s.szDevice)
                work = s.rcWork;
        place90(list[v.ordinal].h, fromRelative90(v.relative, work));
        return true;
    });
    if (pending90.empty() || --tries90 <= 0) {
        pending90.clear();
        KillTimer(win, 101);
    }
}
void resume90() {
    auto &d = desks90[slot90];
    if (test || !d.saved) {
        notice(L"请先保存工作区");
        return;
    }
    auto tasks = flowTargets(slot90);
    updateRunning(true);
    set<wstring> seen;
    wstring list = L"恢复窗口和 Dock 收藏，同时打开同组工作流中的项目。可能启动以下应用或文件\n";
    for (auto &v : d.layout)
        if (usable90(v.app) && !windows.contains(v.app) && seen.insert(v.app).second)
            tasks.push_back(cat.apps.at(v.app).shell());
    for (auto &p : tasks)
        list += L"\n" + p;
    if (!confirm90(list))
        return;
    pins = d.favorites;
    erase_if(pins, [&](auto &k) { return !usable90(k); });
    saveShared();
    rebuildDock();
    pending90 = d.layout;
    tries90 = 12;
    hide();
    seen.clear();
    for (auto &p : tasks)
        if (seen.insert(p).second)
            ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    SetTimer(win, 101, 500, nullptr);
}
void window90(int op) {
    if (test || screens.empty())
        return;
    HWND h = previousFront;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid || !alive({h, pid}) || !(GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME)) {
        notice(L"唤醒前请先选中可调整大小的窗口");
        return;
    }
    MONITORINFO m = {sizeof(m)};
    RECT pos{};
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m) || !GetWindowRect(h, &pos))
        return;
    RECT box = m.rcWork;
    if (op == 3) {
        if (screens.size() < 2) {
            notice(L"目前只有一块屏幕");
            return;
        }
        size_t i = 0;
        for (size_t j = 0; j < screens.size(); j++)
            if (EqualRect(&screens[j].rcMonitor, &m.rcMonitor))
                i = j;
        box = fromRelative90(toRelative90(pos, box), screens[(i + 1) % screens.size()].rcWork);
    } else if (op == 2)
        box = fromRelative90({1000, 800, 9000, 9200}, box);
    else if (op == 0)
        box.right = (box.left + box.right) / 2;
    else
        box.left = (box.left + box.right) / 2;
    hide();
    place90(h, box);
}
void browsers90() {
    if (test)
        return;
    updateRunning(true);
    map<HWND, WindowRef> close;
    wstring names;
    for (auto &[k, refs] : windows) {
        if (!executables.contains(k))
            continue;
        auto name = lower(fs::path(executables.at(k)).filename().wstring());
        static const set<wstring> browsers = {L"chrome.exe", L"msedge.exe", L"firefox.exe",
                                              L"brave.exe",  L"opera.exe",  L"vivaldi.exe"};
        if (!browsers.contains(name))
            continue;
        for (auto ref : refs)
            if (alive(ref) && close.emplace(ref.h, ref).second)
                names += L"\n" + cat.name(k);
    }
    if (close.empty()) {
        notice(L"没有可关闭的浏览器窗口");
        return;
    }
    if (confirm90(L"向这些浏览器窗口发送关闭请求？请先保存未提交的内容。" + names))
        for (auto &[h, v] : close)
            if (alive(v))
                PostMessageW(h, WM_CLOSE, 0, 0);
}
