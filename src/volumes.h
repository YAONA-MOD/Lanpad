// Included inside library. One worker traverses local volumes, never following links.
// Only read executable headers and version resources. No binary is launched or loaded as code.
namespace volumes {
constexpr DWORD skip = FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_SYSTEM |
                       FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN;
vector<fs::path> roots() {
    vector<fs::path> result;
    auto mask = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        if (!(mask & (1u << i)))
            continue;
        wstring path = L"A:\\";
        path[0] += wchar_t(i);
        auto type = GetDriveTypeW(path.c_str());
        if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE)
            result.emplace_back(path);
    }
    return result;
}
bool skipFolder(const wstring &name) {
    static const set<wstring> omit = {L"windows",
                                      L"windows.old",
                                      L"windows defender",
                                      L"windows defender advanced threat protection",
                                      L"windows media player",
                                      L"windows nt",
                                      L"windows photo viewer",
                                      L"windows mail",
                                      L"windows sidebar",
                                      L"windows security",
                                      L"windows kits",
                                      L"internet explorer",
                                      L"microsoft update health tools",
                                      L"microsoft.net",
                                      L"reference assemblies",
                                      L"windowsapps",
                                      L"wpsystem",
                                      L"msocache",
                                      L"recovery",
                                      L"system volume information",
                                      L"cache",
                                      L"caches",
                                      L"code cache",
                                      L"gpucache",
                                      L"webcache",
                                      L"package cache",
                                      L"packages",
                                      L"temp",
                                      L"tmp",
                                      L"crashdumps",
                                      L"__pycache__",
                                      L"node_modules",
                                      L"site-packages",
                                      L"obj",
                                      L"redist",
                                      L"_commonredist",
                                      L"locales",
                                      L"plugins",
                                      L"plug-ins",
                                      L"driverstore",
                                      L"winsxs",
                                      L"uninstall",
                                      L"installer",
                                      L"logs",
                                      L"extensions",
                                      L"appdata.bak",
                                      L"shadercache",
                                      L"gpucaches",
                                      L"webview2",
                                      L"npm-cache",
                                      L"pip-cache",
                                      L"cacheddata",
                                      L"cachedextensions",
                                      L"node_cache",
                                      L"__macosx",
                                      L"appcache",
                                      L"session storage",
                                      L"local storage",
                                      L"indexeddb",
                                      L"service worker",
                                      L"systemapps",
                                      L"crashpad",
                                      L"third_party",
                                      L"__installer",
                                      L"amd64_microsoft",
                                      L"winsdk",
                                      L"ceflib",
                                      L"browsermetrics",
                                      L"backup",
                                      L"backups",
                                      L"bak",
                                      L"__tests__",
                                      L"component store",
                                      L"cef",
                                      L"resources.pak",
                                      L"app.asar.unpacked",
                                      L"updatecache"};
    return name.empty() || name.front() == L'.' || name.front() == L'$' || omit.contains(name);
}
bool gameSupport(const wstring &name) {
    return name == L"unityplayer.exe" || name == L"beservice.exe" || name == L"beservice_x64.exe" ||
           name.starts_with(L"easyanticheat") || name.starts_with(L"unrealcefsubprocess") ||
           name.starts_with(L"steamwebhelper") || name.starts_with(L"ue4prereq") ||
           name == L"gamelaunchhelper.exe" || name == L"eossdk-win64-shipping.exe";
}
bool auxiliaryFile(const wstring &file) {
    if (gameSupport(file))
        return true;
    auto stem = file.substr(0, file.size() - 4);
    if (stem.starts_with(L"old_") || stem.starts_with(L"new_") || stem.starts_with(L"lanpad-") ||
        stem.starts_with(L"vcredist") || stem.starts_with(L"vc_redist") || stem.starts_with(L"unins") ||
        stem.starts_with(L"install") || stem.starts_with(L"unpack") || stem == L"minidump" ||
        stem == L"uninstall" || stem.empty() || !usable(stem) || auxiliary(stem, file, L""))
        return true;
    for (auto part : {L"uninst",
                      L"setup",
                      L"installer",
                      L"updater",
                      L"crash",
                      L"helper",
                      L"redist",
                      L"reporter",
                      L"elevat",
                      L"cefsubprocess",
                      L"webview",
                      L"notification",
                      L"bootstrapper",
                      L"maintenance",
                      L"unins0",
                      L"diagnostic",
                      L"prereq",
                      L"pluginhost",
                      L"unitycrash",
                      L"bugreport",
                      L"repair",
                      L"卸载",
                      L"安装包",
                      L"安装程序",
                      L"诊断",
                      L"安装助手",
                      L"扩展模块",
                      L"feedback",
                      L"eula",
                      L"compatibilitycheck",
                      L"assistantservice",
                      L"autoupdate",
                      L"bugrpt",
                      L"bugtrap",
                      L"minidump",
                      L"logcollector",
                      L"gldriverquery",
                      L"gpu_detect",
                      L"_subprocess",
                      L"subproc",
                      L"webengineprocess",
                      L"qtwebengine",
                      L"browserprocess",
                      L"driverinstall",
                      L"installshield",
                      L"headless",
                      L"toastnotification",
                      L"rendererprocess",
                      L"overlayrenderer",
                      L"darkmodecheck",
                      L"registerocx",
                      L"ccxprocess",
                      L"coresync"})
        if (stem.find(part) != wstring::npos)
            return true;
    for (auto end : {L"service",       L"update",
                     L"daemon",        L"handler",
                     L"broker",        L"worker",
                     L"serverhost",    L"install",
                     L"launcherstub",  L"uninstall",
                     L"monitoring",    L"debugger",
                     L"agent",         L"32stub",
                     L"64stub",        L"background",
                     L"subprocess",    L"elevator",
                     L"telemetry",     L"upgrader",
                     L"_proxy",        L"report",
                     L"svc",           L"upgrades",
                     L"external",      L"crashpad_handler",
                     L"diagnostics",   L"dump",
                     L"plugin",        L"downloader",
                     L"notifier",      L"watchdog",
                     L"unpacker",      L"renderer",
                     L"driver",        L"starterstub",
                     L"autostart",     L"crashhandler",
                     L"injector",      L"uninstaller",
                     L"sandbox",       L"elevation",
                     L"autolaunch",    L"cleaner",
                     L"pluginhost",    L"host",
                     L"bridge",        L"tray",
                     L"diagnose",      L"error",
                     L"backgroundtask"})
        if (stem.ends_with(end))
            return true;
    return stem == L"lanpad" || stem.starts_with(L"lanpad.") || stem == L"shipping" || stem == L"autorun" ||
           stem == L"bootstrap" || stem == L"diagnose" || stem == L"remover" || stem == L"electron" ||
           stem == L"pythonw" || stem == L"javaw" || stem == L"javaws";
}
bool guiExecutable(const fs::path &path) {
    HANDLE file =
        CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    IMAGE_DOS_HEADER dos{};
    // Subsystem has the same offset for PE32 and PE32+.
    IMAGE_NT_HEADERS32 nt{};
    DWORD got = 0;
    bool ok = ReadFile(file, &dos, sizeof(dos), &got, nullptr) && got == sizeof(dos) &&
              dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew >= LONG(sizeof(dos)) &&
              dos.e_lfanew < 1024 * 1024 &&
              SetFilePointer(file, dos.e_lfanew, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
              ReadFile(file, &nt, sizeof(nt), &got, nullptr) && got == sizeof(nt) &&
              nt.Signature == IMAGE_NT_SIGNATURE &&
              (nt.FileHeader.Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE) &&
              !(nt.FileHeader.Characteristics & IMAGE_FILE_DLL) &&
              (nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
               nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) &&
              nt.OptionalHeader.Subsystem == IMAGE_SUBSYSTEM_WINDOWS_GUI;
    CloseHandle(file);
    return ok;
}
// Choose one entry per product in the same directory. A suite's dedicated shortcuts
// remain independent, as do copies installed at different paths.
wstring compactName(wstring s) {
    s = lower(s);
    erase_if(s, [](wchar_t ch) { return ch < 128 && !iswalnum(ch); });
    return s;
}
bool versionFolder(const wstring &s) {
    auto i = s.starts_with(L"app-") ? 4u : s.starts_with(L"v") ? 1u : 0u;
    return s.size() > i && iswdigit(s[i]) && s.find(L'.') != wstring::npos;
}
int score(const fs::path &p, const wstring &title) {
    auto stem = compactName(p.stem().wstring()), product = compactName(title);
    if (stem.empty() || product.empty())
        return 0;
    auto folder = p.parent_path();
    auto leaf = lower(folder.filename().wstring());
    if (leaf == L"bin" || leaf == L"bin64" || leaf == L"x64" || leaf == L"win64" || versionFolder(leaf))
        folder = folder.parent_path();
    auto dir = compactName(folder.filename().wstring());
    int rank = dir == stem ? 6 : 0;
    if (stem == product)
        rank += 4;
    else if (stem.size() >= 3 && (product.find(stem) != wstring::npos || stem.starts_with(product)))
        rank += 3;
    if (stem.ends_with(L"launcher") || stem.ends_with(L"portable") || stem.ends_with(L"shipping"))
        rank += 2;
    return rank;
}
struct Stats {
    unsigned folders = 0, files = 0, inspected = 0, found = 0, skipped = 0;
};
struct FindHandle {
    HANDLE h;
    ~FindHandle() {
        if (h != INVALID_HANDLE_VALUE)
            FindClose(h);
    }
};
} // namespace volumes
#include "changes.h"
namespace volumes {
template <class Emit, class Tick>
Stats walk(vector<fs::path> disks, set<wstring> known, stop_token stop, Emit emit, Tick tick,
           change::Plan *plan = nullptr) {
    Stats stats;
    vector<vector<fs::path>> stacks;
    for (auto &base : disks)
        stacks.push_back({base});
    if (plan)
        plan->restore(stacks);
    ULONGLONG nextSave = GetTickCount64() + 12000;
    vector<vector<fs::path>> lag;
    set<wstring> occupied, versions;
    for (auto &key : known) {
        auto p = fs::path(key);
        occupied.insert(p.parent_path().wstring());
        if (versionFolder(lower(p.parent_path().filename().wstring())))
            versions.insert(lower(p.parent_path().parent_path().wstring()) + L"\t" +
                            lower(p.filename().wstring()));
    }
    ULONGLONG slice = GetTickCount64();
    auto yield = [&] {
        while (plan && plan->pause && plan->pause->load() && !stop.stop_requested())
            Sleep(100);
        auto stamp = GetTickCount64();
        if (stamp - slice >= 8) {
            tick(stats);
            Sleep(3);
            slice = GetTickCount64();
        }
    };
    bool more = true;
    while (more && !stop.stop_requested()) {
        more = false;
        for (auto &stack : stacks) {
            if (stack.empty() || stop.stop_requested())
                continue;
            more = true;
            // 只保存上一轮已提交的遍历位置，中断时宁可重复少量目录也不漏掉排队中的入口。
            if (plan && plan->full && GetTickCount64() >= nextSave) {
                if (!lag.empty())
                    plan->save(lag);
                lag = stacks;
                nextSave = GetTickCount64() + 12000;
            }
            auto dir = move(stack.back());
            stack.pop_back();
            if (plan && plan->excluded(dir))
                continue;
            bool shallow = plan && plan->changes.shallow.contains(dir) && !plan->changes.deep.contains(dir);
            WIN32_FIND_DATAW item{};
            FindHandle handle{FindFirstFileExW((dir / L"*").c_str(), FindExInfoBasic, &item,
                                               FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH)};
            if (handle.h == INVALID_HANDLE_VALUE) {
                ++stats.skipped;
                yield();
                continue;
            }
            ++stats.folders;
            map<wstring, pair<int, App>> entries;
            auto top = stack.size();
            set<wstring> existingTitles;
            auto directory = lower(dir.wstring());
            auto leaf = lower(dir.filename().wstring());
            do {
                if (stop.stop_requested())
                    return stats;
                auto attr = item.dwFileAttributes;
                if (attr & FILE_ATTRIBUTE_DIRECTORY)
                    yield();
                if (attr & skip)
                    continue;
                if (attr & FILE_ATTRIBUTE_DIRECTORY) {
                    if (!shallow && !skipFolder(lower(item.cFileName))) {
                        auto child = dir / item.cFileName;
                        if (child != home && child != dataDir)
                            stack.push_back(move(child));
                    }
                    continue;
                }
                if ((++stats.files & 127u) == 0)
                    yield();
                wstring_view name(item.cFileName);
                if (name.size() <= 4 || _wcsicmp(item.cFileName + name.size() - 4, L".exe") ||
                    (attr & FILE_ATTRIBUTE_HIDDEN))
                    continue;
                auto path = dir / item.cFileName;
                if (known.contains(lower(path.wstring()))) {
                    existingTitles.insert(lower(productName(path)));
                    continue;
                }
                if (auxiliaryFile(lower(item.cFileName)))
                    continue;
                ++stats.inspected;
                yield();
                if (!usable(path.wstring()) || !guiExecutable(path))
                    continue;
                auto title = productName(path);
                while (!title.empty() && iswspace(title.back()))
                    title.pop_back();
                auto product = lower(title);
                if (!usable(title) || auxiliary(product, L"", L"") ||
                    product.find(L"dynamic link library") != wstring::npos ||
                    product.ends_with(L" service") || product.ends_with(L" module") ||
                    product.ends_with(L" helper") || product.ends_with(L"组件") ||
                    product.find(L"background process") != wstring::npos ||
                    product.starts_with(L"install ") || product.starts_with(L"7-zip sfx") ||
                    product.starts_with(L"nvidia package launcher") || product == L"nvidia container" ||
                    product.starts_with(L"7z self-extract") || product.starts_with(L"7-zip self-extract") ||
                    product == L"lanpad" || product == L"microsoft windows" ||
                    product == L"microsoft® windows® operating system")
                    continue;
                if (product == L"godot engine" || product == L"unity" || product == L"electron")
                    product = lower(title = path.stem().wstring());
                // Keep platform launchers separate from a game's internal runtime.
                if ((product == L"unreal engine" || product == L"ue4game" || product == L"ue5game") &&
                    lower(path.stem().wstring()).ends_with(L"-win64-shipping")) {
                    title = path.stem().wstring();
                    title.resize(title.size() - 15);
                    if (!usable(title))
                        continue;
                    product = lower(title);
                }
                auto rank = score(path, title);
                auto &best = entries[product];
                if (best.second.target.empty() || best.first < rank)
                    best = {rank, App{title, path.wstring()}};
            } while (FindNextFileW(handle.h, &item));
            if (dir == dir.root_path())
                stable_partition(stack.begin() + top, stack.end(), [](auto &p) {
                    auto n = lower(p.filename().wstring());
                    return n != L"program files" && n != L"program files (x86)" && n != L"ruanjian" &&
                           n != L"programs" && n != L"software" && n != L"apps" && n != L"软件" &&
                           n != L"应用";
                });
            for (auto &[product, best] : entries) {
                if (stop.stop_requested())
                    return stats;
                if (existingTitles.contains(product))
                    continue;
                auto file = lower(fs::path(best.second.target).filename().wstring());
                if (versionFolder(leaf)) {
                    auto id = lower(dir.parent_path().wstring()) + L"\t" + file;
                    if (!versions.insert(id).second)
                        continue;
                }
                bool child = false;
                for (auto parent = dir.parent_path(); parent != parent.root_path();
                     parent = parent.parent_path())
                    if (parent.parent_path() != parent.root_path() &&
                        occupied.contains(lower(parent.wstring()))) {
                        child = true;
                        break;
                    }
                bool uncertain =
                    child || (occupied.contains(directory) && best.first < 6) ||
                    (best.first < 3 && entries.size() > 1) || product == L"launcher" ||
                    file == L"deeplink.exe" || file == L"crack.exe" || file.starts_with(L"regist") ||
                    (entries.size() > 1 && !existingTitles.empty()) ||
                    (directory.find(L"\\programdata\\") != wstring::npos) ||
                    (directory.find(L"\\build\\") != wstring::npos) ||
                    (directory.find(L"\\microsoft visual studio\\") != wstring::npos) ||
                    (directory.find(L"\\common files\\") != wstring::npos) ||
                    (directory.find(L"\\appdata\\") != wstring::npos &&
                     directory.find(L"\\roaming\\") != wstring::npos) ||
                    leaf == L"downloads" || leaf == L"下载" || leaf == L"x64" || leaf == L"x86" ||
                    leaf == L"arm64" || (versionFolder(leaf) && best.first < 6) || leaf == L"build" ||
                    leaf == L"bin" || leaf == L"bin64" || leaf == L"runtime" || leaf == L"tools" ||
                    leaf == L"support" ||
                    (directory.find(L"\\appdata\\") != wstring::npos &&
                     directory.find(L"\\programs\\") == wstring::npos && best.first < 6);
                bool libraryGame = directory.find(L"\\steamapps\\common\\") != wstring::npos ||
                                   directory.find(L"\\epic games\\") != wstring::npos ||
                                   directory.find(L"\\gog games\\") != wstring::npos;
                if (libraryGame && file.ends_with(L"-win64-shipping.exe") &&
                    directory.ends_with(L"\\binaries\\win64") && !child && best.first >= 5)
                    uncertain = false;
                ++stats.found;
                emit(move(best.second), uncertain);
            }
            yield();
        }
    }
    tick(stats);
    return stats;
}
} // namespace volumes
struct DriveScan {
    struct Candidate {
        App app;
        bool companion;
        wstring duplicateOf;
    };
    mutex gate;
    condition_variable_any room;
    deque<Candidate> pending;
    atomic<unsigned> folders = 0, inaccessible = 0;
    atomic<bool> finished = false, failed = false, interacting = false, paused = false;
    jthread worker; // Last member: stopped and joined before the queue is destroyed.

