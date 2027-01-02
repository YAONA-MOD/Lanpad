#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dbt.h>
#include <shobjidl.h>
#include <ole2.h>
#include <imm.h>
#include <shellapi.h>
#include <psapi.h>
#include <appmodel.h>
#include <commdlg.h>
#pragma comment(lib,"comdlg32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")
#include "catalog.h"
#include "render.h"
#include "library.h"
#include "find.h"
#include "update.h"

using Clock = chrono::steady_clock;
double now() {
    static auto start = Clock::now();
    return chrono::duration<double>(Clock::now() - start).count();
}
constexpr UINT TrayMsg = WM_APP + 2, WakeMsg = WM_APP + 3;
constexpr wchar_t ClassName[] = L"Lanpad.Native.Launcher.1";
#include "media.h"
#include "finder.h"
#include "motion.h"
#include "nowplaying.h"
#include "island92.h"
#include "chrome.h"
#include "touchpad_input.h"
#include <numeric>
struct Grid {
    int cols, rows;
    float pitch, dy, cy, size, span, dots;
    int capacity() const { return cols * rows; }
    P pos(float cx, int index) const {
        int n = index % capacity();
        return {cx + (n % cols - (cols - 1) * .5f) * pitch, cy + (n / cols - (rows - 1) * .5f) * dy};
    }
};
#include "online.h"
#include "release_card.h"
#include "apply.h"
#include "widget.h"
#include "removal.h"
#include "airpods_setup.h"
struct Pad {
    DesktopCard desktopCard;
    HWND win = nullptr;
#include "features.inl"
#include "manager.inl"
#include "personal.inl"
#include "flows.inl"
#include "dock.inl"
#include "quick.inl"
    Renderer r;
    Catalog cat;
    Keys results;
    int columns = 7, style = 2, mode = 0, selected = -1;
    bool reduced = false, visible = false, menu = false, hotkey = false, test = false, captured = false,
         swiping = false, moving = false;
    double t = 0, wakeUntil = 0, lastWheel = -1, lastDrag = -1, noticeEnd = 0;
    Motion opening, page, fp, folder, filter, focus;
    array<Motion, 5> bloom;
    Motion lightX, lightY, searchHover, settingsHover, dragLift;
    P pressedAt{};
    double dragStamp = 0;
    P handSpeed{};
    // 吸附只作用于图案。鼠标的命中范围与标签都固定在格子上。
    P attraction(P center, float size, float hot) const {
        if (reduced || capturingGrid || moving || swiping || gesture || finger || ui.active())
            return {};
        float dx = pointed.x - center.x, dy = pointed.y - center.y;
        float d = (dx * dx + dy * dy) / (size * size);
        float pull = (.034f + .106f * hot) * expf(-.83f * d);
        float push = .029f * expf(-.65f * (d - 3) * (d - 3));
        return {dx * (pull - push), dy * (pull - push)};
    }
    float mergeLevel() const {
        if (!moving || inFolder() || over < 0 || over == down || over >= int(results.size()) ||
            marks.size() > 1 || !cat.apps.contains(results[over]) || !cat.apps.contains(dragKey))
            return 0;
        return reduced ? (t - dropStart > .5 ? 1.f : 0.f) : smooth(float((t - dropStart - .20) / .30));
    }
    P pointed = {};
    bool capturingGrid = false, gesture = false, gestureSub = false;
    double gestureTime = -10;
    float gesturePos = 0, gestureVelocity = 0;
    int gestureAnchor = 0;
    float startSize = 83, previewY = -11;
    int iconMode = 0;
    bool catchPage = false;
    UINT32 finger = 0;
    float reducedPageFrom = 0;
    bool reducedSub = false;
    int wheelDirection = 0;
    float paneProgress() const { return reduced ? 1.f : folder.value(t); }
    Box morphBox() const {
        float v = clamp(paneProgress(), 0.f, 1.08f);
        return centered(lerp(origin.x, cx(), v), lerp(origin.y + previewY, cy(), v),
                        lerp(startSize, 946.f, v), lerp(startSize, 680.f, v));
    }
    struct FirstTiles {
        vector<App> apps;
        vector<vector<UINT32>> pixels;
        vector<future<void>> jobs;
    };
    // Begin decoding before D3D initialization. Tasks only read the copied application records.
    unique_ptr<FirstTiles> startTiles(bool cold) {
        if (!win || quick || visible || (!cold && !r.dc))
            return {};
        auto job = make_unique<FirstTiles>();
        auto &batch = job->apps;
        auto add = [&](const wstring &key) {
            auto a = cat.apps.find(key);
            if (a != cat.apps.end() && cold && parked && generation == restingGeneration &&
                restingIcons.contains(a->second.name))
                return;
            if (a != cat.apps.end() && (cold || !r.icons.contains(a->second.name)))
                batch.push_back(a->second);
        };
        for (int i = 0; i < min(int(visibleRoot.size()), columns * opt[Rows]); i++) {
            auto &k = visibleRoot[i];
            if (cat.apps.contains(k))
                add(k);
            else if (auto it = folderView.find(k); it != folderView.end()) {
                auto &items = it->second;
                for (int j = 0; j < min(4, int(items.size())); j++)
                    add(items[j]);
            }
        }
        if (batch.empty())
            return {};
        WIN32_FIND_DATAW match{};
        auto first = FindFirstFileW((dataDir / L"Glass" / L"*.custom").c_str(), &match);
        bool custom = first != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_NOT_FOUND;
        if (first != INVALID_HANDLE_VALUE)
            FindClose(first);
        int lanes = batch.size() >= 16 ? clamp(int(thread::hardware_concurrency() / 2), 2, 6) : 1;
        job->pixels.resize(batch.size());
        auto read = [data = job.get(), lanes, variant = iconMode, palette = theme, custom](int start) {
            for (int i = start; i < int(data->apps.size()); i += lanes)
                data->pixels[i] = Renderer::decode(data->apps[i], variant, palette, custom);
        };
        for (int i = 1; i < lanes; i++)
            job->jobs.emplace_back(async(launch::async, read, i));
        if (cold)
            job->jobs.emplace_back(async(launch::async, read, 0));
        else
            read(0);
        return job;
    }
    void finishTiles(unique_ptr<FirstTiles> batch) {
        if (!batch)
            return;
        r.iconStyle = iconMode;
        r.radiusPC = opt[Roundness];
        for (auto &task : batch->jobs)
            task.get();
        for (size_t i = 0; i < batch->apps.size(); i++) {
            r.icons[batch->apps[i].name] = r.upload(batch->pixels[i]);
            vector<UINT32>().swap(batch->pixels[i]);
        }
    }
    void primePage() {
        if (!win || quick || visible || !r.dc)
            return;
        if (r.iconStyle != iconMode) {
            r.icons.clear();
            r.iconStyle = iconMode;
        }
        r.radiusPC = opt[Roundness];
        finishTiles(startTiles(false));
    }
    void reveal(bool enter) {
        if (enter) {
            primePage();
            flying.clear();
        }
        float dest = enter ? 1.f : 0.f;
        if (attached96 && quick && !reduced) {
            if (enter && opening.value(t) <= .001f)
                searchFocus96.set(0);
            animate(searchFocus96, dest, enter ? .205f : .125f, 2);
        }
        bool launching = !enter && !flying.empty() && !reduced;
        animate(opening, dest, enter ? OpenTime : launching ? .32f : .29f, enter ? 0 : launching ? 2 : 1);
        for (int i = 0; i < 5; i++) {
            float delay = reduced ? 0.f : (enter ? i * .030f : (4 - i) * .013f);
            bloom[i].bounce = opening.bounce;
            bloom[i].damping = opening.damping;
            bloom[i].go(dest, t, effect(enter ? .415f : .235f),
                        reduced               ? 2
                        : mode == 1 || !enter ? 1
                                              : 0,
                        delay);
        }
        wakeUntil = max(wakeUntil, t + (reduced ? .13 : enter ? .55 : .30));
    }
    void setupLight(P p) {
        pointed = p;
        mouse = p;
        lightX.set(p.x);
        lightY.set(p.y);
    }
    void lightTarget(P p) {
        if (reduced)
            return;
        animate(lightX, p.x, .17f, 1);
        animate(lightY, p.y, .17f, 1);
        float sf = inside(searchBox(), p) ? 1.f : 0.f, st = inside(settings(), p) ? 1.f : 0.f;
        if (searchHover.to != sf)
            animate(searchHover, sf, .18f, 1);
        if (settingsHover.to != st)
            animate(settingsHover, st, .20f);
    }
    wstring opened, query, composition, tip, dragKey;
    map<wstring, Motion> hover, press;
    struct Shift {
        Motion x, y;
    };
    map<wstring, Shift> shifts;
    int down = -1, over = -1;
    P anchor = {}, mouse = {}, origin = {};
    float dragStart = 0, vx = 0, previousX = 0;

    float cx() const { return r.W / 2 - (quick?192.f*clamp(sideOpen.value(t),0.f,1.026f):0.f); }
    float cy() const { return r.H / 2; }
    bool inFolder() const { return !opened.empty() && folder.to > 0; }

