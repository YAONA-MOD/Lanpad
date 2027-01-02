wstring deskMonitorLabel() const {
    if (deskOpt.display.empty())
        return L"主显示器";
    for (size_t i = 0; i < screens.size(); ++i)
        if (deskOpt.display == screens[i].szDevice)
            return L"显示器 " + to_wstring(i + 1);
    return L"已断开 · 主显示器";
}
void deskOption(int id) {
    if (id == 750) {
        detectScreens();
        setHub(38);
        return;
    }
    if (id == 751) {
        changeStartup();
        return;
    }
    if (id == 752) {
        if (deskOpt.enabled) {
            deskPause();
            hide();
        } else
            notice(L"请先开启桌面模式");
        return;
    }
    auto old = deskOpt;
    bool wasPaused = desk.paused;
    bool restart = false;
    if (id == 753) {
        deskOpt.enabled = !deskOpt.enabled;
        desk.paused = false;
        restart = true;
    }
    if (id == 754) {
        if (!deskOpt.independent && !test && lines(dataDir / deskOrder).empty()) {
            auto &src = desk.hwnd ? desk.layout : cat;
            if (!src.save(deskOrder)) {
                notice(L"无法保存独立布局");
                return;
            }
        }
        deskOpt.independent = !deskOpt.independent;
        notice(deskOpt.independent ? L"独立布局 · 拖动图标只更改桌面" : L"跟随启动台 · 拖动会同步修改排列");
    }
    if (id == 755) {
        int next = 0;
        if (!deskOpt.display.empty()) {
            while (next < int(screens.size()) && deskOpt.display != screens[next].szDevice)
                ++next;
            ++next;
        }
        deskOpt.display = next < int(screens.size()) ? screens[next].szDevice : L"";
        restart = true;
    }
    if (id == 756)
        deskOpt.single = !deskOpt.single;
    if (id == 757)
        deskOpt.doubleBlank = !deskOpt.doubleBlank;
    if (id == 758)
        deskOpt.search = !deskOpt.search;
    if (id == 759)
        deskOpt.dots = !deskOpt.dots;
    if (id == 760)
        deskOpt.files = (deskOpt.files + 1) % 3;
    if (id == 761)
        deskOpt.size = (deskOpt.size + 1) % 3;
    if (id == 762) {
        deskOpt.blur = (deskOpt.blur + 1) % 3;
        restart = true;
    }
    if (id == 763)
        deskOpt.omitted.clear();
    if (!test && !deskOpt.save()) {
        deskOpt = move(old);
        desk.paused = wasPaused;
        notice(L"桌面设置无法保存");
        return;
    }
    if (id == 763) {
        desk.undo.clear();
        notice(L"已恢复仅在桌面隐藏的应用");
    }
    if (restart) {
        if (!desktopStart() && id == 753) {
            deskOpt.enabled = false;
            deskOpt.save();
        } else if (id == 753 && deskOpt.enabled)
            notice(L"收起启动台即可查看 · 托盘可切回 Windows 桌面");
    } else if (desk.hwnd) {
        if (id == 760)
            deskWatch();
        desk.clean = false;
        desktopSync();
    }
}
