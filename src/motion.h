#pragma once
constexpr float OpenTime = .43f, FolderTime = .50f, PageTime = .45f, HoverTime = .275f;
float smooth(float t) {
    t = clamp1(t);
    return t * t * (3 - 2 * t);
}
float out(float t) {
    t = 1 - clamp1(t);
    return 1 - t * t * t;
}
// 闭式求解阻尼振子。每次改目标时从当前位置和当前速度出发，帧率变化不改变轨迹。
struct Motion {
    float bounce = 1, damping = 1;
    float from = 0, to = 0, duration = 0, v0 = 0;
    double start = -10;
    int kind = 0;
    pair<float, float> state(double t) const {
        if (duration <= 0 || t >= start + duration)
            return {to, 0};
        if (t <= start)
            return {from, v0};
        float s = float((t - start) / duration), delta = from - to;
        // 液滴的几何形变另有回弹。三次 Hermite 让任务中断时的速度连续。
        if (kind == 5) {
            float u = 1 - s;
            return {lerp(from, to, smooth(s)) + v0 * duration * s * u * u,
                    -delta * 6 * s * u / duration + v0 * u * (1 - 3 * s)};
        }
        if (kind == 2)
            return {lerp(from, to, smooth(s)), -delta * 6 * s * (1 - s) / duration};
        float decay = kind == 1 ? 9.4f : kind == 4 ? 7.9f : 7.60f;
        float w = kind == 1 ? 0 : kind == 3 ? 8.15f : kind == 4 ? 9.45f : 9.06f;
        if (w != 0) {
            w *= bounce;
            decay *= damping;
        }
        float p = delta, q = v0 * duration + decay * delta;
        float co = cosf(w * s), si = w ? sinf(w * s) / w : s;
        float raw = p * co + q * si, deriv = -p * w * w * si + q * co;
        float env = expf(-decay * s);
        float k = clamp1((s - .78f) / .22f), taper = 1 - smooth(k);
        return {to + env * raw * taper,
                env * ((deriv - decay * raw) * taper - raw * 6 * k * (1 - k) / .22f) / duration};
    }
    float value(double t) const { return state(t).first; }
    bool active(double t) const { return duration > 0 && t < start + duration; }
    void set(float x) {
        to = from = x;
        duration = v0 = 0;
        start = -10;
    }
    void go(float x, double t, float d, int shape = 0, float delay = 0) {
        auto current = state(t);
        from = current.first;
        to = x;
        v0 = current.second;
        duration = d;
        kind = shape;
        start = t + (abs(v0) < .001f ? delay : 0);
    }
};
float rubber(float x, float limit) {
    float diff = x - clamp(x, 0.f, limit);
    return x - diff + diff * .31f / (1 + abs(diff) * 2.3f);
}
