int theme = 0;
wstring output;
HMONITOR activeScreen = nullptr;
vector<MONITORINFOEXW> screens;
UINT accent(int i = -1) const {
    if (i < 0 && opt[AutoPalette])
        return r.autoTint;
    static const UINT palette[] = {0x319dff, 0x9677ff, 0x17b8a4, 0xf78375};
    return palette[i < 0 ? theme : i];
}
UINT accentDark(int i = -1) const {
    if (i < 0 && opt[AutoPalette])
        return (glass::tone(r.autoTint) * .66f).pixel(1) & 0xffffff;
    static const UINT palette[] = {0x2469f4, 0x6751d7, 0x087b84, 0xca466d};
    return palette[i < 0 ? theme : i];
}
void detectScreens() {
    screens.clear();
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR mon, HDC, LPRECT, LPARAM data) -> BOOL {
            auto &list = *reinterpret_cast<vector<MONITORINFOEXW> *>(data);
            MONITORINFOEXW mi = {};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(mon, &mi))
                list.push_back(mi);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&screens));
    sort(screens.begin(), screens.end(),
         [](auto &a, auto &b) { return wstring_view(a.szDevice) < wstring_view(b.szDevice); });
}
int monitorIndex() const {
    for (int i = 0; i < int(screens.size()); i++)
        if (output == screens[i].szDevice)
            return i + 1;
    return 0;
}
HMONITOR chooseScreen(POINT pt) const {
    int idx = monitorIndex();
    if (idx) {
        auto rect = screens[idx - 1].rcMonitor;
        return MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST);
    }
    return MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
}
void cycleScreen() {
    if (screens.empty())
        detectScreens();
    int next = (monitorIndex() + 1) % (int(screens.size()) + 1);
    output = next ? screens[next - 1].szDevice : L"";
    if (!test && !atomicWrite(dataDir / L"display.txt", output.empty() ? L"auto" : output))
        notice(L"无法保存显示器设置");
    if (!test && visible && chooseScreen([] {
                                POINT pt = {};
                                GetCursorPos(&pt);
                                return pt;
                            }()) != activeScreen) {
        bool settingsOpen = ui.settings();
        closeChrome(true);
        show();
        if (settingsOpen)
            openSettings();
    }
    invalidateLayer();
}
void customize(int i) {
    if (theme == i)
        return;
    theme = i;
    generation++;
    if (iconMode == 5)
        r.icons.clear();
    r.theme = theme;
    r.wallpaper(style);
    prefs(true);
    animate(ui.selection[4], float(theme), .32f);
    invalidateLayer();
}
void displayControls() {
    float y = 635 + rise(6), a = rowAlpha(6);
    r.caption(L"主题色", 26, y, 87, 15, a, 550, 0xffffff, -1);
    static const wchar_t *names[] = {L"晴蓝", L"鸢尾", L"青竹", L"珊瑚"};
    r.caption(names[theme], 387, y, 65, 14, .8f * a, 450, 0xffffff, 1);
    for (int i = 0; i < 4; i++) {
        float x = 145 + 51.f * i;
        r.circle(x, y, 12.8f - downAmount(70 + i), a, 0, accent(i));
        r.circle(x, y - 1, 11.8f, a * .32f, 1);
        if (i == theme)
            mark(x, y, 11, a);
        focusRect(70 + i, centered(x, y, 37, 37), 18, a);
    }
    r.circle(145 + ui.selection[4].value(t) * 51, y, 16, a * .94f, 1.6f);
    y += 47;
    if (ui.hover == 74)
        r.roundBox(centered(223, y, 398, 39), 12, 0xffffff, a * .1f);
    r.symbol(0xe7f4, 37, y, 17, a);
    r.caption(L"显示器", 56, y, 120, 15, a, 500, 0xffffff, -1);
    int n = monitorIndex();
    auto label = !n ? (output.empty() ? L"跟随鼠标" : L"已断开 · 跟随鼠标") : L"显示器 " + to_wstring(n);
    r.caption(label, 380, y, 235, 14, a * .88f, 450, 0xffffff, 1);
    r.symbol(0xe895, 402, y, 14, a * .8f);
    focusRect(74, centered(223, y, 398, 40), 13, a);
    r.line(25, y + 24, 421, y + 24, .7f, .15f * a);
}
