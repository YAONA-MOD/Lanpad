bool confirm90(const wstring &text) {
    if (test)
        return false;
    menu = true;
    auto ok = MessageBoxW(win, text.c_str(), L"岚 · 效率中心",
                          MB_OKCANCEL | MB_ICONINFORMATION | MB_DEFBUTTON2) == IDOK;
    menu = false;
    t = now();
    return ok;
}
#include "workspace90.inl"
#include "shelf90.inl"
#include "island90.inl"
map<wstring, int> allowed90 = {{L"calculator", 868}, {L"color", 866}, {L"disk", 865},
                               {L"timer", 834},      {L"shelf", 802}, {L"workspace", 801},
                               {L"windows", 806},    {L"themes", 804}};
static bool manifest90(const wstring &p) {
    return p.size() < 1024 && fs::path(p).is_absolute() && !PathIsUNCW(p.c_str()) &&
           lower(fs::path(p).extension().wstring()) == L".lanplugin" &&
           GetDriveTypeW(fs::path(p).root_path().c_str()) == DRIVE_FIXED &&
           !(GetFileAttributesW(p.c_str()) & library::volumes::skip);
}
void save90() {
    if (test)
        return;
    auto s = to_wstring(islandOn90) + L"\t" + to_wstring(predict90) + L"\t" + to_wstring(listening90) + L"\n";
    for (auto &p : plugins90)
        s += p + L"\n";
    if (!atomicWrite(dataDir / L"center.tsv", s))
        notice(L"保存效率中心设置失败");
}
void init90() {
    readDesks90();
    loadIslandOptions();
    restoreShelf();
    auto v = lines(dataDir / L"center.tsv");
    if (v.empty())
        return;
    auto prefs = split(v[0], L'\t');
    if (prefs.size() != 3)
        return;
    islandOn90 = prefs[0] == L"1";
    predict90 = prefs[1] == L"1";
    listening90 = prefs[2] == L"1" && AddClipboardFormatListener(win);
    for (size_t i = 1; i < v.size() && plugins90.size() < 6; i++)
        if (manifest90(v[i]))
            plugins90.push_back(v[i]);
    syncIsland90();
}
wstring drives90() const {
    wstring s;
    DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; i++)
        if (drives & (1 << i)) {
            wstring root = L"A:\\";
            root[0] += wchar_t(i);
            ULARGE_INTEGER n{};
            if (GetDriveTypeW(root.c_str()) == DRIVE_FIXED &&
                GetDiskFreeSpaceExW(root.c_str(), &n, nullptr, nullptr))
                s += root.substr(0, 1) + L" " + to_wstring(n.QuadPart >> 30) + L" GB    ";
        }
    return s;
}
map<int, wstring> clipResults90;
void add90(Keys &keys) {
    clipResults90.clear();
    if (query.empty())
        return;
    auto q = lookup::compact(query.substr(query.front() == L'>'));
    if (q.empty())
        return;
    auto add = [&](int id, wstring label, wstring hint = L"效率中心") {
        auto k = wstring(1, 31) + L"action90" + to_wstring(id);
        if (find(keys.begin(), keys.end(), k) != keys.end()) return;
        index.extra[k] = {label, hint, L"", 0xe945};
        keys.insert(keys.begin(), k);
    };
    if (q.starts_with(L"剪贴板")) {
        auto clipFilter = q.substr(3);
        for (int i = int(clips90.size()) - 1; i >= 0; i--)
            if (lookup::compact(clips90[i]).find(clipFilter) != wstring::npos) {
                auto label = clips90[i].substr(0, 72);
                for (auto &c : label)
                    if (c < 32)
                        c = L' ';
                clipResults90[1000 + i] = clips90[i];
                add(1000 + i, label, L"剪贴板 · 回车复制");
            }
    }
    static const pair<int, const wchar_t *> actions[] = {
        {940,L"触控板手势"},{940,L"触摸板"},{941,L"灵动岛下拉"},{942,L"屏幕触发角"},{942,L"热角"},
        {800, L"效率中心"},     {801, L"智能工作区"},     {802, L"文件中转站"},
        {803, L"灵动岛"},       {803, L"桌面岛"},         {803, L"音乐播放器"},
        {803, L"日历"},         {803, L"会议提醒"},       {803, L"待办"},
        {804, L"主题与图标"},   {805, L"本地扩展"},       {806, L"窗口管理"},
        {803, L"剪贴板"},       {810, L"保存工作区"},     {811, L"恢复工作区"},
        {860, L"左半屏"},       {861, L"右半屏"},         {862, L"窗口居中"},
        {863, L"移动到下一屏"}, {864, L"关闭所有浏览器"}, {865, L"电脑还有多少空间"},
        {802, L"图片转WebP"},   {802, L"批量重命名"},     {802, L"压缩为ZIP"},
        {803, L"专注计时"},     {866, L"颜色选择器"},     {867, L"截图"},
        {868, L"计算器"},       {807, L"上岛内容"},       {807, L"微信消息提醒"},
        {807, L"系统通知上岛"}, {807, L"蓝牙电量与 AirPods"}, {807, L"降噪与聆听模式"},
        {807, L"AirPods 增强"},  {912, L"设备中心"},
        {808, L"桌面模式"},     {809, L"音乐与歌词"}};
    for (auto &[id, title] : actions) {
        if (id == 941 && q == L"灵动岛")
            continue;
        if (id == 807 && (q == L"微信" || q == L"蓝牙" || q == L"系统" || q == L"通知"))
            continue;
        if (id == 867 && query.front() == L'>')
            continue;
        auto text = lookup::compact(title);
        if (text == q || (q.size() >= 2 && text.find(q) != wstring::npos) ||
            (query[0] == '>' && text.starts_with(q)))
            add(id, title, id == 864 ? L"需要确认" : id == 865 ? L"查看本机磁盘" : L"效率中心");
    }
    for (int i = 0; i < int(plugins90.size()); i++) {
        auto name = fs::path(plugins90[i]).stem().wstring();
        if (q.size() >= 2 && lookup::compact(name).find(q) != wstring::npos)
            add(850 + i, name, L"快捷指令 · 运行前确认");
    }
}
size_t devicePage = 0;
void action90(int id) {
    if(id>=940 && id<=975){wakeSetting(id);return;}
    if (id == 930) {
        setHub(41);
        return;
    }
    if (id >= 931 && id < 931 + notch::ShelfOptions::Count) {
        changeShelfOption(id - 931);
        return;
    }
    if (id == 913) {
        if (!test && INT_PTR(ShellExecuteW(nullptr, L"open", L"ms-settings:bluetooth", nullptr,
                                           nullptr, SW_SHOWNORMAL)) <= 32)
            notice(L"未能打开蓝牙设置");
        return;
    }
    if (id == 914) {
        if (island && island->batteryMonitor) {
            island->batteryMonitor->update();
            notice(L"已请求刷新设备电量");
        }
        return;
    }
    if (id == 915 || id == 916) {
        if (id == 915 && devicePage)
            --devicePage;
        if (id == 916 && island && (devicePage + 1) * 4 < island->accessories.size())
            ++devicePage;
        return;
    }
    if (id >= 920 && id <= 923) {
        size_t i = devicePage * 4 + id - 920;
        if (island && islandOn90 && islandOptions[notch::Options::Bluetooth] &&
            i < island->accessories.size() && listening::noise(island->accessories[i].product)) {
            island->requestedAir = island->accessories[i].id;
            if (!test)
                hide();
        }
        return;
    }
    if (id == 911) {
        if (!test)
            airsetup::manage();
        return;
    }
    if (id >= 900 && id <= 910) {
        changeMusic(id);
        return;
    }
    if ((id >= 800 && id <= 809) || id == 912) {
        if (!ui.settings()) {
            if (quick && !test)
                show();
            openSettings();
        }
        if (id == 912) {
            devicePage = 0;
            setHub(40);
        } else
            setHub(id - 770);
        return;
    }
    if (id >= 870 && id < 870 + notch::Options::Count) {
        switchIslandOption(id - 870);
        return;
    }
    if (id >= 1000) {
        if (clipResults90.contains(id))
            launchExtra({clipResults90.at(id), L"临时文本", L"", 0});
        return;
    }
    if (id >= 812 && id <= 814) {
        slot90 = id - 812;
        return;
    }
    if ((id >= 820 && id <= 829) || (id >= 880 && id <= 885)) {
        shelfAction90(id);
        return;
    }
    if (id >= 860 && id <= 863) {
        window90(id - 860);
        return;
    }
    if (id >= 850 && id < 850 + int(plugins90.size())) {
        if (!test && !extensionJob90.valid()) {
            extensionName90 = plugins90[id - 850];
            extensionJob90 = async(launch::async, readExtension90, extensionName90);
            SetTimer(win, 103, 40, nullptr);
        }
        return;
    }
    switch (id) {
    case 810:
        snapshot90();
        break;
    case 811:
        resume90();
        break;
    case 815:
        flowSlot = slot90;
        setHub(19);
        break;
    case 816:
        if (confirm90(L"清除这组窗口与 Dock 记录？原文件和工作流不变。")) {
            desks90[slot90] = {};
            saveDesks90();
        }
        break;
    case 830:
        islandOn90 = !islandOn90;
        syncIsland90();
        save90();
        break;
    case 831:
        if (!listening90) {
            if (!confirm90(L"以后每次运行期间记录最近 20 "
                           L"条纯文本，仅保留在内存中。可能包含密码或私人信息。关闭开关或退出时清除。"))
                break;
            listening90 = !!AddClipboardFormatListener(win);
        } else {
            RemoveClipboardFormatListener(win);
            listening90 = false;
            clips90.clear();
            clipResults90.clear();
        }
        save90();
        break;
    case 832:
        clips90.clear();
        clipResults90.clear();
        notice(L"已清除临时剪贴板记录");
        break;
    case 833:
        predict90 = !predict90;
        links90.clear();
        save90();
        break;
    case 834:
        timer90 = timer90 ? 0 : now() + 1500;
        nextStatus96 = 0;
        if (!test) {
            if (timer90) SetTimer(win,104,25*60*1000,nullptr);
            else KillTimer(win,104);
        }
        break;
    case 840:
        transfer(false, true);
        break;
    case 841:
        transfer(true, true);
        break;
    case 842:
        setHub(18);
        break;
    case 843:
        if (!test)
            ShellExecuteW(win, L"open", L"https://lanpad.yhclai.cn/#community", nullptr, nullptr, SW_NORMAL);
        break;
    case 844:
        setHub(27);
        break;
    case 846: {
        auto v = pick90();
        if (v.empty())
            break;
        for (auto &p : v)
            if (plugins90.size() < 6 && manifest90(p) &&
                find(plugins90.begin(), plugins90.end(), p) == plugins90.end())
                plugins90.push_back(p);
        save90();
        notice(L"已启用 " + to_wstring(plugins90.size()) + L" 个指令，仅支持本地 .lanplugin");
        break;
    }
    case 847:
        if (confirm90(L"移除全部扩展入口？保留原文件。")) {
            plugins90.clear();
            save90();
        }
        break;
    case 864:
        browsers90();
        break;
    case 865:
        if (!test) {
            menu = true;
            MessageBoxW(win, drives90().c_str(), L"本机磁盘可用空间", MB_OK);
            menu = false;
        }
        break;
    case 866: {
        if (test)
            break;
        static COLORREF colors[16] = {};
        CHOOSECOLORW c = {sizeof(c)};
        c.hwndOwner = win;
        c.lpCustColors = colors;
        c.Flags = CC_FULLOPEN;
        menu = true;
        if (ChooseColorW(&c)) {
            wchar_t s[12];
            swprintf_s(s, L"#%02X%02X%02X", GetRValue(c.rgbResult), GetGValue(c.rgbResult),
                       GetBValue(c.rgbResult));
            launchExtra({s, L"临时文本", L"", 0});
        }
        menu = false;
        break;
    }
    case 867:
    case 868:
        if (!test) {
            hide();
            ShellExecuteW(nullptr, L"open", id == 867 ? L"ms-screenclip:" : L"calculator:", nullptr, nullptr,
                          SW_NORMAL);
        }
        break;
    }
}

