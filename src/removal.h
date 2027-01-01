#pragma once
#include <roapi.h>
#include <taskschd.h>
#pragma comment(lib, "runtimeobject.lib")
#pragma comment(lib, "taskschd.lib")
namespace removal {
wstring packageFor(const wstring &, const wstring &);
enum class Route { System, Win32, MSI, Store, Steam, Portable };
enum class State { Identify, Confirm, Waiting, Scanning, Review, Cleaning, Done, Failed };
constexpr auto arp = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
struct Registration {
    HKEY hive = nullptr;
    REGSAM view = 0;
    wstring key, name, folder, icon, command;
    bool msi = false, blocked = false;
    bool operator==(const Registration &) const = default;
};
struct Snapshot {
    unsigned long long bytes = 0, stamp = 0;
    unsigned files = 0, executables = 0;
    bool valid = false;
    bool operator==(const Snapshot &) const = default;
};
enum class Kind { File, Value, Inspect };
struct Item {
    wstring title, path;
    Kind kind = Kind::Inspect;
    bool selected = false;
    Snapshot snapshot;
    wstring subkey, value, raw;
};
struct Plan {
    App app;
    wstring key, name, exe, tool, args, identity, reason;
    Route route = Route::System;
    Registration record;
    Snapshot portable, toolStamp;
    vector<Item> items;
    int cleaned = 0, skipped = 0;
    bool removed = false, shared = false, inspectOnly = false;
};
struct Progress {
    atomic<unsigned> visited = 0;
    atomic<unsigned long long> bytes = 0;
    atomic<bool> cancel = false;
};
struct Key {
    HKEY h = nullptr;
    LSTATUS status;
    Key(HKEY parent, const wstring &path, REGSAM access = KEY_READ) {
        status = RegOpenKeyExW(parent, path.c_str(), 0, access, &h);
    }
    ~Key() {
        if (h)
            RegCloseKey(h);
    }
    Key(const Key &) = delete;
    wstring read(const wchar_t *name, bool literal = false) const {
        if (!h)
            return {};
        DWORD cb = 0, type = 0;
        if (RegQueryValueExW(h, name, nullptr, &type, nullptr, &cb) != ERROR_SUCCESS ||
            (type != REG_SZ && (literal || type != REG_EXPAND_SZ)) || !cb || cb > 65536 || cb % 2)
            return {};
        wstring s(cb / 2, 0);
        if (RegQueryValueExW(h, name, nullptr, nullptr, (BYTE *)s.data(), &cb) != ERROR_SUCCESS)
            return {};
        while (!s.empty() && !s.back())
            s.pop_back();
        if (s.find(L'\0') != wstring::npos)
            return {};
        return type == REG_EXPAND_SZ ? library::expandPath(s) : s;
    }
    bool flag(const wchar_t *name) const {
        DWORD v = 0, n = sizeof(v);
        return h && RegGetValueW(h, nullptr, name, RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS && v;
    }
};
wstring known(REFKNOWNFOLDERID id) {
    PWSTR s = nullptr;
    wstring value;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &s)))
        value = lower(s);
    CoTaskMemFree(s);
    return value;
}
wstring clean(wstring path) {
    if (path.starts_with(L'"') && path.ends_with(L'"') && path.size() > 1)
        path = path.substr(1, path.size() - 2);
    while (path.size() > 3 && path.back() == L'\\')
        path.pop_back();
    return lower(path);
}
bool local(const fs::path &p) {
    auto s = p.wstring();
    if (s.size() < 4 || s.size() >= MAX_PATH - 2 || !iswalpha(s[0]) || s.substr(1, 2) != L":\\" ||
        s.find_first_of(L"/:*?\"<>|\r\n\t", 2) != wstring::npos || p.lexically_normal() != p ||
        GetDriveTypeW(p.root_path().c_str()) != DRIVE_FIXED)
        return false;
    for (auto &part : p.relative_path()) {
        auto text = part.wstring();
        if (text.empty() || text.ends_with(L'.') || text.ends_with(L' '))
            return false;
    }
    return true;
}
bool regularPath(fs::path p) {
    if (!local(p))
        return false;
    error_code ec;
    auto canonical = fs::canonical(p, ec);
    if (ec || lower(canonical.wstring()) != lower(p.wstring()))
        return false;
    while (p != p.root_path()) {
        DWORD a = GetFileAttributesW(p.c_str());
        if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM)))
            return false;
        p = p.parent_path();
    }
    return true;
}
bool protectedPath(const fs::path &p) {
    if (!local(p))
        return true;
    auto s = lower(p.wstring());
    if (s == lower(home.wstring()) || library::under(p, home) || library::under(home, p))
        return true;
    for (auto id : {FOLDERID_Windows, FOLDERID_ProgramFilesCommon, FOLDERID_ProgramFilesCommonX86}) {
        auto dir = known(id);
        if (dir.empty() || s == dir || library::under(p, dir))
            return true;
    }
    for (auto id : {FOLDERID_Profile, FOLDERID_Desktop, FOLDERID_Documents, FOLDERID_Downloads,
                    FOLDERID_Pictures, FOLDERID_Music, FOLDERID_Videos, FOLDERID_LocalAppData,
                    FOLDERID_RoamingAppData, FOLDERID_ProgramData, FOLDERID_ProgramFiles,
                    FOLDERID_ProgramFilesX86, FOLDERID_Startup, FOLDERID_Programs, FOLDERID_CommonPrograms}) {
        auto dir = known(id);
        if (s == dir || library::under(dir, p))
            return true;
    }
    for (auto &part : p.relative_path()) {
        static const set<wstring> reserved = {
            L"windowsapps", L"system volume information", L"$recycle.bin", L"windows kits", L"winsxs",
            L"driverstore", L"microsoft shared",          L"common files", L"packages",     L"installer"};
        if (reserved.contains(lower(part.wstring())))
            return true;
    }
    return false;
}
// A name is never sufficient to select an uninstaller. Bind the actual target to one ARP entry.
vector<Registration> records() {
    vector<Registration> v;
    for (auto hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        for (REGSAM view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
            if (hive == HKEY_CURRENT_USER && view == KEY_WOW64_32KEY)
                continue;
            Key root(hive, arp, KEY_READ | view);
            if (!root.h)
                continue;
            for (DWORD i = 0;; ++i) {
                wchar_t sub[512];
                DWORD len = size(sub);
                if (RegEnumKeyExW(root.h, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                    break;
                Key k(root.h, sub, KEY_READ | view);
                auto name = k.read(L"DisplayName");
                if (name.empty())
                    continue;
                auto icon = k.read(L"DisplayIcon");
                if (!icon.empty())
                    PathParseIconLocationW(icon.data());
                icon = clean(icon.c_str());
                auto folder = clean(k.read(L"InstallLocation"));
                v.push_back(
                    {hive, view, sub, name, folder, icon, k.read(L"UninstallString"),
                     k.flag(L"WindowsInstaller"),
                     k.flag(L"SystemComponent") || k.flag(L"NoRemove") || !k.read(L"ParentKeyName").empty()});
            }
        }
    return v;
}
bool absent(const Registration &r) {
    if (!r.hive)
        return false;
    Key k(r.hive, arp + r.key, KEY_READ | r.view);
    return k.status == ERROR_FILE_NOT_FOUND || k.status == ERROR_PATH_NOT_FOUND;
}
bool gone(const wstring &s) {
    if (s.empty() || !local(s) || GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES)
        return false;
    auto err = GetLastError();
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
}
bool safeName(const wstring &name) {
    static const set<wstring> common = {L"windows",
                                        L"microsoft",
                                        L"google",
                                        L"adobe",
                                        L"intel",
                                        L"common",
                                        L"shared",
                                        L"data",
                                        L"apps",
                                        L"tools",
                                        L"games",
                                        L"bin",
                                        L"app",
                                        L"main",
                                        L"programs",
                                        L"program files",
                                        L"program files (x86)",
                                        L"users",
                                        L"public",
                                        L"documents",
                                        L"desktop",
                                        L"downloads",
                                        L"temp",
                                        L"cache",
                                        L"launcher",
                                        L"update",
                                        L"setup",
                                        L"uninstall",
                                        L"start",
                                        L"client",
                                        L"resources",
                                        L"software",
                                        L"portable",
                                        L"onedrive",
                                        L"steamapps",
                                        L"drivers",
                                        L"system",
                                        L"system32",
                                        L"config",
                                        L"settings",
                                        L"user data",
                                        L"local",
                                        L"roaming",
                                        L"appdata",
                                        L"programdata",
                                        L"packages",
                                        L"plugins"};
    return name.size() >= 3 && name.size() <= 80 && !common.contains(lower(name)) &&
           name.find_first_of(L"\\/:*?\"<>|\r\n\t") == wstring::npos && name.front() != L'.' &&
           name.back() != L'.' && name.back() != L' ';
}
wstring stem(const Plan &p) { return lower(fs::path(p.exe).stem().wstring()); }
wstring parent(const Plan &p) { return lower(fs::path(p.exe).parent_path().wstring()); }
bool dedicated(const Plan &p, const fs::path &dir) {
    auto name = lower(dir.filename().wstring());
    return safeName(name) && safeName(stem(p)) &&
           (name == stem(p) || name == stem(p) + L"portable" || name == stem(p) + L" portable" ||
            (!p.record.name.empty() && name == lower(p.record.name)));
}
bool splitCommand(const wstring &cmd, wstring &exe, wstring &args) {
    if (cmd.empty() || cmd.find_first_of(L"\r\n") != wstring::npos)
        return false;
    bool quoted = cmd[0] == L'"';
    auto end = quoted ? cmd.find(L'"', 1) : cmd.find_first_of(L" \t");
    if (quoted && end == wstring::npos)
        return false;
    exe = lower(cmd.substr(quoted ? 1 : 0, end - (quoted ? 1 : 0)));
    if (!exe.ends_with(L".exe") || !local(exe))
        return false;
    if (end != wstring::npos) {
        end += quoted ? 1 : 0;
        if (end < cmd.size() && cmd[end] != L' ' && cmd[end] != L'\t')
            return false;
        end = cmd.find_first_not_of(L" \t", end);
    }
    args = end == wstring::npos ? L"" : cmd.substr(end);
    return true;
}
bool productCode(const wstring &s) {
    GUID g{};
    return s.size() == 38 && s[0] == '{' && s.back() == '}' && SUCCEEDED(CLSIDFromString(s.c_str(), &g));
}
bool resolveTool(Plan &p) {
    auto &r = p.record;
    if (r.blocked)
        return false;
    if (r.msi && productCode(r.key)) {
        wchar_t sys[MAX_PATH];
        if (!GetSystemDirectoryW(sys, MAX_PATH))
            return false;
        p.tool = (fs::path(sys) / L"msiexec.exe").wstring();
        p.args = L"/x " + r.key;
        p.route = Route::MSI;
        return true;
    }
    if (!splitCommand(r.command, p.tool, p.args))
        return false;
    auto filename = fs::path(p.tool).filename().wstring();
    if (!library::under(p.tool, parent(p)) &&
        (r.folder.empty() || !dedicated(p, r.folder) || !library::under(p.exe, r.folder) ||
         !library::under(p.tool, r.folder)))
        return false;
    if (!filename.starts_with(L"unins") &&
        !((filename == L"update.exe" || filename == L"setup.exe" || p.tool == p.exe) &&
          lower(p.args).find(L"uninstall") != wstring::npos))
        return false;
    if (!regularPath(p.tool) || protectedPath(p.tool))
        return false;
    p.route = Route::Win32;
    return true;
}
// Snapshot every entry before confirmation and again before recycling. Reject junctions, unreadable
// trees, other installed executables and files that have changed since the preview.
Snapshot snapshot(const fs::path &p, Progress &progress) {
    Snapshot s;
    if (!regularPath(p))
        return s;
    unsigned seen = 0;
    auto visit = [&](const fs::path &path) {
        WIN32_FILE_ATTRIBUTE_DATA f{};
        auto name = path.wstring();
        if (++seen > 50000 || progress.cancel || name.size() >= MAX_PATH - 2 ||
            !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &f) ||
            (f.dwFileAttributes &
             (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_OFFLINE)))
            return false;
        auto count = (uint64_t(f.nFileSizeHigh) << 32) + f.nFileSizeLow;
        // Bind the metadata to its name; permuting two entries must invalidate the review.
        auto stamp = (uint64_t(f.ftLastWriteTime.dwHighDateTime) << 32) + f.ftLastWriteTime.dwLowDateTime;
        auto created = (uint64_t(f.ftCreationTime.dwHighDateTime) << 32) + f.ftCreationTime.dwLowDateTime;
        s.stamp ^= hash<wstring>{}(name + L"|" + to_wstring(stamp) + L"|" + to_wstring(created) + L"|" +
                                   to_wstring(count) + L"|" + to_wstring(f.dwFileAttributes));
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            if (lower(path.extension().wstring()) == L".exe")
                s.executables++;
            s.bytes += count;
            s.files++;
            progress.visited++;
            progress.bytes += count;
        }
        return true;
    };
    if (!visit(p))
        return s;
    error_code ec;
    if (fs::is_directory(p, ec)) {
        for (fs::recursive_directory_iterator it(p, ec), end; !ec && it != end; it.increment(ec))
            if (it.depth() > 40 || !visit(it->path()))
                return s;
    }
    s.valid = !ec;
    return s;
}
Plan identify(Plan p, Progress &progress) {
    p.name = p.app.name;
    p.reason = L"未找到唯一且可信的卸载程序，建议在 Windows 中核对。";
    auto e = library::describe(p.app, 0);
    if (e.id.starts_with(L"app:")) {
        p.args = p.app.packaged ? p.app.target : e.id.substr(4);
        try {
            p.identity = packageFor(p.args, L"");
        } catch (...) {
        }
        if (!p.identity.empty())
            p.route = Route::Store;
        else
            p.reason = L"系统组件、共享包或无法确认的应用，请在 Windows 中管理。";
        return p;
    }
    p.exe = lower(e.exe);
    // An app-mode browser shortcut, script, or launcher with a custom argument
    // must not offer to uninstall its host application.
    if (e.id.starts_with(L"exe:") && !e.id.ends_with(L'\t')) {
        p.reason = L"这个快捷方式带有启动参数，请在系统中核对要卸载的程序。";
        return p;
    }
    auto all = records();
    if (e.id.starts_with(L"steam:")) {
        auto id = e.id.substr(6);
        for (auto &r : all)
            if (lower(r.key) == L"steam app " + id && !r.blocked) {
                p.record = r;
                p.name = r.name;
                p.route = Route::Steam;
                p.tool = L"steam://uninstall/" + id;
                return p;
            }
        return p;
    }
    if (e.id.empty() || !p.exe.ends_with(L".exe") || !regularPath(p.exe) || protectedPath(p.exe))
        return p;
    vector<Registration> matches;
    auto product = lower(library::versionField(p.exe, L"ProductName"));
    bool covered = false;
    for (auto &r : all) {
        bool inside = !r.folder.empty() && library::under(p.exe, r.folder);
        bool exact = !r.icon.empty() && r.icon == p.exe;
        bool named =
            lower(r.name) == stem(p) || lower(r.name) == product || lower(r.name) == lower(p.app.name);
        if (inside || exact || named || (!r.icon.empty() && library::under(r.icon, parent(p))))
            covered = true;
        if (exact || (inside && named && r.folder == parent(p)))
            matches.push_back(r);
    }
    if (matches.size() == 1) {
        p.record = matches[0];
        p.name = p.record.name;
        for (auto &r : all)
            if (r != p.record &&
                (lower(r.name) == lower(p.name) || r.folder == parent(p) ||
                 (!r.icon.empty() && fs::path(r.icon).filename() == fs::path(p.exe).filename()) ||
                 (!r.icon.empty() && library::under(r.icon, parent(p)))))
                p.shared = true;
        if (lower(p.record.key).starts_with(L"steam app ")) {
            auto id = p.record.key.substr(10);
            if (!id.empty() && id.find_first_not_of(L"0123456789") == wstring::npos && !p.record.blocked) {
                p.route = Route::Steam;
                p.tool = L"steam://uninstall/" + id;
            }
        } else if (resolveTool(p) && p.route == Route::Win32) {
            p.toolStamp = snapshot(p.tool, progress);
            if (!p.toolStamp.valid || p.toolStamp.executables != 1)
                p.route = Route::System;
        }
        return p;
    }
    auto dir = fs::path(parent(p));
    if (!covered && dedicated(p, dir) && !protectedPath(dir) && dir.parent_path() != dir.root_path() &&
        !library::under(dir, known(FOLDERID_ProgramFiles)) &&
        !library::under(dir, known(FOLDERID_ProgramFilesX86)) &&
        !library::under(dir, known(FOLDERID_ProgramData)) &&
        !library::under(dir, known(FOLDERID_LocalAppData)) &&
        !library::under(dir, known(FOLDERID_RoamingAppData))) {
        p.portable = snapshot(dir, progress);
        if (p.portable.valid && p.portable.executables == 1)
            p.route = Route::Portable;
    }
    return p;
}
bool exactCommand(const Plan &p, const wstring &cmd) {
    wstring file, args;
    return !p.exe.empty() && splitCommand(cmd, file, args) && file == p.exe;
}
void collectValues(Plan &p, HKEY hive, const wstring &subkey, bool startup) {
    Key key(hive, subkey);
    if (!key.h)
        return;
    for (DWORD j = 0; j < 2048; j++) {
        wchar_t name[1024];
        DWORD n = size(name);
        if (RegEnumValueW(key.h, j, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        auto value = key.read(name);
        if (!n || !(startup ? exactCommand(p, value) : clean(value) == p.exe))
            continue;
        bool editable = hive == HKEY_CURRENT_USER && key.read(name, true) == value &&
                        wstring(name).find_first_of(L"\r\n") == wstring::npos;
        auto label = wstring(hive == HKEY_CURRENT_USER ? L"HKCU\\" : L"HKLM\\") + subkey + L"\\" + name;
        p.items.push_back({startup ? L"启动项" : L"注册表值",
                           label,
                           editable ? Kind::Value : Kind::Inspect,
                           false,
                           {},
                           subkey,
                           name,
                           value});
    }
}
// Services and tasks can have other dependants. Show the exact action, never remove them.
void inspectServices(Plan &p, Progress &progress) {
    Key list(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services");
    if (!list.h)
        return;
    for (DWORD i = 0; i < 8192 && !progress.cancel; ++i) {
        wchar_t name[512];
        DWORD len = size(name);
        if (RegEnumKeyExW(list.h, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        Key sub(list.h, name);
        if (exactCommand(p, sub.read(L"ImagePath")))
            p.items.push_back({L"系统服务", name});
    }
}
void inspectTasks(Plan &p, Progress &progress) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ITaskService> scheduler;
    VARIANT empty{};
    if (FAILED(
            CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&scheduler))) ||
        FAILED(scheduler->Connect(empty, empty, empty, empty)))
        return;
    ComPtr<ITaskFolder> root;
    BSTR slash = SysAllocString(L"\\");
    auto result = scheduler->GetFolder(slash, &root);
    SysFreeString(slash);
    if (FAILED(result))
        return;
    vector<ComPtr<ITaskFolder>> folders = {root};
    for (size_t i = 0; i < folders.size() && !progress.cancel; i++) {
        auto folder = folders[i];
        LONG count = 0;
        ComPtr<ITaskFolderCollection> subs;
        if (SUCCEEDED(folder->GetFolders(0, &subs)) && SUCCEEDED(subs->get_Count(&count))) {
            for (LONG j = 1; j <= count && folders.size() < 256; j++) {
                ComPtr<ITaskFolder> sub;
                VARIANT idx{};
                idx.vt = VT_I4;
                idx.lVal = j;
                if (FAILED(subs->get_Item(idx, &sub)))
                    continue;
                BSTR path = nullptr;
                if (SUCCEEDED(sub->get_Path(&path)) && path && lower(path) != L"\\microsoft")
                    folders.push_back(sub);
                SysFreeString(path);
            }
        }
        ComPtr<IRegisteredTaskCollection> tasks;
        if (FAILED(folder->GetTasks(0, &tasks)) || FAILED(tasks->get_Count(&count)))
            continue;
        for (LONG j = 1; j <= count && !progress.cancel; j++) {
            ComPtr<IRegisteredTask> task;
            ComPtr<ITaskDefinition> def;
            ComPtr<IActionCollection> actions;
            VARIANT idx{};
            idx.vt = VT_I4;
            idx.lVal = j;
            LONG n = 0;
            if (FAILED(tasks->get_Item(idx, &task)) || FAILED(task->get_Definition(&def)) ||
                FAILED(def->get_Actions(&actions)) || FAILED(actions->get_Count(&n)))
                continue;
            for (LONG k = 1; k <= n; k++) {
                ComPtr<IAction> action;
                ComPtr<IExecAction> exec;
                if (FAILED(actions->get_Item(k, &action)) || FAILED(action.As(&exec)))
                    continue;
                BSTR exe = nullptr;
                bool same =
                    SUCCEEDED(exec->get_Path(&exe)) && exe && clean(library::expandPath(exe)) == p.exe;
                SysFreeString(exe);
                if (same) {
                    BSTR name = nullptr;
                    if (SUCCEEDED(task->get_Path(&name)) && name)
                        p.items.push_back({L"计划任务", name});
                    SysFreeString(name);
                    break;
                }
            }
        }
    }
}
void inspectLinks(Plan &p, Progress &progress) {
    for (auto id : {FOLDERID_Desktop, FOLDERID_PublicDesktop, FOLDERID_Programs, FOLDERID_CommonPrograms}) {
        fs::path dir = known(id);
        if (dir.empty() || !regularPath(dir))
            continue;
        error_code ec;
        unsigned count = 0;
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && !progress.cancel && ++count < 5000; it.increment(ec)) {
            auto file = it->path();
            auto attr = GetFileAttributesW(file.c_str());
            if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
                it.disable_recursion_pending();
                continue;
            }
            if (attr & FILE_ATTRIBUTE_DIRECTORY) {
                if (id == FOLDERID_Desktop || id == FOLDERID_PublicDesktop || it.depth() >= 5)
                    it.disable_recursion_pending();
                continue;
            }
            auto ext = lower(file.extension().wstring());
            if (ext != L".lnk" && ext != L".url")
                continue;
            App app{file.stem().wstring(), file.wstring()};
            auto e = library::describe(app, 0);
            if ((!p.exe.empty() && e.exe == p.exe) ||
                (e.id.starts_with(L"steam:") && L"steam://uninstall/" + e.id.substr(6) == p.tool)) {
                auto snap = snapshot(file, progress);
                if (snap.valid)
                    p.items.push_back({L"失效快捷方式", file.wstring(), Kind::File, true, snap});
            }
        }
    }
}
void residuals(Plan &p, Progress &progress) {
    p.items.clear();
    if ((!p.removed && !p.inspectOnly) || p.route == Route::Store || progress.cancel)
        return;
    if (p.removed)
        inspectLinks(p, progress);
    if (p.exe.empty() || (!p.inspectOnly && !gone(p.exe)) || p.shared || progress.cancel)
        return;
    auto dir = fs::path(parent(p));
    auto add = [&](fs::path path, wstring title, bool selectable) {
        error_code ec;
        if (progress.cancel || protectedPath(path) || !fs::is_directory(path, ec))
            return;
        auto snap = snapshot(path, progress);
        if (!snap.valid || snap.executables)
            selectable = false;
        p.items.push_back({title, path.wstring(), selectable ? Kind::File : Kind::Inspect, false, snap});
    };
    if (dedicated(p, dir) && !protectedPath(dir))
        add(dir, L"原安装目录", p.record.folder == parent(p));
    auto name = stem(p);
    if (safeName(name)) {
        // A name-only match is a clue, not proof. Only offer app data with a second identity match.
        bool confirmed = lower(p.name) == name && p.record.icon == p.exe;
        for (auto id : {FOLDERID_LocalAppData, FOLDERID_RoamingAppData, FOLDERID_ProgramData}) {
            auto base = known(id);
            if (base.empty())
                continue;
            auto folder = fs::path(base) / name;
            if (folder == dir || library::under(p.exe, folder) || library::under(folder, dir))
                continue;
            if (id == FOLDERID_ProgramData) {
                add(folder, L"共享数据", false);
                continue;
            }
            // Caches can be removed without touching the rest of the profile.
            for (auto sub : {L"Cache", L"Code Cache", L"GPUCache", L"Temp"}) {
                add(folder / sub, L"应用缓存", confirmed);
            }
            add(folder, L"用户数据与缓存", confirmed);
        }
        wchar_t tmp[MAX_PATH]{};
        auto len = GetTempPathW(MAX_PATH, tmp);
        if (len && len < MAX_PATH)
            add(fs::path(tmp) / name, L"同名临时目录", false);
        collectValues(p, HKEY_CURRENT_USER, L"Software\\" + name, false);
        collectValues(p, HKEY_LOCAL_MACHINE, L"Software\\" + name, false);
    }
    collectValues(p, HKEY_CURRENT_USER, runKey, true);
    collectValues(p, HKEY_LOCAL_MACHINE, runKey, true);
    inspectServices(p, progress);
    inspectTasks(p, progress);
    if (p.inspectOnly)
        for (auto &i : p.items) {
            i.selected = false;
            i.kind = Kind::Inspect;
        }
}
bool recycle(const Item &item, Progress &progress) {
    if (item.kind != Kind::File || !item.snapshot.valid || protectedPath(item.path) ||
        snapshot(item.path, progress) != item.snapshot || progress.cancel)
        return false;
    Microsoft::WRL::ComPtr<IFileOperation> op;
    Microsoft::WRL::ComPtr<IShellItem> file;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&op))) ||
        FAILED(SHCreateItemFromParsingName(item.path.c_str(), nullptr, IID_PPV_ARGS(&file))) ||
        FAILED(op->SetOperationFlags(FOFX_RECYCLEONDELETE | FOF_ALLOWUNDO | FOF_WANTNUKEWARNING |
                                     FOF_NOCONFIRMMKDIR | FOF_SILENT | FOFX_EARLYFAILURE)) ||
        FAILED(op->DeleteItem(file.Get(), nullptr)) || FAILED(op->PerformOperations()))
        return false;
    BOOL aborted = TRUE;
    return SUCCEEDED(op->GetAnyOperationsAborted(&aborted)) && !aborted && gone(item.path);
}
wstring escapeReg(wstring text) {
    wstring out;
    for (auto c : text) {
        if (c == L'\\' || c == L'"')
            out += L'\\';
        out += c;
    }
    return out;
}
bool removeValue(const Plan &p, const Item &item) {
    if (item.kind != Kind::Value || item.value.empty() ||
        item.value.find_first_of(L"\r\n") != wstring::npos ||
        item.raw.find_first_of(L"\r\n") != wstring::npos)
        return false;
    if (item.subkey == runKey) {
        if (!exactCommand(p, item.raw))
            return false;
    } else if (!safeName(stem(p)) || stem(p).find_first_of(L"[]") != wstring::npos ||
               item.subkey != L"Software\\" + stem(p) || clean(item.raw) != p.exe)
        return false;
    Key k(HKEY_CURRENT_USER, item.subkey, KEY_QUERY_VALUE | KEY_SET_VALUE);
    if (!k.h || k.read(item.value.c_str(), true) != item.raw)
        return false;
    auto dir = dataDir / L"UninstallBackups";
    error_code ec;
    fs::create_directories(dir, ec);
    if (ec || !regularPath(dir))
        return false;
    GUID g{};
    wchar_t id[48];
    if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, id, 48))
        return false;
    auto file = dir / (wstring(id) + L".reg");
    auto text = L"\xfeffWindows Registry Editor Version 5.00\r\n\r\n[HKEY_CURRENT_USER\\" + item.subkey +
                L"]\r\n\"" + escapeReg(item.value) + L"\"=\"" + escapeReg(item.raw) + L"\"\r\n";
    HANDLE h =
        CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    DWORD wrote = 0;
    bool ok = WriteFile(h, text.data(), DWORD(text.size() * 2), &wrote, nullptr) &&
              wrote == text.size() * 2 && FlushFileBuffers(h);
    CloseHandle(h);
    return ok && k.read(item.value.c_str(), true) == item.raw &&
           RegDeleteValueW(k.h, item.value.c_str()) == ERROR_SUCCESS;
}
bool samePlan(const Plan &a, const Plan &b) {
    return a.route == b.route && a.name == b.name && a.exe == b.exe && a.tool == b.tool && a.args == b.args &&
           a.identity == b.identity && a.record == b.record && a.portable == b.portable &&
           a.shared == b.shared && a.toolStamp == b.toolStamp;
}
bool launch(Plan &p, Progress &progress) {
    Plan now;
    now.app = p.app;
    if (p.route == Route::System || !samePlan(p, identify(now, progress)) || progress.cancel)
        return false;
    if (p.route == Route::Store)
        return packageFor(p.args, p.identity) == p.identity;
    if (p.route == Route::Portable) {
        Item item{L"便携应用", parent(p), Kind::File, true, p.portable};
        return recycle(item, progress);
    }
    SHELLEXECUTEINFOW si{sizeof(si)};
    si.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    si.lpVerb = L"open";
    si.lpFile = p.tool.c_str();
    si.lpParameters = p.args.empty() ? nullptr : p.args.c_str();
    si.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&si))
        return false;
    struct Process {
        HANDLE h;
        ~Process() {
            if (h)
                CloseHandle(h);
        }
    } child{si.hProcess};
    unsigned exited = 0;
    // Uninstallers often spawn a child and exit. A process exit alone cannot confirm removal.
    for (int i = 0; i < 1800 && !progress.cancel; ++i) {
        if (absent(p.record) && (p.exe.empty() || gone(p.exe)))
            return true;
        if (child.h && p.route != Route::Steam && WaitForSingleObject(child.h, 0) == WAIT_OBJECT_0) {
            DWORD result = 0;
            if (GetExitCodeProcess(child.h, &result) &&
                (result == ERROR_INSTALL_USEREXIT || result == ERROR_CANCELLED))
                return false;
            if (++exited > 60)
                return false;
        }
        Sleep(500);
    }
    return false;
}
bool overlaps(const Item &a, const Item &b) {
    return a.kind == Kind::File && b.kind == Kind::File &&
           (lower(a.path) == lower(b.path) || library::under(a.path, b.path) ||
            library::under(b.path, a.path));
}
void toggle(vector<Item> &items, size_t index) {
    if (index >= items.size() || items[index].kind == Kind::Inspect)
        return;
    auto &picked = items[index];
    picked.selected = !picked.selected;
    if (picked.selected)
        for (auto &other : items)
            if (&other != &picked && other.selected && overlaps(picked, other))
                other.selected = false;
}
void cleanSelected(Plan &p, Progress &progress) {
    if (!p.removed || p.inspectOnly || (!p.exe.empty() && !gone(p.exe)) ||
        (p.record.hive && !absent(p.record)))
        throw runtime_error("changed");
    for (auto &a : p.items)
        if (a.selected)
            for (auto &b : p.items)
                if (&a != &b && b.selected && overlaps(a, b))
                    throw runtime_error("overlap");
    for (auto &item : p.items) {
        if (progress.cancel)
            break;
        if (!item.selected || item.kind == Kind::Inspect)
            continue;
        if ((!p.exe.empty() && !gone(p.exe)) || (p.record.hive && !absent(p.record)))
            throw runtime_error("changed");
        if (item.kind == Kind::Value ? removeValue(p, item) : recycle(item, progress))
            p.cleaned++;
        else
            p.skipped++;
    }
}
} // namespace removal
