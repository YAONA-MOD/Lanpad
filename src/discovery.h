// 在后台 STA 中收集入口。应用键只用于布局，去重依据启动目标和参数。
enum Source : unsigned {
    Store = 1,
    Builtin = 2,
    DesktopLink = 4,
    Game = 8,
    Registered = 16,
    SystemTool = 32,
    Maintenance = 64,
    Help = 128,
    CustomDir = 256,
    Drive = 512,
    Companion = 1024
};
constexpr unsigned defaults = Store | Builtin | DesktopLink | Game | Registered;
constexpr const wchar_t *sourceNames[] = {L"商店与打包应用",       L"Windows 常用应用", L"桌面快捷方式",
                                          L"游戏协议快捷方式",     L"注册表应用路径",   L"系统管理与诊断工具",
                                          L"安装、卸载与维护工具", L"帮助文档与网页"};
bool under(const fs::path &file, const fs::path &base) {
    auto dir = lower(base.wstring());
    if (dir.empty())
        return false;
    if (dir.back() != L'\\')
        dir += L'\\';
    return lower(file.wstring()).starts_with(dir);
}
struct Sources {
    unsigned enabled = defaults;
    bool drives = true;
    Keys dirs, omitted;
    map<wstring,wstring> preferred;
    set<wstring> shown;
    void load() {
        *this = {};
        for (auto &line : lines(dataDir / L"sources.tsv")) {
            auto v = split(line, '\t');
            if(v.size()==3&&v[0]==L"Default"){preferred[v[1]]=v[2];continue;}
            if (v.size() != 2 || v[1].empty())
                continue;
            if (v[0] == L"M")
                enabled = wcstoul(v[1].c_str(), nullptr, 10) & 255;
            else if (v[0] == L"Drives")
                drives = v[1] != L"0";
            else if(v[0]==L"X")omitted.push_back(v[1]);
            else if (v[0] == L"D")
                dirs.push_back(v[1]);
            else if (v[0] == L"V")
                shown.insert(v[1]);
        }
    }
    bool save() const {
        wstring s = L"M\t" + to_wstring(enabled) + L"\n";
        s += drives ? L"Drives\t1\n" : L"Drives\t0\n";
        for(auto &[base,k]:preferred)s+=L"Default\t"+base+L"\t"+k+L"\n";
        for(auto &dir:omitted)s+=L"X\t"+dir+L"\n";
        for (auto &dir : dirs)
            s += L"D\t" + dir + L"\n";
        for (auto &k : shown)
            s += L"V\t" + k + L"\n";
        return atomicWrite(dataDir / L"sources.tsv", s);
    }
    unsigned reason(const wstring &key, const App &a, unsigned mask) const {
        if (shown.contains(key))
            return 0;
        if (mask & Drive) {
            for(auto &p:omitted)if(under(a.target,p))return Drive;
            if (any_of(dirs.begin(), dirs.end(), [&](auto &d) { return under(a.target, d); }))
                return 0;
            if (!drives)
                return Drive;
        }
        if (mask & Companion)
            return Companion;
        if ((mask & CustomDir) &&
            none_of(dirs.begin(), dirs.end(), [&](auto &d) { return under(a.target, d); }))
            return CustomDir;
        return (mask & 255) & ~enabled;
    }
};

