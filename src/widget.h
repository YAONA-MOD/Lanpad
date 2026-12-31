#pragma once
// Optional no-activation desktop card. No network request until weather is explicitly enabled.
struct DesktopCard {
    struct City {
        const wchar_t *name, *coords;
    };
    static constexpr City cities[] = {
        {L"北京", L"39.90&longitude=116.41"}, {L"上海", L"31.23&longitude=121.47"},
        {L"广州", L"23.13&longitude=113.26"}, {L"深圳", L"22.54&longitude=114.06"},
        {L"杭州", L"30.27&longitude=120.15"}, {L"南京", L"32.06&longitude=118.80"},
        {L"成都", L"30.57&longitude=104.07"}, {L"武汉", L"30.59&longitude=114.31"},
        {L"重庆", L"29.56&longitude=106.55"}, {L"西安", L"34.34&longitude=108.94"},
        {L"长沙", L"28.23&longitude=112.94"}, {L"郑州", L"34.75&longitude=113.63"},
        {L"天津", L"39.12&longitude=117.20"}, {L"苏州", L"31.30&longitude=120.59"},
        {L"青岛", L"36.07&longitude=120.38"}, {L"厦门", L"24.48&longitude=118.09"},
        {L"香港", L"22.32&longitude=114.17"}, {L"台北", L"25.03&longitude=121.56"}};
    static constexpr wchar_t className[] = L"Lanpad.Native.DesktopCard";
    HWND hwnd = nullptr;
    int flags = 0, city = 0, x = 0, y = 0, cpu = -1, mem = -1;
    bool positioned = false;
    unsigned long long total = 0, idle = 0, due = 0;
    future<wstring> report;
    int pending = -1;
    wstring weather;
    static wstring parse(const string &s) {
        auto at = s.find("\"current\":");
        if (at == string::npos)
            return {};
        auto end = s.find('}', at);
        if (end == string::npos)
            return {};
        auto number = [&](const char *key) {
            auto i = s.find(key, at);
            if (i >= end)
                return -999.;
            auto p = s.c_str() + i + strlen(key);
            char *tail = nullptr;
            double v = strtod(p, &tail);
            return tail != p && (*tail == ',' || *tail == '}') && isfinite(v) ? v : -999.;
        };
        double t = number("\"temperature_2m\":"), c = number("\"weather_code\":");
        if (t < -100 || t > 80 || c < 0 || c > 99)
            return {};
        wstring desc = c == 0                           ? L"晴"
                       : c <= 3                         ? L"多云"
                       : c < 50                         ? L"雾"
                       : c >= 95                        ? L"雷雨"
                       : (c >= 70 && c < 80) || c >= 85 ? L"雪"
                                                        : L"雨";
        return desc + L"  " + to_wstring(lround(t)) + L"°";
    }
    static wstring request(int index) {
        release::Transfer state;
        wstring path = L"/v1/forecast?latitude=" + wstring(cities[index].coords) +
                       L"&current=temperature_2m,weather_code";
        auto data = release::fetchHost(L"api.open-meteo.com", path, 16384, state);
        return parse(string(data.begin(), data.end()));
    }
    void tick() {
        if (flags & 4) {
            FILETIME i, k, u;
            auto as64 = [](FILETIME f) { return (ULONGLONG(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
            if (GetSystemTimes(&i, &k, &u)) {
                auto all = as64(k) + as64(u);
                if (total && all > total)
                    cpu = clamp(100 - int(100. * (as64(i) - idle) / (all - total)), 0, 100);
                total = all;
                idle = as64(i);
            }
            MEMORYSTATUSEX m = {sizeof(m)};
            if (GlobalMemoryStatusEx(&m))
                mem = int(m.dwMemoryLoad);
        }
        auto stamp = GetTickCount64();
        if (report.valid() && report.wait_for(chrono::seconds(0)) == future_status::ready) {
            wstring result;
            try {
                result = report.get();
            } catch (...) {
            }
            if (city == pending && (flags & 8)) {
                weather = result.empty() ? L"暂不可用" : result;
                due = stamp + (result.empty() ? 600000 : 1800000);
            }
        }
        if ((flags & 8) && !report.valid() && stamp >= due) {
            pending = city;
            try {
                report = async(launch::async, request, city);
            } catch (...) {
                weather = L"暂不可用";
                due = stamp + 600000;
            }
        }
        if (hwnd)
            InvalidateRect(hwnd, nullptr, FALSE);
    }
    void save() const {
        atomicWrite(dataDir / L"widgets.tsv", to_wstring(flags) + L"\t" + to_wstring(city) + L"\t" +
                                                  to_wstring(x) + L"\t" + to_wstring(y) + L"\t" +
                                                  to_wstring(positioned) + L"\n");
    }
    void load() {
        auto data = lines(dataDir / L"widgets.tsv");
        if (data.empty())
            return;
        auto f = split(data[0], '\t');
        if (f.size() != 5)
            return;
        flags = _wtoi(f[0].c_str()) & 15;
        city = clamp(_wtoi(f[1].c_str()), 0, int(size(cities)) - 1);
        x = _wtoi(f[2].c_str());
        y = _wtoi(f[3].c_str());
        positioned = f[4] == L"1";
        show();
    }
    void close() {
        if (hwnd) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }
    void show() {
        if (!flags) {
            close();
            return;
        }
        if (!hwnd) {
            WNDCLASSW cls = {};
            cls.lpfnWndProc = handle;
            cls.hInstance = GetModuleHandleW(nullptr);
            cls.lpszClassName = className;
            cls.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            RegisterClassW(&cls);
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, className,
                                   L"岚 · 桌面小组件", WS_POPUP, x, y, 1, 1, nullptr, nullptr, cls.hInstance,
                                   this);
            if (!hwnd)
                return;
            SetLayeredWindowAttributes(hwnd, 0, 239, LWA_ALPHA);
        }
        MONITORINFO m = {sizeof(m)};
        GetMonitorInfoW(MonitorFromPoint(POINT{x, y}, MONITOR_DEFAULTTONEAREST), &m);
        auto r = m.rcWork;
        int h =
            36 + (flags & 1 ? 64 : 0) + (flags & 2 ? 72 : 0) + (flags & 4 ? 46 : 0) + (flags & 8 ? 56 : 0);
        int w = 282;
        int dpi = GetDpiForWindow(hwnd);
        w = MulDiv(w, dpi, 96);
        h = MulDiv(h, dpi, 96);
        if (!positioned) {
            x = r.right - w - 24;
            y = r.top + 24;
        }
        x = clamp(x, int(r.left), max(int(r.left), int(r.right - w)));
        y = clamp(y, int(r.top), max(int(r.top), int(r.bottom - h)));
        int rad = MulDiv(48, dpi, 96);
        auto region = CreateRoundRectRgn(0, 0, w + 1, h + 1, rad, rad);
        if (!SetWindowRgn(hwnd, region, FALSE))
            DeleteObject(region);
        SetWindowPos(hwnd, HWND_BOTTOM, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetTimer(hwnd, 1, flags & 4 ? 2500 : 5000, nullptr);
        tick();
    }
    void draw(HDC out) {
        RECT rect;
        GetClientRect(hwnd, &rect);
        int w = rect.right, h = rect.bottom;
        HDC dc = CreateCompatibleDC(out);
        auto bmp = CreateCompatibleBitmap(out, w, h);
        auto old = SelectObject(dc, bmp);
        auto scale = [&](int n) { return MulDiv(n, w, 282); };
        auto brush = GetStockObject(DC_BRUSH);
        SelectObject(dc, brush);
        SelectObject(dc, GetStockObject(NULL_PEN));
        for (int i = 0; i < h; i++) {
            float k = 1.f - float(i) / h;
            SetDCBrushColor(dc, RGB(23 + 39 * k, 32 + 52 * k, 56 + 61 * k));
            RECT line{0, i, w, i + 1};
            FillRect(dc, &line, (HBRUSH)brush);
        }
        SetBkMode(dc, TRANSPARENT);
        auto label = [&](wstring text, int left, int top, int width, int height, int pt, int weight = 500,
                         COLORREF color = RGB(251, 252, 255)) {
            HFONT font =
                CreateFontW(-scale(pt), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            auto prior = SelectObject(dc, font);
            SetTextColor(dc, color);
            RECT box = {scale(left), scale(top), scale(left + width), scale(top + height)};
            DrawTextW(dc, text.c_str(), -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, prior);
            DeleteObject(font);
        };
        SYSTEMTIME dt;
        GetLocalTime(&dt);
        int top = 18;
        if (flags & 1) {
            wchar_t time[8];
            swprintf_s(time, L"%02u:%02u", unsigned(dt.wHour), unsigned(dt.wMinute));
            label(time, 10, top, 158, 62, 46, 600);
            label(to_wstring(dt.wMonth) + L" 月 " + to_wstring(dt.wDay) + L" 日", 165, top + 6, 96, 25, 15,
                  600);
            label(L"星期" + wstring(1, L"日一二三四五六"[dt.wDayOfWeek]), 165, top + 31, 96, 22, 14, 400,
                  RGB(191, 220, 255));
            top += 64;
        }
        if (flags & 2) {
            FILETIME ft;
            SystemTimeToFileTime(&dt, &ft);
            ULARGE_INTEGER stamp = {};
            stamp.LowPart = ft.dwLowDateTime;
            stamp.HighPart = ft.dwHighDateTime;
            int today = (dt.wDayOfWeek + 6) % 7;
            for (int j = 0; j < 7; j++) {
                ULARGE_INTEGER day;
                day.QuadPart = stamp.QuadPart + 864000000000LL * (j - today);
                FILETIME date = {day.LowPart, day.HighPart};
                SYSTEMTIME d;
                FileTimeToSystemTime(&date, &d);
                int left = 22 + j * 34;
                label(wstring(1, L"一二三四五六日"[j]), left, top, 34, 23, 13, 400, RGB(182, 208, 243));
                if (j == today) {
                    SetDCBrushColor(dc, RGB(55, 140, 251));
                    Ellipse(dc, scale(left + 1), scale(top + 26), scale(left + 33), scale(top + 58));
                }
                label(to_wstring(d.wDay), left, top + 25, 34, 32, 16, j == today ? 650 : 450);
            }
            top += 72;
        }
        if (flags & 4) {
            for (int j = 0; j < 2; j++) {
                int n = j ? mem : cpu, left = j ? 152 : 24;
                label(wstring(j ? L"内存   " : L"CPU   ") + (n < 0 ? L"—" : to_wstring(n) + L"%"), left, top,
                      106, 25, 15, 600);
                for (int k = 0; k < 2; k++) {
                    SetDCBrushColor(dc, !k ? RGB(75, 92, 121) : j ? RGB(113, 233, 202) : RGB(113, 185, 255));
                    if (!k || n > 0)
                        RoundRect(dc, scale(left), scale(top + 31), scale(left + (k ? n * 106 / 100 : 106)),
                                  scale(top + 36), 5, 5);
                }
            }
            top += 46;
        }
        if (flags & 8) {
            label(wstring(cities[city].name) + L"   " + (weather.empty() ? L"正在获取…" : weather), 14,
                  top + 3, 254, 30, 19, 600);
            label(L"Open-Meteo", 14, top + 33, 254, 21, 12, 400, RGB(183, 210, 242));
        }
        BitBlt(out, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
    }
    static LRESULT CALLBACK handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(((CREATESTRUCTW *)l)->lpCreateParams));
        auto self = (DesktopCard *)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (self && self->hwnd) {
            switch (msg) {
            case WM_NCHITTEST:
                return HTCAPTION;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_TIMER:
                self->tick();
                return 0;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                auto dc = BeginPaint(h, &ps);
                self->draw(dc);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_EXITSIZEMOVE: {
                RECT r;
                GetWindowRect(h, &r);
                self->x = r.left;
                self->y = r.top;
                self->positioned = true;
                self->show();
                self->save();
                return 0;
            }
            case WM_DISPLAYCHANGE:
                self->show();
                return 0;
            case WM_CLOSE:
                self->flags = 0;
                self->save();
                self->close();
                return 0;
            }
        }
        return DefWindowProcW(h, msg, w, l);
    }
};
