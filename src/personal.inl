map<wstring, wstring> qualityIssues;
void loadQuality() {
    qualityIssues.clear();
    for (auto &line : lines(dataDir / L"Glass" / L"quality.tsv")) {
        auto v = split(line, '\t');
        if (v.size() == 2 && cat.apps.contains(v[0]) && !excluded(v[0])) {
            error_code ec;
            if (!fs::exists(glass::custom(cat.apps.at(v[0])), ec))
                qualityIssues[v[0]] = v[1];
        }
    }
}
int section(int id) const {
    return id>=42 && id<=45 ? 5 : id==38 ? 3 : id >= 30 ? 10 : id == 29 ? 8 : id == 28 ? 7 : id == 26 ? 3 : id == 27 ? 1 : id == 20   ? 8
           : id == 18 ? 2
           : id == 19 ? 7
           : id < 10  ? id
           : id == 14 ? 1
           : id == 15 ? 2
           : id == 16 ? 3
           : id == 17 ? 7
                      : 6;
}
bool lightDesktop = true;
void systemLight() {
    DWORD value = 1, bytes = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &bytes);
    lightDesktop = !!value;
}
int daytime = -1;
int wallStyle() const {
    if (opt[Schedule]) {
        SYSTEMTIME st = {};
        GetLocalTime(&st);
        return st.wHour >= 7 && st.wHour < 19 ? 0 : 1;
    }
    return opt[LinkDesktop] ? (lightDesktop ? 0 : 1) : style;
}
static constexpr int themeFields[] = {Material, LightPass, Blur, Refraction, Roundness, Shade};
wstring themeData() const {
    wstring data = to_wstring(style) + L"\t" + to_wstring(theme) + L"\t" + to_wstring(iconMode);
    for (int field : themeFields)
        data += L"\t" + to_wstring(opt[field]);
    return data;
}
static constexpr int finishFields[]={Tint,Gloss,Grain,Depth};
wstring finishData()const{
    wstring data=themeData();
    for(int field:finishFields)data+=L"\t"+to_wstring(opt[field]);
    return data;
}
array<wstring, 3> myThemes;
void saveThemes() {
    if (!test && !atomicWrite(dataDir / L"themes.tsv",
                              L"0\t" + myThemes[0] + L"\n1\t" + myThemes[1] + L"\n2\t" + myThemes[2] + L"\n"))
        notice(L"主题保存失败");
}
static constexpr int layoutFields[] = {TileScale,   Names,       Rows,    GapX,    GapY,        Bounce,
                                       Damping,     Speed,       Zoom,    Wheel,   Reverse,     Threshold,
                                       Dock,        BarMode,     BarSize, BarZoom, BarPosition, Side,
                                       AutoPalette, LinkDesktop, Schedule};
wstring layoutData() const {
    wstring data = to_wstring(columns) + L"\t" + to_wstring(mode);
    for (int field : layoutFields)
        data += L"\t" + to_wstring(opt[field]);
    return data;
}
void applyTheme(wstring data, const Keys &layout = {}) {
    auto v = split(data, '\t');
    if (v.size() != 3 + size(themeFields) && v.size()!=3+size(themeFields)+size(finishFields))
        return;
    style = clamp(_wtoi(v[0].c_str()), 0, 3);
    theme = clamp(_wtoi(v[1].c_str()), 0, 3);
    iconMode = clamp(_wtoi(v[2].c_str()), 0, 5);
    int j = 3;
    for (int field : themeFields)
        setOption(field, _wtoi(v[j++].c_str()), false);
    for(int f:finishFields)
        setOption(f,j<int(v.size())?_wtoi(v[j++].c_str()):options[f].initial,false);
    setOption(Schedule, 0, false);
    setOption(AutoPalette, 0, false);
    setOption(LinkDesktop, 0, false);
    if (!layout.empty()) {
        columns = _wtoi(layout[0].c_str());
        mode = _wtoi(layout[1].c_str());
        int k = 2;
        for (int f : layoutFields)
            setOption(f, _wtoi(layout[k++].c_str()), false);
        ui.selection[1].set(float(columns - 6));
        ui.selection[3].set(float(mode));
        page.set(0);
        clearHover();
        rebuildDock();
    }
    r.theme = theme;
    ui.selection[0].set(float(style));
    ui.selection[2].set(float(iconMode));
    ui.selection[4].set(float(theme));
    generation++;
    r.icons.clear();
    r.atlas.clear();
    r.wallpaper(wallStyle());
    tuning(true);
    prefs(true);
    invalidateLayer();
}
static constexpr const wchar_t *presets[] = {
    L"0\t0\t0\t0\t65\t90\t90\t24\t70",  L"1\t1\t0\t2\t50\t110\t145\t24\t110",
    L"2\t2\t0\t2\t60\t90\t140\t24\t90", L"0\t1\t1\t1\t65\t130\t65\t26\t60",
    L"1\t0\t2\t1\t35\t120\t55\t24\t70", L"0\t2\t4\t0\t75\t70\t160\t24\t75"};
