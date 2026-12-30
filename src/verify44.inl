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
