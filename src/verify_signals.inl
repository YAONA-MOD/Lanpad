{
    using notch::Options;
    Options flags;
    flags.on.fill(true);
    flags.load(L"11111101");
    expect(flags[Options::WeChat] && !flags[Options::Bluetooth] && !flags[Options::Notifications],
           "old preferences leave both integrations off");
    constexpr int64_t t = 100000000;
    notices::Filter recent(t);
    expect(!recent.accept(1, t, t) && !recent.accept(2, t + 1, t * 2) && recent.accept(2, t + 2, t + 3) &&
               !recent.accept(2, t + 2, t + 4) && recent.accept(2, t + 5, t + 6),
           "ignore history, duplicate callbacks and stale items");
    recent.expire(3 * t);
    expect(recent.seen.empty() && notices::Filter::eligible(L"日历", L"Calendar.App") &&
               !notices::Filter::eligible(L"微信", L"Other") &&
               !notices::Filter::eligible(L"Messages", L"Tencent.WeiXin") &&
               !notices::Filter::eligible(L"Messages", L"WECHAT") &&
               !notices::Filter::eligible(L"Lanpad", L"test"),
           "drop own messages and all WeChat surfaces");
    Island demo;
    demo.reduced = demo.visible = true;
    demo.source = make_unique<Commands>();
    auto &fake = static_cast<Commands &>(*demo.source);
    const notices::Batch signal{1, L"日历"};
    demo.systemSignal(signal, 0);
    expect(!demo.alertUntil && !demo.notificationInbox, "Windows notification opt-in");
    demo.options.on[Options::Notifications] = true;
    fake.quiet = true;
    demo.systemSignal(signal, .1);
    fake.quiet = false;
    demo.dialog = true;
    demo.systemSignal(signal, .2);
    demo.dialog = false;
    expect(!demo.alertUntil, "quiet mode and modal editors suppress notifications");
    demo.systemSignal(signal, 1);
    auto deadline = demo.alertUntil;
    expect(demo.hit({x, 18}, 1.1) == Island::OpenNotifications && demo.alert.title == L"日历 · 新通知",
           "idle notification opens Windows notification center");
    demo.systemSignal({2, L"邮箱"}, 2);
    expect(demo.alert.title == L"3 条新通知" && deadline == demo.alertUntil,
           "bursts merge without postponing collapse");
    demo.tick(4.4);
    demo.systemSignal(signal, 5);
    expect(!demo.alertUntil, "rate limited bursts");
    demo.receive(sample, 6);
    demo.work = {0xe896, L"下载更新", L"68%", .68f};
    demo.updateActivity(6.1);
    auto size = demo.shape(7), second = demo.satellite(7);
    demo.systemSignal(signal, 8);
    auto dot = demo.bell(8);
    expect(dot.open == 1 && demo.hit({dot.cx, 18}, 8) == Island::OpenNotifications &&
               demo.hit({x, 18}, 8) == Island::Body && demo.hit({second.cx, 18}, 8) == Island::Badge &&
               demo.hit({dot.cx + dot.half + 4, 18}, 8) == Island::Outside && demo.shape(8).half == size.half &&
               demo.satellite(8).cx == second.cx,
           "bell is independent of player and running task");
    demo.expand(true, 8.1);
    auto band = demo.shape(8.2).trayBox();
    expect(!demo.bell(8.2).open &&
               demo.hit({x + 50, notch::Layout::rowY(band)}, 8.2) == Island::OpenNotifications,
           "expanded notification goes into the separate band");
    demo.flash({0xe7ba, L"保存失败", L""}, 8.3, Island::Feedback::Error);
    demo.systemSignal(signal, 8.4);
    expect(demo.feedback == Island::Feedback::Error, "errors take precedence");
    demo.retireAlert(9);
    demo.notificationInbox = make_shared<notices::Inbox>();
    demo.notificationInbox->state = notices::Access::Denied;
    demo.receiveNotifications(10);
    demo.systemSignal(signal, 19);
    expect(!demo.notificationInbox && !demo.alertUntil, "revocation shuts down notification delivery");
}
{
    using namespace headset;
    using notch::Options;
    expect(appleProduct(L"BTHENUM\\x_VID&0001004c_PID&2024\\device") == 0x2024 &&
               !appleProduct(L"VID&0001004D_PID&2024") && !appleProduct(L"VID&0001004C_PID&FFFF"),
           "paired service hardware IDs and Apple vendor filter");
    std::array<uint8_t, 27> record{7, 25, 1, 0, 0x20, 32, 0x79, 0x56};
    for (auto &m : models) {
        record[3] = uint8_t(m.product);
        auto value = decode(record, m.product);
        expect(m.maxHeadphones ? (!value.split() && value.parts[Whole].percent == 90)
                               : (value.parts[Left] == Cell{90, true} &&
                                  value.parts[Right] == Cell{70, false} && value.parts[Case] == Cell{60, true}),
               "model-specific public battery fields");
    }
    record[3] = 0x27;
    record[5] = 2;
    record[6] = 0xf7;
    record[7] = 0x8f;
    auto partial = decode(record, 0x2027);
    expect(partial.parts[Left].percent == -1 && partial.parts[Right].percent == 70 &&
               partial.parts[Case].percent == -1,
           "missing ear and case stay unknown");
    expect(!decode(record, 0x2014).valid() && !decode(std::span(record).first(11), 0x2027).valid(),
           "incomplete and unrelated broadcasts rejected");
    expect(partial.position == Reading::Position::RightEar, "wear status for reporting right ear");
    record[5] = 0x22;
    expect(decode(record, 0x2027).position == Reading::Position::LeftEar, "wear status for reporting left ear");
    record[5] = 0x0a;
    expect(decode(record, 0x2027).position == Reading::Position::BothEars, "both buds worn");
    record[5] = 0;
    record[7] = 0x36;
    record[8] = 8;
    expect(decode(record, 0x2027).position == Reading::Position::Unknown,
           "no lid information without docked buds");
    record[5] = 4;
    expect(decode(record, 0x2027).position == Reading::Position::CaseClosed, "closed charging case");
    record[8] = 0;
    expect(decode(record, 0x2027).position == Reading::Position::CaseOpen, "open charging case");
    record[2] = 0;
    expect(!decode(record, 0x2027).valid(), "ignore pairing frames");
    Signal adv;
    auto now = std::chrono::steady_clock::now();
    Device pods{L"demo", L"AirPods Pro 3", 0x2027};
    adv.receive(1, partial, now);
    expect(adv.apply(pods, now) && !adv.apply(pods, now + chrono::seconds(31)), "expire stale broadcasts");
    adv.receive(2, partial, now + chrono::seconds(3));
    expect(!adv.apply(pods, now + chrono::seconds(4)), "ambiguous sources cannot provide a split reading");
    Island device;
    device.reduced = device.visible = true;
    device.batteryUpdate({pods}, 1);
    expect(device.accessories.empty() && !device.alertUntil, "Bluetooth monitoring opt-in");
    device.options.on[Options::Bluetooth] = true;
    device.batteryUpdate({pods}, 2);
    expect(device.hit({x, 18}, 2) == Island::OpenBluetooth && device.shownDevice == pods,
           "connection card is actionable");
    auto deadline = device.alertUntil;
    pods.power.parts[Left] = {30, false};
    device.batteryUpdate({pods}, 3);
    expect(device.alertUntil == deadline && device.shownDevice == pods,
           "update charge in place without extending alert");
    device.tick(7);
    pods.power.parts[Left] = {20, false};
    device.batteryUpdate({pods}, 8);
    expect(device.alertUntil > 8, "low battery threshold");
    device.tick(14);
    device.batteryUpdate({pods}, 15);
    expect(!device.alertUntil, "no repeat warnings while discharging");
    auto mouse = Device{L"mouse", L"蓝牙鼠标"};
    mouse.power.parts[Whole] = {85, false};
    device.batteryUpdate({pods, mouse}, 16);
    device.inspectBattery(17);
    expect(device.shownDevice == pods, "cycle through connected devices");
    device.inspectBattery(18);
    expect(device.shownDevice == mouse, "single-level peripheral");
    device.batteryUpdate({}, 19);
    expect(!device.alertUntil && device.accessories.empty() && device.warned.empty(),
           "disconnect clears battery UI");
}