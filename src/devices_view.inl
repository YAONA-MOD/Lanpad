// Read the latest monitor snapshot only. No enumeration, disk or GATT work in draw().
const bool opted = islandOptions[notch::Options::Bluetooth];
const bool enabled = islandOn90 && opted;
const auto count = enabled && island ? island->accessories.size() : 0u;
const auto pages = max<size_t>(1, (count + 3) / 4);
devicePage = min(devicePage, pages - 1);
r.caption(enabled ? L"已连接 " + to_wstring(count) + L" 台设备" : L"蓝牙设备", 252, 123, 214, 18, a, 570,
          0xffffff, -1);
button(913, 563, 123, 136, L"蓝牙设置");
button(911, 705, 123, 132, L"AirPods 增强");
if (!count) {
    group(162, 351);
    r.roundBox(centered(509, 240, 60, 60), 20, 0x369aff, .2f * a);
    r.symbol(0xe702, 509, 240, 29, a, 0x93cfff);
    const auto title = !islandOn90 ? L"灵动岛已关闭" : !opted ? L"蓝牙电量已关闭" : L"暂无已连接的蓝牙设备";
    const auto note = !islandOn90 ? L"开启灵动岛后，可单独选择是否读取蓝牙电量。"
                      : !opted    ? L"开启后在本机显示连接状态和电量，随时可以关闭。"
                                  : L"在 Windows 中连接耳机、键盘或鼠标后，设备会显示在这里。";
    r.caption(title, 509, 309, 464, 21, a, 590);
    r.caption(note, 509, 349, 486, 15, a * .74f, 430);
    if (!islandOn90)
        button(830, 509, 424, 168, L"开启灵动岛", true);
    else if (!opted)
        button(870 + notch::Options::Bluetooth, 509, 424, 168, L"开启蓝牙电量", true);
    else
        button(914, 509, 424, 145, L"重新读取", true);
} else {
    for (size_t slot = 0; slot < 4 && devicePage * 4 + slot < count; ++slot) {
        const auto &d = island->accessories[devicePage * 4 + slot];
        const auto &power = d.power;
        float y = 205 + 96 * slot;
        group(y - 44, 88);
        const bool control = listening::noise(d.product);
        r.roundBox(centered(284, y, 44, 44), 15, 0x68baff, a * .14f);
        r.symbol(d.product ? 0xe7f6 : 0xe702, 284, y, 22, a, 0xa4d7ff);
        r.caption(d.name, 320, y - 15, control ? 313 : 422, 17, a, 570, 0xffffff, -1);
        if (control)
            button(920 + int(slot), 696, y, 116, L"聆听模式");
        float x = 320;
        if (!power.valid())
            r.caption(L"已连接 · 设备未报告电量", x, y + 15, 310, 14, .72f * a, 430, 0xffffff, -1);
        else {
            const bool split = power.split();
            for (int part = split ? headset::Left : headset::Whole;
                 part <= (split ? headset::Case : headset::Whole); ++part) {
                static constexpr const wchar_t *labels[] = {L"电量 ", L"左 ", L"右 ", L"盒 "};
                const auto &cell = power.parts[part];
                bool known = cell.percent >= 0 && cell.percent <= 100;
                wstring text = labels[part] + (known ? to_wstring(cell.percent) + L"%" : wstring(L"—"));
                UINT tint = !known               ? 0xa9b4c9
                            : cell.charging      ? 0x83edb0
                            : cell.percent <= 20 ? 0xffb18c
                                                 : 0xffffff;
                r.caption(text, x, y + 15, 70, 14, a * .91f, 490, tint, -1);
                if (cell.charging && known)
                    r.symbol(0xe945, x + 72, y + 15, 13, a, tint);
                r.roundBox(centered(x + 41, y + 30, 82, 3), 1.5f, 0xffffff, .15f * a);
                if (cell.percent > 0 && known) {
                    float w = .82f * cell.percent;
                    r.roundBox(centered(x + w * .5f, y + 30, w, 3), 1.5f, tint, .85f * a);
                }
                x += 100;
            }
        }
    }
    button(914, 313, 569, 122, L"刷新电量");
    if (pages > 1) {
        if (devicePage)
            button(915, 478, 569, 100, L"上一页");
        r.caption(to_wstring(devicePage + 1) + L" / " + to_wstring(pages), 594, 569, 112, 15, a, 480);
        if (devicePage + 1 < pages)
            button(916, 714, 569, 104, L"下一页");
    }
}
caption(L"电量来自 Windows 或设备广播。未上报的读数显示为「—」。", 618);
caption(L"普通电量无需安装增强组件。在「上岛内容」中可关闭蓝牙电量。", 647);