future<int> extensionJob90;
wstring extensionName90;
int parseExtension90(const wstring &path) const {
    if (!manifest90(path))
        return 1;
    ifstream file(path, ios::binary);
    char bytes[257];
    file.read(bytes, sizeof(bytes));
    if (file.gcount() < 10 || file.gcount() > 256)
        return 1;
    string data(bytes, size_t(file.gcount()));
    erase(data, '\r');
    if (data.ends_with('\n'))
        data.pop_back();
    for (auto &[verb, code] : allowed90)
        if (data == "Lanpad/1\n" + utf8(verb))
            return code;
    return 1;
}
static int readExtension90(wstring file) {
    if (!manifest90(file) || file.find(L'"') != wstring::npos)
        return 1;
    wchar_t self[32768] = {};
    if (!GetModuleFileNameW(nullptr, self, 32768))
        return 1;
    auto args = L"\"" + wstring(self) + L"\" --read-plugin90 \"" + file + L"\"";
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(self, args.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                        &pi))
        return 1;
    CloseHandle(pi.hThread);
    DWORD result = 1;
    if (WaitForSingleObject(pi.hProcess, 5000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &result);
    CloseHandle(pi.hProcess);
    return int(result);
}
void finishExtension90() {
    if (!extensionJob90.valid() || extensionJob90.wait_for(chrono::seconds(0)) != future_status::ready)
        return;
    KillTimer(win, 103);
    int code = extensionJob90.get();
    if (!visible)
        return;
    for (auto &[verb, id] : allowed90)
        if (code == id) {
            if (confirm90(L"允许本次调用内置动作 " + verb + L" ？\n" + extensionName90))
                action90(code);
            return;
        }
    notice(L"指令格式错误或动作未授权");
}
