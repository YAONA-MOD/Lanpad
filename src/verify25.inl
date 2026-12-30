{
    auto saved = c;
    u.history.clear();
    u.committed = {c.root, c.groups};
    u.reset();
    u.opening.set(1);
    auto checkScan = library::inspect(c);
    for (auto &[k, a] : checkScan.fresh)
        log << "candidate " << utf8(a.name) << endl;
    log << "scan preview: " << checkScan.fresh.size() << " new, " << checkScan.broken.size() << " missing, "
        << checkScan.repairs.size() << " repairable" << endl;
    expect(int(checkScan.broken.size()) == unavailable, "scan detects missing local entries");
    expect(library::ignore(L"uninstall tool") && library::ignore(L"帮助文档") && !library::ignore(L"微信"),
           "filter ancillary shortcuts");
    expect(glass::product(L"Adobe After Effects 2022") == glass::product(L"Adobe After Effects 2025") &&
               glass::product(L"Adobe After Effects 2025") != glass::product(L"Adobe Premiere Pro 2025"),
           "match artwork by product, excluding version only");
    IconPixels matte;
    matte.w = matte.h = 100;
    matte.pixels.assign(10000, 0xffffffff);
    for (int i = 20; i < 80; i++)
        for (int j = 20; j < 80; j++)
            matte.pixels[100 * i + j] = 0xff107cf2;
    matte.pixels[5050] = 0xffffffff;
    matte.measure();
    trimMatte(matte);
    expect(matte.extent() == 60 && matte.pixels[5050] == 0xffffffff, "edge-connected matte only");
    auto beforeDir = dataDir;
    dataDir = outDir / L"roundtrip";
    fs::create_directories(dataDir);
    App sample{L"example", L"app.exe"};
    expect(u.r.importIcon(sample, (outDir / L"native.png").c_str()) && u.r.loadIcon(sample),
           "custom icon decoding and local cache");
    dataDir = beforeDir;
    expect(u.broken == checkScan.broken, "hidden before first frame");
    size_t shown = 0;
    for (auto &key : u.results)
        if (!c.groups.contains(key))
            ++shown;
    for (auto &[k, entries] : u.folderView)
        shown += entries.size();
    log << "visible apps " << shown << " hidden " << u.broken.size() << endl;
    expect(shown + u.broken.size() == c.apps.size(), "hidden apps excluded from grid and previews");
    bool clean = true;
    for (auto &key : u.broken) {
        auto hits = u.index.run(c.name(key), c, u.broken, {});
        clean = clean && find(hits.begin(), hits.end(), key) == hits.end() &&
                find(u.results.begin(), u.results.end(), key) == u.results.end();
        for (auto &[k, entries] : u.folderView)
            clean = clean && find(entries.begin(), entries.end(), key) == entries.end();
    }
    expect(clean, "hidden apps absent from search, root, folders and menus");
    auto snapshot = u.results;
    auto populated =
        find_if(u.folderView.begin(), u.folderView.end(), [](auto &entry) { return !entry.second.empty(); });
    expect(populated != u.folderView.end(), "folder fixture populated");
    auto firstFolder = populated->first;
    auto contents = u.folderView.at(firstFolder);
    auto hidden = u.broken;
    u.broken.insert(snapshot[6]);
    u.broken.insert(contents.front());
    u.refreshVisible();
    expect(u.results[6] == snapshot[7] && u.folderView.at(firstFolder).size() + 1 == contents.size(),
           "rescan compacts rows");
    u.broken = hidden;
    u.refreshVisible();
    expect(u.results == snapshot && u.folderView.at(firstFolder) == contents && c.root == saved.root,
           "recovery restores original positions");
    Keys testOrder = {L"hidden", L"a", L"missing", L"b"};
    reorderVisible(testOrder, {L"b", L"a"}, {L"hidden", L"missing"});
    expect(testOrder == Keys{L"hidden", L"b", L"missing", L"a"}, "reorder preserves hidden slots");
    u.reset();
    u.localFiles = {{L"C:\\Docs\\项目报告.pdf", false}, {L"C:\\Docs\\资料", true}};
    auto lookupQuery = [&](wstring q) {
        u.query = q;
        u.search();
        u.t += .35;
        u.draw();
        return u.results.empty() ? wstring() : u.results[0];
    };
    expect(lookupQuery(L"wx") == L"微信" && lookupQuery(L"weixin") == L"微信",
           "pinyin initials and full spelling");
    expect(none_of(u.results.begin(), u.results.end(),
                   [&](auto &k) { return c.apps.contains(k) && c.name(k).starts_with(L"外星"); }),
           "suppress low-confidence typos when exact match exists");
    shot(L"pinyin.png");
    expect(lookupQuery(L"ps").find(L"photoshop") != wstring::npos, "Photoshop alias");
    expect(lookupQuery(L"photosohp").find(L"photoshop") != wstring::npos, "typo matching");
    lookupQuery(L"失效");
    expect(none_of(u.results.begin(), u.results.end(), [&](auto &k) { return u.broken.contains(k); }),
           "no shortcut to reveal hidden apps");
    auto key = lookupQuery(L"蓝牙");
    expect(u.index.extra.contains(key) && u.index.extra.at(key).path == L"ms-settings:bluetooth",
           "system settings result");
    key = lookupQuery(L"项目报告");
    expect(u.index.extra.contains(key) && u.index.extra.at(key).kind == L"本地文件", "local document result");
    key = lookupQuery(L"资料");
    expect(u.index.extra.contains(key) && u.index.extra.at(key).kind == L"文件夹", "local directory result");
    key = lookupQuery(L"(17+8)*4");
    expect(u.index.extra.contains(key) && u.index.extra.at(key).title == L"100", "arithmetic precedence");
    expect(lookup::Calculator{L"1/0"}.solve().empty() && lookup::Calculator{L"3+()"}.solve().empty(),
           "reject invalid calculations");
    key = lookupQuery(L"27 英寸转厘米");
    expect(u.index.extra.contains(key) && u.index.extra.at(key).title == L"68.58 厘米", "unit conversion");
    shot(L"convert.png");
    lookupQuery(L"adobe");
    u.key(VK_DOWN);
    expect(u.selected == 1 && u.hit(u.grid(false).pos(u.cx(), 1)) == 1, "spotlight row hit / navigation");
    u.reset();
    u.t += .4;
    auto g = u.grid(false);
    P p = g.pos(u.cx(), 6), q = g.pos(u.cx(), 7);
    u.pointerDown(p);
    u.t += .35;
    u.pointerMove(q);
    u.t += .55;
    u.pointerUp(q);
    expect(c.groups.size() == saved.groups.size() + 1 && u.ui.kind == Pop::Name, "dwell to group");
    u.closeChrome(true);
    u.undo();
    expect(c.root == saved.root && c.groups.size() == saved.groups.size(), "layout undo");
    u.reset();
    u.pointerDown(p);
    u.t += .35;
    u.pointerMove({u.r.W - 5, p.y});
    u.edgePage();
    u.t += .55;
    expect(u.current(false) == 1 && u.moving, "drag across pages");
    u.pointerMove(q);
    u.pointerUp(q);
    expect(u.results[g.capacity() + 7] == snapshot[6], "cross-page reorder");
    u.undo();
    u.marks = {u.results[6], u.results[7]};
    u.collect(Keys(u.marks.begin(), u.marks.end()), L"测试");
    expect(c.groups.at(u.ui.key).items.size() == 2, "multiple selection into folder");
    u.closeChrome(true);
    u.undo();
    u.reset();
    u.openSettings();
    u.runCommand(72);
    shot(L"theme.png");
    expect(u.theme == 2 && u.r.theme == 2, "personalized theme");
    u.runCommand(70);
    u.closeChrome(true);
    u.prefs(false);
    u.r.theme = u.theme;
    u.r.wallpaper(u.style);
    auto savedOutput = u.output;
    u.output = L"not connected";
    expect(u.monitorIndex() == 0 && u.chooseScreen({0, 0}) != nullptr, "missing monitor fallback");
    u.cycleScreen();
    expect(u.monitorIndex() == 1, "pin display");
    u.output = savedOutput;
    u.r.trim();
    u.reset();
    u.draw();
    expect(!u.r.uiFrame && !u.r.liquid.spot.art, "release transient textures after hide");
    c = saved;

    u.localFiles.clear();
    lookup::Index ranking;
    Catalog pairing;
    pairing.apps[L"a"] = {L"Tool alpha", L"a"};
    pairing.apps[L"b"] = {L"Tool beta", L"b"};
    ranking.usage[L"b"] = 8;
    expect(ranking.run(L"tool", pairing, {}, {}).front() == L"b", "usage ordering for equivalent matches");
    auto options = u.screens;
    MONITORINFOEXW left = {};
    left.cbSize = sizeof(left);
    left.rcMonitor = {-1920, 0, 0, 1080};
    wcscpy_s(left.szDevice, L"virtual");
    u.screens.push_back(left);
    u.output = L"virtual";
    expect(u.monitorIndex() == int(options.size() + 1), "multiple display enumeration incl negative origin");
    u.output = savedOutput;
    u.screens = options;
    u.reset();
}
