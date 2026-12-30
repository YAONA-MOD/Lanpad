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
        cout << "Discovery tests passed\n";
    } catch (const exception &e) {
        cerr << e.what() << "\n";
        rc = 1;
    }
    CoUninitialize();
    return rc;
}
