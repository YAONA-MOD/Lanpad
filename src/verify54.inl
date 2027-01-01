{
    using namespace removal;
    vector<Item> options = {{L"Cache", L"C:\\Sample\\Cache", Kind::File, true},
                            {L"Profile", L"C:\\Sample", Kind::File},
                            {L"Shared", L"C:\\Shared"}};
    removal::toggle(options, 1);
    expect(!options[0].selected && options[1].selected, "profile replaces nested cache selection");
    removal::toggle(options, 0);
    removal::toggle(options, 2);
    expect(options[0].selected && !options[1].selected && !options[2].selected,
           "cache can be cleaned independently");
    expect(!local(L"C:\\Temp\\..\\system") && !local(L"\\\\server\\share\\tool") &&
               !local(L"C:\\Temp\\bad.exe:stream") && !local(L"C:\\") && protectedPath(home) &&
               protectedPath(known(FOLDERID_Documents)) && protectedPath(known(FOLDERID_Windows)),
           "uninstall protects traversal, share, ADS, root, app and user folders");
    wstring tool, args;
    expect(splitCommand(L"\"C:\\Program Files\\LanDemo\\unins000.exe\" /mode", tool, args) &&
               args == L"/mode" && !splitCommand(L"C:\\Program Files\\LanDemo\\unins000.exe", tool, args) &&
               !splitCommand(L"cmd.exe /c anything", tool, args) &&
               !splitCommand(L"\"C:\\Test.exe\"junk", tool, args),
           "uninstaller path parsing never uses shell command splitting");
    Plan demo;
    demo.record.msi = true;
    demo.record.key = L"{44C23FE0-CCDC-42F3-81BB-B597067AD775}";
    expect(resolveTool(demo) && demo.route == Route::MSI && demo.args == L"/x " + demo.record.key,
           "MSI uses fixed system binary and validated product code");
    demo.record.blocked = true;
    expect(!resolveTool(demo) && !productCode(L"{bad} /quiet"), "honor NoRemove and reject invalid MSI IDs");
    GUID id54{};
    wchar_t guid54[48]{};
    expect(SUCCEEDED(CoCreateGuid(&id54)) && StringFromGUID2(id54, guid54, 48), "unique disposable sample");
    auto dir = outDir / guid54 / L"LanpadSandbox54";
    expect(fs::create_directories(dir), "create isolated test folder");
    auto exe = dir / L"LanpadSandbox54.exe";
    ofstream(exe) << "fixture, never executed";
    Progress progress;
    auto snapshot54 = snapshot(dir, progress);
    expect(snapshot54.valid && snapshot54.files == 1 && snapshot54.executables == 1,
           "standalone folder inventory");
    demo = {};
    demo.app = {L"LanpadSandbox54", exe.wstring()};
    auto portable = identify(demo, progress);
    expect(portable.route == Route::Portable, "unregistered standalone sample detected");
    auto other = dir / L"other.exe";
    ofstream(other) << "must keep";
    auto multi = identify(demo, progress);
    expect(multi.route == Route::System && !samePlan(portable, multi) &&
               snapshot(dir, progress) != snapshot54,
           "changed or shared directory cannot be recycled");
    expect(!removal::launch(portable, progress) && fs::exists(other) && fs::exists(exe),
           "re-check at confirmation protects both files");
    progress.cancel = true;
    expect(!snapshot(dir, progress).valid, "cancelled scan is never actionable");
    fs::remove(other);
    fs::remove(exe);
    fs::remove(dir);
    fs::remove(dir.parent_path());
    u.reset();
    u.opening.set(1);
    int firstApp = 0;
    while (firstApp < int(u.results.size()) && !c.apps.contains(u.results[firstApp]))
        firstApp++;
    expect(firstApp < int(u.results.size()), "fixture has app target");
    u.mouse = u.grid(false).pos(u.cx(), firstApp);
    u.context(firstApp);
    shot(L"menu54.png");
    expect(u.ui.rows.back().id == 77 && u.ui.frame.bottom < u.r.H, "uninstall visible in context menu");
    u.runCommand(77);
    auto &p54 = u.removalPlan;
    p54.key.clear();
    p54.name = p54.app.name = L"Lanpad Demo";
    p54.route = Route::Win32;
    p54.tool = L"C:\\Program Files\\Lanpad Demo\\unins000.exe";
    u.removalStep(State::Confirm);
    shot(L"confirm54.png");
    u.chromeKey(VK_RETURN);
    expect(u.ui.removing() && !u.removalJob.valid() && u.ui.keyFocus == 0, "no default destructive action");
    u.removalStep(State::Scanning);
    shot(L"scan54.png");
    u.removalStep(State::Review);
    p54.items = {
        {L"失效快捷方式", L"C:\\Users\\Demo\\Desktop\\Lanpad Demo.lnk", Kind::File, true, {2541}},
        {L"用户数据与缓存", L"C:\\Users\\Demo\\AppData\\Local\\Lanpad Demo", Kind::File, false, {72312223}},
        {L"启动项", L"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\Lanpad Demo", Kind::Value},
        {L"系统服务", L"DemoService"},
        {L"计划任务", L"DemoTask"}};
    shot(L"review54.png");
    u.removalAction(713);
    expect(!p54.items[3].selected && !p54.items[1].selected, "read only services, user data unchecked");
    u.removalAction(711);
    u.removalAction(721);
    u.draw();
    expect(p54.items[1].selected && u.removalDetail == 1, "independent review and details");
    u.removalAction(700);
    u.removalAction(704);
    expect(u.removalPage == 1, "residual list pagination");
    u.removalAction(701);
    expect(u.approveCleanup && !u.removalJob.valid(), "cleanup requires second confirmation");
    u.removalAction(700);
    expect(!u.approveCleanup && p54.items[1].selected, "return preserves user choices");
    u.chromeKey(VK_ESCAPE);
    u.t += .6;
    u.draw();
    expect(!u.ui.active() && !u.removalJob.valid(), "escape cancels without mutation");
    u.reset();
}
