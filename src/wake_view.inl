auto linkWake = [&](int slot, float y) {
    row(950 + slot, y, wakeNames[slot], wake::label(wakeOptions.values[slot]));
};
auto sensitivityName = array{L"稳健", L"标准", L"灵敏"}[wakeOptions.sensitivity];
if (hub == 5) {
    group(112, 179);
    for (int i = 0; i < 3; i++) {
        auto n = i == 0   ? wakeOptions.count(0, wake::Pull)
                 : i == 1 ? wakeOptions.count(wake::Pull, wake::TL)
                          : wakeOptions.count(wake::TL, wake::Slots);
        auto label = i == 0 ? L"触控板手势" : i == 1 ? L"灵动岛下拉" : L"屏幕触发角";
        row(940 + i, 145 + i * 56.f, label,
            !n                      ? L"关闭"
            : i == 1 && !islandOn90 ? L"未启用灵动岛"
                                    : to_wstring(n) + L" 项已开启");
    }
    group(307, 64);
    row(948, 339, L"手势灵敏度", sensitivityName);
    group(387, 185);
    parameter(Wheel, 421);
    parameter(Reverse, 479);
    parameter(Threshold, 537);
    caption(L"横向轻扫翻页。长按或按住 Shift 拖动应用。", 605);
    caption(L"唤醒手势独立保存，原有键盘快捷键仍可使用。", 634);
} else if (hub == 42) {
    wstring status = hasPad ? L"已检测到精确式触控板" : L"当前未检测到兼容触控板";
    if (wakeOptions.touch() && !touchpad.listening && !test)
        status = L"触控板注册失败，可使用 Windows 高级手势";
    if (wakePreview != wake::Action::Off)
        status = wstring(L"已识别 · ") + wake::label(wakePreview) + L"（试用中）";
    caption(status, 117);
    group(146, 173);
    for (int i = 0; i < 3; i++)
        linkWake(i, 177 + 55.f * i);
    caption(L"以下动作仅在启动台网格中生效，按手指实际移动方向识别。", 349);
    group(375, 117);
    linkWake(wake::Up, 406);
    linkWake(wake::Down, 461);
    button(946, 374, 537, 258, L"Windows 触控板设置");
    button(948, 646, 537, 254, wstring(L"灵敏度 · ") + sensitivityName);
    caption(L"本页可试用已开启的动作。请将系统同名手势设为“无”以防冲突。", 590);
    caption(L"也可关闭岚的识别，在系统高级手势中录制 " + combination(0) + L" 唤起启动台。", 623);
} else if (hub == 43 || hub == 44) {
    bool corners = hub == 44;
    group(112, 157);
    float progress = reduced ? 1 : clamp1(hubEnter.value(t));
    if (corners) {
        auto display = centered(348, 190, 150, 100);
        r.roundBox(display, 14, 0x101e3a, .6f * a);
        r.roundBox(display, 14, 0xdbe9ff, .5f * a, 1.2f);
        for (int j = 0; j < 4; j++) {
            float x1 = 348 + (j % 2 ? 60.f : -60.f), y1 = 190 + (j > 1 ? 35.f : -35.f);
            bool enabled = wakeOptions.values[wake::TL + j] != wake::Action::Off;
            r.circle(x1, y1, enabled ? 5 + progress * 3 : 4, a * (enabled ? .95f : .35f), 0,
                     enabled ? 0x79ddff : 0xf2f6ff);
        }
    } else {
        float h = 12 + 42 * progress;
        r.roundBox(centered(348, 142 + h * .5f, 104 + 42 * progress, h), h * .5f, 0, a);
        r.symbol(0xe74b, 348, 142 + h * .5f, 20, a * progress, 0x93dcff);
        r.line(348, 207, 348, 235, 2, a * .54f);
        r.circle(348, 207 + progress * 28, 5, a, 0, 0xb4eaff);
    }
    r.caption(corners ? L"停留后触发" : L"下拉后松开", 451, 153, 300, 20, a, 600, 0xffffff, -1);
    r.caption(corners ? L"每块屏幕使用同一组动作。" : L"轻点空闲岛仍可打开搜索。", 451, 190, 300, 15, .86f * a,
              470, 0xffffff, -1);
    r.caption(corners ? L"移出角落后才可再次触发。" : L"推回原位或按 Esc 取消。", 451, 221, 300, 15, .86f * a,
              470, 0xffffff, -1);
    if (corners) {
        group(285, 238);
        for (int i = 0; i < 4; i++)
            linkWake(wake::TL + i, 320 + 56.f * i);
        group(539, 62);
        row(947, 570, L"停留时间", to_wstring(wakeOptions.dwell()) + L" 毫秒");
        caption(L"拖动、按住修饰键、全屏游戏或演示时暂停触发。", 634);
    } else {
        group(285, 177);
        linkWake(wake::Pull, 318);
        linkWake(wake::Wheel, 374);
        row(948, 430, L"手势灵敏度", sensitivityName);
        caption(L"仅在空闲岛生效，音乐、文件和通知仍使用原来的操作。", 505);
        caption(L"下拉 " + to_wstring(int(wakeOptions.distance())) + L" 个逻辑像素或连续滚动 " +
                    to_wstring(3 - wakeOptions.sensitivity) + L" 格触发。",
                539);
        button(803, 509, 606, 270, islandOn90 ? L"灵动岛设置" : L"前往开启灵动岛");
    }
} else {
    caption(wstring(wakeNames[editingWake]) + L" · 选择要执行的动作", 126);
    int n = wake::Options::choices(editingWake);
    group(157, 16 + 61.f * n);
    for (int j = 0; j < n; ++j) {
        float y = 195 + 61.f * j;
        auto rect = centered(509, y, 510, 49);
        bool overAction = zone(970 + j, rect);
        bool chosen = int(wakeOptions.values[editingWake]) == j;
        if (chosen || overAction)
            r.roundBox(rect, 13, chosen ? accent() : 0xffffff, a * (chosen ? .48f : .1f));
        r.symbol(array{0xe711, 0xe80f, 0xe721, 0xe8b7, 0xe713, 0xe70d}[j], 284, y, 17, a);
        r.caption(wake::names[j], 316, y, 299, 17, a, 510, 0xffffff, -1);
        if (chosen)
            r.symbol(0xe73e, 731, y, 17, a, 0x91ecff);
    }
    caption(L"文件中转优先展开岛上列表，没有可用入口时打开中转站。", 582);
    caption(L"再次唤起已打开的启动台或独立搜索，会将其收起。", 618);
}
