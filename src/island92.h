#pragma once
#include <sstream>
#include <future>
#include <functional>
#include <atomic>
#include <map>
#include <cmath>
#include <cwchar>
#include "agenda95.h"
#include "island_layout.h"
#include "island_wechat.h"
#include "island_notifications.h"
#include "airpods_control.h"
#include "shelf_preview.h"
#include "wake_gestures.h"
namespace notch {

struct Shape {
    float cx, half, height, radius, open;
    float inset = 0;
    float neck = 0;
    // A concurrent task occupies its own pill. The empty interval belongs
    // to the window below, including when the task is appearing.
    float tray = 0;
    float bodyHeight() const {
        return height - Layout::extra * tray;
    }
    Box trayBox() const {
        return centered(cx, height - Layout::bandRadius * tray, Layout::inner, Layout::bandHeight * tray);
    }
    // The same circular arc drives the pixel shader, the native input region
    // and hit testing. Both the main capsule and secondary use this geometry.
    float span(float y) const {
        y -= inset;
        if (y < 0 || y >= height)
            return 0;
        float h = bodyHeight();
        if (y >= h) {
            auto box = trayBox();
            if (y < box.top || !tray)
                return 0;
            float r = Layout::bandRadius * tray, delta = y - Layout::rowY(box);
            return Layout::half - r + sqrtf(max(0.f, r * r - delta * delta));
        }
        float dy = max(0.f, abs(y - h * .5f) - (h * .5f - radius));
        return half - radius + sqrtf(max(0.f, radius * radius - dy * dy));
    }
    float depth(P p) const {
        float x = abs(p.x - cx) - half + radius,
              y = abs(p.y - inset - bodyHeight() * .5f) - bodyHeight() * .5f + radius;
        return radius - hypotf(max(0.f, x), max(0.f, y)) - min(0.f, max(x, y));
    }
    bool contains(P p) const { return abs(p.x - cx) < span(p.y); }
    float neckDepth(P p, const Shape &drop) const {
        float dy = p.y - drop.inset - drop.radius;
        if (drop.radius <= 0 || abs(dy) >= drop.radius)
            return -1;
        float left = depth(p), right = drop.depth(p);
        float k = drop.neck * (1 - dy * dy / (drop.radius * drop.radius));
        float h = max(0.f, k - abs(left - right));
        return max(left, right) + h * h * .25f / max(k, .0001f);
    }
    HRGN joinedRegion(float scale, const Shape &drop) const {
        if (!drop.open || !drop.radius)
            return region(scale);
        // 直接合成有序、不重叠的扫描线。细颈断开后，窗口之间的透明空隙继续穿透。
        int rows = int(ceilf(height * scale));
        vector<DWORD> buffer((sizeof(RGNDATAHEADER) + 2 * sizeof(RECT) * rows + 3) / 4);
        auto data = reinterpret_cast<RGNDATA *>(buffer.data());
        auto &head = data->rdh;
        head.dwSize = sizeof(head);
        head.iType = RDH_RECTANGLES;
        head.rcBound = {LONG(cx * scale), 0, LONG(cx * scale), rows};
        auto rects = reinterpret_cast<RECT *>(data->Buffer);
        auto push = [&](LONG l, LONG r, int y) {
            if (l >= r)
                return;
            rects[head.nCount++] = {l, y, r, y + 1};
            head.rcBound.left = min(head.rcBound.left, l);
            head.rcBound.right = max(head.rcBound.right, r);
        };
        for (int row = 0; row < rows; ++row) {
            float y = min(height - .01f, (row + .5f) / scale), width = span(y);
            LONG l = lroundf((cx - width) * scale), r = lroundf((cx + width) * scale);
            float w = drop.span(y);
            if (w > 0) {
                LONG a = lroundf((drop.cx - w) * scale), z = lroundf((drop.cx + w) * scale);
                if (drop.neck > 0) {
                    while (r < a && neckDepth({(r + .5f) / scale, y}, drop) >= 0)
                        ++r;
                    while (a > r && neckDepth({(a - .5f) / scale, y}, drop) >= 0)
                        --a;
                }
                if (r < a) {
                    push(l, r, row);
                    l = a;
                }
                r = max(r, z);
            }
            push(l, r, row);
        }
        head.nRgnSize = head.nCount * sizeof(RECT);
        return ExtCreateRegion(nullptr, sizeof(head) + head.nRgnSize, data);
    }
    HRGN region(float scale) const {
        // Merge equal adjacent spans before creating one native input/blur region.
        int rows = int(ceilf((height + inset) * scale));
        vector<DWORD> buffer((sizeof(RGNDATAHEADER) + sizeof(RECT) * rows + 3) / 4);
        auto data = reinterpret_cast<RGNDATA *>(buffer.data());
        auto &head = data->rdh;
        head.dwSize = sizeof(head);
        head.iType = RDH_RECTANGLES;
        head.rcBound = {LONG(cx * scale), 0, LONG(cx * scale), rows};
        auto rects = reinterpret_cast<RECT *>(data->Buffer);
        for (int y = int(ceilf(inset * scale)); y < rows; y++) {
            float w = span(min(height + inset - .01f, (y + .5f) / scale));
            LONG left = lroundf((cx - w) * scale), right = lroundf((cx + w) * scale);
            if (left >= right)
                continue;
            if (head.nCount && rects[head.nCount - 1].bottom == y && rects[head.nCount - 1].left == left &&
                rects[head.nCount - 1].right == right)
                rects[head.nCount - 1].bottom = y + 1;
            else
                rects[head.nCount++] = {left, y, right, y + 1};
            head.rcBound.left = min(head.rcBound.left, left);
            head.rcBound.right = max(head.rcBound.right, right);
        }
        head.nRgnSize = head.nCount * sizeof(RECT);
        return ExtCreateRegion(nullptr, sizeof(head) + head.nRgnSize, data);
    }
};
using Lyrics = vector<pair<double, wstring>>;
inline Lyrics parseLyrics(const string &bytes, int *offsetOut = nullptr, double *lengthOut = nullptr) {
    Lyrics cues;
    if (bytes.empty() || bytes.size() > 524288)
        return cues;
    wstring text;
    if (bytes.starts_with("\xff\xfe")) {
        text.resize((bytes.size() - 2) / 2);
        memcpy(text.data(), bytes.data() + 2, text.size() * 2);
    } else
        text = wide(bytes);
    if (text.starts_with(0xfeff))
        text.erase(0, 1);
    wistringstream stream(text);
    int offset = 0;
    for (wstring line; cues.size() < 2048 && getline(stream, line);) {
        if (line.ends_with(L'\r'))
            line.pop_back();
        if (lengthOut && line.starts_with(L"[length:") && line.size() < 25) {
            int m = 0, n = 0;
            double sec = 0;
            if (swscanf_s(line.c_str() + 8, L"%d:%lf]%n", &m, &sec, &n) == 2 && n == int(line.size() - 8) &&
                m >= 0 && m < 1440 && sec >= 0 && sec < 60)
                *lengthOut = m * 60. + sec;
            continue;
        }
        if (line.starts_with(L"[offset:")) {
            offset = clamp(_wtoi(line.c_str() + 8), -60000, 60000);
            continue;
        }
        size_t i = 0;
        vector<double> times;
        while (i < line.size() && line[i] == '[' && times.size() < 12) {
            auto end = line.find(L']', i + 1);
            if (end == wstring::npos || end - i > 16)
                break;
            auto stamp = line.substr(i + 1, end - i - 1);
            auto colon = stamp.find(L':');
            if (!colon || colon > 4 || colon + 1 == stamp.size() ||
                stamp.find_first_not_of(L"0123456789") != colon)
                break;
            auto minutes = wcstoul(stamp.c_str(), nullptr, 10);
            const wchar_t *start = stamp.c_str() + colon + 1;
            wchar_t *tail = nullptr;
            if (*start < L'0' || *start > L'9' ||
                stamp.find_first_not_of(L"0123456789.", colon + 1) != wstring::npos)
                break;
            double seconds = wcstod(start, &tail);
            if (*tail || seconds >= 60)
                break;
            times.push_back(minutes * 60. + seconds);
            i = end + 1;
        }
        if (times.empty())
            continue;
        auto words = line.substr(i, offsetOut ? 2048 : 180);
        for (auto time : times)
            if (cues.size() < 2048)
                cues.emplace_back(time, words);
    }
    if (offsetOut)
        *offsetOut = offset;
    for (auto &cue : cues)
        cue.first -= offset * .001;
    stable_sort(cues.begin(), cues.end(), [](auto &a, auto &b) { return a.first < b.first; });
    return cues;
}
#include "music_lyrics.inl"
inline wstring timestamp(double v) {
    auto seconds = int(clamp(v, 0., 3599999.));
    wchar_t text[32];
    if (seconds >= 3600)
        swprintf_s(text, L"%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else
        swprintf_s(text, L"%d:%02d", seconds / 60, seconds % 60);
    return text;
}
struct Cover {
    shared_ptr<const preview::Image> photo;
    Bitmap texture;
    array<float, 3> a{.30f, .56f, .78f};
    void prepare(const shared_ptr<const preview::Image> &art) {
        if (art == photo)
            return;
        *this = Cover{};
        photo = art;
        if (!art || art->pixels.empty())
            return;
        float sum[3]{}, weights = 0;
        for (unsigned y = 0; y < art->h; y += 3)
            for (unsigned x = 0; x < art->w; x += 3) {
                auto c = art->pixels[y * art->w + x];
                if ((c >> 24) < 180)
                    continue;
                float red = ((c >> 16) & 255) / 255.f, green = ((c >> 8) & 255) / 255.f,
                      blue = (c & 255) / 255.f;
                float chroma = max({red, green, blue}) - min({red, green, blue});
                float weight = .014f + chroma * chroma * 3;
                weights += weight;
                sum[0] += red * weight;
                sum[1] += green * weight;
                sum[2] += blue * weight;
            }
        if (weights > 0) {
            float mean = (sum[0] + sum[1] + sum[2]) / (weights * 3);
            for (int j = 0; j < 3; j++)
                a[j] = clamp1(mean + (sum[j] / weights - mean) * 1.48f);
        }
    }
};
struct Island : enable_shared_from_this<Island> {
    static constexpr int canvasW = 494, canvasH = 276;
    static constexpr float cx = canvasW / 2.f, compactWidth = 116.f;
    static constexpr Layout layout{cx};
    static_assert(Layout::playerHeight + Layout::extra < canvasH);
    static_assert(Layout::agendaHeight(3) + Layout::extra < canvasH && Layout::taskHeight(4) < canvasH);
    HWND window = nullptr;
    bool reduced = false, insideIsland = false, visible = false, dirty = false, dialog = false;
    bool unavailable = false, forceCPU = false;
    float scale = 1;
    float pointerX = cx;
    Island() {
        dayMotion.set(1);
        transition.set(1);
        agendaExtent.set(Layout::agendaHeight(0));
        taskExtent.set(Layout::taskHeight(1));
        taskRowSize.set(Layout::tallTask);
    }
    RECT bounds{};
    Shape last{};
    unique_ptr<Renderer> renderer;
    LensPass::Surface lens;
    Shape lastBadge{}, lastBell{};
    unique_ptr<playing::Controller> source;
    playing::Track track, old;
    Cover cover, prior;
    Motion noTime, headerTools;
    Motion flow, reveal, media, hover, transition, press, play, emphasis, seekLift, lyricsOpen, toast,
        lyricFade;
    array<Motion, 6> levels;
    double enterAt = 0, leaveAt = 0, toastUntil = 0, seekUntil = 0, lastDraw = 0;
    double dragTime = 0, seekTime = 0;
    int direction = 1, nextDirection = 1;
    enum Hit {
        Outside,
        Body,
        Previous,
        Toggle,
        Next,
        Progress,
        Words,
        Output,
        CoverArt,
        Search,
        Calendar,
        Add,
        WeekBack,
        WeekNext,
        Today,
        Day0,
        Day6 = Day0 + 6,
        Row0,
        Row5 = Row0 + 5,
        Badge,
        Task0,
        Task3 = Task0 + 3,
        Music,
        Notice,
        OpenWeChat,
        OpenNotifications,
        OpenBluetooth,
        OpenShelf,
        ShelfClose, ShelfBack, ShelfNext, ShelfAll, ShelfCopy, ShelfZip, ShelfClear,
        ShelfItem0, ShelfItem1, ShelfItem2, ShelfItem3,
        AirClose,
        AirSound,
        AirBluetooth,
        AirSettings,
        AirRetry,
        AirOff,
        AirNoise,
        AirTransparent,
        AirAdaptive,
        AirTalk,
        AirVolume
    };
    Hit down = Outside, hot = Outside, pressed = Outside;
    wstring tip;
    Lyrics lyrics;
    int lyricIndex = -1;
    uint64_t downRevision = 0;
    bool dragging() const { return down == Progress; }
    void go(Motion &m, float goal, double at, float duration, int kind = 4) {
        if (m.to == goal && !(reduced && m.active(at)))
            return;
        if (reduced)
            m.set(goal);
        else
            m.go(goal, at, duration, kind);
        dirty = true;
    }
#include "island_lyrics.inl"
#include "activities96.inl"
#include "island_shelf.inl"
#include "island_pull.inl"
    void expand(bool on, double at) {
        enterAt = leaveAt = 0;
        if (!on) {
            closeShelf(at);
            if (airView.to)
                closeAir(at);
            hot = Outside;
            go(headerTools, 0, at, .16f, 2);
            taskTab = false;
            go(taskView, 0, at, .26f, 2);
            if (calendarTab) {
                calendarTab = false;
                go(agendaMotion, 0, at, .25f, 2);
            }
        } else if (!flow.to && calendar()) {
            refreshAgendaHeight(at);
        }
        // 顶缘固定，展开先宽后高；保留反向操作时的速度，末段只留一次可见回弹。
        go(peek, 0, at, .18f, 1);
        flow.bounce = .826f;
        flow.damping = .85f;
        go(flow, float(on), at, on ? .445f : .365f, on ? 4 : 3);
        go(reveal, float(on), at, on ? .278f : .167f, 5);
        dirty = true;
    }
    Shape shape(double at) const {
        float t = clamp(flow.value(at), -.024f, 1.075f), a = clamp1(media.value(at));
        float m = smooth(a);
        float x = t + .25f * t * (1 - t), y = t - .26f * t * (1 - t);
        float w = lerp(100.f,
                       lerp(lerp(compactWidth, Layout::wordsWidth, clamp1(compactWords.value(at))),
                            Layout::pairedWidth, smooth(live(at))),
                       m),
              h = lerp(12.f, Layout::compactHeight, m);
        float task = live(at) * (1 - m), alerted = sideNotice() ? 0.f : banner(at);
        w = lerp(w, Layout::activityWidth, task);
        h = lerp(h, Layout::activityHeight, task);
        float files = soloShelf(at);
        w = lerp(w, 112.f, files);
        h = lerp(h, Layout::compactHeight, files);
        // A volume/brightness change fits inside the existing compact activity.
        // Keep both islands still while a key is held down.
        float resize = alerted * (levelOnly() ? (1 - m) * (1 - task) : 1);
        float noticeWidth = min(alertWidth(at), 2.f * (cx - 92.f * live(at) * m));
        w = lerp(w, noticeWidth, resize);
        h = lerp(h, Layout::alertHeight, resize);
        float body = contentHeight(at);
        w = lerp(w, Layout::width, x);
        float tray = clamp1(footer(at)) * smooth((t - .82f) / .18f);
        h = min(lerp(h, body, y), canvasH - 1.f - Layout::extra * tray);
        float pull=clamp(pullStretch.value(at),0.f,1.15f)*(1-smooth(clamp1(t)))*(1-m)*(1-task)*(1-alerted)*(1-files);
        w+=128*min(pull,1.f);
        h+=min(96.f, wakeOptions.distance()+12)*pull;
        float radius = min({h * .5f, w * .5f, lerp(Layout::compactHeight * .5f, Layout::corner, clamp1(t))});
        return {cx, w * .5f, h + Layout::extra * tray, radius, clamp1(t), 0, 0, tray};
    }
    void message(wstring text, double at) {
        tip = move(text);
        toastUntil = at + 1.85;
        go(toast, 1, at, .22f);
    }
    void receive(const playing::Snapshot &s, double at) {
        // A grace period belongs to this track only. Windows may switch
        // directly from a player that closed to a browser paused hours ago.
        bool resume = media.to && track.available && track.revision == s.track.revision &&
                      track.source == s.track.source;
        playing::Track inactive;
        bool keep = s.track.available && (s.track.playing || resume);
        if (!keep)
            inactive.device = s.track.device;
        auto &next = keep ? s.track : inactive;
        if (visible && !track.device.empty() && !next.device.empty() && next.device != track.device &&
            !(feedback == Feedback::Accessory && alertUntil > at))
            flash({0xe7f6, next.device, L"已切换"}, at, Feedback::Device);
        if (!options[Options::Media] || !next.available) {
            if (media.to && flow.to && !taskTab && !calendarTab && !airView.to && !shelfOpen)
                expand(false, at);
            pauseUntil = 0;
            go(media, 0, at, .34f, 2);
        } else if (next.playing) {
            if (!media.to && flow.to && calendar()) {
                calendarTab = true;
                agendaMotion.set(1);
            }
            pauseUntil = 0;
            go(media, 1, at, .39f, 2);
        } else if (track.playing && media.to)
            pauseUntil = at + 30.;
        if (!options[Options::Media]) {
            track = {};
            track.device = next.device;
            old = {};
            cover = prior = {};
            resetLyrics(at);
            cache.clear();
            lyricsOpen.set(0);
            media.set(0);
            return;
        }
        if (dragging() && !next.seek) {
            cancel(at);
            if (!insideIsland)
                leave(at);
        }
        bool newTrack = next.revision != track.revision || next.available != track.available ||
                        next.source != track.source || next.title != track.title ||
                        next.artist != track.artist || next.album != track.album;
        if (newTrack) {
            if (down >= Previous && down <= CoverArt) {
                cancel(at);
                if (!insideIsland)
                    leave(at);
            }
            seekUntil = 0;
            resetLyrics(at);
            old = track;
            prior = move(cover);
            cover = {};
            if (next.available && track.available && !reduced) {
                direction = nextDirection;
                transition.set(0);
                go(transition, 1, at, .39f, 2);
            } else
                transition.set(1);
            nextDirection = 1;
            toastUntil = 0;
            toast.set(0);
            dirty = true;
        }
        if (track.art != next.art || next.playing != track.playing || track.duration != next.duration ||
            track.fraction != next.fraction || track.device != next.device || s.unavailable != unavailable ||
            track.seek != next.seek || track.previous != next.previous || track.next != next.next ||
            track.toggle != next.toggle || abs(track.elapsed(at) - next.elapsed(at)) > .5)
            dirty = true;
        bool skipTime = next.available && next.duration <= 0 && next.fraction < 0;
        go(noTime, float(skipTime), at, .26f, 2);
        track = next;
        if (newTrack)
            queueLyrics(at);
        unavailable = s.unavailable;
        cover.prepare(track.art);
        if (s.failed) {
            seekUntil = 0;
            message(L"播放器未响应", at);
        }
        go(play, float(track.playing), at, .245f, 2);
        for (size_t j = 0; j < levels.size(); j++)
            go(levels[j], track.playing && !reduced ? s.levels[j] : 0.f, at, .126f, 1);
    }
    double elapsed(double at) const {
        if (dragging())
            return dragTime;
        if (at < seekUntil)
            return clamp(seekTime + (track.playing ? (at - seekUntil + .9) * track.rate : 0.), 0.,
                         track.duration);
        return track.elapsed(at);
    }
    float missingTime(double at) const {
        return clamp1(noTime.value(at));
    }
    float controlY(double at) const {
        return Layout::transportY - Layout::timelineSpace * missingTime(at);
    }
    Box controlBox(int i, double at) const {
        auto box = layout.control(i);
        float shift = controlY(at) - Layout::transportY;
        box.top += shift;
        box.bottom += shift;
        return box;
    }
    static constexpr float lineY = Layout::progressY, halfBar = Layout::half;
    bool displayingMeter(double at) const {
        return levelOnly() && media.value(at) > .90f;
    }
    Hit hit(P p, double at) const {
        auto b = shape(at);
        auto chip = shelfBadge(at);
        if (chip.open > .8f && chip.contains(p))
            return OpenShelf;
        auto dot = bell(at);
        if (dot.open > .2f && dot.contains(p))
            return dot.open > .93f ? noticeHit(at) : Notice;
        auto badge = satellite(at);
        if (badge.open > .68f && badge.contains(p) && !b.contains(p))
            return Badge;
        if (!b.contains(p))
            return badge.contains(p) || (badge.neck > 0 && p.x > cx && b.neckDepth(p, badge) >= 0) ? Body
                                                                                                   : Outside;
        if (b.open < .91f || !flow.to) {
            if (!flow.to && !sideNotice() && banner(at) > .2f && !displayingMeter(at))
                return noticeHit(at);
            if (!flow.to && soloShelf(at) > .88f && shelfEnabled())
                return p.x >= cx + 19 ? Search : OpenShelf;
            return Body;
        }
        if (p.y >= b.bodyHeight()) {
            if (footerOpacity(b, at) < .92f || !Layout::contains(b.trayBox(), p, Layout::bandRadius * b.tray))
                return Body;
            if (!taskCount || footerTask(at) < .8f || (footerNotice(at) > .15f && p.x >= cx))
                return noticeHit(at);
            return Badge;
        }
        if (shelfOpen || shelfView.value(at) > .05f)
            return shelfOpen && shelfView.value(at) > .92f ? shelfHit(p) : Body;
        if (airView.to || airView.value(at) > .03f)
            return airView.to && airView.value(at) > .93f ? airHit(p) : Body;
        if ((taskTab ? taskView.value(at) < .92f : taskView.value(at) > .08f) ||
            (!taskTab && (calendar() ? calendarAmount(at) < .92f : calendarAmount(at) > .08f)))
            return Body;
        if (calendar() || taskTab)
            return panelHit(p, at);
        if (media.value(at) < .92f)
            return Body;
        if (Layout::contains(layout.nav(0, Layout::headerY), p, Layout::bandRadius))
            return Search;
        if (Layout::contains(layout.nav(1, Layout::headerY), p, Layout::bandRadius))
            return Calendar;
        if (Layout::contains(layout.progress(), p) && track.seek && missingTime(at) < .1f)
            return Progress;
        if (Layout::contains(layout.cover(), p, Layout::bandRadius))
            return CoverArt;
        for (int i = -2; i <= 2; ++i)
            if (Layout::contains(controlBox(i, at), p))
                return array{Words, track.previous ? Previous : Body, track.toggle ? Toggle : Body,
                             track.next ? Next : Body, Output}[i + 2];
        return Body;
    }
    double seekAt(float x) const {
        return clamp(double(clamp1((x - cx + halfBar) / (2 * halfBar))) * track.duration, track.minSeek,
                     track.maxSeek);
    }
    void movePointer(P p, double at) {
        pointerX = clamp(p.x, 0.f, float(canvasW));
        auto target = hit(p, at);
        bool tools = !shelfOpen && !airView.to && flow.to && !taskTab && !calendar() && !dragging() && target != Outside &&
                     p.y <= Layout::inset + Layout::art && p.x >= layout.nav(1).left - Layout::gap;
        go(headerTools, float(tools), at, .16f, 2);
        if (dragging()) {
            dragTime = seekAt(p.x);
            dirty = true;
            return;
        }
        if (!insideIsland && target != Outside) {
            insideIsland = true;
            leaveAt = 0;
            if (!flow.to && target == Body)
                enterAt = at + dwell();
            if (flow.to)
                go(hover, 1, at, .25f);
        }
        if (hot != target) {
            hot = target;
            // A glance at the detached reading must never open the player.
            if (!flow.to && target == OpenShelf && shelfOptions[ShelfOptions::Hover])
                enterAt = at + .19;
            else if (!flow.to && target != Body)
                enterAt = 0;
            else if (!flow.to && target == Body && !enterAt)
                enterAt = at + dwell();
            if (!flow.to && target != Outside)
                go(hover, float(target != Badge), at, .25f);
            go(peek, float(target == Badge && !flow.to), at, .222f, 1);
            go(seekLift, float(hot == Progress), at, .24f);
            emphasis.set(0);
            go(emphasis, 1, at, .19f);
        }
        dirty = true;
    }
    double dwell() const { return media.to || taskCount ? .22 : .145; }
    void openPrimary(double at) {
        if (taskCount && !media.to)
            showTasks(at);
        else
            expand(true, at);
    }
    void leave(double at) {
        insideIsland = false;
        enterAt = 0;
        if (down != Outside || dialog)
            return;
        hot = Outside;
        go(peek, 0, at, .195f, 1);
        go(hover, 0, at, .25f);
        go(headerTools, 0, at, .16f, 2);
        pointerX = cx;
        go(seekLift, 0, at, .21f);
        if (flow.to)
            leaveAt = at + .25;
    }
    void cancel(double at) {
        if(pullTracking)stopPull(at);
        down = Outside;
        if (window && GetCapture() == window)
            ReleaseCapture();
        go(press, 0, at, .245f);
        go(seekLift, float(hot == Progress), at, .2f);
        dirty = true;
    }
    bool tick(double at) {
        if (pauseUntil && at >= pauseUntil && !insideIsland && down == Outside && !dialog &&
            !flow.to && !flow.active(at)) {
            pauseUntil = 0;
            go(media, 0, at, .34f, 2);
        }
        if (!shelfOpen && !shelfView.active(at) && !shelfTextures.empty())
            shelfTextures.clear();
        for (auto *deadline : {&shelfHintUntil, &shelfClearUntil})
            if (*deadline && at >= *deadline) {
                *deadline = 0;
                dirty = true;
            }
        if (enterAt && at >= enterAt && insideIsland && down == Outside) {
            enterAt = 0;
            if (hot == OpenShelf && shelfOptions[ShelfOptions::Hover])
                showShelf(at);
            else if (hot == Body && (sideNotice() || banner(at) <= .2f || displayingMeter(at)))
                openPrimary(at);
        }
        if (leaveAt && at >= leaveAt && !insideIsland && down == Outside && !dialog) {
            // A detached badge can slide under a stationary cursor while joining the panel.
            POINT cursor{};
            bool reentered = false;
            if (shelfOpen && window && GetCursorPos(&cursor) && WindowFromPoint(cursor) == window &&
                ScreenToClient(window, &cursor)) {
                P local{cursor.x / scale, cursor.y / scale};
                if (hit(local, at) != Outside) {
                    movePointer(local, at);
                    TRACKMOUSEEVENT request = {sizeof(request), TME_LEAVE, window};
                    TrackMouseEvent(&request);
                    reentered = true;
                }
            }
            if (!reentered)
                expand(false, at);
        }
        if (alertUntil && at >= alertUntil) {
            retireAlert(at);
        }
        if (toastUntil && at >= toastUntil) {
            toastUntil = 0;
            go(toast, 0, at, .18f, 2);
        }
        if (seekUntil && at >= seekUntil) {
            seekUntil = 0;
            dirty = true;
        }
        if (!lyrics.empty()) {
            bool sync = hasClock();
            go(compactWords, music.compact && sync && media.to ? 1.f : 0.f, at, .32f);
            auto pos = linePosition(at);
            auto i = int(upper_bound(lyrics.begin(), lyrics.end(), pos,
                                     [](double t, auto &line) { return t < line.first; }) -
                         lyrics.begin()) -
                     1;
            if (!sync)
                i = max(0, lyricIndex);
            if (i != lyricIndex) {
                lyricIndex = i;
                lyricFade.set(0);
                go(lyricFade, 1, at, .24f, 2);
            }
        }
        if (!transition.active(at) && !media.active(at) && (old.revision || prior.photo)) {
            old = {};
            prior = {};
        }
        if (!media.to && !media.active(at) && !track.playing && track.available) {
            auto device = move(track.device);
            track = {};
            track.device = move(device);
            cover = {};
            resetLyrics(at);
            lyricsOpen.set(0);
        }
        return dirty ||
               (flow.to && !shelfOpen && !airView.to && !calendar() && !taskTab && track.playing && at - lastDraw > .05);
    }
    static auto motions(auto &self) {
        return array{&self.pullStretch, &self.noTime,       &self.headerTools,    &self.flow,
                     &self.reveal,       &self.media,          &self.hover,
                     &self.transition,   &self.press,          &self.play,
                     &self.emphasis,     &self.seekLift,       &self.lyricsOpen,
                     &self.compactWords, &self.toast,          &self.lyricFade,
                     &self.alertMotion,  &self.activityMotion, &self.levelMotion,
                     &self.agendaMotion, &self.dayMotion,      &self.alertSize,
                     &self.peek,         &self.taskFill,       &self.swapTask,
                     &self.counterFade,  &self.taskView,       &self.taskExtent,
                     &self.taskRowSize,  &self.agendaExtent,   &self.visibleMeeting,
                     &self.airView,      &self.airMode,        &self.airConversation,
                     &self.airPersonal,   &self.shelfView,       &self.shelfPresence,
                     &self.shelfTurn,     &self.shelfArrival};
    }
    bool interacting(double at) const {
        for (auto m : motions(*this))
            if (m->active(at))
                return true;
        return false;
    }
    bool animated(double at) const {
        return interacting(at) || any_of(levels.begin(), levels.end(), [&](auto &m) { return m.active(at); });
    }
#include "island_paint96.inl"
#include "island_shelf_paint.inl"
#include "island_paint92.inl"
#include "island_drop.inl"
#include "island_idle92.inl"
#include "island_window92.inl"
};
} // namespace notch
