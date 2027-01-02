wake::Options wakeOptions;
wake::Touchpad touchpad;
wake::Corners edgeWake;
int editingWake = 0;
wake::Action wakePreview{};
bool hasPad = false, cornerTimer = false;
POINT wakePoint{LONG_MIN, LONG_MIN};
HMONITOR cornerMonitor = nullptr;
RECT activeEdges{};
double lastWakeGesture = -10;
static constexpr UINT_PTR cornerId = 172;
static constexpr const wchar_t *wakeNames[] = {L"三指轻点",   L"四指轻点", L"四指捏合", L"双指向上滑",
                                               L"双指向下滑", L"按住下拉", L"向下滚动", L"左上角",
                                               L"右上角",     L"左下角",   L"右下角"};
static int wakePage(int slot) {
    return slot < wake::Pull ? 42 : slot < wake::TL ? 43 : 44;
}
void resetEdges() {
    edgeWake = {};
    wakePoint = {LONG_MIN, LONG_MIN};
    cornerMonitor = nullptr;
}
void configureWake() {
    resetEdges();
    if (island)
        island->wakeOptions = wakeOptions;
    if (test)
        return;
    if (!touchpad.enable(win, wakeOptions.touch(), wakeOptions.any(0, wake::Up)))
        notice(L"触控板注册失败，可使用 Windows 高级手势");
    touchpad.recognition = {};
    if (cornerTimer)
        KillTimer(win, cornerId);
    cornerTimer = wakeOptions.corners() && SetTimer(win, cornerId, 100, nullptr) != 0;
    if (!cornerTimer && wakeOptions.corners())
        notice(L"屏幕触发角暂时不可用");
}
void loadWake() {
    auto config = lines(dataDir / L"gestures.txt");
    wakeOptions = config.empty() ? wake::Options{} : wake::Options::decode(config.front());
    configureWake();
}
void changeWake(wake::Options next) {
    if (!test && !atomicWrite(dataDir / L"gestures.txt", next.encode())) {
        notice(L"保存失败，保留原有手势");
        return;
    }
    wakeOptions = next;
    configureWake();
}
void wakeSetting(int id) {
    auto next = wakeOptions;
    if (id >= 940 && id <= 942) {
        if (!ui.settings()) {
            if (quick && !test)
                show();
            openSettings();
        }
        setHub(42 + id - 940);
        return;
    }
    if (id >= 950 && id < 950 + wake::Slots) {
        editingWake = id - 950;
        setHub(45);
        return;
    }
    if (id >= 970 && id < 970 + wake::Options::choices(editingWake)) {
        next.values[editingWake] = wake::Action(id - 970);
        changeWake(next);
        setHub(wakePage(editingWake));
        return;
    }
    if (id == 946) {
        if (!test && INT_PTR(ShellExecuteW(win, L"open", L"ms-settings:devices-touchpad", nullptr, nullptr,
                                           SW_SHOWNORMAL)) <= 32)
            notice(L"无法打开 Windows 触控板设置");
        return;
    }
    if (id == 947) {
        next.delay = (next.delay + 1) % 4;
        changeWake(next);
    }
    if (id == 948) {
        next.sensitivity = (next.sensitivity + 1) % 3;
        changeWake(next);
    }
    if (id == 949) {
        changeWake({});
        if (wakeOptions == wake::Options{})
            notice(L"已重置唤醒手势，键盘快捷键保持不变");
    }
}
bool gestureGrid() const {
    return visible && opening.to && !quick && !ui.active() && !menu && !captured && !moving && !swiping &&
           !arranging && !inFolder() && !searching() && !actionOpen.to && !finger && !boxing &&
           previewPath.empty() && photoPath.empty() && dockDown.empty();
}
bool busyWake() const {
    return captured || moving || swiping || arranging || menu || ui.active() || !dockDown.empty() || finger ||
           boxing || actionOpen.to || !photoPath.empty() || !previewPath.empty() ||
           (island && (island->dialog || island->shelfDragging));
}
static bool heldWake() {
    for (int k : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2, VK_CONTROL, VK_MENU, VK_SHIFT,
                  VK_LWIN, VK_RWIN})
        if (GetAsyncKeyState(k) & 0x8000)
            return true;
    return false;
}
void triggerWake(wake::Action action, HMONITOR screen = nullptr) {
    using A = wake::Action;
    if (action == A::Off || busyWake() || t - lastWakeGesture < .55 || heldWake())
        return;
    if (!visible) {
        if (!screen) {
            POINT point{};
            if (!GetCursorPos(&point))
                return;
            screen = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
        }
        if (notch::Island::blocked(win, screen))
            return;
    }
    lastWakeGesture = t;
    if (action == A::Hide) {
        if (visible)
            hide();
        return;
    }
    if (action == A::Launcher || action == A::Find) {
        bool compact = action == A::Find;
        if (visible && opening.to && quick == compact)
            hide();
        else
            show(compact);
        return;
    }
    if (action == A::Files && !visible && island && island->visible && island->shelfEnabled()) {
        auto at = playing::clock();
        island->showShelf(at);
        if (!island->insideIsland)
            island->leaveAt = at + 4;
        return;
    }
    if (!visible || quick)
        show();
    if (!ui.active())
        openSettings();
    if (ui.settings())
        setHub(action == A::Files ? 32 : 5);
}
void checkCorner(double at) {
    if (!cornerTimer)
        return;
    POINT pt{};
    if (!GetCursorPos(&pt)) {
        resetEdges();
        return;
    }
    if (pt.x == wakePoint.x && pt.y == wakePoint.y && edgeWake.candidate < 0)
        return;
    wakePoint = pt;
    if (!cornerMonitor || !PtInRect(&activeEdges, pt)) {
        auto screen = MonitorFromPoint(pt, MONITOR_DEFAULTTONULL);
        MONITORINFO info{sizeof(info)};
        if (!screen || !GetMonitorInfoW(screen, &info)) {
            resetEdges();
            return;
        }
        cornerMonitor = screen;
        activeEdges = info.rcMonitor;
        edgeWake.candidate = -1;
    }
    bool block = busyWake() || (wake::Corners::at(pt, activeEdges, 20) >= 0 && heldWake());
    auto action = edgeWake.sample(pt, activeEdges, at, wakeOptions, block);
    if (!test && action != wake::Action::Off)
        triggerWake(action, cornerMonitor);
}
