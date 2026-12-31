{
    auto demo = make_unique<Pad>();
    demo->test = true;
    demo->cat.apps = {{L"app", {L"App", L"X:\\App.lnk"}},
                      {L"desktop", {L"App (2)", L"X:\\Desktop\\App.lnk"}},
                      {L"purpose", {L"App Profile", L"X:\\Profile.lnk"}}};
    demo->cat.root = {L"app", L"desktop", L"purpose"};
    demo->cat.rules[L"desktop"] = library::DesktopLink;
    demo->alternatives = {{L"app", L"desktop"}};
    demo->applyFilters();
    demo->buildViews();
    expect(demo->visibleRoot == Keys{L"app",L"purpose"} && demo->folded.contains(L"desktop"),
           "fold aliases, retain distinct commands");
    demo->query = L"app";
    auto matches = demo->matches();
    expect(find(matches.begin(),matches.end(),L"desktop")==matches.end(), "omit duplicate in search");
    demo->query.clear();
    demo->pins.push_back(L"desktop");
    demo->applyFilters();
    expect(demo->folded.contains(L"app") && !demo->excluded(L"desktop"), "prefer organized duplicate");
    demo->pins.clear();
    demo->broken.insert(L"app");
    demo->applyFilters();
    expect(!demo->excluded(L"desktop"), "missing preferred link cannot hide fallback");
    demo->broken.clear();
    demo->applyFilters();
    demo->conceal(L"desktop",false);
    demo->applyFilters();
    expect(!demo->excluded(L"desktop") && !demo->excluded(L"app") && demo->sources.shown.contains(L"desktop"),
           "explicitly restored duplicate survives refiltering");
    demo->driveScan=make_unique<library::DriveScan>();
    demo->driveScan->pending.push_back({{L"Portable copy",L"Y:\\App.exe"},false,L"app"});
    demo->driveScan->finished=true;
    demo->pollDrives();
    expect(demo->folded.contains(L"portable copy") && !demo->driveAdded &&
               demo->cat.root.size()==4 && demo->visibleRoot.size()==3,
           "streamed clone never enters visible layout");
}
{
    auto stream = make_unique<Pad>();
    stream->test = stream->visible = true;
    stream->t = 100;
    stream->driveScan = make_unique<library::DriveScan>();
    auto &pending = stream->driveScan->pending;
    for (int i = 0; i < 17; ++i) {
        auto name = L"Portable" + to_wstring(i);
        pending.push_back({{name, L"X:\\Portable\\" + name + L".exe"}, false});
    }
    pending.push_back({{L"Alias", L"x:\\portable\\PORTABLE0.exe"}, false});
    pending.push_back({{L"Secondary", L"X:\\Portable\\Secondary.exe"}, true});
    stream->driveScan->finished = true;
    stream->swiping = true;
    stream->pollDrives();
    expect(stream->cat.root.empty() && pending.size() == 19, "drive queue waits while swiping");
    stream->swiping = false;
    stream->pollDrives();
    expect(stream->results.size() == 8 && pending.size() == 11, "bounded visible drive batch");
    stream->query = L"portable";
    stream->selected = 3;
    stream->pollDrives();
    expect(stream->selected >= 0 && stream->results.at(stream->selected) == L"portable3",
           "streaming preserves active search selection");
    stream->pollDrives();
    expect(!stream->driveScan && stream->driveAdded == 17 && stream->cat.root.size() == 18 &&
               stream->visibleRoot.size() == 17 && stream->visibleRoot.front() == L"portable0" &&
               stream->filtered.contains(L"secondary") && stream->cat.root == stream->committed.root,
           "drive results append once and filter companions");
    stream->driveScan = make_unique<library::DriveScan>();
    stream->driveScan->worker = jthread([](stop_token st) { while (!st.stop_requested()) Sleep(1); });
    stream->driveScan->pending.push_back({{L"Removed", L"X:\\removed.exe"}, false});
    stream->driveScan->worker.request_stop();
    stream->driveScan->finished = true;
    stream->pollDrives();
    expect(!stream->cat.apps.contains(L"removed") && stream->driveRequested,
           "discard old drive queue and preserve restart request on volume change");
}
{
    release::Preferences opts;
    expect(opts.enabled && opts.prompt(release::current + 1, 100) && !opts.prompt(release::current, 100),
           "update checks are opt-out and only prompt newer versions");
    opts.skipped = release::current + 1;
    expect(!opts.prompt(release::current + 1, 100) && opts.prompt(release::current + 2, 100),
           "skip a single version");
    opts.remindAt = 300;
    expect(!opts.prompt(release::current + 2, 299) && opts.prompt(release::current + 2, 300),
           "snooze expiry");
    u.reset();
    u.openSettings();
    u.setHub(21);
    u.driveOutcome = L"完成 · 新增 12";
    shot(L"sources445.png");
    u.runCommand(568);
    expect(!u.sources.drives, "disable all-drive discovery");
    u.runCommand(568);
    expect(u.sources.drives, "enable all-drive discovery");
    u.driveOutcome.clear();
    u.setHub(8);
    shot(L"system44.png");
    u.runCommand(540);
    expect(u.hub == 20 && u.section(20) == 8, "settings update page");
    u.updateToggle.set(1);
    u.runCommand(541);
    expect(!u.updatePrefs.enabled, "stop automatic update checks");
    u.runCommand(541);
    expect(u.updatePrefs.enabled, "resume automatic update checks");
    u.updateMessage = L"已是最新版本";
    shot(L"current44.png");
    u.updateMessage.clear();
    u.offered = {release::current + 1,
                 1845000,
                 {},
                 {L"示例更新 · 优化启动台图标的显示效果", L"提升多屏切换的稳定性", L"保留个人布局和设置"}};
    shot(L"offer44.png");
    u.runCommand(545);
    expect(u.updatePrefs.skipped == release::current + 1, "skip action");
    u.offered = {};
    u.updatePrefs = {};
    u.reset();
}
{
    u.reset();
    u.quick = true;
    u.opening.set(1);
    u.search();
    u.syncCaret();
    expect(u.caretLit, "empty quick search shows insertion point");
    u.caretLit = false;
    u.type(L'a');
    u.type(L'd');
    shot(L"caret441.png");
    expect(u.caretLit, "typing immediately restores caret");
    float end = u.searchLine(0, 550, 24).caret;
    u.type(L' ');
    expect(end > 10 && u.searchLine(0, 550, 24).caret > end, "caret tracks trailing whitespace");
    u.composition = L"拼音";
    u.imeCursor = 1;
    auto imeLine = u.searchLine(0, 550, 24);
    expect(imeLine.underline < imeLine.caret && imeLine.caret < imeLine.end, "IME cursor inside composition");
    u.composition.clear();
    u.imeCursor = -1;
    u.query = wstring(80, L'搜');
    auto longLine = u.searchLine(0, 550, 24);
    expect(longLine.caret > 540 && longLine.caret < 550, "long text scrolls with insertion point");
    u.quick = false;
    u.reset();
    u.syncCaret();
    expect(!u.caretActive, "idle grid has no blinking timer");
    u.type(L'搜');
    u.syncCaret();
    expect(u.caretLit, "main search has caret");
    u.type(8);
    u.syncCaret();
    expect(u.caretLit && u.query.empty(), "deleting final character keeps focus");
    u.reset();
}
