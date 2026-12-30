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