    Grid grid(bool sub) const {
        if (sub)
            return {5, 3, 172, 178, cy() + 17, 88, 946, cy() + 303};
        if (searching())
            return {1, 8, 710, 74, 498, 46, r.W, 900};
        int rows = opt[Rows];
        float pitch = min({r.W * (opt[Dock] && opt[Side] ? .755f : .81f) / columns * opt[GapX] / 100, 238.f,
                           (r.W - 155) / (columns - 1)});
        float dotsY = r.H - (opt[Dock] && !opt[Side] ? 147.f : 82.f);
        float middle = cy() + (opt[Dock] && !opt[Side] ? -21.f : 9.f);
        float available = 2 * min(middle - 139, dotsY - middle - 20);
        float dy =
            min({191.f * opt[GapY] / 100, r.H * .183f * opt[GapY] / 100, (available - 111) / (rows - 1)});
        float size = min({83.f * opt[TileScale] / 100, pitch * .69f, dy - (opt[Names] ? 40.f : 17.f)});
        return {columns, rows, pitch, dy, middle, size, r.W, dotsY};
    }
    Box panel() const { return centered(cx(), cy(), 946, 680); }
    Box searchBox() const {
        if (quick && attached96)
            return attachedField();
        if (quick)
            return centered(cx(), 100, 730, 84);
        return centered(cx(), 96,
                        264 + focus.value(t) * (query.empty() ? 91 : 290) + searchHover.value(t) * 6, 42);
    }
    Box settings() const { return centered(cx() + grid(false).pitch * (columns - 1) * .5f, 96, 42, 42); }
    Keys &list(bool sub) { return sub ? folderView.at(opened) : results; }
    Motion &pager(bool sub) { return sub ? fp : page; }
    int pages(bool sub) {
        int n = grid(sub).capacity();
        return max(1, (int(list(sub).size()) + n - 1) / n);
    }
    int current(bool sub) { return int(pager(sub).to + .5f); }
    float effect(float secs) const { return reduced ? .12f : secs * 100 / opt[Speed]; }
    void animate(Motion &m, float val, float dur, int kind = 0) {
        // 改弹力时先采样旧曲线，快速回拨仍继承原来的速度。
        auto prior = m.state(t);
        m.bounce = 1 + (opt[Bounce] - 100) * .0045f;
        m.damping = opt[Damping] * .01f;
        m.go(val, t, effect(dur), reduced ? 2 : mode == 1 && (kind == 0 || kind == 4) ? 1 : kind);
        m.from = prior.first;
        m.v0 = reduced ? 0 : prior.second;
        wakeUntil = max(wakeUntil, t + effect(dur) + ((dur == OpenTime || dur == FolderTime) ? .14 : .01));
    }
    void notice(wstring s) {
        tip = s;
        noticeEnd = t + 2.4;
        wakeUntil = max(wakeUntil, t + .25);
        if (win)
            SetTimer(win, 8, 2130, nullptr);
    }
#include "displays.inl"
#include "spotlight.inl"
    void prefs(bool save) {
        if (!save) {
            tuning(false);
            glass::automaticAI = opt[LocalAI] != 0;
        }
        if (save && !test) {
            if (!atomicWrite(dataDir / prefFile(), to_wstring(columns) + L"\n" + to_wstring(style) + L"\n" +
                                                       to_wstring(mode) + L"\n" + to_wstring(iconMode) +
                                                       L"\n" + to_wstring(theme) + L"\n" + output))
                notice(L"设置无法保存");
        } else if (!save) {
            auto l = lines(dataDir / prefFile());
            if (l.size() < 3)
                l = lines(dataDir / L"prefs.txt");
            auto device = lines(dataDir / L"display.txt");
            if (!device.empty())
                output = device.front() == L"auto" ? L"" : device.front();
            if (l.size() >= 3) {
                columns = clamp(_wtoi(l[0].c_str()), 6, 8);
                style = clamp(_wtoi(l[1].c_str()), 0, 3);
                iconMode = l.size() >= 4 ? clamp(_wtoi(l[3].c_str()), 0, 5) : 0;
                mode = clamp(_wtoi(l[2].c_str()), 0, 2);
                theme = l.size() > 4 ? clamp(_wtoi(l[4].c_str()), 0, 3) : 0;
                if (device.empty())
                    output = l.size() > 5 ? l[5] : L"";
            }
        }
        if (!opt[Content])
            index.textFiles.clear();
        if (!opt[UsageRank])
            index.hours.clear();
        BOOL enabled = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
        reduced = !enabled || mode == 2;
    }
    void reset() {
        dismissPeek();
        entrances.clear();
        dockGrowth.set(0);
        barMoving = false;
        packPreview.clear();
        arranging = false;
        jiggle.set(0);
        clearThumb();
        cancelFiles();
        resultGroup = 0;actionOpen.set(0);pickedFiles66.clear();selectionStart=-1;rename66=false;scaleDrag=false;tabGlass.set(0);photoShow.set(0);
        previousQuery.clear();
        ui = Chrome{};
        recording = -1;
        quickHeight.set(0);
        resizeAtRest = false;
        dockDown.clear();
        dockDragging = false;
        rebuildDock();
        needsLayer = true;
        clearBatch();
        edge = 0;
        dragLift.set(0);
        handSpeed = {};
        gesture = false;
        finger = 0;
        searchHover.set(0);
        settingsHover.set(0);
        for (auto &m : bloom)
            m.set(1);
        r.blurReady = false;
        opened.clear();
        query.clear();
        positionText(0);
        selectingText=false;
        composition.clear();

        buildViews();
        results = visibleRoot;
        selected = over = down = -1;
        shifts.clear();
        hover.clear();
        press.clear();

        page.set(0);
        fp.set(0);
        folder.set(0);
        filter.set(1);
        focus.set(0);
        lastWheel = -1;
        noticeEnd = 0;
        swiping = moving = captured = false;
        dragKey.clear();
    }
    void search() {
        rememberRows();pickedFiles66.clear();selectionStart=-1;actionOpen.set(0);rename66=false;
        resetBlink = true;
        photoPath.clear();
        priorImage.Reset();
        transitionImage.Reset();
        releaseMedia();
        keyboardFile=false;
        if (arranging)
            arrange(false);
        if (query != previousQuery) {
            bool mediaShortcut = previousQuery.starts_with(L"@图片") || previousQuery.starts_with(L"@视频") ||
                                 previousQuery.starts_with(L"@音频");
            previousQuery = query;
            if (query == L"@图片" || query.starts_with(L"@图片 ")) resultGroup = 5;
            else if (query == L"@视频" || query.starts_with(L"@视频 ")) resultGroup = 6;
            else if (query == L"@音频" || query.starts_with(L"@音频 ")) resultGroup = 7;
            else if (query.empty() || resultGroup < 5 || mediaShortcut ||
                     query.front() == L'@' || query.front() == L'>' || query.front() == L'#')
                resultGroup = 0;
        }
        previewPath.clear();
        over = -1;
        gesture = false;
        r.blurReady = false;

        shifts.clear();
        cursorY.set(0);
        clearBatch();
        results = matches();
        if (results.empty() && !filePending && sideOpen.to) animate(sideOpen, 0, .28f, 4);
        if(tabGlass.to!=resultGroup)animate(tabGlass,float(resultGroup),.36f,4);
        page.set(0);
        fitQuick();
        selected = (searching() && !results.empty()) ? 0 : -1;
        filter.set(0);
        animate(filter, 1, .30f, 1);
        animate(focus, query.empty() ? 0 : 1, .26f);
        clearHover();
    }
    void clearHover() {
        for (auto &[k, m] : hover)
            if (m.to)
                animate(m, 0, HoverTime, 1);
        over = -1;
    }
    void gotoPage(int p, float velocity = 0) {
        bool sub = inFolder();
        p = clamp(p, 0, pages(sub) - 1);
        auto &m = pager(sub);
        if (p == current(sub) && !swiping && !gesture && m.duration != 0)
            return;
        gesture = false;
        if (reduced) {
            reducedSub = sub;
            reducedPageFrom = roundf(m.value(t));
        }
        animate(m, float(p), PageTime - .08f*min(1.f,abs(velocity)/4.f), 3);
        fitQuick();
        if (win && !test && !sub)
            SetTimer(win, 65, 165, nullptr);
        if (!reduced && velocity != 0)
            m.v0 = clamp(velocity, -4.f, 4.f);
        if (!reduced && abs(m.from - m.to) < .04f)
            m.v0 = clamp(m.v0, -1.1f, 1.1f);
        clearHover();
        selected = -1;
    }
    void openFolder(wstring key, P p) {
        clearBatch();
        dismissPeek();
        gesture = false;
        if (opened != key) {
            folder.set(0);
            r.blurReady = false;
            opened = key;
            origin = p;
            float h = hover[key].value(t), pressV = press[key].value(t);
            startSize = grid(false).size * (1 + (reduced ? 0 : .067f * h - .043f * pressV));
            previewY = -11 - (reduced ? 0 : 4 * h);
            fp.set(0);
        }
        selected = -1;
        clearHover();
        animate(folder, 1, FolderTime, 3);
    }
    void closeFolder() {
        clearBatch();
        clearHover();
        selected = -1;
        gesture = false;
        animate(folder, 0, .36f, 1);
    }
#include "preload.inl"
#include "organize.inl"
#include "batch.inl"
#include "desktop.inl"
    void save(bool remember = true) {
        deskChanged();
        if (remember)
            checkpoint();
        committed = {cat.root, cat.groups};
        clearBatch();
        r.blurReady = false;
        if (!test && !cat.save(layoutFile()))
            notice(L"布局无法保存，请检查目录权限");
        buildViews();
        results = matches();
        selected = -1;
        clearHover();
        if (current(false) >= pages(false))
            page.set(float(pages(false) - 1));
        if (inFolder() && current(true) >= pages(true))
            fp.set(float(pages(true) - 1));
    }
    void paintTile(const wstring &k, P p, const Grid &g, float alpha, float factor, bool pick,
                   bool ghost = false, float labelAlpha = 1) {
        if (alpha <= .002f || factor <= .005f)
            return;
        float hoverV = hover.contains(k) ? hover.at(k).value(t) : 0;
        float pressed = press.contains(k) ? press.at(k).value(t) : 0;
        float lift = ghost && !reduced ? clamp(dragLift.value(t), 0.f, 1.08f) : 0;
        if (ghost) {
            hoverV = 0;
            pressed = 0;
        }
        if (k == flying && !reduced && !opening.to && !capturingGrid) {
            float phase = clamp1(float(t - flightTime) / effect(.32f));
            pressed = 0;
            factor *= .91f + .37f * out(phase * 1.54f) + .052f * sinf(phase * 8.f) * (1 - phase);
            p.y -= 29 * smooth(phase);
            labelAlpha *= 1 - smooth(phase * 3);
            alpha *= 1 - smooth((phase - .45f) / .55f);
        }
        float f = 1 + (reduced ? 0 : hoverV * opt[Zoom] * .01057f - pressed * .043f + .094f * lift);
        if (moving && dragKey == k && !ghost)
            alpha *= .22f;
        float size = g.size * f, iy = -11 - hoverV * (reduced ? 0 : 4);
        auto dc = r.dc.Get();
        Mat prev;
        dc->GetTransform(&prev);
        dc->SetTransform(Mat::Scale(factor, factor) * Mat::Translation(p.x, p.y) * prev);
        // 悬停时只改变图标高度、折射边缘和投影，标签始终留在原位。
        auto drift = attraction({p.x, p.y - 11}, size, hoverV);
        iy += drift.y - lift * 5;
        float jig = (!reduced && !ghost && !capturingGrid) ? clamp1(jiggle.value(t)) : 0;
        float wobble =
            jig > 0 ? jig * 1.45f * sinf(float(fmod(t, 60.)) * 19 + float(hash<wstring>{}(k) % 471)) : 0;
        float stretch = ghost && !reduced ? .043f * lift * expf(float(min(0., dragStamp - t)) * 16) *
                                                (abs(handSpeed.x) - abs(handSpeed.y))
                                          : 0;
        auto surface = Mat::Scale(factor * (1 + stretch), factor * (1 - stretch)) *
                       Mat::Rotation(wobble, {0, iy}) * Mat::Translation(p.x + drift.x, p.y) * prev;
        dc->SetTransform(surface);
        auto box = centered(0, iy, size, size);
        auto h = reduced || capturingGrid ? 0.f : clamp1(hoverV);
        float px = clamp((pointed.x - p.x) / (size * .65f), -1.f, 1.f) * h;
        float py = clamp((pointed.y - p.y - iy) / (size * .65f), -1.f, 1.f) * h;
        // 按下位置形成反向力矩，抬手后恢复。拖动时投影跟随手速偏移。
        if (!reduced && pressed > .001f) {
            px = lerp(px, clamp((p.x - pressedAt.x) / size, -.66f, .66f), clamp1(pressed));
            py = lerp(py, clamp((p.y - 11 - pressedAt.y) / size, -.66f, .66f), clamp1(pressed));
        }
        if (ghost) {
            float age = float(max(0., t - dragStamp));
            float lag = lift * expf(-age * 12) * cosf(age * 26);
            px = handSpeed.x * lag;
            py = handSpeed.y * lag;
        }
        bool tilted =
            !reduced && !capturingGrid && (h > .001f || pressed > .001f || lift > .001f) && iconMode != 1;
        // 绕图标中心透视倾斜。光斑和阴影沿相反方向移动，文字不受矩阵影响。
        auto tilt = Matrix4x4F::Translation(0, -iy, 0) * Matrix4x4F::RotationX(-py * 8.f) *
                    Matrix4x4F::RotationY(px * 8.f) * Matrix4x4F::PerspectiveProjection(360.f) *
                    Matrix4x4F::Translation(0, iy, 0);
        auto proj = tilted ? &tilt : nullptr;
        dc->DrawBitmap(r.shadow.Get(),
                       centered(-px * 4, iy + 3 + 6 * h - py * 3 + lift * 12,
                                size * (1.39f + .08f * h + .22f * lift), size * (1.4f + .24f * lift)),
                       clamp1(alpha * (.29f + .22f * h + .34f * lift) * opt[Shade] * .01f),
                       D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        if (!reduced && h > .01f)
            dc->DrawBitmap(r.shadow.Get(), centered(-px * 6, iy + 9 - py * 5, size * 1.24f, size * 1.26f),
                           .105f * h * alpha * opt[Shade] * .01f);
        if (pick)
            r.roundBox(centered(0, iy, size + 9, size + 9), size * .272f, 0xffffff, .94f * alpha, 1.9f);
        if (cat.groups.contains(k)) {
            auto plate = r.liquid.mini.find(k);
            auto face = plate != r.liquid.mini.end() ? plate->second.art.Get() : r.folderGlass.Get();
            dc->DrawBitmap(face, &box, clamp1(alpha),
                           proj || r.software ? D2D1_INTERPOLATION_MODE_LINEAR : D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,
                           nullptr, proj);
            auto &items = folderView.at(k);
            array<wstring, 4> names{};
            for (int j = 0; j < min(4, int(items.size())); ++j)
                names[j] = cat.apps.at(items[j]).name;
            if (!r.folderTile(k, names, box, alpha, proj)) {
                for (int j = 0; j < min(4, int(items.size())); j++) {
                    float x = (j % 2 - .5f) * size * .405f, y = iy + (j / 2 - .5f) * size * .405f;
                    r.icon(cat.apps.at(items[j]), x, y, size * .357f, alpha, proj);
                }
            }
        } else
            r.icon(cat.apps.at(k), 0, iy, size, alpha * (1 - .14f * pressed), proj, px * 2.7f, py * 2.7f);
        if (opt[Roundness] == 24 && iconMode != 1 && iconMode != 3 && !cat.groups.contains(k)) {
            float ambient = reduced ? .12f
                                    : .13f + .12f * expf(-powf((pointed.x - p.x) / 265.f, 2) -
                                                         powf((pointed.y - p.y) / 220.f, 2));
            dc->DrawBitmap(r.glint.Get(), box, alpha * ambient);
        }
        if (opt[Roundness] == 24 && tilted && iconMode != 3 && r.liquid.sheen.art)
            dc->DrawBitmap(r.liquid.sheen.art.Get(), &box, clamp1(alpha * (h + lift)),
                           D2D1_INTERPOLATION_MODE_LINEAR, nullptr, proj);
        drawStatus(k, -size * .406f, iy - size * .406f, size, alpha);
        if(newKeys.contains(k)&&!arranging){
            r.circle(-size*.42f,iy+size*.42f,6,alpha*.94f,0,0x0e3057);
            r.circle(-size*.42f,iy+size*.42f,4.6f,alpha,0,0x43b5ff);
            r.circle(-size*.42f-1,iy+size*.42f-1.4f,1.7f,alpha*.66f);
        }
        dc->SetTransform(Mat::Scale(factor, factor) * Mat::Translation(p.x, p.y) * prev);
        int width = int(g.pitch - 25);
        float y = g.size * .5f + 8.5f;
        auto title = displayName(k);
        if (title.starts_with(L"Adobe "))
            title.erase(0, 6);
        if (title.starts_with(L"Blackmagic "))
            title.erase(0, 11);
        if (title.starts_with(L"Application Verifier ("))
            title.erase(0, 12);
        if (title == L"Application Stack Builder")
            title = L"Stack Builder";
        if (title.ends_with(L" - 快捷方式"))
            title.resize(title.size() - 7);
        if (opt[Names])
            r.text(title, 0, y, width, 27, 15, alpha * labelAlpha * (.96f + .04f * h), 450, true,
                   .24f + .55f * smooth((r.ambientAt(p) - .22f) / .5f));
        dc->SetTransform(prev);
    }
    bool arranging = false;
    Motion jiggle;
    Box doneBox() const { return centered(cx(), opened.empty() ? 96.f : r.H - 36, 230, 42); }
    void arrange(bool on) {
        arranging = on;
        if (win)
            KillTimer(win, 72);
        animate(jiggle, on ? 1.f : 0.f, .25f, 4);
        if (!on)
            clearBatch();
    }
    void holdItem() {
        if (captured && !swiping && !moving && down >= 0 && !dragKey.empty() && !searching() &&
            !ui.active() && hypotf(anchor.x - mouse.x, anchor.y - mouse.y) < opt[Threshold]) {
            arrange(true);
            animate(press[dragKey], 0, .26f, 4);
        }
    }
    bool scrubbingPages = false;
    wstring flying;
    double flightTime = -1;
    Motion previewOpen;
    void scrubPage(P p) {
        int n = pages(inFolder());
        int i = clamp(int(round((p.x - cx()) / 22 + (n - 1) * .5f)), 0, max(0, n - 1));
        if (i != current(inFolder()))
            gotoPage(i);
    }
    void dots(bool sub, float alpha) {
        auto g = grid(sub);
        int n = pages(sub);
        if (n <= 1 || (!sub && dockAt(mouse) >= 0 && !ui.active()))
            return;
        float at = pager(sub).value(t), start = cx() - (n - 1) * 11.f;
        for (int i = 0; i < n; i++) {
            float d = clamp1(abs(at - i));
            r.circle(start + i * 22.f, g.dots, 3.5f - .35f * d, (.46f - .13f * d) * alpha);
        }
        if (scrubbingPages && sub == inFolder() && !capturingGrid) {
            float mix = clamp1(previewOpen.value(t));
            int pageIndex = current(sub), cap = g.capacity();
            float mid = start + 22 * pageIndex, dy = g.dots - 92 + 15 * (1 - mix),
                  pitch = min(23.f, 97.f / g.rows);
            auto rect = centered(mid, dy, g.cols * pitch + 34, 146);
            r.roundBox(rect, 22, 0x101d32, .93f * mix);
            r.roundBox(rect, 22, 0xd0efff, .47f * mix, 1.f);
            auto &v = list(sub);
            for (int j = 0; j < cap && cap * pageIndex + j < int(v.size()); ++j) {
                auto &k = v[cap * pageIndex + j];
                float xx = mid + pitch * (j % g.cols - (g.cols - 1) * .5f),
                      yy = dy - 12 + pitch * (j / g.cols - (g.rows - 1) * .5f);
                if (cat.apps.contains(k))
                    r.icon(cat.apps.at(k), xx, yy, pitch * .8f, mix);
                else
                    r.roundBox(centered(xx, yy, pitch * .76f, pitch * .76f), 4, 0xd2eaff, .62f * mix);
            }
            r.caption(to_wstring(pageIndex + 1) + L"  /  " + to_wstring(n), mid, dy + 52, 119, 14, mix, 550);
        }
        float x = start + 22 * at;
        float v = clamp(pager(sub).state(t).second, -8.f, 8.f);
        float stretch = reduced ? 0 : abs(sinf(at * 3.14159f)) * 5 + .75f * abs(v);
        r.roundBox(centered(x - .24f * v, g.dots, 8.f + stretch, 7.6f), 3.8f, 0xffffff, alpha);
    }
    void tiles(bool sub, float alpha) {
        if (!sub && !query.empty()) {
            drawSpot();
            return;
        }
        Grid g = grid(sub);
        auto &items = list(sub);
        auto [at, velocity] = pager(sub).state(t);
        // 按同一帧的瞬时速度计算行间惯性，快速反向时保留速度和位置。
        const float glide = reduced || moving || capturingGrid ? 0.f : tanhf(velocity * .062f);
        if (reduced && reducedSub == sub && pager(sub).active(t)) {
            float mix = clamp1(float((t - pager(sub).start) / pager(sub).duration));
            at = mix < .5f ? reducedPageFrom : pager(sub).to;
            alpha *= smooth(abs(2 * mix - 1));
        }
        int cap = g.capacity();
        float mix = filter.value(t);
        int start = max(0, int(floor(at)) * cap), end = min(int(items.size()), (int(ceil(at)) + 1) * cap);
        for (int i = start; i < end; i++) {
            auto &k = items[i];
            auto p = g.pos(cx(), i);
            float off = i / cap - at;
            p.x += off * g.span;
            float scale = reduced ? 1 : 1 - .09f * clamp1(abs(off)),
                  a = alpha * (1 - .26f * clamp1(abs(off)));
            if (!sub && k == opened) {
                if (!capturingGrid) {
                    float f = clamp1(folder.value(t));
                    if (reduced)
                        paintTile(k, p, g, a * (1 - f), scale, false);
                    else if (f < .28f)
                        r.text(displayName(k), p.x, p.y + g.size * .5f + 8.5f, int(g.pitch - 25), 27, 15,
                               1 - smooth(f / .28f), 450, true);
                }
                continue;
            }
            if (!sub && !reduced && !capturingGrid) {
                // 按离屏幕中心的距离分组，中心先展开，外围随后归位。
                auto q = g.pos(cx(), i);
                float radius = hypotf((q.x - cx()) / (r.W * .5f), (q.y - cy()) / (r.H * .5f));
                int band = clamp(int(radius * 4.3f), 0, 4);
                float v = lerp(bloom[band].value(t), bloom[min(4, band + 1)].value(t),
                               clamp1(radius * 4.3f - band));
                v=min(1.077f,v);
                float shift = 1 - v;
                float depth = 1 / (1 + shift * (.105f + .074f * radius));
                p.x -= (.244f + .076f * radius) * (q.x - cx()) * shift;
                p.y -= (.256f + .066f * radius) * (q.y - cy()) * shift;
                scale *= (.61f + .39f * v) * depth;
                if (k == flying && !opening.to) {
                    p = q;
                    scale = 1;
                    v = 1;
                }
                a *= out(clamp1(v) * 1.65f);
            }
            if (glide && pager(sub).active(t)) {
                float row = (i % cap) / g.cols - (g.rows - 1) * .5f;
                p.x += glide * min(2.6f, abs(row)) * (sub ? 4.f : 7.f);
                scale *= 1 - .026f * abs(glide);
            }
            float labelAlpha = 1;
            if (sub) {
                // 预览中的四个图标沿自己的轨迹进入首行；后续图标从面板内部错峰浮起。
                float z = clamp(folder.value(t), 0.f, 1.08f), v = clamp1(z);
                labelAlpha = smooth((v - .76f) / .22f);
                if (reduced) {
                    a *= v;
                } else if (i < 4) {
                    float preview = startSize * .357f / g.size;
                    float u = z - .082f * float(i) * v * (1 - v);
                    float x0 = origin.x + (i % 2 - .5f) * startSize * .405f;
                    float y0 = origin.y + previewY + (i / 2 - .5f) * startSize * .405f;
                    float h0 = preview + (1 - preview) * u;
                    p.x = lerp(x0, p.x, u);
                    p.y = lerp(y0, p.y - 11, u) + 11 * h0 - (14 + 4 * i) * v * (1 - v);
                    scale *= h0;
                } else {
                    float k2 = clamp1((v - .50f) / .5f);
                    int row = (i % cap) / g.cols;
                    float enter = smooth((k2 - row * .12f) / .74f);
                    float v2 = enter;
                    if (folder.to == 1 && folder.active(t) && folder.from == 0) {
                        float q = float(t - folder.start) - .088f - .032f * row;
                        v2 = min(enter, out(q / .20f));
                    }
                    a *= v2;
                    p.x = lerp(origin.x, p.x, z);
                    p.y = lerp(origin.y + previewY, p.y, z) + 18 * (1 - v2);
                    scale *= (.65f + .35f * v2) * (.34f + .66f * z);
                }
            }
            if (!sub && mix < 1) {
                a *= mix;
                scale *= reduced ? 1 : .92f + .08f * mix;
            }
            if (sub == inFolder() && shifts.contains(k)) {
                auto &d = shifts.at(k);
                p.x += d.x.value(t);
                p.y += d.y.value(t);
            }
            if (p.x < -g.pitch || p.x > r.W + g.pitch)
                continue;
            if (!sub && i == over) {
                a *= 1 - mergeLevel();
                if (moving && down != i && !reduced && cat.groups.contains(k)) {
                    float magnet = out(float(t - dropStart) * 5);
                    scale *= 1 + .087f * magnet;
                    p.x += (mouse.x - p.x) * .095f * magnet;
                    p.y += (mouse.y - p.y) * .095f * magnet;
                }
            }
            paintTile(k, p, g, a, scale, sub == inFolder() && i == selected, false, labelAlpha);
        }
        if (items.empty() && (!sub || folder.value(t) > .96f))
            r.text(sub ? L"右键点击应用，可将它移入此文件夹" : L"没有找到匹配的应用", cx(), cy(), 650, 50, 22,
                   alpha * .86f);
        dots(sub, sub ? alpha * smooth((folder.value(t) - .89f) / .11f) : alpha);
    }
    void header() {
        auto b = searchBox();
        float y = 96;
        float f = focus.value(t);
        if (r.liquid.search.art)
            r.dc->DrawBitmap(r.liquid.search.art.Get(), b);
        if (f > .001f)
            r.roundBox(b, 21, 0xffffff, .28f * clamp1(f), 1);
        bool empty = query.empty() && composition.empty();
        float x = empty ? cx() - 24 : b.left + 25;
        if (arranging) {
            r.caption(L"整理中     ·     完成   Esc", cx(), y, 215, 16, 1, 550);
        } else {
            r.circle(x, y - 1, 5.65f, .80f, 1.55f);
            r.line(x + 4, y + 3, x + 8.3f, y + 7.3f, 1.7f, .80f);
            if (empty) {
                r.text(L"搜索", cx() + 10, y, 158, 34, 15, .84f);
                paintCaret(cx() - 9, y, 18);
            } else {
                paintSearch(b.left + 46, b.right - 46, y, 17);
                float u = b.right - 24;
                r.circle(u, y, 9, .25f);
                cross(u, y, 3.6f, 1);
            }
        }
        auto set = settings();
        x = (set.left + set.right) / 2;
        if (r.liquid.settings.art)
            r.dc->DrawBitmap(r.liquid.settings.art.Get(), set, .86f);
        for (int i = -1; i <= 1; i++) {
            float yy = y + i * 5.6f, xx = x + (i == 0 ? 3.5f : -3.5f) * (1 - 1.65f * settingsHover.value(t));
            r.line(x - 9, yy, xx - 2.1f, yy, 1.4f, .82f);
            r.line(xx + 2.1f, yy, x + 9, yy, 1.4f, .82f);
            r.circle(xx, yy, 2.1f, .9f, 1.35f);
        }
    }
    void cross(float x, float y, float d, float alpha) {
        r.line(x - d, y - d, x + d, y + d, 1.8f, alpha);
        r.line(x - d, y + d, x + d, y - d, 1.8f, alpha);
    }
    void prepareGlass() {
        pointed = reduced ? P{cx(), 0} : P{lightX.value(t), lightY.value(t)};
        auto &lens = r.liquid;
        auto dc = r.dc.Get();
        if (r.iconStyle != iconMode) {
            r.icons.clear();
            r.iconStyle = iconMode;
            r.blurReady = false;
        }
        if (opened.empty() || !r.blurReady) {
            lens.draw(dc, lens.search, searchBox(), 21, pointed,
                      max(searchHover.value(t) * .5f, focus.value(t)), 0);
            lens.draw(dc, lens.settings, settings(), 21, pointed, settingsHover.value(t), 0);
            if (dockVisible())
                lens.draw(dc, lens.dock, dockBox(), 30, pointed, 0, 10, 1);
            if (!query.empty())
                lens.draw(dc, lens.spot, outerSpot(), 29, pointed, 0, 8, 1);
            auto g = grid(false);
            float offset = page.value(t);
            for (auto &[k, group] : cat.groups) {
                auto it = find(results.begin(), results.end(), k);
                if (it == results.end())
                    continue;
                int slot = int(it - results.begin());
                auto p = g.pos(cx(), slot);
                p.x += (slot / g.capacity() - offset) * g.span;
                if (p.x < -g.pitch || p.x > r.W + g.pitch)
                    continue;
                lens.draw(dc, lens.mini[k], centered(p.x, p.y - 11, g.size, g.size), g.size * .24f, pointed,
                          hover.contains(k) ? hover.at(k).value(t) : 0.f, 1);
            }
        }
        if (moving && !reduced)
            lens.draw(dc, lens.sheen, centered(mouse.x, mouse.y - 11, 90, 90), 21, pointed, 1, 3);
        else if (!reduced && iconMode != 1 && over >= 0 && over < int(list(inFolder()).size())) {
            auto g = grid(inFolder());
            auto p = g.pos(cx(), over);
            lens.draw(dc, lens.sheen, centered(p.x, p.y - 11, g.size, g.size), g.size * .22f, pointed, 1, 3);
        }
        if(actionOpen.to||actionOpen.active(t))
            lens.draw(dc,lens.fileLens,actionsBox(),22,pointed,.4f,7,1);
        lens.finish();
        if (!opened.empty()) {
            if (!r.blurReady) {
                // 背景只在布局有变化时重新绘制并进行 GPU 高斯模糊，拖动光源无需重复模糊。
                r.captureGrid();
                capturingGrid = true;
                dc->SetTransform(Mat::Scale(reduced ? 1.f : .929f, reduced ? 1.f : .929f, {cx(), cy()}) *
                                 Mat::Scale(r.blurScale, r.blurScale));
                header();
                tiles(false, 1);
                capturingGrid = false;
                r.frostGrid();
            }
            float z = clamp1(folder.value(t));
            lens.draw(dc, lens.modal, morphBox(), lerp(startSize * .24f, 52.f, z), pointed, 0, 2, z);
            lens.finish();
        }
    }
    void drawScene() {
        if (folder.to == 0 && !folder.active(t))
            opened.clear();
        prepareGlass();
        float op = opening.value(t), z = folder.value(t), a = clamp1(z);
        r.begin(reduced ? 1 : clamp1(op), ui.active());
        if (ui.trayOnly)
            return;
        auto dc = r.dc.Get();
        Mat base = Mat::Scale(r.unit, r.unit);
        float scale = reduced ? 1 : 1 - .071f * smooth(a);
        dc->SetTransform(Mat::Scale(scale, scale, {cx(), cy()}) * base);
        if (a < .999f) {
            header();
            tiles(false, 1);
            drawDock();
        }
        dc->SetTransform(base);
        if (!opened.empty()) {
            float blurMix = smooth((a - .09f) / .91f);
            float backdropZoom = reduced ? 1 : scale / .929f;
            auto backdrop = centered(cx(), cy(), r.W * backdropZoom, r.H * backdropZoom);
            dc->DrawBitmap(r.frozen.Get(), backdrop, blurMix);
            r.roundBox(RectF(0, 0, r.W, r.H), 0, 0x060e24, .41f * a);
            auto b = morphBox();
            float radius = lerp(startSize * .24f, 52.f, a);
            // 分层投影与反射。外框改变形状，里面的字与图标各自移动，始终保持原比例。
            for (int j = 1; j <= 6; j++) {
                float pad = 1.f + j * 3.f;
                r.roundBox(RectF(b.left - pad, b.top - pad * .3f, b.right + pad, b.bottom + pad * 1.9f),
                           radius + pad, 0x030a1f, .025f * a);
            }
            auto face = r.liquid.modal.art;
            dc->DrawBitmap(face.Get(), b, reduced ? a : 1.f);
            float content = reduced ? a : smooth((a - .86f) / .14f);
            r.text(cat.groups.at(opened).name, cx(), panel().top + 53 + 10 * (1 - content), 700, 50, 26,
                   content, 550);
            float x = panel().right - 49, y = panel().top + 49;
            bool hot = hypotf(mouse.x - x, mouse.y - y) < 21;
            r.circle(x, y, hot ? 18 : 16, content * (hot ? .25f : .14f));
            r.circle(x, y, hot ? 18 : 16, content * .21f, .75f);
            cross(x, y, 5.3f, content);
            bool clip = fp.value(t) != 0 || fp.active(t);
            if (clip)
                dc->PushAxisAlignedClip(
                    RectF(panel().left + 13, panel().top + 80, panel().right - 13, panel().bottom - 13),
                    D2D1_ANTIALIAS_MODE_ALIASED);
            tiles(true, clip ? content : 1.f);
            if (clip) {
                dc->PopAxisAlignedClip();
                if (content < 1) {
                    auto &v = folderView.at(opened);
                    for (int i = 0; i < min(4, int(v.size())); i++) {
                        float ix = lerp(origin.x, cx(), z) + (i % 2 - .5f) * startSize * .405f;
                        float iy = lerp(origin.y + previewY, cy(), z) + (i / 2 - .5f) * startSize * .405f;
                        r.icon(cat.apps.at(v[i]), ix, iy, startSize * .357f, 1 - content);
                    }
                }
            }
        }
        if ((inFolder() || query.empty()) && over >= 0 && over < int(list(inFolder()).size()) && !moving &&
            !swiping && !folder.active(t) && (!inFolder() || !folder.active(t))) {
            auto k = list(inFolder())[over];
            auto title = displayName(k);
            auto g = grid(inFolder());
            DWRITE_TEXT_METRICS m = {};
            r.layout(title, 3000, 30, 14, 500)->GetMetrics(&m);
            if (m.width > g.pitch - 25 && hover.contains(k)) {
                float alpha = out(float((t - hover.at(k).start - .42) / .16));
                if (alpha > 0) {
                    auto q = g.pos(cx(), over);
                    float width = min(680.f, m.width + 40);
                    float x = clamp(q.x, width * .5f + 16, r.W - width * .5f - 16), y = q.y - g.size / 2 - 49;
                    r.roundBox(centered(x, y, width, 36), 18, 0x091326, .88f * alpha);
                    r.text(title, x, y, int(width - 18), 32, 14, alpha, 500);
                }
            }
        }
        // 合并预览与松手共用同一命中目标。停留半秒时两个图标收进玻璃容器。
        float blend = mergeLevel();
        if (blend > 0) {
            auto g = grid(false);
            auto q = g.pos(cx(), over);
            float size = g.size * (1.25f - .12f * blend);
            float x = q.x, y = q.y - 11;
            r.dc->DrawBitmap(r.folderGlass.Get(), centered(x, y, size, size), blend);
            r.icon(cat.apps.at(results[over]), x - size * .2f, y - size * .2f, size * .35f, blend);
            r.icon(cat.apps.at(dragKey), x + size * .2f, y - size * .2f, size * .35f, blend);
            r.roundBox(centered(x, y + size * .5f + 26, 146, 31), 15, 0x101e39, .87f * blend);
            r.caption(L"松开以新建文件夹", x, y + size * .5f + 26, 136, 14, blend);
        }
        if (moving && !dragKey.empty() && blend < 1)
            paintTile(dragKey, mouse, grid(inFolder()), .97f * (1 - blend), 1.f - .18f * blend, false, true,
                      0);
    }
#include "updates.inl"
#include "performance77.inl"
#include "runtime.inl"
    void drawFrame() {
        syncPreview();
        syncCaret();
        if (!dockVisible() || ui.active())
            dismissPeek();
        r.liquid.side = float(opt[Side]);
        r.liquid.swell = 0;
        if (opt[Dock] && !reduced)
            for (int j = 0; j < int(dockItems.size()); j++)
                r.liquid.swell = max(r.liquid.swell, clamp1(barScale(j)));
        if (arranging && !reduced && !ui.active())
            wakeUntil = max(wakeUntil, t + .04);
        if (r.profile != fileMode) {
            r.profile = fileMode;
            r.nextBudget = 0;
        }
        ++r.drawStamp;
        r.mipBudget = !win ? 64 : r.refreshHz >= 120 ? 1 : r.refreshHz >= 80 ? 2 : 3;
        r.liquid.tint=float(opt[Tint]);r.liquid.gloss=opt[Gloss]*.01f;
        r.liquid.grain=opt[Grain]*.01f;r.liquid.depth=opt[Depth]*.01f;
        r.liquid.material = float(opt[Material]);
        r.liquid.pass = opt[LightPass] * .01f;
        r.liquid.bend = opt[Refraction] * .01f;
        r.softness = opt[Blur] * .01f * (opt[Material] == 1 ? 1.38f : opt[Material] == 0 ? .73f : 1);
        r.radiusPC = opt[Roundness];
        if (desktopBar) {
            paintBar();
            return;
        }
        if (quick) {
            if (r.iconStyle != iconMode) {
                r.icons.clear();
                r.iconStyle = iconMode;
            }
            drawQuick();
            return;
        }
        if (ui.active() && !ui.open.to && !ui.open.active(t) && !ui.trayOnly)
            closeChrome(true);
        if (ui.active()) {
            if (!r.uiFrame || needsLayer || t <= recapture || !r.liquid.uiBlur) {
                drawScene();
                r.blurUI();
                needsLayer = false;
            }
            pointed = reduced ? P{cx(), 0} : P{lightX.value(t), lightY.value(t)};
            prepareChrome();
            auto alpha = chromeAlpha(ui.open);
            r.beginUI((ui.settings() ? .93f : ui.dialog() ? 1.f : .38f) * alpha, ui.offset, ui.trayOnly);
            paintChrome();
        } else
            drawScene();
        if (boxing && !ui.active()) {
            auto b = selectionRect();
            r.roundBox(b,4,0x60aaff,.18f);
            r.roundBox(b,4,0x99d2ff,.9f,1.4f);
        }
        if (!batchBar() && arranging && !ui.active() && !opened.empty()) {
            auto b = doneBox();
            r.roundBox(b, 21, 0x10223e, .96f);
            r.roundBox(b, 21, 0xc6eaff, .36f, .9f);
            r.caption(L"整理中     ·     完成   Esc", cx(), r.H - 36, 215, 16, 1, 550);
        }
        float op = opening.value(t);
        if (!ui.trayOnly && noticeEnd > t) {
            float alpha = clamp1(float((noticeEnd - t) * 4)) * out(float((t + 2.4 - noticeEnd) * 7));
            float y = r.H - 110;
            r.roundBox(centered(cx(), y, 442, 46), 23, 0x0d152d, .88f * alpha);
            r.text(tip, cx(), y, 412, 40, 16, alpha);
        }
        r.end(reduced ? op : smooth(clamp1(op) * 1.34f));
    }

    int hit(P p) {
        if(solo60()||!photoPath.empty())return -1;
        if(!inFolder()&&searching()&&galleryOn()){
            int start=currentSpot()*8;
            for(int i=0;i<8&&start+i<int(results.size());i++)if(inside(tileBox(i),p))return start+i;
            return -1;
        }
        bool sub = inFolder();
        Grid g = grid(sub);
        auto &items = list(sub);
        int base = current(sub) * g.capacity();
        for (int i = base; i < min(base + g.capacity(), int(items.size())); i++) {
            auto q = g.pos(cx(), i);
            if (inside(!sub && searching()
                           ? centered(q.x, q.y, 708, 73)
                           : centered(q.x, q.y, min(g.size + 49, g.pitch - 8), min(g.dy - 1, g.size + 46)),
                       p))
                return i;
        }
        return -1;
    }
    void activate(int i) {
        bool sub = inFolder();
        auto &items = list(sub);
        if (i < 0 || i >= int(items.size()))
            return;
        auto k = items[i];
        if (index.extra.contains(k) && k.starts_with(L"\x1f" L"action90")) {
            action90(_wtoi(k.c_str()+9));
            return;
        }
        if(metadata.contains(k)&&files60&&!files60->scope.visible(metadata.at(k).path)){notice(L"文件已移动或不可用");sendFiles();return;}
        if (index.extra.contains(k)) {
            launchExtra(index.extra.at(k));
            return;
        }
        if (cat.groups.contains(k)) {
            if (quick && !test) {
                show();
                auto it = find(results.begin(), results.end(), k);
                if (it == results.end())
                    return;
                i = int(it - results.begin());
                page.set(float(i / grid(false).capacity()));
            }
            openFolder(k, grid(false).pos(cx(), i));
            return;
        }
        launchApp(k);
    }
    void launchApp(wstring k) {
        auto &a = cat.apps.at(k);
        if (test)
            return;
        if (!a.packaged && missing(a.target)) {
            broken.insert(k);
            refreshVisible();
            return;
        }
        SHELLEXECUTEINFOW sei = {sizeof(sei)};
        auto target = a.shell();
        sei.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
        sei.lpFile = target.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) {
            rememberQuery();
            flying = k;
            flightTime = t;
            hide();
            recordLaunch(k);
            if (desktopBar)
                wakeUntil = max(wakeUntil, t + .35);
        } else
            notice(L"无法打开 · " + a.name);
    }
    void type(wchar_t c) {
        if (!dockDown.empty())
            return;
        if (ui.active()) {
            editChrome(c);
            return;
        }
        if (!opened.empty()) {
            folder.set(0);
            opened.clear();
            clearHover();
        }
        if(c==8)insertText({},-1);
        else if(c>=32 && c!=127)insertText(wstring(1,c));
    }
    void back() {
        if (inFolder())
            closeFolder();
        else if (!query.empty()) {
            query.clear();
            positionText(0);
            search();
        } else
            hide();
    }
    void key(UINT vk) {
        if(actionOpen.to){
            if(vk==VK_ESCAPE)closeFileMenu();
            if(rename66&&vk==VK_RETURN)fileAction(5);
            if(rename66&&vk=='A'&&GetKeyState(VK_CONTROL)<0)renameAll=true;
            return;
        }
        if(!ui.active()&&searching()&&!inFolder()&&photoPath.empty()){
            if(!pickedFiles66.empty()&&vk==VK_ESCAPE){pickedFiles66.clear();return;}
            if(GetKeyState(VK_CONTROL)<0&&GetKeyState(VK_SHIFT)<0&&vk=='P'){pinQuery();return;}
            int i=previewIndex();
            if(fileAt(i)){
                if(vk==VK_APPS||vk==VK_F2){openFileMenu(i,{cx(),spotBox().top+103});if(vk==VK_F2)fileAction(5);return;}
                if(GetKeyState(VK_CONTROL)<0&&(vk=='D'||vk=='C'&&rangeText().first==rangeText().second)){
                    fileMenuIndex=i;fileAction(vk=='D'?4:GetKeyState(VK_SHIFT)<0?1:0);return;
                }
            }
        }
        if (!ui.active() && searching() && !inFolder()) {
            if(vk==VK_SPACE&&composition.empty()&&GetKeyState(VK_SHIFT)>=0&&(!photoPath.empty()||((keyboardFile||galleryOn()||over>=0)&&fileAt(previewIndex())))){
                skipSpace=true;togglePhoto();return;
            }
            if (vk == VK_F3) {
                togglePhoto();
                return;
            }
            if (!photoPath.empty()) {
                if (vk == VK_ESCAPE)
                    togglePhoto();
                else if(vk==VK_LEFT||vk==VK_RIGHT)movePhoto(vk==VK_LEFT?-1:1);
                else if(vk==VK_UP||vk==VK_DOWN)previewWheel(vk==VK_UP?120:-120);
                else if (vk == VK_RETURN)
                    activate(selected);
                return;
            }
        }
        if (arranging && !ui.active() && vk == VK_ESCAPE) {
            cancelPointer();
            arrange(false);
            return;
        }
        if (ui.active()) {
            chromeKey(vk);
            return;
        }
        if(galleryOn()&&keyboardFile&&(vk==VK_LEFT||vk==VK_RIGHT)&&GetKeyState(VK_SHIFT)>=0&&GetKeyState(VK_CONTROL)>=0){
            auto i=clamp(selected+(vk==VK_LEFT?-1:1),0,max(0,int(results.size())-1));if(i/8!=currentSpot())gotoPage(i/8);selected=i;over=-1;return;
        }
        if (!captured && !quick && !searching() && GetKeyState(VK_CONTROL)<0 && vk=='A' &&
            (arranging || !marks.empty() || inFolder())) {
            selectAllTiles();
            return;
        }
        if(editSearch(vk,GetKeyState(VK_CONTROL)<0,GetKeyState(VK_SHIFT)<0))return;
        if (vk == VK_TAB && searching() && !query.empty() && !inFolder()) {
            changeGroup((resultGroup + (GetKeyState(VK_SHIFT) < 0 ? 7 : 1)) % 8);
            return;
        }
        if (quick && vk == VK_ESCAPE) {
            hide();
            return;
        }
        if (!captured && searching() && !inFolder() && GetKeyState(VK_CONTROL) < 0 &&
            (vk == 'C' || vk == 'D' || vk == VK_RETURN)) {
            quickAction(vk, selected < 0 ? current(false) * 8 : selected);
            return;
        }
        if (quick && (vk == VK_APPS || vk == VK_OEM_COMMA || vk == 'M' || vk == 'Z') &&
            GetKeyState(VK_CONTROL) < 0)
            return;
        if (!dockDown.empty() && vk != VK_ESCAPE)
            return;
        if (!captured && GetKeyState(VK_CONTROL) < 0) {
            if (vk == 'M') {
                cycleScreen();
                return;
            }
            if (vk == 'Z') {
                undo();
                return;
            }
            if (vk == 'G' && marks.size() > 1 && !inFolder()) {
                groupBatch();
                return;
            }
        }
        if (vk == VK_ESCAPE && !dockDown.empty()) {
            cancelPointer();
            return;
        }
        if (vk == VK_ESCAPE && !marks.empty()) {
            clearBatch();
            return;
        }
        if (vk == VK_OEM_COMMA && GetKeyState(VK_CONTROL) < 0) {
            openSettings();
            return;
        }
        if (vk == VK_APPS || (vk == VK_F10 && GetKeyState(VK_SHIFT) < 0)) {
            if (selected >= 0)
                mouse = grid(inFolder()).pos(cx(), selected);
            context(selected);
            return;
        }
        bool sub = inFolder();
        auto &items = list(sub);
        int n = int(items.size());
        if (!sub && searching())
            clearHover();
        Grid g = grid(sub);
        if (gesture)
            finishGesture();
        if (vk == VK_ESCAPE) {
            if (captured)
                cancelPointer();
            else
                back();
            return;
        }
        if (!dockDown.empty()) {
            if (vk == VK_ESCAPE)
                cancelPointer();
            return;
        }
        if (captured)
            return;
        if (vk == VK_RETURN) {
            if (!opened.empty() && folder.active(t) && !inFolder())
                return;
            if (n)
                activate(selected < 0 ? current(sub) * g.capacity() : selected);
            return;
        }
        if (vk == 'V' && GetKeyState(VK_CONTROL) < 0 && OpenClipboard(win)) {
            if (auto h = GetClipboardData(CF_UNICODETEXT)) {
                if (auto s = (wchar_t *)GlobalLock(h)) {
                    if (inFolder()) {
                        folder.set(0);
                        opened.clear();
                    }
                    insertText(wstring(s,wcsnlen_s(s,min<size_t>(256,GlobalSize(h)/sizeof(wchar_t)))));
                    GlobalUnlock(h);
                }
            }
            CloseClipboard();
            return;
        }
        if (!n)
            return;
        if (vk == VK_NEXT || vk == VK_PRIOR) {
            gotoPage(current(sub) + (vk == VK_NEXT ? 1 : -1));
            return;
        }
        if (vk == VK_HOME || vk == VK_END) {
            gotoPage(vk == VK_HOME ? 0 : pages(sub) - 1);
            selected = vk == VK_HOME ? 0 : n - 1;
            return;
        }
        if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_TAB) {
            int step = vk == VK_LEFT ? -1 : vk == VK_UP ? -g.cols : vk == VK_DOWN ? g.cols : 1;
            if(!sub&&searching()){
                over=-1;keyboardFile=true;
                if(galleryOn()&&(vk==VK_DOWN||vk==VK_UP))step=vk==VK_UP?-4:4;
            }
            int next = selected < 0 ? current(sub) * g.capacity() : clamp(selected + step, 0, n - 1);
            if (next / g.capacity() != current(sub))
                gotoPage(next / g.capacity());
            selected = next;
        }
    }
    void finishGesture() {
        if (!gesture)
            return;
        if (win)
            KillTimer(win, 17);
        if (gestureSub != inFolder()) {
            gesture = false;
            return;
        }
        // 触控板停发事件后按速度预测落点，慢拖可以反向撤销。
        float distance = gesturePos - gestureAnchor;
        float speed = clamp(gestureVelocity, -5.f, 5.f);
        if (abs(distance) < .065f)
            speed = 0;
        float prediction = distance + speed * .075f;
        int step = abs(prediction) > .215f ? (prediction > 0 ? 1 : -1) : 0;
        if (abs(distance) > .72f)
            step = distance > 0 ? 1 : -1;
        gotoPage(gestureAnchor + step, speed);
    }
    void precisionScroll(float delta) {
        bool sub = inFolder();
        if (!gesture || gestureSub != sub) {
            gesture = true;
            gestureSub = sub;
            gestureAnchor = current(sub);
            gesturePos = pager(sub).value(t);
            gestureVelocity = 0;
            gestureTime = t - .013;
            clearHover();
            selected = -1;
        }
        float dt = clamp(float(t - gestureTime), .005f, .055f);
        gestureTime = t;
        if (gestureVelocity * delta < 0)
            gestureVelocity = 0;
        gestureVelocity = lerp(gestureVelocity, clamp(delta / dt, -9.f, 9.f), .38f);
        gesturePos = clamp(gesturePos + delta, float(gestureAnchor) - 1.10f, float(gestureAnchor) + 1.10f);
        pager(sub).set(rubber(gesturePos, float(pages(sub) - 1)));
        if (win)
            SetTimer(win, 17, 85, nullptr);
    }
    void wheel(int d, bool horizontal = false) {
        if(actionOpen.to)return;
        if(!ui.active()&&(!photoPath.empty()||!previewPath.empty()&&inside(mediaBox(),mouse))){previewWheel(d);return;}
        if (!photoPath.empty())
            return;
        if (desktopBar)
            return;
        if (ui.active()) {
            chromeWheel(d);
            return;
        }
        if (!d || captured || !dockDown.empty() || (!opened.empty() && !inFolder()))
            return;
        if (opt[Reverse])
            d = -d;
        if (!reduced && (!searching() || inFolder()) && (abs(d) < WHEEL_DELTA || horizontal || gesture)) {
            precisionScroll(-d * opt[Wheel] * .01f / 515.f);
            return;
        }
        int dir = d < 0 ? 1 : -1;
        if (t - lastWheel < 12. / opt[Wheel] && dir == wheelDirection)
            return;
        lastWheel = t;
        wheelDirection = dir;
        bool sub = inFolder();
        int destination = current(sub) + dir;
        if (destination >= 0 && destination < pages(sub))
            gotoPage(destination);
        else if (!reduced) {
            auto &m = pager(sub);
            float target = m.to;
            if (abs(m.value(t) - target) < .075f) {
                animate(m, target, .32f, 3);
                m.v0 = dir * 1.38f;
            }
        }
    }
    void pointerDown(P p) {
        if(actionOpen.to){fileMenuDown=fileMenuHit(p);if(!inside(actionsBox(),p))closeFileMenu();return;}
        if(!ui.active()&&searching()&&!inFolder()&&photoPath.empty()){
            auto box=outerSpot();
            if(quick&&inside(resizeGrip(box),p)&&win&&!test){
                scaleDrag=true;GetCursorPos(&scaleOrigin);dragScale=searchScale;SetCapture(win);return;
            }
            if(GetKeyState(VK_CONTROL)<0||GetKeyState(VK_SHIFT)<0){
                int i=hit(p);if(fileAt(i)){choose66(i,GetKeyState(VK_SHIFT)<0);return;}
            }
        }
        if(mediaClick(p))return;
        if (!photoPath.empty()) {
            togglePhoto();
            return;
        }
        if (peekHit(p) >= 0) {
            mouse = p;
            peekPressed = peekHit(p);
            if (win && !finger)
                SetCapture(win);
            return;
        }
        dismissPeek();
        if (!captured && batchBar(&p)) return;
        if (arranging && !ui.active() && inside(opened.empty() ? searchBox() : doneBox(), p)) {
            arrange(false);
            return;
        }
        if (desktopBar) {
            dockPress(p);
            return;
        }
        if (ui.active()) {
            mouse = p;
            chromeDown(p);
            return;
        }
        if (captured)
            return;
        if (!opened.empty() && folder.active(t)) {
            if (!inFolder()) {
                if (hypotf(p.x - origin.x, p.y - origin.y) < 65)
                    openFolder(opened, origin);
                return;
            }
            if (folder.value(t) < .83f) {
                if (!inside(morphBox(), p) || hypotf(p.x - origin.x, p.y - origin.y) < 60)
                    closeFolder();
                return;
            }
        }
        if (gesture)
            finishGesture();
        bool sub = inFolder();
        Grid g = grid(sub);
        mouse = p;
        if (dockPress(p) || searchButton(p))
            return;
        if (quick && inside(searchBox(), p) && (attached96 ? inside(escapeKey(), p) : p.x > cx() + 272)) {
            hide();
            return;
        }
        if (!quick && !sub && inside(settings(), p)) {
            openSettings();
            return;
        }
        if (!sub && inside(searchBox(), p)) {
            resetBlink = true;
            if (!quick && p.x > searchBox().right - 44) {
                query.clear();
                positionText(0);
                search();
            } else if(composition.empty()) {
                pickCaret(p,GetKeyState(VK_SHIFT)<0);
                selectingText=true;
                if(win&&!finger)SetCapture(win);
            }
            animate(focus, 1, .24f);
            return;
        }
        if (sub &&
            (!inside(panel(), p) || hypotf(p.x - (panel().right - 49), p.y - (panel().top + 49)) < 22)) {
            closeFolder();
            return;
        }
        if (!quick && pages(sub) > 1 && abs(p.y - g.dots) < 22 && abs(p.x - cx()) < pages(sub) * 11 + 15) {
            scrubbingPages = true;
            previewOpen.set(0);
            animate(previewOpen, 1, .24f, 4);
            if (win && !finger)
                SetCapture(win);
            scrubPage(p);
            return;
        }
        catchPage = pager(sub).active(t) && abs(pager(sub).value(t) - current(sub)) > .075f;
        down = catchPage ? -1 : hit(p);
        bool ctrl = GetKeyState(VK_CONTROL)<0, shift = GetKeyState(VK_SHIFT)<0;
        if (!quick && down >= 0 && !searching() && (ctrl || shift)) {
            selectTile(down,shift,ctrl);
            down = -1;
            return;
        }
        if (!arranging && !marks.empty() && down >= 0 && !marks.contains(list(sub)[down]))
            clearBatch();
        beforeBox.clear();
        if (down < 0 && ctrl)
            beforeBox = marks;
        anchor = p;
        pressedAt = p;
        dragStamp = t;
        handSpeed = {};
        dragStart = pager(sub).value(t);
        vx = 0;
        previousX = p.x;
        lastDrag = t;
        if (down >= 0) {
            dragKey = list(sub)[down];
            animate(press[dragKey], 1, .15f, 1);
            if (win && !test && !searching() && !arranging)
                SetTimer(win, 72, 485, nullptr);
        }
        captured = true;
        if (win && !finger)
            SetCapture(win);
    }
    void pointerMove(P p) {
        if(scaleDrag){
            POINT pt{};GetCursorPos(&pt);
            searchScale=clamp(dragScale+float(pt.x-scaleOrigin.x+pt.y-scaleOrigin.y)/(1000*r.unit),.82f,1.09f);
            fitQuick();wakeUntil=max(wakeUntil,t+.04);return;
        }
        if(actionOpen.to){mouse=p;lightTarget(p);wakeUntil=max(wakeUntil,t+.04);return;}
        if(!ui.active()&&searching()&&!inFolder()&&!captured)mediaHover66(p);
        if(mediaDrag){pan60={p.x-grab60.x,p.y-grab60.y};wakeUntil=max(wakeUntil,t+.04);return;}
        if(selectingText){pickCaret(p,true);return;}
        if (!photoPath.empty())
            return;
        if (barMoving) {
            if (barShifted || hypotf(p.x - anchor.x, p.y - anchor.y) > opt[Threshold]) {
                barShifted = true;
                moveBar(p);
            }
            return;
        }
        if (peekHit(p) >= 0) {
            mouse = p;
            peekGrace = t + .35;
            return;
        }
        if (desktopBar) {
            lightTarget(p);
            if (dockDown.empty()) {
                mouse = p;
                dockHover(p);
                return;
            }
        }
        if (scrubbingPages) {
            mouse = p;
            scrubPage(p);
            return;
        }
        if (!dockDown.empty()) {
            mouse = p;
            if (hypotf(p.x - anchor.x, p.y - anchor.y) > opt[Threshold])
                dockDragging = true;
            return;
        }
        if (!ui.active())
            dockHover(p);
        else
            scrub(p);
        if (ui.active()) {
            mouse = p;
            if (!reduced) {
                animate(lightX, p.x, .17f, 1);
                animate(lightY, p.y, .17f, 1);
            }
            if (ui.open.to)
                hoverCommand(ui.at(p));
            return;
        }
        if (captured && moving && !reduced)
            wakeUntil = max(wakeUntil, t + .34);
        if (captured && t > dragStamp + .001) {
            float step = float(1. / ((t - dragStamp) * 1900));
            handSpeed.x = lerp(handSpeed.x, clamp((p.x - mouse.x) * step, -1.f, 1.f), .52f);
            handSpeed.y = lerp(handSpeed.y, clamp((p.y - mouse.y) * step, -1.f, 1.f), .52f);
            dragStamp = t;
        }
        mouse = p;
        lightTarget(p);
        bool sub = inFolder();
        auto &items = list(sub);
        auto g = grid(sub);
        float dx = p.x - anchor.x, dy = p.y - anchor.y;
        if (captured) {
            if (down < 0 && !finger && !quick && !searching() && !catchPage &&
                !swiping && (arranging || GetKeyState(VK_CONTROL)<0 || boxing || abs(dy)>.6f*abs(dx)) &&
                (boxing || hypotf(dx,dy)>opt[Threshold])) {
                boxing = true;
                boxTiles();
                return;
            }
            if(!sub&&searching()&&fileAt(down)&&!finger&&hypotf(dx,dy)>max(7.f,float(opt[Threshold]))){
                dragFiles66(down);return;
            }
            if (!moving && !swiping && hypotf(dx, dy) > opt[Threshold]) {
                moving = down >= 0 && !searching() &&
                         (arranging || abs(dy) > abs(dx) * .66f || GetKeyState(VK_SHIFT) < 0 ||
                          t - press[dragKey].start > .27);
                swiping = !moving;
                if (moving) {
                    dragLift.set(0);
                    animate(dragLift, 1, .26f, 4);
                    barSpace(p);
                }
                if (swiping) {
                    clearHover();
                    selected = -1;
                    if (catchPage)
                        dragStart = pager(sub).value(t);
                    if (!dragKey.empty())
                        animate(press[dragKey], 0, .17f);
                }
            }
            if (swiping) {
                float offset = dragStart - dx / g.span;
                if (!reduced)
                    pager(sub).set(rubber(offset, float(pages(sub) - 1)));
                double dt = t - lastDrag;
                if (dt > .003) {
                    float speed = float((p.x - previousX) / dt);
                    if (speed * vx < 0)
                        vx = 0;
                    vx = lerp(vx, speed, .64f);
                    previousX = p.x;
                    lastDrag = t;
                }
            }
        }
        if (moving)
            edgeCheck(p);
        if (swiping || gesture || (!opened.empty() && folder.active(t)) || (pager(sub).active(t) && !moving))
            return;
        int h = hit(p);
        if (!sub && searching() && h >= 0 && !swiping)
            selected = h;
        if (over != h) {
            dropStart = t;
            if (moving)
                wakeUntil = max(wakeUntil, t + .57);
            clearHover();
            over = h;
            if (h >= 0) {
                animate(hover[items[h]], 1, HoverTime, 4);
                if (win)
                    SetTimer(win, 9, 410, nullptr);
            }
            if (moving && !reduced) {
                // 拖动时只预览相邻图标让位。松手才保存，移到空白处则复原。
                int dest = (h < 0 || (!sub && cat.groups.contains(items[h]) && !cat.groups.contains(dragKey)))
                               ? down
                               : h;
                for (int i = current(sub) * g.capacity();
                     i < min(int(items.size()), (current(sub) + 1) * g.capacity()); i++) {
                    int j = i;
                    if (i > down && i <= dest)
                        j--;
                    else if (i < down && i >= dest)
                        j++;
                    auto a = g.pos(cx(), i), b = g.pos(cx(), j);
                    auto &delta = shifts[items[i]];
                    animate(delta.x, b.x - a.x, .24f);
                    animate(delta.y, b.y - a.y, .24f);
                }
            }
        }
    }
    void cancelPointer(bool returnHome = true) {
        boxing = false;
        beforeBox.clear();
        mediaDrag=false;
        selectingText=false;
        if (win)
            KillTimer(win, 72);
        barMoving = false;
        peekPressed = -1;
        scrubbingPages = false;
        if (gapWidth.to)
            animate(gapWidth, 0, .25f, 4);
        dockDown.clear();
        dockDragging = false;
        edge = 0;
        if (win)
            KillTimer(win, 62);
        for (auto &[id, d] : shifts) {
            animate(d.x, 0, .22f);
            animate(d.y, 0, .22f);
        }
        if (returnHome && moving && !reduced && down >= 0 && !dragKey.empty()) {
            auto g = grid(inFolder());
            if (down / g.capacity() == current(inFolder())) {
                auto homePos = g.pos(cx(), down);
                auto &offset = shifts[dragKey];
                offset.x.set(mouse.x - homePos.x);
                offset.y.set(mouse.y - homePos.y);
                animate(offset.x, 0, .37f, 4);
                animate(offset.y, 0, .37f, 4);
            }
        }
        if (!dragKey.empty())
            animate(press[dragKey], 0, .32f, 4);
        if (swiping)
            gotoPage(int(round(pager(inFolder()).value(t))));
        swiping = moving = captured = false;
        down = -1;
        dragKey.clear();
        if (win && GetCapture() == win)
            ReleaseCapture();
    }
    void pointerUp(P p) {
        if (boxing) { mouse=p; boxTiles(); cancelPointer(); return; }
        if(scaleDrag){scaleDrag=false;ReleaseCapture();saveSearchView();return;}
        if(actionOpen.to){
            auto j=exchange(fileMenuDown,-1);
            if(j>=0&&j==fileMenuHit(p)){
                if(rename66){if(j==1)fileAction(5);else closeFileMenu();}
                else if(!(actionPaths(fileMenuIndex).size()>1&&(j==2||j==3||j==5)))fileAction(j);
            }return;
        }
        if(mediaDrag){mediaDrag=false;if(win)ReleaseCapture();return;}
        if(selectingText){selectingText=false;if(win&&GetCapture()==win)ReleaseCapture();return;}
        if (peekPressed >= 0) {
            auto action = peekPressed;
            peekPressed = -1;
            if (win && GetCapture() == win)
                ReleaseCapture();
            if (action == peekHit(p))
                peekAction(action);
            return;
        }
        if (barMoving) {
            if (!barShifted && hypotf(p.x - anchor.x, p.y - anchor.y) <= opt[Threshold]) {
                cancelPointer(false);
                return;
            }
            moveBar(p);
            barMoving = false;
            if (!reduced) {
                barSettle.set(9);
                animate(barSettle, 0, .38f, 4);
            }
            cancelPointer(false);
            rebuildDock();
            tuning(true);
            return;
        }
        if (scrubbingPages) {
            scrubPage(p);
            cancelPointer(false);
            return;
        }
        if (!dockDown.empty()) {
            dropDock(p);
            return;
        }
        if (moving && dockVisible() && inside(dockBox(), p) && cat.apps.contains(dragKey)) {
            auto k = dragKey;
            int insertion = barGap;
            bool fresh = !pinned(k);
            cancelPointer();
            pin(k, true);
            if (fresh && pinned(k) && insertion >= 0 && insertion < int(pins.size()) - 1) {
                erase(pins, k);
                pins.insert(pins.begin() + insertion, k);
                saveShared();
                rebuildDock();
            }
            clearHover();
            return;
        }
        if (ui.active()) {
            mouse = p;
            chromeUp(p);
            return;
        }
        if (!captured)
            return;
        bool sub = inFolder();
        auto &items = list(sub);
        auto g = grid(sub);
        int h = hit(p), start = down;
        auto key = dragKey;
        bool drag = moving, slide = swiping;
        float dx = p.x - anchor.x;
        if (slide) {
            float d = dx + (t - lastDrag < .10 ? clamp(vx, -3000.f, 3000.f) * .135f : 0);
            float release = t - lastDrag < .1 ? clamp(-vx / g.span, -4.f, 4.f) : 0.f;
            // 快甩按速度预测落点，慢拖保留距离阈值，反向拖回时抵消惯性。
            float projected=d/g.span-release*.065f;
            int dest=int(round(dragStart))+(abs(projected)>.18f?(projected>0?-1:1):0);
            if (catchPage)
                dest = int(round(dragStart - d / g.span));
            gotoPage(dest, release);
            swiping = false;
        }
        cancelPointer(h < 0 || h == start);
        if (slide || catchPage)
            return;
        if (drag) {
            if (h < 0 || h == start || start < 0 || start >= int(items.size()))
                return;
            wstring dest = items[h];
            if (!sub && marks.size() > 1 && marks.contains(key) && !marks.contains(dest)) {
                Keys batch;
                for (auto &k : cat.root)
                    if (marks.contains(k))
                        batch.push_back(k);
                for (auto &k : batch)
                    cat.detach(k);
                if (cat.groups.contains(dest)) {
                    auto &v = cat.groups.at(dest).items;
                    v.insert(v.end(), batch.begin(), batch.end());
                } else
                    cat.root.insert(find(cat.root.begin(), cat.root.end(), dest), batch.begin(), batch.end());
                save();
                return;
            }
            if (!sub && marks.size() <= 1 && cat.apps.contains(key) && cat.apps.contains(dest) && over == h &&
                t - dropStart > .5) {
                auto title = library::category(cat.name(dest));
                collect({dest, key}, title == L"应用" ? L"新建文件夹" : title);
                return;
            }
            if (!sub && !cat.groups.contains(key) && cat.groups.contains(dest)) {
                cat.detach(key);
                cat.groups[dest].items.push_back(key);
                notice(L"已移入「" + cat.name(dest) + L"」");
            } else {
                auto &v = items;
                if (!reduced) {
                    for (int i = min(h, start); i <= max(h, start); i++) {
                        auto &d = shifts[v[i]];
                        auto q = g.pos(cx(), i),
                             b = g.pos(cx(), i == start ? h : (start < h ? i - 1 : i + 1));
                        P a = i == start ? p : P{q.x + d.x.value(t), q.y + d.y.value(t)};
                        d.x.set(a.x - b.x);
                        d.y.set(a.y - b.y);
                        animate(d.x, 0, .34f, 4);
                        animate(d.y, 0, .34f, 4);
                        if (i == start && t - dragStamp < .07) {
                            d.x.v0 += handSpeed.x * 210;
                            d.y.v0 += handSpeed.y * 210;
                        }
                    }
                }
                v.erase(v.begin() + start);
                v.insert(v.begin() + h, key);
                reorderVisible(sub ? cat.groups.at(opened).items : cat.root, v, excludedKeys());
            }
            save();
            return;
        }
        if (arranging) {
            if (start < 0)
                arrange(false);
            else if (start == h)
                selectTile(h,false,true);
            return;
        }
        if (!marks.empty() && start < 0 && h < 0) {
            clearBatch();
            return;
        }
        if(start>=0&&h==start&&!sub&&galleryOn()&&fileAt(h)){
            auto path=fileAt(h)->path;
            bool twice=path==lastClicked66 && t-clickStamp66<=GetDoubleClickTime()*.001;
            selected=h;lastClicked66=path;clickStamp66=t;
            if(twice){lastClicked66.clear();togglePhoto();}
            return;
        }
        if (start >= 0 && h == start)
            activate(h);
        else if (start < 0 && h < 0 && !sub)
            back();
    }
