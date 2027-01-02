{
    using A = wake::Action;
    auto oldKeys = array{u.combination(0), u.combination(1), u.combination(2)};
    auto previous = u.opt;
    u.hubAction(205);
    expect(u.hub == 5 && !u.wakeOptions.corners() && !u.wakeOptions.touch(),
           "wake defaults leave global input alone");
    shot(L"wake-settings.png");
    u.hubAction(940);
    u.hubAction(950 + wake::Tap3);
    expect(u.hub == 45 && u.section(u.hub) == 5, "gesture action picker with correct selected tab");
    u.hubAction(970 + int(A::Launcher));
    u.hubAction(950 + wake::Tap4);
    u.hubAction(970 + int(A::Find));
    u.hubAction(950 + wake::Pinch);
    u.hubAction(970 + int(A::Launcher));
    u.hubAction(950 + wake::Up);
    u.hubAction(970 + int(A::Find));
    u.hubAction(950 + wake::Down);
    u.hubAction(970 + int(A::Hide));
    expect(u.hub == 42 && u.wakeOptions.count(0, wake::Pull) == 5, "touchpad custom actions");
    shot(L"wake-touch.png");
    u.chromeKey(VK_ESCAPE);
    expect(u.hub == 5, "touchpad back to gestures");
    u.hubAction(941);
    u.hubAction(950 + wake::Wheel);
    u.hubAction(970 + int(A::Find));
    expect(u.hub == 43 && u.wakeOptions.values[wake::Pull] == A::Launcher &&
               u.wakeOptions.values[wake::Wheel] == A::Find,
           "idle pull and scroll can be configured separately");
    shot(L"wake-pull.png");
    u.chromeKey(VK_ESCAPE);
    u.hubAction(942);
    u.hubAction(950 + wake::BL);
    u.hubAction(971);
    u.hubAction(950 + wake::TR);
    u.hubAction(973);
    u.hubAction(947);
    u.hubAction(948);
    expect(u.hub == 44 && u.wakeOptions.count(wake::TL, wake::Slots) == 2 && u.wakeOptions.dwell() == 600,
           "four independent corners, dwell and sensitivity");
    shot(L"wake-corners.png");
    u.hubAction(950 + wake::TR);
    shot(L"wake-choose.png");
    u.chromeKey(VK_ESCAPE);
    expect(u.hub == 44, "picker escape to corners");
    auto opts = u.wakeOptions;
    auto file = dataDir / L"gestures.txt";
    fs::create_directories(dataDir);
    expect(atomicWrite(file, opts.encode()), "dedicated gesture config save");
    u.hubAction(949);
    expect(u.wakeOptions == wake::Options{} && u.opt == previous &&
               oldKeys == array{u.combination(0), u.combination(1), u.combination(2)},
           "gesture reset never changes shortcuts or layout");
    u.loadWake();
    expect(u.wakeOptions == opts, "gesture config round trip");
    u.wakeOptions = {};
    u.chromeKey(VK_ESCAPE);
}
