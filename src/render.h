#pragma once
#include "glass.h"
#include <array>
#include <execution>
#include <dwmapi.h>
#include <shellscalingapi.h>
#pragma comment(lib, "shcore.lib")
#include <d3d11.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <dcomp.h>
#include <dxgi1_4.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
using namespace D2D1;
using Bitmap = ComPtr<ID2D1Bitmap1>;
using P = D2D1_POINT_2F;
using Box = D2D1_RECT_F;
using Mat = Matrix3x2F;
void check(HRESULT hr) {
    if (FAILED(hr))
        throw hr;
}
float clamp1(float x) {
    return clamp(x, 0.f, 1.f);
}
Box centered(float x, float y, float w, float h) {
    return RectF(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
}
bool inside(Box b, P p) {
    return p.x >= b.left && p.x < b.right && p.y >= b.top && p.y < b.bottom;
}
#include "liquid.h"
struct Renderer {
    LensPass liquid;
    Bitmap scene, frozen, uiFrame, uiDown, uiFrost;
    array<Bitmap, 4> swatch;
    map<pair<wchar_t, int>, ComPtr<IDWriteTextLayout>> symbols;
    int theme = 0;
    map<pair<int, int>, Bitmap> walls;
    Bitmap silkCache;
    void trim() {
        soft = {};
        tiles.clear();
        uiFrame.Reset();
        uiDown.Reset();
        uiFrost.Reset();
        liquid.uiBlur.Reset();
        liquid.fineUI.Reset();
        liquid.fineGrid.Reset();
        liquid.sheet = {};
        liquid.editor = {};
        liquid.prompt = {};
        liquid.popover = {};
        liquid.flyout = {};
        liquid.spot = {};
        liquid.attached = {};
        liquid.fileLens = {};
        if(liquid.mini.size()>20)liquid.mini.clear();
        liquid.sheen = {};
        scene.Reset();
        frozen.Reset();
        liquid.blur.Reset();
        liquid.modal = {};
        blurReady = false;
        walls.clear();
        silkCache.Reset();
        if (icons.size() > 84) {
            icons.clear();
            atlas.clear();
        } else
            erase_if(atlas, [&](auto &item) {
                return !icons.contains(item.first) || icons.at(item.first).Get() != item.second.source.Get();
            });
        if (labels.size() > 350)
            labels.clear();
    }
    int radiusPC = 24;
    float softness = 1;
    int iconStyle = 0;
    bool systemBlur = false;
    bool blurReady = false;
    float blurScale = .5f;
    ComPtr<ID3D11Device> gpu;
    ComPtr<ID2D1DeviceContext> dc;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<IDCompositionDevice> comp;
    ComPtr<IDCompositionTarget> host;
    ComPtr<IDCompositionVisual> layer;
    ComPtr<IDCompositionEffectGroup> fade;
    ComPtr<IDWriteFactory> dw;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1SolidColorBrush> brush;
    map<wstring, Bitmap> icons;
    struct AtlasItem {
        Bitmap source, smallArt, medium, plate, mark;
        bool checked = false;
    };
    map<wstring, AtlasItem> atlas;
    ComPtr<ID2D1DeviceContext> resizeDC;
    Bitmap mip(Bitmap src, UINT side) {
        auto out = target(side, side);
        resizeDC->SetTarget(out.Get());
        resizeDC->BeginDraw();
        resizeDC->Clear(ColorF(0u, 0.f));
        auto b = RectF(0, 0, float(side), float(side));
        resizeDC->DrawBitmap(src.Get(), &b, 1, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
        check(resizeDC->EndDraw());
        resizeDC->SetTarget(nullptr);
        return out;
    }
    map<tuple<wstring, int, int, int, int>, ComPtr<IDWriteTextLayout>> labels;
    Bitmap screen, wall, shadow, folderGlass, glint, brandIcon;
    // Decode the same HD icon used by Explorer once per graphics device.
    ID2D1Bitmap1 *brandImage() {
        if (!brandIcon) {
            auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                                      IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR));
            if (!icon)
                return nullptr;
            ComPtr<IWICBitmap> source;
            HRESULT hr = wic->CreateBitmapFromHICON(icon, &source);
            DestroyIcon(icon);
            ComPtr<IWICBitmapSource> converted;
            if (FAILED(hr) || FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, source.Get(),
                                                           &converted)))
                return nullptr;
            check(dc->CreateBitmapFromWicBitmap(converted.Get(), nullptr, &brandIcon));
        }
        return brandIcon.Get();
    }
    UINT width = 0, height = 0;
    float W = 1600, H = 1000, unit = 1;
    HWND window = nullptr;
    inline static bool forceCPU = false;
    bool software = false;
    float lastOpacity = -1;
    void init(HWND win, UINT w, UINT h, bool fallback = false, HMONITOR mon = nullptr,
              ID3D11Device *reuse = nullptr, const LensPass::Programs *programs = nullptr, IDCompositionDevice *connection=nullptr, float islandScale=0) {
        window = win;
        width = w;
        height = h;
        unit = min(w / 1600.f, h / 1000.f);
        UINT dxScale = 96, dyScale = 96;
        if (mon && SUCCEEDED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dxScale, &dyScale)))
            unit = min(unit, max(1.6f, 1.18f * dxScale / 96.f));
        if (islandScale>0) unit=islandScale;
        W = w / unit;
        H = h / unit;
        auto create = [&](D3D_DRIVER_TYPE type) {
            return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                     D3D11_SDK_VERSION, &gpu, nullptr, nullptr);
        };
        if (!fallback && reuse && programs && (!forceCPU || programs->software) &&
            SUCCEEDED(reuse->GetDeviceRemovedReason())) {
            gpu = reuse;
            software = programs->software;
        } else if (forceCPU || fallback || FAILED(create(D3D_DRIVER_TYPE_HARDWARE))) {
            software = true;
            check(create(D3D_DRIVER_TYPE_WARP));
        }
        if (software)
            blurScale = .35f;
        liquid.init(gpu.Get(), W, H, unit, software, gpu.Get() == reuse ? programs : nullptr, islandScale>0);
        ComPtr<IDXGIDevice1> dx;
        check(gpu.As(&dx));
        ComPtr<IDXGIAdapter> adapterInfo;
        DXGI_ADAPTER_DESC desc = {};
        if (SUCCEEDED(dx->GetAdapter(&adapterInfo)) && SUCCEEDED(adapterInfo->GetDesc(&desc)))
            iconLimit = desc.DedicatedVideoMemory <= (size_t(1) << 30) ? 76 : 132;
        capacityLimit=iconLimit;
        if(adapterInfo)adapterInfo.As(&memoryAdapter);
        MONITORINFOEXW mi = {};
        mi.cbSize = sizeof(mi);
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        if (GetMonitorInfoW(mon ? mon : MonitorFromWindow(win, MONITOR_DEFAULTTOPRIMARY), &mi) &&
            EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency >= 24)
            refreshHz = mode.dmDisplayFrequency;
        dx->SetMaximumFrameLatency(1);
        ComPtr<ID2D1Device> device;
        check(D2D1CreateDevice(dx.Get(), nullptr, &device));
        check(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc));
        check(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &resizeDC));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                  reinterpret_cast<IUnknown **>(dw.GetAddressOf())));
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        check(dc->CreateSolidColorBrush(ColorF(0xffffff), &brush));
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        if (win) {
            ComPtr<IDXGIAdapter> adapter;
            ComPtr<IDXGIFactory2> factory;
            check(dx->GetAdapter(&adapter));
            check(adapter->GetParent(IID_PPV_ARGS(&factory)));
            DXGI_SWAP_CHAIN_DESC1 d = {};
            d.Width = w;
            d.Height = h;
            d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            d.SampleDesc.Count = 1;
            d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            d.BufferCount = 2;
            d.Scaling = DXGI_SCALING_STRETCH;
            d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            check(factory->CreateSwapChainForComposition(gpu.Get(), &d, nullptr, &chain));
            BOOL valid=FALSE;
            if(connection && gpu.Get()==reuse && SUCCEEDED(connection->CheckDeviceState(&valid)) && valid)comp=connection;
            else check(DCompositionCreateDevice(dx.Get(), IID_PPV_ARGS(&comp)));
            check(comp->CreateTargetForHwnd(win, TRUE, &host));
            check(comp->CreateVisual(&layer));
            check(comp->CreateEffectGroup(&fade));
            check(layer->SetEffect(fade.Get()));
            check(layer->SetContent(chain.Get()));
            check(host->SetRoot(layer.Get()));
            check(comp->Commit());
            ComPtr<IDXGISurface> surface;
            check(chain->GetBuffer(0, IID_PPV_ARGS(&surface)));
            auto props =
                BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, fmt());
            check(dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &screen));
        } else
            screen = target(w, h);
        if (islandScale>0) return;
        // Share immutable coverage pixels between device recreations.
        static const auto shapes = [] {
            vector<UINT32> mask(160 * 160);
            for (int y = 0; y < 160; y++)
                for (int x = 0; x < 160; x++) {
                    float d = hypotf(max(0.f, abs(x - 79.5f) - 31), max(0.f, abs(y - 79.5f) - 31)) - 21;
                    mask[y * 160 + x] = UINT32(120 * expf(-max(0.f, d) * max(0.f, d) / 146.f)) << 24;
                }
            vector<UINT32> glassPixels(256 * 256), edge(256 * 256);
            for (int i = 0; i < 256 * 256; i++) {
                auto l = glass::lens()[i];
                glassPixels[i] = glass::folderPixel(i);
                edge[i] = glass::white.pixel(l.alpha * l.glint);
            }
            return array<vector<UINT32>, 3>{move(mask), move(glassPixels), move(edge)};
        }();
        shadow = bitmap(160, 160, shapes[0].data());
        folderGlass = bitmap(256, 256, shapes[1].data());
        glint = bitmap(256, 256, shapes[2].data());
    }
    D2D1_PIXEL_FORMAT fmt() { return PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED); }
    Bitmap target(UINT w, UINT h) {
        Bitmap b;
        auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, fmt());
        check(dc->CreateBitmap(SizeU(w, h), nullptr, 0, &props, &b));
        return b;
    }
    Bitmap bitmap(UINT w, UINT h, const void *p) {
        Bitmap b;
        auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, fmt());
        check(dc->CreateBitmap(SizeU(w, h), p, w * 4, &props, &b));
        return b;
    }
    ID2D1Brush *color(UINT c, float a) {
        brush->SetColor(ColorF(c, clamp1(a)));
        return brush.Get();
    }
    void roundBox(Box r, float rad, UINT c, float a = 1, float border = 0) {
        auto b = RoundedRect(r, rad, rad);
        if (border > 0)
            dc->DrawRoundedRectangle(b, color(c, a), border);
        else
            dc->FillRoundedRectangle(b, color(c, a));
    }
    void line(float x, float y, float u, float v, float size, float a = 1, UINT c = 0xffffff) {
        dc->DrawLine({x, y}, {u, v}, color(c, a), size);
    }
    void circle(float x, float y, float r, float a = 1, float stroke = 0, UINT c = 0xffffff) {
        auto e = Ellipse({x, y}, r, r);
        if (stroke)
            dc->DrawEllipse(e, color(c, a), stroke);
        else
            dc->FillEllipse(e, color(c, a));
    }
    void gradient(Box r, float rad, UINT a, UINT b, float oa, float ob, bool diagonal = false) {
        D2D1_GRADIENT_STOP stops[] = {{0, ColorF(a, oa)}, {1, ColorF(b, ob)}};
        ComPtr<ID2D1GradientStopCollection> sc;
        check(dc->CreateGradientStopCollection(stops, 2, &sc));
        ComPtr<ID2D1LinearGradientBrush> g;
        check(dc->CreateLinearGradientBrush(
            LinearGradientBrushProperties({r.left, r.top}, {diagonal ? r.right : r.left, r.bottom}), sc.Get(),
            &g));
        dc->FillRoundedRectangle(RoundedRect(r, rad, rad), g.Get());
    }
    // 柔和的流线与透光层，背景只生成一次，轻微抖动避免渐变色带。
    static vector<UINT32> &silkPixels() {
        static vector<UINT32> buffer;
        return buffer;
    }
    Bitmap silk(UINT w, UINT h) {
        // 背景缓存和位图上传由窗口线程管理。工作线程只写入各自的像素行。
        static UINT lastW = 0, lastH = 0;
        auto &pixels=silkPixels();
        if (lastW == w && lastH == h && !pixels.empty())
            return bitmap(w, h, pixels.data());
        pixels.resize(size_t(w) * h);
        lastW = w;
        lastH = h;
        struct Column {
            float x, curve, lower;
        };
        vector<Column> column(w);
        for (UINT i = 0; i < w; ++i) {
            float x = float(i) / w;
            column[i] = {x, .68f - .32f * x + .088f * sinf(6.2f * x - 1.4f),
                         .83f - .29f * x + .12f * cosf(x * 4.7f - .15f)};
        }
        // Independent row bands. Skip ahead in the same 32-bit grain sequence so
        // the pixels do not depend on scheduling or on the number of workers.
        struct Band {
            UINT first, last, seed;
        };
        array<Band, 8> bands{};
        const UINT count = pixels.size() >= 131072 ? min(h, UINT(bands.size())) : 1u;
        for (UINT i = 0; i < count; ++i) {
            auto &part = bands[i];
            part = {i * h / count, (i + 1) * h / count, 2049};
            UINT mul = 1664525, add = 1013904223;
            for (UINT offset = part.first * w; offset; offset >>= 1) {
                if (offset & 1)
                    part.seed = part.seed * mul + add;
                add *= mul + 1;
                mul *= mul;
            }
        }
        auto fillBand = [&](Band part) {
            unsigned rand = part.seed;
            for (UINT j = part.first; j < part.last; j++)
                for (UINT i = 0; i < w; i++) {
                    float x = column[i].x, y = float(j) / h;
                    auto glow = [](float a, float b) { return expf(-a * a - b * b); };
                    using namespace glass;
                    Tone c = mix({36, 66, 125, 255}, {35, 28, 83, 255}, y);
                    c = mix(c, {36, 158, 202, 255}, .92f * glow((x + .03f) / .47f, (y - .11f) / .51f));
                    c = mix(c, {160, 126, 214, 255}, .97f * glow((x - .75f) / .48f, (y - .14f) / .49f));
                    c = mix(c, {249, 148, 147, 255}, .93f * glow((x - 1.02f) / .36f, (y - .37f) / .31f));
                    float d = y - column[i].curve;
                    c = mix(c, {244, 170, 214, 255}, .48f * glow((x - .72f) / .36f, (d + .055f) / .122f));
                    c = mix(c, {62, 135, 224, 255}, .58f * glow((x - .23f) / .49f, (d + .13f) / .24f));
                    c = mix(c, {44, 45, 124, 255}, .80f / (1 + expf(-d * 32)));
                    c = mix(c, {27, 43, 99, 255}, .78f * glow((x - .14f) / .5f, (y - .86f) / .28f));
                    float lower = column[i].lower;
                    c = mix(c, {102, 91, 214, 255}, .52f * glow((x - .7f) / .44f, (y - lower) / .117f));
                    c = mix(c, {18, 27, 68, 255}, .74f / (1 + expf((lower - y) * 22)));
                    c = mix(c, {179, 93, 162, 255}, .65f * glow((x - .98f) / .32f, (y - .64f) / .33f));
                    rand = 1664525 * rand + 1013904223;
                    float grain = (int(rand >> 24) - 128) / 125.f;
                    pixels[j * w + i] = (c * .87f + Tone{grain, grain, grain, 0}).pixel(1);
                }
        };
        if (count == 1)
            fillBand(bands.front());
        else
            for_each(execution::par, bands.begin(), bands.begin() + count, fillBand);
        return bitmap(w, h, pixels.data());
    }
    // 壁纸只在启动、切屏或切换背景时缩采样并模糊。
    float lightMap[12][20] = {};
    UINT autoTint = 0x4299ff;
    void sampleLight() {
        auto tile = target(20, 12);
        dc->SetTarget(tile.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Identity());
        dc->DrawBitmap(wall.Get(), RectF(0, 0, 20, 12));
        check(dc->EndDraw());
        dc->SetTarget(screen.Get());
        Bitmap copy;
        auto prop = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, fmt());
        check(dc->CreateBitmap(SizeU(20, 12), nullptr, 0, &prop, &copy));
        check(copy->CopyFromBitmap(nullptr, tile.Get(), nullptr));
        D2D1_MAPPED_RECT data = {};
        check(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
        for (int y = 0; y < 12; y++)
            for (int x = 0; x < 20; x++)
                lightMap[y][x] = glass::luminance(glass::tone(((UINT32 *)(data.bits + data.pitch * y))[x]));
        glass::Tone tint = {};
        float weight = 0;
        for (int y = 0; y < 12; y++)
            for (int x = 0; x < 20; x++) {
                auto c = glass::tone(((UINT32 *)(data.bits + data.pitch * y))[x]);
                float sat = max({c.r, c.g, c.b}) - min({c.r, c.g, c.b});
                tint = tint + c * (sat + 1);
                weight += sat + 1;
            }
        tint = tint * (1 / weight);
        float peak = max({tint.r, tint.g, tint.b});
        autoTint = peak < 12
                       ? 0x4299ff
                       : (glass::mix(tint * (235 / peak), {77, 147, 248, 255}, .18f).pixel(1) & 0xffffff);
        copy->Unmap();
    }
    float ambientAt(P p) const {
        return lightMap[clamp(int(12 * p.y / H), 0, 11)][clamp(int(20 * p.x / W), 0, 19)];
    }
    // 仅在内存留一份降采样的壁纸，监测路径、时间戳和系统通知。
    struct Backdrop {
        wstring path;
        fs::file_time_type stamp{};
        UINT h = 0;
        vector<UINT32> rgba;
    };
    static Backdrop &wallpaperCache() {
        static Backdrop cache;
        return cache;
    }
    struct RestingWall {
        ComPtr<IDXGISurface> surface;
        int style = -1, theme = -1;
        UINT w = 0, h = 0, tint = 0;
        float light[12][20]{};
        wstring path;
        fs::file_time_type stamp{};
    };
    int activeStyle = -1, activeTheme = -1;
    bool restoredWall = false;
    RestingWall saveWall() const {
        RestingWall cache;
        if (!wall || activeStyle < 0)
            return cache;
        auto size = wall->GetPixelSize();
        if (uint64_t(size.width) * size.height > 1500000 || FAILED(wall->GetSurface(&cache.surface)))
            return {};
        cache.w = size.width;
        cache.h = size.height;
        cache.style = activeStyle;
        cache.theme = activeTheme;
        cache.tint = autoTint;
        memcpy(cache.light, lightMap, sizeof(lightMap));
        auto &prev = wallpaperCache();
        cache.path = prev.path;
        cache.stamp = prev.stamp;
        return cache;
    }
    void wallpaper(int style, const RestingWall *saved = nullptr) {
        activeStyle = style;
        activeTheme = theme;
        restoredWall = false;
        blurReady = false;
        systemBlur = style == 3 && bool(chain);
        if (chain) {
            HWND wnd = window;
            // 交给系统合成桌面背景，不捕获其它窗口的像素。
            int backdrop = systemBlur ? 3 : 1;
            MARGINS margin = {systemBlur ? -1 : 0, 0, 0, 0};
            DwmExtendFrameIntoClientArea(wnd, &margin);
            if (FAILED(DwmSetWindowAttribute(wnd, 38, &backdrop, sizeof(backdrop))))
                systemBlur = false;
        }
        auto key = make_pair(style, theme);
        if (walls.contains(key)) {
            wall = walls.at(key);
            liquid.source(wall, false);
            sampleLight();
            return;
        }
        wchar_t path[2048] = {};
        SystemParametersInfoW(SPI_GETDESKWALLPAPER, 2048, path, 0);
        ComPtr<IWICBitmapDecoder> dec;
        Bitmap img;
        auto &photo = wallpaperCache();
        error_code ec;
        auto stamp = fs::last_write_time(path, ec);
        // Rebind only an unchanged wallpaper on the original GPU. Never retain the swapchain or UI.
        if (saved && saved->surface && style == saved->style && theme == saved->theme &&
            saved->w == UINT(W * .6f) && saved->h == UINT(H * .6f) &&
            (style == 2 || (!ec && saved->path == path && saved->stamp == stamp))) {
            auto prop = BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, fmt());
            Bitmap restored;
            if (SUCCEEDED(dc->CreateBitmapFromDxgiSurface(saved->surface.Get(), &prop, &restored))) {
                wall = move(restored);
                walls[key] = wall;
                liquid.source(wall, false);
                memcpy(lightMap, saved->light, sizeof(lightMap));
                autoTint = saved->tint;
                restoredWall = true;
                return;
            }
        }
        // The launcher tolerates a soft preview. The clear desktop gets its own
        // bounded decode and never replaces the shared 960px launcher cache.
        bool crisp = style == 4;
        if (!crisp && style != 2 && !ec && photo.path == path && photo.stamp == stamp && !photo.rgba.empty())
            img = bitmap(960, photo.h, photo.rgba.data());
        else if (style != 2 && SUCCEEDED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
                                                                        WICDecodeMetadataCacheOnLoad, &dec))) {
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICBitmapScaler> scaler;
            ComPtr<IWICFormatConverter> conv;
            UINT w = 0, h = 0;
            if (SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h) {
                double ratio = min({1.0, 3840.0 / max(w, h), max(double(width) / w, double(height) / h)});
                UINT decodeWidth = crisp ? max(1u, UINT(w * ratio)) : 960;
                UINT dh = crisp ? max(1u, UINT(h * ratio)) : UINT(clamp(960ull * h / w, 1ull, 2560ull));
                if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                    SUCCEEDED(
                        scaler->Initialize(frame.Get(), decodeWidth, dh, WICBitmapInterpolationModeFant)) &&
                    SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                    SUCCEEDED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA,
                                               WICBitmapDitherTypeNone, nullptr, 0,
                                               WICBitmapPaletteTypeCustom))) {
                    UINT sw = 0, sh = 0;
                    if (SUCCEEDED(conv->GetSize(&sw, &sh)) && sw == decodeWidth && sh == dh) {
                        vector<UINT32> px(sw * sh);
                        if (SUCCEEDED(conv->CopyPixels(nullptr, sw * 4, sw * sh * 4, (BYTE *)px.data()))) {
                            img = bitmap(sw, sh, px.data());
                            if (!crisp)
                                photo = {path, stamp, sh, move(px)};
                        }
                    }
                }
            }
        }
        UINT ww = UINT(W * .6f), hh = UINT(H * .6f);
        if (crisp && img) {
            float scale = min(1.f, 3840.f / max(width, height));
            ww = max(1u, UINT(width * scale));
            hh = max(1u, UINT(height * scale));
        }
        wall = target(ww, hh);
        dc->SetTarget(wall.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Identity());
        dc->Clear(ColorF(0x4268BE));
        if (crisp && img) {
            auto sz = img->GetSize();
            float scale = max(ww / sz.width, hh / sz.height);
            dc->DrawBitmap(img.Get(), centered(ww * .5f, hh * .5f, sz.width * scale, sz.height * scale));
        } else if (img) {
            auto sz = img->GetSize();
            float scale = max(ww / sz.width, hh / sz.height);
            ComPtr<ID2D1Effect> blur;
            check(dc->CreateEffect(CLSID_D2D1GaussianBlur, &blur));
            blur->SetInput(0, img.Get());
            blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, style == 5 ? 5.f : 16.f);
            blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
            dc->SetTransform(Mat::Scale(scale, scale) *
                             Mat::Translation((ww - scale * sz.width) / 2, (hh - scale * sz.height) / 2));
            dc->DrawImage(blur.Get());
            dc->SetTransform(Mat::Identity());
        }
        Box r = {0, 0, float(ww), float(hh)};
        if (!crisp || !img) {
            if (!silkCache)
                silkCache = silk(ww, hh);
            dc->DrawBitmap(silkCache.Get(), r, img ? (style >= 4 ? .08f : .36f) : 1.f);
        }
        if (img)
            gradient(r, 0, 0x132453, 0x101734, .16f, .38f);
        if (style == 1 || style == 3)
            roundBox(r, 0, 0x071127, .45f);
        if (theme) {
            static const UINT tones[][2] = {
                {0, 0}, {0x9355e8, 0x362467}, {0x009e98, 0x043836}, {0xea826d, 0x781744}};
            gradient(r, 0, tones[theme][0], tones[theme][1], .40f, .48f, true);
        }
        check(dc->EndDraw());
        dc->SetTarget(screen.Get());
        if (walls.size() >= 4)
            walls.clear();
        if (walls.size() >= 4)
            walls.erase(walls.begin());
        walls[key] = wall;
        liquid.source(wall, false);
        sampleLight();
    }
    void captureGrid() {
        UINT w = UINT(W * blurScale + .5f), h = UINT(H * blurScale + .5f);
        if (!scene) {
            scene = target(w, h);
            frozen = target(w, h);
        }
        dc->SetTarget(scene.Get());
        dc->BeginDraw();
        dc->Clear(ColorF(0u, 0.f));
        dc->SetTransform(Mat::Scale(blurScale, blurScale));
        dc->DrawBitmap(wall.Get(), RectF(0, 0, W, H));
    }
    void frostGrid() {
        check(dc->EndDraw());
        dc->SetTarget(frozen.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Identity());
        ComPtr<ID2D1Effect> blur;
        check(dc->CreateEffect(CLSID_D2D1GaussianBlur, &blur));
        blur->SetInput(0, scene.Get());
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, 22.f * blurScale * softness);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        dc->DrawImage(blur.Get());
        check(dc->EndDraw());
        dc->SetTarget(screen.Get());
        liquid.source(scene, true, false, true);
        liquid.source(frozen, true);
        blurReady = true;
    }
