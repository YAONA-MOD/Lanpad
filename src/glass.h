#pragma once
#include "icon_source.h"
#include <thread>
#include <atomic>
#include "tile_cache.h"
// 生成时保留源文件，渲染只需上传一次预乘 BGRA 贴图。
namespace glass {
constexpr int N = 256;
inline float sat(float x) {
    return clamp(x, 0.f, 1.f);
}
inline float sq(float x) {
    return x * x;
}
inline float ch(UINT32 c, int offset) {
    return float((c >> offset) & 255);
}
struct Tone {
    float r, g, b, a;
    Tone operator+(Tone o) const { return {r + o.r, g + o.g, b + o.b, a + o.a}; }
    Tone operator-(Tone o) const { return {r - o.r, g - o.g, b - o.b, a - o.a}; }
    Tone operator*(float k) const { return {r * k, g * k, b * k, a * k}; }
    unsigned pixel(float alpha) const {
        // 预乘前限制透明度，避免高光超过 1 后污染相邻的 BGRA 通道。
        alpha = sat(alpha);
        auto component = [&](float v) { return unsigned(clamp(v, 0.f, 255.f) * alpha + .5f); };
        return (component(255) << 24) | (component(r) << 16) | (component(g) << 8) | component(b);
    }
};
Tone tone(UINT32 c) {
    return {ch(c, 16), ch(c, 8), ch(c, 0), ch(c, 24)};
}
Tone mix(Tone a, Tone b, float k) {
    return a + (b - a) * sat(k);
}
constexpr Tone white{255, 255, 255, 255};
Tone sample(const IconPixels &img, float x, float y) {
    if (x < -.5f || x > img.w - .5f || y < -.5f || y > img.h - .5f)
        return {};
    x = clamp(x, 0.f, float(img.w - 1));
    y = clamp(y, 0.f, float(img.h - 1));
    int i = int(x), j = int(y), k = min(i + 1, img.w - 1), l = min(j + 1, img.h - 1);
    auto at = [&](int u, int v) { return tone(img.pixels[v * img.w + u]); };
    return mix(mix(at(i, j), at(k, j), x - i), mix(at(i, l), at(k, l), x - i), y - j);
}
// 小图用 4×4 邻域三次插值，保留细线和透明边缘。
Tone cubicSample(const IconPixels &img, float x, float y) {
    if (x < -.5f || x > img.w - .5f || y < -.5f || y > img.h - .5f)
        return {};
    int u = int(floorf(x)), v = int(floorf(y));
    auto cubic = [](Tone a, Tone b, Tone c, Tone d, float f) {
        return b + ((c - a) + ((a * 2 - b * 5 + c * 4 - d) + (b * 3 - a - c * 3 + d) * f) * f) * (.5f * f);
    };
    Tone rows[4];
    for (int j = 0; j < 4; j++) {
        auto at = [&](int i) {
            return tone(img.pixels[clamp(v + j - 1, 0, img.h - 1) * img.w + clamp(u + i, 0, img.w - 1)]);
        };
        rows[j] = cubic(at(-1), at(0), at(1), at(2), x - u);
    }
    return cubic(rows[0], rows[1], rows[2], rows[3], y - v);
}
// 连续圆角的超椭圆蒙版，边缘折射随入射角渐变。所有应用共用同一份光照表。
struct Light {
    float alpha, glint, shade;
};
const vector<Light> &lens() {
    static const auto data = []() {
        vector<Light> result(N * N);
        for (int i = 0; i < N * N; i++) {
            float x = ((i % N) + .5f) / 128 - 1, y = ((i / N) + .5f) / 128 - 1;
            constexpr float n = 4.65f;
            float d = 1 - powf(powf(abs(x), n) + powf(abs(y), n), 1 / n);
            float side = sat(.5f - .34f * y - .19f * x);
            float glint = .11f * sq(sat(.5f - .54f * y - .18f * x)) +
                          (.17f + .48f * side) * expf(-sq((d - .011f) / .010f)) +
                          .085f * expf(-sq((d - .033f) / .04f)) * side +
                          .18f * expf(-sq((d - .018f) / .009f)) * sat(y);
            float shade = .085f * sat(.5f + .52f * y) + .10f * expf(-sq((d - .036f) / .030f)) * (1 - side);
            result[i] = {sat(d * 122 + .50f), glint, shade};
        }
        return result;
    }();
    return data;
}
// 高光只使用仍然透明的那部分，沿左上角渐变到白色，避免硬截断。
inline UINT32 folderPixel(int i) {
    auto l = lens()[i];
    float t = (i % N + i / N) / float(2 * (N - 1));
    float base = .41f + .22f * (1 - t);
    float reflection = sat(l.glint * 1.12f);
    float opacity = l.alpha * lerp(base, 1.f, reflection);
    auto c = mix({225, 244, 255, 255}, {158, 166, 215, 255}, t);
    return mix(c, white, l.glint).pixel(opacity);
}
vector<UINT32> finish(const IconPixels &src, vector<UINT32> *layers = nullptr) {
    bool isTiny = src.extent() < 96;
    bool full = src.solid() && src.extent() >= 60;
    if (layers && !full)
        layers->resize(2 * N * N);
    Tone total = {};
    float weight = 0;
    for (auto p : src.pixels) {
        auto c = tone(p);
        if (c.a < 220)
            continue;
        float w = 1 + abs(c.r - c.b) / 80 + abs(c.g - c.b) / 85;
        total = total + c * w;
        weight += w;
    }
    Tone ink = weight > 0 ? total * (1 / weight) : Tone{48, 115, 239, 255};
    bool light = ink.r + ink.g + ink.b > 590;
    float chroma = max({ink.r, ink.g, ink.b}) - min({ink.r, ink.g, ink.b});
    Tone tint = light ? mix({30, 39, 59, 255}, ink, .15f) : mix(white, ink, .06f + .085f * sat(chroma / 145));
    float coverage = 0, mx = 0, my = 0;
    for (int y = src.t; y < src.b; y++)
        for (int x = src.l; x < src.r; x++) {
            float w = ch(src.pixels[y * src.w + x], 24) / 255.f;
            coverage += w;
            mx += w * x;
            my += w * y;
        }
    float centerX = (src.l + src.r - 1) * .5f, centerY = (src.t + src.b - 1) * .5f;
    if (!full && coverage > 0) {
        float cap = src.extent() * .042f;
        centerX += clamp((mx / coverage - centerX) * .53f, -cap, cap);
        centerY += clamp((my / coverage - centerY) * .53f, -cap, cap);
    }
    float density = coverage / max(1, src.extent() * src.extent());
    float visual = clamp(.765f + (.54f - density) * .18f, .695f, .825f);
    auto &mask = lens();
    vector<UINT32> out(N * N);
    float sx = (src.r - src.l) / (full ? N * 1.015f : N * visual),
          sy = (src.b - src.t) / (full ? N * 1.015f : N * visual);
    if (!full)
        sx = sy = max(sx, sy) * (isTiny ? 1.065f : 1.f);
    for (int i = 0; i < N * N; i++) {
        auto L = mask[i];
        if (L.alpha == 0)
            continue;
        float x = (i % N + .5f) / N - .5f, y = (i / N + .5f) / N - .5f;
        float u = centerX + x * N * sx, v = centerY + y * N * sy;
        auto p = isTiny ? cubicSample(src, u, v) : sample(src, u, v);
        Tone base = full ? ink : mix(tint, ink, sat(.52f + y + .31f * x) * .128f);
        if (!full)
            base = mix(base, white, .108f * expf(-4 * sq(x + .24f) - 6 * sq(y + .42f)));
        if (!full && p.a < 250)
            base = base * (1 - .12f * sample(src, u, v - 5 * sy).a / 255);
        auto original = p + base * (1 - p.a / 255);
        auto blur = (sample(src, u - 1.25f, v) + sample(src, u + 1.25f, v) + sample(src, u, v - 1.25f) +
                     sample(src, u, v + 1.25f)) *
                    .25f;
        // 对源图的明暗边缘做小幅补偿，避免透明边缘出现黑线。
        auto color = original + (original - blur - base * (1 - blur.a / 255)) * (isTiny ? .31f : .23f);
        color = mix(color * (1 - L.shade), white, L.glint);
        out[i] = color.pixel(L.alpha);
        if (layers && !full) {
            (*layers)[i] = mix(base * (1 - L.shade), white, L.glint).pixel(L.alpha);
            float a = sat(p.a / 255);
            if (a > .001f)
                (*layers)[i + N * N] = mix(p * ((1 - L.shade) / a), white, L.glint).pixel(L.alpha * a);
        }
    }
    return out;
}
#include "iconfx.inl"
fs::path cache(const App &a) {
    unsigned long long hash = 14695981039346656037ull;
    for (wchar_t c : a.name + L"|" + a.target)
        hash = (hash ^ c) * 1099511628211ull;
    return dataDir / L"Glass" / (to_wstring(hash) + L".bgra");
}
fs::path custom(const App &a) {
    auto path = cache({a.name, L"custom"});
    return path.replace_extension(L".custom");
}
bool storePixels(fs::path path, const vector<UINT32> &pixels) {
    error_code ec;
    fs::create_directories(path.parent_path(), ec);
    auto tmp = path;
    tmp += L".tmp";
    ofstream f(tmp, ios::binary);
    auto compact = tile::automatic(path) ? tile::pack(pixels) : vector<BYTE>{};
    if (compact.empty())
        f.write((const char *)pixels.data(), pixels.size() * 4);
    else
        f.write((const char *)compact.data(),compact.size());
    f.close();
    return f.good() && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
bool write(const App &a, const vector<UINT32> &pixels, bool user = false) {
    return storePixels(user ? custom(a) : cache(a), pixels);
}
fs::path layersFor(const App &a) {
    return cache(a).replace_extension(L".layers");
}
wstring product(wstring s) {
    auto pos = s.find_last_of(L" ");
    if (pos == wstring::npos || pos < 5)
        return {};
    auto suffix = s.substr(pos + 1);
    if (suffix.empty() || suffix.size() > 10 || !iswdigit(suffix.front()) || !iswdigit(suffix.back()))
        return {};
    for (auto ch : suffix)
        if (!iswdigit(ch) && ch != '.')
            return {};
    if (!suffix.starts_with(L"20") && suffix.find(L'.') == wstring::npos)
        return {};
    return lower(s.substr(0, pos));
}
wstring quality(const IconPixels &src) {
    if (src.extent() < 16)
        return L"缺少原图";
    if (src.extent() < 96)
        return L"低分辨率";
    if (min(src.r - src.l, src.b - src.t) < src.extent() / 4)
        return L"比例异常";
    int transitions = 0, sharp = 0;
    for (int y = max(1, src.t); y < src.b; y++)
        for (int x = max(1, src.l); x < src.r; x++) {
            int i = y * src.w + x;
            auto a = tone(src.pixels[i]);
            for (int n : {i - 1, i - src.w}) {
                auto delta = a - tone(src.pixels[n]);
                float g = max({abs(delta.r), abs(delta.b), abs(delta.g), abs(delta.a)});
                if (g > 16)
                    transitions++;
                if (g > 55)
                    sharp++;
            }
        }
    if (transitions < 20)
        return L"细节异常";
    return sharp * 28 < transitions ? L"边缘偏软" : L"";
}
atomic<int> currentSet{0};
atomic<bool> automaticAI{false};
fs::path setPath(const App &a, int slot) {
    return dataDir / L"IconSets" / to_wstring(slot) / custom(a).filename();
}
fs::path upscalePath(const App &a) {
    return cache(a).replace_extension(L".x2");
}
bool alternative(const App &a) {
    error_code ec;
    int slot = currentSet.load();
    return fs::exists(custom(a), ec) || (slot && fs::exists(setPath(a, slot), ec)) ||
           (automaticAI && fs::exists(upscalePath(a), ec));
}
int refresh(const Catalog &cat, bool force, const set<wstring> &skip = {}, const set<wstring> &only = {}) {
    error_code ec;
    auto base = dataDir / L"Glass";
    fs::create_directories(base, ec);
    bool upgrade = !fs::exists(base / L"v5.ready", ec);
    if (only.empty() && !fs::exists(base / L"packed53.ready", ec)) {
        // Migrate generated images only, after a successful read. Leave user art intact.
        bool complete = true;
        for (fs::directory_iterator it(base,ec), end; !ec && it!=end; it.increment(ec)) {
            auto file=it->path();
            if (!tile::automatic(file) || file.stem().wstring().find_first_not_of(L"0123456789")!=wstring::npos ||
                (GetFileAttributesW(file.c_str()) & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))) continue;
            auto size=file.extension()==L".layers"?131072u:65536u;
            if(it->file_size(ec)!=size*4)continue;
            vector<UINT32> pixels(size);
            if(!tile::load(file,pixels)||!storePixels(file,pixels))complete=false;
            Sleep(2);
        }
        if(complete && !ec)atomicWrite(base/L"packed53.ready",L"1");
    }
    if (only.empty()) {
        set<fs::path> active;
        for(auto &[key,app]:cat.apps) active.insert(cache(app).stem());
        for(fs::directory_iterator it(base,ec),end; !ec && it!=end; it.increment(ec)){
            auto file=it->path();
            if(!tile::automatic(file)||active.contains(file.stem()) ||
               file.stem().wstring().find_first_not_of(L"0123456789")!=wstring::npos ||
               (GetFileAttributesW(file.c_str())&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))continue;
            auto when=it->last_write_time(ec);
            if(!ec && fs::file_time_type::clock::now()-when>chrono::hours(24*30))fs::remove(file,ec);
        }
    }
    map<wstring, wstring> report;
    for (auto &row : lines(base / L"quality.tsv")) {
        auto v = split(row, '\t');
        if (v.size() == 2)
            report[v[0]] = v[1];
    }
    int count = 0;
    for (auto &[k, a] : cat.apps) {
        if (skip.contains(k) || (!only.empty() && !only.contains(k)))
            continue;
        if (!a.packaged && (PathIsUNCW(a.target.c_str()) || missing(a.target))) {
            report.erase(k);
            continue;
        }
        if (fs::exists(custom(a), ec)) {
            report.erase(k);
            continue;
        }
        auto path = cache(a);
        auto bytes=fs::file_size(path,ec);
        if (!upgrade && !force && !ec && bytes>8 && bytes<=N*N*4) {
            auto age = fs::last_write_time(path, ec);
            if (a.packaged || PathIsUNCW(a.target.c_str()) || fs::last_write_time(a.target, ec) <= age)
                continue;
        }
        auto src = extractArt(a);
        auto problem = quality(src);
        auto family = product(a.name);
        if (!problem.empty() && !family.empty()) {
            for (auto &[id, sibling] : cat.apps) {
                if (id == k || skip.contains(id) || product(sibling.name) != family)
                    continue;
                auto alt = extractArt(sibling);
                if (alt.extent() >= 144 && quality(alt).empty()) {
                    src = move(alt);
                    problem.clear();
                    break;
                }
            }
        }
        if (!problem.empty())
            report[k] = problem;
        else
            report.erase(k);
        if (src.extent() < 16)
            continue;
        vector<UINT32> layers;
        if (write(a, finish(src, &layers))) {
            if (src.extent() < 96) {
                auto enhanced = edge2x::upscale(src);
                if (enhanced.extent() > src.extent())
                    storePixels(upscalePath(a), finish(enhanced));
            } else
                fs::remove(upscalePath(a), ec);
            auto extra = layersFor(a);
            if (layers.empty())
                fs::remove(extra, ec);
            else if (!storePixels(extra, layers))
                fs::remove(extra, ec);
            count++;
        } else
            report[k] = L"缓存写入失败";
    }
    wstring summary;
    for (auto &[id, msg] : report)
        if (cat.apps.contains(id))
            summary += id + L"\t" + msg + L"\n";
    if (atomicWrite(base / L"quality.tsv", summary) && upgrade && only.empty())
        atomicWrite(base / L"v5.ready", L"5");
    return count;
}
constexpr UINT Done = WM_APP + 23;
atomic<bool> busy = false;
void asyncRefresh(HWND win, const Catalog &cat, bool force = false, const set<wstring> &skip = {},
                  const set<wstring> &only = {}) {
    if (busy.exchange(true))
        return;
    thread([win, copy = cat, force, skip, only] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        int n = 0;
        try {
            n = refresh(copy, force, skip, only);
        } catch (...) {
        }
        CoUninitialize();
        busy = false;
        PostMessageW(win, Done, n, only.empty() ? LPARAM(force) : 2);
    }).detach();
}
} // namespace glass