wstring beforeTheme, beforeLayout;
bool readTheme(const Keys &rows) {
    bool extended=rows.size()==3 && rows[0]==L"LanpadTheme/3";
    bool full = extended || rows.size() == 3 && rows[0] == L"LanpadTheme/2";
    if (!full && (rows.size() != 2 || rows[0] != L"LanpadTheme/1"))
        return false;
    auto v = split(rows[1], '\t');
    if (v.size() != size(themeFields) + 3 + (extended ? size(finishFields) : 0))
        return false;
    int i = 0;
    for (auto &value : v) {
        if (value.empty() || value.size() > 3 || value.find_first_not_of(L"0123456789") != wstring::npos)
            return false;
        int n = _wtoi(value.c_str());
        int field=i<3?0:i<int(size(themeFields))+3 ? themeFields[i-3]:finishFields[i-3-size(themeFields)];
        if (i < 3 ? n > (i == 2 ? 5 : 3)
                  : n < options[field].low || n > options[field].high)
            return false;
        i++;
    }
    Keys layout;
    if (full) {
        layout = split(rows[2], '\t');
        if (layout.size() != 2 + size(layoutFields))
            return false;
        for (size_t k = 0; k < layout.size(); ++k) {
            auto &item = layout[k];
            if (item.empty() || item.size() > 3 || item.find_first_not_of(L"0123456789") != wstring::npos)
                return false;
            int n = _wtoi(item.c_str());
            if (k == 0   ? n < 6 || n > 8
                : k == 1 ? n > 2
                         : n < options[layoutFields[k - 2]].low || n > options[layoutFields[k - 2]].high)
                return false;
        }
    }
    applyTheme(rows[1], layout);
    return true;
}
bool historyOn = false, windowsOn = false, commandDialog = false;
int systemFiles = -1;
Keys recentQueries;
map<wstring, int> queryUses;
void loadPersonal() {
    systemLight();
    auto savedPack = lines(dataDir / L"active-pack.txt");
    if (!savedPack.empty())
        glass::currentSet = clamp(_wtoi(savedPack[0].c_str()), 0, 3);
    loadQuality();
    for (auto &line : lines(dataDir / L"themes.tsv")) {
        auto pos = line.find(L'\t');
        if (pos == 1 && line[0] >= '0' && line[0] <= '2')
            myThemes[line[0] - '0'] = line.substr(2);
    }
    auto prefs = lines(dataDir / L"search.cfg");
    historyOn = prefs.size() > 0 && prefs[0] == L"1";
    windowsOn = prefs.size() > 1 && prefs[1] == L"1";
    if (historyOn)
        for (auto &line : lines(dataDir / L"search-history.tsv")) {
            auto v = split(line, '\t');
            if (v.size() == 2 && recentQueries.size() < 24) {
                recentQueries.push_back(v[1]);
                queryUses[v[1]] = clamp(_wtoi(v[0].c_str()), 1, 9999);
            }
        }
}
void rememberQuery(bool clear = false) {
    if (clear) {
        links90.clear();
        recentQueries.clear();
        queryUses.clear();
    } else {
        if (!historyOn || query.starts_with(L"剪贴板") || query.starts_with(L">剪贴板") || query.empty() || query.size() > 80 ||
            query.find_first_of(L"\t\r\n") != wstring::npos)
            return;
        erase(recentQueries, query);
        recentQueries.insert(recentQueries.begin(), query);
        if (recentQueries.size() > 24) {
            queryUses.erase(recentQueries.back());
            recentQueries.pop_back();
        }
        queryUses[query] = min(9999, queryUses[query] + 1);
    }
    wstring body;
    for (auto &q : recentQueries)
        body += to_wstring(queryUses[q]) + L"\t" + q + L"\n";
    if (!test)
        atomicWrite(dataDir / L"search-history.tsv", body);
}
void updateSearch(int id) {
    if (id == 283) {
        rememberQuery(true);
        notice(L"已清空搜索记录");
        return;
    }
    if (id == 281){
        links90.clear();
        historyOn = !historyOn;
    }
    else
        windowsOn = !windowsOn;
    if (test)
        return;
    if (!atomicWrite(dataDir / L"search.cfg",
                     to_wstring(historyOn) + L"\n" + to_wstring(windowsOn) + L"\n")) {
        notice(L"搜索偏好保存失败");
        return;
    }
    if (id == 282) {
        systemFiles = -1;
        rescanProject = scanning.valid();
        if (!windowsOn) {
            localFiles.clear();
            index.modified.clear();
            refreshVisible();
        }
        scanAsync(false);
    }
    if (!historyOn)
        rememberQuery(true);
}
