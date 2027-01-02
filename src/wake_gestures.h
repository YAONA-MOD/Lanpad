#pragma once
// Device-independent recognition. Coordinates are fractions of the touch surface.
// This code has no global input hooks and never synthesizes keyboard events.
namespace wake {
enum class Action { Off, Launcher, Find, Files, Settings, Hide };
enum Slot { Tap3, Tap4, Pinch, Up, Down, Pull, Wheel, TL, TR, BL, BR, Slots };
constexpr UINT Request = WM_APP + 216;
constexpr const wchar_t *names[] = {L"关闭", L"启动台", L"独立搜索", L"文件中转", L"设置", L"收起"};
inline const wchar_t *label(Action a) {
    return names[size_t(a)];
}
struct Options {
    array<Action, Slots> values{Action::Off, Action::Off,      Action::Off, Action::Off,
                                Action::Off, Action::Launcher, Action::Off};
    int sensitivity = 1, delay = 1;
    bool operator==(const Options &) const = default;
    static constexpr int delays[] = {250, 400, 600, 800};
    int dwell() const {
        return delays[delay];
    }
    float distance() const {
        return array{92.f, 72.f, 54.f}[sensitivity];
    }
    bool any(int begin, int end) const {
        for (int i = begin; i < end; i++)
            if (values[i] != Action::Off)
                return true;
        return false;
    }
    bool touch() const {
        return any(0, Pull);
    }
    bool corners() const {
        return any(TL, Slots);
    }
    int count(int first, int last) const {
        return int(
            count_if(values.begin() + first, values.begin() + last, [](Action v) { return v != Action::Off; }));
    }
    static int choices(int slot) {
        return slot == Up || slot == Down ? 6 : 5;
    }
    wstring encode() const {
        wstring buf = L"1";
        for (auto v : values)
            buf += wchar_t('0' + int(v));
        return buf + wchar_t('0' + sensitivity) + wchar_t('0' + delay) + L"\n";
    }
    static Options decode(const wstring &line) {
        Options opt;
        if (line.size() != Slots + 3 || line[0] != L'1')
            return {};
        for (int i = 0; i < Slots; i++) {
            int n = line[1 + i] - '0';
            if (n < 0 || n >= choices(i))
                return {};
            opt.values[i] = Action(n);
        }
        opt.sensitivity = line[Slots + 1] - '0';
        opt.delay = line[Slots + 2] - '0';
        if (unsigned(opt.sensitivity) > 2 || unsigned(opt.delay) > 3)
            return {};
        return opt;
    }
};
struct Corners {
    int candidate = -1;
    bool latched = true;
    double since = 0;
    // Enter at the outermost 3 pixels, re-arm only after leaving a 20 px region.
    static int at(POINT pt, const RECT &rect, int size) {
        if (!PtInRect(&rect, pt))
            return -1;
        bool left = pt.x - rect.left < size, top = pt.y - rect.top < size;
        if ((!left && rect.right - pt.x > size) || (!top && rect.bottom - pt.y > size))
            return -1;
        return TL + int(!left) + 2 * int(!top);
    }
    Action sample(POINT pt, const RECT &rect, double time, const Options &opt, bool blocked) {
        int edge = at(pt, rect, 3);
        if (at(pt, rect, 20) < 0) {
            latched = false;
            candidate = -1;
            return {};
        }
        if (blocked) {
            latched = true;
            candidate = -1;
            return {};
        }
        if (latched || edge < 0 || opt.values[edge] == Action::Off) {
            candidate = -1;
            return {};
        }
        if (edge != candidate) {
            candidate = edge;
            since = time;
            return {};
        }
        if ((time - since) * 1000 < opt.dwell())
            return {};
        latched = true;
        candidate = -1;
        return opt.values[edge];
    }
};
struct Contact {
    unsigned id = 0;
    float x = 0, y = 0;
};
struct Frame {
    array<Contact, 5> contacts{};
    unsigned n = 0;
    bool reject = false;
    void add(Contact point) {
        for (unsigned i = 0; i < n; ++i)
            if (contacts[i].id == point.id) {
                reject = true;
                return;
            }
        if (n < contacts.size())
            contacts[n++] = point;
        else
            reject = true;
    }
    Contact center() const {
        Contact c;
        for (unsigned i = 0; i < n; ++i) {
            c.x += contacts[i].x;
            c.y += contacts[i].y;
        }
        if (n) {
            c.x /= n;
            c.y /= n;
        }
        return c;
    }
    float radius() const {
        auto c = center();
        float r = 0;
        for (unsigned i = 0; i < n; ++i) {
            float dx = contacts[i].x - c.x, dy = contacts[i].y - c.y;
            r += dx * dx + dy * dy;
        }
        return sqrtf(r / max(1u, n));
    }
};
struct Touch {
    Frame start;
    unsigned peak = 0;
    bool rejected = false, travel = false, lifting = false, localStart = false;
    double began = 0, last = -10, scrollUntil = -10;
    float dx = 0, dy = 0, minRadius = 1;
    Action feed(const Frame &f, double time, const Options &opt, bool local) {
        if (time - last > .4 && peak)
            rejected = true;
        last = time;
        if (!f.n) {
            Action result{};
            auto duration = time - began;
            if (!f.reject && !rejected && duration >= 0 && duration <= .95) {
                if (peak == 4 && start.radius() > .09f &&
                    minRadius < start.radius() * (.59f + .06f * opt.sensitivity) && abs(dx) < .105f &&
                    abs(dy) < .13f && duration >= .065)
                    result = opt.values[Pinch];
                else if ((peak == 3 || peak == 4) && duration < .285 && !travel)
                    result = opt.values[peak == 3 ? Tap3 : Tap4];
                else if (peak == 2 && localStart && local && duration < .72 &&
                         abs(dy) > .25f - .05f * opt.sensitivity && abs(dy) > abs(dx) * 1.9f)
                    result = opt.values[dy > 0 ? Down : Up];
            }
            double hold = scrollUntil;
            *this = {};
            scrollUntil = hold;
            return result;
        }
        if (!peak) {
            began = time;
            localStart = local;
        }
        localStart &= local;
        if (f.reject || time - began > 1.2)
            rejected = true;
        if (f.n < peak)
            lifting = true;
        if (f.n > peak) {
            if (lifting || time - began > .16 || travel)
                rejected = true;
            peak = f.n;
            start = f;
            minRadius = f.radius();
        }
        if (rejected)
            return {};
        float yFirst = 0;
        for (unsigned i = 0; i < f.n; ++i) {
            auto &pt = f.contacts[i];
            auto it = find_if(start.contacts.begin(), start.contacts.begin() + start.n,
                              [&](auto &initial) { return initial.id == pt.id; });
            if (it == start.contacts.begin() + start.n) {
                rejected = true;
                return {};
            }
            if (peak == 2 && f.n == 2) {
                float delta = pt.y - it->y;
                if (!i)
                    yFirst = delta;
                else if (abs(yFirst - delta) > .075f || (delta * yFirst < 0 && abs(yFirst - delta) > .045f))
                    rejected = true;
            }
            if (abs(it->x - pt.x) > .037f || abs(it->y - pt.y) > .05f)
                travel = true;
        }
        if (f.n == peak) {
            auto a = start.center(), b = f.center();
            dx = b.x - a.x;
            dy = b.y - a.y;
            if (peak == 2 && local && opt.any(Up, Pull)) {
                if (abs(dy) < .006f || opt.values[dy > 0 ? Down : Up] != Action::Off)
                    scrollUntil = time + .18;
                else
                    scrollUntil = -10;
            }
            auto radius = f.radius();
            minRadius = min(minRadius, radius);
            if (peak == 2 && abs(radius - start.radius()) >= .035f)
                rejected = true;
            if (peak == 4 && radius > minRadius + .035f)
                rejected = true;
        }
        return {};
    }
};
} // namespace wake
