{
    u.quick = false;
    u.reset();
    u.openSettings();
    u.hubAction(800);
    expect(u.hub == 30 && u.section(30) == 10, "efficiency center navigation");
    shot(L"center90.png");
    for (int panelId = 801; panelId <= 806; panelId++) {
        u.hubAction(panelId);
        expect(u.hub == panelId - 770, "open center subpage");
        u.t += .6;
        u.draw();
        if (panelId == 803) {
            shot(L"island-settings.png");
            u.hubAction(807);
            u.t += .6;
            u.draw();
            shot(L"island-options.png");
            expect(u.hub == 37 && !u.islandOptions[notch::Options::ShowTitle], "island privacy default");
            auto prefs = u.islandOptions.on;
            u.hubAction(870 + notch::Options::Levels);
            expect(!u.islandOptions[notch::Options::Levels] && !u.islandOn90, "filter without enabling island");
            u.hubAction(870 + notch::Options::Levels);
            u.chromeKey(VK_ESCAPE);
            expect(u.islandOptions.on == prefs && u.hub == 33, "return from island options");
        }
        if (panelId == 802)
            shot(L"shelf90.png");
        u.hubAction(226);
        expect(u.hub == 30, "return from center");
    }
    u.closeChrome(true);
    u.reset();
    u.quick = true;
    u.resultGroup = 0;
    for (auto term : {L"效率中心", L"灵动岛", L"音乐播放器", L"桌面岛", L"恢复工作区", L"电脑还有多少空间",
                      L"图片转webp", L"关闭所有浏览器", L"左半屏", L"触控板", L"触摸板", L"灵动岛下拉",
                      L"触发角", L"热角"}) {
        u.query = term;
        Keys keys;
        u.add90(keys);
        expect(keys.size() == 1 && keys.front().starts_with(wstring(1, 31) + L"action90") &&
                   _wtoi(keys.front().c_str() + 9) >= 800,
               "intent routes to a bounded center action");
    }
    expect(!u.islandOn90 && !u.listening90 && u.plugins90.empty() && !u.predict90, "optional features off");
    u.clips90 = {L"示例一", L"示例二"};
    u.query = L"剪贴板二";
    Keys keys;
    u.add90(keys);
    expect(keys.size() == 1 && u.clipResults90.at(1001) == L"示例二", "filter temporary clipboard");
    u.action90(832);
    expect(u.clips90.empty() && u.clipResults90.empty(), "clear clipboard history and active results");
    expect(!u.allowed90.contains(L"exec") && !u.allowed90.contains(L"shell") &&
               u.allowed90.at(L"shelf") == 802,
           "limited extension verbs");
    RECT work = {-1440, 10, 0, 910}, pos = {-1440, 10, -720, 910}, next = {0, 0, 2560, 1440};
    auto box = Pad::fromRelative90(Pad::toRelative90(pos, work), next);
    expect(box.left == 0 && box.right == 1280 && box.bottom == 1440,
           "recover window on other DPI and negative monitor origin");
    auto dir = fs::absolute(
        outDir / (L"preview-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64())));
    fs::create_directories(dir);
    auto file = [&](const wchar_t *name) { return (dir / name).wstring(); };
    ofstream(dir / L"demo.py") << "def hello():\n    return 42\n";
    ofstream(dir / L"demo.obj") << "v 0 0 0\nv 1 0 1\nv 2 3 0\nf 1 2 3\n";
    ofstream(dir / L"demo.stl") << "solid test\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendsolid\n";
    auto read = [&](wstring path) {
        return async(launch::async, preview::load, path, 0, false, false, false).get();
    };
    auto code = read(file(L"demo.py"));
    expect(code.code && code.lines.size() == 2, "Python code preview");
    expect(read(file(L"demo.obj")).mesh.size() == 3 && read(file(L"demo.stl")).mesh.size() == 3,
           "OBJ and STL preview geometry");
    auto fontPath = fs::path(L"C:\\Windows\\Fonts\\arial.ttf");
    if (fs::exists(fontPath))
        expect(!read(fontPath.wstring()).images.empty(), "DirectWrite private font sample");
    if (fs::exists(L"C:\\Windows\\System32\\archiveint.dll")) {
        Keys entries = {file(L"demo.py"), file(L"demo.obj")};
        auto zip = file(L"test.zip");
        atomic<int> packing96{0};
        expect(preview::pack90(entries, zip, &packing96) && packing96.load() == 99 &&
                   !preview::pack90(entries, zip),
               "ZIP output never replaces existing file");
        auto contents = read(zip);
        expect(contents.lines == Keys{L"demo.py", L"demo.obj"}, "ZIP file list round trip");
    }
    ofstream(dir / L"ok.lanplugin") << "Lanpad/1\nshelf\n";
    ofstream(dir / L"bad.lanplugin") << "Lanpad/1\nshell\n";
    expect(Pad::readExtension90(file(L"ok.lanplugin")) == 802 &&
               Pad::readExtension90(file(L"bad.lanplugin")) == 1,
           "extension reader, separate process and restricted action list");
    auto source = file(L"sample.svg");
    fs::copy_file(home.parent_path() / L"docs" / L"assets" / L"lan.svg", source);
    auto png = [&]() { return async(launch::async, preview::convert90, source, L"").get(); };
    expect(png() && !png() && !read(source + L".png").images.empty(),
           "PNG conversion, readable output and no overwrite");
    u.reset();
    notch::Agenda::Form form{{notch::localDay(), -1, L"测试日程"}, false};
    auto editor = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(961), nullptr,
                                     notch::Agenda::editor, LPARAM(&form));
    expect(editor && GetDlgItem(editor, 9611) && GetDlgItem(editor, 9612) && GetDlgItem(editor, IDOK),
           "calendar editor, title, local time and save button");
    SetDlgItemTextW(editor, 9612, L"28:00");
    SendMessageW(editor, WM_COMMAND, IDOK, 0);
    expect(form.item.minute == -1 && GetWindowTextLengthW(GetDlgItem(editor, 9614)) > 0,
           "calendar form rejects invalid time");
    SetDlgItemTextW(editor, 9612, L"14:35");
    SendMessageW(editor, WM_COMMAND, IDOK, 0);
    expect(form.item.minute == 875 && form.item.title == L"测试日程", "calendar form stores title and time");
    DestroyWindow(editor);
    u.quick = u.attached96 = true;
    u.query = L">设置";
    u.positionText(u.query.size());
    u.search();
    u.t += .6;
    u.filter.set(1);
    u.focus.set(1);
    u.opening.set(1);
    u.quickHeight.set(u.spotBox().bottom);
    u.quickOffset = {0, 58};
    auto cap = u.searchShape96(u.outerSpot(), 1);
    expect(cap.contains({Pad::quickCanvas * .5f, 0}) && !cap.contains({1, 1}) && cap.half == 368,
           "island search anchors at top");
    const bool priorReduced = u.reduced;
    u.reduced = false;
    u.opening.set(0);
    u.reveal(true);
    u.t += u.effect(.094f);
    u.draw();
    expect(u.r.soft.texture && !u.r.soft.drawing, "search refocus composited above glass");
    u.r.png(outDir / L"island-search-transition.png");
    shot(L"island-search.png");
    expect(!u.r.soft.texture, "search returns to sharp text");
    u.reduced = priorReduced;
    u.quickOffset = {};
    u.attached96 = false;
    u.reset();
    u.quick = false;
}
