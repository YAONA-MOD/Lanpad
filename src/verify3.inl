{
    u.prefs(false);
    u.reset();
    u.opening.set(1);
    auto enhanced = glass::edge2x::upscale(mock);
    expect(enhanced.extent() >= 94 && enhanced.extent() <= 100, "local edge 2x");
    u.editIcon(u.results[7], mock);
    u.runCommand(89);
    u.runCommand(81);
    u.runCommand(25);
    expect(u.ui.editingIcon() && u.recipe.ai && u.recipe.zoom == 105 && u.recipe.color == 5 && u.iconPreview,
           "live editor changes");
    u.runCommand(88);
    expect(!u.recipe.ai && u.recipe.zoom == 100, "reset editor");
    u.closeChrome(true);
    u.editCurrent(L"bailongma");
    expect(u.ui.editingIcon() && u.iconPreview, "native icon editor");
    shot(L"editor.png");
    u.closeChrome(true);
    for (int modeID : {53, 54, 55}) {
        u.openSettings();
        u.runCommand(modeID);
        u.closeChrome(true);
        shot(modeID == 53 ? L"classic.png" : modeID == 54 ? L"clear.png" : L"tint.png");
        expect(u.iconMode == modeID - 50, "icon finish mode");
    }
    u.prefs(false);
    u.reset();
    u.opening.set(1);
    auto g3 = u.grid(false);
    u.pointerDown(g3.pos(u.cx(), 6));
    u.t += .35;
    u.pointerMove(g3.pos(u.cx(), 7));
    u.t += .6;
    u.draw();
    u.r.png(outDir / L"merge.png");
    expect(u.mergeLevel() > .99f, "drag hold merge preview");
    u.cancelPointer();
    expect(u.reduced || u.shifts[u.results[6]].x.active(u.t), "cancelled drag springs home");
    Motion spring;
    spring.go(1, 0, .34f, 4);
    auto state = spring.state(.10);
    spring.go(0, .10, .34f, 4);
    expect(abs(spring.from - state.first) < .0001f && abs(spring.v0 - state.second) < .0001f &&
               spring.value(.50) == 0,
           "spring reversal preserves velocity");
    u.reset();
    MONITORINFOEXW synthetic = {};
    wcscpy_s(synthetic.szDevice, L"DISPLAY2");
    expect(u.screenId(synthetic) == L"screen-DISPLAY2-", "independent secondary profile");
    synthetic.dwFlags = MONITORINFOF_PRIMARY;
    expect(u.screenId(synthetic).empty(), "retain primary preferences");
    auto actual = dataDir;
    dataDir = outDir / L"v3-roundtrip";
    fs::create_directories(dataDir);
    fs::copy_file(outDir / L"home.png", dataDir / L"Bailongma.png", fs::copy_options::overwrite_existing);
    expect(u.importSet(dataDir) == 1, "named icon set import");
    c.save(L"order.previous.tsv");
    atomicWrite(dataDir / L"order.tsv", L"bad");
    Catalog restored;
    restored.apps = c.apps;
    restored.load();
    expect(restored.root == c.root && restored.groups.size() == c.groups.size(),
           "damaged layout backup recovery");
    dataDir = actual;
}