    void start(set<wstring> known, vector<fs::path> roots = {}, duplicate::Targets links = {},
               change::Plan plan = {}) {
        worker = jthread([this, paths = move(known), disks = move(roots), links = move(links),
                          plan = move(plan)](stop_token stop) mutable {
            DWORD mode = 0;
            SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);
            if (!SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN))
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
            try {
                auto push = [&](App app, bool companion) {
                    companion |= duplicate::support(lower(fs::path(app.target).filename().wstring()));
                    auto match = companion ? wstring{} : duplicate::matchDrive(links, app.target);
                    unique_lock lock(gate);
                    if (room.wait(lock, stop, [&] { return pending.size() < 64; }))
                        pending.push_back({move(app), companion, move(match)});
                };
                auto tick = [&](const volumes::Stats &s) {
                    folders = s.folders;
                    inaccessible = s.skipped;
                    if (interacting && !stop.stop_requested())
                        Sleep(22);
                };
                plan.pause = &paused;
                if (disks.empty() && plan.changes.empty())
                    disks = volumes::roots();
                for (auto &p : plan.changes.shallow)
                    if (!plan.changes.deep.contains(p) && change::allowed(p, plan.omit, true))
                        disks.push_back(p);
                for (auto &p : plan.changes.deep)
                    if (change::allowed(p, plan.omit, true))
                        disks.push_back(p);
                volumes::walk(move(disks), move(paths), stop, push, tick, &plan);
            } catch (...) {
                failed = true;
            }
            finished = true;
        });
    }
    bool take(vector<Candidate> &items, size_t limit) {
        unique_lock lock(gate, try_to_lock);
        if (!lock)
            return false;
        while (!pending.empty() && items.size() < limit) {
            items.emplace_back(move(pending.front()));
            pending.pop_front();
        }
        bool done = finished && pending.empty();
        lock.unlock();
        if (!items.empty())
            room.notify_one();
        return done;
    }
};
