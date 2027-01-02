{
    u.reset();
    u.opening.set(1);
    u.t += .5;
    auto originalCatalog = c;
    auto originalOptions = u.opt;
    u.history.clear();
    u.committed = {c.root, c.groups};
    auto nav = [&](int id) {
        auto b = u.ui.bounds(id);
        P p = {Chrome::midX(b), Chrome::midY(b)};
        if (u.ui.at(p) != id)
            throw runtime_error("invalid control bounds " + to_string(id));
        u.pointerMove(p);
        u.pointerDown(p);
        u.pointerUp(p);
        u.t += .48;
        u.draw();
    };
    u.openSettings();
    u.t += .6;
    u.draw();
    for (int j = 1; j < 10; j++) {
        nav(200 + j);
        expect(u.hub == j, "settings sidebar selection");
        if (j == 1) {
            nav(301);
            nav(303);
            nav(305);
            expect(u.r.liquid.pass > .59f && u.r.softness > 1 && u.r.liquid.bend > 1,
                   "live GPU glass values");
            shot(L"glass.png");
        }
        if (j == 2) {
            nav(307);
            nav(309);
            nav(312);
            expect(u.opt[Pad::TileScale] == 105 && u.r.radiusPC == 26 && !u.opt[Pad::Names],
                   "icon size, corners and label visibility");
        }
        if (j == 3) {
            nav(315);
            nav(28);
            auto g = u.grid(false);
            expect(g.capacity() == 40 && g.size > 0, "custom rows and columns");
            auto box = u.ui.bounds(400 + Pad::GapX);
            auto p = P{box.left + 8, Chrome::midY(box)};
            u.pointerDown(p);
            p.x = box.right - 8;
            u.pointerMove(p);
            u.pointerUp(p);
            expect(u.opt[Pad::GapX] == 110, "slider scrubbing");
            shot(L"layout.png");
        }
        if (j == 4) {
            nav(321);
            nav(323);
            nav(325);
            nav(327);
            shot(L"springs.png");
            expect(u.opt[Pad::Bounce] == 110 && u.opt[Pad::Damping] == 110 && u.effect(.3f) < .3f &&
                       u.opt[Pad::Zoom] == 8,
                   "spring tuning");
        }
        if (j == 5) {
            nav(330);
            expect(u.opt[Pad::Reverse], "reverse scrolling");
            // Restoring wake gestures on this tab must not reset unrelated layout preferences.
            nav(942);
            nav(950 + wake::BL);
            nav(971);
            expect(u.wakeOptions.values[wake::BL] == wake::Action::Launcher, "click through to bind corner");
            nav(226);
            nav(949);
            expect(!u.wakeOptions.corners() && u.opt[Pad::Reverse] && u.opt[Pad::GapX] == 110,
                   "reset wake gestures preserves layout and reverse scrolling");
            nav(204);
            nav(220);
            expect(u.opt == Pad::defaults(), "reset preferences");
        }
        if (j == 6) {
            nav(221);
            u.noticeEnd = 0;
            shot(L"organize.png");
            expect(c.root == originalCatalog.root && !u.proposed().empty(),
                   "classification preview leaves order intact");
            nav(226);
        }
        if (j == 7) {
            shot(L"bindings.png");
            expect(!u.validBinding(0, 'A') && u.validBinding(MOD_ALT, 'Q'), "hotkey validation");
        }
    }
    nav(90);
    u.closeChrome(true);
    u.prefs(false);
    u.r.theme = u.theme;
    u.r.wallpaper(u.style);
    u.reset();
    auto snap = u.results;
    auto key = snap.at(7);
    u.conceal(key, true);
    u.query = c.name(key);
    u.search();
    expect(find(u.results.begin(), u.results.end(), key) == u.results.end() && c.root == originalCatalog.root,
           "manual hide is reversible and excluded from search");
    u.reset();
    u.openSettings();
    u.setHub(11);
    u.t += .55;
    u.draw();
    nav(500);
    u.closeChrome(true);
    expect(u.results == snap && !u.hidden.contains(key), "restore hidden through settings");
    u.setOption(Pad::Dock, 1);
    u.pins = {snap[9], snap[10], snap[11]};
    u.recent = {snap[12], snap[13]};
    u.running = {snap[10], snap[14]};
    u.rebuildDock();
    auto g = u.grid(false);
    P target = {u.cx(), u.r.H - 64};
    u.pointerDown(g.pos(u.cx(), 7));
    u.t += .4;
    u.pointerMove(target);
    u.pointerUp(target);
    expect(u.pinned(key) && u.dockItems.size() == 7 && u.results == snap,
           "drag to dock, pins, recent and running union");
    u.t += 3;
    u.pointerMove(u.dockPos(1));
    shot(L"dock.png");
    expect(u.wave.at(snap[10]).value(u.t) > .9f || u.reduced, "dock magnification");
    u.pointerDown(u.dockPos(3));
    u.pointerMove({20, 20});
    u.pointerUp({20, 20});
    expect(!u.pinned(key) && !u.dockDragging, "drag out of dock");
    u.opt = originalOptions;
    u.pins.clear();
    u.recent.clear();
    u.running.clear();
    u.reset();
    u.categorize();
    set<wstring> used;
    for (auto &item : c.root) {
        if (c.groups.contains(item))
            for (auto &app : c.groups[item].items)
                used.insert(app);
        else
            used.insert(item);
    }
    expect(used.size() == c.apps.size() && c.groups.size() >= originalCatalog.groups.size(),
           "classification preserves app membership");
    u.undo();
    expect(c.root == originalCatalog.root && c.groups.size() == originalCatalog.groups.size(),
           "undo classification");
    auto where = outDir / L"v3-roundtrip" / L"layout-export.tsv";
    expect(c.save(where.wstring()), "layout export");
    swap(c.root[6], c.root[7]);
    expect(u.restoreLayout(where) && c.root == originalCatalog.root, "validated import");
    atomicWrite(where, L"A\tinvalid\nA\tinvalid\n");
    expect(!u.restoreLayout(where) && c.root == originalCatalog.root,
           "reject corrupt import without changing live layout");
    u.reset();
    u.context(7);
    u.runCommand(61);
    u.type(L'图');
    u.type(L'层');
    u.runCommand(91);
    u.noticeEnd = 0;
    u.quick = true;
    u.query = L"图层";
    u.search();
    expect(!u.results.empty() && u.results.front() == key, "app alias editor and ranking");
    u.query = L"#设计";
    u.search();
    shot(L"spotlight.png");
    expect(!u.results.empty() && all_of(u.results.begin(), u.results.end(),
                                        [&](auto &k) { return library::category(c.name(k)) == L"创意设计"; }),
           "category prefix");
    u.query = L">蓝牙";
    u.search();
    expect(!u.results.empty() && u.index.extra.at(u.results[0]).path == L"ms-settings:bluetooth",
           "system prefix");
    u.localFiles = {{L"C:\\Example\\项目.c4d", false}};
    u.index.recentFiles = {L"C:\\Example\\项目.blend"};
    u.query = L"@项目";
    u.search();
    expect(u.results.size() == 2 && u.index.extra.at(u.results[0]).kind == L"最近打开",
           "project and recent file prefix");
    u.query.clear();
    u.search();
    expect(u.results.size() == 1 && u.hit(u.grid(false).pos(u.cx(), 0)) == 0,
           "empty spotlight recent file selection");
    u.query = L"微xin";
    u.search();
    expect(!u.results.empty() && u.results[0] == L"微信", "mixed Chinese and pinyin");
    u.query = L"bl";
    u.search();
    expect(!u.results.empty() && u.results[0].find(L"blender") != wstring::npos, "Blender short alias");
    u.quickAction('D', 0);
    expect(u.pinned(u.results.front()), "favorite result action");
    auto fixture = outDir / L"v3-roundtrip" / L"project";
    fs::create_directories(fixture / L"sub");
    fs::create_directories(fixture / L"node_modules");
    atomicWrite(fixture / L"sub" / L"fixture.blend", L"fixture");
    atomicWrite(fixture / L"node_modules" / L"ignore.blend", L"fixture");
    atomicWrite(fixture / L"sub" / L"ignore.exe", L"fixture");
    library::Result fileCheck;
    library::projectFiles(fileCheck, fixture);
    expect(fileCheck.files.size() == 2 && any_of(fileCheck.files.begin(), fileCheck.files.end(),
                                                 [](auto &f) { return f.first.ends_with(L"fixture.blend"); }),
           "project indexing skips dependencies and programs");
    u.quick = false;
    u.index.aliases.clear();
    u.index.recentFiles.clear();
    u.localFiles.clear();
    u.pins.clear();
    u.reset();
}
