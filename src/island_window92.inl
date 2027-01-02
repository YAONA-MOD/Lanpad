void readLyrics() {
    if (!track.available || dialog)
        return;
    // The shell picker pumps a nested loop. The user can switch the island off there.
    auto duringPicker = weak_from_this().lock();
    ComPtr<IFileOpenDialog> pick;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pick))))
        return;
    COMDLG_FILTERSPEC spec = {L"同步歌词", L"*.lrc"};
    pick->SetFileTypes(1, &spec);
    pick->SetTitle(L"选择当前歌曲的本地歌词");
    pick->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR | FOS_NODEREFERENCELINKS);
    auto revision = track.revision;
    dialog = true;
    auto hr = pick->Show(window);
    dialog = false;
    double at = playing::clock();
    if (!insideIsland)
        leave(at);
    if (FAILED(hr) || revision != track.revision)
        return;
    ComPtr<IShellItem> result;
    PWSTR path = nullptr;
    if (FAILED(pick->GetResult(&result)) || FAILED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)))
        return;
    fs::path name(path);
    CoTaskMemFree(path);
    if (!name.is_absolute() || PathIsUNCW(name.c_str()) || lower(name.extension().wstring()) != L".lrc" ||
        GetDriveTypeW(name.root_path().c_str()) != DRIVE_FIXED) {
        message(L"请选择本机的 .lrc 文件", at);
        return;
    }
    auto parsed = localLyrics(name);
    if (parsed.lines.empty()) {
        message(L"请选择有时间标记的歌词，最大 512 KB", at);
        return;
    }
    if (!track.title.empty()) {
        if (picked.size() >= 64)
            picked.clear();
        picked[songKey()] = name;
    }
    applyLyrics(move(parsed), at, true);
}
void click(Hit target, double at) {
    if (airClick(target, at))
        return;
    if (target >= OpenShelf && target <= ShelfItem3) {
        shelfClick(target, at);
        return;
    }
    if (target == OpenBluetooth) {
        if (noticeHit(at) == OpenBluetooth) {
            if (shownDevice.product) {
                openAir(shownDevice, at);
                return;
            }
            retireAlert(at);
            if (INT_PTR(ShellExecuteW(nullptr, L"open", L"ms-settings:bluetooth", nullptr, nullptr,
                                      SW_SHOWNORMAL)) <= 32)
                flash({0xe7ba, L"未能打开蓝牙设置", L""}, at, Feedback::Error);
        }
        return;
    }
    if (target == OpenNotifications) {
        if (noticeHit(at) == OpenNotifications) {
            retireAlert(at);
            if (INT_PTR(ShellExecuteW(nullptr, L"open", L"ms-actioncenter:", nullptr, nullptr,
                                      SW_SHOWNORMAL)) <= 32)
                flash({0xe7ba, L"未能打开通知中心", L""}, at, Feedback::Error);
        }
        return;
    }
    if (target == OpenWeChat) {
        if (noticeHit(at) == OpenWeChat) {
            auto destination = chatTarget;
            retireAlert(at);
            if (!WeChatSignal::activate(destination))
                flash({0xe7ba, L"未能切回微信", L"", -1, 0xffbf81}, at, Feedback::Error);
        }
        return;
    }
    if (target == Notice || calendarClick(target, at))
        return;
    if (target == Body) {
        if (!flow.to) {
            if (!media.to && !taskCount && owner)
                requestSearch();
            else
                openPrimary(at);
        }
        return;
    }
    if (target == Output) {
        if (INT_PTR(ShellExecuteW(nullptr, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL)) <=
            32)
            message(L"未能打开声音设置", at);
        return;
    }
    if (target == Words || target == CoverArt) {
        if (lyrics.empty()) {
            readLyrics();
            return;
        } else
            go(lyricsOpen, lyricsOpen.to ? 0.f : 1.f, at, .35f);
        return;
    }
    if (!source)
        return;
    using A = playing::Action;
    if (target == Progress) {
        seekTime = dragTime;
        seekUntil = at + .9;
        source->command(A::Seek, track.revision, seekTime);
    } else if (target == Previous || target == Next || target == Toggle) {
        nextDirection = target == Previous ? -1 : 1;
        source->command(target == Previous ? A::Previous
                        : target == Next   ? A::Next
                                           : A::Toggle,
                        track.revision);
    }
}
void pointerDown(P p, double at) {
    movePointer(p, at);
    if (hot == Outside || hot == Notice)
        return;
    down = pressed = hot;
    shelfOrigin = p;
    shelfPress = shelfRevision;
    downRevision = track.revision;
    pressedTask = down >= Task0 && down <= Task3 ? tasks[down - Task0] : selectedTask;
    pressedMedia = media.to > 0;
    pressedMeeting = upcomingIndex;
    pressedDay = agenda.selected;
    pressedEntry = down >= Row0 && down <= Row5 ? agenda.at((down - Row0) / 2) : -1;
    if (hot >= AirClose)
        airPressed = airState;
    pressedAlert = alertSerial;
    if (window)
        SetCapture(window);
    go(press, 1, at, .15f);
    if (dragging()) {
        dragTime = seekAt(p.x);
        go(seekLift, 1, at, .16f);
    }
}
void pointerUp(P p, double at) {
    if (down == Outside)
        return;
    auto button = down;
    if (dragging())
        dragTime = seekAt(p.x);
    bool sameItem = down < AirClose || airPressed == airState;
    if (down == OpenWeChat || down == OpenNotifications || down == OpenBluetooth || down == OpenShelf)
        sameItem = pressedAlert == alertSerial;
    if (down >= OpenShelf && down <= ShelfItem3)
        sameItem &= shelfPress == shelfRevision;
    if (down >= Row0 && down <= Row5)
        sameItem = pressedDay == agenda.selected && pressedEntry == agenda.at((down - Row0) / 2);
    if ((down >= Day0 && down <= Day6) || down == Add)
        sameItem = pressedDay == agenda.selected;
    if (down >= Previous && down <= CoverArt)
        sameItem = downRevision == track.revision;
    else if (down >= Task0 && down <= Task3)
        sameItem = pressedTask == tasks[down - Task0];
    else if (down == Badge || (down == Body && !media.to))
        sameItem = pressedTask == selectedTask;
    if (down == Body && !flow.to && pressedMedia != (media.to > 0))
        sameItem = false;
    if ((down == Badge || (down >= Task0 && down <= Task3)) &&
        pressedTask == Task::Meeting && pressedMeeting != upcomingIndex)
        sameItem = false;
    bool accepted = sameItem && (dragging() || hit(p, at) == down);
    cancel(at);
    if (hit(p, at) != Outside)
        movePointer(p, at);
    else
        leave(at);
    if (accepted) {
        if (button != Body && button != Progress && !reduced && press.value(at) < .48f) {
            press.set(.48f);
            go(press, 0, at, .245f);
        }
        click(button, at);
    }
}
void freeSurface() {
    releaseShelfImages();
    lens = {};
    prior.texture.Reset();
    cover.texture.Reset();
    renderer.reset();
}
void createSurface(bool cpu = false, ID3D11Device *shared = nullptr, bool software = false) {
    // Share the UI-thread device, never the launcher's differently compiled shader.
    LensPass::Programs hint{};
    hint.software = software;
    auto device = make_unique<Renderer>();
    device->init(window, lroundf(canvasW * scale), lroundf(canvasH * scale), cpu || forceCPU,
                 window ? MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY) : nullptr, shared, &hint,
                 nullptr, scale);
    renderer = move(device);
    if (shelfOpen) requestShelfImages();
    // Keep this popup alpha-only. A DWM system backdrop paints the entire
    // fixed host rectangle, including pixels outside the input region.
    // The island shader and task pill own their antialiased edges.
}
void updateRegion(double at, bool force = false) {
    auto b = shape(at);
    auto badge = satellite(at);
    auto dot = bell(at);
    auto chip = shelfBadge(at);
    if (!force && chip.cx == lastShelf.cx && chip.half == lastShelf.half && chip.height == lastShelf.height && dot.half == lastBell.half && dot.cx == lastBell.cx && badge.open == lastBadge.open &&
        badge.cx == lastBadge.cx && badge.half == lastBadge.half && badge.height == lastBadge.height &&
        badge.inset == lastBadge.inset && last.half == b.half && last.height == b.height &&
        last.tray == b.tray && last.radius == b.radius)
        return;
    HRGN region = b.joinedRegion(scale, badge);
    if (!region)
        return;
    if (dot.open > 0) {
        if (auto extra = dot.region(scale)) {
            CombineRgn(region, region, extra, RGN_OR);
            DeleteObject(extra);
        }
    }
    if (chip.open > 0) {
        if (auto extra = chip.region(scale)) {
            CombineRgn(region, region, extra, RGN_OR);
            DeleteObject(extra);
        }
    }
    if (!SetWindowRgn(window, region, FALSE)) {
        DeleteObject(region);
        return;
    }
    last = b;
    lastBadge = badge;
    lastBell = dot;
    lastShelf = chip;
}
void dock() {
    auto mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info = {sizeof(info)};
    if (!GetMonitorInfoW(mon, &info))
        return;
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    auto full = info.rcMonitor;
    float density = min(dx / 96.f, float(full.right - full.left) / canvasW);
    int width = lroundf(canvasW * density), height = lroundf(canvasH * density);
    int left = full.left + (full.right - full.left - width) / 2;
    if (scale != density)
        freeSurface();
    gripReady = false;
    scale = density;
    bounds = {left, full.top, left + width, full.top + height};
    SetWindowPos(window, HWND_TOPMOST, left, full.top, width, height, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    updateRegion(playing::clock(), true);
    dirty = true;
}
static bool blocked(HWND self,HMONITOR target=nullptr) {
    QUERY_USER_NOTIFICATION_STATE state{};
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        (state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE ||
         state == QUNS_NOT_PRESENT))
        return true;
    auto h = GetForegroundWindow();
    if (!h || h == self || h == GetShellWindow() || h == GetDesktopWindow() || IsIconic(h))
        return false;
    wchar_t cls[96] = {};
    GetClassNameW(h, cls, 96);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd"))
        return false;
    RECT r{};
    auto screen = target ? target : MonitorFromWindow(self, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO m = {sizeof(m)};
    if (IsZoomed(h) && (GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION))
        return false;
    return GetMonitorInfoW(screen, &m) && GetWindowRect(h, &r) && r.left <= m.rcMonitor.left &&
           r.top <= m.rcMonitor.top && r.right >= m.rcMonitor.right && r.bottom >= m.rcMonitor.bottom;
}
bool launcher = false, settling = false, paused = false, checkVisibility = true;
void visibility(bool isLauncher, bool less) {
    if (!window || dialog)
        return;
    if (launcher == isLauncher && reduced == less && !checkVisibility)
        return;
    checkVisibility = false;
    if (less != reduced) {
        reduced = less;
        dirty = true;
        if (reduced) {
            for (auto m : motions(*this))
                m->set(m->to);
            for (auto &m : levels)
                m.set(0);
        }
    }
    launcher = isLauncher;
    bool show = !isLauncher && !paused && !blocked(window);
    if (source)
        source->display(show, show && !reduced && options[Options::Media]);
    if (!isLauncher && !show)
        requestedAir.clear();
    if (show == visible)
        return;
    visible = show;
    watchWindows(show);
    if (!visible) {
        stopPull(playing::clock(), true);
        pullWheelAmount=0;
        endAirSession();
        closeShelf(playing::clock());
        shelfView.set(0);
        releaseShelfImages();
        airView.set(0);
        if (grip)
            ShowWindow(grip, SW_HIDE);
        ShowWindow(window, SW_HIDE);
        cancel(playing::clock());
        hot = Outside;
        insideIsland = false;
        enterAt = leaveAt = alertUntil = 0;
        chatTarget = {};
        alertMotion.set(0);
        calendarTab = false;
        taskTab = false;
        taskView.set(0);
        agendaMotion.set(0);
        flow.set(0);
        reveal.set(0);
        hover.set(0);
        peek.set(0);
        pointerX = cx;
        headerTools.set(0);
        press.set(0);
        seekLift.set(0);
        KillTimer(window, 2);
        SetTimer(window, 3, 5500, nullptr);
    } else {
        KillTimer(window, 3);
        if (!requestedAir.empty()) {
            auto id = exchange(requestedAir, wstring{});
            for (auto &d : accessories)
                if (d.id == id && listening::noise(d.product)) {
                    openAir(d, playing::clock());
                    break;
                }
        }
        dirty = true;
    }
}
void schedule(double at) {
    double seconds = animated(at) ? .015 : 999;
    for (double event : {down == Outside ? enterAt : 0., leaveAt, toastUntil, seekUntil, alertUntil, shelfHintUntil, shelfClearUntil})
        if (event > 0)
            seconds = min(seconds, event - at);
    if (pauseUntil && !insideIsland && down == Outside && !flow.to && !flow.active(at))
        seconds = min(seconds, pauseUntil - at);
    if (!shelfOpen && (flow.to || compactWords.to) && !calendar() && !taskTab && track.playing && !dragging())
        seconds = min(seconds, reduced ? .5 : .075);
    if (seconds < 998)
        SetTimer(window, 2, UINT(clamp(seconds * 1000. + 1, 10., 60000.)), nullptr);
    else
        KillTimer(window, 2);
}
bool pump(bool showing, bool less, ID3D11Device *shared = nullptr, bool softwareDevice = false) {
    visibility(showing, less);
    if (!visible || dialog)
        return false;
    double at = playing::clock();
    bool render = tick(at);
    bool moving = animated(at);
    if (!render && !moving && !settling)
        return false;
    try {
        if (resting(at) && prepareGrip()) {
            if (!IsWindowVisible(grip))
                ShowWindow(grip, SW_SHOWNOACTIVATE);
            if (IsWindowVisible(window))
                ShowWindow(window, SW_HIDE);
            KillTimer(window, 2);
            if (renderer)
                SetTimer(window, 3, 5500, nullptr);
            dirty = settling = false;
            return false;
        }
        if (!renderer)
            createSurface(false, shared, softwareDevice);
        if (!IsWindowVisible(window))
            at = playing::clock();
        updateRegion(at);
        paint(at);
        revealPlayer(at);
    } catch (...) {
        bool software = forceCPU || (renderer && renderer->software);
        freeSurface();
        if (!software) {
            forceCPU = true;
            dirty = true;
            return true;
        }
        ShowWindow(window, SW_HIDE);
        visible = false;
        watchWindows(false);
        endAirSession();
        paused = true;
        if (source)
            source->display(false, false);
        return false;
    }
    // Shape / interaction frames stay vsync-paced. The 25 Hz peak history alone
    // should not make the entire window run continuously at e.g. 165 Hz.
    settling = moving || animated(playing::clock());
    if (interacting(at))
        return true;
    schedule(at);
    return false;
}
LRESULT event(UINT msg, WPARAM w, LPARAM l) {
    double at = playing::clock();
    if (wechat.sink && msg == wechat.message) {
        onShellEvent(w, HWND(l), at);
        return 0;
    }
    P p = {GET_X_LPARAM(l) / scale, GET_Y_LPARAM(l) / scale};
    switch (msg) {
    case playing::Volume:
        if (visible)
            eventVolume(unsigned(w), !!l, at);
        return 0;
    case listening::Changed:
        if (airView.to && airChannel) {
            applyAirState(airChannel->read(), at);
        }
        return 0;
    case headset::Changed:
        if (batteryMonitor)
            batteryUpdate(batteryMonitor->read(), at);
        return 0;
    case notices::Changed:
        receiveNotifications(at);
        return 0;
    case playing::Quiet:
        watchWindows(!w);
        if (w && (chatTarget.window || feedback == Feedback::WindowsNotice || feedback == Feedback::Accessory))
            retireAlert(at);
        if (visible)
            flash({0xe708, w ? L"已开启勿扰" : L"已关闭勿扰", L""}, at, Feedback::Input);
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_POWERSETTINGCHANGE && l)
            powerEvent(*reinterpret_cast<POWERBROADCAST_SETTING *>(l), at);
        return TRUE;
    case ShelfImages::Ready:
        receiveShelfImages();
        return 0;
    case WM_MOUSEWHEEL:
        if (!(w&(MK_CONTROL|MK_SHIFT)) && scrollPull(GET_WHEEL_DELTA_WPARAM(w),at))return 0;
        if (shelfOpen) {
            shelfWheel += GET_WHEEL_DELTA_WPARAM(w);
            if (abs(shelfWheel) >= WHEEL_DELTA) {
                turnShelf(-shelfWheel / WHEEL_DELTA, at);
                shelfWheel %= WHEEL_DELTA;
            }
            return 0;
        }
        if (airView.to)
            return 0;
        if (flow.to && !calendar() && !taskTab && lyricsOpen.to && !lyrics.empty() && !hasClock()) {
            lyricIndex =
                clamp(lyricIndex + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1), 0, int(lyrics.size()) - 1);
            dirty = true;
        } else if (calendar() && flow.to && hot != Badge) {
            agenda.scroll = clamp(agenda.scroll + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1), 0,
                                  max(0, agenda.countDay() - 3));
            refreshMeeting(at);
            dirty = true;
        } else if (taskCount > 1 && !dragging())
            updateActivity(at, GET_WHEEL_DELTA_WPARAM(w) < 0 ? 1 : -1);
        return 0;
    case playing::Changed:
        if (source)
            receive(source->read(), at);
        return 0;
    case WM_TIMER:
        if (w==4 && pullTracking) {
            POINT pt{};
            if(!GetCursorPos(&pt)||!ScreenToClient(window,&pt)||(GetAsyncKeyState(VK_ESCAPE)&0x8000)){
                endPull({},at,true);
                return 0;
            }
            P where{pt.x/scale,pt.y/scale};
            if(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)&0x8000)
                movePull(where,at);
            else endPull(where,at);
            return 0;
        }
        if (w == 1) {
            pumpLyrics(at);
            checkVisibility = true;
            if (owner) {
                int on = GetKeyState(VK_CAPITAL) & 1;
                if (on != caps && visible)
                    flash({0xe74a, on ? L"大写锁定" : L"小写输入", on ? L"ABC" : L"abc"}, at,
                          Feedback::Input);
                caps = on;
                calendarTick(time(nullptr), at);
            }
        }
        if (w == 2) {
            KillTimer(window, 2);
            dirty = true;
        }
        if (w == 3) {
            KillTimer(window, 3);
            if (!visible || (grip && IsWindowVisible(grip)))
                freeSurface();
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
    case WM_SETTINGCHANGE:
        if (!dialog)
            PostMessageW(window, WM_APP + 193, 0, 0);
        return 0;
    case WM_APP + 193:
        dock();
        checkVisibility = true;
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        ValidateRect(window, nullptr);
        dirty = true;
        return 0;
    case WM_NCHITTEST: {
        POINT local = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(window, &local);
        return hit({local.x / scale, local.y / scale}, at) != Outside ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, (hot == Outside || hot == Body || hot == Notice) ? IDC_ARROW : IDC_HAND));
        return TRUE;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT request = {sizeof(request), TME_LEAVE, window};
        TrackMouseEvent(&request);
        if(pullTracking){movePull(p,at);return 0;}
        if ((w & MK_LBUTTON) && shelfIndex(down) >= 0) {
            dragFromShelf(p, at);
            if (down == Outside)
                return 0;
        }
        movePointer(p, at);
        return 0;
    }
    case WM_MOUSELEAVE:
        leave(at);
        return 0;
    case WM_LBUTTONDOWN:
        if(!(w&(MK_CONTROL|MK_SHIFT))&&beginPull(p,at))return 0;
        pointerDown(p, at);
        return 0;
    case WM_LBUTTONUP:
        if(pullTracking){endPull(p,at);return 0;}
        pointerUp(p, at);
        return 0;
    case WM_RBUTTONUP:
        if (shelfOpen) {
            shelfMenu(hit(p, at));
            return 0;
        }
        if (airView.to) {
            airClick(AirClose, at);
            return 0;
        }
        if (hit(p, at) == OpenNotifications)
            retireAlert(at);
        else if (options[Options::Bluetooth] &&
                 (hit(p, at) == OpenBluetooth || hot == Output || (!flow.to && hit(p, at) == Body)))
            inspectBattery(at);
        else if (track.available && hot == Words)
            readLyrics();
        return 0;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        if(pullTracking){endPull({},at,true);return 0;}
        if (down != Outside) {
            cancel(at);
            if (!insideIsland)
                leave(at);
        }
        return 0;
    case WM_CLOSE:
        ShowWindow(window, SW_HIDE);
        paused = true;
        checkVisibility = true;
        return 0;
    default:
        return DefWindowProcW(window, msg, w, l);
    }
}
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(((CREATESTRUCTW *)l)->lpCreateParams));
    auto self = reinterpret_cast<Island *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || self->window != h)
        return DefWindowProcW(h, msg, w, l);
    try {
        auto lifetime = self->weak_from_this().lock();
        return self->event(msg, w, l);
    } catch (...) {
        self->dirty = true;
        return 0;
    }
}
bool create(bool useMedia = true) {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"Lanpad.Island92";
    wc.lpfnWndProc = proc;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;
    window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP,
                             wc.lpszClassName, L"岚 · 灵动岛", WS_POPUP, 0, 0, canvasW, canvasH, nullptr,
                             nullptr, wc.hInstance, this);
    if (!window)
        return false;
    registerFiles(window);
    dock();
    if (useMedia)
        source = playing::connect(window);
    if (source)
        source->configure(music, options[Options::Media]);
    SetTimer(window, 1, 850, nullptr);
    return true;
}
~Island() {
    releaseShelfImages();
    if (windowDrop)
        RevokeDragDrop(window);
    if (gripDrop)
        RevokeDragDrop(grip);
    endAirSession();
    watchWindows(false);
    watchBatteries(false, playing::clock());
    stopLookup();
    wechat.listen(nullptr, false);
    if (window)
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    for (auto h : registrations)
        if (h)
            UnregisterPowerSettingNotification(h);
    if (grip)
        DestroyWindow(grip);
    source.reset();
    freeSurface();
    if (window)
        DestroyWindow(window);
}
