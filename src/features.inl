// 按显示器保存外观，收藏、别名、快捷键和应用可见性跨屏共享。
enum Options {
    LightPass,
    Blur,
    Refraction,
    TileScale,
    Roundness,
    Shade,
    Names,
    Rows,
    GapX,
    GapY,
    Bounce,
    Damping,
    Speed,
    Zoom,
    Wheel,
    Reverse,
    Threshold,
    Dock,
    Energy,
    Material,
    BarMode,
    BarSize,
    BarZoom,
    BarPosition,
    LinkDesktop,
    Side,
    AutoPalette,
    Schedule,
    LocalAI,
    Content,
    UsageRank,
    Tint, Gloss, Grain, Depth,
    OptionCount
};
struct Option {
    const wchar_t *title;
    int low, high, step, initial;
};
static constexpr Option options[] = {
    {L"透光度", 20, 85, 5, 55},      {L"背景模糊", 40, 160, 10, 100}, {L"边缘折射", 0, 180, 10, 100},
    {L"图标大小", 70, 125, 5, 100},  {L"圆角", 24, 50, 2, 24},        {L"投影", 0, 160, 10, 100},
    {L"显示名称", 0, 1, 1, 1},       {L"每页行数", 3, 6, 1, 4},       {L"水平间距", 75, 110, 5, 100},
    {L"垂直间距", 75, 115, 5, 100},  {L"弹性", 50, 150, 10, 100},     {L"阻尼", 70, 150, 10, 100},
    {L"播放速度", 60, 150, 10, 100}, {L"悬停放大", 0, 20, 1, 7},      {L"滚动灵敏度", 50, 200, 10, 100},
    {L"反向翻页", 0, 1, 1, 0},       {L"拖动阈值", 5, 30, 1, 10},     {L"悬浮 Dock", 0, 1, 1, 0},
    {L"后台节能", 0, 1, 1, 1},       {L"玻璃", 0, 2, 1, 2},           {L"显示方式", 0, 2, 1, 0},
    {L"图标尺寸", 40, 66, 2, 52},    {L"放大幅度", 0, 80, 5, 50},     {L"位置", 0, 2, 1, 1},
    {L"跟随系统明暗", 0, 1, 1, 0},   {L"停靠边缘", 0, 2, 1, 0},       {L"壁纸取色", 0, 1, 1, 0},
    {L"昼夜切换", 0, 1, 1, 0},       {L"本地 AI 超分", 0, 1, 1, 0},   {L"正文搜索", 0, 1, 1, 0},
    {L"分时排序", 0, 1, 1, 0},
    {L"色调",0,4,1,0},{L"边缘高光",20,160,10,100},{L"细腻颗粒",0,100,5,30},{L"玻璃厚度",60,160,10,110}};
static array<int, OptionCount> defaults() {
    array<int, OptionCount> a{};
    for (int i = 0; i < OptionCount; i++)
        a[i] = options[i].initial;
    return a;
}
array<int, OptionCount> opt = defaults();
Keys pins, recent, dockItems;
set<wstring> hidden, running;
library::Sources sources;
set<wstring> filtered, folded;
vector<Keys> alternatives;
library::duplicate::Targets shortcutTargets;
map<wstring,wstring> displayLabels;
wstring displayName(const wstring &key) const {
    auto label = displayLabels.find(key);
    return label == displayLabels.end() ? cat.name(key) : label->second;
}
bool organized(const wstring &key) const {
    return pinned(key) || index.aliases.contains(key) || index.commands.contains(key) ||
           any_of(cat.groups.begin(), cat.groups.end(), [&](auto &g) {
               return find(g.second.items.begin(), g.second.items.end(), key) != g.second.items.end();
           }) || any_of(flows.begin(), flows.end(), [&](auto &flow) {
               return find(flow.begin(), flow.end(), L"A" + key) != flow.end();
           });
}
// Apply after source filtering so a disabled or missing shortcut cannot shadow a valid copy.
void foldAlternatives(const Keys &keys) {
    Keys candidates;
    auto priority = [&](const wstring &k) {
        unsigned mask = cat.rules.contains(k) ? cat.rules.at(k) : 0;
        return organized(k) ? 0 : (mask & library::Drive) ? 6 : (mask & library::Registered) ? 5
            : cat.apps.at(k).packaged ? 4 : (mask & library::DesktopLink) ? 3
            : library::duplicate::baseName(cat.name(k)) != cat.name(k) ? 2 : 1;
    };
    for (auto &k : keys)
        if (cat.apps.contains(k) && !excluded(k) && !sources.shown.contains(k))
            candidates.push_back(k);
    if (candidates.size() < 2)
        return;
    auto &keep = *min_element(candidates.begin(), candidates.end(),
                              [&](auto &a, auto &b) { return priority(a) < priority(b); });
    for (auto &k : candidates)
        if (k != keep && !organized(k)) {
            folded.insert(k);
            filtered.insert(k);
        }
}
map<wstring, wstring> executables;
bool quick = false, aliasDialog = false;
P quickOffset{};
int hub = 0, managePage = 0, recording = -1;
Motion hubFocus, hubEnter, demoLift;
array<Motion, OptionCount> knobs;
map<wstring, Motion> wave;
wstring dockDown;
bool dockDragging = false;
int dockPinned = 0;
struct Binding {
    UINT mods, key;
    bool registered = false;
};
array<Binding, 3> bindings = {Binding{MOD_CONTROL | MOD_ALT, 'J'}, Binding{MOD_CONTROL | MOD_ALT, 'K'},
                              Binding{MOD_CONTROL | MOD_ALT, 'O'}};