bool usable(const wstring &s) {
    return !s.empty() && s.find_first_of(L"\r\n\t|") == wstring::npos;
}
unsigned packageRule(const wstring &id) {
    auto family = lower(id.substr(0, id.find(L'_')));
    static const set<wstring> common = {L"microsoft.windowscalculator",
                                        L"microsoft.windowsnotepad",
                                        L"microsoft.paint",
                                        L"microsoft.screensketch",
                                        L"microsoft.windowsterminal",
                                        L"microsoft.windowsterminalpreview",
                                        L"microsoft.windowsalarms",
                                        L"microsoft.microsoftstickynotes",
                                        L"microsoft.windowscamera",
                                        L"microsoft.windowssoundrecorder",
                                        L"microsoft.windows.photos",
                                        L"microsoft.zunemusic",
                                        L"microsoft.zunevideo",
                                        L"microsoft.windowsstore",
                                        L"windows.immersivecontrolpanel",
                                        L"microsoft.yourphone"};
    static const set<wstring> system = {L"microsoft.windowsfeedbackhub",       L"microsoft.sechealthui",
                                        L"microsoft.windows.devhome",          L"microsoft.xboxgamingoverlay",
                                        L"microsoftcorporationii.quickassist", L"microsoft.gethelp"};
    if (common.contains(family))
        return Builtin;
    if (family.starts_with(L"microsoftwindows.client.") || system.contains(family))
        return SystemTool;
    return Store;
}
// 只读取已在“所有应用”公开的包入口，不枚举框架包、服务或安装目录。
bool packages(vector<App> &items, set<wstring> &ids) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> children;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&children))))
        return false;
    HRESULT hr;
    ComPtr<IShellItem> item;
    while ((hr = children->Next(1, item.ReleaseAndGetAddressOf(), nullptr)) == S_OK) {
        ComPtr<IShellItem2> props;
        PWSTR raw = nullptr;
        if (FAILED(item.As(&props)) || FAILED(props->GetString(PKEY_AppUserModel_ID, &raw)) || !raw)
            continue;
        wstring id = raw;
        CoTaskMemFree(raw);
        auto bang = id.find(L'!');
        if (bang == wstring::npos || id.find(L'_') >= bang || bang + 1 == id.size() ||
            id.find_first_of(L"\\/:") != wstring::npos || !usable(id))
            continue;
        ids.insert(lower(id));
        if (FAILED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &raw)) || !raw)
            continue;
        wstring name = raw;
        CoTaskMemFree(raw);
        if (usable(name))
            items.push_back({name, id, true});
    }
    return hr == S_FALSE && !ids.empty();
}
wstring expandPath(const wstring &value) {
    if (value.find(L'%') == wstring::npos)
        return value;
    DWORD n = ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
    if (!n || n > 32768)
        return value;
    wstring path(n, 0);
    if (ExpandEnvironmentStringsW(value.c_str(), path.data(), n) != n)
        return value;
    path.pop_back();
    return path;
}
#pragma comment(lib, "version.lib")
wstring versionField(const fs::path &file, const wchar_t *field) {
    wstring fallback;
    DWORD unused = 0, bytes = GetFileVersionInfoSizeW(file.c_str(), &unused);
    if (!bytes || bytes > 1024 * 1024)
        return fallback;
    vector<BYTE> data(bytes);
    struct Translation {
        WORD lang, page;
    };
    Translation *table = nullptr;
    UINT len = 0;
    if (!GetFileVersionInfoW(file.c_str(), 0, bytes, data.data()) ||
        !VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", (void **)&table, &len) ||
        len < sizeof(Translation))
        return fallback;
    wchar_t key[80]{};
    swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\%s", table->lang, table->page, field);
    wchar_t *value = nullptr;
    if (VerQueryValueW(data.data(), key, (void **)&value, &len) && len > 1 && len < 100 && usable(value) &&
        lower(value).find(L"operating system") == wstring::npos)
        return value;
    return fallback;
}
wstring productName(const fs::path &file) {
    auto name = versionField(file, L"ProductName");
    return name.empty() ? file.stem().wstring() : name;
}
#include "duplicates.h"
void registeredApps(vector<App> &items) {
    constexpr auto key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths";
    wchar_t windows[MAX_PATH]{};
    GetWindowsDirectoryW(windows, MAX_PATH);
    set<wstring> seen;
    for (auto hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        for (auto view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
            HKEY root;
            if (RegOpenKeyExW(hive, key, 0, KEY_READ | view, &root) != ERROR_SUCCESS)
                continue;
            for (DWORD i = 0;; ++i) {
                wchar_t sub[256]{};
                DWORD n = DWORD(size(sub));
                if (RegEnumKeyExW(root, i, sub, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                    break;
                if (!lower(sub).ends_with(L".exe"))
                    continue;
                wstring value(32768, 0);
                DWORD bytes = DWORD(value.size() * sizeof(wchar_t));
                if (RegGetValueW(root, sub, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr,
                                 value.data(), &bytes) != ERROR_SUCCESS)
                    continue;
                value.resize(wcslen(value.c_str()));
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                    value = value.substr(1, value.size() - 2);
                fs::path p(value);
                auto path = lower(value);
                if (!p.is_absolute() || PathIsUNCW(value.c_str()) || !path.ends_with(L".exe") ||
                    path.find(L"\\windowsapps\\") != wstring::npos || under(p, windows) ||
                    GetDriveTypeW(p.root_path().c_str()) != DRIVE_FIXED || !seen.insert(path).second)
                    continue;
                DWORD attr = GetFileAttributesW(p.c_str());
                if (!(attr &
                      (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT)))
                    items.push_back({productName(p), value});
            }
            RegCloseKey(root);
        }
}

unsigned auxiliary(const wstring &name, const wstring &exe, const wstring &dir) {
    static const set<wstring> wrappers = {
        L"cmd.exe",      L"powershell.exe", L"pwsh.exe",      L"powershell_ise.exe", L"control.exe",
        L"rundll32.exe", L"msiexec.exe",    L"wscript.exe",   L"cscript.exe",        L"explorer.exe",
        L"mmc.exe",      L"mshta.exe",      L"appcertui.exe", L"appverif.exe",       L"iediagcmd.exe",
        L"iexplore.exe", L"tabtip.exe",     L"wab.exe",       L"wabmig.exe",         L"wmplayer.exe"};
    static const set<wstring> tools = {L"administrative tools", L"system tools", L"accessibility",
                                       L"windows powershell",   L"accessories",  L"startup"};
    if (name.starts_with(L"uninstall") || name.starts_with(L"remove ") ||
        name.find(L"卸载") != wstring::npos || name.ends_with(L" installer") || name.ends_with(L" updater") ||
        name.ends_with(L"更新器") || name.ends_with(L"安装程序") || name.ends_with(L"日志") ||
        name.starts_with(L"report a problem") || exe.starts_with(L"unins") || exe.starts_with(L"setup.") ||
        exe.ends_with(L"uninstaller.exe") || exe.ends_with(L"updater.exe") || exe == L"update.exe" ||
        exe == L"install.exe" || exe.find(L"crashpad") != wstring::npos ||
        exe.find(L"crashreport") != wstring::npos || exe.ends_with(L"helper.exe") ||
        exe.ends_with(L"service.exe") || exe.ends_with(L"bugreporter.exe"))
        return Maintenance;
    if (ignore(name) || dir == L"documentation" || name.find(L"module docs") != wstring::npos ||
        name.find(L" faqs") != wstring::npos || name.ends_with(L" manual") || name.ends_with(L"帮助") ||
        name.ends_with(L" documentation") || name.ends_with(L" support center"))
        return Help;
    if (wrappers.contains(exe) || tools.contains(dir))
        return SystemTool;
    return 0;
}
struct Entry {
    App app;
    wstring id, exe;
    unsigned mask;
};
Entry describe(const App &a, unsigned source) {
    if (a.packaged)
        return {a, L"app:" + lower(a.target), {}, packageRule(a.target)};
    fs::path p(a.target);
    auto ext = lower(p.extension().wstring()), name = lower(p.stem().wstring());
    auto dir = lower(p.parent_path().filename().wstring());
    Entry e{a, L"file:" + lower(a.target), {}, source};
    if (ext == L".url") {
        wchar_t buffer[4096]{};
        auto n = GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", buffer, DWORD(size(buffer)),
                                          a.target.c_str());
        if (!n || n == size(buffer) - 1) {
            e.mask |= Help;
            return e;
        }
        wstring url = buffer;
        auto u = lower(url);
        e.id = L"url:" + url;
        // Steam uses two common spellings of the same launch URL. Keep URLs
        // with parameters separate so alternate launch modes remain selectable.
        for (wstring prefix : {L"steam://rungameid/", L"steam://run/"}) {
            if(!u.starts_with(prefix))continue;
            auto id=u.substr(prefix.size());
            if(id.ends_with(L"/"))id.pop_back();
            if(!id.empty() && id.find_first_not_of(L"0123456789")==wstring::npos)
                e.id=L"steam:"+id;
        }
        if (u.starts_with(L"steam://rungameid/") || u.starts_with(L"steam://run/") ||
            u.starts_with(L"com.epicgames.launcher://apps/") || u.starts_with(L"goggalaxy://") ||
            u.starts_with(L"uplay://launch/") || u.starts_with(L"battlenet://"))
            e.mask |= Game;
        else
            e.mask |= Help;
        return e;
    }
    wstring args;
    if (ext == L".lnk") {
        auto raw = identity(a);
        auto pos = raw.find(L'\t');
        if (pos != wstring::npos) {
            e.exe = duplicate::installerTarget(a.target, lower(expandPath(raw.substr(0, pos))));
            args = raw.substr(pos + 1, raw.rfind(L'\t') - pos - 1);
        } else {
            Microsoft::WRL::ComPtr<IShellItem2> link;
            PWSTR rawID = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(a.target.c_str(), nullptr, IID_PPV_ARGS(&link))) &&
                SUCCEEDED(link->GetString(PKEY_AppUserModel_ID, &rawID)) && rawID) {
                auto id = lower(rawID);
                CoTaskMemFree(rawID);
                if (id.find(L'!') != wstring::npos)
                    return {a, L"app:" + id, {}, source | packageRule(id)};
            }
        }
    } else if (ext == L".exe")
        e.exe = lower(a.target);
    auto exe = lower(fs::path(e.exe).filename().wstring());
    auto rule = auxiliary(name, exe, dir);
    if ((source & (Registered | Drive)) && duplicate::support(exe))
        rule |= Companion;
    if (!e.exe.empty()) {
        e.id = L"exe:" + e.exe + L"\t" + args;
        if (!exe.ends_with(L".exe") && !rule)
            rule = Help;
    } else if (source && !rule)
        rule = SystemTool;
    // Squirrel 等启动器使用 Update.exe 携带实际应用参数。
    if (exe == L"update.exe" && lower(args).find(L"--processstart") != wstring::npos)
        rule = auxiliary(name, L"", dir);
    if (exe == L"lanpad.exe" || PathIsUNCW(e.exe.c_str()))
        e.id.clear();
    e.mask |= rule;
    return e;
}

