// 只在指定的空测试目录中写入样例。无需安装启动台、修改系统注册表或打开真实应用。
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "catalog.h"
#include "library.h"
#include <iostream>

void check(bool ok, const char *message) {
    if (!ok)
        throw runtime_error(message);
}
void shortcut(const fs::path &file, const fs::path &exe, const wchar_t *args = L"") {
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    Microsoft::WRL::ComPtr<IPersistFile> persist;
    check(SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
              SUCCEEDED(link->SetPath(exe.c_str())) && SUCCEEDED(link->SetArguments(args)) &&
              SUCCEEDED(link.As(&persist)) && SUCCEEDED(persist->Save(file.c_str(), TRUE)),
          "create test link");
}
void verifyVolumes() {
    using namespace library;
    auto disk = dataDir / L"drive", deep = disk / L"软件" / L"a" / L"b" / L"c" / L"Portable";
    fs::create_directories(deep);
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    fs::path gui = fs::path(system) / L"notepad.exe";
    if (!fs::exists(gui))
        gui = fs::path(system) / L"charmap.exe";
    auto real = deep / L"Portable.exe", duplicate = deep.parent_path() / L"Already.exe";
    fs::copy_file(gui, real);
    fs::copy_file(gui, duplicate);
    fs::copy_file(gui, disk / L"setup.exe");
    fs::create_directory(disk / L"node_modules");
    fs::copy_file(gui, disk / L"node_modules" / L"should-skip.exe");
    fs::copy_file(fs::path(system) / L"cmd.exe", disk / L"Console.exe");
    atomicWrite(disk / L"invalid.exe", L"not a program");
    check(volumes::guiExecutable(real) && !volumes::guiExecutable(disk / L"Console.exe") &&
              !volumes::guiExecutable(disk / L"invalid.exe"),
          "PE GUI validation");
    auto link = disk / L"loop";
    error_code ec;
    fs::create_directory_symlink(disk, link, ec);
    vector<DriveScan::Candidate> batch;
    DriveScan task;
    task.start({lower(duplicate.wstring())}, {disk});
    for (int i = 0; i < 500 && !task.take(batch, 8); i++)
        Sleep(10);
    check(task.finished && !task.failed && batch.size() == 1 && batch.front().app.target == real.wstring(),
          "deep portable, skip invalid, helper, console, loop, duplicate and cache");
    if (!ec)
        fs::remove(link);
    Sources options;
    check(!options.reason(L"exe", batch.front().app, Drive), "enabled by default");
    options.drives = false;
    check(options.save(), "save drive setting");
    Sources again;
    again.load();
    check(!again.drives && again.reason(L"exe", batch.front().app, Drive) == Drive, "reload drive setting");
    again.drives = true;
    check(again.reason(L"exe", batch.front().app, Drive | Companion) == Companion, "recoverable companion");
    again.shown.insert(L"exe");
    check(!again.reason(L"exe", batch.front().app, Drive | Companion), "manual restore");
    check(volumes::auxiliaryFile(L"easyanticheat_eos.exe") &&
              !volumes::auxiliaryFile(L"rift-win64-shipping.exe"),
          "game payload and helper");
    auto shortcutId = [&](wstring url) {
        fs::path link = disk / (to_wstring(url.size()) + L".url");
        atomicWrite(link, L"[InternetShortcut]\r\nURL=" + url + L"\r\n");
        return describe({L"Demo", link.wstring()}, DesktopLink).id;
    };
    check(shortcutId(L"steam://run/1234/") == shortcutId(L"steam://rungameid/1234") &&
              shortcutId(L"steam://run/1234/a") != shortcutId(L"steam://run/1234"),
          "Steam URL variants");
    options.preferred[L"editor"] = L"editor 2026";
    options.omitted = {disk.wstring()};
    options.drives = true;
    check(options.save(), "save excluded paths");
    again.load();
    check(again.preferred == options.preferred && again.omitted == options.omitted &&
              again.reason(L"exe", batch.front().app, Drive) == Drive,
          "excluded drive app and version preferences");
    change::Plan one;
    one.changes.shallow.insert(disk);
    check(volumes::walk(
              {disk}, {}, {}, [](App, bool) {}, [](auto) {}, &one)
                  .folders == 1,
          "incremental exact directory");
    one.omit = options.omitted;
    check(
        volumes::walk({deep}, {}, {}, [](App, bool) {}, [](auto) {}, &one).folders == 0, "omit descendants");
    {
        auto fixture = dataDir;
        dataDir = fixture / L"state";
        fs::create_directory(dataDir);
        change::Plan resume;
        resume.full = resume.resume = true;
        check(change::allowed(deep, {}, true) && !change::allowed(deep, {disk.wstring()}, true),
              "safe scan roots");
        resume.save({{deep}});
        vector<vector<fs::path>> queue{{disk.root_path()}};
        resume.restore(queue);
        check(queue[0].size() == 1 && queue[0].front() == deep, "resume scan from checkpoint");
        resume.save({{deep / L".."}});
        resume.restore(queue);
        check(queue[0].front() == deep, "invalid checkpoint rejected");
        {
            change::Watch live;
            live.start({}, {disk});
            for (int i = 0; i < 150 && !live.ready; ++i)
                Sleep(10);
            check(live.ready && !live.degraded, "watcher ready");
            ofstream(deep / L"NewApp.exe") << "test";
            ofstream(deep / L"NewApp.lnk") << "test";
            change::Work delta;
            for (int i = 0; i < 100 && delta.empty(); ++i) {
                Sleep(50);
                delta = live.take();
            }
            check(delta.links && delta.shallow.contains(deep) && !delta.overflow, "file alerts coalesced");
        }
        dataDir = fixture;
    }
    stop_source cancel;
    cancel.request_stop();
    auto stopped = volumes::walk({disk}, {}, cancel.get_token(), [](App, bool) {}, [](auto) {});
    check(!stopped.folders, "cancel traversal");
    DriveScan blocked;
    for (int i = 0; i < 64; i++)
        blocked.pending.push_back({});
    blocked.start({}, {disk});
    Sleep(40);
    blocked.worker.request_stop();
    blocked.worker.join();
    check(blocked.finished && blocked.pending.size() == 64, "cancel producer under backpressure");
}
void verifyDuplicates() {
    using namespace library;
    auto base = dataDir / L"dedupe", another = base / L"other";
    fs::create_directories(another);
    auto chrome = base / L"chrome.exe";
    auto copy = another / L"chrome.exe";
    check(atomicWrite(chrome, L"one") && atomicWrite(copy, L"one"), "duplicate fixture");
    auto id = [](wstring args) {
        return duplicate::launchId(L"exe:c:\\chrome.exe\t" + args, L"c:\\chrome.exe");
    };
    check(id(L"--source-shortcut-location=start-menu") == id(L"") &&
              id(L"--profile-directory=Work") != id(L"") &&
              id(L"--source-shortcut-location=desktop --incognito") != id(L""),
          "strip only standalone launch source");
    check(duplicate::support(L"msoasb.exe") && !duplicate::support(L"excel.exe"),
          "suite helper independent of user-facing app");
    Catalog cat;
    auto add = [&](wstring key, wstring args) {
        auto f = base / (key + L".lnk");
        shortcut(f, chrome, args.c_str());
        cat.apps[key] = {key, f.wstring()};
    };
    add(L"main", L"--source-shortcut-location=start-menu");
    add(L"desktop", L"");
    add(L"profile", L"--profile-directory=Personal");
    cat.apps[L"disk"] = {L"Disk", copy.wstring()};
    cat.rules[L"disk"] = Drive;
    Result out;
    Discovery scan{out, cat};
    scan.existing();
    scan.compareEntries();
    check(out.alternatives.size() == 1 && find(out.alternatives.begin(), out.alternatives.end(),
                                               Keys{L"desktop", L"main", L"disk"}) != out.alternatives.end(),
          "detect existing shortcuts and identical disk copy");
    check(atomicWrite(copy, L"two") && duplicate::matchDrive(out.shortcutTargets, copy.wstring()).empty(),
          "same size different contents must remain distinct");
    check(duplicate::baseName(L"Editor (2)") == L"Editor" &&
              duplicate::baseName(L"Editor (2025)") == L"Editor (2025)",
          "keep explicit years");
}
void verifyDiscovery() {
    using namespace library;
    auto a = dataDir / L"One", b = dataDir / L"Two";
    fs::create_directories(a);
    fs::create_directories(b);
    auto exe = a / L"App.exe", other = b / L"Other.exe";
    check(atomicWrite(exe, L"") && atomicWrite(other, L""), "create targets");
    shortcut(a / L"App.lnk", exe);
    shortcut(b / L"App.lnk", exe);
    shortcut(b / L"Missing.lnk", b / L"missing.exe");
    shortcut(b / L"Profile.lnk", exe, L"--profile two");
    check(atomicWrite(a / L"Support.url", L"[InternetShortcut]\nURL=https://example.invalid/help\n") &&
              atomicWrite(a / L"Game.url", L"[InternetShortcut]\nURL=steam://rungameid/42\n"),
          "create urls");

    Catalog empty;
    Result result;
    Discovery scan{result, empty};
    scan.folder(a, 0, 2);
    scan.folder(b, 0, 2);
    scan.merge();
    check(result.fresh.size() == 4 && result.fresh.contains(L"app") && result.fresh.contains(L"profile") &&
              !result.fresh.contains(L"missing"),
          "dedup, arguments, broken");
    check(result.rules.at(L"game") == Game && result.rules.at(L"support") == Help, "distinguish URLs");
    check(auxiliary(L"卸载程序", L"unins000.exe", L"") == Maintenance &&
              auxiliary(L"python module docs", L"python.exe", L"") == Help &&
              auxiliary(L"应用", L"cmd.exe", L"") == SystemTool,
          "helper classes");
    shortcut(b / L"App.lnk", other);
    Result different;
    Discovery collision{different, empty};
    collision.folder(a, 0, 2);
    collision.folder(b, 0, 2);
    collision.merge();
    check(different.fresh.contains(L"app") && different.fresh.contains(L"app (2)") &&
              different.fresh.at(L"app").target != different.fresh.at(L"app (2)").target,
          "different targets must survive name collision");

    wstring old = L"z\tOld\tS\t" + other.wstring() + L"\nh\tHidden\tS\t" + exe.wstring() + L"\n";
    check(atomicWrite(dataDir / L"added.tsv", old) &&
              atomicWrite(dataDir / L"order.tsv", L"F\tfolder_1\tWork\tz|h|\n") &&
              atomicWrite(dataDir / L"screen-order.tsv", L"A\tz\nA\th\n") &&
              atomicWrite(dataDir / L"personal.tsv", L"H\th\nP\tz\nA\tz\tcustom\n") &&
              atomicWrite(dataDir / L"targets.tsv", L"z\t" + exe.wstring() + L"\n"),
          "legacy profile");
    Catalog c;
    c.load();
    map<wstring, Keys> originals;
    for (auto &file : {L"added.tsv", L"order.tsv", L"screen-order.tsv", L"personal.tsv", L"targets.tsv"})
        originals[file] = lines(dataDir / file);
    App package{L"Calc", L"Microsoft.WindowsCalculator_test!App", true};
    map<wstring, App> additions = {{L"calc", package}, {L"support", result.fresh.at(L"support")}};
    map<wstring, unsigned> rules = {{L"calc", Builtin}, {L"support", Help}};
    check(c.mergeDiscovery(additions, rules), "save scan");
    Catalog again, screen;
    again.load();
    screen.load(L"screen-order.tsv");
    check(c.root == again.root && again.root == Keys{L"folder_1", L"calc", L"support"} &&
              again.groups.at(L"folder_1").items == Keys{L"z", L"h"} &&
              screen.root == Keys{L"z", L"h", L"calc", L"support"},
          "folder, sort and display profile");
    check(again.apps.at(L"z").target == exe.wstring() && again.apps.at(L"calc").packaged &&
              again.apps.at(L"calc").shell() == L"shell:AppsFolder\\" + package.target &&
              again.rules == rules,
          "target, package and filters survive restart");
    for (auto &[file, contents] : originals)
        check(lines(dataDir / file) == contents, "legacy file unchanged");
    auto time = fs::last_write_time(dataDir / L"discovered.tsv");
    check(again.mergeDiscovery({}, rules) && fs::last_write_time(dataDir / L"discovered.tsv") == time,
          "unchanged scan does not rewrite cache");
    Sources config;
    check(config.reason(L"support", additions.at(L"support"), Help) &&
              !config.reason(L"calc", package, Builtin),
          "default visibility");
    config.shown.insert(L"support");
    config.enabled &= ~Builtin;
    config.dirs.push_back(a.wstring());
    check(config.save(), "save choices");
    Sources reload;
    reload.load();
    check(!reload.reason(L"support", additions.at(L"support"), Help) &&
              reload.reason(L"calc", package, Builtin) &&
              !reload.reason(L"x", {L"app", exe.wstring()}, CustomDir) &&
              reload.reason(L"y", {L"other", other.wstring()}, CustomDir),
          "restore overrides and directory bounds");
    Result repeat;
    Discovery next{repeat, again};
    next.existing();
    next.offer(package, 0);
    next.offer({L"App", (a / L"App.lnk").wstring()}, DesktopLink);
    next.merge();
    check(repeat.fresh.empty() && repeat.broken.empty(), "repeat scan, skipped shell enumeration");
    Result removed;
    Discovery last{removed, again};
    last.complete = true;
    last.existing();
    check(removed.broken.contains(L"calc"), "missing package after complete enumeration");
}
int wmain(int argc, wchar_t **argv) {
    if (argc != 2 || !fs::create_directory(argv[1]))
        return 2;
    dataDir = fs::absolute(argv[1]);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 3;
    int rc = 0;
    try {
        verifyDiscovery();
        verifyDuplicates();
        verifyVolumes();
        cout << "Discovery tests passed\n";
    } catch (const exception &e) {
        cerr << e.what() << "\n";
        rc = 1;
    }
    CoUninitialize();
    return rc;
}