wstring combination(int i) const {
    auto b = bindings[i];
    wstring s;
    if (b.mods & MOD_CONTROL)
        s += L"Ctrl + ";
    if (b.mods & MOD_ALT)
        s += L"Alt + ";
    if (b.mods & MOD_SHIFT)
        s += L"Shift + ";
    return s + wchar_t(b.key);
}
bool validBinding(UINT mods, UINT key) {
    return (mods & (MOD_CONTROL | MOD_ALT)) && !(mods & ~(MOD_CONTROL | MOD_ALT | MOD_SHIFT)) &&
           ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'));
}
bool saveShared() {
    if (test)
        return true;
    wstring body;
    for (auto &k : pins)
        body += L"P\t" + k + L"\n";
    for (auto &k : hidden)
        body += L"H\t" + k + L"\n";
    for (auto &k : recent)
        body += L"R\t" + k + L"\n";
    for (auto &[k, str] : index.commands)
        body += L"C\t" + k + L"\t" + str + L"\n";
    for (auto &[k, str] : index.aliases)
        body += L"A\t" + k + L"\t" + str + L"\n";
    for (int i = 0; i < 3; i++)
        body += L"K\t" + to_wstring(i) + L"\t" + to_wstring(bindings[i].mods) + L"\t" +
                to_wstring(bindings[i].key) + L"\n";
    if (atomicWrite(dataDir / L"personal.tsv", body))
        return true;
    notice(L"个人设置保存失败");
    return false;
}
void loadShared() {
    sources.load();
    for(auto &k:lines(dataDir/L"new-apps.tsv"))if(cat.apps.contains(k))newKeys.insert(k);
    auto configured = lines(dataDir / L"project.txt");
    if (!configured.empty())
        projectDir = configured.front();
    for (auto &row : lines(dataDir / L"personal.tsv")) {
        auto v = split(row, '\t');
        if (v.size() < 2)
            continue;
        if (v[0] == L"K" && v.size() == 4) {
            int i = _wtoi(v[1].c_str());
            UINT m = _wtoi(v[2].c_str()), k = _wtoi(v[3].c_str());
            if (i >= 0 && i <= 2 && validBinding(m, k))
                bindings[i] = {m, k};
            continue;
        }
        auto &k = v[1];
        if (!cat.apps.contains(k))
            continue;
        if (v[0] == L"C" && v.size() == 3)
            index.commands[k] = v[2];
        if (v[0] == L"A" && v.size() == 3)
            index.aliases[k] = v[2];
        if (v[0] == L"P" && pins.size() < 10 && find(pins.begin(), pins.end(), k) == pins.end())
            pins.push_back(k);
        if (v[0] == L"R" && recent.size() < 20)
            recent.push_back(k);
        if (v[0] == L"H")
            hidden.insert(k);
    }
}
void tuning(bool write) {
    if (write) {
        if (test)
            return;
        wstring s;
        for (auto v : opt)
            s += to_wstring(v) + L"\n";
        if (!atomicWrite(dataDir / (profile + L"tuning.txt"), s))
            notice(L"外观保存失败");
    } else {
        auto v = lines(dataDir / (profile + L"tuning.txt"));
        if (v.empty())
            v = lines(dataDir / L"tuning.txt");
        opt = defaults();
        for (int i = 0; i < min(int(v.size()), int(OptionCount)); i++)
            opt[i] = clamp(_wtoi(v[i].c_str()), options[i].low, options[i].high);
    }
}
void registerKeys() {
    for (int i = 0; i < 3; i++) {
        auto &b = bindings[i];
        b.registered = !!RegisterHotKey(win, i + 1, b.mods | MOD_NOREPEAT, b.key);
    }
    hotkey = bindings[0].registered;
}
void setBinding(UINT k) {
    if (k == VK_ESCAPE) {
        recording = -1;
        return;
    }
    if (k == VK_SHIFT || k == VK_MENU || k == VK_CONTROL)
        return;
    UINT m = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) | (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) |
             (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
    int i = recording;
    recording = -1;
    if (!validBinding(m, k)) {
        notice(L"请使用 Ctrl 或 Alt 搭配字母或数字");
        return;
    }
    auto &b = bindings[i];
    if (b.registered && b.mods == m && b.key == k)
        return;
    if (!test && b.registered)
        UnregisterHotKey(win, i + 1);
    if (test || RegisterHotKey(win, i + 1, m | MOD_NOREPEAT, k)) {
        b = {m, k, true};
        saveShared();
    } else {
        b.registered = !!RegisterHotKey(win, i + 1, b.mods | MOD_NOREPEAT, b.key);
        notice(L"快捷键冲突，已保留原设置");
    }
    hotkey = bindings[0].registered;
    if (!test) {
        tray(false);
        tray(true);
    }
}
static constexpr auto runPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
wstring startCommand() {
    return L"\"" + (home / L"Lanpad.exe").wstring() + L"\" --tray";
}
bool starts = false;
bool autoStart() {
    wchar_t buf[32768] = {};
    DWORD bytes = sizeof(buf);
    return RegGetValueW(HKEY_CURRENT_USER, runPath, L"Lanpad", RRF_RT_REG_SZ, nullptr, buf, &bytes) ==
               ERROR_SUCCESS &&
           startCommand() == buf;
}
void changeStartup() {
    if (test)
        return;
    auto cmd = startCommand();
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, runPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) ==
        ERROR_SUCCESS) {
        if (autoStart())
            RegDeleteValueW(key, L"Lanpad");
        else
            RegSetValueExW(key, L"Lanpad", 0, REG_SZ, (BYTE *)cmd.c_str(), DWORD((cmd.size() + 1) * 2));
        RegCloseKey(key);
    }
    bool enabled = autoStart();
    if (enabled == starts)
        notice(L"无法更改开机启动");
    starts = enabled;
}
bool excluded(const wstring &k) const {
    return broken.contains(k) || hidden.contains(k) || filtered.contains(k);
}
set<wstring> excludedKeys() const {
    auto ret = broken;
    ret.insert(hidden.begin(), hidden.end());
    ret.insert(filtered.begin(), filtered.end());
    return ret;
}
void applyFilters() {
    filtered.clear();
    folded.clear();
    // 老版本已经被用户整理、固定或配置过的入口，不因新增的辅助工具规则消失。
    set<wstring> legacy;
    for (auto &[k, mask] : cat.rules)
        if (mask & (library::Help | library::Maintenance | library::SystemTool))
            legacy.insert(k);
    for (auto &k : cat.discovered)
        legacy.erase(k);
    for (auto &[k, mask] : cat.rules) {
        if (!cat.apps.contains(k))
            continue;
        auto reason = sources.reason(k, cat.apps.at(k), mask);
        if (!reason)
            continue;
        if (legacy.contains(k) || reason == library::Companion) {
            error_code ec;
            if (organized(k) || (legacy.contains(k) && fs::exists(glass::custom(cat.apps.at(k)), ec)))
                continue;
        }
        filtered.insert(k);
    }
    for (auto &group : alternatives)
        foldAlternatives(group);
    buildFamilies();
}
bool changeSources(library::Sources next, bool rescan = false) {
    if (!test && !next.save()) {
        notice(L"无法保存应用筛选设置");
        return false;
    }
    auto previouslyFiltered = filtered;
    bool changedDisks = sources.drives != next.drives || sources.omitted!=next.omitted;
    sources = move(next);
    if (changedDisks) {
        watch.reset();pausedWalk=false;firstWalk=false;changedPaths={};syncWatcher();restartFiles();
        if (driveScan)
            driveScan->worker.request_stop();
        driveRequested = sources.drives;
        rescan |= sources.drives;
    }
    applyFilters();
    refreshVisible();
    if (win && !test) {
        for (auto &k : previouslyFiltered)
            if (!excluded(k))
                driveIcons.insert(k);
        if (!driveIcons.empty())
            SetTimer(win, driveTimer, 250, nullptr);
    }
    if (rescan) {
        if (scanning.valid())
            rescanProject = true;
        scanAsync(true);
    }
    return true;
}
bool pinned(const wstring &k) const {
    return find(pins.begin(), pins.end(), k) != pins.end();
}
void pin(const wstring &k, bool add) {
    if (!cat.apps.contains(k) || (add && excluded(k)))
        return;
    if (!add)
        erase(pins, k);
    else if (!pinned(k)) {
        if (pins.size() >= 10) {
            notice(L"最多固定 10 个应用");
            return;
        }
        pins.push_back(k);
    }
    saveShared();
    rebuildDock();
    notice(add ? L"已加入收藏" : L"已取消收藏");
}
void conceal(const wstring &k, bool hideItem) {
    if (!cat.apps.contains(k))
        return;
    if (!hideItem && filtered.contains(k)) {
        auto next = sources;
        next.shown.insert(k);
        if (!changeSources(move(next)))
            return;
        if (!hidden.contains(k)) {
            notice(L"已恢复显示，后续扫描将保留");
            return;
        }
    }
    if (hideItem)
        hidden.insert(k);
    else
        hidden.erase(k);
    saveShared();
    applyFilters();
    refreshVisible();
    rebuildDock();
    notice(hideItem ? L"已隐藏，可在设置的「应用管理」中恢复" : L"已恢复显示");
}
void recordLaunch(const wstring &k) {
    learn90(k);
    if(newKeys.erase(k))saveNew();
    erase(recent, k);
    recent.insert(recent.begin(), k);
    if (recent.size() > 20)
        recent.resize(20);
    index.rankTime = opt[UsageRank] != 0;
    index.record(k);
    saveShared();
}
map<wstring, Keys> proposed() {
    map<wstring, Keys> out;
    for (auto &k : cat.root)
        if (cat.apps.contains(k) && !excluded(k)) {
            auto tag = library::category(cat.name(k));
            if (tag != L"应用")
                out[tag].push_back(k);
        }
    return out;
}
void categorize() {
    auto groups = proposed();
    if (groups.empty()) {
        notice(L"没有可整理的应用");
        return;
    }
    for (auto &[tag, v] : groups) {
        wstring dest;
        for (auto &[id, g] : cat.groups)
            if (g.name == tag) {
                dest = id;
                break;
            }
        if (dest.empty())
            dest = cat.group(tag);
        for (auto &k : v) {
            cat.detach(k);
            cat.groups.at(dest).items.push_back(k);
        }
    }
    reset();
    save();
    notice(L"整理完成，按 Ctrl + Z 可撤销");
}
Keys review() {
    set<wstring> items;
    map<wstring, pair<int, wstring>> newest;
    for (auto &[k, app] : cat.apps) {
        if (excluded(k))
            continue;
        auto name = lower(app.name);
        auto n = name.find_last_not_of(L"0123456789.");
        if (n == wstring::npos || n + 1 == name.size() || !n || name[n] != ' ')
            continue;
        auto tail = name.substr(n + 1);
        int value = _wtoi(tail.c_str());
        if (value <= 0 || value > 99999)
            continue;
        int v = value * 1000;
        auto dot = tail.find(L'.');
        if (dot != wstring::npos)
            v += clamp(_wtoi(tail.substr(dot + 1).c_str()), 0, 999);
        auto &prev = newest[name.substr(0, n)];
        if (v > prev.first) {
            if (prev.first)
                items.insert(prev.second);
            prev = {v, k};
        } else if (v < prev.first)
            items.insert(k);
    }
    erase_if(items, [&](auto &k) { return excluded(k) || !cat.apps.contains(k); });
    return Keys(items.begin(), items.end());
}
bool restoreLayout(const fs::path &file) {
    error_code ec;
    if (fs::file_size(file, ec) > 4 * 1024 * 1024 || ec)
        return false;
    auto rows = lines(file);
    if (rows.empty())
        return false;
    set<wstring> used;
    Catalog loaded;
    loaded.apps = cat.apps;
    bool found = false;
    for (auto &row : rows) {
        auto v = split(row, L'\t');
        if (v.size() < 2 || v[1].empty() || !used.insert(v[1]).second)
            return false;
        if (v[0] == L"A" && v.size() == 2) {
            if (cat.apps.contains(v[1])) {
                loaded.root.push_back(v[1]);
                found = true;
            }
        } else if (v[0] == L"F" && (v.size() == 3 || v.size() == 4) && !cat.apps.contains(v[1]) &&
                   !v[2].empty() && v[2].size() <= 64) {
            auto &g = loaded.groups[v[1]];
            g.name = v[2];
            loaded.root.push_back(v[1]);
            if (v.size() == 4)
                for (auto &k : split(v[3], L'|')) {
                    if (!used.insert(k).second)
                        return false;
                    if (cat.apps.contains(k)) {
                        g.items.push_back(k);
                        found = true;
                    }
                }
        } else
            return false;
    }
    if (!found)
        return false;
    for (auto &[k, a] : cat.apps)
        if (!used.contains(k))
            loaded.root.push_back(k);
    cat.root = move(loaded.root);
    cat.groups = move(loaded.groups);
    reset();
    save();
    return true;
}
void transfer(bool exporting, bool appearance = false) {
    if (test)
        return;
    ComPtr<IFileDialog> dlg;
    if (FAILED(CoCreateInstance(exporting ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
        return;
    COMDLG_FILTERSPEC spec = {appearance ? L"岚 · 主题" : L"启动台布局",
                              appearance ? L"*.lantheme" : L"*.tsv"};
    dlg->SetFileTypes(1, &spec);
    dlg->SetDefaultExtension(appearance ? L"lantheme" : L"tsv");
    if (exporting)
        dlg->SetFileName(appearance ? L"Lanpad.lantheme" : L"Lanpad-layout.tsv");
    dlg->SetOptions(FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR |
                    (exporting ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
    menu = true;
    SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    auto hr = dlg->Show(win);
    SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    menu = false;
    t = now();
    ComPtr<IShellItem> result;
    PWSTR p = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dlg->GetResult(&result)) &&
        SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        fs::path dest = p;
        CoTaskMemFree(p);
        if (appearance) {
            error_code ec;
            if (exporting)
                notice(atomicWrite(dest, L"LanpadTheme/3\n" + finishData() + L"\n" + layoutData() + L"\n")
                           ? L"主题已导出"
                           : L"无法保存主题");
            else
                notice(fs::file_size(dest, ec) < 2048 && readTheme(lines(dest)) ? L"已应用主题"
                                                                                : L"主题文件无效");
            return;
        }
        if (exporting)
            notice(cat.save(dest.wstring()) ? L"已导出布局" : L"导出失败");
        else
            notice(restoreLayout(dest) ? L"已导入布局，按 Ctrl + Z 可撤销" : L"布局文件无效或没有匹配的应用");
    }
}
wstring projectDir;
bool rescanProject = false;
void pickDirectory(bool clear, bool apps = false, bool exclude=false) {
    if (test)
        return;
    wstring path;
    if (!clear) {
        ComPtr<IFileOpenDialog> dialog;
        if (FAILED(
                CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
            return;
        dialog->SetTitle(exclude?L"全盘扫描时跳过该目录":apps ? L"选择应用目录 · 扫描本级和下两级目录" : L"选择本地项目目录 · 仅索引名称和路径");
        dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
        menu = true;
        SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
        auto hr = dialog->Show(win);
        SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
        menu = false;
        t = now();
        ComPtr<IShellItem> result;
        PWSTR raw = nullptr;
        if (FAILED(hr) || FAILED(dialog->GetResult(&result)) ||
            FAILED(result->GetDisplayName(SIGDN_FILESYSPATH, &raw)))
            return;
        path = raw;
        CoTaskMemFree(raw);
        if (!library::projectRoot(path) || path.find_first_of(L"\t\r\n") != wstring::npos) {
            notice(L"请选择本地磁盘中的普通文件夹");
            return;
        }
    }
    if (apps) {
        auto next = sources;
        if(exclude){
            if(find(next.omitted.begin(),next.omitted.end(),path)==next.omitted.end()){
                next.omitted.push_back(path);changeSources(move(next));
            }
            return;
        }
        if (any_of(next.dirs.begin(), next.dirs.end(), [&](auto &d) { return lower(d) == lower(path); })) {
            notice(L"已添加此目录");
            return;
        }
        next.dirs.push_back(path);
        changeSources(move(next), true);
        return;
    }
    if (!atomicWrite(dataDir / L"project.txt", path)) {
        notice(L"无法保存项目目录");
        return;
    }
    projectDir = path;
    localFiles.clear();
    index.terms.clear();
    index.textFiles.clear();
    if (scanning.valid())
        rescanProject = true;
    else
        scanAsync(false);
    notice(clear ? L"已取消项目目录索引" : L"正在更新项目索引");
}
