HWND island90 = nullptr;
Motion width90;
double timer90 = 0;
bool islandOn90 = false;
POINT drag90{};
bool dragReady90 = false;
void expand90(bool on) {
    if (on == bool(width90.to))
        return;
    width90.go(float(on), now(), reduced ? 0.f : .37f, 4);
    SetTimer(island90, 2, 12, nullptr);
}
void islandTick90(bool frame) {
    if (!island90)
        return;
    if (!frame) {
        if (timer90 && timer90 <= now()) {
            timer90 = 0;
            MessageBeep(MB_OK);
        }
        QUERY_USER_NOTIFICATION_STATE state{};
        SHQueryUserNotificationState(&state);
        bool suppress = state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN ||
                        state == QUNS_PRESENTATION_MODE || state == QUNS_NOT_PRESENT;
        if (suppress || visible) {
            ShowWindow(island90, SW_HIDE);
            return;
        }
    }
    if (frame && !width90.active(now()))
        KillTimer(island90, 2);
    POINT pt{};
    GetCursorPos(&pt);
    float s = GetDpiForWindow(island90) / 96.f, u = clamp(width90.value(now()), 0.f, 1.1f);
    int width = int((188 + u * 292) * s), height = int((36 + u * 65) * s);
    MONITORINFO m = {sizeof(m)};
    GetMonitorInfoW(MonitorFromWindow(island90, MONITOR_DEFAULTTOPRIMARY), &m);
    SetWindowPos(island90, HWND_TOPMOST, (m.rcWork.left + m.rcWork.right - width) / 2,
                 m.rcWork.top + int(7 * s), width, height, SWP_NOACTIVATE | (frame ? 0 : SWP_SHOWWINDOW));
    if (frame || !IsWindowVisible(island90))
        SetWindowRgn(island90, CreateRoundRectRgn(0, 0, width + 1, height + 1, int(35 * s), int(35 * s)),
                     TRUE);
    InvalidateRect(island90, nullptr, FALSE);
}
void paintIsland90() {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(island90, &ps);
    RECT rc{};
    GetClientRect(island90, &rc);
    int w = rc.right, h = rc.bottom;
    auto mem = CreateCompatibleDC(dc);
    auto bmp = CreateCompatibleBitmap(dc, w, h);
    auto old = SelectObject(mem, bmp);
    auto bg = CreateSolidBrush(RGB(19, 30, 49));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);
    float s = GetDpiForWindow(island90) / 96.f;
    auto font = CreateFontW(int(-15 * s), 0, 0, 0, 500, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    auto prev = SelectObject(mem, font);
    SetBkMode(mem, TRANSPARENT);
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(island90, &pt);
    auto line = [&](wstring label, int left, int right, int y, COLORREF color) {
        RECT box = {left, int(y * s), right, int((y + 33) * s)};
        SetTextColor(mem, color);
        DrawTextW(mem, label.c_str(), -1, &box,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t clockText[30];
    int left = int(max(0., timer90 - now()));
    swprintf_s(clockText, L"%02d:%02d", timer90 ? left / 60 : st.wHour, timer90 ? left % 60 : st.wMinute);
    wstring title = task90.valid() ? L"处理中" : timer90 ? L"专注" : L"岚";
    line(title + L"   " + clockText + L"    ·    " + to_wstring(shelf90.size()) + L" 项", 0, w, 1,
         RGB(181, 228, 255));
    if (h > 60 * s) {
        MEMORYSTATUSEX memInfo = {sizeof(memInfo)};
        GlobalMemoryStatusEx(&memInfo);
        SYSTEM_POWER_STATUS power{};
        GetSystemPowerStatus(&power);
        wstring status = L"内存 " + to_wstring(memInfo.dwMemoryLoad) + L"%     ";
        if (power.BatteryLifePercent <= 100)
            status += L"电量 " + to_wstring(power.BatteryLifePercent) + L"%     ";
        line(status + L"拖入文件暂存，拖出顶部复制", 0, w, 29, RGB(166, 185, 211));
        const wchar_t *buttons[] = {L"播放",   L"音量 −", L"音量 +", L"亮度", timer90 ? L"停止" : L"专注",
                                    L"中转站", L"更新"};
        for (int i = 0; i < 7; i++)
            line(buttons[i], i * w / 7, (i + 1) * w / 7, 61,
                 pt.y >= 60 * s && pt.x * 7 / w == i ? RGB(94, 197, 255) : RGB(245, 251, 255));
    }
    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, prev);
    DeleteObject(font);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(island90, &ps);
}
LRESULT islandEvent90(HWND h, UINT msg, WPARAM w, LPARAM l) {
    POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    float scale = GetDpiForWindow(h) / 96.f;
    if (msg == WM_TIMER) {
        islandTick90(w == 2);
        return 0;
    }
    if (msg == WM_PAINT) {
        paintIsland90();
        return 0;
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tr = {sizeof(tr), TME_LEAVE, h};
        TrackMouseEvent(&tr);
        expand90(true);
        InvalidateRect(h, nullptr, FALSE);
        if (dragReady90 && (w & MK_LBUTTON) && abs(p.x - drag90.x) + abs(p.y - drag90.y) > 6) {
            dragReady90 = false;
            dragShelf90();
        }
        return 0;
    }
    if (msg == WM_MOUSELEAVE) {
        dragReady90 = false;
        expand90(false);
        return 0;
    }
    if (msg == WM_DROPFILES) {
        HDROP drop = HDROP(w);
        Keys paths;
        for (UINT i = 0; i < min(64u, DragQueryFileW(drop, 0xffffffff, nullptr, 0)); i++) {
            wchar_t name[32768];
            if (DragQueryFileW(drop, i, name, 32768))
                paths.emplace_back(name);
        }
        DragFinish(drop);
        addShelf90(paths);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN) {
        dragReady90 = p.y < 54 * scale;
        drag90 = p;
        return 0;
    }
    if (msg == WM_LBUTTONUP) {
        dragReady90 = false;
        if (p.y < 60 * scale || !width90.to)
            return 0;
        RECT rc{};
        GetClientRect(h, &rc);
        int i = p.x * 7 / max(1L, rc.right);
        if (i < 3 && i >= 0) {
            int command[] = {APPCOMMAND_MEDIA_PLAY_PAUSE, APPCOMMAND_VOLUME_DOWN, APPCOMMAND_VOLUME_UP};
            DefWindowProcW(h, WM_APPCOMMAND, WPARAM(h), MAKELPARAM(0, command[i]));
        } else if (i == 3)
            ShellExecuteW(h, L"open", L"ms-settings:display", nullptr, nullptr, SW_NORMAL);
        else if (i == 4)
            timer90 = timer90 ? 0 : now() + 1500;
        else {
            show();
            openSettings();
            setHub(i == 5 ? 32 : 20);
        }
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
void syncIsland90() {
    if (test)
        return;
    if (!islandOn90) {
        if (island90)
            DestroyWindow(island90);
        island90 = nullptr;
        timer90 = 0;
        return;
    }
    if (island90)
        return;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"Lanpad.Island90";
    wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(((CREATESTRUCTW *)l)->lpCreateParams));
        auto pad = reinterpret_cast<Pad *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (pad && pad->island90 == h)
            return pad->islandEvent90(h, m, w, l);
        return DefWindowProcW(h, m, w, l);
    };
    RegisterClassW(&wc);
    island90 = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName,
                               L"岚 · 桌面岛", WS_POPUP, 0, 0, 188, 36, nullptr, nullptr, wc.hInstance, this);
    if (!island90) {
        islandOn90 = false;
        return;
    }
    DragAcceptFiles(island90, TRUE);
    width90.set(0);
    islandTick90(true);
    SetTimer(island90, 1, 1000, nullptr);
}
