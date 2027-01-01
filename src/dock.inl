bool desktopBar = false;
double stayOpenUntil = 0;
RECT barBounds = {}, peekBounds = {};
Motion barReveal, gapWidth;
int barGap = -1;
#include "windows.inl"
map<wstring, Motion> entrances;
Motion dockGrowth, barSettle;
bool barShifted = false;
void updateRunning(bool force=false) {
    if (test || (!force && (!opt[Dock] || (!visible && !desktopBar) || quick || captured || !dockDown.empty() ||
        barMoving || peekPressed >= 0)))
        return;
    map<wstring, WindowList> paths;
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER))
                return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            if (!pid || pid == GetCurrentProcessId())
                return TRUE;
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process)
                return TRUE;
            DWORD cloak = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloak, sizeof(cloak))) && cloak) {
                CloseHandle(process);
                return TRUE;
            }
            auto &paths = *reinterpret_cast<map<wstring, WindowList> *>(param);
            wchar_t buf[2048] = {};
            DWORD n = 2048;
            if (QueryFullProcessImageNameW(process, 0, buf, &n))
                paths[lower(buf)].push_back({window, pid});
            UINT32 size = 2048;
            if (GetApplicationUserModelId(process, &size, buf) == ERROR_SUCCESS)
                paths[lower(buf)].push_back({window, pid});
            CloseHandle(process);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&paths));
    set<wstring> next;
    map<wstring, WindowList> fresh;
    for (auto &[k, app] : cat.apps) {
        if (excluded(k))
            continue;
        auto it = executables.find(k);
        auto path = app.packaged ? lower(app.target) : it != executables.end() ? it->second : L"";
        if (paths.contains(path)) {
            next.insert(k);
            fresh[k] = paths.at(path);
        }
    }
    windows = move(fresh);
    if (!peekKey.empty())
        wakeUntil = max(wakeUntil, t + .06);
    if (next != running) {
        running = move(next);
        rebuildDock();
        wakeUntil = max(wakeUntil, t + .2);
    }
    SetTimer(win, 69, 3500, nullptr);
}
void rebuildDock() {
    auto prior = dockItems;
    float previousWidth = barWidth();
    dockItems.clear();
    gapWidth.set(0);
    barGap = -1;
    if (!visible && !desktopBar)
        wave.clear();
    dockPinned = 0;
    if (!opt[Dock])
        return;
    auto add = [&](const wstring &k) {
        if (!excluded(k) && cat.apps.contains(k) &&
            find(dockItems.begin(), dockItems.end(), k) == dockItems.end() &&
            dockItems.size() < (opt[Side] ? min(14, max(4, int((r.H - 145) / (opt[BarSize] + 16)))) : 14))
            dockItems.push_back(k);
    };
    for (auto &k : pins)
        add(k);
    dockPinned = int(dockItems.size());
    for (auto &k : recent) {
        if (int(dockItems.size()) >= dockPinned + 4)
            break;
        add(k);
    }
    for (auto &k : running)
        add(k);
    if (!reduced && prior != dockItems && (visible || desktopBar) && !prior.empty()) {
        for (auto &k : dockItems)
            if (find(prior.begin(), prior.end(), k) == prior.end()) {
                auto &m = entrances[k];
                m.set(0);
                animate(m, 1, .39f, 4);
            }
        dockGrowth.set(previousWidth - barWidth());
        animate(dockGrowth, 0, .32f, 4);
    }
}
bool dockVisible() const {
    return opt[Dock] && !quick && opened.empty() && query.empty() && !ui.trayOnly;
}
float barScale(int i) const {
    auto it = wave.find(dockItems[i]);
    return reduced || it == wave.end() ? 0 : clamp(it->second.value(t), 0.f, 1.13f);
}
float barSide(int i) const {
    return opt[BarSize] * (1 + opt[BarZoom] * .01f * barScale(i));
}
float barWidth() const {
    float sum = 28 + gapWidth.value(t);
    for (int i = 0; i < int(dockItems.size()); i++)
        sum += barSide(i) + 16;
    return dockItems.empty() ? max(248.f, sum) : sum;
}
float barCenter() const {
    float extent = opt[Side] ? r.H : r.W;
    float x = extent * (.5f + (opt[BarPosition] - 1) * .28f);
    float inset = barWidth() * .5f + 32;
    return clamp(x, inset, max(inset, extent - inset));
}
float barY() const {
    return r.H - 36 - opt[BarSize] * .5f + barSettle.value(t) +
           (desktopBar && !reduced ? (1 - barReveal.value(t)) * 89 : 0);
}
P barPoint(float axis, float depth) const {
    return opt[Side] == 1   ? P{r.H - depth, axis}
           : opt[Side] == 2 ? P{r.W - r.H + depth, axis}
                            : P{axis, depth};
}
float along(P p) const {
    return opt[Side] ? p.y : p.x;
}
float inward(P p) const {
    return opt[Side] == 1 ? r.H - p.x : opt[Side] == 2 ? r.H - r.W + p.x : p.y;
}
Box dockBox() const {
    float z = 0;
    for (int j = 0; j < int(dockItems.size()); ++j)
        z = max(z, barScale(j));
    auto p = barPoint(barCenter(), barY() + 2 - 5 * z);
    float w = max(70.f, barWidth() + dockGrowth.value(t)), h = opt[BarSize] + 31.f + 11 * z;
    return opt[Side] ? centered(p.x, p.y, h, w) : centered(p.x, p.y, w, h);
}
P dockPos(int slot) const {
    float x = barCenter() - barWidth() * .5f + 14;
    if (dockItems.empty()) {
        float sum = gapWidth.value(t);
        for (int j = 0; j < int(dockItems.size()); j++)
            sum += barSide(j) + 16;
        x = barCenter() - sum * .5f;
    }
    for (int j = 0; j < slot; ++j)
        x += barSide(j) + 16;
    if (barGap >= 0 && slot >= barGap)
        x += gapWidth.value(t);
    float side = slot < int(dockItems.size()) ? barSide(slot) : float(opt[BarSize]);
    return barPoint(x + 8 + side * .5f, barY() - (side - opt[BarSize]) * .5f);
}
int dockAt(P p) const {
    if (!dockVisible())
        return -1;
    for (int i = 0; i < int(dockItems.size()); i++) {
        auto q = dockPos(i);
        if (abs(q.x - p.x) <= barSide(i) * .5f + 8 && abs(q.y - p.y) < barSide(i) * .5f + 17)
            return i;
    }
    return -1;
}
void barSpace(P p) {
    bool insert = moving && dockVisible() && cat.apps.contains(dragKey) && !pinned(dragKey) &&
                  inside(dockBox(), p) && dockPinned < 10;
    if (insert) {
        int i = 0;
        while (i < dockPinned && along(dockPos(i)) < along(p))
            ++i;
        barGap = i;
    }
    float goal = insert ? float(opt[BarSize] + 16) : 0;
    if (goal != gapWidth.to)
        animate(gapWidth, goal, .28f, 4);
}
void dockHover(P p) {
    if (!dockVisible())
        return;
    trackPeek(p);
    barSpace(p);
    if (reduced)
        return;
    float reach = opt[BarSize] + 19.f;
    for (int i = 0; i < int(dockItems.size()); i++) {
        auto q = dockPos(i);
        auto &z = wave[dockItems[i]];
        float target = !moving && !dockDragging && inward(p) > barY() - 104 && inward(p) < barY() + 52
                           ? expf(-powf((along(q) - along(p)) / reach, 2.f))
                           : 0;
        if (abs(z.to - target) > .005f)
            animate(z, target, .29f, 4);
    }
}
void drawDock() {
    if (!dockVisible() || !r.liquid.dock.art)
        return;
    auto b = dockBox();
    auto a = clamp1(desktopBar ? barReveal.value(t) : opening.value(t));
    panelSurface(b, 30, a, r.liquid.dock.art);

    if (moving && inside(b, mouse) && cat.apps.contains(dragKey))
        r.roundBox(b, 30, 0xb1ecff, .94f * a, 2);
    if (barGap >= 0 && gapWidth.value(t) > 1) {
        auto q = dockPos(barGap);
        auto size = gapWidth.value(t) * .73f;
        float x = along(q) - (barGap < int(dockItems.size()) ? barSide(barGap) : float(opt[BarSize])) * .5f -
                  8 - gapWidth.value(t) * .5f;
        auto c = barPoint(x, barY());
        r.roundBox(centered(c.x, c.y, size, size), size * .26f, 0xe2f5ff, .26f * a);
    }
    if (dockItems.empty() && opt[Side])
        r.symbol(0xe710, Chrome::midX(b), Chrome::midY(b), 24, a);
    else if (dockItems.empty() && gapWidth.to == 0)
        r.caption(L"将应用拖到这里加入收藏", barCenter(), barY(), 234, 15, a * .8f, 500);
    int h = dockAt(mouse);
    for (int j = 0; j < int(dockItems.size()); j++) {
        auto &k = dockItems[j];
        auto q = dockPos(j);
        if (j && j == dockPinned) {
            float mid = along(q) - barSide(j) * .5f - 8;
            auto v1 = barPoint(mid, barY() - 18), v2 = barPoint(mid, barY() + 19);
            r.line(v1.x, v1.y, v2.x, v2.y, 1, .28f * a);
        }
        float enter = entrances.contains(k) ? entrances[k].value(t) : 1;
        auto where = barPoint(along(q), inward(q) + 22 * (1 - enter));
        float x = where.x, y = where.y, side = barSide(j) * clamp(enter, .02f, 1.1f);
        if (flying == k && !reduced && t - flightTime < .31) {
            float lift = sinf(clamp1(float(t - flightTime) / .31f) * 3.14159f);
            auto c = barPoint(along(q), inward(q) - lift * 23);
            x = c.x;
            y = c.y;
            side *= 1 + .12f * lift;
        }
        if (k == dockDown && !dockDragging)
            side *= .92f;
        if (k == dockDown && dockDragging) {
            x = mouse.x;
            y = mouse.y;
            side = 64;
        }
        r.dc->DrawBitmap(r.shadow.Get(), centered(x, y + 5, side * 1.39f, side * 1.39f), .29f * a);
        r.icon(cat.apps.at(k), x, y, side, a);
        if (running.contains(k)) {
            auto c = barPoint(along(q), barY() + opt[BarSize] * .5f + 9);
            float glow = clamp1(barScale(j));
            r.circle(c.x, c.y, 4 + 2.4f * glow, (.21f + .18f * glow) * a, 0, 0x9dddff);
            r.circle(c.x, c.y, 2.35f, .98f * a);
        }
        if (!desktopBar && !opt[Side] && peekKey.empty() && h == j && !moving && !dockDragging &&
            !ui.active()) {
            float width = clamp(float(displayName(k).size() * 10 + 42), 90.f, 304.f);
            r.roundBox(centered(q.x, q.y - side * .5f - 25, width, 30), 13, 0x091831, .87f * a);
            r.caption(displayName(k), q.x, q.y - side * .5f - 25, width - 16, 14, a, 500);
        }
    }
    paintPeek();
}
bool dockPress(P p) {
    if (!dockVisible() || (!inside(dockBox(), p) && dockAt(p) < 0) || captured)
        return false;
    auto i = dockAt(p);
    if (i < 0 || (GetKeyState(VK_MENU) < 0 && !test)) {
        barShifted = false;
        barMoving = true;
        mouse = anchor = p;
        if (win && !finger)
            SetCapture(win);
        return true;
    }
    mouse = anchor = p;
    dockDown = dockItems[i];
    dockDragging = false;
    if (win && !finger)
        SetCapture(win);
    return true;
}
void dropDock(P p) {
    auto k = dockDown;
    bool drag = dockDragging;
    dockDown.clear();
    dockDragging = false;
    if (win && GetCapture() == win)
        ReleaseCapture();
    if (!drag) {
        if (dockAt(p) >= 0 && dockItems[dockAt(p)] == k)
            dockLaunch(k);
        return;
    }
    if (!inside(dockBox(), p) && dockAt(p) < 0) {
        if (pinned(k))
            pin(k, false);
        return;
    }
    int j = dockAt(p);
    if (j < 0)
        j = along(p) > barCenter() ? dockPinned : 0;
    if (!pinned(k)) {
        pin(k, true);
        return;
    }
    erase(pins, k);
    pins.insert(pins.begin() + clamp(j, 0, int(pins.size())), k);
    saveShared();
    rebuildDock();
}

