struct WindowRef {
    HWND h;
    DWORD pid;
};
using WindowList = vector<WindowRef>;
map<wstring, WindowList> windows;
wstring peekKey, pendingPeek;
int peekIndex = 0, peekPressed = -1;
HTHUMBNAIL mirror = nullptr;
HWND mirrored = nullptr;
Motion peekOpen;
double peekGrace = 0;
bool barMoving = false;
HWND previousFront = nullptr;
bool alive(WindowRef ref) const {
    DWORD id = 0;
    return ref.h && IsWindowVisible(ref.h) && GetWindowThreadProcessId(ref.h, &id) && id == ref.pid &&
           id != GetCurrentProcessId();
}
void unmirror() {
    if (mirror)
        DwmUnregisterThumbnail(mirror);
    mirror = nullptr;
    mirrored = nullptr;
}
void dismissPeek() {
    unmirror();
    peekKey.clear();
    pendingPeek.clear();
    peekPressed = -1;
    peekIndex = 0;
    peekOpen.set(0);
    if (win)
        KillTimer(win, 73);
}
Box peekBox() const {
    auto f = find(dockItems.begin(), dockItems.end(), peekKey);
    if (f == dockItems.end())
        return {};
    auto q = dockPos(int(f - dockItems.begin()));
    if (opt[Side])
        return centered(opt[Side] == 1 ? 298.f : r.W - 298, clamp(q.y, 145.f, r.H - 145), 318, 247);
    return centered(clamp(q.x, 176.f, r.W - 176), r.H - 258, 318, 247);
}
void beginPeek(const wstring &key) {
    if (!windows.contains(key) || windows.at(key).empty() || !dockVisible() || ui.active() || moving ||
        !dockDown.empty())
        return;
    if (key != peekKey) {
        unmirror();
        peekIndex = 0;
        peekKey = key;
        peekOpen.set(0);
        animate(peekOpen, 1, .29f, 4);
    }
    peekGrace = t + .39;
}
void trackPeek(P p) {
    if (!win || test || !dockVisible() || moving || ui.active() || captured || barMoving || !dockDown.empty())
        return;
    if (!peekKey.empty() && inside(peekBox(), p)) {
        peekGrace = t + .34;
        return;
    }
    int i = dockAt(p);
    wstring k = i >= 0 && running.contains(dockItems[i]) ? dockItems[i] : L"";
    if (!k.empty() && k == peekKey)
        peekGrace = t + .34;
    if (pendingPeek != k) {
        pendingPeek = k;
        KillTimer(win, 73);
        if (!k.empty())
            SetTimer(win, 73, 355, nullptr);
    }
    if (!peekKey.empty() && k != peekKey)
        SetTimer(win, 74, 360, nullptr);
}
static constexpr int peekActions[] = {0, 1, 2, 3, 4, 7, 8, 5};
static RECT halfWork(RECT area, bool right) {
    LONG middle = area.left + (area.right - area.left) / 2;
    if (right)
        area.left = middle;
    else
        area.right = middle;
    return area;
}
int peekHit(P p) const {
    auto b = peekBox();
    if (peekKey.empty() || !inside(b, p))
        return -1;
    if (p.y < b.bottom - 48)
        return 2;
    int part = clamp(int((p.x - b.left - 6) / 38.25f), 0, 7);
    return peekActions[part];
}
void switchWindow(WindowRef ref, int action) {
    if (test || !alive(ref))
        return;
    auto h = ref.h;
    bool toggle = action == 6 && (desktopBar ? GetForegroundWindow() : previousFront) == h && !IsIconic(h);
    dismissPeek();
    if (action == 5) {
        PostMessageW(h, WM_CLOSE, 0, 0);
    } else if (action == 3 || toggle)
        ShowWindowAsync(h, SW_MINIMIZE);
    else {
        if (action == 7 || action == 8) {
            MONITORINFO mi = {sizeof(mi)};
            if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi))
                return;
            auto dest = halfWork(mi.rcWork, action == 8);
            if (IsIconic(h) || IsZoomed(h))
                ShowWindowAsync(h, SW_RESTORE);
            SetWindowPos(h, nullptr, dest.left, dest.top, dest.right - dest.left, dest.bottom - dest.top,
                         SWP_ASYNCWINDOWPOS | SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (action == 4)
            ShowWindowAsync(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE);
        else if (IsIconic(h))
            ShowWindowAsync(h, SW_RESTORE);
        SetForegroundWindow(h);
    }
    if (visible)
        hide();
    if (win)
        SetTimer(win, 69, 420, nullptr);
}
void peekAction(int action) {
    if (peekKey.empty() || !windows.contains(peekKey))
        return;
    auto &v = windows[peekKey];
    int n = int(v.size());
    if (!n) {
        dismissPeek();
        return;
    }
    peekIndex = clamp(peekIndex, 0, n - 1);
    if (action < 2) {
        peekIndex = (peekIndex + n + (action ? 1 : -1)) % n;
        peekGrace = t + .65;
        unmirror();
    } else
        switchWindow(v[peekIndex], action);
}
void dockLaunch(wstring k) {
    if (windows.contains(k) && !(GetKeyState(VK_SHIFT) & 0x8000)) {
        auto &v = windows[k];
        erase_if(v, [&](auto ref) { return !alive(ref); });
        if (v.size() > 1) {
            beginPeek(k);
            return;
        }
        if (v.size() == 1) {
            switchWindow(v.front(), 6);
            return;
        }
    }
    dismissPeek();
    launchApp(k);
}
RECT pixelBox(Box b) const {
    return {LONG((b.left - quickOffset.x) * r.unit), LONG((b.top - quickOffset.y) * r.unit),
            LONG((b.right - quickOffset.x) * r.unit), LONG((b.bottom - quickOffset.y) * r.unit)};
}
void paintPeek() {
    if (peekKey.empty())
        return;
    auto &v = windows[peekKey];
    if (v.empty() || ui.active() || !dockVisible() || !opening.to ||
        !inside(RectF(0, 0, r.W, r.H), P{Chrome::midX(peekBox()), Chrome::midY(peekBox())}) ||
        find(dockItems.begin(), dockItems.end(), peekKey) == dockItems.end()) {
        dismissPeek();
        return;
    }
    peekIndex = clamp(peekIndex, 0, int(v.size()) - 1);
    auto ref = v[peekIndex];
    if (!alive(ref)) {
        dismissPeek();
        return;
    }
    float u = clamp1(peekOpen.value(t));
    auto b = peekBox();
    float x = Chrome::midX(b), y = Chrome::midY(b);
    auto card = Chrome::scale(b, {x, y}, reduced ? 1 : .91f + .09f * peekOpen.value(t));
    r.gradient(card, 23, 0x354962, 0x101c32, .97f * u, .99f * u, true);
    r.roundBox(card, 23, 0xe5f5ff, .36f * u, 1);
    wchar_t title[200] = {};
    GetWindowTextW(ref.h, title, 200);
    r.caption(title, x - 24, y - 100, 218, 15, u, 530);
    r.caption(to_wstring(peekIndex + 1) + L" / " + to_wstring(v.size()), x + 118, y - 100, 65, 13, .8f * u);
    if (win && mirrored != ref.h) {
        unmirror();
        mirrored = ref.h;
        DwmRegisterThumbnail(win, ref.h, &mirror);
    }
    if (mirror) {
        SIZE sz = {};
        DwmQueryThumbnailSourceSize(mirror, &sz);
        float scale = min(289.f / max(1L, sz.cx), 149.f / max(1L, sz.cy)) * (.93f + .07f * u);
        DWM_THUMBNAIL_PROPERTIES props = {};
        props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
        props.fVisible = TRUE;
        props.opacity = BYTE(255 * u);
        props.rcDestination = pixelBox(centered(x, y - 6, sz.cx * scale, sz.cy * scale));
        DwmUpdateThumbnailProperties(mirror, &props);
    } else
        r.caption(L"此窗口没有可用的预览", x, y - 8, 274, 16, .72f * u);
    const wchar_t *labels[] = {L"上个", L"下个", L"切换", L"最小", IsZoomed(ref.h) ? L"还原" : L"最大",
                               L"左半", L"右半", L"关闭"};
    for (int i = 0; i < 8; i++) {
        float xx = x + (i - 3.5f) * 38.25f;
        if (peekHit(mouse) == peekActions[i])
            r.roundBox(centered(xx, y + 98, 37, 33), 11, i == 7 ? 0xff544e : 0xffffff,
                       (i == 7 ? .87f : .17f) * u);
        r.caption(labels[i], xx, y + 98, 38, 13, (v.size() == 1 && i < 2 ? .36f : 1.f) * u, 500);
    }
}
