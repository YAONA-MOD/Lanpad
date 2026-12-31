{
    auto d = make_unique<Pad>();
    d->test = true;
    d->cat.apps = {{L"legacy", {L"Studio 2022", L"E:\\Suite\\Studio22.exe"}},
                   {L"current", {L"Studio 2026", L"E:\\Suite\\Studio26.exe"}},
                   {L"edit", {L"Edit", L"E:\\Edit\\app-1.0\\Edit.exe"}}};
    d->cat.root = {L"legacy", L"current", L"edit"};
    d->cat.rules[L"edit"] = library::Drive;
    d->applyFilters();
    expect(d->families.size() == 2 && d->stacked.empty(), "explicit opt-in for folding product versions");
    d->sources.preferred[L"studio"] = L"current";
    d->applyFilters();
    expect(d->stacked.contains(L"legacy") && !d->excluded(L"current"), "default version keeps a stable key");
    d->broken.insert(L"current");
    d->applyFilters();
    expect(!d->excluded(L"legacy"), "fallback if preferred version goes away");
    d->broken.insert(L"edit");
    vector<library::DriveScan::Candidate> apps = {{{L"Edit", L"E:\\Edit\\app-1.1\\Edit.exe"}, false}};
    d->appendDriveApps(apps);
    expect(d->cat.root.size() == 3 && d->cat.apps.at(L"edit").target.ends_with(L"1.1\\Edit.exe") &&
               !d->excluded(L"edit"),
           "in-place upgrade retains layout key");
    d->setHub(24);
    d->ui.targets = {L"edit", L"legacy"};
    d->managerAction(630);
    d->managerAction(631);
    expect(d->hidden.size() == 2 && d->librarySelection.empty(), "batch hide without deleting");
    d->librarySelection = {L"edit", L"legacy"};
    d->managerAction(632);
    expect(d->hidden.empty(), "batch restore");
    d->driveScan = make_unique<library::DriveScan>();
    d->toggleManagerPause();
    expect(d->driveScan->paused, "pause disk worker");
    d->toggleManagerPause();
    expect(!d->driveScan->paused, "resume disk worker");
    auto left = Pad::halfWork({-1281, 10, 0, 800}, false);
    auto right = Pad::halfWork({-1281, 10, 0, 800}, true);
    expect(left.right == right.left && left.left == -1281 && right.right == 0 && left.top == 10,
           "snap negative monitor and odd work area");
}
{
    u.reset();
    u.quick = true;
    u.opening.set(1);
    u.query = L"ab岚";
    u.positionText(1);
    u.insertText(L"中文");
    expect(u.query == L"a中文b岚" && u.insertion() == 3, "insert at caret");
    u.positionText(u.query.size());
    u.positionText(4, true);
    u.positionText(3, true);
    u.insertText(L"Z");
    expect(u.query == L"a中文Z", "repeated extend keeps end anchor");
    u.positionText(1);
    u.insertText({}, 1);
    expect(u.query == L"a文Z", "delete forward");
    u.query = L"🌟b";
    u.positionText(2);
    u.insertText({}, -1);
    expect(u.query == L"b", "delete a full surrogate pair");
    u.quick = false;
    u.reset();
    u.openSettings();
    u.hubAction(600);
    shot(L"library53.png");
    expect(u.hub == 24 && !u.ui.targets.empty(), "application manager page");
    u.editManager(L'测');
    u.hubAction(605);
    expect(u.managerText.empty(), "clear library search");
    u.setHub(3);
    u.hubAction(641);
    u.hubAction(660);
    u.hubAction(662);
    shot(L"widgets53.png");
    expect(u.hub == 26 && u.desktopCard.flags == 5 && !u.desktopCard.hwnd && !u.desktopCard.report.valid(),
           "offline card configuration");
    u.hubAction(660);
    u.hubAction(662);
    expect(DesktopCard::parse(R"({"current":{"temperature_2m":-3.6,"weather_code":71}})") == L"雪  -4°" &&
               DesktopCard::parse(R"({"current":{"temperature_2m":null,"weather_code":0}})").empty(),
           "weather units and unavailable values");
    auto baseline = u.finishData();
    u.setHub(1);
    u.hubAction(640);
    u.hubAction(652);
    u.setOption(Pad::Gloss, 120, false);
    shot(L"finish53.png");
    expect(u.hub == 27 && u.r.liquid.tint == 2 && abs(u.r.liquid.gloss - 1.2f) < .001f,
           "live glass uniforms");
    auto palette = u.finishData();
    u.hubAction(655);
    expect(u.readTheme({L"LanpadTheme/3", palette, u.layoutData()}) && u.finishData() == palette,
           "share optics and layout together");
    expect(!u.readTheme({L"LanpadTheme/3", palette + L"1", u.layoutData()}) && u.finishData() == palette,
           "reject invalid optics atomically");
    u.applyTheme(baseline);
    u.reset();
    Motion m;
    m.go(1, 0, .35f, 4);
    auto mid = m.state(.083);
    m.go(0, .083, .35f, 4);
    expect(m.state(.083) == mid && m.value(.50) == 0, "reversal preserves velocity and position");
    for (int hz : {60, 120, 165, 240}) {
        Motion f;
        f.go(1, 0, .35f, 4);
        float peak = 0;
        for (int i = 0; i < hz; i++)
            peak = max(peak, f.value(double(i) / hz));
        expect(peak > 1.04f && peak <= 1.08f, "bounded spring across simulated refresh rates");
    }
    vector<UINT32> pixels(tile::count, 0xff554433u);
    pixels[6] = 0xff223344u;
    auto bytes = tile::pack(pixels);
    auto temp = outDir / L"codec53.bgra";
    ofstream(temp, ios::binary).write((const char *)bytes.data(), bytes.size());
    vector<UINT32> decoded53(pixels.size());
    expect(!bytes.empty() && tile::load(temp, decoded53) && decoded53 == pixels, "lossless cache roundtrip");
    ofstream(temp, ios::binary).write("LANBGRA1xxx", 11);
    expect(!tile::load(temp, decoded53), "broken cache rejected");
    fs::remove(temp);
}