void leaveBar() {
    if (!desktopBar)
        return;
    dismissPeek();
    desktopBar = false;
    barBounds = {};
    quickOffset = {};
    cancelPointer(false);
    if (win) {
        ShowWindow(win, SW_HIDE);
        SetWindowRgn(win, nullptr, FALSE);
        if (r.dc && wallStyle() == 3)
            r.wallpaper(3);
    }
}
void scheduleBar() {
    if (!win || test)
        return;
    KillTimer(win, 71);
    if (opt[Dock] && opt[BarMode] && !visible)
        SetTimer(win, 71, 90, nullptr);
    else
        leaveBar();
}
void barTick() {
    if (visible || !opt[Dock] || !opt[BarMode]) {
        leaveBar();
        return;
    }
    POINT pt;
    GetCursorPos(&pt);
    if (!activeScreen)
        activeScreen = chooseScreen(pt);
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(activeScreen, &mi)) {
        leaveBar();
        return;
    }
    auto screen = mi.rcMonitor, work = mi.rcWork;
    HWND fg = GetForegroundWindow();
    RECT other = {};
    wchar_t cls[128] = {};
    GetClassNameW(fg, cls, 128);
    bool fullscreen = fg && fg != win && wcscmp(cls, L"Progman") && wcscmp(cls, L"WorkerW") &&
                      GetWindowRect(fg, &other) && other.left <= screen.left && other.top <= screen.top &&
                      other.right >= screen.right && other.bottom >= screen.bottom;
    bool atEdge = PtInRect(&screen, pt) && (opt[Side] == 1   ? pt.x < screen.left + 5
                                            : opt[Side] == 2 ? pt.x >= screen.right - 5
                                                             : pt.y >= screen.bottom - 5);
    P ptNow = {(pt.x - work.left) / r.unit + quickOffset.x, (pt.y - work.top) / r.unit + quickOffset.y};
    bool closeBy = desktopBar && (inside(dockBox(), ptNow) || dockAt(ptNow) >= 0 ||
                                  (!peekKey.empty() && inside(peekBox(), ptNow)) || barMoving);
    if (atEdge || closeBy)
        stayOpenUntil = t + (atEdge ? .78 : .34);
    bool want =
        !fullscreen && (opt[BarMode] == 1 || atEdge || closeBy || t < stayOpenUntil || !dockDown.empty());
    if (!want) {
        if (!desktopBar)
            return;
        if (barReveal.to)
            animate(barReveal, 0, .24f, 1);
        if (fullscreen || !barReveal.active(t)) {
            leaveBar();
            idleSoon();
        }
        return;
    }
    if (desktopBar) {
        if (!dockDown.empty())
            return;

        if (!closeBy && mouse.y > 0) {
            mouse = {-1, -1};
            dockHover(mouse);
            lightTarget(mouse);
        }
        if (!barReveal.to)
            animate(barReveal, 1, .38f, 4);
        if (!closeBy && dockDown.empty() && mouse.y > 0) {
            mouse = {-1, -1};
            dockHover(mouse);
            lightTarget(mouse);
        }
        return;
    }
    if (!r.dc || r.width != UINT(screen.right - screen.left) ||
        r.height != UINT(screen.bottom - screen.top)) {
        r = Renderer{};
        warm();
        return;
    }
    reset();
    if (r.systemBlur)
        r.wallpaper(1);
    desktopBar = true;
    opening.set(1);
    barReveal.set(0);
    animate(barReveal, 1, .43f, 4);
    updateRunning();
    quickOffset = {opt[Side] == 2 ? r.W - (work.right - work.left) / r.unit : 0,
                   opt[Side] ? 0 : r.H - (work.bottom - work.top) / r.unit};
    mouse = {-1, -1};
    setupLight({cx(), r.H - 100});
    SetWindowPos(win, HWND_TOPMOST, work.left, work.top, work.right - work.left, work.bottom - work.top,
                 SWP_NOACTIVATE);
    draw();
    if (!test)
        ShowWindow(win, SW_SHOWNOACTIVATE);
}
void paintBar() {
    auto &lens = r.liquid;
    pointed = reduced ? P{cx(), r.H - 200} : P{lightX.value(t), lightY.value(t)};
    lens.draw(r.dc.Get(), lens.dock, dockBox(), 30, pointed, 0, 10, 1);
    lens.finish();
    r.beginUI(0, quickOffset, true);
    drawDock();
    if (win) {
        auto b = dockBox();
        float extra = 6;
        for (int j = 0; j < int(dockItems.size()); j++)
            extra = max(extra, barSide(j) - opt[BarSize] + 6);
        if (!flying.empty() && t - flightTime < .32)
            extra += 30;
        if (opt[Side] == 1)
            b.right += extra;
        else if (opt[Side] == 2)
            b.left -= extra;
        else
            b.top -= extra;
        RECT bounds = pixelBox(RectF(b.left - 5, b.top - 5, b.right + 5, b.bottom + 5));
        auto windowRegion = pixelBox(peekBox());
        if (!EqualRect(&bounds, &barBounds) || !EqualRect(&windowRegion, &peekBounds)) {
            HRGN region = CreateRoundRectRgn(bounds.left, bounds.top, bounds.right, bounds.bottom,
                                             int(40 * r.unit), int(40 * r.unit));
            if (!peekKey.empty()) {
                HRGN card = CreateRoundRectRgn(windowRegion.left, windowRegion.top, windowRegion.right,
                                               windowRegion.bottom, int(38 * r.unit), int(38 * r.unit));
                CombineRgn(region, region, card, RGN_OR);
                DeleteObject(card);
            }
            if (region && !SetWindowRgn(win, region, FALSE))
                DeleteObject(region);
            barBounds = bounds;
            peekBounds = windowRegion;
        }
    }
    r.end(clamp1(barReveal.value(t)));
}

void moveBar(P p) {
    float leftLimit=opt[Side]==1?.19f:.15f,rightLimit=opt[Side]==2?.81f:.85f;
    int side=p.x<r.W*leftLimit?1:p.x>r.W*rightLimit?2:0;
    bool switched = opt[Side] != side;
    opt[Side] = side;
    if (switched) {
        rebuildDock();
        if (!reduced) {
            barSettle.set(22);
            animate(barSettle, 0, .41f, 4);
        }
    }
    float ratio = along(p) / (side ? r.H : r.W);
    opt[BarPosition] = ratio < .35f ? 0 : ratio > .65f ? 2 : 1;
    if (desktopBar && win) {
        RECT work = {};
        GetClientRect(win, &work);
        quickOffset = {side == 2 ? r.W - work.right / r.unit : 0, side ? 0 : r.H - work.bottom / r.unit};
    }
    wakeUntil = max(wakeUntil, t + .18);
}
