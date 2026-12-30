{
    auto opts = u.opt;
    auto appearance = u.themeData();
    auto logo = u.r.brandImage();
    expect(logo && logo->GetPixelSize().width == 256 && logo->GetPixelSize().height == 256 &&
               logo == u.r.brandImage(), "embedded HD brand image cached on the device");
    for (int px : {16, 20, 24, 32, 48, 64, 128, 256}) {
        auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                                  IMAGE_ICON, px, px, LR_DEFAULTCOLOR));
        ICONINFO info = {};
        BITMAP image = {};
        bool valid = icon && GetIconInfo(icon, &info) &&
                     GetObjectW(info.hbmColor, sizeof(image), &image) && image.bmWidth == px &&
                     image.bmHeight == px && image.bmBitsPixel == 32;
        if (info.hbmColor)
            DeleteObject(info.hbmColor);
        if (info.hbmMask)
            DeleteObject(info.hbmMask);
        if (icon)
            DestroyIcon(icon);
        expect(valid, "native application and tray icon sizes");
    }
    u.reset();
    u.t += 1;
    u.opening.set(1);
    auto app = u.results[7];
    auto p = u.grid(false).pos(u.cx(), 7);
    u.pointerDown(p);
    u.t += .52;
    u.holdItem();
    u.pointerUp(p);
    expect(u.arranging && !u.captured && u.jiggle.to == 1, "long press enters edit mode without launch");
    u.key(VK_ESCAPE);
    expect(!u.arranging && !u.jiggle.to, "cancel edit mode");
    u.pins = {app, u.results[8], u.results[9], u.results[10], u.results[11]};
    u.opt[Pad::Dock] = 1;
    u.rebuildDock();
    u.t += 1;
    for (int side : {0, 1, 2}) {
        u.opt[Pad::Side] = side;
        auto center = u.dockPos(2);
        u.pointerMove(center);
        u.t += 1;
        u.draw();
        expect(u.dockAt(u.dockPos(2)) == 2 && inside(u.dockBox(), u.dockPos(0)),
               "dock orientation and magnification");
        if (side == 1)
            shot(L"side43.png");
        if (side == 0)
            shot(L"wave43.png");
    }
    u.moveBar({20, 50});
    expect(u.opt[Pad::Side] == 1 && u.opt[Pad::BarPosition] == 0, "left drag");
    u.moveBar({u.r.W - 40, u.r.H - 10});
    expect(u.opt[Pad::Side] == 2 && u.opt[Pad::BarPosition] == 2, "right drag");
    u.moveBar({u.cx(), u.r.H - 22});
    expect(u.opt[Pad::Side] == 0 && u.opt[Pad::BarPosition] == 1, "bottom drag");
    u.windows[app] = {{nullptr, 0}, {nullptr, 0}};
    u.beginPeek(app);
    expect(u.peekKey == app && u.peekHit({Chrome::midX(u.peekBox()), Chrome::midY(u.peekBox())}) == 2,
           "window preview anchored to dock item");
    u.peekAction(1);
    expect(u.peekIndex == 1, "cycle windows");
    u.peekAction(1);
    expect(u.peekIndex == 0, "cycle wraps");
    u.dismissPeek();
    u.windows.clear();
    u.openSettings();
    u.setHub(14);
    shot(L"themes43.png");
    for (auto &data : Pad::presets)
        expect(u.readTheme({L"LanpadTheme/1", data}) && u.themeData() == data, "theme export import values");
    expect(!u.readTheme({L"LanpadTheme/1", L"5\t1\t0\t1\t55\t100\t110\t24\t110"}), "reject invalid theme");
    u.setOption(Pad::Schedule, 1);
    u.setOption(Pad::LinkDesktop, 1);
    expect(!u.opt[Pad::Schedule], "lighting policies mutually exclusive");
    u.setOption(Pad::AutoPalette, 1);
    expect(u.accent() == u.r.autoTint, "wallpaper color sampling");
    auto personalLayout = u.layoutData();
    auto personalTheme = u.themeData();
    u.applyTheme(appearance);
    expect(u.readTheme({L"LanpadTheme/2", personalTheme, personalLayout}) &&
               u.layoutData() == personalLayout && u.themeData() == personalTheme && u.opt[Pad::LinkDesktop],
           "full profile includes animation layout and desktop policy");
    expect(!u.readTheme({L"LanpadTheme/2", appearance, L"99" + personalLayout}) &&
               u.themeData() == personalTheme,
           "profile validation before applying changes");
    u.applyTheme(appearance);
    u.setHub(18);
    u.setOption(Pad::LocalAI, 1);
    expect(glass::automaticAI, "automatic local 2x enabled");
    u.setOption(Pad::LocalAI, 0);
    expect(!glass::automaticAI, "original icon recovery");
    auto temp = outDir / L"v43-unit";
    fs::create_directories(temp / L"pack");
    auto oldDir = dataDir;
    auto source = outDir / L"themes43.png";
    fs::copy_file(source, temp / L"pack" / (c.name(app) + L".png"), fs::copy_options::overwrite_existing);
    dataDir = temp;
    expect(u.addPack(temp / L"pack") >= 1 && !u.packPreview.empty(), "non destructive icon pack preview");
    u.selectPack(1);
    expect(glass::currentSet == 1 && Renderer::decode(c.apps.at(app), 0).size() == 65536, "pack enabled");
    u.selectPack(0);
    expect(glass::currentSet == 0 && !fs::exists(glass::custom(c.apps.at(app))),
           "restore without overwriting personal icon");
    dataDir = oldDir;
    u.setHub(16);
    shot(L"bar43.png");
    u.setHub(17);
    shot(L"search43.png");
    u.closeChrome(true);
    u.reset();
    u.context(7);
    u.runCommand(64);
    expect(u.hub == 19 && u.candidateApp == app, "create workflow from context menu");
    u.hubAction(523);
    u.hubAction(523);
    expect(u.flows[0].size() == 1, "workflow deduplication");
    atomicWrite(temp / L"scene.blend", L"fixture");
    atomicWrite(temp / L"studio.md", L"工作样例 4317");
    u.addFlow(L"P" + (temp / L"scene.blend").wstring());
    expect(u.flowTargets(0).size() == 2, "workflow resolves local app and project");
    expect(!u.localProject((temp / L"studio.md").wstring()), "reject non-project files");
    u.hidden.insert(app);
    expect(u.flowTargets(0).size() == 1, "omit hidden workflow app");
    u.hidden.erase(app);
    shot(L"flow43.png");
    u.closeChrome(true);
    library::Result doc;
    library::projectFiles(doc, temp);
    expect(doc.textFiles.empty(), "no content indexing by default");
    library::projectFiles(doc, temp, true);
    expect(!doc.textFiles.empty(), "opt-in project text");
    u.index.textFiles = doc.textFiles;
    u.localFiles = {{(temp / L"studio.md").wstring(), false},
                    {(temp / L"scene.blend").wstring(), false},
                    {L"C:\\a.psd", false},
                    {L"C:\\a.png", false},
                    {L"C:\\a.mp4", false}};
    SYSTEMTIME local = {};
    GetLocalTime(&local);
    u.index.modified[u.localFiles[1].first] = library::today() - (local.wDayOfWeek + 6) % 7 - 3;
    u.quick = true;
    auto search43 = [&](wstring term) {
        u.query = term;
        u.search();
        return u.results.size();
    };
    for (auto query43 :
         {L"上周的动画工程", L"最近的设计文件", L"@图片", L"@视频", L"@正文 工作样例", L">工作流1", L">截图"})
        expect(search43(query43) == 1, utf8(query43).c_str());
    for (auto term : {L"ps", L"ae", L"pr", L"bl"})
        expect(search43(term) > 0 && c.apps.contains(u.results.front()), "creative app shortcut");
    search43(L"@图片");
    u.key(VK_F3);
    expect(!u.photoPath.empty(), "large preview");
    u.key(VK_ESCAPE);
    expect(u.photoPath.empty(), "exit preview without closing search");
    u.flows = {};
    u.opt = opts;
    u.quick = false;
    u.pins.clear();
    u.localFiles.clear();
    u.index.textFiles.clear();
    u.reset();
    for (int j = 0; j < 125; j++) {
        u.t += .035;
        u.pointerMove(u.grid(false).pos(u.cx(), j % 20));
        if (j % 25 == 0)
            u.gotoPage(j / 25 % 2);
        u.draw();
    }
    expect(u.r.icons.size() <= u.r.iconLimit + 24, "rapid paging respects texture budget");
    u.reset();
}