#include "custom.inl"
    Bitmap upload(const vector<UINT32> &pixels) {
        if (pixels.empty())
            return {};
        int side = pixels.size() == 14400 ? 120 : 256;
        if (radiusPC > 24) {
            auto clipped = pixels;
            float radius = side * radiusPC * .01f;
            for (int y = 0; y < side; y++)
                for (int x = 0; x < side; x++) {
                    float u = max(0.f, abs(x + .5f - side * .5f) - side * .5f + radius),
                          v = max(0.f, abs(y + .5f - side * .5f) - side * .5f + radius);
                    float edge = radius + .5f - sqrtf(u * u + v * v);
                    if (edge < 1)
                        clipped[y * side + x] =
                            glass::tone(pixels[y * side + x])
                                .pixel(clamp1(edge) * glass::ch(pixels[y * side + x], 24) / 255.f);
                }
            return bitmap(side, side, clipped.data());
        }
        return bitmap(side, side, pixels.data());
    }
    Bitmap loadIcon(const App &a) { return upload(decode(a, iconStyle, theme)); }
    static vector<UINT32> decode(const App &a, int variant, int palette = 0, bool checkCustom = true) {
        vector<UINT32> pixels(256 * 256);
        auto readTile = [&](const fs::path &file) { return tile::load(file,pixels); };
        int slot = glass::currentSet.load();
        if ((checkCustom && readTile(glass::custom(a))) || (slot && readTile(glass::setPath(a, slot))) ||
            (glass::automaticAI && readTile(glass::upscalePath(a))) || readTile(glass::cache(a))) {
            glass::recolor(pixels, variant, palette);
            if (variant == 2) {
                // 识别浅色底图标。中性图形同时翻转亮度，保留文字与图案的对比度。
                int bright = 0, saturated = 0, black = 0;
                for (int i : {16 * 256 + 128, 128 * 256 + 16, 240 * 256 + 128, 128 * 256 + 240}) {
                    auto c = glass::tone(pixels[i]);
                    bright += min({c.r, c.g, c.b}) > 178;
                }
                if (bright >= 3) {
                    for (int j = 0; j < 65536; j += 9) {
                        auto c = glass::tone(pixels[j]);
                        if (c.a < 200)
                            continue;
                        if (max({c.r, c.g, c.b}) - min({c.r, c.g, c.b}) > 42)
                            saturated++;
                        if (max({c.r, c.g, c.b}) < 68)
                            black++;
                    }
                    bool mono = saturated < 230 && black > 170;
                    for (int i = 0; i < 65536; i++) {
                        auto c = glass::tone(pixels[i]);
                        if (c.a < 1)
                            continue;
                        c = c * (255.f / c.a);
                        float lum = (c.r * .21f + c.g * .72f + c.b * .07f) / 255.f;
                        float chroma = (max({c.r, c.g, c.b}) - min({c.r, c.g, c.b})) / 255.f;
                        float mask = glass::sat((lum - .55f) / .25f) * glass::sat((.3f - chroma) / .14f);
                        auto base = glass::mix({32, 36, 54, 255}, {59, 68, 88, 255}, 1 - (i / 256) / 255.f);
                        auto glow = glass::lens()[i].glint;
                        auto ink = mono ? glass::mix(glass::white, base, glass::sat((lum - .20f) / .60f))
                                        : glass::mix(c, base, .90f * mask);
                        ink = glass::mix(ink, glass::white, glow * .40f);
                        pixels[i] = ink.pixel(glass::ch(pixels[i], 24) / 255.f);
                    }
                }
            }
            return pixels;
        }
        // 旧版缓存中的同一个系统空白图标，改为按应用名称排印的彩色字标。
        if (a.name.find_first_of(L"/\\:") == wstring::npos) {
            ifstream f(dataDir / L"tex" / (a.name + L"_120_v4.rgba"), ios::binary);
            if (f.read((char *)pixels.data(), 57600)) {
                static vector<UINT32> generic = []() {
                    vector<UINT32> v(120 * 120);
                    ifstream f(dataDir / L"tex" / L"Application Verifier (X64)_120_v4.rgba", ios::binary);
                    if (!f.read((char *)v.data(), 57600))
                        v.clear();
                    return v;
                }();
                if (generic.empty() || !equal(generic.begin(), generic.end(), pixels.begin())) {
                    pixels.resize(14400);
                    return pixels;
                }
            }
        }
        return {};
    }
    int mipBudget = 3;
    UINT refreshHz = 60;
    unsigned long long drawStamp = 0;
    map<wstring, unsigned long long> lastDraw;
    ComPtr<IDXGIAdapter3> memoryAdapter;
    ULONGLONG nextBudget=0;
    int profile = 1;
    size_t iconLimit = 116,capacityLimit=116;
    void budget() {
        auto stamp=GetTickCount64();
        if(stamp>=nextBudget){
            nextBudget=stamp+5000;
            MEMORYSTATUSEX sys={sizeof(sys)};
            DXGI_QUERY_VIDEO_MEMORY_INFO local{};
            bool pressure=GlobalMemoryStatusEx(&sys)&&sys.dwMemoryLoad>=88;
            if(memoryAdapter&&SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&local))&&local.Budget)
                pressure|=local.CurrentUsage>local.Budget*9/10;
            iconLimit = pressure ? min(capacityLimit, size_t(48))
                                 : profile == 0 ? min(capacityLimit, size_t(64))
                                 : profile == 1 ? min(capacityLimit, size_t(96)) : capacityLimit;
            if (pressure)
                tiles.clear();
        }
        if (icons.size() > iconLimit + 24) {
            vector<pair<unsigned long long, wstring>> order;
            for (auto &[key, image] : icons)
                order.emplace_back(lastDraw[key], key);
            sort(order.begin(), order.end());
            for (auto &[last, k] : order) {
                if (icons.size() <= iconLimit || last == drawStamp)
                    break;
                icons.erase(k);
                atlas.erase(k);
                lastDraw.erase(k);
            }
        }
        if (labels.size() > 920)
            labels.clear();
    }
    void cacheMip(const wstring &name, bool tiny) {
        auto b = icons.find(name);
        if (b == icons.end() || !b->second || b->second->GetPixelSize().width != 256)
            return;
        auto &slot = atlas[name];
        if (slot.source.Get() != b->second.Get()) {
            slot = AtlasItem{};
            slot.source = b->second;
        }
        auto &out = tiny ? slot.smallArt : slot.medium;
        if (!out)
            out = mip(b->second, tiny ? 64 : 128);
    }
