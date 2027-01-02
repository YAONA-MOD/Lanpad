static constexpr const wchar_t *tabs[] = {L"常用设置", L"外观",     L"图标",   L"布局", L"动效",
                                          L"手势与唤醒",     L"应用管理", L"快捷键", L"系统", L"数据"};
static constexpr wchar_t tabIcons[] = {0xe80f, 0xe790, 0xe71d, 0xe8a9, 0xe768,
                                       0xe815, 0xe8b7, 0xe765, 0xe7f4, 0xe896};
static constexpr UINT tabColors[] = {0x298cff, 0x905cf3, 0xef845a, 0x24a6c9, 0xf55987,
                                     0x517be2, 0x22b196, 0x8275db, 0x778ba3, 0x3397ee};
array<Motion, size(library::sourceNames) + 1> sourceToggle;
array<Motion, 4> cardToggle;
void setHub(int id) {
    if(id==42){hasPad=!test&&wake::Touchpad::present();wakePreview={};}
    if (id == 37)
        for (int i = 0; i < notch::Options::Count; ++i)
            islandSwitch[i].set(float(islandOptions.on[i]));
    if (id == 29) {
        speedChoice.set(float(fileMode));
        forecastSwitch.set(float(anticipate));
        perf.last = perf.cpu = -1;
    }
    if (id == 14 && hub != 14) {
        beforeTheme = finishData();
        beforeLayout = layoutData();
    }
    if (id == 18)
        inspectPack();
    if (id == 21)
        for (int i = 0; i < int(sourceToggle.size()); i++)
            sourceToggle[i].set(i + 1 == int(sourceToggle.size()) ? float(sources.drives)
                                                                  : float((sources.enabled >> i) & 1));
    if (id == 26)
        for (int i = 0; i < 4; i++)
            cardToggle[i].set(float((desktopCard.flags >> i) & 1));
    hub = id;
    managerText.clear();
    managerFocus = false;
    managerFilter = 0;
    librarySelection.clear();
    if (hub == 15)
        loadQuality();
    demoLift.set(0);
    recording = -1;
    managePage = 0;
    ui.keyFocus = ui.hover = 0;
    ui.zones.clear();
    animate(hubFocus, float(section(id)), .28f, 4);
    hubEnter.set(reduced ? 1 : hubEnter.active(t) ? clamp(hubEnter.value(t)*.42f,0.f,.42f) : 0);
    animate(hubEnter, 1, .36f, 4);
}
void paintSettings() {
    ui.zones.clear();
    auto zone = [&](int id, Box b) {
        ui.zones.emplace_back(id, RectF(b.left + ui.frame.left, b.top + ui.frame.top, b.right + ui.frame.left,
                                        b.bottom + ui.frame.top));
        return ui.hover == id || ui.keyFocus == id;
    };
    float a = rowAlpha(0);
    r.roundBox(RectF(12, 12, 215, 670), 25, 0x0b1936, .21f * a);
    brand(49, 56, 39, a);
    r.caption(L"岚", 80, 46, 86, 22, a, 630, 0xffffff, -1);
    r.caption(L"启动台设置", 81, 69, 120, 14, .73f * a, 450, 0xffffff, -1);
    float ySel = 123 + 50 * hubFocus.value(t);
    float stretch = reduced ? 0 : min(11.f, abs(hubFocus.state(t).second) * .41f);
    auto highlight = centered(113, ySel, 180 - stretch * .45f, 43 + stretch);
    r.gradient(highlight, 14, accent(), accentDark(), a * .9f, a * .86f, true);
    r.roundBox(highlight, 14, 0xffffff, .22f * a, .8f);
    for (int i = 0; i < 10; i++) {
        float y = 123 + 50.f * i;
        auto b = centered(113, y, 180, 43);
        int id = 200 + i;
        if (zone(id, b) && abs(ySel - y) > 10)
            r.roundBox(b, 14, 0xffffff, .1f * a);
        r.roundBox(centered(48, y, 27, 27), 8, tabColors[i], a);
        r.symbol(tabIcons[i], 48, y, 15, a);
        r.caption(tabs[i], 74, y, 121, 17, a, hub == i ? 600 : 450, 0xffffff, -1);
    }
    if(zone(800,centered(113,623,180,43)) && hub<30) r.roundBox(centered(113,623,180,43),14,0xffffff,a*.11f);
    r.symbol(0xe945,48,623,18,a);
    r.caption(L"效率中心",74,623+downAmount(800),121,17,a,600,0xffffff,-1);
    r.caption(L"Lanpad   10.5.0", 112, 655, 165, 12, a * .53f, 450);
    if (zone(90, centered(761, 48, 42, 42)))
        r.circle(761, 48, 17, .14f * a);
    r.circle(761, 48, 16, .14f * a);
    cross(761, 48, 5, .94f * a);
    static constexpr const wchar_t *extra[] = {
        L"智能整理预览", L"已隐藏的应用",   L"重复与旧版本",   L"管理收藏",       L"主题与桌面",
        L"图标质量",     L"动态 Dock",      L"搜索与指令",     L"图标包与增强",   L"创意工作流",
        L"软件更新",     L"应用来源与筛选", L"自动隐藏的应用", L"自定义应用目录", L"应用资料库",
        L"扫描排除目录", L"桌面小组件",     L"玻璃与色彩", L"文件搜索与预览", L"性能与资源", L"效率中心",L"智能工作区",L"文件中转站",L"灵动岛与剪贴板",L"外观与社区",L"本地扩展",L"窗口管理",L"上岛内容",L"桌面模式",L"音乐与歌词",L"设备中心",L"岛上中转",L"触控板手势",L"灵动岛下拉",L"屏幕触发角",L"选择动作"};
    r.caption(hub < 10 ? tabs[hub] : extra[hub - 10], 246, 50, 390, 25, a, 630, 0xffffff, -1);
    r.line(246, 85, 772, 85, .8f, .18f * a);
    auto button = [&](int id, float x, float y, float w, wstring label, bool on = false) {
        auto b = centered(x, y, w, 38);
        bool hot = zone(id, b);
        if (on)
            r.gradient(b, 12, accent(), accentDark(), a, a, true);
        else
            r.roundBox(b, 12, 0xffffff, a * (hot ? .20f : .095f));
        r.roundBox(b, 12, 0xffffff, (hot ? .34f : .13f) * a, .9f);
        r.caption(label, x, y + downAmount(id), w - 9, 15, a, on ? 600 : 470);
    };
    if (hub == 5) button(949,663,49,119,L"重置唤醒手势");
    if (hub < 5)
        button(220, 663, 49, 104, L"恢复默认");
    if (hub >= 10)
        button(226, 670, 49, 99, L"返回");
    Mat base;
    r.dc->GetTransform(&base);
    r.dc->SetTransform(Mat::Translation(0, (1 - hubEnter.value(t)) * 14) * base);
    a *= clamp1(hubEnter.value(t));
    auto caption = [&](wstring label, float y) {
        r.caption(label, 249, y, 515, 15, a * .75f, 480, 0xffffff, -1);
    };
    auto group = [&](float y, float height) {
        auto b = RectF(245, y, 773, y + height);
        r.roundBox(b, 19, 0x071228, a * .28f);
        r.roundBox(b, 19, 0xffffff, a * .12f, .8f);
    };
    auto row = [&](int id, float y, wstring title, wstring value = L"", bool action = true) {
        auto b = centered(509, y, 514, 48);
        if (id != 471 && zone(id, b))
            r.roundBox(b, 13, 0xffffff, a * .11f);
        r.caption(title, 265, y, action ? 322 : 170, 17, a, 480, 0xffffff, -1);
        r.caption(value, action ? 728 : 751, y, action ? 152 : 305, 15, a * .79f, 430, 0xffffff, 1);
        if (action)
            r.symbol(0xe76c, 749, y, 12, a * .72f);
    };
    auto toggleGlass = [&](float y, float u, bool hot) {
        float progress = clamp1(u);
        auto track = centered(724, y, 51, 29);
        r.roundBox(track, 15, 0xffffff, (hot ? .28f : .17f) * a);
        r.gradient(track, 15, 0x41e398, 0x13b472, progress * a, progress * a, true);
        r.roundBox(track, 15, 0xffffff, .23f * a, .8f);
        float stretch = reduced ? 0 : 9 * sinf(progress * 3.14159f);
        float tx = 713 + 22 * clamp(u, -.074f, 1.074f);
        auto pill = centered(tx, y, 23.6f + stretch, 23.6f - stretch * .19f);
        r.roundBox(centered(tx, y + 1.6f, 24 + stretch, 24 - stretch * .19f), 12, 0x03162c, .20f * a);
        r.gradient(pill, 12, 0xffffff, 0xe2eeff, a, a, true);
        r.roundBox(pill, 12, 0xffffff, a * .82f, .7f);
    };
    auto parameter = [&](int i, float y) {
        auto m = options[i];
        int v = opt[i], id = 300 + i * 2;
        r.caption(m.title, 265, y, 163, 17, a, 480, 0xffffff, -1);
        if (m.high == 1) {
            auto b = centered(724, y, 51, 29);
            bool hot = zone(id, b);
            toggleGlass(y, knobs[i].value(t), hot);
            return;
        }
        float level = float(v - m.low) / (m.high - m.low);
        r.roundBox(RectF(426, y - 2.5f, 590, y + 2.5f), 2.5f, 0xffffff, .18f * a);
        r.roundBox(RectF(426, y - 2.5f, 426 + 164 * level, y + 2.5f), 2.5f, accent(), a);
        bool hot = zone(400 + i, centered(508, y, 182, 37));
        float lift = ui.pressed == 400 + i && !reduced ? 1.f : hot ? .34f : 0;
        float tx = 426 + 164 * level;
        r.circle(tx, y + 2, 11 + 4 * lift, a * (.09f + .08f * lift), 0, 0x001224);
        r.circle(tx, y - 3 * lift, 8 + 3.5f * lift, a);
        if (lift > 0)
            r.circle(tx, y - 3 * lift, 12 + 3 * lift, .28f * a * lift, 1);
        for (int j = 0; j < 2; j++) {
            auto x = 629 + j * 107.f;
            bool glow = zone(id + j, centered(x, y, 36, 37));
            r.circle(x, y, 14.5f, a * (glow ? .24f : .11f));
            r.caption(j ? L"+" : L"−", x, y + downAmount(id + j), 28, 18, a);
        }
        r.caption(to_wstring(v) + (i == Rows                        ? L" 行"
                                   : i == Threshold || i == BarSize ? L" px"
                                                                    : L"%"),
                  683, y, 68, 15, a, 550);
    };
    auto segment = [&](float y, int first, int selectedIndex, Keys names) {
        auto b = centered(509, y, 528, 46);
        r.roundBox(b, 15, 0x020c21, a * .37f);
        r.roundBox(b, 15, 0xffffff, .135f * a, .9f);
        float w = 520.f / names.size();
        int part = first == 50 ? 2 : first == 26 ? 1 : 3;
        // 切换时沿速度方向拉伸，靠近终点自动收圆。
        float flow = reduced?0:min(18.f,abs(ui.selection[part].state(t).second)*.85f);
        auto fill = centered(249 + w * (ui.selection[part].value(t) + .5f), y, w - 3 + flow, 38-flow*.12f);
        r.gradient(fill,12,0xf0faff,0x8fcaff,.16f*a,.025f*a,true);
        r.roundBox(fill, 12, 0xffffff, .24f * a);
        r.roundBox(fill, 12, 0xffffff, .31f * a, .9f);
        for (int j = 0; j < int(names.size()); j++) {
            float x = 249 + w * (j + .5f);
            auto box = centered(x, y, w - 3, 38);
            bool focus = zone(first + j, box), on = j == selectedIndex;
            if (focus && !on)
                r.roundBox(box, 12, 0xffffff, .10f * a);
            r.caption(names[j], x, y + downAmount(first + j), w - 6, 16, a * (on ? 1 : .83f), on ? 600 : 450);
        }
    };
    auto backgrounds = [&](float y) {
        r.backgrounds();
        static constexpr const wchar_t *names[] = {L"磨砂壁纸", L"深色壁纸", L"暮色流光", L"系统亚克力"};
        for (int i = 0; i < 4; i++) {
            float x = 306 + i * 135.f;
            auto b = centered(x, y, 122, 74);
            bool hot = zone(30 + i, centered(x, y + 12, 130, 112));
            r.dc->DrawBitmap(r.swatch[i].Get(), b, a);
            if (i == style || hot)
                r.roundBox(centered(x, y, 128, 80), 16, 0xffffff, (i == style ? .95f : .48f) * a, 1.6f);
            if (i == style) {
                r.circle(x + 46, y + 22, 10, a, 0, accentDark());
                mark(x + 46, y + 22, 9, a);
            }
            r.caption(names[i], x, y + 58, 132, 14, i == style ? a : a * .77f, 500);
        }
    };
    auto colors = [&](float y) {
        group(y - 31, 62);
        r.caption(L"主题色", 265, y, 122, 17, a, 480, 0xffffff, -1);
        const wchar_t *names[] = {L"晴蓝", L"鸢尾", L"青竹", L"珊瑚"};
        for (int i = 0; i < 4; i++) {
            float x = 443 + i * 65.f;
            if (zone(70 + i, centered(x, y, 46, 46)))
                r.circle(x, y, 21, a * .16f);
            r.circle(x, y, 15, a, 0, accent(i));
            r.circle(x, y, 15, a * .4f, 1);
            if (theme == i)
                mark(x, y, 11, a);
        }
        r.circle(443 + 65 * ui.selection[4].value(t), y, 19, a * .91f, 1.6f);
        r.caption(names[theme], 748, y, 86, 15, a * .84f, 460, 0xffffff, 1);
    };
    auto materials = [&](float y) {
        segment(y, 50, iconMode, {L"原彩", L"陶瓷", L"深色", L"极简", L"水晶", L"染色"});
    };
    auto modes = [&](float y) { segment(y, 40, mode, {L"活泼回弹", L"轻柔", L"减少动态效果"}); };
    auto cols = [&](float y) { segment(y, 26, columns - 6, {L"6 列", L"7 列", L"8 列"}); };
    auto choices = [&](int baseId, int active, float y, Keys labels) {
        for (int j = 0; j < 3; j++)
            button(baseId + j, 330 + j * 179.f, y, 168, labels[j], j == active);
    };
    if (hub == 0) {
        backgrounds(147);
        colors(264);
        caption(L"图标材质", 328);
        materials(369);
        caption(L"每行图标", 425);
        cols(465);
        caption(L"交互动效", 521);
        modes(561);
        group(603, 51);
        parameter(Dock, 628);
    } else if (hub == 1) {
        backgrounds(147);
        colors(264);
        choices(250, opt[Material], 334, {L"清透玻璃", L"柔雾玻璃", L"液态玻璃"});
        group(371, 206);
        for (int j = 0; j < 3; j++)
            parameter(j, 409 + 65.f * j);
        button(253, 373, 620, 256, L"主题与桌面");
        button(640, 645, 620, 256, L"玻璃与色彩");
    } else if (hub == 27) {
        caption(L"玻璃色调", 121);
        constexpr const wchar_t *names[] = {L"本色", L"冰蓝", L"紫藤", L"薄荷", L"琥珀"};
        constexpr UINT tones[] = {0xf1f6ff, 0x6ab5ff, 0xb497fa, 0x62e5bf, 0xffb377};
        for (int i = 0; i < 5; i++) {
            float x = 294 + i * 107.f;
            auto slot = centered(x, 196, 94, 96);
            bool hot = zone(650 + i, slot);
            r.gradient(slot, 21, tones[i], 0x06152d, a * (hot ? .36f : .21f), a * .19f, true);
            bool chosen = opt[Tint] == i;
            r.roundBox(slot, 21, tones[i], a * (chosen ? .94f : .22f), chosen ? 1.8f : .8f);
            r.circle(x, 180, 17, a, 0, tones[i]);
            r.circle(x - 4, 175, 9, .31f * a);
            if (chosen)
                r.circle(x, 180, 21, .92f * a, 1.4f);
            r.caption(names[i], x, 222, 84, 15, a, 510);
        }
        group(271, 210);
        for (int i = 0; i < 3; i++)
            parameter(Gloss + i, 309 + 67.f * i);
        group(502, 62);
        row(253, 533, L"保存或分享主题", L"含布局与动效");
        button(655, 509, 617, 526, L"还原玻璃参数");

    } else if (hub == 2) {
        caption(L"图标材质", 123);
        materials(169);
        group(219, 246);
        for (int j = 0; j < 4; j++)
            parameter(TileScale + j, 252 + 59.f * j);
        group(479, 176);
        row(284, 510, L"图标包与增强", L"本地 AI 超分");
        row(6, 566, L"刷新高清图标");
        row(254, 622, L"图标质量", L"检测与修复");
    } else if (hub == 3) {
        caption(L"每行图标", 122);
        cols(164);
        group(216, 190);
        for (int j = 0; j < 3; j++)
            parameter(Rows + j, 250 + 60.f * j);
        group(418, 156);
        parameter(Dock, 444);
        row(255, 495, L"动态 Dock", L"位置与放大");
        row(750, 546, L"桌面模式", deskOpt.enabled ? L"已开启" : L"关闭");
        button(2, 373, 613, 256, L"新建文件夹");
        button(641, 645, 613, 256, L"桌面小组件");
    } else if (hub == 38) {
        auto toggleDesk=[&](int id,float y,wstring text,bool on) {
            bool hot=zone(id,centered(509,y,516,44));
            r.caption(text,265,y,380,17,a,490,0xffffff,-1);
            toggleGlass(y,on?1.f:0.f,hot);
        };
        group(100,98);
        toggleDesk(753,125,L"启用桌面模式",deskOpt.enabled);
        toggleDesk(751,173,L"随 Windows 启动岚",starts);
        group(210,190);
        row(754,234,L"图标排列",deskOpt.independent?L"独立布局":L"与启动台同步");
        row(755,281,L"显示位置",deskMonitorLabel());
        const wchar_t *ways[]={L"桌面文件夹",L"混合显示",L"仅应用"};
        row(760,328,L"桌面文件",ways[deskOpt.files]);
        row(756,375,L"打开方式",deskOpt.single?L"单击":L"双击");
        group(412,142);
        toggleDesk(757,436,L"双击空白处隐藏或显示图标",deskOpt.doubleBlank);
        toggleDesk(758,483,L"显示搜索框",deskOpt.search);
        toggleDesk(759,530,L"显示分页指示器",deskOpt.dots);
        const wchar_t *sizes[]={L"小",L"标准",L"大"}, *blurs[]={L"清晰",L"轻柔",L"朦胧"};
        button(761,325,586,158,wstring(L"图标 · ")+sizes[deskOpt.size]);
        button(762,509,586,180,wstring(L"壁纸 · ")+blurs[deskOpt.blur]);
        button(763,693,586,158,L"恢复隐藏 ("+to_wstring(deskOpt.omitted.size())+L")");
        if (deskOpt.enabled)
            button(752,509,637,526,desk.paused?L"返回岚桌面":L"临时显示 Windows 桌面 · 从托盘返回",true);
        else caption(L"默认关闭。只在选定屏幕显示，不会移动或删除桌面文件。",638);
    } else if (hub == 26) {
        caption(L"在桌面显示一张可拖动的卡片。关闭全部项目即可隐藏。", 119);
        group(144, 232);
        constexpr const wchar_t *titles[] = {L"时间与日期", L"本周日历", L"CPU 与内存", L"当前天气"};
        for (int i = 0; i < 4; i++) {
            float y = 174 + i * 57.f;
            bool hot = zone(660 + i, centered(509, y, 516, 52));
            if (hot)
                r.roundBox(centered(509, y, 516, 52), 14, 0xffffff, .09f * a);
            r.caption(titles[i], 265, y, 336, 17, a, 490, 0xffffff, -1);
            toggleGlass(y, cardToggle[i].value(t), hot);
        }
        button(664, 309, 421, 126, L"上一城市");
        r.caption(DesktopCard::cities[desktopCard.city].name, 509, 421, 203, 19, a, 600);
        button(665, 709, 421, 126, L"下一城市");
        caption(L"仅开启天气后，才会发送所选城市坐标。不会获取设备位置。", 477);
        caption(L"天气由 Open-Meteo 提供，免费服务仅供非商业使用。", 508);
        button(666, 373, 584, 256, L"恢复默认位置");
        button(667, 645, 584, 256, L"天气数据使用条款");
    } else if (hub == 4) {
        caption(L"交互动效", 124);
        modes(170);
        group(222, 274);
        for (int j = 0; j < 4; j++)
            parameter(Bounce + j, 263 + 63.f * j);
        caption(reduced ? L"已开启减少动态效果，回弹和悬浮放大将暂停。"
                        : L"拖动滑块后，将指针移到下方图标试试。",
                535);
        bool h = zone(470, centered(509, 600, 84, 84));
        if (demoLift.to != (h ? 1.f : 0.f))
            animate(demoLift, h ? 1.f : 0.f, .295f, 4);
        float lift = reduced ? 0.f : demoLift.value(t);
        float side = 59 * (1 + lift * opt[Zoom] * .01f);
        if (!pins.empty() && !excluded(pins.front()))
            r.icon(cat.apps.at(pins.front()), 509, 600 - lift * 6, side, a);
        else
            brand(509, 600 - lift * 6, side, a);
    } else if (hub == 5 || (hub>=42 && hub<=45)) {
#include "wake_view.inl"
    } else if (hub == 6) {
        group(112, 125);
        row(600, 145, L"应用资料库", L"搜索与批量管理");
        row(223, 201, L"管理收藏", to_wstring(pins.size()));
        group(260, 386);
        row(550, 293, L"应用来源与筛选");
        row(551, 346, L"自动隐藏的应用", to_wstring(count_if(filtered.begin(), filtered.end(), [&](auto &k) {
                return !hidden.contains(k) && !broken.contains(k);
            })));
        row(222, 399, L"手动隐藏的应用", to_wstring(hidden.size()));
        row(3, 452, L"检查应用与修复路径", driveProgress());
        row(224, 505, L"重复与旧版本");
        row(221, 558, L"智能整理预览");
        row(9, 611, L"撤销整理", L"Ctrl + Z");
    } else if (hub == 24 || hub == 25) {
        paintManager(a, zone, button, group, caption);
    } else if (hub == 21) {
        caption(L"后台查找本地磁盘上的应用。可在「自动隐藏的应用」中恢复入口。", 117);
        group(144, 400);
        for (int i = 0; i <= int(size(library::sourceNames)); ++i) {
            float y = 168 + 44.f * i;
            bool disks = i == int(size(library::sourceNames));
            bool on = disks ? sources.drives : (sources.enabled & (1u << i)) != 0;
            if (zone(560 + i, centered(509, y, 514, 42)))
                r.roundBox(centered(509, y, 514, 42), 13, 0xffffff, .11f * a);
            r.caption(disks ? L"扫描全部本地磁盘" : library::sourceNames[i], 265, y, 395, 17, a, 480,
                      0xffffff, -1);
            if (disks)
                r.caption(driveProgress(), 678, y, 216, 14, a * .75f, 450, 0xffffff, 1);
            auto &spring = sourceToggle[i];
            if (spring.to != float(on))
                animate(spring, float(on), .35f, 4);
            toggleGlass(y, spring.value(t), ui.hover == 560 + i);
        }
        button(552, 372, 579, 254, L"自定义目录 · " + to_wstring(sources.dirs.size()));
        button(602, 644, 579, 254, L"排除目录 · " + to_wstring(sources.omitted.size()));
        if (sources.drives)
            button(601, 509, 630, 524, pausedWalk ? L"继续扫描" : L"暂停扫描与监听", pausedWalk);
    } else if (hub == 7) {
        group(120, 205);
        const wchar_t *labels[] = {L"唤起启动台", L"独立搜索", L"智能整理"};
        for (int i = 0; i < 3; i++)
            row(230 + i, 158 + 64.f * i, labels[i],
                recording == i ? L"按下快捷键…"
                               : combination(i) + (bindings[i].registered || test ? L"" : L" · 已占用"),
                false);
        caption(L"点击要修改的快捷键，再按 Ctrl 或 Alt 搭配字母或数字。", 359);
        group(387, 54);
        row(256, 414, L"搜索与指令", L"文件索引与历史");
        group(450, 173);
        row(471, 483, L"复制路径或结果", L"Ctrl + C", false);
        row(471, 538, L"显示所在文件夹", L"Ctrl + Enter", false);
        row(471, 593, L"收藏或取消收藏", L"Ctrl + D", false);
    } else if (hub == 8) {
        group(120, 211);
        row(233, 163, L"开机启动", starts ? L"已开启" : L"已关闭");
        row(74, 225, L"显示器", !monitorIndex() ? L"跟随鼠标" : L"显示器 " + to_wstring(monitorIndex()));
        parameter(Energy, 287);
        group(354, 76);
        row(739, 392, L"性能与资源", fileMode == 0 ? L"节能" : fileMode == 1 ? L"均衡" : L"极速");
        group(455, 148);
        row(540, 494, L"软件更新", hasOffer() ? L"有新版本" : L"版本 " + release::label(release::current));
        r.line(264, 530, 751, 530, .8f, a * .14f);
        row(541, 565, L"自动检查更新", updatePrefs.enabled ? L"开启" : L"关闭");
    } else if (hub == 20) {
#include "update_view.inl"
    } else if (hub == 9) {
        group(120, 255);
        row(234, 158, L"备份当前布局");
        row(235, 218, L"恢复本机备份");
        row(236, 278, L"导出布局", L"TSV");
        row(237, 338, L"导入布局", L"TSV");
        caption(L"布局包括文件夹和应用顺序。导入、恢复后可按 Ctrl + Z 撤销。", 424);
        caption(L"应用本体、快捷方式路径和图标不随布局导出。", 462);
        group(498, 73);
        row(240, 535, L"项目文件夹",
            projectDir.empty() ? L"选择目录" : fs::path(projectDir).filename().wstring());
        if (!projectDir.empty())
            button(241, 685, 610, 166, L"取消项目目录索引");
        r.caption(L"用 @ 搜索本地项目", 249, 610, 288, 15, a * .76f, 450, 0xffffff, -1);
    } else if (hub == 14) {
        static const UINT sky[] = {0x74bfff, 0x3754ac, 0x2bc6c6, 0xaabddf, 0x37435c, 0x8fd5ea};
        static const UINT sea[] = {0xb491cd, 0x121932, 0x7657e4, 0x73839e, 0x090f1f, 0x427eb5};
        const wchar_t *names[] = {L"晨曦", L"深海", L"极光", L"月白", L"曜石", L"水晶"};
        for (int j = 0; j < 6; j++) {
            auto x = 330 + 179.f * (j % 3), y = 144 + 81.f * (j / 3);
            auto b = centered(x, y, 166, 68);
            bool hot = zone(j < 3 ? 260 + j : 287 + j - 3, b), chosen = themeData() == presets[j];
            r.gradient(b, 17, sky[j], sea[j], a, a, true);
            r.circle(x - 47, y, 20, .22f * a);
            r.circle(x - 47, y, 20, .71f * a, 1);
            r.circle(x - 51, y - 6, 8, .25f * a);
            r.caption(names[j], x + 13, y, 78, 17, a, 600);
            if (chosen)
                mark(x + 62, y, 10, a);
            r.roundBox(b, 17, 0xffffff, a * (chosen ? .91f : hot ? .61f : .28f), chosen ? 1.8f : .9f);
        }
        group(279, 147);
        parameter(LinkDesktop, 304);
        parameter(AutoPalette, 352);
        parameter(Schedule, 400);
        caption(L"自定义主题", 461);
        for (int j = 0; j < 3; j++) {
            float x = 330 + j * 179.f;
            button(263 + j, x, 505, 165, L"保存到 " + to_wstring(j + 1));
            if (!myThemes[j].empty())
                button(266 + j, x, 551, 165, L"应用主题 " + to_wstring(j + 1), true);
        }
        choices(290, -1, 618, {L"导入主题", L"导出主题", L"撤回预览"});
    } else if (hub == 18) {
        group(106, 65);
        parameter(LocalAI, 138);
        caption(L"对低清图标使用本机 2× 模型，关闭后恢复原图。", 204);
        choices(293, setSlot - 1, 261, {L"图标包 1", L"图标包 2", L"图标包 3"});
        group(309, 145);
        if (packPreview.empty())
            r.caption(L"添加与应用同名的 PNG 或 ICO", 509, 365, 482, 17, .76f * a);
        for (int i = 0; i < int(packPreview.size()); i++)
            r.dc->DrawBitmap(packPreview[i].Get(), centered(304 + i * 82.f, 365, 59, 59), a);
        r.caption(to_wstring(packCounts[setSlot]) + L" 个图标" +
                      (glass::currentSet == setSlot ? L"    ·    正在使用" : L""),
                  509, 426, 455, 15, a * .8f);
        choices(296,
                glass::currentSet == setSlot ? 1
                : glass::currentSet == 0     ? 2
                                             : -1,
                514, {L"添加文件夹", L"应用此包", L"恢复默认"});
        caption(L"只替换同名应用，单独指定的图标优先。", 581);
        caption(L"图标包保存在本机，可随时切换。", 617);
    } else if (hub == 15) {
        ui.targets.clear();
        for (auto &[k, reason] : qualityIssues)
            if (!excluded(k))
                ui.targets.push_back(k);
        int count = max(1, (int(ui.targets.size()) + 7) / 8);
        managePage = clamp(managePage, 0, count - 1);
        caption(glass::busy ? L"正在检查本地图标…" : L"点击项目编辑图标。自动修复保留手动设置的图标。", 120);
        if (ui.targets.empty())
            caption(L"暂无待处理项目", 203);
        for (int i = 0; i < 8 && 8 * managePage + i < int(ui.targets.size()); ++i) {
            auto &k = ui.targets[8 * managePage + i];
            float y = 173 + i * 52.f;
            group(y - 23, 46);
            row(500 + i, y, cat.name(k), qualityIssues.at(k));
        }
        button(6, 509, 614, 177, L"重新检测与修复", true);
        if (count > 1) {
            button(238, 310, 614, 119, L"上一页");
            button(239, 708, 614, 119, L"下一页");
        }
    } else if (hub == 16) {
        group(108, 61);
        parameter(Dock, 138);
        caption(L"显示方式", 209);
        choices(270, opt[BarMode], 255, {L"启动台内", L"常驻桌面", L"智能隐藏"});
        choices(277, opt[Side], 319, {L"底部", L"左侧", L"右侧"});
        choices(274, opt[BarPosition], 376,
                opt[Side] ? Keys{L"靠上", L"居中", L"靠下"} : Keys{L"靠左", L"居中", L"靠右"});
        group(418, 121);
        parameter(BarSize, 448);
        parameter(BarZoom, 508);
        caption(L"拖动底座空白处调整位置。智能模式靠近停靠边缘时展开。", 574);
        caption(L"悬停查看窗口，滚轮切换。按住 Shift 点击可另行启动。", 615);
    } else if (hub == 17) {
        group(114, 186);
        row(281, 147, L"记录常用和最近搜索", historyOn ? L"开启" : L"关闭");
        row(283, 206, L"清空搜索记录", to_wstring(recentQueries.size()) + L" 条");
        row(282, 265, L"使用 Windows 本地索引",
            !windowsOn        ? L"关闭"
            : systemFiles < 0 ? L"检查中或不可用"
                              : to_wstring(systemFiles) + L" 个项目");
        group(316, 161);
        parameter(Content, 354);
        parameter(UsageRank, 416);
        group(491,70);
        row(730,526,L"文件搜索与预览",diskSearch&&sources.drives?L"全盘索引":L"已关闭");
        group(576, 66);
        row(285, 608, L"创意工作流", L"应用与工程");
    } else if (hub>=30) {
#include "center_view90.inl"
    } else if (hub == 29) {
#include "perf_view77.inl"
    } else if (hub == 28) {
        group(109,122);
        row(731,140,L"本机文件索引",diskSearch?L"开启":L"关闭");
        auto status60=!sources.drives?L"全盘扫描已关闭":!files60?L"已关闭":pausedWalk?L"已暂停":files60->building?L"建立中":files60->degraded?L"定期核对":L"增量监测";
        wstring disks;
        if(files60)for(auto &d:files60->scope.roots)disks+=d.root_name().wstring()+L"  ";
        row(471,197,disks.empty()?L"索引状态":disks,wstring(status60)+(files60?L"    "+to_wstring(files60->count.load())+L" 项":L""),false);
        choices(732,fileMode,273,{L"节能",L"均衡",L"极速"});
        caption(!sources.drives?L"请先在应用来源中开启全盘扫描。":fileMode==2?L"内存充足时预读，最多 8 个查询线程，会增加内存使用。":fileMode==0?L"单线程检索，降低搜索时的 CPU 占用。":L"按需读取本地索引，最多使用 7 个查询线程。",318);
        group(351,117);
        row(735,381,L"联动已运行的 Everything",linkEverything?L"开启":L"关闭");
        row(736,437,L"自动静音预览视频",autoVideo?L"开启":L"关闭");
        caption(L"联动仅向本机 Everything 发送普通文件名查询。",500);
        caption(L"试试  昨天下载的图片  ·  最近7天 视频  ·  ext:pdf",534);
        button(737,374,603,253,L"重新建立索引");
        button(738,642,603,253,L"排除目录");
    } else if (hub == 19) {
        choices(520, flowSlot, 134, {L"工作流 1", L"工作流 2", L"工作流 3"});
        caption(candidateApp.empty() ? L"右键应用可加入此处。搜索 >工作流 1 可一次打开整组。"
                                     : L"待添加    " + cat.name(candidateApp),
                188);
        auto &v = flows[flowSlot];
        if (v.empty())
            caption(L"还没有项目。可添加应用、收藏或本地工程文件。", 282);
        for (int j = 0; j < int(v.size()); ++j) {
            auto val = v[j].substr(1);
            bool app = v[j][0] == 'A';
            if (app && excluded(val))
                continue;
            float y = 242 + j * 49.f;
            group(y - 22, 44);
            row(530 + j, y, app ? cat.name(val) : fs::path(val).filename().wstring(), L"移除");
        }
        button(523, 376, 561, 255, candidateApp.empty() ? L"添加收藏应用" : L"添加所选应用");
        button(524, 642, 561, 254, L"添加工程文件");
        button(525, 508, 622, 520, L"运行工作流 " + to_wstring(flowSlot + 1), true);
    } else if (hub == 10) {
        auto groups = proposed();
        int n = 0;
        caption(L"只整理散放的应用。已有文件夹与未识别的应用保留。", 120);
        for (auto &[name, keys] : groups) {
            float y = 178 + 58.f * n++;
            group(y - 26, 52);
            r.caption(name, 264, y, 195, 16, a, 540, 0xffffff, -1);
            for (int i = 0; i < min(5, int(keys.size())); i++)
                r.icon(cat.apps.at(keys[i]), 470 + i * 40.f, y, 32, a);
            r.caption(to_wstring(keys.size()) + L" 个", 748, y, 90, 15, a * .85f, 500, 0xffffff, 1);
        }
        if (n)
            button(225, 510, 617, 526, L"确认整理", true);
        else
            caption(L"当前没有可整理的应用", 198);
    } else {
        Keys keys = hub == 11   ? Keys(hidden.begin(), hidden.end())
                    : hub == 12 ? review()
                    : hub == 22 ? Keys(filtered.begin(), filtered.end())
                    : hub == 23 ? sources.dirs
                                : pins;
        if (hub != 23)
            erase_if(keys, [&](auto &key) {
                return broken.contains(key) || !cat.apps.contains(key) || (hub == 22 && hidden.contains(key));
            });
        if (hub == 22)
            stable_partition(keys.begin(), keys.end(), [&](auto &k) { return folded.contains(k); });
        ui.targets = keys;
        int count = max(1, (int(keys.size()) + 7) / 8);
        managePage = clamp(managePage, 0, count - 1);
        if (hub == 23) {
            r.caption(L"扫描本级和下两级的程序与快捷方式。", 249, 120, 373, 15, a * .8f, 480, 0xffffff, -1);
            button(553, 704, 120, 126, L"添加目录", true);
        } else
            caption(hub == 22   ? L"右侧为过滤原因。点击单个应用可恢复，后续扫描会保留。"
                    : hub == 12 ? L"重复入口已自动隐藏。下方为疑似旧版，点击可隐藏。"
                    : hub == 13 ? L"点击取消固定。应用仍可能出现在最近使用中。"
                                : L"点击恢复显示。失效应用在路径恢复后才会出现。",
                    120);
        for (int j = 0; j < 8 && j + managePage * 8 < int(keys.size()); j++) {
            auto &k = keys[j + managePage * 8];
            float y = 179 + j * 53.f;
            group(y - 24, 48);
            if (hub == 23) {
                row(500 + j, y, k.size() > 36 ? L"…" + k.substr(k.size() - 35) : k, L"移除目录");
            } else if (hub == 22) {
                if (stacked.contains(k)) {
                    row(500 + j, y, displayName(k), L"其他版本 · 恢复");
                    continue;
                }
                if (folded.contains(k)) {
                    row(500 + j, y, cat.name(k), L"重复入口 · 恢复");
                    continue;
                }
                auto reason = sources.reason(k, cat.apps.at(k), cat.rules.at(k));
                wstring why = reason == library::Drive       ? L"本地磁盘"
                              : reason == library::Companion ? L"可能是辅助程序"
                                                             : L"目录已移除";
                for (int i = 0; i < int(size(library::sourceNames)); i++)
                    if (reason & (1u << i))
                        why = library::sourceNames[i];
                row(500 + j, y, cat.name(k), why);
            } else
                row(500 + j, y, cat.name(k), hub == 11 ? L"恢复" : hub == 12 ? L"隐藏" : L"取消固定");
        }
        if (keys.empty())
            caption(L"暂无项目", 195);
        if (count > 1) {
            button(238, 312, 618, 115, L"上一页");
            button(239, 707, 618, 115, L"下一页");
            r.caption(to_wstring(managePage + 1) + L" / " + to_wstring(count), 509, 618, 200, 15, a);
        }
    }
    r.dc->SetTransform(base);
}