#include "editor.inl"
#include "wake_actions.inl"
#include "center90.inl"
#include "panels.inl"
    void externalCommand(unsigned id, wstring key, const Keys &targets) {
        if (id == 15) {
            auto path = cat.apps.at(key).target;
            auto pidl = ILCreateFromPathW(path.c_str());
            if (pidl) {
                SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
                ILFree(pidl);
                hide();
            } else
                notice(L"该快捷方式已不存在");
        }
        if (id == 18) {
            error_code ec;
            auto &app = cat.apps.at(key);
            if (fs::remove(glass::custom(app), ec)) {
                generation++;
                r.icons.erase(app.name);
                r.blurReady = false;
                notice(L"已恢复自动图标");
            } else
                notice(L"无法恢复图标");
            return;
        }
        if (id == 16 || id == 17) {
            ComPtr<IFileOpenDialog> dialog;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(&dialog)))) {
                dialog->SetTitle(id == 17 ? L"选择自定义图标" : L"为选中的应用指定启动文件");
                COMDLG_FILTERSPEC filterSpec = {L"程序或快捷方式", L"*.exe;*.lnk;*.url"};
                if (id == 17)
                    filterSpec = {L"图标或图片", L"*.ico;*.png;*.jpg;*.jpeg;*.bmp"};
                dialog->SetFileTypes(1, &filterSpec);
                dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NODEREFERENCELINKS |
                                   FOS_NOCHANGEDIR);
                menu = true;
                SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
                auto hr = dialog->Show(win);
                SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
                menu = false;
                t = now();
                ComPtr<IShellItem> file;
                PWSTR path = nullptr;
                if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&file)) &&
                    SUCCEEDED(file->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    if (id == 17) {
                        IconPixels src;
                        if (r.readArtwork(path, src))
                            editIcon(key, move(src));
                        else
                            notice(L"图标读取失败");
                    } else if (cat.relink(key, path)) {
                        if (!PathIsUNCW(path) && missing(path))
                            broken.insert(key);
                        else
                            broken.erase(key);
                        refreshVisible();
                        notice(L"已更新新版的启动位置");
                    } else
                        notice(L"保存失败");
                    generation++;
                    r.icons.erase(cat.name(key));
                    r.blurReady = false;
                    if (id == 16)
                        glass::asyncRefresh(win, cat, false, filtered);
                    CoTaskMemFree(path);
                }
            }
        }
        if (id >= 100 && id - 100 < targets.size()) {
            auto dest = targets[id - 100];
            cat.detach(key);
            cat.groups.at(dest).items.push_back(key);
            save();
            notice(L"已移入「" + cat.name(dest) + L"」");
        }
    }
    // 托盘启动时先在隐藏窗口准备第一页，热键呼出时不再等待壁纸解码或首次着色器加载。
    void warm(ostream *log = nullptr) {
        double initStart = now();
        POINT pt;
        GetCursorPos(&pt);
        MONITORINFO info = {sizeof(info)};
        activeScreen = chooseScreen(pt);
        useMonitor(activeScreen);
        if (!GetMonitorInfoW(activeScreen, &info))
            return;
        auto b = info.rcMonitor;
        auto firstTiles = startTiles(true);
        r.init(win, b.right - b.left, b.bottom - b.top, false, activeScreen, parked.Get(), &programs, composition90.Get());
        double deviceEnd = now();
        restoreBackground();
        if (log)
            *log << "GPU backdrop reused " << r.restoredWall << " icons rebound " << r.icons.size() << endl;
        finishTiles(move(firstTiles));
        t = now();
        if (log)
            *log << "Device init (ms) " << (deviceEnd - initStart) * 1000 << " background (ms) "
                 << (t - deviceEnd) * 1000 << endl;
        reset();
        opening.set(0);
        setupLight({(pt.x - b.left) / r.unit, (pt.y - b.top) / r.unit});
        primePage();
        draw();
    }
    void show(bool compact = false) {
        const auto wakeStarted = now();
        const int previousState = !r.dc ? (parked ? 2 : 3) : standby77 ? 1 : 0;
        standby77 = false;
        resetBlink = true;
        pressureHandled77 = false;
        if (GetForegroundWindow() != win)
            previousFront = GetForegroundWindow();
        leaveBar();
        KillTimer(win, 71);
        if (quick != compact || compact) {
            if (captured || !dockDown.empty())
                cancelPointer();
            closeChrome(true);
            visible = false;
        }
        quick = compact;
        quickOffset = {};
        if (ui.trayOnly) {
            visible = false;
            closeChrome(true);
        }
        POINT pt;
        GetCursorPos(&pt);
        MONITORINFO mi = {sizeof(mi)};
        auto lastScreen = activeScreen;
        activeScreen = chooseScreen(pt);
        useMonitor(activeScreen);
        if (!GetMonitorInfoW(activeScreen, &mi))
            return;
        auto b = mi.rcMonitor;
        attached96 = compact && islandOn90 && island && (mi.dwFlags & MONITORINFOF_PRIMARY);
        if (attached96)
            startShape96 = island->shape(playing::clock());
        UINT w = b.right - b.left, h = b.bottom - b.top;
        if (!r.dc || w != r.width || h != r.height || lastScreen != activeScreen) {
            r = Renderer{};
            auto firstTiles = startTiles(true);
            r.init(win, w, h, false, activeScreen, parked.Get(), &programs, composition90.Get());
            restoreBackground();
            finishTiles(move(firstTiles));
        }
        if (quick && r.systemBlur)
            r.wallpaper(1);
        else if (!quick && wallStyle() == 3 && !r.systemBlur)
            r.wallpaper(3);
        t = now();
        if (!visible) {
            reset();
            opening.set(0);
            for (auto &m : bloom)
                m.set(0);
            setupLight({(pt.x - b.left) / r.unit, (pt.y - b.top) / r.unit});
        }
        reveal(true);
        wakeUntil = max(wakeUntil, t + .60);
        visible = true;
        if(files60)files60->foreground=true;
        SetTimer(win,95,850,nullptr);
        if (quick) {
            search();
            filter.set(1);
            focus.set(1);
            setupLight({(pt.x - b.left) / r.unit, (pt.y - b.top) / r.unit});
        } else {
            SetWindowPos(win, HWND_TOPMOST, b.left, b.top, w, h, SWP_NOACTIVATE);
            if(opt[Dock])SetTimer(win,69,460,nullptr);
        }
        draw();
        ShowWindow(win, SW_SHOW);
        lastWake77 = (now() - wakeStarted) * 1000;
        previousIdle77 = previousState;
        if (!IsWindowVisible(win))
            ShowWindow(win, SW_SHOW);
        SetForegroundWindow(win);
        SetFocus(win);
        if (pendingOffer)
            SetTimer(win, 82, 800, nullptr);
        if(!compact && !ui.active() && resumeRemoval)
            presentRemoval({cx(),cy()});
        if (!hotkey)
            notice(combination(0) + L" 已被占用，可从托盘打开");
    }
    void hide() {
        if(mediaData.player)mediaData.player->stop();
        dismissPeek();
        if (arranging)
            arrange(false);
        if (ui.active() && ui.open.to) {
            animate(ui.open, 0, .18f, 1);
            animate(ui.child, 0, .15f, 1);
        }
        if (!visible || opening.to == 0)
            return;
        cancelPointer();
        if (gesture)
            finishGesture();
        reveal(false);
    }
    void tray(bool add) {
        NOTIFYICONDATAW ni = {sizeof(ni)};
        ni.hWnd = win;
        ni.uID = 1;
        ni.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        if (add) {
            int side = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
            ni.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                                     IMAGE_ICON, side, side, LR_DEFAULTCOLOR));
        }
        ni.uCallbackMessage = TrayMsg;
        wcscpy_s(ni.szTip,
                 (hotkey ? L"岚 · 启动台  (" + combination(0) + L")" : wstring(L"岚 · 启动台")).c_str());
        Shell_NotifyIconW(add ? NIM_ADD : NIM_DELETE, &ni);
        if (ni.hIcon)
            DestroyIcon(ni.hIcon);
    }
    void ime(LPARAM flags) {
        resetBlink = true;
        if (!flags || (flags & GCS_COMPSTR))
            imeCursor = -1;
        auto im = ImmGetContext(win);
        if (!im)
            return;
        COMPOSITIONFORM form = {CFS_POINT,
                                {LONG((cx() - quickOffset.x) * r.unit*(quick?searchScale:1.f)),
                                 LONG(((rename66?actionsBox().top+65:ui.kind == Pop::Name ? cy() + 15 : 100) - quickOffset.y) * r.unit*(quick?searchScale:1.f))}};
        ImmSetCompositionWindow(im, &form);
        if (flags & GCS_COMPSTR) {
            LONG n = ImmGetCompositionStringW(im, GCS_COMPSTR, nullptr, 0);
            if (n >= 0) {
                composition.resize(n / 2);
                ImmGetCompositionStringW(im, GCS_COMPSTR, composition.data(), n);
            }
        }
        if (flags & GCS_CURSORPOS)
            imeCursor = ImmGetCompositionStringW(im, GCS_CURSORPOS, nullptr, 0);
        ImmReleaseContext(win, im);
    }
    LRESULT message(UINT msg, WPARAM w, LPARAM l) {
        t = now();
        static UINT restart = RegisterWindowMessageW(L"TaskbarCreated");
        if (msg == restart) {
            tray(true);
            if (desk.hwnd) SetTimer(win,171,380,nullptr);
            return 0;
        }
        auto point = [&]() {
            return P{GET_X_LPARAM(l) / (r.unit*(quick?searchScale:1.f)) + ui.offset.x + quickOffset.x,
                     GET_Y_LPARAM(l) / (r.unit*(quick?searchScale:1.f)) + ui.offset.y + quickOffset.y};
        };
        switch (msg) {
        case DeskReset:
            if (desk.hwnd) {
                auto stamp = GetTickCount64();
                if (w && desk.lastFailure && stamp - desk.lastFailure < 10000) {
                    desk.paused = true;
                    desktopClose();
                } else {
                    desk.lastFailure = stamp;
                    desktopStart();
                }
            }
            return 0;
        case notices::PermissionResult:
            finishPermission(w, l);
            return 0;
        case WM_INPUT:
            if(touchpad.listening){
                bool preview=ui.settings()&&hub==42;
                auto action=touchpad.read(HRAWINPUT(l),t,wakeOptions,gestureGrid()||preview);
                if(action!=wake::Action::Off){
                    if(preview){wakePreview=action;wakeUntil=max(wakeUntil,t+.08);}
                    else triggerWake(action);
                }
            }
            return DefWindowProcW(win,msg,w,l);
        case WM_INPUT_DEVICE_CHANGE:
            touchpad.reset();
            if(ui.settings() && hub==42){hasPad=wake::Touchpad::present();wakeUntil=max(wakeUntil,t+.1);}
            return 0;
        case wake::Request:
            if(island&&islandOn90&&island->visible&&!visible&&(w==wake::Pull||w==wake::Wheel))
                triggerWake(wakeOptions.values[w]);
            return 0;
        case notch::SearchRequest:
            if (island && islandOn90 && !menu && !visible)
                show(true);
            return 0;
        case notch::TaskRequest:
            if (island && islandOn90 && !menu && !visible) {
                int targetHub = w == WPARAM(notch::Task::Download) ? 20 :
                           w == WPARAM(notch::Task::Files) ? 32 :
                           w == WPARAM(notch::Task::Focus) ? 33 : 0;
                if (targetHub) {
                    show();
                    if (!ui.active())
                        openSettings();
                    if (ui.settings())
                        setHub(targetHub);
                }
            }
            return 0;
        case glass::Done:
            loadQuality();
            needsLayer = true;
            if (w) {
                generation++;
                if (l == 2) {
                    for (auto &name : driveIconBatch) {
                        r.icons.erase(name);
                        r.atlas.erase(name);
                    }
                } else {
                    r.atlas.clear();
                    r.icons.clear();
                }
                r.blurReady = false;
            }
            if (l == 2)
                driveIconBatch.clear();
            if (w || !visible)
                queueIcons();
            if (l == 1 && visible)
                notice(L"已更新 " + to_wstring(w) + L" 个本地图标");
            wakeUntil = max(wakeUntil, t + .1);
            return 0;
        case ReleaseCard::Action:
            cardAction();
            return 0;
        case WM_DESTROY:
            if(cornerTimer)KillTimer(win,cornerId);
            touchpad.enable(win,false);
            desktopClose();
            island.reset();
            RemoveClipboardFormatListener(win);
            releaseCard.close();
            if(files60)files60->builder.request_stop();
            clearThumb();
            if(removeProgress)removeProgress->cancel=true;
            desktopCard.close();
            download.cancel = true;
            stopDrives();
            unmirror();
            tray(false);
            for (int i = 1; i <= 3; i++)
                UnregisterHotKey(win, i);
            PostQuitMessage(0);
            return 0;
        case WM_CLOSE:
            hide();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            ValidateRect(win, nullptr);
            wakeUntil = max(wakeUntil, t + .015);
            return 0;
        case WM_MOUSEACTIVATE:
            if (desktopBar)
                return MA_NOACTIVATE;
            break;
        case WM_NCHITTEST:
            if (quick && !desktopBar && !captured && !scaleDrag) {
                POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ScreenToClient(win, &pt);
                float scale = r.unit * searchScale;
                P p = {pt.x / scale + quickOffset.x, pt.y / scale + quickOffset.y};
                auto b = outerSpot();
                b.top = 58;
                b.bottom = max(324.f, quickHeight.value(t));
                if (attached96) {
                    auto cap = searchShape96(b, reduced ? 1.f : opening.value(t));
                    return cap.contains({pt.x / scale, pt.y / scale}) ? HTCLIENT : HTTRANSPARENT;
                }
                return inside(b, p) ? HTCLIENT : HTTRANSPARENT;
            }
            if (desktopBar) {
                POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ScreenToClient(win, &pt);
                P p = {pt.x / r.unit + quickOffset.x, pt.y / r.unit + quickOffset.y};
                return peekHit(p) >= 0 || inside(dockBox(), p) || dockAt(p) >= 0 ? HTCLIENT : HTTRANSPARENT;
            }
            return DefWindowProcW(win, msg, w, l);
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            resetBlink = true;
            wakeUntil = max(wakeUntil, t + .025);
            return DefWindowProcW(win, msg, w, l);
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE && !menu)
                hide();
            return 0;
        case WM_SETTINGCHANGE:
            if (desk.hwnd && (w==SPI_SETDESKWALLPAPER || w==SPI_SETWORKAREA)) SetTimer(win,171,320,nullptr);
            resetBlink = true;
            systemLight();
            needsLayer = true;
            if (w == SPI_SETDESKWALLPAPER){
                Renderer::wallpaperCache() = {};
                restingWall={};
            }
            if (r.dc && (w == SPI_SETDESKWALLPAPER || opt[LinkDesktop])) {
                r.walls.clear();
                r.wallpaper((desktopBar || quick) && wallStyle() == 3 ? 1 : wallStyle());
            }
            prefs(false);
            invalidateLayer();
            break;
        case WM_DPICHANGED:
            if (r.dc && !test)
                PostMessageW(win, WM_DISPLAYCHANGE, 0, 0);
            return 0;
        case WM_POWERBROADCAST:
            resetEdges();
            touchpad.reset();
            return TRUE;
        case WM_DISPLAYCHANGE:
            resetEdges();
            if (desk.hwnd) SetTimer(win,171,320,nullptr);
            leaveBar();
            activeScreen = nullptr;
            detectScreens();
            if (ui.trayOnly) {
                hide();
                return 0;
            }
            closeChrome(true);
            if (visible)
                show(quick);
            return 0;
        case WM_HOTKEY:
            if (menu)
                return 0;
            if (recording >= 0 && ui.settings()) {
                recording = -1;
                notice(L"该快捷键已由启动台使用");
                break;
            }
            if (w == 2) {
                if (visible && quick && opening.to)
                    hide();
                else
                    show(true);
                return 0;
            }
            if (w == 3) {
                if (captured || !dockDown.empty())
                    cancelPointer();
                closeChrome(true);
                visible = false;
                show();
                openSettings();
                setHub(10);
                return 0;
            }
            if (quick) {
                show();
                return 0;
            }
            if (ui.trayOnly) {
                show();
                return 0;
            }
            if (visible && opening.to)
                hide();
            else
                show();
            return 0;
        case WakeMsg:
            show();
            return 0;
        case TrayMsg:
            if (l == NIN_BALLOONUSERCLICK) {
                pendingOffer = false;
                show();
                if (!ui.active())
                    openSettings();
                if (ui.settings())
                    setHub(20);
            } else if (l == WM_LBUTTONUP)
                show();
            else if (l == WM_RBUTTONUP)
                openTray();
            return 0;
        case WM_DEVICECHANGE:
            if ((w == DBT_DEVICEARRIVAL || w == DBT_DEVICEREMOVECOMPLETE) && l &&
                reinterpret_cast<DEV_BROADCAST_HDR *>(l)->dbch_devicetype == DBT_DEVTYP_VOLUME)
                SetTimer(win, 85, 2000, nullptr);
            return DefWindowProcW(win, msg, w, l);
        case appChangeMsg:
            if (watch && watch->first)
                SetTimer(win, 91, 1850, nullptr);
            return 0;
        case finder::Store::Settled:
            if (!visible && !desktopBar)
                idleSoon();
            return 0;
        case finder::Changed:
            receiveFiles();
            return 0;
        case WM_CLIPBOARDUPDATE: captureClip90(); return 0;
        case WM_TIMER:
            if (w==cornerId){checkCorner(t);return 0;}
            if (w==171) {KillTimer(win,171);if(desk.hwnd)desktopStart();return 0;}
            if (w == 104) {
                KillTimer(win, 104);
                timer90 = 0;
                nextStatus96 = 0;
                if (island && island->visible && islandOptions[notch::Options::Focus])
                    island->flash({0xe73e, L"专注结束", L"25 分钟", 1, 0x74ebb4}, playing::clock());
                MessageBeep(MB_OK);
                return 0;
            }
            if(w==103){finishExtension90();return 0;}
            if(w==101){restore90(); return 0;}
            if(w==102){finishShelf90();return 0;}
            if (w == 98) {
                KillTimer(win, 98);
                expireGraphics();
                return 0;
            }
            if (w == 97) {
                finishCopy66();
                return 0;
            }
            if (w == 95) {
                pollFiles();
                return 0;
            }
            if (w == 96) {
                KillTimer(win, 96);
                if (visible)
                    wakeUntil = max(wakeUntil, t + .012);
                return 0;
            }
            if (w == removalTimer) {
                pollRemoval();
                return 0;
            }
            if (w == 91) {
                KillTimer(win,91);
                collectChanges();
                if(watch && watch->first && !pausedWalk)SetTimer(win,91,1200,nullptr);
                return 0;
            }
            if (w == 85) {
                watch.reset();firstWalk=false;restartFiles();
                KillTimer(win, 85);
                driveRequested = sources.drives;
                if (scanning.valid())
                    rescanProject = true;
                if (driveScan)
                    driveScan->worker.request_stop();
                scanAsync(false);
                return 0;
            }
            if (w == driveTimer) {
                pollDrives();
                return 0;
            }
            if (w == caretTimer) {
                if (!visible || !searchEditing() || GetFocus() != win) {
                    KillTimer(win, caretTimer);
                    caretLit = caretActive = false;
                } else if (caretActive && !resetBlink && composition.empty()) {
                    caretLit = !caretLit;
                    wakeUntil = max(wakeUntil, t);
                }
                return 0;
            }
            if (w == 80) {
                updateSchedule();
                return 0;
            }
            if (w == 81) {
                updatePoll();
                return 0;
            }
            if (w == 82) {
                KillTimer(win, 82);
                displayOffer();
                return 0;
            }
            if (w == 76) {
                if (visible && !opening.to)
                    return 0;
                KillTimer(win, 76);
                if (!visible)
                    ShellExecuteW(nullptr, L"open", L"ms-screenclip:", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            if (w == 75) {
                if (opt[Schedule] && daytime != wallStyle()) {
                    daytime = wallStyle();
                    if (r.dc) {
                        r.wallpaper((desktopBar || quick) && daytime == 3 ? 1 : daytime);
                        invalidateLayer();
                    }
                }
                return 0;
            }
            if (w == 73) {
                KillTimer(win, 73);
                if (!pendingPeek.empty())
                    beginPeek(pendingPeek);
                return 0;
            }
            if (w == 74) {
                KillTimer(win, 74);
                if (!peekKey.empty() && t <= peekGrace && peekHit(mouse) < 0)
                    SetTimer(win, 74, UINT(20 + 1000 * (peekGrace - t)), nullptr);
                if (!peekKey.empty() && t > peekGrace && peekHit(mouse) < 0) {
                    int i = dockAt(mouse);
                    if (i < 0 || dockItems[i] != peekKey)
                        dismissPeek();
                }
                wakeUntil = max(wakeUntil, t + .06);
                return 0;
            }
            if (w == 72) {
                KillTimer(win, 72);
                holdItem();
                return 0;
            }
            if (w == 71) {
                barTick();
                return 0;
            }
            KillTimer(win, w);
            if (w == 69) {
                KillTimer(win,69);
                if ((visible || desktopBar) && opt[Dock] && !quick) {
                    updateRunning();
                    SetTimer(win, 69, 3500, nullptr);
                }
                return 0;
            }
            if (w == 66 || w == 67) {
                if (w == 66)
                    standby();
                else
                    deepIdle();
                return 0;
            }
            if (w == 64) {
                uploadIcons();
                return 0;
            }
            if (w == 65) {
                queueIcons();
                return 0;
            }
            if (w == 61) {
                pollScan();
                if (scanning.valid())
                    SetTimer(win, 61, 300, nullptr);
                return 0;
            }
            if (w == 60) {
                scanAsync(false);
                SetTimer(win, 60, 180000, nullptr);
                return 0;
            }
            if (w == 62) {
                edgePage();
                return 0;
            }
            if (w == 25) {
                if (ui.active() && ui.hover == 7 && ui.open.to && !ui.childVisible() && !ui.keyboard)
                    expandTargets(false);
                return 0;
            }
            if (w == 17) {
                finishGesture();
                return 0;
            }
            wakeUntil = max(wakeUntil, t + .30);
            return 0;
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP: {
            auto id = GET_POINTERID_WPARAM(w);
            POINTER_INPUT_TYPE type;
            if (!GetPointerType(id, &type) || type != PT_TOUCH)
                return DefWindowProcW(win, msg, w, l);
            POINT screen = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(win, &screen);
            P local = {screen.x / (r.unit*(quick?searchScale:1.f)) + ui.offset.x + quickOffset.x,
                       screen.y / (r.unit*(quick?searchScale:1.f)) + ui.offset.y + quickOffset.y};
            if (msg == WM_POINTERDOWN && !finger) {
                finger = id;
                pointerDown(local);
            } else if (finger == id) {
                if (IS_POINTER_CANCELED_WPARAM(w)) {
                    cancelPointer();
                    finger = 0;
                } else if (msg == WM_POINTERUP) {
                    pointerUp(local);
                    finger = 0;
                    clearHover();
                } else
                    pointerMove(local);
            }
            break;
        }
        case WM_POINTERCAPTURECHANGED:
            ui.pressed = 0;
            if (finger == GET_POINTERID_WPARAM(w)) {
                finger = 0;
                cancelPointer();
            }
            break;
        case WM_MOUSEMOVE:
            pointerMove(point());
            break;
        case WM_LBUTTONDOWN:
            pointerDown(point());
            break;
        case WM_LBUTTONUP:
            pointerUp(point());
            break;
        case WM_CAPTURECHANGED:
            scaleDrag=mediaDrag=false;
            selectingText=false;
            ui.pressed = 0;
            if (barMoving || captured || !dockDown.empty() || scrubbingPages)
                cancelPointer();
            break;
        case WM_SETCURSOR:
            if (quick && !actionOpen.to && photoPath.empty() && LOWORD(l) == HTCLIENT) {
                POINT pos{};
                GetCursorPos(&pos);
                ScreenToClient(win, &pos);
                auto box = outerSpot();
                if (scaleDrag || inside(resizeGrip(box), {pos.x/(r.unit*searchScale)+quickOffset.x,
                                                          pos.y/(r.unit*searchScale)+quickOffset.y})) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZENWSE));
                    return TRUE;
                }
            }
            return DefWindowProcW(win, msg, w, l);
        case WM_RBUTTONUP:
            if (desktopBar) {
                show();
                openSettings();
                setHub(16);
                return 0;
            }
            mouse = point();
            if(!ui.active()&&searching()&&!inFolder()){
                int at=(!photoPath.empty()||(!previewPath.empty()&&inside(mediaBox(),mouse)))?previewIndex():hit(mouse);
                if(fileAt(at)){openFileMenu(at,mouse);return 0;}
                if(actionOpen.to){closeFileMenu();return 0;}
            }
            if (quick) {
                int i = hit(mouse);
                if (i >= 0) {
                    selected = i;
                    quickAction('C', i);
                }
                return 0;
            }
            if (ui.trayOnly)
                closeChrome();
            else if (!captured && dockDown.empty() && !gesture && !folder.active(t) && !ui.dialog()) {
                if (ui.active() && inside(ui.frame, mouse))
                    break;
                closeChrome(true);
                context(hit(mouse));
            }
            break;
        case WM_MOUSEWHEEL:
            if (touchpad.listening && gestureGrid() && touchpad.recognition.scrollUntil>t && !(w&MK_CONTROL))
                return 0;
            if (!peekKey.empty()) {
                peekAction(GET_WHEEL_DELTA_WPARAM(w) < 0 ? 1 : 0);
                return 0;
            }
            wheel(GET_WHEEL_DELTA_WPARAM(w));
            break;
        case WM_MOUSEHWHEEL:
            wheel(-GET_WHEEL_DELTA_WPARAM(w), true);
            break;
        case WM_SYSKEYDOWN:
            if (recording >= 0) {
                setBinding(UINT(w));
                break;
            }
            return DefWindowProcW(win, msg, w, l);
        case WM_KEYDOWN:
            if(ui.removing() && (l & (1L << 30)) && (w==VK_RETURN || w==VK_SPACE))
                return 0;
            if (composition.empty())
                key(UINT(w));
            break;
        case WM_CHAR:
            if(actionOpen.to){
                if(rename66&&(w==8||w>=32)){
                    if(renameAll)renameValue.clear();renameAll=false;
                    if(w==8){
                        if(!renameValue.empty()){
                            bool low=IS_LOW_SURROGATE(renameValue.back());renameValue.pop_back();
                            if(low&&!renameValue.empty())renameValue.pop_back();
                        }
                    }else if(renameValue.size()<255)renameValue+=wchar_t(w);
                    wakeUntil=max(wakeUntil,t+.05);
                }return 0;
            }
            if(exchange(skipSpace,false)&&w==32)return 0;
            if(!photoPath.empty())return 0;
            if (!captured && (w == 8 || w >= 32))
                type(wchar_t(w));
            break;
        case WM_IME_STARTCOMPOSITION:
            ime(0);
            return 0;
        case WM_IME_COMPOSITION:
            ime(l);
            if (l & GCS_RESULTSTR)
                composition.clear();
            wakeUntil = max(wakeUntil, t + .05);
            return DefWindowProcW(win, msg, w, l & ~GCS_COMPSTR);
        case WM_IME_ENDCOMPOSITION:
            resetBlink = true;
            imeCursor = -1;
            composition.clear();
            break;
        default:
            return DefWindowProcW(win, msg, w, l);
        }
        wakeUntil = max(wakeUntil, t + .025);
        return 0;
    }
};