struct Discovery {
    Result &out;
    const Catalog &cat;
    vector<Entry> entries;
    set<wstring> paths, ids, executables, names, packageNames, manual;
    set<wstring> packagesFound;
    bool complete = false;
    map<wstring, Keys> launches, sameTitle;
    Keys diskEntries;
    set<wstring> simpleLinks;
    void compareEntries() {
        map<wstring, wstring> shortcutIds;
        for (auto &[id, keys] : launches)
            for (auto &key : keys)
                if (simpleLinks.contains(key))
                    shortcutIds[key] = id;
        for (auto &key : diskEntries) {
            auto match = duplicate::matchDrive(out.shortcutTargets, out.executables.at(key));
            if (shortcutIds.contains(match))
                launches[shortcutIds.at(match)].push_back(key);
        }
        // Matching names alone are insufficient. Use product versions to label separate installs.
        auto findApp = [&](const wstring &key) -> const App & {
            return out.fresh.contains(key) ? out.fresh.at(key) : cat.apps.at(key);
        };
        for (auto &[title, keys] : sameTitle) {
            if (keys.size() < 2)
                continue;
            map<wstring, Keys> versions;
            set<wstring> targets;
            for (auto &k : keys)
                targets.insert(out.executables.at(k));
            if (targets.size() < 2)
                continue;
            for (auto &k : keys) {
                auto &a = findApp(k);
                auto &exe = out.executables.at(k);
                auto v = duplicate::version(a, exe);
                if (!v.empty())
                    versions[v].push_back(k);
            }
            for (auto &[v, group] : versions) {
                if (versions.size() > 1)
                    for (auto &k : group)
                        out.labels[k] = duplicate::baseName(findApp(k).name) + L" · " + v;
                if (group.size() != 2 || findApp(group[0]).packaged == findApp(group[1]).packaged)
                    continue;
                auto &link = findApp(group[0]).packaged ? group[1] : group[0];
                if (lower(fs::path(out.executables.at(link)).stem().wstring()) == title &&
                    simpleLinks.contains(link))
                    launches[shortcutIds.at(link)].push_back(findApp(group[0]).packaged ? group[0] : group[1]);
            }
        }
        for (auto &[id, keys] : launches)
            if (keys.size() > 1)
                out.alternatives.push_back(keys);
    }
    void remember(const wstring &key, const Entry &e) {
        out.rules.erase(key);
        if (e.mask)
            out.rules[key] = e.mask;
        if (!e.id.empty())
            ids.insert(e.id);
        if (e.exe.ends_with(L".exe")) {
            executables.insert(e.exe);
            out.executables[key] = e.exe;
        } else if (e.id.starts_with(L"app:")) {
            out.executables[key] = e.id.substr(4);
            packageNames.insert(lower(e.app.name));
        }
        if (!e.id.empty() && !out.broken.contains(key)) {
            auto id = duplicate::launchId(e.id, e.exe);
            launches[id].push_back(key);
            auto title = lower(duplicate::baseName(e.app.name));
            if (e.mask & Drive) {
                if (!(e.mask & Companion) && out.executables.contains(key))
                    diskEntries.push_back(key);
            } else if (e.app.packaged || (lower(e.app.target).ends_with(L".lnk") && e.exe.ends_with(L".exe"))) {
                sameTitle[title].push_back(key);
                if (id.starts_with(L"exe:") && id.ends_with(L'\t')) {
                    out.shortcutTargets[fs::path(e.exe).filename().wstring()].emplace_back(key, e.exe);
                    simpleLinks.insert(key);
                }
            } else if ((e.mask & Registered) && title == L"wps office" &&
                       fs::path(e.exe).filename() == L"wps.exe") {
                out.labels[key] = L"WPS 文字";
            }
        }
        names.insert(lower(e.app.name));
    }
    void existing() {
        for (auto &line : lines(dataDir / L"targets.tsv")) {
            auto fields = split(line, '\t');
            if (fields.size() == 2)
                manual.insert(fields[0]);
        }
        for (auto &[key, a] : cat.apps) {
            names.insert(lower(a.name));
            paths.insert(lower(a.target));
            if (a.packaged) {
                if (complete && !packagesFound.contains(lower(a.target)))
                    out.broken.insert(key);
            } else if (PathIsUNCW(a.target.c_str()) || missing(a.target)) {
                out.broken.insert(key);
                if (cat.rules.contains(key))
                    out.rules[key] = cat.rules.at(key);
                continue;
            }
            unsigned src =
                cat.rules.contains(key) ? cat.rules.at(key) & (DesktopLink | Registered | CustomDir | Drive | Companion) : 0;
            auto e = describe(a, src);
            if (e.id.empty())
                e.mask |= Maintenance;
            if (manual.contains(key))
                e.mask = 0;
            remember(key, e);
        }
    }
    void offer(const App &a, unsigned src) {
        if (!usable(a.name) || !usable(a.target) || !paths.insert(lower(a.target)).second)
            return;
        if (!a.packaged) {
            auto attr = GetFileAttributesW(a.target.c_str());
            if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_HIDDEN |
                        FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM))
                return;
            if (lower(a.target).ends_with(L".lnk") && missing(a.target))
                return;
        }
        auto e = describe(a, src);
        if (e.id.empty() || ids.contains(e.id))
            return;
        if (src == CustomDir && lower(a.target).ends_with(L".exe") && (e.mask & (Maintenance | SystemTool)))
            return;
        entries.push_back(move(e));
    }
    void folder(const fs::path &root, unsigned src, int depth) {
        if (root.empty() || PathIsUNCW(root.c_str()))
            return;
        error_code ec;
        int visited = 0;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
             end;
             !ec && it != end && visited < 12000; it.increment(ec), ++visited) {
            auto p = it->path();
            auto attr = GetFileAttributesW(p.c_str());
            if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_HIDDEN)) {
                it.disable_recursion_pending();
                continue;
            }
            if (attr & FILE_ATTRIBUTE_DIRECTORY) {
                auto name = lower(p.filename().wstring());
                if (it.depth() >= depth || name == L"startup" ||
                    (src == CustomDir &&
                     (name.starts_with(L".") || name == L"node_modules" || name == L"resources" ||
                      name == L"plugins" || name == L"locales" || name == L"redist" || name == L"uninstall")))
                    it.disable_recursion_pending();
                continue;
            }
            auto ext = lower(p.extension().wstring());
            if (ext == L".lnk" || ext == L".url" || (src == CustomDir && ext == L".exe"))
                offer({p.stem().wstring(), p.wstring()}, src);
        }
    }

    void merge() {
        // 同一目标优先应用入口、开始菜单、桌面，最后才使用注册表或便携版文件。
        auto rank = [](const Entry &e) {
            return ((e.mask & (Maintenance | Help | SystemTool)) ? 10 : 0) +
                   ((e.mask & Registered)    ? 5
                    : (e.mask & CustomDir)   ? 3
                    : (e.mask & DesktopLink) ? 2
                                             : 0) +
                   (lower(e.app.target).ends_with(L".exe") ? 1 : 0);
        };
        sort(entries.begin(), entries.end(), [&](auto &a, auto &b) {
            int x = rank(a), y = rank(b);
            return x != y ? x < y : a.app.target < b.app.target;
        });
        map<wstring, set<wstring>> choices;
        for (auto &e : entries)
            choices[lower(e.app.name)].insert(e.id);
        for (auto &e : entries) {
            wstring key = lower(e.app.name);
            if (ids.contains(e.id))
                continue;
            if (e.mask & Registered) {
                fs::path p(e.exe);
                auto parent = p.parent_path();
                if (packageNames.contains(key) || executables.contains(e.exe) ||
                    (parent.filename() == L"app" &&
                     executables.contains((parent.parent_path() / p.filename()).wstring())))
                    continue;
            }
            if ((e.mask & CustomDir) && lower(e.app.target).ends_with(L".exe") && executables.contains(e.exe))
                continue;
            if (manual.contains(key))
                continue;
            if (out.broken.contains(key) && !e.app.packaged && choices[key].size() == 1) {
                auto &old = cat.apps.at(key);
                fs::path before(old.target), after(e.app.target);
                error_code ec;
                if (!old.packaged && !PathIsUNCW(old.target.c_str()) &&
                    lower(before.filename().wstring()) == lower(after.filename().wstring()) &&
                    lower(before.parent_path().filename().wstring()) ==
                        lower(after.parent_path().filename().wstring()) &&
                    !fs::exists(before, ec) && !ec && !e.exe.empty()) {
                    out.repairs[key] = {old.target, e.app.target};
                    remember(key, e);
                    continue;
                }
            }
            // 同名的不同目标保留为两个项目，显示名也要唯一（图标以名称为键）。
            auto base = e.app.name;
            for (int n = 2; cat.apps.contains(key) || cat.groups.contains(key) || names.contains(key) ||
                            out.fresh.contains(key);
                 ++n) {
                e.app.name = base + L" (" + to_wstring(n) + L")";
                key = lower(e.app.name);
            }
            remember(key, e);
            out.fresh.emplace(key, move(e.app));
        }
    }
    void run() {
        vector<App> packaged, registered;
        complete = packages(packaged, packagesFound);
        existing();
        for (int id : {CSIDL_PROGRAMS, CSIDL_COMMON_PROGRAMS, CSIDL_STARTMENU, CSIDL_COMMON_STARTMENU,
                       CSIDL_DESKTOPDIRECTORY, CSIDL_COMMON_DESKTOPDIRECTORY}) {
            wchar_t path[MAX_PATH]{};
            if (FAILED(SHGetFolderPathW(nullptr, id, nullptr, 0, path)))
                continue;
            bool desktop = id == CSIDL_DESKTOPDIRECTORY || id == CSIDL_COMMON_DESKTOPDIRECTORY;
            folder(path, desktop ? DesktopLink : 0,
                   (id == CSIDL_PROGRAMS || id == CSIDL_COMMON_PROGRAMS) ? 32 : 0);
        }
        for (auto &a : packaged)
            offer(a, 0);
        Sources sources;
        sources.load();
        for (auto &dir : sources.dirs)
            if (projectRoot(dir))
                folder(dir, CustomDir, 2);
        registeredApps(registered);
        for (auto &a : registered)
            offer(a, Registered);
        merge();
        compareEntries();
    }
};
