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
using notch::Island;
struct Commands final : playing::Controller {
    unsigned calls = 0;
    playing::Action action{};
    double last = -1;
    playing::Snapshot read() override { return {}; }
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
                        !PtInRegion(mask, int(x * dpi), int(ceilf(b.height * dpi))) &&
                        b.half + b.shoulder < x && b.height < Island::canvasH;
                DeleteObject(mask);
            }
            expect(valid, "top anchor, input mask and overshoot fit at DPI");
        }
        s.pointerDown({x, 103}, 4);
        s.movePointer({x + 500, 240}, 4.04);
        s.leave(4.05);
        s.tick(4.4);
        expect(s.dragging() && s.flow.to && s.elapsed(4.4) == 244, "drag clamps and keeps island open");
        s.pointerUp({x + 500, 240}, 4.5);
        expect(commands.calls == 1 && commands.action == playing::Action::Seek && commands.last == 244,
               "seek committed once");
        s.pointerDown({x, 103}, 4.55);
        auto swapped = sample;
        swapped.track.revision = 2;
        s.receive(swapped, 4.58);
        s.pointerUp({x, 103}, 4.62);
        expect(commands.calls == 1 && !s.dragging(), "stale seek rejected");
        s.pointerDown({x, 163}, 5);
        s.pointerUp({x, 163}, 5.1);
        expect(commands.calls == 2 && commands.action == playing::Action::Toggle, "play hit test");
        swapped.track.next = swapped.track.seek = false;
        s.receive(swapped, 5.2);
        expect(s.hit({x + 65, 163}, 5.2) == Island::Body && s.hit({x, 103}, 5.2) == Island::Body,
               "unsupported controls not actionable");
        s.reduced = true;
        s.expand(false, 6);
        s.expand(true, 6.02);
        expect(!s.animated(6.1) && s.shape(6.1).height == 198, "reduced motion");
        Island interrupted;
        interrupted.receive(sample, 0);
        interrupted.expand(true, 0);
        interrupted.pointerDown({x, 103}, 1);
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
        expect(meter.lightX.value(1.26) < x + 5 && meter.interacting(1.26),
               "highlight smooths independently of input");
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
        test.createSurface();
        test.paint(0);
        RECT initialRect{};
        GetWindowRect(test.window, &initialRect);
        cout << "Hidden popup private commit increment, MiB: " << commit() - base
             << " system backdrop HRESULT success: " << test.glass << endl;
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
               "native region clips shoulders");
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
    s.glass = true;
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
    if (film) {
        for (int i = 0; i < 354; i++) {
            double at = i / 60.;
            if (i == 18)
                s.receive(sample, at);
            if (i == 76)
                s.movePointer({x, 1}, at);
            if (i == 139)
                s.movePointer({x + 65, 163}, at);
            if (i == 151)
                s.pointerDown({x + 65, 163}, at);
            if (i == 157) {
                s.pointerUp({x + 65, 163}, at);
                track.revision++;
                track.captured = at;
                track.position = 0;
                track.title = L"落日余温";
                track.artist = L"岚 · Lanpad";
                track.art = make_shared<preview::Image>(move(second));
                s.receive(sample, at);
            }
            if (i == 191)
                s.movePointer({x - 88, 103}, at);
            if (i == 201)
                s.pointerDown({x - 88, 103}, at);
            if (i >= 201 && i < 244)
                s.movePointer({x - 88 + 173 * smooth((i - 201) / 42.f), 103}, at);
            if (i == 244) {
                track.position = s.dragTime;
                track.captured = at;
                s.pointerUp({x + 85, 103}, at);
                s.receive(sample, at);
            }
            if (i == 265)
                s.movePointer({x + 20, 86}, at);
            if (i == 282)
                s.leave(at);
            if (i >= 18 && i % 3 == 0) {
                for (int j = 0; j < 6; ++j)
                    sample.levels[j] = .16f + .76f * powf(sinf(i * .107f - j * .62f), 2);
                s.receive(sample, at);
            }
            frame(at, L"");
        }
        return failed ? 1 : 0;
    }
    frame(0, L"island-idle.png");
    s.expand(true, .1);
    frame(.8, L"island-empty.png");
    s.flow.set(0);
    s.receive(sample, 1);
    frame(1.5, L"island-compact.png");
    s.movePointer({x, 1}, 2);
    s.tick(2.15);
    frame(2.20, L"island-mid.png");
    frame(3, L"island-player.png");
    s.pointerDown({x + 32, 103}, 3.1);
    frame(3.5, L"island-scrub.png");
    s.pointerUp({x + 32, 103}, 3.6);
    s.lyrics = notch::parseLyrics("[00:01]风把晨雾吹向山的另一边");
    s.lyricsOpen.set(1);
    s.tick(4.1);
    frame(4.5, L"island-lyrics.png");
    track.revision++;
    track.title = L"特别长的标题 · Long title testing 0123456789 and more";
    track.art = {};
    track.playing = false;
    track.seek = false;
    track.duration = 0;
    s.receive(sample, 4.6);
    frame(5.2, L"island-no-art.png");
    wallpaper.Reset();
    s.freeSurface();
    s.createSurface(true);
    s.paint(6);
    s.renderer->png(dir / L"island-cpu.png");
    expect(s.renderer->software, "WARP fallback rendered");
    return failed ? 1 : 0;
}
int main(int argc, char **argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    int result = 1;
    try {
        result = verify(argc > 1 && string(argv[1]) == "--film");
    } catch (HRESULT hr) {
        cerr << "HRESULT 0x" << hex << unsigned(hr) << endl;
    }
    OleUninitialize();
    return result;
}
