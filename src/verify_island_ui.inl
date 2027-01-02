#include "verify_island_insets.h"
// The desktop settings and attached search use the launcher's renderer. Exercise
// both with a local, synthetic catalogue, independent of any personal layout.
int verifyIslandUI() {
    auto dir = home.parent_path() / L"checks";
    fs::create_directories(dir);
    ofstream report(dir / L"island-ui.txt");
    auto expect = [&](bool ok, const char *label) {
        report << (ok ? "PASS " : "FAIL ") << label << endl;
        if (!ok)
            throw E_FAIL;
    };
    auto &u = pad;
    u.test = true;
    dataDir = dir / L"island-fixture";
    u.t = 1;
    u.prefs(false);
    u.reset();
    u.setupLight({800, 170});
    u.opening.set(1);
    u.r.init(nullptr, 1280, 800);
    u.r.wallpaper(u.style);
    auto shot = [&](const wchar_t *name) {
        u.t += .8;
        u.draw();
        u.r.png(dir / name);
    };
    u.openSettings();
    u.hubAction(803);
    shot(L"island-settings.png");
    u.hubAction(809);
    shot(L"island-music.png");
    expect(u.hub == 39 && !u.musicOptions.online && u.musicOptions.bridge && u.musicOptions.web,
           "music defaults");
    for (int id = 900; id <= 910; ++id)
        u.hubAction(id);
    expect(u.musicOptions.preferred == playing::QQ && !u.musicOptions.web && u.musicOptions.online &&
               u.musicOptions.offset == 200,
           "music controls");
    u.musicOptions = {};
    u.chromeKey(VK_ESCAPE);
    expect(u.hub == 33, "music settings back to island");
    u.hubAction(807);
    shot(L"island-options.png");
    auto defaults = u.islandOptions.on;
    expect(u.hub == 37 && !u.islandOptions[notch::Options::ShowTitle] &&
               !u.islandOptions[notch::Options::WeChat] && !u.islandOptions[notch::Options::Notifications] &&
               !u.islandOptions[notch::Options::Bluetooth],
           "privacy by default");
    u.hubAction(911);
    expect(u.hub == 37 && u.islandOptions.on == defaults && !u.islandOn90, "AirPods setup keeps opt-ins independent");
    u.noticePending = true;
    u.noticeRequest = 11;
    u.finishPermission(10, LPARAM(notices::Access::Allowed));
    expect(u.noticePending && u.islandOptions.on == defaults, "ignore stale notification consent");
    u.finishPermission(11, LPARAM(notices::Access::Denied));
    expect(!u.noticePending && u.islandOptions.on == defaults, "denied notification access leaves switch off");
    for (int i = 0; i < notch::Options::Count; ++i) {
        u.hubAction(870 + i);
        expect(u.islandOptions.on[i] != defaults[i] && !u.islandOn90, "channel independent of main switch");
        u.hubAction(870 + i);
    }
    u.chromeKey(VK_ESCAPE);
    expect(u.hub == 33 && u.islandOptions.on == defaults, "restore switches and return to island settings");
    u.closeChrome(true);
    u.reset();
    // Check the production write and restart path against dedicated test data.
    if (u.island || u.win || dataDir != dir / L"island-fixture")
        throw E_FAIL;
    fs::create_directories(dataDir);
    auto center = lines(dataDir / L"center.tsv"), agenda = lines(dataDir / L"agenda.tsv");
    auto layout = lines(dataDir / L"layout.conf");
    u.test = false;
    u.changeMusic(900);
    u.changeMusic(908);
    u.musicOptions = {};
    u.loadIslandOptions();
    expect(u.musicOptions.preferred == playing::QQ && u.musicOptions.offset == -200 && !u.musicOptions.online,
           "music preferences persist");
    u.musicOptions = {};
    u.changeMusic(909);
    u.switchIslandOption(notch::Options::WeChat);
    u.test = true;
    u.islandOptions = {};
    u.loadIslandOptions();
    expect(u.islandOptions[notch::Options::WeChat] && !u.islandOptions[notch::Options::ShowTitle] &&
               !u.islandOn90, "WeChat opt-in persists independently of title and master switches");
    u.test = false;
    u.switchIslandOption(notch::Options::WeChat);
    u.test = true;
    u.islandOptions.on.fill(true);
    u.loadIslandOptions();
    expect(u.islandOptions.on == defaults && center == lines(dataDir / L"center.tsv") &&
               agenda == lines(dataDir / L"agenda.tsv") && layout == lines(dataDir / L"layout.conf"),
           "opting back out roundtrips without touching settings, calendar or layout");
    for (auto term : {L"上岛内容", L"微信消息提醒", L"系统通知", L"蓝牙电量", L"AirPods", L"降噪", L"微信",
                      L"蓝牙", L"系统", L"通知"}) {
        u.query = term;
        Keys keys;
        u.add90(keys);
        auto setting = wstring(1, 31) + L"action90807";
        bool found = find(keys.begin(), keys.end(), setting) != keys.end();
        bool systemQuery = u.query == L"微信" || u.query == L"蓝牙" || u.query == L"系统" || u.query == L"通知";
        expect(found != systemQuery, "find island settings without displacing apps or system settings");
    }
    u.query.clear();
    u.quick = u.attached96 = true;
    u.quickOffset = {0, Pad::quickTop};
    u.opening.set(1);
    u.filter.set(1);
    u.focus.set(1);
    u.results = {L"test-a", L"test-b", L"test-c"};
    u.index.extra[L"test-a"] = {L"系统设置", L"系统设置", L"", 0xe713};
    u.index.extra[L"test-b"] = {L"文件中转站", L"效率中心", L"", 0xe8b7};
    u.index.extra[L"test-c"] = {L"专注计时", L"效率中心", L"", 0xe916};
    u.selected = 0;
    u.quickHeight.set(u.spotBox().bottom);
    auto box = u.outerSpot();
    auto field = u.attachedField();
    auto key = u.escapeKey();
    auto input = u.quickInput();
    auto cap = u.searchShape96(box, 1);
    expect(cap.contains({Pad::quickCanvas / 2, 0}) && !cap.contains({1, 1}) && cap.half == 368,
           "search mask and screen edge");
    expect(field.left - box.left == notch::Layout::inset && box.right - field.right == notch::Layout::inset &&
               field.top - Pad::quickTop == notch::Layout::inset && key.top - field.top == field.bottom - key.bottom &&
               key.top - field.top == field.right - key.right && input.right < key.left,
           "even search insets and key alignment");
    auto original = u.startShape96;
    u.startShape96 = {247, 191, notch::Layout::playerHeight, notch::Layout::corner, 1};
    auto first = u.searchShape96(box, 0);
    expect(first.radius == notch::Layout::corner && first.half == 191 &&
               first.height == notch::Layout::playerHeight,
           "search inherits full outline of originating panel");
    u.startShape96 = original;
    shot(L"island-search-empty.png");
    u.query = L"设置";
    u.positionText(u.query.size());
    u.results.resize(1);
    u.quickHeight.set(u.spotBox().bottom);
    u.reduced = false;
    u.opening.set(0);
    u.reveal(true);
    u.t += u.effect(.094f);
    u.draw();
    expect(u.r.soft.texture && !u.r.soft.drawing, "local search transition");
    u.r.png(dir / L"island-search-transition.png");
    shot(L"island-search.png");
    expect(!u.r.soft.texture, "search sharp at rest");
    u.notice(L"已固定搜索");
    shot(L"island-search-notice.png");
    auto note = u.quickNotice(u.spotBox());
    auto single = u.outerSpot();
    single.top = Pad::quickTop;
    expect(u.quickFeedback() && note.left == field.left && note.right == field.right &&
               note.bottom == single.bottom - notch::Layout::inset &&
               note.bottom - note.top == notch::Layout::bandHeight &&
               note.top >= u.spotBox().top + 88 + 35 + notch::Layout::gap,
           "quick feedback shares all four insets and clears the last result");
    saveInsetGuide(u.r, dir / L"island-search-insets.png", single,
                   RectF(field.left, field.top, field.right, note.bottom), u.quickOffset);
    u.noticeEnd = 0;
    u.query = wstring(64, L'长');
    u.positionText(u.query.size());
    auto line = u.searchLine(input.left, input.right, 24);
    expect(line.caret >= input.left && line.caret <= input.right, "long text stays out of pin and ESC controls");
    u.reduced = true;
    shot(L"island-search-long.png");
    expect(!u.r.soft.texture, "reduced motion keeps search sharp");
    auto sample = async(launch::async, preview::clipboardImage,
                        (home.parent_path() / L"src" / L"setup.jpg").wstring()).get();
    expect(!sample.pixels.empty(), "local image fixture");
    u.query = L"@图片";
    u.positionText(u.query.size());
    u.layout66 = 1;
    u.resultGroup = 5;
    u.tabGlass.set(5);
    u.galleryMode = true;
    u.results.clear();
    for (int i = 0; i < 8; ++i) {
        auto id = L"test-image-" + to_wstring(i);
        auto name = L"晨雾 " + to_wstring(i + 1) + L".jpg";
        auto path = L"C:\\示例图片\\" + name;
        u.index.extra[id] = {name, L"图片", path, 0xeb9f};
        u.results.push_back(id);
    }
    u.selected = 0;
    u.t += .2;
    u.syncPreview();
    u.mediaData.content.images.push_back(sample);
    u.artShow.set(1);
    u.sideOpen.set(1);
    u.quickHeight.set(u.spotBox().bottom);
    auto art = u.r.bitmap(sample.w, sample.h, sample.pixels.data());
    for (auto &id : u.results)
        u.minis[u.index.extra[id].path] = art;
    shot(L"island-search-gallery.png");
    auto outer = u.outerSpot(), preview = u.mediaBox(), surface = u.previewSurface(preview);
    auto gallery = u.searchShape96(outer, 1);
    expect(u.sidePanel() && gallery.half == 560 && gallery.height == u.spotBox().bottom - Pad::quickTop &&
               u.attachedField().left == u.tileBox(0).left && u.tileBox(3).right == u.attachedField().right &&
               u.attachedField().top == surface.top && surface.right == outer.right - notch::Layout::inset &&
               surface.bottom == outer.bottom - notch::Layout::inset &&
               surface.left == preview.left + notch::Layout::inset,
           "dual-column header, tiles and preview have identical outside insets");
    outer.top = Pad::quickTop;
    saveInsetGuide(u.r, dir / L"island-gallery-insets.png", outer,
                   RectF(u.attachedField().left, u.attachedField().top, surface.right, surface.bottom),
                   u.quickOffset);
    auto firstButton = u.previewButton(preview, 0), lastButton = u.previewButton(preview, 2);
    expect(firstButton.left - surface.left == surface.right - lastButton.right &&
               surface.bottom - lastButton.bottom == firstButton.left - surface.left &&
               u.previewButtonHit(preview, {firstButton.right + 3, firstButton.top + 19}) == -1 &&
               u.previewButtonHit(preview, {lastButton.left + 22, lastButton.top + 19}) == 2,
           "file preview actions are equally inset with a non-clickable gap");
    auto grip = u.resizeGrip(outer);
    auto mid = P{notch::Layout::midX(grip), notch::Layout::rowY(grip)};
    expect(grip.left > lastButton.right && grip.top > lastButton.bottom &&
               notch::Layout::contains(outer, mid, notch::Layout::corner) &&
               !notch::Layout::contains(surface, mid, notch::Layout::bandRadius),
           "resize grip sits between the corner arcs and cannot intercept Open");
    u.layout66 = 2;
    shot(L"island-search-masonry.png");
    expect(u.tileBox(0).left == u.attachedField().left && u.tileBox(7).right == u.attachedField().right &&
               u.tileBox(4).bottom == u.tileBox(7).bottom, "masonry tiles preserve both edges and baseline");
    u.results.resize(1);
    u.sideOpen.set(0);
    u.quickHeight.set(u.spotBox().bottom);
    shot(L"island-search-one.png");
    expect(u.solo60() && u.mediaBox().left == u.attachedField().left &&
               u.mediaBox().right == u.attachedField().right, "single preview aligns with search field");
    u.attached96 = false;
    u.results.resize(2, L"test-image-1");
    u.sideOpen.set(1);
    u.quickHeight.set(u.spotBox().bottom);
    auto detached = u.outerSpot();
    expect(u.resizeGrip(detached).bottom == detached.bottom && u.resizeGrip(detached).right == detached.right &&
               u.quickNotice(u.spotBox()).bottom == detached.bottom - 4,
           "detached quick search keeps its original feedback and resize grip");
    expect(u.tileBox(0).left - u.spotBox().left == 26 &&
               u.previewSurface(u.mediaBox()).top - u.mediaBox().top == 10,
           "detached gallery retains original spacing");
    return 0;
}
