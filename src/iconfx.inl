// 文件位于 glass 命名空间内。轻量卷积网络按 3×3 邻域预测四个子像素。
namespace edge2x {
#include "edge_weights.h"
IconPixels upscale(const IconPixels &art) {
    IconPixels dst;
    const int left = max(art.l - 2, 0), top = max(art.t - 2, 0);
    dst.w = 2 * (min(art.r + 2, art.w) - left);
    dst.h = 2 * (min(art.b + 2, art.h) - top);
    if (dst.w <= 0 || dst.h <= 0 || max(dst.w, dst.h) > 256)
        return art;
    dst.pixels.resize(dst.w * dst.h);
    for (int y = 0; y < dst.h; y += 2)
        for (int x = 0; x < dst.w; x += 2) {
            UINT32 pixels[9];
            for (int j = 0; j < 9; j++) {
                int u = clamp(x / 2 + left + j % 3 - 1, 0, art.w - 1),
                    v = clamp(y / 2 + top + j / 3 - 1, 0, art.h - 1);
                pixels[j] = art.pixels[u + v * art.w];
            }
            UINT32 out[4] = {};
            for (int shift : {24, 16, 8, 0}) {
                float mid = ch(pixels[4], shift), lo = mid, hi = mid;
                float hidden[32];
                copy_n(bias, 32, hidden);
                for (int j = 0; j < 9; j++) {
                    float p = ch(pixels[j], shift);
                    lo = min(lo, p);
                    hi = max(hi, p);
                    float v = (p - mid) / 255;
                    for (int h = 0; h < 32; h++)
                        hidden[h] += v * kernel[32 * j + h];
                }
                for (int k = 0; k < 4; k++) {
                    float residual = 0;
                    for (int h = 0; h < 32; h++)
                        residual += max(0.f, hidden[h]) * subpixel[h * 4 + k];
                    float value = clamp(mid + residual * 255, lo, hi);
                    if (shift < 24)
                        value = min(value, ch(out[k], 24));
                    out[k] |= unsigned(value + .5f) << shift;
                }
            }
            for (int k = 0; k < 4; k++)
                dst.pixels[(y + k / 2) * dst.w + x + k % 2] = out[k];
        }
    dst.measure();
    return dst;
}
} // namespace edge2x
float luminance(Tone c) {
    return (c.r * .22f + c.g * .70f + c.b * .08f) / 255.f;
}
constexpr UINT tints[] = {0x458fff, 0x9874ff, 0x24bea6, 0xff8074};
void recolor(vector<UINT32> &pixels, int style, int theme) {
    if (style == 1 && pixels.size() == N * N) {
        for (int i = 0; i < N * N; i++) {
            auto c = tone(pixels[i]);
            if (!c.a)
                continue;
            float alpha = c.a / 255;
            c = c * (1 / alpha);
            float y = (i / N + .5f) / N;
            c = mix(c, white, .026f + .052f * sq(1 - y));
            pixels[i] = mix(c, {214, 213, 232, 255}, .058f * y).pixel(alpha);
        }
        return;
    }
    if (style < 3 || pixels.size() != N * N)
        return;
    auto base = tone(0xff000000 | tints[clamp(theme, 0, 3)]);
    auto &mask = lens();
    // 探测底色，保留反白标志或深色笔画，透明模式让桌面颜色透过底板。
    Tone bg = {};
    for (int y : {38, 76, 128, 180, 217})
        for (int x : {19, 236})
            bg = bg + tone(pixels[256 * y + x]) * .10f;
    bool dark = luminance(bg) < .48f;
    for (int i = 0; i < N * N; i++) {
        auto c = tone(pixels[i]);
        if (!c.a)
            continue;
        auto l = mask[i];
        c = c * (255.f / c.a);
        c = (c - white * (255 * l.glint / 255)) * (1.f / max(.16f, (1 - l.glint) * (1 - l.shade)));
        if (style == 3) {
            pixels[i] = c.pixel(tone(pixels[i]).a / 255.f);
            continue;
        }
        float diff = max({abs(c.r - bg.r), abs(c.g - bg.g), abs(c.b - bg.b)}) / 255;
        float contrast = (luminance(c) - luminance(bg)) * (dark ? 1 : -1);
        float chroma = max({c.r, c.g, c.b}) - min({c.r, c.g, c.b});
        float bgChroma = max({bg.r, bg.g, bg.b}) - min({bg.r, bg.g, bg.b});
        float colorful = sat((chroma - bgChroma) / 90.f);
        float ink = sat(max({diff * 1.08f, contrast * 1.75f, colorful * .8f}) - .09f);
        ink = ink * ink * (3 - 2 * ink);
        float depth = float(i / N) / N;
        Tone bed = style == 4 ? mix({155, 197, 236, 255}, {51, 76, 125, 255}, depth)
                              : mix(base * .70f, base * .22f, depth);
        Tone pigment = style == 4 ? white : mix(white, base, .29f);
        auto rgb = mix(mix(bed, pigment, ink), white, l.glint * .75f);
        pixels[i] = rgb.pixel((tone(pixels[i]).a / 255.f) *
                              (style == 4 ? sat(.31f + .74f * ink + .8f * l.glint) : 1.f));
    }
}
struct Recipe {
    int zoom = 100, dx = 0, dy = 0, radius = 24, color = 0;
    bool ai = false;
};
vector<UINT32> compose(const IconPixels &source, const Recipe &cfg) {
    if (source.extent() < 1)
        return {};
    auto art = cfg.ai && source.extent() < 96 ? edge2x::upscale(source) : source;
    if (cfg.zoom == 100 && !cfg.dx && !cfg.dy && cfg.radius == 24 && !cfg.color)
        return finish(art);
    vector<UINT32> result(N * N);
    constexpr UINT palette[] = {0xf2f6ff, 0x152338, 0x3d88ed, 0x875ee6, 0x14ac97, 0xf27865};
    auto bg = tone(0xff000000 | palette[cfg.color]);
    float scale = art.extent() / (N * (art.solid() ? 1.01f : .77f) * cfg.zoom / 100);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float xx = x + .5f - 128, yy = y + .5f - 128;
            float radius = cfg.radius * 2.56f;
            float u = abs(xx) - 128 + radius, v = abs(yy) - 128 + radius;
            float sdf = hypotf(max(0.f, u), max(0.f, v)) + min(max(u, v), 0.f) - radius;
            if (sdf > .5f)
                continue;
            float a = (art.r + art.l - 1) * .5f + (xx - cfg.dx * 2.56f) * scale;
            float b = (art.b + art.t - 1) * .5f + (yy - cfg.dy * 2.56f) * scale;
            auto p = sample(art, a, b);
            auto rgb = p + bg * ((1 - p.a / 255) * (.997f - .12f * y / N));
            result[y * N + x] =
                mix(rgb, white, .065f * sat(.5f - yy / N) + .33f * expf(-sq(sdf + 1))).pixel(.5f - sdf);
        }
    return result;
}
