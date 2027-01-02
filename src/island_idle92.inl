// No playback and no interaction: the compositor only needs a 110x12 DIP
// premultiplied grip. Keep the full-size animation host and device asleep.
HWND grip = nullptr;
bool gripReady = false;
static LRESULT CALLBACK gripProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(((CREATESTRUCTW *)l)->lpCreateParams));
    auto self = reinterpret_cast<Island *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (self && self->grip == h) {
        switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: {
            POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            MapWindowPoints(h, self->window, &p, 1);
            auto at = playing::clock();
            self->movePointer({p.x / self->scale, p.y / self->scale}, at);
            if (msg == WM_LBUTTONDOWN && !self->beginPull({p.x/self->scale,p.y/self->scale},at))
                self->requestSearch();
            return 0;
        }
        case WM_MOUSEWHEEL:
            if(!(w&(MK_CONTROL|MK_SHIFT)))
                self->scrollPull(GET_WHEEL_DELTA_WPARAM(w),playing::clock());
            return 0;
        case WM_RBUTTONUP:
            self->inspectBattery(playing::clock());
            return 0;
        case WM_CLOSE:
            PostMessageW(self->window, WM_CLOSE, 0, 0);
            return 0;
        }
    }
    return DefWindowProcW(h, msg, w, l);
}
bool prepareGrip() {
    if (!grip) {
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"Lanpad.Grip92";
        wc.lpfnWndProc = gripProc;
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return false;
        grip = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED,
                               wc.lpszClassName, L"岚 · 灵动岛", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                               wc.hInstance, this);
        if (!grip)
            return false;
        registerFiles(grip);
    }
    if (gripReady)
        return true;
    Shape outline{0, 50, 12, 6, 0};
    SIZE size = {2 * LONG(ceil(55 * scale)) + (bounds.right - bounds.left) % 2, LONG(ceil(12 * scale))};
    POINT pos = {bounds.left + (bounds.right - bounds.left - size.cx) / 2, bounds.top}, zero{};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB};
    void *data = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
        return false;
    HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
    if (image) {
        auto oldImage = SelectObject(dc, image);
        for (int y = 0; y < size.cy; y++)
            for (int x = 0; x < size.cx; x++) {
                float dx = abs(x + .5f - size.cx * .5f) / scale, dy = (y + .5f) / scale;
                float d = outline.depth({dx, dy});
                float line = clamp1((1.125f - hypotf(max(0.f, dx - 12.375f), dy - 6)) * scale + .5f);
                float edge = clamp1(1 - abs(d * scale - .85f));
                float a = clamp1(d * scale + .5f);
                float gray = line * 116 + edge * 42;
                auto byte = [a](float v) { return DWORD(v * a + .5f); };
                static_cast<DWORD *>(data)[y * size.cx + x] =
                    (byte(255) << 24) | (byte(gray) << 16) | (byte(gray) << 8) | byte(gray);
            }
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        gripReady = !!UpdateLayeredWindow(grip, nullptr, &pos, &size, dc, &zero, 0, &blend, ULW_ALPHA);
        SelectObject(dc, oldImage);
        DeleteObject(image);
    }
    DeleteDC(dc);
    return gripReady;
}
bool resting(double at) const {
    return !pullTracking && !shelfPresence.to && !activityMotion.to && !alertMotion.to && !media.to && !insideIsland && !flow.to &&
           !dragging() && !animated(at);
}
void revealPlayer(double at) {
    if (!IsWindowVisible(window))
        ShowWindow(window, SW_SHOWNOACTIVATE);
    if (grip && IsWindowVisible(grip)) {
        ShowWindow(grip, SW_HIDE);
        KillTimer(window, 3);
        if (insideIsland) {
            POINT p{};
            GetCursorPos(&p);
            ScreenToClient(window, &p);
            if (!shape(at).contains({p.x / scale, p.y / scale}))
                leave(at);
            else {
                TRACKMOUSEEVENT request = {sizeof(request), TME_LEAVE, window};
                TrackMouseEvent(&request);
            }
        }
    }
}
