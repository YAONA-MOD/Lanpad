if (hub == 30) {
    caption(L"打开全局搜索，输入下方任意功能名也可以直达", 116);
    const wchar_t *titles[] = {L"智能工作区", L"文件中转站", L"灵动岛与剪贴板",
                               L"外观与社区", L"本地扩展",   L"窗口管理"};
    const wchar_t *tips[] = {L"窗口布局与工程一起恢复", L"整理、打包、转换图片",   L"正在播放与临时文本",
                             L"分享主题和图标包",       L"只调用已授权的内置指令", L"分屏、居中与跨屏移动"};
    const wchar_t glyphs[] = {0xe8a7, 0xe8b7, 0xe916, 0xe790, 0xe945, 0xe7f4};
    for (int j = 0; j < 6; j++) {
        int id = 801 + j;
        float x = 373 + 272 * (j % 2), y = 202 + 131 * (j / 2);
        auto b = centered(x, y, 256, 115);
        bool hot = zone(id, b);
        y += downAmount(id);
        b = centered(x, y, 256, 115);
        r.gradient(b, 20, tabColors[j], 0x122342, a * (hot ? .37f : .20f), a * .39f, true);
        r.roundBox(b, 20, 0xffffff, a * (hot ? .36f : .16f), .9f);
        r.roundBox(centered(x - 86, y - 14, 43, 43), 14, tabColors[j], a * .87f);
        r.symbol(glyphs[j], x - 86, y - 14, 22, a);
        r.caption(titles[j], x - 51, y - 14, 145, 18, a, 600, 0xffffff, -1);
        r.symbol(0xe76c, x + 103, y - 14, 12, a * .72f);
        r.caption(tips[j], x - 104, y + 28, 220, 14, a * .78f, 450, 0xffffff, -1);
    }
    group(554, 60);
    row(739, 584, L"性能与资源", L"查看实时状态");
    caption(L"最近使用的文件与剪贴板内容仅在本机处理", 640);
} else if (hub == 31) {
    choices(812, slot90, 131, {L"工作区 1", L"工作区 2", L"工作区 3"});
    auto &d = desks90[slot90];
    group(176, 213);
    row(471, 207, L"上次保存",
        d.saved ? to_wstring(d.layout.size()) + L" 个窗口  ·  " + to_wstring(d.favorites.size()) + L" 项收藏"
                : L"尚未保存",
        false);
    row(810, 258, L"保存当前布局与 Dock 收藏");
    row(811, 308, L"恢复窗口并打开同组工程");
    row(815, 358, L"编辑关联工作流", to_wstring(flows[slot90].size()) + L" 项");
    caption(L"仅记录已识别应用的窗口位置，最多 16 个。不会保存文档内容。", 420);
    caption(L"缺少屏幕时自动移回可用区域。恢复前可查看待打开的项目。", 452);
    button(816, 349, 520, 208, L"清除这组布局");
} else if (hub == 41) {
    row(870 + notch::Options::FileJobs, 129, L"文件暂存与进度",
        islandOptions[notch::Options::FileJobs] ? L"开启" : L"关闭");
    group(163,336);
    const wchar_t *names[] = {L"拖入时展开接收提示", L"悬停自动展开文件列表", L"成功拖出后移除暂存项",
                              L"收起时显示数量", L"清空后自动隐藏", L"退出后保留暂存路径"};
    for (int i=0;i<notch::ShelfOptions::Count;++i) {
        float y=191.f+56*i;
        auto hot=zone(931+i,centered(509,y,514,48));
        if(hot)r.roundBox(centered(509,y,514,48),13,0xffffff,.08f*a);
        r.caption(names[i],265,y,375,17,a,490,0xffffff,-1);
        toggleGlass(y,float(shelfOptions.flags[i]),hot);
    }
    caption(islandOn90 ? L"全屏游戏或演示时，文件入口跟随灵动岛隐藏。" : L"请先在「灵动岛与剪贴板」开启桌面灵动岛。", 535);
    caption(L"移除和清空只影响列表。拖出始终按复制操作，原文件留在原处。", 570);
    caption(L"打包后在首个文件旁生成 Lanpad.zip，跳过同名文件。", 605);
} else if (hub == 32) {
    auto n = int(shelf90.size());
    managePage = clamp(managePage, 0, max(0, (n - 1) / 6));
    r.caption(L"共 " + to_wstring(n) + L" / 64 项  ·  点击条目移除",252,119,360,15,a*.8f,450,0xffffff,-1);
    button(930,700,119,134,L"岛上中转设置");
    group(146, 306);
    if (!n) {
        r.symbol(0xe8b7, 509, 253, 42, a * .65f);
        r.caption(L"从搜索结果右键加入，或点击下方的「加入文件」", 509, 318, 480, 16, a * .78f);
    }
    for (int j = 0; j < 6 && j + managePage * 6 < n; j++) {
        auto f = fs::path(shelf90[j + managePage * 6]);
        row(880 + j, 173 + 50 * j, f.filename().wstring(), f.parent_path().filename().wstring());
    }
    button(820, 302, 483, 114, L"加入文件", true);
    button(821, 423, 483, 107, L"清空");
    button(828, 582, 483, 116, L"上一页");
    button(829, 712, 483, 116, L"下一页");
    choices(822, -1, 533, {L"复制路径", L"复制文件", L"打包 ZIP"});
    choices(825, -1, 583, {L"转 PNG", L"转 WebP", L"批量重命名"});
    caption(task90.valid() ? L"后台处理中…" : L"转换输出到原目录，跳过同名文件。WebP 需自选 FFmpeg。", 633);
} else if (hub == 33) {
    group(105, 150);
    row(830, 132, L"桌面灵动岛", islandOn90 ? L"开启" : L"关闭");
    row(807, 180, L"上岛内容", L"活动、提醒与隐私");
    row(809, 228, L"音乐与歌词", playing::names[musicOptions.preferred]);
    group(264, 112);
    row(831, 295, L"记录最近 20 条纯文本", listening90 ? L"开启" : L"关闭");
    row(832, 345, L"清除临时剪贴板记录", to_wstring(clips90.size()) + L" 条");
    caption(L"搜索「剪贴板」查看，回车重新复制。关闭开关或退出时清除。", 396);
    group(418, 112);
    row(834, 448, L"专注 25 分钟", timer90 ? L"停止" : L"开始");
    row(833, 498, L"根据本次使用顺序建议下一应用",
        predict90 ? (historyOn ? L"开启" : L"需开启搜索记录") : L"关闭");
    choices(866, -1, 588, {L"颜色选择器", L"截图", L"计算器"});
} else if (hub == 39) {
    auto &o = musicOptions;
    wstring info = L"开启桌面灵动岛和「正在播放」后生效";
    if (islandOn90 && islandOptions[notch::Options::Media]) {
        info = L"等待播放 · 点击首选播放器切换，暂停后自动跟随其他音乐";
        if (island && island->track.available)
            info = L"当前播放 · " + notch::Island::sourceName(island->track.source) +
                   (island->track.bridge ? L" · 兼容模式" : L" · 系统媒体");
    }
    caption(info, 111);
    group(136, 192);
    group(342, 192);
    row(900, 162, L"首选播放器", playing::names[o.preferred]);
    auto musicToggle = [&](int id, float y, const wchar_t *label, bool on) {
        bool hot = zone(id, centered(509, y, 514, 44));
        if (hot)
            r.roundBox(centered(509, y, 514, 44), 12, 0xffffff, .085f * a);
        r.caption(label, 265, y, 417, 16, a, 500, 0xffffff, -1);
        toggleGlass(y, float(on), hot);
    };
    musicToggle(901, 209, L"同时播放时优先音乐软件", o.musicFirst);
    musicToggle(902, 255, L"允许浏览器媒体上岛", o.web);
    musicToggle(903, 301, L"兼容模式 · 读取播放器窗口和播放栏", o.bridge);
    musicToggle(904, 369, L"联网匹配歌词 · 向 LRCLIB 发送歌名和歌手", o.online);
    musicToggle(905, 415, L"收起时显示当前歌词", o.compact);
    musicToggle(906, 461, L"逐字高亮 · 需要逐字时间标记", o.word);
    musicToggle(907, 507, L"显示同一时间的译文", o.translation);
    r.caption(L"歌词偏移", 265, 570, 100, 16, a, 500, 0xffffff, -1);
    button(908, 431, 570, 112, L"延后 0.2 秒");
    button(909, 567, 570, 132, (o.offset > 0 ? L"+" : wstring()) + to_wstring(o.offset) + L" ms · 重置");
    button(910, 702, 570, 112, L"提前 0.2 秒");
    caption(L"右键歌词按钮选择本地 LRC。没有时间进度时，可用滚轮浏览歌词。", 620);
    caption(L"本地歌词优先。歌曲不匹配或网络不可用时，仍可使用播放控制。", 649);
} else if (hub == 40) {
#include "devices_view.inl"
} else if (hub == 37) {
    r.caption(islandOn90 ? L"选择顶部显示的活动和提醒" : L"选好内容后，返回开启灵动岛",
              252, 110, 229, 15, a * .75f, 480, 0xffffff, -1);
    auto devices = centered(550, 110, 120, 32);
    bool devicesHot = zone(912, devices);
    r.roundBox(devices, 11, 0xffffff, a * (devicesHot ? .20f : .095f));
    r.roundBox(devices, 11, 0xffffff, a * (devicesHot ? .34f : .13f), .9f);
    r.caption(L"设备中心", 550, 110 + downAmount(912), 110, 15, a, 470);
    auto enhance = centered(693, 110, 146, 32);
    bool airHot = zone(911, enhance);
    r.roundBox(enhance, 11, 0xffffff, a * (airHot ? .20f : .095f));
    r.roundBox(enhance, 11, 0xffffff, a * (airHot ? .34f : .13f), .9f);
    r.caption(L"AirPods 增强", 693, 110 + downAmount(911), 136, 15, a, 470);
    const wchar_t *labels[] = {L"正在播放",     L"文件暂存与进度",          L"专注计时",           L"会议提醒",
                               L"音量和亮度",   L"系统状态",          L"在顶边显示会议标题", L"微信消息提醒",
                               L"Windows 通知", L"蓝牙电量与 AirPods"};
    const wchar_t *notes[] = {L"跟随正在播放的媒体，暂停后短暂保留控制。",
                              L"拖到岛上暂存本机文件，显示更新、压缩和转换进度。",
                              L"离开效率中心后，查看本轮专注剩余时间。",
                              L"提前 15 分钟显示，提前 5 分钟和开始时提醒。",
                              L"仅在数值改变时短暂显示，连续调节合并为一条。",
                              L"短暂显示电源、音频输出、大写锁定和勿扰状态。",
                              L"关闭后，主动打开周历或活动列表才能看到标题。",
                              L"微信闪动时只提示有新消息，点击回到微信。",
                              noticePending ? L"正在等待 Windows 授权，再次点击可取消。"
                              : island && islandOptions[notch::Options::Notifications] &&
                                      island->notificationStatus != notices::Access::Allowed
                                  ? L"通知访问不可用，请检查系统权限后重新开启。"
                                  : L"仅提示应用名或条数，点击打开通知中心。微信单独设置。",
                              L"右键查看电量，点 AirPods 电量卡可查看聆听模式。"};
    static_assert(size(labels) == notch::Options::Count && size(notes) == size(labels));
    group(136, 204);
    group(348, 154);
    group(510, 154);
    for (int i = 0; i < notch::Options::Count; ++i) {
        int id = 870 + i;
        float y = 163 + i * 50 + (i >= 4 ? 12 : 0) + (i >= 7 ? 12 : 0);
        auto target = centered(509, y, 514, 48);
        bool hot = zone(id, target);
        if (hot)
            r.roundBox(target, 13, 0xffffff, .085f * a);
        r.caption(labels[i], 265, y - 10, 409, 17, a, 520, 0xffffff, -1);
        r.caption(notes[i], 265, y + 12, 409, 14, a * .73f, 420, 0xffffff, -1);
        toggleGlass(y, islandSwitch[i].value(t), hot);
    }
} else if (hub == 34) {
    group(110, 267);
    row(844, 142, L"玻璃与色彩");
    row(842, 193, L"图标包与增强");
    row(840, 244, L"导入主题");
    row(841, 295, L"导出当前主题");
    row(843, 346, L"社区资源与反馈", L"官网");
    caption(L"主题文件不包含搜索历史、剪贴板或工作区记录。", 411);
} else if (hub == 35) {
    caption(L"只接受本地 .lanplugin 快捷指令，每次调用前确认权限", 119);
    group(148, 330);
    for (int j = 0; j < int(plugins90.size()); j++)
        row(850 + j, 181 + j * 52, fs::path(plugins90[j]).stem().wstring(), L"运行");
    if (plugins90.empty())
        r.caption(L"还没有添加快捷指令", 509, 307, 425, 16, a * .75f);
    button(846, 329, 529, 168, L"添加指令", true);
    button(847, 510, 529, 168, L"全部移除");
    button(843, 690, 529, 162, L"浏览示例");
    caption(L"可在全局搜索输入指令名称。禁止执行脚本和外部命令。", 589);
} else if (hub == 36) {
    caption(L"调整唤醒启动台之前的可缩放窗口", 120);
    group(150, 215);
    row(860, 181, L"左半屏");
    row(861, 231, L"右半屏");
    row(862, 281, L"窗口居中");
    row(863, 331, L"移动到下一屏", to_wstring(screens.size()) + L" 块屏幕");
    group(395, 116);
    row(865, 426, L"本机可用空间");
    row(864, 479, L"关闭所有浏览器", L"需要确认");
}