#include "tiles77.inl"
    void icon(const App &a, float x, float y, float size, float alpha,
              const D2D1_MATRIX_4X4_F *projection = nullptr, float dx = 0, float dy = 0) {
        lastDraw[a.name] = drawStamp;
        if (!icons.contains(a.name))
            icons[a.name] = loadIcon(a);
        auto &b = icons.at(a.name);
        auto box = centered(x, y, size, size);
        if (b) {
            auto &item = atlas[a.name];
            if (item.source.Get() != b.Get()) {
                item = AtlasItem{};
                item.source = b;
            }
            if (projection && radiusPC == 24 && iconStyle == 0 && (abs(dx) + abs(dy) > .02f)) {
                if (!item.checked) {
                    item.checked = true;
                    error_code ec;
                    if (!glass::alternative(a)) {
                        {
                            vector<UINT32> pixels(2 * 65536);
                            if (tile::load(glass::layersFor(a),pixels)) {
                                item.plate = bitmap(256, 256, pixels.data());
                                item.mark = bitmap(256, 256, pixels.data() + 65536);
                            }
                        }
                    }
                }
                if (item.plate && item.mark) {
                    dc->DrawBitmap(item.plate.Get(), &box, clamp1(alpha), D2D1_INTERPOLATION_MODE_LINEAR,
                                   nullptr, projection);
                    auto inner = centered(x + dx, y + dy, size, size);
                    dc->DrawBitmap(item.mark.Get(), &inner, clamp1(alpha), D2D1_INTERPOLATION_MODE_LINEAR,
                                   nullptr, projection);
                    return;
                }
            }
            auto source = b;
            if (size * unit <= (software ? 136 : 116) && b->GetPixelSize().width == 256) {
                bool smallArt = size * unit <= 60;
                auto &cached = smallArt ? item.smallArt : item.medium;
                if (!cached && mipBudget > 0) {
                    --mipBudget;
                    cached = mip(b, smallArt ? 64 : 128);
                }
                if (cached)
                    source = cached;
            }
            dc->DrawBitmap(source.Get(), &box, clamp1(alpha),
                           projection || (software && source.Get() != b.Get()) ? D2D1_INTERPOLATION_MODE_LINEAR
                                      : D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,
                           nullptr, projection);
        } else if (!a.name.empty()) {
            // A newly discovered Dock icon starts at 2% scale before its bitmap is ready.
            // At that size the placeholder's font rounds to zero, which DirectWrite rejects.
            if (size < 3.f)
                return;
            wstring name = a.name.starts_with(L"Adobe ") ? a.name.substr(6) : a.name;
            wstring mark = name.substr(0, 1);
            auto split = name.find(L' ');
            if (split < name.size() - 1 && name[split + 1] >= 'A' && name[split + 1] <= 'Z')
                mark += name[split + 1];
            if (name.starts_with(L"Premiere"))
                mark = L"Pr";
            if (name.starts_with(L"After Effects"))
                mark = L"Ae";
            unsigned tint = 0;
            for (auto chr : name)
                tint = tint * 31 + unsigned(chr);
            tint %= 5;
            if (mark == L"Ae" || mark == L"Pr")
                tint = 0;
            constexpr UINT light[] = {0x785de8, 0x3980ee, 0x3174bb, 0x17afba, 0xe57285};
            constexpr UINT dark[] = {0x251e76, 0x283e9a, 0x123769, 0x096772, 0x983b70};
            gradient(box, size * .235f, light[tint], dark[tint], alpha, alpha, true);
            dc->DrawBitmap(glint.Get(), box, alpha);
            text(mark, x, y - size * .018f, int(size), int(size), int(size * .46f), alpha, 600);
        }
    }
    IDWriteTextLayout *layout(const wstring &s, int widthD, int heightD, int size, int weight) {
        if (labels.size() > 1000)
            labels.clear();
        auto &l = labels[{s, widthD, heightD, size, weight}];
        if (!l) {
            ComPtr<IDWriteTextFormat> fm;
            bool chinese = any_of(s.begin(), s.end(), [](wchar_t c) { return c >= 0x3400 && c < 0xa000; });
            check(dw->CreateTextFormat(chinese ? L"Microsoft YaHei UI" : L"Segoe UI Variable Text", nullptr,
                                       DWRITE_FONT_WEIGHT(weight), DWRITE_FONT_STYLE_NORMAL,
                                       DWRITE_FONT_STRETCH_NORMAL, size, L"zh-CN", &fm));
            fm->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            fm->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            fm->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            ComPtr<IDWriteInlineObject> more;
            dw->CreateEllipsisTrimmingSign(fm.Get(), &more);
            DWRITE_TRIMMING trim = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            fm->SetTrimming(&trim, more.Get());
            check(dw->CreateTextLayout(s.c_str(), UINT32(s.size()), fm.Get(), float(widthD), float(heightD),
                                       &l));
        }
        return l.Get();
    }
    void text(const wstring &s, float x, float y, int w, int h, int size, float alpha = 1, int weight = 400,
              bool shade = false, float strength = .26f) {
        if (s.empty() || alpha <= .001f || size <= 0 || w <= 0 || h <= 0)
            return;
        auto l = layout(s, w, h, size, weight);
        P p = {x - w * .5f, y - h * .5f};
        if (shade)
            dc->DrawTextLayout({p.x, p.y + .8f}, l, color(0x001020, alpha * strength),
                               D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
        dc->DrawTextLayout(p, l, color(0xffffff, alpha), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }
    void begin(float op = 1, bool withUI = false) {
        if (withUI && !uiFrame)
            uiFrame = target(width, height);
        dc->SetTarget(withUI ? uiFrame.Get() : screen.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Scale(unit, unit));
        dc->Clear(ColorF(0u, 0.f));
        if (op < 1) {
            float zoom = 1 + .045f * (1 - op);
            dc->DrawBitmap(wall.Get(), centered(W / 2, H / 2, W * zoom, H * zoom), systemBlur ? .58f : 1.f);
            roundBox(RectF(0, 0, W, H), 0, 0x071328, (1 - op) * .28f);
        } else
            dc->DrawBitmap(wall.Get(), RectF(0, 0, W, H), systemBlur ? .58f : 1.f);
    }
    // 弹层取得已经完成的网格或打开的文件夹，不能递归采样自己。
    void blurUI() {
        check(dc->EndDraw());
        if (!uiDown) {
            uiDown = target(UINT(W * .48f), UINT(H * .48f));
            uiFrost = target(UINT(W * .48f), UINT(H * .48f));
        }
        dc->SetTarget(uiDown.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Identity());
        auto size = uiDown->GetSize();
        dc->Clear(ColorF(0x12233d));
        dc->DrawBitmap(uiFrame.Get(), RectF(0, 0, size.width, size.height));
        check(dc->EndDraw());
        dc->SetTarget(uiFrost.Get());
        dc->BeginDraw();
        ComPtr<ID2D1Effect> blur;
        check(dc->CreateEffect(CLSID_D2D1GaussianBlur, &blur));
        blur->SetInput(0, uiDown.Get());
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, 11.5f * softness);
        blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        dc->DrawImage(blur.Get());
        check(dc->EndDraw());
        dc->SetTarget(screen.Get());
        liquid.source(uiDown, true, true, true);
        liquid.source(uiFrost, true, true);
    }
    void beginUI(float dim, P offset, bool tray) {
        dc->SetTarget(screen.Get());
        dc->BeginDraw();
        dc->SetTransform(Mat::Translation(-offset.x, -offset.y) * Mat::Scale(unit, unit));
        dc->Clear(ColorF(0u, 0.f));
        if (!tray) {
            dc->DrawBitmap(uiFrame.Get(), RectF(0, 0, W, H));
            if (dim > 0)
                dc->DrawBitmap(uiFrost.Get(), RectF(0, 0, W, H), .26f * dim);
            roundBox(RectF(0, 0, W, H), 0, 0x040b21, dim * .34f);
        }
    }
    // DWrite 控件标签使用独立的排版缓存，避免影响居中显示的应用名称。
    void caption(wstring s, float x, float y, float span, int size, float alpha, int weight = 400,
                 UINT rgb = 0xffffff, int align = 0) {
        if (alpha <= .001f || s.empty())
            return;
        auto l = layout(s, int(span), size * 2, size, weight);
        DWRITE_TEXT_METRICS metrics = {};
        l->GetMetrics(&metrics);
        float at = align == 0 ? x : align < 0 ? x + metrics.width * .5f : x - metrics.width * .5f;
        dc->DrawTextLayout({at - int(span) * .5f, y - size}, l, color(rgb, alpha),
                           D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }
    void symbol(wchar_t code, float x, float y, int sz, float alpha = 1, UINT rgb = 0xffffff) {
        if (!code || alpha <= .001f)
            return;
        auto &l = symbols[{code, sz}];
        if (!l) {
            ComPtr<IDWriteTextFormat> f;
            check(dw->CreateTextFormat(L"Segoe Fluent Icons", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, float(sz),
                                       L"en-US", &f));
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            check(dw->CreateTextLayout(&code, 1, f.Get(), 48, 48, &l));
        }
        dc->DrawTextLayout({x - 24, y - 24}, l.Get(), color(rgb, alpha), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }
    void backgrounds() {
        if (swatch[0])
            return;
        constexpr int widthPx = 180, heightPx = 110;
        vector<UINT32> out(widthPx * heightPx);
        for (int j = 0; j < 4; j++) {
            for (int i = 0; i < int(out.size()); i++) {
                using namespace glass;
                float x = (i % widthPx + .5f) / widthPx, y = (i / widthPx + .5f) / heightPx;
                float dx = max(0.f, abs(x - .5f) * widthPx - widthPx / 2 + 22),
                      dy = max(0.f, abs(y - .5f) * heightPx - heightPx / 2 + 22);
                float a = sat(22.5f - hypotf(dx, dy));
                auto field = [](float t) { return expf(-t * t); };
                Tone c{};
                if (j == 0 || j == 1) {
                    c = mix({64, 164, 246, 255}, {205, 216, 255, 255}, y + x * .29f);
                    c = mix(c, {253, 179, 206, 255}, field(2 * (x - .88f)) * field(3 * (y - .43f)));
                    c = mix(c, {38, 94, 176, 255}, sat((y - .55f + .18f * sinf(4 * x + 2)) * 11 + .40f));
                    c = mix(c, {44, 201, 190, 255}, sat((y - .80f + .15f * cosf(4 * x + 2)) * 9 + .5f));
                    if (j == 1)
                        c = mix(c * .55f, {14, 22, 65, 255}, .19f + .32f * x);
                } else if (j == 2) {
                    c = mix({37, 159, 210, 255}, {242, 121, 175, 255}, x);
                    c = mix(c, {91, 70, 183, 255}, sat(12 * (y - .59f + .21f * x + .14f * sinf(5 * x + 2))));
                    c = mix(c, {32, 32, 102, 255}, sat(10 * (y - .78f + .22f * x + .16f * cosf(4 * x))));
                } else {
                    c = mix({125, 164, 199, 255}, {207, 190, 222, 255}, .57f * x + .43f * y);
                    for (int n = 0; n < 3; n++) {
                        float d = hypotf((x - .21f - n * .27f) * 1.64f, y - .82f + n * .22f) - .43f;
                        c = mix(c, {239, 249, 255, 255}, sat(-d * 16) * .13f + field(d * 45) * .47f);
                        c = c * (1 - .12f * field((d - .04f) * 9));
                    }
                }
                out[i] = c.pixel(a);
            }
            swatch[j] = bitmap(widthPx, heightPx, out.data());
        }
    }
    // A replacement blurs only the moving foreground. Keep the glass, outline
    // and hit geometry on the original target. No desktop capture or readback.
    struct SoftSwap {
        Bitmap texture;
        ComPtr<ID2D1Effect> filter;
        Mat base;
        Box rect{};
        P focus{};
        float scale = 1, zoom = 1;
        bool drawing = false, used = false;
    } soft;
    void soften(float sigma, Box area, P focus, float zoom) {
        if (sigma < .21f || soft.drawing)
            return;
        auto &s = soft;
        dc->GetTransform(&s.base);
        bool wide = area.right - area.left > 600;
        s.scale = min(s.base._11, software ? (wide ? .6f : 1.f) : (wide ? 1.15f : 1.65f));
        if (s.scale <= 0)
            return;
        UINT w = UINT(ceil((area.right - area.left) * s.scale)),
             h = UINT(ceil((area.bottom - area.top) * s.scale));
        if (!w || !h)
            return;
        if (!s.filter && FAILED(dc->CreateEffect(CLSID_D2D1GaussianBlur, &s.filter)))
            return;
        if (!s.texture || s.texture->GetPixelSize().width < w || s.texture->GetPixelSize().height < h) {
            auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, fmt());
            Bitmap temp;
            if (FAILED(dc->CreateBitmap(SizeU(w, h), nullptr, 0, &props, &temp)))
                return;
            s.texture = move(temp);
        }
        s.rect = area;
        s.focus = focus;
        s.zoom = zoom;
        s.filter->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, sigma * s.scale);
        s.filter->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION,
                           software ? D2D1_GAUSSIANBLUR_OPTIMIZATION_SPEED
                                    : D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED);
        dc->SetTarget(s.texture.Get());
        dc->Clear(ColorF(0u, 0.f));
        dc->SetTransform(Mat::Translation(-area.left, -area.top) * Mat::Scale(s.scale, s.scale));
        s.drawing = s.used = true;
    }
    void resolveSoft(Box clip) {
        auto &s = soft;
        if (!s.drawing)
            return;
        dc->SetTarget(screen.Get());
        dc->SetTransform(s.base);
        dc->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
        dc->SetTransform(Mat::Scale(1 / s.scale, 1 / s.scale) * Mat::Translation(s.rect.left, s.rect.top) *
                         Mat::Scale(s.zoom, s.zoom, s.focus) * s.base);
        s.filter->SetInput(0, s.texture.Get());
        dc->DrawImage(s.filter.Get());
        s.filter->SetInput(0, nullptr);
        dc->PopAxisAlignedClip();
        dc->SetTransform(s.base);
        s.drawing = false;
    }
    void end(float opacity) {
        check(dc->EndDraw());
        if (!soft.used && soft.texture)
            soft = {};
        soft.used = false;
        budget();
        if (chain) {
            check(chain->Present(1, 0));
            if (lastOpacity != clamp1(opacity)) {
                lastOpacity = clamp1(opacity);
                check(fade->SetOpacity(lastOpacity));
                check(comp->Commit());
            }
        }
    }
    // 用同一套绘制代码离屏验收布局，不截取用户桌面。
    void writeFrame(HANDLE stream) {
        Bitmap copy;
        auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, fmt());
        check(dc->CreateBitmap(SizeU(width, height), nullptr, 0, &props, &copy));
        check(copy->CopyFromBitmap(nullptr, screen.Get(), nullptr));
        D2D1_MAPPED_RECT m;
        check(copy->Map(D2D1_MAP_OPTIONS_READ, &m));
        DWORD n;
        if (m.pitch == width * 4) {
            if (!WriteFile(stream, m.bits, m.pitch * height, &n, nullptr))
                throw E_FAIL;
        } else
            for (UINT y = 0; y < height; y++)
                if (!WriteFile(stream, m.bits + y * m.pitch, width * 4, &n, nullptr))
                    throw E_FAIL;
        check(copy->Unmap());
    }
    void png(const fs::path &p) {
        Bitmap copy;
        auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, fmt());
        check(dc->CreateBitmap(SizeU(width, height), nullptr, 0, &props, &copy));
        check(copy->CopyFromBitmap(nullptr, screen.Get(), nullptr));
        D2D1_MAPPED_RECT mapData;
        check(copy->Map(D2D1_MAP_OPTIONS_READ, &mapData));
        ComPtr<IWICStream> stream;
        check(wic->CreateStream(&stream));
        check(stream->InitializeFromFilename(p.c_str(), GENERIC_WRITE));
        ComPtr<IWICBitmapEncoder> enc;
        check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc));
        check(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> frame;
        check(enc->CreateNewFrame(&frame, nullptr));
        check(frame->Initialize(nullptr));
        check(frame->SetSize(width, height));
        auto type = GUID_WICPixelFormat32bppBGRA;
        check(frame->SetPixelFormat(&type));
        check(frame->WritePixels(height, mapData.pitch, mapData.pitch * height, mapData.bits));
        copy->Unmap();
        check(frame->Commit());
        check(enc->Commit());
    }
};
