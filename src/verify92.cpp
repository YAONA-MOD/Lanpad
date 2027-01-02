// Separate desktop test binary. No launcher singleton, profile or real playback.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <ole2.h>
#include <psapi.h>
#include <future>
#include <iostream>
#include "catalog.h"
#include "render.h"
#include "motion.h"
#include "nowplaying.h"
#include "island92.h"
#include "verify_island_insets.h"
using notch::Island;
struct Commands final : playing::Controller {
    unsigned calls = 0;
    playing::Action action{};
    double last = -1;
    playing::Snapshot read() override { return {}; }
    bool quiet = false;
    bool notificationsMuted() const override { return quiet; }
    void display(bool, bool) override {}
    void command(playing::Action op, uint64_t, double target) override {
        calls++;
        action = op;
        last = target;
    }
};
static double commit() {
    PROCESS_MEMORY_COUNTERS_EX p{};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&p, sizeof(p));
    return p.PrivateUsage / 1048576.;
}
static int verify(bool film) {
    auto here = fs::current_path(), dir = here / L"checks";
    fs::create_directories(dir);
    unsigned failed = 0;
    auto expect = [&](bool pass, const char *label) {
        if (!film)
            cout << (pass ? "PASS " : "FAIL ") << label << endl;
        if (!pass)
            failed++;
    };
    playing::Snapshot sample;
    auto &track = sample.track;
    track.available = track.playing = track.toggle = track.previous = track.next = track.seek = true;
    track.title = L"雾起时";
    track.artist = L"岚 · Lanpad";
    track.device = L"耳机";
    track.duration = track.maxSeek = 244;
    track.position = 86;
    track.revision = 1;
    sample.levels = {.23f, .6f, .88f, .46f, .68f, .28f};
    constexpr float x = Island::cx;
    if (!film) {
#include "verify_island_activities.inl"
#include "verify_music.inl"
#include "verify_signals.inl"
#include "verify_airpods.inl"
#include "verify_air_transport.inl"
        auto cues =
            notch::parseLyrics("[offset:60]\r\n[00:12.83][01:44]first\r\n[00:02]second\n[00:60.50]bad\n");
        expect(cues.size() == 3 && abs(cues[0].first - 1.94) < .001 && cues[2].second == L"first",
               "LRC timestamps, sorting and offset");
        expect(notch::parseLyrics("[00:01x]bad\n[00:.]bad\n[00:nan]bad\n[:00]bad").empty(),
               "invalid cues rejected");
        expect(notch::timestamp(3764) == L"1:02:44", "long duration");
        Island s;
        s.source = make_unique<Commands>();
        auto &commands = static_cast<Commands &>(*s.source);
        s.movePointer({x, 1}, 0);
        s.tick(.1);
        s.leave(.1);
        s.tick(.8);
        expect(!s.flow.to, "brief pass over top edge does not open");
        s.movePointer({x, 1}, 1);
        s.tick(1.15);
        expect(s.flow.to && s.flow.active(1.2), "hover dwell opens");
        auto before = s.flow.state(1.22);
        s.expand(false, 1.22);
        auto after = s.flow.state(1.22);
        expect(before == after && before.second > 0, "reversal preserves position and velocity");
        s.expand(true, 1.24);
        expect(s.flow.value(1.38) > 1 && s.flow.value(1.7) == 1, "spring overshoot and settle");
        s.leave(1.8);
        s.tick(2.02);
        s.movePointer({x, 1}, 2.03);
        s.tick(2.2);
        expect(s.flow.to == 1, "re-enter before close deadline");
        s.leave(2.4);
        s.tick(2.66);
        expect(!s.flow.to, "close after leave grace");
        s.receive(sample, 3);
        s.expand(true, 3);
        for (float dpi : {1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f}) {
            bool valid = true;
            for (int i = 0; i < 100; ++i) {
                auto b = s.shape(3. + i * .005);
                auto mask = b.region(dpi);
                valid = valid && mask && PtInRegion(mask, int(x * dpi), 0) && !PtInRegion(mask, 0, 0) &&
                        !PtInRegion(mask, int(x * dpi), int(ceilf(b.height * dpi))) && b.half < x &&
                        b.radius <= b.height * .5f && b.height < Island::canvasH;
                DeleteObject(mask);
            }
            expect(valid, "top anchor, input mask and overshoot fit at DPI");
        }
        s.pointerDown({x, Island::lineY}, 4);
        s.movePointer({x + 500, 240}, 4.04);
        s.leave(4.05);
        s.tick(4.4);
        expect(s.dragging() && s.flow.to && s.elapsed(4.4) == 244, "drag clamps and keeps island open");
        s.pointerUp({x + 500, 240}, 4.5);
        expect(commands.calls == 1 && commands.action == playing::Action::Seek && commands.last == 244,
               "seek committed once");
        s.pointerDown({x, Island::lineY}, 4.55);
        auto swapped = sample;
        swapped.track.revision = 2;
        s.receive(swapped, 4.58);
        s.pointerUp({x, Island::lineY}, 4.62);
        expect(commands.calls == 1 && !s.dragging(), "stale seek rejected");
        s.pointerDown({x, notch::Layout::transportY}, 5);
        s.pointerUp({x, notch::Layout::transportY}, 5.1);
        expect(commands.calls == 2 && commands.action == playing::Action::Toggle, "play hit test");
        swapped.track.next = swapped.track.seek = false;
        s.receive(swapped, 5.2);
        expect(s.hit({x + 65, notch::Layout::transportY}, 5.2) == Island::Body &&
                   s.hit({x, Island::lineY}, 5.2) == Island::Body,
               "unsupported controls not actionable");
        s.reduced = true;
        s.expand(false, 6);
        s.expand(true, 6.02);
        expect(!s.animated(6.1) && s.shape(6.1).height == notch::Layout::playerHeight, "reduced motion");
        Island interrupted;
        interrupted.receive(sample, 0);
        interrupted.expand(true, 0);
        interrupted.pointerDown({x, Island::lineY}, 1);
        interrupted.leave(1.02);
        interrupted.receive(swapped, 1.05);
        interrupted.tick(1.31);
        expect(!interrupted.dragging() && !interrupted.flow.to,
               "track switch during drag outside closes normally");
        Island meter;
        meter.receive(sample, 0);
        auto levelSample = sample;
        levelSample.levels.fill(.87f);
        meter.receive(levelSample, 1);
        expect(!meter.interacting(1.02) && meter.animated(1.02), "audio meter can sleep between refreshes");
        meter.movePointer({x + 5, 2}, 1.25);
        expect(meter.pointerX == x + 5 && meter.interacting(1.26),
               "pointer coordinates stay exact during hover easing");
        Island events;
        events.eventVolume(68, false, 0);
        expect(events.alert.value == L"68%" && events.levelMotion.to > .67f &&
                   events.shape(.5).height == notch::Layout::alertHeight,
               "volume level and banner");
        events.eventVolume(68, false, 1);
        events.tick(2.1);
        expect(!events.alertMotion.to && events.resting(2.6), "duplicate volume does not prolong alert");
        SYSTEM_POWER_STATUS off{}, on{};
        off.BatteryLifePercent = 21;
        on.ACLineStatus = 1;
        on.BatteryLifePercent = 20;
        on.BatteryFlag = 8;
        events.battery = off;
        off.BatteryLifePercent = 20;
        events.powerChanged(off, 3);
        expect(events.alert.title == L"电量较低", "low battery crosses threshold");
        events.powerChanged(on, 4);
        expect(events.alert.title == L"正在充电", "AC charging");
        events.tick(6.5);
        expect(notch::timeInput(L"9:30") == 570 && notch::timeInput(L"23:59") == 1439 &&
                   notch::timeInput(L"") == -1 && notch::timeInput(L"24:00") == -2 &&
                   notch::timeInput(L"9:6x") == -2,
               "calendar time validation");
        auto &a = events.agenda;
        auto file = dir / (L"agenda-" + to_wstring(GetCurrentProcessId()) + L"-" +
                           to_wstring(GetTickCount64()) + L".tsv");
        a.load(file);
        notch::Item meeting{a.today, 13 * 60, L"体验评审"};
        expect(a.store(-1, {a.today, -1, L"整理照片"}) && a.store(-1, meeting) &&
                   !a.store(-1, {a.today, 1500, L"无效"}),
               "add local meeting and task");
        a.load(file);
        expect(a.at(0) == 0 && a.at(1) == 1 && a.items[0].title == meeting.title && a.items[1].minute == -1,
               "calendar storage round trip and sort");
        if (a.countDay() == 2) {
            auto stamp = meeting.when();
            events.calendarTick(stamp - 310, 7);
            events.calendarTick(stamp - 250, 7.1);
            expect(events.active.title == meeting.title && a.items[0].reminded == 0,
                   "meeting live activity, hidden reminder deferred");
            events.visible = true;
            events.calendarTick(stamp - 240, 8);
            events.calendarTick(stamp - 230, 9);
            expect(a.items[0].reminded == 1 && events.alertUntil < 10.1 && events.alert.value == L"13:00",
                   "five minute reminder once");
            events.calendarTick(stamp, 11);
            events.calendarTick(stamp + 1, 12);
            expect(a.items[0].reminded == 2 && events.alertUntil < 13.1 && events.alertUntil > 13,
                   "start reminder once");
            auto done = a.items[1];
            done.done = true;
            expect(a.store(1, done) && a.store(0, meeting, true), "complete task and delete meeting");
            a.load(file);
            expect(a.items.size() == 1 && a.items[0].done, "task completion persisted");
        }
        fs::remove(file);
        Island overlap;
        overlap.eventVolume(32, false, 0);
        overlap.expand(true, 1.94);
        bool separated = true;
        for (int i = 0; i < 96; i++) {
            double t = 1.94 + i / 165.;
            overlap.tick(t);
            auto cap = overlap.shape(t);
            if (overlap.footerOpacity(cap, t) > 0 && cap.trayBox().top < cap.bodyHeight())
                separated = false;
        }
        expect(separated, "calendar and retreating volume never share the last row");
        Island split;
        split.receive(sample, 0);
        split.work = {0xe896, L"下载更新", L"68%", .68f};
        split.focusTime = {0xe916, L"专注计时", L"12:34", .5f};
        split.updateActivity(1);
        auto satellite = split.satellite(1.5);
        P badge{satellite.cx, 18};
        expect(split.hit(badge, 1.5) == Island::Badge &&
                   split.hit({x + notch::Layout::pairedWidth / 2 + 5, 18}, 1.5) == Island::Outside,
               "satellite and gap hit testing");
        // 分裂和融合都要经过细颈，静止后的间隙必须完整穿透。
        for (float scale : {1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f}) {
            bool valid = true, bridge = false, gap = false;
            for (int j = 0; j <= 90; ++j) {
                double at = 1. + j * .005;
                auto main = split.shape(at), drop = split.satellite(at);
                auto region = main.joinedRegion(scale, drop);
                valid &= region && PtInRegion(region, int(x * scale), 0);
                if (drop.open > .5f) {
                    float distance = drop.cx - drop.half - (x + main.half);
                    int mid = int((x + main.half + distance / 2) * scale);
                    int y = int(19.f * scale);
                    bool joined = PtInRegion(region, mid, y);
                    if (distance > 3 && distance < 5) {
                        bridge = true;
                        valid &= joined &&
                                 split.hit({(mid + .5f) / scale, (y + .5f) / scale}, at) != Island::Outside;
                    }
                    if (distance > 9) {
                        gap = true;
                        valid &= !joined &&
                                 split.hit({(mid + .5f) / scale, (y + .5f) / scale}, at) == Island::Outside;
                    }
                    valid &= PtInRegion(region, int(drop.cx * scale), y) != FALSE;
                }
                DeleteObject(region);
            }
            expect(valid && bridge && gap, "liquid bridge and separated input masks at DPI");
        }
        {
            Island reverse;
            reverse.receive(sample, 0);
            reverse.work = split.work;
            reverse.updateActivity(1);
            auto phase = reverse.activityMotion.state(1.21);
            reverse.work = {};
            reverse.updateActivity(1.21);
            expect(phase == reverse.activityMotion.state(1.21) && phase.second > 0 &&
                       reverse.satellite(1.65).open == 0,
                   "task reversal retains velocity and returns to one island");
            reverse.reduced = true;
            reverse.work = split.work;
            reverse.updateActivity(2);
            expect(reverse.satellite(2).open == 1 && !reverse.animated(2),
                   "reduced motion skips neck and spring");
            reverse.work = {};
            reverse.updateActivity(2.1);
            expect(!reverse.satellite(2.1).open, "reduced motion closes satellite immediately");
        }
        split.movePointer(badge, 1.5);
        split.tick(1.75);
        expect(!split.flow.to && split.satellite(1.75).half > 34 && split.hit(badge, 1.75) == Island::Badge,
               "badge hover shows stable readout without opening player");
        split.pointerDown(badge, 1.76);
        split.tick(1.8);
        expect(!split.flow.to, "press holds satellite in place");
        split.pointerUp(badge, 1.81);
        expect(split.flow.to && split.taskTab && split.insideIsland && split.satellite(2.2).open == 0 &&
                   split.hit({x, 90}, 2.25) == Island::Task0 && split.hit({x, 158}, 2.25) == Island::Task0 + 1,
               "satellite opens its own tasks, not media controls");
        split.event(WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
        expect(split.active.title == split.focusTime.title, "wheel cycles running activities");
        split.click(Island::Calendar, 2.4);
        expect(split.calendar() && split.hit({x + 150, 31}, 2.95) == Island::Search &&
                   split.hit({x + 104, 31}, 2.95) == Island::Add,
               "music to calendar controls");
        split.click(Island::WeekNext, 3);
        expect(split.agenda.selected == split.agenda.today + chrono::days(7), "calendar next week");
        split.click(Island::Today, 3.2);
        expect(split.agenda.today == split.agenda.selected, "return to today");
        auto base = commit();
        Island test;
        expect(test.create(false), "hidden Win32 popup");
        expect(test.resting(0) && test.prepareGrip() && !test.renderer,
               "lightweight idle without graphics device");
        RECT cold{};
        GetWindowRect(test.grip, &cold);
        expect(cold.top == 0 && abs(cold.left + cold.right - GetSystemMetrics(SM_CXSCREEN)) <= 1,
               "idle grip centered on top edge");
        cout << "Hidden idle grip private commit increment, MiB: " << commit() - base << endl;
        test.owner = test.window;
        test.click(Island::Search, 0);
        MSG request{};
        expect(!!PeekMessageW(&request, test.window, notch::SearchRequest, notch::SearchRequest, PM_REMOVE),
               "post global search request");
#include "verify_wake.inl"
        test.owner = nullptr;
        test.createSurface();
        test.paint(0);
        RECT initialRect{};
        GetWindowRect(test.window, &initialRect);
        cout << "Hidden popup private commit increment, MiB: " << commit() - base << endl;
        expect(!test.tick(2) && !test.animated(2), "idle drawing stops");
        test.receive(sample, 0);
        test.expand(true, 0);
        bool fixed = true;
        for (int i = 0; i < 75; ++i) {
            double at = i / 165.;
            test.updateRegion(at);
            test.paint(at);
            RECT r{};
            GetWindowRect(test.window, &r);
            fixed = fixed && r.top == 0 && EqualRect(&r, &initialRect) &&
                    abs(r.left + r.right - GetSystemMetrics(SM_CXSCREEN)) <= 1;
        }
        expect(fixed, "fixed window centered at y=0 throughout expansion");
        HRGN region = CreateRectRgn(0, 0, 0, 0);
        expect(GetWindowRgn(test.window, region) > 0 && PtInRegion(region, int(x * test.scale), 0) &&
                   !PtInRegion(region, 1, 1),
               "native region follows the rounded cap");
        DeleteObject(region);
        test.visibility(true, false);
        expect(!test.visible, "launcher hides popup");
        auto shared = test.renderer->gpu;
        auto software = test.renderer->software;
        test.freeSurface();
        test.createSurface(false, shared.Get(), software);
        test.paint(1.);
        expect(test.renderer->gpu == shared, "reuse native graphics device");
        test.freeSurface();
    }
    auto img = async(launch::async, preview::clipboardImage, (here / L"src" / L"setup.jpg").wstring()).get();
    expect(!img.pixels.empty(), "load cover art");
    if (img.pixels.empty())
        return 1;
    auto second = img;
    for (auto &c : second.pixels)
        c = (c & 0xff00ff00) | ((c >> 16) & 255) | ((c & 255) << 16);
    track.art = make_shared<preview::Image>(move(img));
    Island s;
    s.scale = 2;
    s.transition.set(1);
    s.createSurface();
    auto &r = *s.renderer;
    vector<uint32_t> bg(r.width * r.height);
    for (unsigned i = 0; i < r.height; ++i)
        for (unsigned j = 0; j < r.width; ++j) {
            float u = float(j) / r.width, v = float(i) / r.height;
            auto light = [](float f) { return expf(-f * f); };
            float a = light((u + .30f * v - .74f) * 3.f), b = light((v - .65f + .24f * u) * 3.2f);
            bg[i * r.width + j] = 0xff000000u | (unsigned(65 + 95 * a + 74 * b) << 16) |
                                  (unsigned(116 + 58 * a + 25 * b) << 8) | unsigned(162 + 39 * a + 17 * b);
        }
    Bitmap wallpaper = r.bitmap(r.width, r.height, bg.data());
    auto frame = [&](double at, const wchar_t *name) {
        s.tick(at);
        s.paint(at, wallpaper);
        if (film)
            r.writeFrame(GetStdHandle(STD_OUTPUT_HANDLE));
        else
            r.png(dir / name);
    };
    auto agendaDemo = [&] {
        auto day = s.agenda.today;
        s.agenda.items = {{day, 570, L"产品设计评审"},
                          {day, 870, L"和团队过一遍新动效"},
                          {day, -1, L"整理预览素材", true},
                          {day + chrono::days(1), 640, L"拍摄产品视频"}};
    };
    auto insets = [&](double at, const wchar_t *name) {
        auto b = s.shape(at);
        auto key = RectF(s.layout.left(), notch::Layout::inset, s.layout.right(),
                         b.bodyHeight() - notch::Layout::inset);
        saveInsetGuide(r, dir / name, RectF(b.cx - b.half, 0, b.cx + b.half, b.bodyHeight()), key);
    };
    auto progress = [&](int n, double at) {
        s.work = {0xe896, L"下载更新", to_wstring(n) + L"%", float(n) / 100.f};
        s.updateActivity(at);
    };
    headset::Device pods{L"demo", L"AirPods Pro 2", 0x2024};
    pods.power.parts[headset::Left] = {90, false};
    pods.power.parts[headset::Right] = {80, false};
    pods.power.parts[headset::Case] = {60, true};
    pods.power.position = headset::Reading::Position::BothEars;
    s.options.on[notch::Options::Notifications] = s.options.on[notch::Options::Bluetooth] = true;
    auto sampleAir = [&](double at) {
        s.click(Island::OpenBluetooth, at);
        s.applyAirState({listening::Link::Ready, 0x2024, listening::CancelNoise, true, true, false}, at);
    };
    if (film) {
        s.visible = true;
        agendaDemo();
        // Render the actual desktop implementation, including the karaoke
        // clock and the independently arriving task. Tests use synthetic data.
        constexpr int verse = 204;
        for (int f = 0; f < 1296 + verse; ++f) {
            double at = f / 60.;
            int beat = f < 132 ? f : (f < 132 + verse ? -1 : f - verse);
            int i = beat < 266 ? beat : (beat < 398 ? -1 : beat - 132);
            if (f == 220)
                s.systemSignal({1, L"日历"}, at);
            if (f == 282)
                s.retireAlert(at);
            if (f == 1190)
                s.inspectBattery(at);
            if (f == 1260)
                sampleAir(at);
            if (f == 1348 || f == 1408) {
                auto change = s.airState;
                change.mode = listening::Adaptive;
                change.volume = f == 1408;
                s.applyAirState(change, at);
            }
            if (f == 1462)
                s.expand(false, at);
            if (f == 1090)
                s.batteryUpdate({pods}, at);
            if (f == 132) {
                s.applyLyrics(
                    notch::timedLyrics("[01:26]清晨的第一束光\n"
                                       "[01:28]<01:28>风把<01:28.5>晨雾<01:29>吹向<01:29.5>山的另一边<01:30>\n"
                                       "[01:28]The mist drifts over the ridge\n"
                                       "[01:30]<01:30>远山<01:30.5>慢慢<01:30.9>亮起来<01:31.4>\n"
                                       "[01:30]The peaks catch the light"),
                    at);
            }
            if (f >= 205 && f < 283)
                progress(25 + (f - 205) * 75 / 77, at);
            if (f == 283) {
                s.work = {};
                s.updateActivity(at);
            }
            if (f == 308)
                s.go(s.lyricsOpen, 0, at, .32f);
            if (beat == 251)
                s.movePointer({s.layout.right() - 56, notch::Layout::headerY}, at);
            if (beat == 266 || beat == 342)
                s.click(Island::Calendar, at);
            if (i == 18)
                s.receive(sample, at);
            if (i == 76)
                s.movePointer({x, 1}, at);
            if (i == 139)
                s.movePointer({x + 65, notch::Layout::transportY}, at);
            if (i == 151)
                s.pointerDown({x + 65, notch::Layout::transportY}, at);
            if (i == 157) {
                s.pointerUp({x + 65, notch::Layout::transportY}, at);
                track.revision++;
                track.captured = at;
                track.position = 0;
                track.title = L"落日余温";
                track.artist = L"岚 · Lanpad";
                track.art = make_shared<preview::Image>(move(second));
                s.receive(sample, at);
            }
            if (i == 191)
                s.movePointer({x - 88, Island::lineY}, at);
            if (i == 201)
                s.pointerDown({x - 88, Island::lineY}, at);
            if (i >= 201 && i < 244)
                s.movePointer({x - 88 + 173 * smooth((i - 201) / 42.f), Island::lineY}, at);
            if (i == 244) {
                track.position = s.dragTime;
                track.captured = at;
                s.pointerUp({x + 85, Island::lineY}, at);
                s.receive(sample, at);
            }
            if (beat == 266)
                s.movePointer({x, 1}, at);
            if (i == 282)
                s.leave(at);
            if (i >= 330 && i <= 420)
                progress(32 + 68 * (i - 330) / 90, at);
            if (i == 371) {
                P point{s.satellite(at).cx, 19};
                s.movePointer(point, at);
            }
            if (i == 407)
                s.leave(at);
            if (i == 436) {
                s.work = {};
                s.updateActivity(at);
            }
            if (i == 468)
                s.eventVolume(48, false, at);
            if (i >= 492 && i <= 514)
                s.eventVolume(48 + i - 492, false, at);
            if (i == 563)
                s.receive({}, at);
            if (i == 603)
                s.movePointer({x, 1}, at);
            if (i == 683)
                s.chooseDay(s.agenda.today + chrono::days(1), at);
            if (i == 728)
                s.chooseDay(s.agenda.today, at);
            if (i == 765)
                s.leave(at);
            if (f >= 18 && i < 563 && f % 3 == 0) {
                for (int j = 0; j < 6; ++j)
                    sample.levels[j] = .16f + .76f * powf(sinf(f * .107f - j * .62f), 2);
                s.receive(sample, at);
            }
            frame(at, L"");
        }
        return failed ? 1 : 0;
    }
    frame(0, L"island-idle.png");
    s.visible = s.reduced = true;
    s.systemSignal({1, L"日历"}, .01);
    frame(.02, L"island-notifications.png");
    s.retireAlert(.03);
    s.batteryUpdate({pods}, .04);
    frame(.05, L"island-airpods.png");
    s.inspectBattery(.051);
    frame(.052, L"island-airpods-check.png");
    sampleAir(.053);
    frame(.054, L"island-airpods-panel.png");
    s.airState.link = listening::Link::Offline;
    frame(.055, L"island-airpods-offline.png");
    s.airState = {listening::Link::Ready, 0x2024, listening::Adaptive, false, false, true};
    frame(.056, L"island-airpods-adaptive.png");
    s.batteryUpdate({}, .06);
    s.visible = s.reduced = false;
    s.expand(true, .1);
    frame(.8, L"island-empty.png");
    s.flow.set(0);
    s.reveal.set(0);
    s.receive(sample, 1);
    frame(1.5, L"island-compact.png");
    expect(s.shape(1.5).radius * 2 == s.shape(1.5).height &&
               !s.shape(1.5).contains({x - s.shape(1.5).half + 1, 1}),
           "compact capsule ends use a full semicircle");
    s.applyLyrics(notch::timedLyrics("[01:26]<01:26>风把<01:27>晨雾<01:29>吹向山的另一边<01:32>"), 1.51);
    s.tick(1.53);
    frame(1.94, L"island-compact-lyrics.png");
    s.resetLyrics(1.96);
    s.compactWords.set(0);
    s.lyricsOpen.set(0);
    s.movePointer({x, 1}, 2);
    s.tick(2.22);
    frame(2.27, L"island-mid.png");
    frame(2.30, L"island-revealing.png");
    frame(3, L"island-player.png");
    s.movePointer({s.layout.right() - 16, notch::Layout::headerY}, 3);
    frame(3.05, L"island-tools-transition.png");
    s.headerTools.set(1);
    frame(3.06, L"island-tools.png");
    expect(s.hot == Island::Search &&
               s.hit({s.layout.right() - 56, notch::Layout::headerY}, 3.06) == Island::Calendar,
           "header shortcuts share the waveform position");
    s.movePointer({x, 2}, 3.07);
    s.headerTools.set(0);
    frame(3.08, L"island-player.png");
    insets(3, L"island-player-insets.png");
    s.pointerDown({x + 32, Island::lineY}, 3.1);
    frame(3.5, L"island-scrub.png");
    s.pointerUp({x + 32, Island::lineY}, 3.6);
    s.movePointer({x, 1}, 3.7);
    s.applyLyrics(notch::timedLyrics("[00:00]清晨的第一束光\n[00:01]风把晨雾吹向山的另一边\n[00:01]The mist "
                                     "drifts over the ridge\n[09:21]穿过山谷"),
                  4);
    s.lyricsOpen.set(1);
    s.tick(4.1);
    frame(4.5, L"island-lyrics.png");
    expect(s.shape(4.5).height == s.shape(3).height && s.shape(4.5).height <= 160,
           "switching lyrics keeps the active player under 160 with stable geometry");
    track.revision++;
    track.title = L"特别长的标题 · Long title testing 0123456789 and more";
    track.art = {};
    track.playing = true;
    track.seek = false;
    track.duration = 0;
    s.receive(sample, 4.6);
    frame(5.2, L"island-no-art.png");
    expect(s.shape(5.2).bodyHeight() == notch::Layout::playerHeight - notch::Layout::timelineSpace &&
               s.hit({x, s.controlY(5.2)}, 5.2) == Island::Toggle,
           "missing timeline reflows controls and hit targets");
    s.leave(5.3);
    s.flow.set(0);
    s.reveal.set(0);
    s.receive({}, 5.4);
    agendaDemo();
    s.expand(true, 6);
    frame(6.6, L"island-calendar.png");
    insets(6.6, L"island-calendar-insets.png");
    s.flow.set(0);
    s.reveal.set(0);
    s.eventVolume(68, false, 6.7);
    frame(7.2, L"island-alert.png");
    s.eventVolume(69, false, 7.24);
    frame(7.318, L"island-digit.png");
    expect(r.soft.texture && !r.soft.drawing, "only changing digits defocus");
    s.eventVolume(100, false, 7.4);
    frame(7.7, L"island-full-volume.png");
    expect(!r.soft.texture && s.alert.value == L"100%", "three-digit reading settles and releases blur");
    s.alertUntil = 8.8;
    s.tick(8.8);
    track.title = L"雾起时";
    track.playing = true;
    track.art = make_shared<preview::Image>(move(second));
    track.duration = 244;
    track.seek = true;
    s.receive(sample, 9);
    progress(68, 9.2);
    frame(9.45, L"island-bridge.png");
    frame(9.7, L"island-split.png");
    s.visible = s.reduced = true;
    s.systemSignal({1, L"日历"}, 9.7);
    frame(9.7, L"island-notifications-busy.png");
    s.retireAlert(9.7);
    s.visible = s.reduced = false;
    auto paired = s.satellite(9.7);
    expect(paired.half == paired.radius && paired.radius * 2 == notch::Layout::compactHeight &&
               s.shape(9.7).half * 2 == notch::Layout::pairedWidth,
           "two activities yield balanced minimal views");
    s.movePointer({s.satellite(9.7).cx, 19}, 9.7);
    frame(9.94, L"island-peek.png");
    s.leave(9.95);
    s.expand(true, 10);
    frame(10.6, L"island-footer.png");
    track.title = L"下一站 · 天光";
    ++track.revision;
    s.receive(sample, 11);
    frame(11.13, L"island-refocus.png");
    expect(r.soft.texture && !r.soft.drawing, "local blur during a track change");
    frame(11.52, L"island-clear.png");
    expect(!r.soft.texture, "sharp at rest, intermediate surface released");
    s.click(Island::Calendar, 12);
    frame(12.11, L"island-calendar-transition.png");
    expect(!r.soft.drawing && r.soft.texture, "music to calendar refocus");
    s.reduced = true;
    s.click(Island::Calendar, 12.13);
    frame(12.14, L"island-reduced.png");
    expect(!r.soft.texture, "no blur with reduced motion");
    s.work.detail = L"4.2 MB / 6.2 MB";
    s.updateActivity(12.145);
    s.click(Island::Badge, 12.15);
    frame(12.16, L"island-task.png");
    s.fileWork = {0xe7b8, L"压缩文件", L"38%", .38f, 0x81e2cb};
    s.focusTime = {0xe916, L"专注计时", L"12:34", .50f};
    s.upcoming = {0xe787, L"产品设计评审", L"14:00", -1, 0xffcf79};
    s.updateActivity(12.17);
    frame(12.18, L"island-tasks.png");
    insets(12.18, L"island-tasks-insets.png");
    s.click(Island::Music, 12.19);
    s.eventVolume(73, false, 12.20);
    frame(12.21, L"island-both.png");
    s.expand(false, 12.22);
    frame(12.23, L"island-meter-split.png");
    s.visible = true;
    s.options.on[notch::Options::WeChat] = true;
    s.chatSignal({HWND_MESSAGE, 99}, 1, 12.231);
    frame(12.232, L"island-wechat.png");
    s.expand(true, 12.233);
    frame(12.234, L"island-wechat-band.png");
    insets(12.234, L"island-wechat-insets.png");
    s.showTasks(12.235);
    frame(12.236, L"island-wechat-tasks.png");
    s.click(Island::Music, 12.237);
    s.retireAlert(12.238);
    s.fileWork = s.focusTime = s.upcoming = {};
    s.updateActivity(12.24);
    track.title = L"长标题检查 · 昨日的星空与今日的远山 · 高分辨率现场录音";
    track.artist = L"第一演奏者、第二演奏者、第三演奏者与合唱团 · 录音工作室";
    track.duration = track.maxSeek = 45217;
    track.position = 31816;
    track.captured = 12.241;
    track.revision++;
    s.receive(sample, 12.241);
    s.lyrics = {{0, L"这一行用来检查长文本和底栏之间的距离，并确认文字会在边界内结束"}};
    s.lyricsOpen.set(1);
    frame(12.242, L"island-long.png");
    s.movePointer({Island::cx + Island::halfBar - 1, Island::lineY}, 12.243);
    frame(12.244, L"island-long-scrub.png");
    s.leave(12.245);
    s.lyrics.clear();
    s.lyricsOpen.set(0);
    s.alertMotion.set(0);
    s.alertUntil = 0;
    s.expand(false, 12.246);
    s.flash({0xe8b7, L"松开暂存到中转站", L"", -1, 0x84d9ff}, 12.247, Island::Feedback::DropHint);
    frame(12.248, L"island-drop.png");
    s.flash({0xe8b7, L"已暂存 2 项 · 中转站", L"", -1, 0x84d9ff}, 12.248, Island::Feedback::Staged);
    frame(12.249, L"island-staged.png");
    s.retireAlert(12.249);
    s.expand(true, 12.25);
    wallpaper.Reset();
    s.freeSurface();
    s.createSurface(true);
    s.reduced = false;
    s.click(Island::Calendar, 13);
    s.paint(13.12);
    expect(s.renderer->soft.texture && !s.renderer->soft.drawing, "WARP content transition");
    s.paint(13.6);
    s.renderer->png(dir / L"island-cpu.png");
    expect(s.renderer->software, "WARP fallback rendered");
    return failed ? 1 : 0;
}
// Opt-in only. A hidden HWND or an offscreen texture cannot detect a backdrop
// leaking outside the island at the desktop compositor. Read a few pixels on
// our own solid test panel and check input routing at the same coordinates.
static int verifyDesktop(bool software) {
    Island island;
    if (!island.create(false))
        return 2;
    KillTimer(island.window, 1);
    island.createSurface(software);
    const int w = island.bounds.right - island.bounds.left, h = island.bounds.bottom - island.bounds.top;
    POINT mouse{};
    GetCursorPos(&mouse);
    int x = mouse.x < GetSystemMetrics(SM_CXSCREEN) / 2 ? GetSystemMetrics(SM_CXSCREEN) - w : 0;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"Lanpad.VerifyIslandBackground";
    wc.hbrBackground = CreateSolidBrush(RGB(34, 156, 216));
    if (!RegisterClassW(&wc))
        return 2;
    auto panel = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"",
                                 WS_POPUP, x, 0, w, h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!panel)
        return 2;
    SetWindowPos(panel, HWND_TOPMOST, x, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    UpdateWindow(panel);
    auto settle = [] {
        for (int i = 0; i < 3; ++i) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            DwmFlush();
            Sleep(12);
        }
    };
    settle();
    auto pixel = [](POINT p) {
        auto dc = GetDC(nullptr);
        auto result = GetPixel(dc, p.x, p.y);
        ReleaseDC(nullptr, dc);
        return result;
    };
    POINT center{x + w / 2, 6};
    auto background = pixel(center);
    int failures = 0;
    auto inspect = [&](const char *name, float open, bool media) {
        island.flow.set(open);
        island.reveal.set(open);
        island.track.available = media;
        island.media.set(float(media));
        island.updateRegion(1);
        island.paint(1);
        if (!IsWindowVisible(island.window))
            SetWindowPos(island.window, HWND_TOPMOST, x, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        settle();
        int below = int(ceilf(island.shape(1).height * island.scale)) + 5;
        bool clear = background != CLR_INVALID, clickThrough = true;
        for (auto p :
             {POINT{x + 8, 6}, POINT{x + w - 8, 6}, POINT{x + w / 2, below}, POINT{x + w / 2, h - 8}}) {
            clickThrough &= WindowFromPoint(p) == panel;
            clear &= pixel(p) == background;
        }
        bool drawn = WindowFromPoint(center) == island.window && pixel(center) != background;
        auto badge = island.satellite(1);
        if (badge.open == .6f) {
            POINT bridge{x + LONG((Island::cx + island.shape(1).half + 3) * island.scale),
                         LONG(19 * island.scale)};
            drawn &= WindowFromPoint(bridge) == island.window && pixel(bridge) != background;
        }
        if (badge.open > .95f) {
            POINT middle{x + LONG(badge.cx * island.scale), LONG(18 * island.scale)};
            POINT gap{x + LONG((Island::cx + notch::Layout::pairedWidth / 2 + 5) * island.scale), middle.y};
            drawn &= WindowFromPoint(middle) == island.window && pixel(middle) != background;
            clickThrough &= WindowFromPoint(gap) == panel;
            clear &= pixel(gap) == background;
        }
        auto dot = island.bell(1);
        if (dot.open > .95f) {
            POINT point{x + LONG(dot.cx * island.scale), LONG(18 * island.scale)};
            POINT gap{x + LONG((dot.cx + dot.half + 5) * island.scale), point.y};
            drawn &= WindowFromPoint(point) == island.window && pixel(point) != background;
            clickThrough &= WindowFromPoint(gap) == panel;
            clear &= pixel(gap) == background;
        }
        auto outline = island.shape(1);
        if (outline.tray > .99f) {
            POINT gap{x + w / 2, LONG((outline.bodyHeight() + notch::Layout::gap * .5f) * island.scale)};
            POINT band{x + w / 2, LONG(notch::Layout::rowY(outline.trayBox()) * island.scale)};
            clickThrough &= WindowFromPoint(gap) == panel;
            clear &= pixel(gap) == background;
            drawn &= WindowFromPoint(band) == island.window && pixel(band) != background;
        }
        bool pass = clear && clickThrough && drawn && GetForegroundWindow() != island.window;
        cout << (pass ? "PASS " : "FAIL ") << name << " transparent=" << clear << " through=" << clickThrough
             << " drawn=" << drawn << " " << w << "x" << h << " WARP=" << island.renderer->software << endl;
        if (!pass)
            ++failures;
    };
    inspect("no playback", 1, false);
    inspect("compact", 0, true);
    inspect("opening", .55f, true);
    inspect("player", 1, true);
    inspect("closing", .24f, true);
    inspect("idle", 0, false);
    island.work = {0xe896, L"下载更新", L"68%", .68f};
    island.updateActivity(0);
    island.activityMotion.set(.6f);
    inspect("liquid neck", 0, true);
    island.activityMotion.set(1);
    inspect("split", 0, true);
    island.options.on[notch::Options::Notifications] = true;
    island.reduced = island.visible = true;
    island.systemSignal({1, L"日历"}, .5);
    inspect("notification bell", 0, true);
    island.retireAlert(1);
    island.reduced = island.visible = false;
    island.options.on[notch::Options::Notifications] = false;
    inspect("footer", 1, true);
    inspect("activity", 0, false);
    island.eventVolume(72, false, 0);
    inspect("alert", 0, true);
    ShowWindow(island.window, SW_HIDE);
    DestroyWindow(panel);
    // Use only a private hidden test window. Observe the real Windows taskbar
    // event and verify that a non-WeChat application cannot raise a chat alert.
    auto pulse = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Lanpad test", WS_OVERLAPPEDWINDOW,
                                 0, 0, 2, 2, nullptr, nullptr, wc.hInstance, nullptr);
    bool gotSignal = false;
    island.options.on[notch::Options::WeChat] = true;
    island.visible = true;
    island.configureSignals(playing::clock());
    if (pulse && island.wechat.sink) {
        FLASHWINFO hint{sizeof(hint), pulse, FLASHW_TRAY, 1, 200};
        FlashWindowEx(&hint);
        auto until = GetTickCount64() + 800;
        while (!gotSignal && GetTickCount64() < until) {
            MSG msg{};
            while (PeekMessageW(&msg, island.window, island.wechat.message, island.wechat.message, PM_REMOVE)) {
                if (msg.wParam == HSHELL_FLASH && HWND(msg.lParam) == pulse)
                    gotSignal = true;
                DispatchMessageW(&msg);
            }
            if (!gotSignal)
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_POSTMESSAGE);
        }
        hint.dwFlags = FLASHW_STOP;
        FlashWindowEx(&hint);
    }
    island.options.on[notch::Options::WeChat] = false;
    island.configureSignals(playing::clock());
    bool safe = gotSignal && !island.chatTarget.window && !island.wechat.sink;
    cout << (safe ? "PASS " : "FAIL ") << "taskbar pulse delivered, unrelated window ignored, listener removed" << endl;
    failures += !safe;
    if (pulse)
        DestroyWindow(pulse);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    DeleteObject(wc.hbrBackground);
    return failures ? 1 : 0;
}
// 200% 缩放下，实际执行着色、内容绘制并读回像素，计时不包含显示器等待。
static int benchmarkSplit(bool cpu, bool music = false) {
    Island s;
    s.scale = 2;
    s.createSurface(cpu);
    auto &r = *s.renderer;
    playing::Snapshot audio;
    audio.track.available = audio.track.playing = true;
    audio.track.revision = 1;
    if (music) {
        audio.track.title = L"合成时钟测试";
        audio.track.artist = L"Lanpad";
        audio.track.duration = 180;
    }
    s.receive(audio, 0);
    if (music) {
        s.applyLyrics(notch::timedLyrics("[00:00]准备\n[00:01]<00:01>前半段<00:02>后半段<00:03>\n[00:03]结束"),
                      .01);
        s.expand(true, .1);
        s.tick(.7);
    }
    s.work = {0xe896, L"下载更新", L"68%", .68f};
    s.updateActivity(1);
    s.work = {};
    auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, r.fmt());
    Bitmap pixels;
    check(r.dc->CreateBitmap(SizeU(r.width, r.height), nullptr, 0, &props, &pixels));
    vector<double> times;
    int bad = 0, seams = 0, gaps = 0;
    for (int i = -20; i < 240; ++i) {
        if (i == 120)
            s.updateActivity(2);
        double t = i < 0 ? .95 : i < 120 ? 1. + .45 * i / 119 : 2. + .39 * (i - 120) / 119;
        auto b = s.shape(t), d = s.satellite(t);
        auto start = chrono::steady_clock::now();
        if (music)
            s.tick(max(t, 1.));
        s.paint(t);
        check(pixels->CopyFromBitmap(nullptr, r.screen.Get(), nullptr));
        D2D1_MAPPED_RECT map;
        check(pixels->Map(D2D1_MAP_OPTIONS_READ, &map));
        double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - start).count();
        if (i >= 0)
            times.push_back(ms);
        auto alpha = [&](float x, float y) {
            return map.bits[unsigned(y * 2) * map.pitch + unsigned(x * 2) * 4 + 3];
        };
        float space = d.cx - d.half - b.cx - b.half;
        if (music) {
            bad += alpha(b.cx, notch::Layout::lyricY) < 160 || alpha(4, 3) != 0 || s.lyricIndex != 1;
            check(pixels->Unmap());
            continue;
        }
        if (space >= 2 && space <= 5.75f) {
            ++seams;
            bad += alpha(b.cx + b.half + space / 2, 19) < 160;
        }
        if (space > 9) {
            ++gaps;
            bad += alpha(b.cx + b.half + 5, 19) != 0;
        }
        bad += alpha(b.cx, 3) < 160 || alpha(4, 3) != 0 || alpha(b.cx, 60) != 0;
        check(pixels->Unmap());
    }
    sort(times.begin(), times.end());
    cout << (music ? "Lyrics WARP=" : "Split & merge WARP=") << r.software << " frames=" << times.size()
         << " median_ms=" << times[119] << " p95_ms=" << times[227] << " joins=" << seams << " gaps=" << gaps
         << " failed=" << bad << endl;
    return bad || (!music && (!seams || !gaps)) || (cpu && !r.software);
}
#include "verify_shelf_benchmark.inl"
#include "verify_pull_benchmark.inl"
int main(int argc, char **argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    int result = 1;
    try {
        if (argc > 1 && string(argv[1]) == "--benchmark-pull")
            result = benchmarkPull(argc > 2 && string(argv[2]) == "--cpu");
        else if (argc > 1 && string(argv[1]) == "--benchmark-shelf")
            result = benchmarkShelf(argc > 2 && string(argv[2]) == "--cpu");
        else if (argc > 1 && string(argv[1]) == "--benchmark-music")
            result = benchmarkSplit(argc > 2 && string(argv[2]) == "--cpu", true);
        else if (argc > 1 && string(argv[1]) == "--benchmark-split")
            result = benchmarkSplit(argc > 2 && string(argv[2]) == "--cpu");
        else if (argc > 1 && string(argv[1]) == "--desktop")
            result = verifyDesktop(argc > 2 && string(argv[2]) == "--cpu");
        else
            result = verify(argc > 1 && string(argv[1]) == "--film");
    } catch (HRESULT hr) {
        cerr << "HRESULT 0x" << hex << unsigned(hr) << endl;
    }
    OleUninitialize();
    return result;
}