Pad pad;
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE)
        pad.win = h;
    try {
        return pad.message(m, w, l);
    } catch (...) {
        PostQuitMessage(2);
        return 0;
    }
}
int demo() {
    auto &u = pad;
    u.test = true;
    u.opt[Pad::Dock] = 1;
    u.reset();
    for (auto &key : u.results)
        if (u.cat.apps.contains(key) && u.pins.size() < 7)
            u.pins.push_back(key);
    u.rebuildDock();
    u.r.init(nullptr, 1280, 800);
    u.r.wallpaper(u.style);
    for (auto &m : u.bloom)
        m.set(0);
    u.reveal(true);
    auto handle = GetStdHandle(STD_OUTPUT_HANDLE);
    u.visible = true;
    u.setupLight({800, 150});
    for (int i = 0; i < 588; i++) {
        u.t = i / 60.;
        auto mid = [](Box b) { return P{Chrome::midX(b), Chrome::midY(b)}; };
        auto click = [&](int id) {
            P pt = mid(u.ui.bounds(id));
            u.pointerMove(pt);
            u.pointerDown(pt);
            u.pointerUp(pt);
        };
        if (i == 41 && u.cat.groups.contains(u.results.front()))
            u.openFolder(u.results.front(), u.grid(false).pos(u.cx(), 0));
        if (i == 99)
            u.closeFolder();
        if (i == 134)
            u.openSettings();
        if (i == 160)
            click(201);
        if (i == 184)
            click(253);
        if (i == 214)
            click(262);
        if (i == 237)
            click(292);
        if (i == 255)
            click(90);
        if (i >= 277 && i < 351)
            u.pointerMove({u.cx() - 221 + 442 * smooth((i - 277) / 73.f), u.r.H - 64});
        if (i == 351) {
            u.pointerMove({u.cx(), u.cy()});
            u.moveBar({33, u.cy()});
            u.rebuildDock();
        }
        if (i >= 353 && i < 404)
            u.pointerMove({62, u.cy() - 192 + 384 * smooth((i - 353) / 50.f)});
        if (i == 408)
            u.hide();
        if (i == 435) {
            u.reset();
            u.quick = true;
            u.reveal(true);
            u.search();
        }
        if (i == 460)
            u.type('#');
        if (i == 467)
            u.type(L'设');
        if (i == 471)
            u.type(L'计');
        if (i == 494)
            u.key(VK_TAB);
        if (i == 509)
            u.key(VK_DOWN);
        if (i == 525) {
            u.query = L">截图";
            u.search();
        }
        if (i == 570)
            u.hide();
        u.draw();
        u.r.writeFrame(handle);
    }
    return 0;
}
int verify() {
    auto &u = pad;
    u.test = true;
    u.t = 1;
    u.reset();
    u.setupLight({800, 170});
    u.opening.set(1);
    auto outDir = home.parent_path() / L"checks";
    fs::create_directories(outDir);
    ofstream log(outDir / L"test.txt");
    auto expect = [&](bool ok, const char *name) {
        log << (ok ? "PASS " : "FAIL ") << name << endl;
        if (!ok)
            throw E_FAIL;
    };
    IconPixels mock;
    mock.w = mock.h = 256;
    mock.pixels.resize(256 * 256, 0x50000000);
    for (int y = 104; y < 152; y++)
        for (int x = 104; x < 152; x++)
            mock.pixels[y * 256 + x] = 0xff1288e0;
    mock.measure();
    expect(mock.extent() == 48, "ignore faint frame around small icon");
    auto art = glass::finish(mock);
    expect(art[0] == 0 && (art[128 * 256 + 128] >> 24) == 255, "continuous corner mask and solid center");
    auto &c = u.cat;
    log << "apps " << c.apps.size() << " groups " << c.groups.size() << " top level " << c.root.size()
        << endl;
    set<wstring> seen;
    int count = 0;
    for (auto &k : c.root) {
        if (c.groups.contains(k)) {
            for (auto &item : c.groups.at(k).items) {
                count++;
                seen.insert(item);
            }
        } else {
            count++;
            seen.insert(k);
        }
    }
    expect(seen.size() == c.apps.size() && count == int(seen.size()), "each app exactly once");
    expect(glass::white.pixel(1.1f) == 0xffffffffu && glass::white.pixel(-.1f) == 0,
           "clamp out-of-range opacity before premultiplication");
    int invalid = 0;
    for (int i = 0; i < glass::N * glass::N; i++) {
        auto p = glass::tone(glass::folderPixel(i));
        if (p.r > p.g || p.g > p.b || p.b > p.a || p.b - p.r > 58)
            invalid++;
    }
    expect(invalid == 0, "all 65536 folder pixels have valid premultiplied channels and neutral highlights");
    u.r.init(nullptr, 2560, 1600);
    u.r.wallpaper(u.style);
    u.draw();
    u.r.png(outDir / L"native.png");
    u.r = Renderer{};
    u.r.theme = u.theme;
    u.r.init(nullptr, 1280, 800);
    u.r.wallpaper(u.style);
    log << (u.r.software ? "WARP" : "Hardware GPU") << endl;
    auto shot = [&](const wchar_t *file) {
        u.t += .8;
        u.draw();
        u.r.png(outDir / file);
    };
    {
        App pending;
        pending.name = L"Lanpad placeholder test";
        u.r.icons[pending.name].Reset();
        u.r.begin();
        for (float side : {.72f, 1.f, 1.28f, 2.f, 3.f, 54.f})
            u.r.icon(pending, 75, 75, side, 1);
        u.r.end(1);
        u.r.icons.erase(pending.name);
        expect(true, "uncached Dock fallback at animation start");
    }
    shot(L"home.png");
    auto savedStyle = u.iconMode;
    u.iconMode = 2;
    shot(L"dark-icons.png");
    u.iconMode = savedStyle;
    u.r.iconStyle = u.iconMode;
    u.r.icons.clear();
    u.r.begin();
    int slot = 0;
    for (auto &[key, a] : c.apps) {
        if (u.broken.contains(key))
            continue;
        u.r.icon(a, (slot % 20) * 80 + 40, (slot / 20) * 82 + 52, 68, 1);
        slot++;
    }
    u.r.end(1);
    u.r.png(outDir / L"icons.png");
    int hdCount = 0;
    for (auto &[id, a] : c.apps) {
        error_code ec;
        if (fs::file_size(glass::cache(a), ec) <= 256 * 256 * 4 && !ec)
            hdCount++;
    }
    log << "256px cache files " << hdCount << endl;
    auto it = find(u.results.begin(), u.results.end(), L"bailongma");
    if (it != u.results.end()) {
        int idx = int(it - u.results.begin());
        u.page.set(float(idx / u.grid(false).capacity()));
        u.pointerMove(u.grid(false).pos(u.cx(), idx));
        shot(L"hover.png");
        u.reset();
    }
    int missing = 0;
    for (auto &[k, a] : c.apps)
        if (!a.packaged && !fs::exists(a.target))
            missing++;
    log << "missing shortcuts " << missing << endl;
    ofstream report(outDir / L"unavailable.txt");
    report << "\xef\xbb\xbf";
    int unavailable = 0;
    for (auto &[k, a] : c.apps)
        if (!a.packaged && ::missing(a.target)) {
            report << utf8(a.name) << '\t' << (fs::exists(a.target) ? "目标路径不存在" : "快捷方式不存在")
                   << endl;
            unavailable++;
        }
    log << "all unavailable " << unavailable << endl;
    for (int i = 1; i < u.pages(false); i++) {
        u.wheel(-120);
        u.t += .65;
        u.draw();
        expect(u.current(false) == i, "wheel page");
    }
    u.key(VK_HOME);
    u.t += .6;
    u.draw();
    if (!c.root.empty() && c.groups.contains(c.root[0])) {
        P p = u.grid(false).pos(u.cx(), 0);
        u.pointerDown(p);
        u.pointerUp(p);
        expect(u.inFolder(), "folder opens");
        shot(L"folder.png");
        if (u.pages(true) > 1) {
            u.key(VK_NEXT);
            u.t += .6;
            u.draw();
            expect(u.current(true) == 1, "folder page");
        }
        u.back();
        u.t += .5;
        u.draw();
        expect(!u.inFolder(), "folder closes");
    }
    u.reset();
    for (auto ch : wstring(L"Adobe"))
        u.type(ch);
    shot(L"search.png");
    expect(!u.results.empty() && u.selected == 0, "search and selection");
    u.back();
    u.type(L'微');
    u.type(L'信');
    u.t += .6;
    u.draw();
    expect(find(u.results.begin(), u.results.end(), L"微信") != u.results.end(),
           "Chinese search incl folders");
    u.back();
    u.t += .5;
    u.pointerDown({40, 300});
    u.t += .1;
    u.pointerMove({-400, 300});
    u.pointerUp({-400, 300});
    u.t += .6;
    u.draw();
    expect(u.current(false) == 1, "drag page");
    u.reset();
    u.reduced = true;
    u.gotoPage(1);
    u.t += .2;
    u.draw();
    expect(!u.page.active(u.t), "reduced motion");
    u.reset();
    u.reduced = false;
    auto before = c.root;
    auto displayed = u.results;
    auto src = u.grid(false).pos(u.cx(), 6), dst = u.grid(false).pos(u.cx(), 8);
    u.pointerDown(src);
    u.t += .35;
    u.pointerMove(dst);
    u.t += .2;
    u.draw();
    u.pointerUp(dst);
    u.t += .4;
    u.draw();
    expect(u.results[8] == displayed[6], "drag reorder");
    u.pointerDown(dst);
    u.t += .35;
    u.pointerMove(src);
    u.pointerUp(src);
    u.t += .4;
    u.draw();
    expect(c.root == before, "drag reorder reversed");
    u.reset();
    u.t += 1;
    u.wheel(-120);
    u.t += .073;
    auto old = u.page.state(u.t);
    u.wheel(120);
    auto fresh = u.page.state(u.t);
    expect(old.first > .05f && old.second > 0 && abs(old.first - fresh.first) < .0001 &&
               abs(old.second - fresh.second) < .001,
           "reverse wheel without resetting velocity");
    u.t += .7;
    u.draw();
    expect(u.page.value(u.t) == 0, "reversal settles on original page");
    for (int i = 0; i < 6; i++) {
        u.t += .014;
        u.wheel(-26, true);
        u.draw();
    }
    expect(u.gesture && u.page.value(u.t) > .20 && u.page.value(u.t) < .5,
           "precision horizontal scroll follows input");
    u.t += .09;
    u.finishGesture();
    u.t += .53;
    u.draw();
    expect(u.page.value(u.t) == 1, "precision scroll snaps on release");
    for (int i = 0; i < 6; i++) {
        u.t += .012;
        u.wheel(i < 3 ? -36 : 36, true);
    }
    u.t += .09;
    u.finishGesture();
    u.t += .54;
    u.draw();
    expect(u.page.value(u.t) == 1, "retract short trackpad move");
    u.reset();
    u.t += .32;
    u.pointerDown({10, 300});
    u.t += .25;
    u.pointerMove({850, 300});
    expect(u.page.value(u.t) < 0 && u.page.value(u.t) > -.16f,
           "drag at first page has non-linear resistance");
    u.pointerUp({850, 300});
    u.t += .6;
    u.draw();
    expect(u.page.value(u.t) == 0, "edge spring restores first page");
    auto coord = u.grid(false).pos(u.cx(), 0);
    u.pointerMove(coord);
    u.t += .22;
    u.draw();
    u.pointerDown(coord);
    u.t += .09;
    u.draw();
    u.pointerUp(coord);
    u.t += .077;
    u.draw();
    u.r.png(outDir / L"unfold.png");
    auto early = u.folder.value(u.t);
    u.closeFolder();
    u.t += .075;
    u.draw();
    float v = u.folder.value(u.t);
    u.openFolder(c.root[0], coord);
    expect(early > 0 && v > 0 && abs(u.folder.value(u.t) - v) < .00001, "folder can reverse twice");
    u.t += .61;
    u.draw();
    u.t += .05;
    u.closeFolder();
    u.t += .52;
    u.draw();
    expect(u.opened.empty(), "close cleans up after interrupted open");
    u.reset();
    u.opening.set(0);
    for (auto &m : u.bloom)
        m.set(0);
    u.reveal(true);
    u.t += .117;
    u.draw();
    u.r.png(outDir / L"bloom.png");
    auto band = u.bloom[1].state(u.t);
    u.reveal(false);
    expect(abs(u.bloom[1].value(u.t) - band.first) < .0001, "reverse entry without position jump");
    u.t += .048;
    u.reveal(true);
    u.t += .65;
    u.draw();
    expect(u.opening.value(u.t) == 1 && u.bloom[4].value(u.t) == 1, "reopen settles all springs");
    u.reset();
    u.reduced = true;
    u.pointerDown(coord);
    u.pointerUp(coord);
    u.t += .15;
    u.draw();
    expect(u.folder.value(u.t) == 1, "reduced motion folder completes by 150 ms");
    u.t += .15;
    u.closeFolder();
    u.t += .15;
    u.draw();
    u.reduced = false;
    u.reset();
    u.reset();
    u.t += .6;
    for (int ccount : {6, 7, 8}) {
        u.columns = ccount;
        auto g = u.grid(false);
        int index = 0;
        for (int j = 0; j < g.capacity(); j++)
            if (u.hit(g.pos(u.cx(), j)) == j)
                index++;
        expect(index == g.capacity(), "grid hit targets remain aligned");
    }
    u.reset();
    u.t += .2;
    for (int i = 0; i < 42; i++) {
        u.t += .016;
        auto p = u.grid(false).pos(u.cx(), i % 8);
        u.pointerMove({p.x + 22, p.y - 28});
        u.draw();
    }
    u.t += .28;
    u.draw();
    expect(u.over == 1, "hover sweep across folder and app icons");
    u.reset();
    for (int j = 0; j < 40; j++) {
        auto p0 = u.grid(false).pos(u.cx(), 0);
        if (j % 5 == 0)
            u.openFolder(c.root[0], p0);
        if (j % 5 == 3)
            u.closeFolder();
        u.t += .016;
        u.draw();
    }
    u.t += .55;
    u.draw();
    expect(u.opened.empty(), "rapid folder alternation");
    u.reset();
    auto copy = c;
    auto id = copy.group(L"测试", L"微信");
    copy.dissolve(id);
    expect(copy.root.front() == L"微信", "folder changes in memory");
    {
        auto snapshot = c;
        auto mid = [](Box box) { return P{Chrome::midX(box), Chrome::midY(box)}; };
        auto click = [&](int code) {
            P p = mid(u.ui.bounds(code));
            u.pointerDown(p);
            u.pointerUp(p);
        };
        u.reset();
        u.prefs(false);
        u.opening.set(1);
        u.pointerDown(mid(u.settings()));
        u.pointerUp(mid(u.settings()));
        shot(L"settings.png");
        expect(u.ui.settings() && u.r.liquid.uiBlur, "GPU settings with live backdrop");
        click(26);
        click(51);
        click(41);
        u.t += .4;
        u.draw();
        expect(u.columns == 6 && u.iconMode == 1 && u.mode == 1, "settings live preview");
        click(42);
        expect(u.reduced, "reduced motion control");
        click(90);
        u.t += .5;
        u.draw();
        u.prefs(false);
        expect(!u.ui.active(), "dismiss settings");
        u.reset();
        auto ix = int(find(u.results.begin(), u.results.end(), L"bailongma") - u.results.begin());
        if (ix >= int(u.results.size()))
            ix = 6;
        u.mouse = u.grid(false).pos(u.cx(), ix);
        u.context(ix);
        u.hoverCommand(7, true);
        u.key(VK_RIGHT);
        shot(L"menu.png");
        expect(u.ui.childVisible() && u.ui.keyFocus == 100, "folder submenu and keyboard");
        u.key(VK_LEFT);
        expect(!u.ui.childVisible() && u.ui.active(), "back from submenu");
        u.key(VK_RIGHT);
        auto dest = u.ui.targets.at(0), k = u.ui.key;
        u.key(VK_RETURN);
        expect(c.groups.at(dest).items.back() == k, "move with keyboard");
        c = snapshot;
        u.reset();
        u.mouse = {u.r.W - 1, u.r.H - 1};
        u.context(-1);
        expect(u.ui.frame.right < u.r.W && u.ui.frame.bottom < u.r.H, "screen margin");
        click(2);
        u.type(L'工');
        u.type(L'作');
        shot(L"dialog.png");
        expect(u.ui.name == L"工作" && u.query.empty(), "folder editor isolated");
        u.key(VK_RETURN);
        expect(c.name(c.root.front()) == L"工作", "folder name accepted");
        u.context(0);
        u.runCommand(13);
        u.key(VK_ESCAPE);
        u.t += .6;
        u.draw();
        expect(c.name(c.root.front()) == L"工作", "cancel dissolve");
        c = snapshot;
        u.reset();
        u.context(-1, true);
        shot(L"tray.png");
        expect(u.ui.trayOnly && u.ui.rows.size() == 3, "tray popover");
        u.reset();
    }
#include "verify25.inl"
#include "verify3.inl"
#include "verify301.inl"
#include "verify36.inl"
#include "verify43.inl"
#include "verify44.inl"
#include "verify53.inl"
#include "verify54.inl"
#include "verify60.inl"
#include "verify90.inl"
    auto original = dataDir;
    dataDir = outDir / L"roundtrip";
    fs::create_directories(dataDir);
    expect(c.save(), "layout write in test folder");
    Catalog clone;
    clone.apps = c.apps;
    clone.load();
    dataDir = original;
    bool same = clone.root == c.root && clone.groups.size() == c.groups.size();
    for (auto &[k, g] : c.groups)
        same = same && clone.groups.at(k).items == g.items;
    expect(same, "layout roundtrip");
    return 0;
}
#include "verify_island_ui.inl"
#include "verify_desktop.inl"
#include "verify_corner_benchmark.inl"
int run(HINSTANCE instance, wstring args) {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    home = fs::path(path).parent_path();
    if (args==L"--verify-desktop" || args==L"--verify-desktop-cpu" || args==L"--verify-desktop-window")
        return verifyDesktop(args.ends_with(L"-cpu"),args.ends_with(L"-window"));
    if (args == L"--verify-air" || args == L"--verify-air-download" || args == L"--air-source")
        return airsetup::run(args != L"--air-source", args == L"--air-source", args == L"--verify-air-download") ? 0 : 1;
    if (args == L"--benchmark-corners")return verifyCornerCost();
    if (args == L"--verify-island-ui")
        return verifyIslandUI();
    if(args.starts_with(L"--read-plugin90 \"")&&args.ends_with(L'"')&&args.size()>18)
        return pad.parseExtension90(args.substr(17,args.size()-18));
    if (args.starts_with(L"--apply "))
        return release::apply(path, args);
    bool upgraded = args == L"--updated" || args == L"--updated-tray";
    bool restored = args == L"--restored" || args == L"--restored-tray";
    if (upgraded || restored)
        args = args.ends_with(L"-tray") ? L"--tray" : L"";
    if (args == L"--verify-feed" || args == L"--probe-update") {
        release::Transfer state;
        bool live = args == L"--probe-update";
        auto dist = home.parent_path() / L"dist";
        auto manifest =
            live ? release::fetch(release::channel, 8192, state) : release::read(dist / L"stable.bin");
        auto info = release::parse(manifest);
        if (!info.version)
            return 10;
        if (info.version != release::current)
            return 11;
        auto package = live ? release::fetch(release::package(info.version), info.size, state)
                            : release::read(dist / L"Lanpad.lpu");
        if (!release::matches(info, package))
            return 12;
        manifest[12] ^= 1;
        if (release::parse(manifest).version)
            return 13;
        package[14] ^= 1;
        if (release::matches(info, package))
            return 14;
        return 0;
    }
    dataDir = home / L"data";
    fs::create_directories(dataDir);
    auto fixture = home.parent_path() / L"build" / L"qa36" / L"data";
    if (args == L"--verify" && fs::exists(fixture / L"layout.conf"))
        dataDir = fixture;
    pad.cat.load();
    pad.committed = {pad.cat.root, pad.cat.groups};
    pad.prefs(false);
    pad.detectScreens();
    pad.index.load();
    if (args != L"--verify" && args != L"--demo" && args != L"--smoke" && args != L"--profile-gpu" && args != L"--profile-cpu" &&
        args != L"--stress") {
        pad.loadShared();
        pad.loadPersonal();
        pad.loadFlows();
        if (pad.opt[Pad::UsageRank])
            pad.index.loadHours();
        pad.starts = pad.autoStart();
    }
    pad.r.theme = pad.theme;
    if (args == L"--preview43") {
        auto &u = pad;
        u.test = true;
        u.checkStartup();
        u.reset();
        u.t = 1;
        u.opening.set(1);
        u.r.init(nullptr, 1280, 800);
        u.r.wallpaper(u.wallStyle());
        auto shot = [&](const wchar_t *file) {
            u.t += 1;
            u.draw();
            u.r.png(home.parent_path() / L"checks" / file);
        };
        u.setupLight({780, 228});
        shot(L"overview43.png");
        u.openSettings();
        u.setHub(1);
        shot(L"appearance43.png");
        u.setHub(16);
        shot(L"bar43.png");
        u.setHub(15);
        shot(L"quality43.png");
        u.setHub(14);
        shot(L"themes43.png");
        u.setHub(18);
        shot(L"packs43.png");
        u.closeChrome(true);
        u.mouse = {840, 310};
        int idx = 0;
        while (idx < int(u.results.size()) && !u.cat.apps.contains(u.results[idx]))
            idx++;
        if (idx < int(u.results.size())) {
            u.context(idx);
            u.expandTargets(true);
            shot(L"menu43.png");
        }
        return 0;
    }
    if (args == L"--index36") {
        library::Result out;
        library::windowsFiles(out);
        return out.indexed < 0 ? 1 : 0;
    }
    if (args == L"--check-update") {
        auto bytes = release::read(home.parent_path() / L"dist" / L"Lanpad.lpu");
        if (release::verify(bytes) != release::current)
            return 1;
        auto scratch = home.parent_path() / L"build" / L"update-check";
        fs::create_directories(scratch);
        if (!atomicWrite(scratch / L"Lanpad.exe", L"old"))
            return 2;
        if (release::swapPayload(scratch, bytes, release::current))
            return 3;
        if (!release::swapPayload(scratch, bytes, release::current - 1))
            return 4;
        if (release::read(scratch / L"Lanpad.exe") != release::read(path))
            return 5;
        bytes[160] ^= 1;
        if (release::verify(bytes) != 0)
            return 6;
        return lines(scratch / L"Lanpad.previous.exe") == Keys{L"old"} ? 0 : 7;
    }
    if (args == L"--verify" || args == L"--demo")
        pad.checkStartup();
    if (args == L"--verify")
        return verify();
    if (args == L"--demo")
        return demo();
    bool soak = args == L"--stress";
    Renderer::forceCPU = args == L"--profile-cpu";
    bool profileGPU = args == L"--profile-gpu" || soak || Renderer::forceCPU;
    if (HWND prior = FindWindowW(ClassName, nullptr); prior && !profileGPU) {
        DWORD pid = 0;
        GetWindowThreadProcessId(prior, &pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(prior, WakeMsg, 0, 0);
        return 0;
    }
    if (args.empty() || args == L"--tray") {
        if (!upgraded && !restored && release::startHelper(path, args == L"--tray", false))
            return 0;
        error_code ec;
        fs::create_directories(home / L"Updates", ec);
    }
    pad.checkStartup();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.lpszClassName = profileGPU ? L"Lanpad.GPU.Check" : ClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCE(1));
    if (!RegisterClassW(&wc))
        throw E_FAIL;
    HWND win = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"岚 · 启动台",
                               WS_POPUP, 0, 0, 800, 500, nullptr, nullptr, instance, nullptr);
    if (!win)
        throw E_FAIL;
    if (!profileGPU) {
        if(args != L"--smoke"){pad.loadWake();pad.init90();}
        pad.registerKeys();
        pad.tray(true);
    }
    if (profileGPU || args == L"--smoke") {
        auto dir = home.parent_path() / L"checks";
        fs::create_directories(dir);
        ofstream report(dir / (soak ? L"stress.txt" : Renderer::forceCPU ? L"cpu.txt" : profileGPU ? L"profile.txt" : L"window.txt"));
        report << "Registered hotkey " << pad.hotkey << endl;
        report << "Search and organize hotkeys " << pad.bindings[1].registered << " "
               << pad.bindings[2].registered << endl;
        report << "Monitors " << pad.screens.size() << endl;
        for (auto &m : pad.screens)
            report << utf8(m.szDevice) << " " << m.rcMonitor.right - m.rcMonitor.left << "x"
                   << m.rcMonitor.bottom - m.rcMonitor.top << endl;
        pad.r.init(win, 2560, 1600);
        report << "Render backend " << (pad.r.software ? "WARP" : "GPU") << endl;
        if (Renderer::forceCPU && !pad.r.software)
            throw E_FAIL;
        pad.r.wallpaper(pad.style);
        pad.reset();
        pad.t = now();
        for (auto &m : pad.bloom)
            m.set(0);
        double prepStamp = now();
        pad.reveal(true);
        report << "First reveal preparation before animation (ms) " << (now() - prepStamp) * 1000 << endl;
        pad.test = true;
        auto p = pad.grid(false).pos(pad.cx(), 0);
        double baseTime = pad.t;
        vector<double> frameMs;
        int samples = soak ? 10000 : 500;
        report << "Display refresh Hz " << pad.r.refreshHz << endl;
        for (int frame = 0; frame < samples; frame++) {
            int i = frame % 500;
            pad.t = baseTime + frame / 165.;
            if (!i && frame) {
                pad.reset();
                pad.reveal(true);
                PROCESS_MEMORY_COUNTERS_EX pm = {};
                pm.cb = sizeof(pm);
                if (GetProcessMemoryInfo(GetCurrentProcess(),
                                         reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pm), sizeof(pm)))
                    report << "Cycle " << frame / 500 << " commit MiB " << pm.PrivateUsage / 1048576.
                           << " icons " << pad.r.icons.size() << endl;
            }
            if (i == 38)
                pad.pointerMove(p);
            if (i == 55)
                pad.pointerDown(p);
            if (i == 73)
                pad.pointerUp(p);
            if (i == 165)
                pad.closeFolder();
            if (i == 214)
                pad.wheel(-120);
            if (i == 240)
                pad.wheel(120);
            if (i > 84 && i < 165)
                pad.pointerMove({pad.cx() + sin(i * .06f) * 300.f, pad.cy()});
            if (i == 300)
                pad.openSettings();
            if (i == 360)
                pad.closeChrome();
            if (i == 406) {
                pad.mouse = {800, 500};
                pad.context(6);
                pad.hoverCommand(7, true);
            }
            if (i == 452)
                pad.expandTargets(true);
            if (i == 492)
                pad.closeChrome(true);
            double stamp = now();
            pad.draw();
            if (frame >= 8)
                frameMs.push_back(1000 * (now() - stamp));
        }
        for (int j = 0; j < int(frameMs.size()); j++)
            if (frameMs[j] > 11)
                report << "Slow frame " << j + 8 << " took " << frameMs[j] << " ms" << endl;
        sort(frameMs.begin(), frameMs.end());
        report << "DirectComposition / DXGI Present: " << samples
               << " frames OK, hidden window. Draw+Present CPU wait "
                  "(ms), median "
               << frameMs[frameMs.size() / 2] << " p95 " << frameMs[frameMs.size() * 95 / 100] << " max "
               << frameMs.back() << endl;
        for (int styleId : {3, 0, 2, pad.style}) {
            pad.r.wallpaper(styleId);
            pad.draw();
            report << "background " << styleId << " rendered; DWM acrylic attribute " << pad.r.systemBlur
                   << endl;
        }
        pad.reset();
        pad.opening.set(1);
        pad.draw();
        pad.r.trim();
        double start = now();
        pad.reset();
        pad.draw();
        report << "Folder tiles " << pad.r.tiles.size() << endl;
        report << "Warm frame after hide, incl Present (ms) " << 1000 * (now() - start) << endl;
        pad.mouse = {pad.r.W - 6, pad.r.H - 15};
        pad.context(-1, true);
        pad.ui.offset = {pad.ui.frame.left - 29, pad.ui.frame.top - 29};
        pad.t += .5;
        pad.draw();
        report << "Tray offset render OK" << endl;
        pad.reset();
        pad.quick = true;
        pad.activeScreen = MonitorFromWindow(win, MONITOR_DEFAULTTOPRIMARY);
        pad.visible = true;
        pad.test = false;
        pad.query = L"#设计";
        pad.search();
        pad.t += .5;
        pad.draw();
        RECT quickRect = {};
        GetClientRect(win, &quickRect);
        if (quickRect.right != int(Pad::quickCanvas * pad.searchScale * pad.r.unit + .5f) || quickRect.bottom >= 1600)
            throw E_FAIL;
        report << "Standalone search on transparent surface " << quickRect.right << " x " << quickRect.bottom
               << " OK" << endl;
        pad.t = now();
        pad.query = L">蓝牙";
        pad.search();
        auto deadline = now() + .6;
        do {
            pad.t = now();
            pad.draw();
        } while (pad.quickHeight.active(pad.t) && pad.t < deadline);
        pad.t = now();
        pad.draw();
        RECT smallRect = {};
        GetClientRect(win, &smallRect);
        report << "Resized window height " << smallRect.bottom << " target " << pad.quickHeight.to
               << " results " << pad.results.size() << endl;
        if (smallRect.bottom >= quickRect.bottom)
            throw E_FAIL;
        report << "Standalone window shrank to " << smallRect.bottom << " px" << endl;