void setOption(int i, int v, bool saveNow = true) {
    if (i < 0 || i >= OptionCount)
        return;
    auto m = options[i];
    auto old = opt[i];
    opt[i] = clamp(v, m.low, m.high);
    if (old != opt[i]) {
        if (m.high == 1) {
            if (reduced)
                knobs[i].set(float(opt[i]));
            else
                animate(knobs[i], float(opt[i]), .35f, 4);
        }
        if (i >= Bounce && i <= Zoom && !reduced) {
            demoLift.set(1.7f);
            animate(demoLift, 0, .46f, 4);
        }
        if (i == Content) {
            index.textFiles.clear();
            if (opt[i]) {
                if (scanning.valid())
                    rescanProject = true;
                else
                    scanAsync(false);
            }
        }
        if (i == UsageRank) {
            if (opt[i])
                index.loadHours();
            else
                index.hours.clear();
        }
        if (i == LocalAI) {
            glass::automaticAI = !!opt[i];
            generation++;
            r.icons.clear();
            r.atlas.clear();
        }
        if (i == Schedule || i == LinkDesktop) {
            if (opt[i]) {
                int other = i == Schedule ? LinkDesktop : Schedule;
                opt[other] = 0;
                knobs[other].set(0);
            }
            systemLight();
            r.wallpaper(wallStyle());
        }
        if (i == Dock) {
            rebuildDock();
            updateRunning();
        }
        if (i == Side || i == BarSize)
            rebuildDock();
        if (i == Rows) {
            page.set(0);
            clearHover();
        }
        if (i == Roundness) {
            generation++;
            r.icons.clear();
        }
        r.blurReady = false;
        invalidateLayer(.12f);
    }
    if (saveNow)
        tuning(true);
}
void scrub(P p) {
    if (!ui.settings() || ui.pressed < 400 || ui.pressed >= 400 + OptionCount)
        return;
    int i = ui.pressed - 400;
    auto m = options[i];
    int steps = (m.high - m.low) / m.step;
    setOption(i, m.low + m.step * int(round(steps * clamp1((p.x - ui.frame.left - 426) / 164))), false);
}
void hubAction(int id) {
    if (id>=750 && id<=763) {deskOption(id);return;}
    if(id>=800){action90(id);return;}
    if (id == 739) {
        setHub(29);
        return;
    }
    if (id == 740) {
        anticipate = !anticipate;
        animate(forecastSwitch, float(anticipate), .27f, 4);
        saveFinder();
        return;
    }
    if (id >= 732 && id <= 734) {
        speedProfile(id - 732);
        return;
    }
    if (id >= 730 && id <= 738) {
        if (id == 730 || id == 738) {
            setHub(id == 730 ? 28 : 25);
            return;
        }
        if (id == 731)
            diskSearch = !diskSearch;
        if (id == 735)
            linkEverything = !linkEverything;
        if (id == 736)
            autoVideo = !autoVideo;
        if (!test) {
            saveFinder();
            if (id == 737 && !files60)
                notice(L"请先开启全盘扫描及文件索引");
            else if (id == 731 || id == 737)
                restartFiles(id == 737);
        }
        return;
    }
    if (id == 667) {
        if (!test)
            ShellExecuteW(win, L"open", L"https://open-meteo.com/en/terms", nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (id >= 660 && id <= 666) {
        if (id < 664) {
            int n = id - 660;
            desktopCard.flags ^= 1 << n;
            animate(cardToggle[n], float((desktopCard.flags >> n) & 1), .35f, 4);
        } else if (id < 666) {
            constexpr int count = int(size(DesktopCard::cities));
            desktopCard.city = (desktopCard.city + count + (id == 664 ? -1 : 1)) % count;
        } else {
            desktopCard.positioned = false;
            desktopCard.x = desktopCard.y = 0;
        }
        if (id >= 663 && id <= 665) {
            desktopCard.pending = -1;
            desktopCard.weather.clear();
            desktopCard.due = id == 663 ? 0 : GetTickCount64() + 1300;
        }
        if (!test) {
            desktopCard.show();
            if (desk.hwnd) deskPlace();
            desktopCard.save();
        }
        return;
    }
    if (id == 640 || id == 641) {
        setHub(id == 640 ? 27 : 26);
        return;
    }
    if (id >= 650 && id <= 654) {
        setOption(Tint, id - 650);
        return;
    }
    if (id == 655) {
        for (auto f : finishFields)
            setOption(f, options[f].initial, false);
        tuning(true);
        return;
    }
    if ((id >= 600 && id < 640) || (id >= 670 && id < 677)) {
        managerAction(id);
        return;
    }
    if (id == 568) {
        auto next = sources;
        next.drives = !next.drives;
        changeSources(move(next));
        return;
    }
    if (id >= 560 && id < 560 + int(size(library::sourceNames))) {
        auto next = sources;
        next.enabled ^= 1u << (id - 560);
        changeSources(move(next));
        return;
    }
    if (id >= 540 && id <= 546) {
        updateAction(id);
        return;
    }
    if (id == 285) {
        candidateApp.clear();
        setHub(19);
        return;
    }
    if (id >= 520 && id <= 522) {
        flowSlot = id - 520;
        return;
    }
    if (id == 523) {
        if (candidateApp.empty()) {
            if (pins.empty())
                notice(L"请先收藏应用或右键选择「加入工作流」");
            for (auto &k : pins)
                if (!excluded(k))
                    addFlow(L"A" + k);
        } else
            addFlow(L"A" + candidateApp);
        return;
    }
    if (id == 524) {
        chooseFlowFile();
        return;
    }
    if (id == 525) {
        runFlow(flowSlot);
        return;
    }
    if (id >= 530 && id <= 535) {
        auto &v = flows[flowSlot];
        if (id - 530 < int(v.size()))
            v.erase(v.begin() + id - 530);
        saveFlows();
        return;
    }
    if (id == 284) {
        setHub(18);
        return;
    }
    if (id >= 287 && id <= 289) {
        applyTheme(presets[id - 287 + 3]);
        return;
    }
    if (id == 290 || id == 291) {
        transfer(id == 291, true);
        return;
    }
    if (id == 292) {
        applyTheme(beforeTheme, split(beforeLayout, '\t'));
        return;
    }
    if (id >= 293 && id <= 295) {
        setSlot = id - 292;
        inspectPack();
        return;
    }
    if (id == 296) {
        iconPack();
        return;
    }
    if (id == 297) {
        if (packCounts[setSlot])
            selectPack(setSlot);
        else
            notice(L"请先添加图标");
        return;
    }
    if (id == 298) {
        selectPack(0);
        return;
    }
    if (id >= 250 && id <= 252) {
        setOption(Material, id - 250);
        return;
    }
    if (id >= 253 && id <= 256) {
        setHub(id - 253 + 14);
        return;
    }
    if (id >= 260 && id <= 262) {
        applyTheme(presets[id - 260]);
        return;
    }
    if (id >= 263 && id <= 265) {
        myThemes[id - 263] = finishData();
        saveThemes();
        notice(L"已保存当前主题");
        return;
    }
    if (id >= 266 && id <= 268) {
        applyTheme(myThemes[id - 266]);
        return;
    }
    if (id >= 270 && id <= 272) {
        setOption(BarMode, id - 270);
        if (!opt[Dock])
            setOption(Dock, 1);
        return;
    }
    if (id >= 277 && id <= 279) {
        setOption(Side, id - 277);
        rebuildDock();
        return;
    }
    if (id >= 274 && id <= 276) {
        setOption(BarPosition, id - 274);
        return;
    }
    if (id >= 281 && id <= 283) {
        updateSearch(id);
        return;
    }
    if (id >= 200 && id < 210) {
        setHub(id - 200);
        return;
    }
    if (id >= 300 && id < 300 + 2 * OptionCount) {
        int i = (id - 300) / 2;
        auto m = options[i];
        setOption(i, m.high == 1 ? !opt[i] : opt[i] + m.step * (id % 2 ? 1 : -1));
        return;
    }
    if (id >= 500 && id < 508) {
        int j = id - 500 + 8 * managePage;
        if (j < int(ui.targets.size())) {
            auto k = ui.targets[j];
            if (hub == 23) {
                auto next = sources;
                erase(next.dirs, k);
                changeSources(move(next), true);
                return;
            }
            if (hub == 15) {
                editCurrent(k);
                return;
            }
            if (hub == 13)
                pin(k, false);
            else
                conceal(k, hub == 12);
            invalidateLayer();
        }
        return;
    }
    if (id >= 230 && id <= 232) {
        recording = id - 230;
        return;
    }
    switch (id) {
    case 550:
    case 551:
    case 552:
        setHub(21 + id - 550);
        break;
    case 553:
        pickDirectory(false, true);
        break;
    case 240:
    case 241:
        pickDirectory(id == 241);
        break;
    case 220:
        opt = defaults();
        glass::automaticAI = false;
        theme = 0;
        r.theme = 0;
        style = 2;
        mode = 0;
        columns = 7;
        iconMode = 0;
        page.set(0);
        generation++;
        r.icons.clear();
        r.wallpaper(wallStyle());
        prefs(true);
        tuning(true);
        rebuildDock();
        for (int j = 0; j < OptionCount; j++)
            knobs[j].set(float(opt[j]));
        ui.selection[4].set(0);
        ui.selection[1].set(1);
        ui.selection[2].set(0);
        ui.selection[3].set(0);
        invalidateLayer();
        notice(L"已恢复初始外观、布局参数和交互偏好");
        break;
    case 226:
        setHub(hub==45?wakePage(editingWake):hub>=42?5:hub==41?32:hub==40?37:hub==38?3:(hub==37||hub==39)?33:hub>30?30:hub==30?0:hub==28?17:hub == 23 || hub == 25 ? 21 : section(hub));
        break;
    case 221:
        setHub(10);
        break;
    case 222:
        setHub(11);
        break;
    case 223:
        setHub(13);
        break;
    case 224:
        setHub(12);
        break;
    case 225:
        categorize();
        break;
    case 233:
        changeStartup();
        break;
    case 234:
        if (!test)
            notice(cat.save(profile + L"manual.tsv") ? L"当前布局已备份" : L"备份失败");
        break;
    case 235:
        if (!test)
            notice(restoreLayout(dataDir / (profile + L"manual.tsv")) ? L"已恢复备份，按 Ctrl + Z 可撤销"
                                                                      : L"没有可用的布局备份");
        break;
    case 236:
    case 237:
        transfer(id == 236);
        break;
    case 238:
        managePage = max(0, managePage - 1);
        break;
    case 239:
        managePage++;
        break;
    }
}
