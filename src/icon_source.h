#pragma once
#include "catalog.h"
// 在本机取得 Shell 原图，排除 256 像素画布中只有一个 32 像素小图标的情况。
struct IconPixels {
    int w = 0, h = 0, l = 0, t = 0, r = 0, b = 0;
    vector<UINT32> pixels;
    int extent() const { return max(r - l, b - t); }
    void measure() {
        l = w;
        t = h;
        r = b = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                if ((pixels[y * w + x] >> 24) < 155)
                    continue;
                l = min(l, x);
                r = max(r, x + 1);
                t = min(t, y);
                b = max(b, y + 1);
            }
    }
    bool solid() const {
        int sx = (r - l) / 8, sy = (b - t) / 8;
        if (extent() < 1 || min(r - l, b - t) < extent() * .85)
            return false;
        int hits = 0;
        for (int x : {l + sx, r - 1 - sx})
            for (int y : {t + sy, b - 1 - sy})
                if ((pixels[y * w + x] >> 24) > 210)
                    hits++;
        return hits == 4;
    }
};
IconPixels shellArt(const wstring &itemPath, int edge = 256, bool thumbnail = false) {
    using Microsoft::WRL::ComPtr;
    IconPixels img;
    ComPtr<IShellItemImageFactory> item;
    if (FAILED(SHCreateItemFromParsingName(itemPath.c_str(), nullptr, IID_PPV_ARGS(&item))))
        return img;
    HBITMAP hb = nullptr;
    auto flags = thumbnail ? SIIGBF_RESIZETOFIT : edge == 256 ? SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK : SIIGBF_ICONONLY;
    if (FAILED(item->GetImage({edge, edge}, flags, &hb)))
        return img;
    BITMAP b = {};
    GetObjectW(hb, sizeof(b), &b);
    int limit = edge == 256 ? 2048 : edge;
    if (b.bmWidth > 0 && b.bmHeight > 0 && b.bmHeight <= limit && b.bmWidth <= limit) {
        img.w = b.bmWidth;
        img.h = b.bmHeight;
        img.pixels.resize(img.w * img.h);
        BITMAPINFO info = {};
        auto &head = info.bmiHeader;
        head.biSize = sizeof(head);
        head.biWidth = img.w;
        head.biHeight = -img.h;
        head.biPlanes = 1;
        head.biBitCount = 32;
        head.biCompression = BI_RGB;
        HDC h = CreateCompatibleDC(nullptr);
        GetDIBits(h, hb, 0, img.h, img.pixels.data(), &info, DIB_RGB_COLORS);
        DeleteDC(h);
        img.measure();
    }
    DeleteObject(hb);
    return img;
}
wstring localSource(const App &a) {
    using Microsoft::WRL::ComPtr;
    if (a.packaged || lower(fs::path(a.target).extension().wstring()) != L".lnk")
        return L"";
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
        FAILED(link.As(&file)) || FAILED(file->Load(a.target.c_str(), STGM_READ)))
        return L"";
    wchar_t path[32768] = {};
    int idx = 0;
    link->GetIconLocation(path, 32768, &idx);
    if (path[0]) {
        wchar_t expanded[32768] = {};
        ExpandEnvironmentStringsW(path, expanded, 32768);
        if (idx == 0 && !PathIsUNCW(expanded) && lower(fs::path(expanded).extension().wstring()) == L".ico")
            return expanded;
    }
    if (link->GetPath(path, 32768, nullptr, 0) == S_OK && !PathIsUNCW(path) &&
        lower(fs::path(path).extension().wstring()) == L".exe")
        return path;
    return L"";
}
// 仅清除连到边界的纯色黑白留边。图案内部的白色、渐变底或深色字标保持原样。
void trimMatte(IconPixels &art) {
    if (art.extent() < 64 || art.l != 0 || art.t != 0 || art.r != art.w || art.b != art.h)
        return;
    bool black = (art.pixels.front() & 0xffffff) < 0x050505;
    auto white = [black](UINT32 c) {
        if (black)
            return (c >> 24) == 255 && (c & 255) <= 4 && (c >> 8 & 255) <= 4 && (c >> 16 & 255) <= 4;
        return (c >> 24) == 255 && (c & 255) >= 251 && (c >> 8 & 255) >= 251 && (c >> 16 & 255) >= 251;
    };
    int inset = min(art.w, art.h) / 24, bright = 0;
    for (int y = 0; y < art.h; y++)
        for (int x = 0; x < art.w; x++) {
            auto c = art.pixels[y * art.w + x];
            if (!white(c)) {
                if (x < inset || y < inset || x >= art.w - inset || y >= art.h - inset)
                    return;
                if (abs(int(c & 255) - int(c >> 16 & 255)) > 54)
                    bright++;
            }
        }
    if (bright < art.w * art.h / 12)
        return;
    vector<int> stack{0};
    while (!stack.empty()) {
        int i = stack.back();
        stack.pop_back();
        if (!white(art.pixels[i]))
            continue;
        art.pixels[i] = 0;
        if (i % art.w)
            stack.push_back(i - 1);
        if (i % art.w != art.w - 1)
            stack.push_back(i + 1);
        if (i >= art.w)
            stack.push_back(i - art.w);
        if (i + art.w < int(art.pixels.size()))
            stack.push_back(i + art.w);
    }
    art.measure();
}
IconPixels extractArt(const App &a) {
    if (!a.packaged && (PathIsUNCW(a.target.c_str()) || missing(a.target)))
        return {};
    auto best = shellArt(a.shell());
    if (best.extent() < 150) {
        auto file = localSource(a);
        if (!file.empty()) {
            auto direct = shellArt(file);
            if (direct.extent() > best.extent())
                best = std::move(direct);
        }
    }
    if (best.extent() > 0 && best.extent() < 95) {
        // 低分辨率 Shell 预览可能带有贯穿整张画布的半透明占位框。
        for (int y = 0; y < best.h; y++)
            for (int x = 0; x < best.w; x++)
                if (x < best.l - 2 || y < best.t - 2 || x >= best.r + 2 || y >= best.b + 2)
                    best.pixels[best.w * y + x] = 0;
    }
    trimMatte(best);
    // A neutral, flat rounded foundation may surround a smaller opaque badge.
    if (best.solid() && best.extent() > 100 && best.r - best.l == best.b - best.t) {
        int margin = best.extent() / 10, mid = (best.l + best.r) / 2;
        auto bg = best.pixels[(best.t + margin) * best.w + mid];
        int hi = max({int(bg & 255), int(bg >> 8 & 255), int(bg >> 16 & 255)});
        int lo = min({int(bg & 255), int(bg >> 8 & 255), int(bg >> 16 & 255)});
        if (hi - lo < 12 && lo >= 221) {
            auto copy = best;
            bool safe = true;
            for (int y = best.t; y < best.b; y++)
                for (int x = best.l; x < best.r; x++) {
                    auto &c = copy.pixels[y * copy.w + x];
                    if ((c >> 24) < 240 ||
                        (min({int(c & 255), int(c >> 8 & 255), int(c >> 16 & 255)}) >= lo - 5 &&
                         max({int(c & 255), int(c >> 8 & 255), int(c >> 16 & 255)}) <= hi + 5))
                        c = 0;
                    else if (x < best.l + margin || y < best.t + margin || x >= best.r - margin ||
                             y >= best.b - margin)
                        safe = false;
                }
            if (safe) {
                copy.measure();
                if (copy.solid() && copy.extent() >= best.extent() * .44f)
                    best = move(copy);
            }
        }
    }
    return best;
}