#include "quick_check77.inl"
        pad.attached96 = true;
        pad.fitQuick(true);
        RECT topSearch{};
        GetWindowRect(win, &topSearch);
        MONITORINFO primary = {sizeof(primary)};
        if (!GetMonitorInfoW(pad.activeScreen, &primary) || topSearch.top != primary.rcMonitor.top)
            throw E_FAIL;
        report << "Top-attached search" << endl;
#include "quick_check77.inl"
        pad.attached96 = false;
        pad.visible = false;
        pad.test = true;
        pad.quick = false;
        pad.quickOffset = {};
        pad.reset();
        pad.opening.set(1);
        pad.rebuildGraphics();
        pad.draw();
        report << "Rebuilt D3D/D2D/DirectComposition on same HWND OK" << endl;
        pad.reset();
        pad.test = true;
        auto oldDock = pad.opt[Pad::Dock];
        pad.opt[Pad::Dock] = 1;
        pad.desktopBar = true;
        pad.barReveal.set(1);
        pad.quickOffset = {0, pad.r.H - 205};
        pad.draw();
        if (SendMessageW(win, WM_MOUSEACTIVATE, 0, 0) != MA_NOACTIVATE)
            throw E_FAIL;
        if (SendMessageW(win, WM_NCHITTEST, 0, MAKELPARAM(0, 0)) != HTTRANSPARENT)
            throw E_FAIL;
        RECT region = {};
        if (GetWindowRgnBox(win, &region) == ERROR || region.right <= region.left)
            throw E_FAIL;
        pad.leaveBar();
        if (GetWindowRgnBox(win, &region) != ERROR)
            throw E_FAIL;
        pad.opt[Pad::Dock] = oldDock;
        pad.reset();
        report << "Desktop Dock render, passive activation and pointer pass-through OK" << endl;
        auto dummy = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Lanpad preview test", WS_POPUP, 0, 0, 520,
                                     320, nullptr, nullptr, instance, nullptr);
        HTHUMBNAIL preview = nullptr;
        if (dummy && SUCCEEDED(DwmRegisterThumbnail(win, dummy, &preview))) {
            DWM_THUMBNAIL_PROPERTIES thumbProps = {};
            thumbProps.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION;
            thumbProps.fVisible = TRUE;
            thumbProps.rcDestination = {0, 0, 130, 80};
            report << "DWM test thumbnail "
                   << (SUCCEEDED(DwmUpdateThumbnailProperties(preview, &thumbProps)) ? "OK" : "unavailable")
                   << endl;
            DwmUnregisterThumbnail(preview);
        } else
            report << "DWM thumbnail unavailable" << endl;
        if (dummy)
            DestroyWindow(dummy);
        pad.r.icons.clear();
        pad.test = false;
        pad.queueIcons();
        while (pad.preparing.valid() || !pad.ready.empty()) {
            Sleep(5);
            pad.uploadIcons();
        }
        report << "Prefetched " << pad.r.icons.size() << " icons" << endl;
        pad.test = true;
        if (pad.r.icons.empty())
            throw E_FAIL;
        pad.test = false;
        pad.standby();
        if (pad.r.dc) {
            auto standbyStart = now();
            pad.reset();
            pad.opening.set(1);
            pad.draw();
            report << "Standby frame, incl Present (ms) " << 1000 * (now() - standbyStart) << endl;
        }
        pad.deepIdle();
        if (pad.r.dc)
            throw E_FAIL;
        Sleep(400);
        vector<ULONG_PTR> ws(131072);
        if (QueryWorkingSet(GetCurrentProcess(), ws.data(), DWORD(ws.size() * sizeof(ULONG_PTR)))) {
            auto setInfo = (PSAPI_WORKING_SET_INFORMATION *)ws.data();
            size_t nPrivate = 0;
            for (size_t j = 0; j < setInfo->NumberOfEntries; j++)
                if (!setInfo->WorkingSetInfo[j].Shared)
                    nPrivate++;
            SYSTEM_INFO sys;
            GetSystemInfo(&sys);
            report << "Deep idle private working set (MiB) " << nPrivate * sys.dwPageSize / 1048576. << endl;
        }
        PROCESS_MEMORY_COUNTERS_EX pm = {};
        pm.cb = sizeof(pm);
        if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm)))
            report << "Deep idle private commit (MiB) " << pm.PrivateUsage / 1048576. << endl;
        double cold = now();
        pad.warm(&report);
        report << "Deep idle to ready (ms) " << (now() - cold) * 1000 << endl;
        if (!pad.r.dc || !pad.r.wall || pad.r.icons.empty() || pad.restingWall.surface || pad.parked)
            throw E_FAIL;
        if (soak) {
            for (int cycle = 0; cycle < 5; ++cycle) {
                auto tint = pad.r.autoTint;
                pad.deepIdle();
                auto cycleStart = now();
                pad.warm();
                if (!pad.r.dc || !pad.r.wall || pad.r.icons.empty() || pad.r.autoTint != tint)
                    throw E_FAIL;
                report << "Reopen cycle " << cycle + 1 << " ready (ms) " << (now() - cycleStart) * 1000 << endl;
            }
        }
        pad.deepIdle();
        pad.expireGraphics();
        if (pad.r.dc || pad.parked || pad.programs.vertex || pad.restingWall.surface || !pad.restingIcons.empty())
            throw E_FAIL;
        if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm)))
            report << "Long idle private commit (MiB) " << pm.PrivateUsage / 1048576. << endl;
        pad.test = true;
        DestroyWindow(win);
        return 0;
    }
    pad.lowMemory77 = CreateMemoryResourceNotification(LowMemoryResourceNotification);
    pad.deskOpt.load();
    pad.desktopCard.load();
    if(pad.deskOpt.enabled)pad.desktopStart();
    pad.startFiles();
    pad.updatePrefs.load();
    pad.updateToggle.set(float(pad.updatePrefs.enabled));
    pad.scanAsync(false);
    pad.idleSoon();
    SetTimer(win, 60, 180000, nullptr);
    if (args != L"--tray" && !pad.desk.hwnd)
        pad.show();
    else if (!pad.opt[Pad::Energy])
        pad.warm();
    pad.scheduleBar();
    SetTimer(win, 75, 60000, nullptr);
    SetTimer(win, 80, 4200, nullptr);
    if (upgraded) {
        release::signalReady();
        if (pad.visible)
            pad.notice(L"已更新至 " + release::label(release::current));
    }
    MSG msg = {};
    while (true) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                return int(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        pad.t = now();
        if (pad.visible && !pad.opening.to && !pad.opening.active(pad.t)) {
            pad.deskChanged();
            ShowWindow(win, SW_HIDE);
            pad.visible = false;
            if(pad.files60)pad.files60->foreground=false;
            pad.quick = false;
            pad.attached96 = false;
            pad.quickOffset = {};
            pad.closeChrome(true);
            pad.clearThumb();pad.cancelFiles();
            pad.releaseSearchView();
            pad.pollFiles();
            pad.r.trim();
            pad.idleSoon();
            pad.scheduleBar();
            pad.queueIcons();
        }
        pad.islandWork96();
        bool islandAnimating = pad.island && pad.island->pump(
            pad.visible, pad.reduced, pad.r.gpu ? pad.r.gpu.Get() : pad.parked.Get(),
            pad.r.gpu ? pad.r.software : pad.programs.software);
        // Present(1) 跟随显示器垂直同步；静止或收起时等待系统消息，不空转。
        if ((pad.visible || pad.desktopBar) && pad.wakeUntil > 0) {
            pad.draw();
            if (pad.t >= pad.wakeUntil)
                pad.wakeUntil = 0;
        } else if(islandAnimating) continue;
        else if (!pad.visible && !pad.desktopBar && pad.lowMemory77 &&
                   (pad.parked || pad.r.dc) && pad.opt[Pad::Energy] && !pad.pressureHandled77) {
            // Wake on memory pressure, without a background polling timer.
            if (MsgWaitForMultipleObjectsEx(1, &pad.lowMemory77, INFINITE, QS_ALLINPUT,
                                            MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0)
                pad.releasePressure77();
        } else
            WaitMessage();
    }
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmd, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto ole66=OleInitialize(nullptr);
    int result = 1;
    try {
        result = run(instance, cmd);
    } catch (HRESULT hr) {
        ofstream(home / L"error.log") << "HRESULT 0x" << hex << unsigned(hr) << endl;
    } catch (const exception &e) {
        ofstream(home / L"error.log") << e.what() << endl;
    }
    if (pad.lowMemory77)
        CloseHandle(pad.lowMemory77);
    pad.desktopClose();
    pad.iconPreview.Reset();
    pad.r = Renderer{};
    if(SUCCEEDED(ole66))OleUninitialize();
    return result;
}
