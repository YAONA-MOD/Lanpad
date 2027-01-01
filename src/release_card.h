#pragma once
// A separate, no-activation tool window. A notification must never wake the
// launcher's swap chain, take keyboard focus or interfere with the desktop Dock.
struct ReleaseCard {
    static constexpr UINT Action = WM_APP + 69;
    static constexpr float W = 434;
    static constexpr int Update = 543, Later = 544, Dismiss = 545;
    HWND hwnd = nullptr, receiver = nullptr;
    int clicked = 0;
    DWORD clickedVersion = 0;
    HDC dc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ original = nullptr;
    void *pixels = nullptr;
    release::Info info;
    float scale = 1, H = 0;
    int width = 0, height = 0, hot = 0, pressed = 0;
    POINT origin{};
    bool reduced = false;
    double started = 0;
    static constexpr float first = 110, gap = 49;
    static Box closeBox() { return RectF(W - 65, 24, W - 23, 66); }
    Box button(bool primary) const {
        return primary ? RectF(38, H - 85, 247, H - 40) : RectF(258, H - 85, W - 38, H - 40);
    }
    int hit(P point) const {
        if (inside(closeBox(), point))
            return Dismiss;
        if (inside(button(true), point))
            return Update;
        if (inside(button(false), point))
            return Later;
        return 0;
    }
    void resetSurface() {
        if (original && dc)
            SelectObject(dc, original);
        if (dib)
            DeleteObject(dib);
        if (dc)
            DeleteDC(dc);
        dc = nullptr;
        original = nullptr;
        dib = nullptr;
        pixels = nullptr;
    }
    void close() {
        if (hwnd)
            DestroyWindow(hwnd);
        hwnd = nullptr;
        resetSurface();
        info = {};
        pressed = hot = 0;
    }
    ~ReleaseCard() { close(); }
    void paint() {
        ComPtr<ID2D1Factory> factory;
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
        ComPtr<ID2D1DCRenderTarget> rt;
        auto props = RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        check(factory->CreateDCRenderTarget(&props, &rt));
        RECT box{0, 0, width, height};
        check(rt->BindDC(dc, &box));
        ComPtr<IDWriteFactory> dw;
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                  reinterpret_cast<IUnknown **>(dw.GetAddressOf())));
        ComPtr<ID2D1SolidColorBrush> brush;
        check(rt->CreateSolidColorBrush(ColorF(0xffffff), &brush));
        auto color = [&](UINT rgb, float a = 1.f) {
            brush->SetColor(ColorF(rgb, a));
            return brush.Get();
        };
        auto fill = [&](Box b, float radius, UINT rgb, float a = 1.f) {
            rt->FillRoundedRectangle(RoundedRect(b, radius, radius), color(rgb, a));
        };
        auto text = [&](wstring value, Box rect, float size, UINT rgb, int weight = 400,
                        bool center = false) {
            ComPtr<IDWriteTextFormat> font;
            check(dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT(weight),
                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-CN",
                                       &font));
            font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            if (center)
                font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            rt->DrawText(value.c_str(), UINT32(value.size()), font.Get(), rect, color(rgb),
                         D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        ComPtr<IWICImagingFactory> wic;
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        ComPtr<IWICBitmap> decoded;
        auto icon =
            HICON(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 128, 128, 0));
        if (icon) {
            auto hr = wic->CreateBitmapFromHICON(icon, &decoded);
            DestroyIcon(icon);
            check(hr);
        }
        rt->BeginDraw();
        rt->SetTransform(Mat::Scale(scale, scale));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        rt->Clear(ColorF(0u, 0.f));
        for (int i = 14; i >= 1; --i)
            fill(RectF(16.f - i, 20.f - i, W - 16 + i, H - 12 + i * .80f), 22.f + i, 0x0a1b37,
                 .028f * (1 - i / 15.f));
        auto body = RoundedRect(RectF(16, 16, W - 16, H - 16), 23, 23);
        D2D1_GRADIENT_STOP stops[] = {
            {0, ColorF(0xeaf4ff, .99f)}, {.44f, ColorF(0xffffff, .99f)}, {1, ColorF(0xf7f9ff, .99f)}};
        ComPtr<ID2D1GradientStopCollection> shades;
        check(rt->CreateGradientStopCollection(stops, 3, &shades));
        ComPtr<ID2D1LinearGradientBrush> surface;
        check(rt->CreateLinearGradientBrush(LinearGradientBrushProperties({60, 14}, {W - 70, H - 18}),
                                            shades.Get(), &surface));
        rt->FillRoundedRectangle(body, surface.Get());
        rt->DrawRoundedRectangle(body, color(0xffffff, .95f), 1.1f);
        if (decoded) {
            ComPtr<IWICBitmapSource> source;
            check(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, decoded.Get(), &source));
            ComPtr<ID2D1Bitmap> image;
            check(rt->CreateBitmapFromWicBitmap(source.Get(), nullptr, &image));
            rt->DrawBitmap(image.Get(), RectF(36, 35, 87, 86));
        }
        text(L"岚 " + release::label(info.version) + L" 已发布", RectF(100, 29, W - 66, 61), 19, 0x102746,
             650);
        wchar_t details[90]{};
        swprintf_s(details, L"版本更新   ·   %.2f MiB", info.size / 1048576.);
        text(details, RectF(101, 61, W - 65, 86), 13, 0x235ab1, 540);
        if (hot == Dismiss)
            fill(RectF(W - 59, 30, W - 29, 60), 15, 0xc9d9ee, pressed == Dismiss ? 1.f : .6f);
        for (int d : {-1, 1})
            rt->DrawLine({W - 50, 45.f - d * 6}, {W - 38, 45.f + d * 6}, color(0x51637c), 1.7f);
        rt->DrawLine({38, 98}, {W - 38, 98}, color(0x8eaacd, .35f), 1);
        for (unsigned j = 0; j < info.notes.size(); ++j) {
            float top = first + j * gap;
            rt->FillEllipse(Ellipse({46, top + gap * .5f}, 3, 3), color(0x3579ed));
            text(info.notes[j], RectF(60, top, W - 37, top + gap), 15, 0x192e4a, 450);
        }
        text(L"更新后将自动重启岚，保留布局和设置。", RectF(39, H - 130, W - 30, H - 94), 13, 0x566980);
        for (bool primary : {true, false}) {
            int id = primary ? Update : Later;
            auto b = button(primary);
            float k = pressed == id && hot == id ? 2.f : 0;
            b = RectF(b.left + k, b.top + k, b.right - k, b.bottom - k);
            fill(b, 13, primary ? (hot == id ? 0x135dcf : 0x206ff0) : (hot == id ? 0xd8e3f3 : 0xe8eff9));
            text(primary ? L"立即更新" : L"稍后提醒", b, 16, primary ? 0xffffff : 0x243d61, 600, true);
        }
        check(rt->EndDraw());
    }
    bool present(float v) {
        POINT dst = {origin.x, origin.y + (reduced ? 0 : LONG(26 * scale * (1 - v)))}, src{};
        SIZE size{width, height};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, BYTE(255 * clamp1(v * 1.5f)), AC_SRC_ALPHA};
        return !!UpdateLayeredWindow(hwnd, nullptr, &dst, &size, dc, &src, 0, &blend, ULW_ALPHA);
    }
    void armTimeout() {
        if (!hot && !pressed)
            SetTimer(hwnd, 2, 40000, nullptr);
        else
            KillTimer(hwnd, 2);
    }
    static LRESULT CALLBACK dispatch(HWND h, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_NCCREATE) {
            auto card = static_cast<ReleaseCard *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(card));
            card->hwnd = h;
        }
        auto c = reinterpret_cast<ReleaseCard *>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (!c)
            return DefWindowProcW(h, msg, w, l);
        try {
            int id = c->hit({GET_X_LPARAM(l) / c->scale, GET_Y_LPARAM(l) / c->scale});
            switch (msg) {
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_ERASEBKGND:
                return 1;
            case WM_CLOSE:
                c->close();
                return 0;
            case WM_NCDESTROY:
                SetWindowLongPtrW(h, GWLP_USERDATA, 0);
                c->hwnd = nullptr;
                break;
            case WM_TIMER:
                if (w == 2) {
                    c->close();
                    return 0;
                }
                if (w == 1) {
                    float phase = clamp1(float((now() - c->started) / (c->reduced ? .11 : .33)));
                    float progress =
                        c->reduced ? smooth(phase) : 1 - (1 - phase) * (1 - phase) * cosf(phase * 3.35f);
                    c->present(progress);
                    if (phase == 1)
                        KillTimer(h, 1);
                }
                return 0;
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
                TrackMouseEvent(&track);
                KillTimer(h, 2);
                if (id != c->hot) {
                    c->hot = id;
                    c->paint();
                    c->present(1);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
            case WM_CANCELMODE:
                c->hot = 0;
                if (msg == WM_CANCELMODE) {
                    c->pressed = 0;
                    if (GetCapture() == h)
                        ReleaseCapture();
                }
                c->armTimeout();
                c->paint();
                c->present(1);
                return 0;
            case WM_CAPTURECHANGED:
                if (c->pressed) {
                    c->pressed = 0;
                    c->armTimeout();
                    c->paint();
                    c->present(1);
                }
                return 0;
            case WM_SETCURSOR:
                SetCursor(LoadCursorW(nullptr, c->hot ? IDC_HAND : IDC_ARROW));
                return TRUE;
            case WM_LBUTTONDOWN:
                if (id) {
                    c->hot = c->pressed = id;
                    SetCapture(h);
                    KillTimer(h, 2);
                    c->paint();
                    c->present(1);
                }
                return 0;
            case WM_LBUTTONUP: {
                int pressed = exchange(c->pressed, 0);
                if (GetCapture() == h)
                    ReleaseCapture();
                if (id && pressed == id) {
                    c->clicked = id;
                    c->clickedVersion = c->info.version;
                    if (c->receiver)
                        PostMessageW(c->receiver, Action, 0, 0);
                    c->close();
                } else {
                    c->hot = id;
                    c->armTimeout();
                    c->paint();
                    c->present(1);
                }
                return 0;
            }
            }
        } catch (...) {
            c->close();
            return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    bool open(HWND owner, const release::Info &offer, bool quietMotion, bool hidden = false) {
        close();
        if (offer.version <= release::current || offer.notes.empty() || offer.notes.size() > 3)
            return false;
        try {
            clicked = 0;
            clickedVersion = 0;
            receiver = owner;
            info = offer;
            reduced = quietMotion;
            HMONITOR mon = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO monitor{sizeof(monitor)};
            if (!GetMonitorInfoW(mon, &monitor))
                throw E_FAIL;
            auto work = monitor.rcWork;
            UINT x = 96, y = 96;
            GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &x, &y);
            H = first + gap * info.notes.size() + 132;
            scale = min({x / 96.f, (work.right - work.left - 4) / W, (work.bottom - work.top - 4) / H});
            if (scale < .5f)
                throw E_FAIL;
            width = int(ceil(W * scale));
            height = int(ceil(H * scale));
            origin = {work.right - width - 2, work.bottom - height - 2};
            WNDCLASSW cls{};
            cls.hInstance = GetModuleHandleW(nullptr);
            cls.lpfnWndProc = dispatch;
            cls.lpszClassName = L"Lanpad.ReleaseCard";
            cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
                throw E_FAIL;
            if (!CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TOPMOST,
                                 cls.lpszClassName, L"岚 · 发现更新", WS_POPUP, origin.x, origin.y, width,
                                 height, nullptr, nullptr, cls.hInstance, this))
                throw E_FAIL;
            dc = CreateCompatibleDC(nullptr);
            BITMAPINFO bi{};
            auto &head = bi.bmiHeader;
            head.biSize = sizeof(head);
            head.biWidth = width;
            head.biHeight = -height;
            head.biPlanes = 1;
            head.biBitCount = 32;
            dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
            if (!dc || !dib || !pixels || !(original = SelectObject(dc, dib)))
                throw E_FAIL;
            paint();
            if (!present(hidden ? 1.f : .01f))
                throw E_FAIL;
            if (!hidden) {
                started = now();
                ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                if (!SetTimer(hwnd, 1, 15, nullptr))
                    present(1);
                armTimeout();
            }
            return true;
        } catch (...) {
            close();
            return false;
        }
    }
};
