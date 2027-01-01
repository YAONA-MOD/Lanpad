// 将此进程的 HKCU 重定向到随机测试键。仅用测试程序自身模拟卸载程序。
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "catalog.h"
#include "library.h"
#include "removal.h"
#include <iostream>
using namespace removal;
void check(bool yes, const char *msg) {
    std::cout << (yes ? "PASS " : "FAIL ") << msg << std::endl;
    if (!yes)
        throw std::runtime_error(msg);
}
void setValue(const wstring &path, const wstring &name, const wstring &value) {
    check(RegSetKeyValueW(HKEY_CURRENT_USER, path.c_str(), name.c_str(), REG_SZ, value.c_str(),
                          DWORD((value.size() + 1) * 2)) == 0,
          "fixture value");
}
int wmain(int argc, wchar_t **argv) {
    if (argc == 3 && wstring(argv[1]) == L"--sample") {
        HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, argv[2]);
        if (!event)
            return 4;
        SetEvent(event);
        CloseHandle(event);
        return 0;
    }
    if (argc == 2 && wstring(argv[1]) == L"--cancel")
        return ERROR_INSTALL_USEREXIT;
    if (argc != 2 || !fs::create_directory(argv[1]))
        return 2;
    RoInitialize(RO_INIT_SINGLETHREADED);
    GUID g{};
    wchar_t id[48]{};
    if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, id, 48))
        return 3;
    wstring temp = L"Software\\LanpadIsolated" + wstring(id);
    HKEY fake{};
    DWORD disp = 0;
    check(RegCreateKeyExW(HKEY_CURRENT_USER, temp.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                          KEY_ALL_ACCESS, nullptr, &fake, &disp) == 0 &&
              disp == REG_CREATED_NEW_KEY,
          "test hive");
    check(RegOverridePredefKey(HKEY_CURRENT_USER, fake) == 0, "redirect registry within test process");
    int result = 0;
    try {
        home = fs::absolute("Lanpad");
        dataDir = fs::absolute(argv[1]);
        auto folder = dataDir / "QaSuite54";
        fs::create_directories(folder);
        auto exe = folder / L"QaSuite54.exe", un = folder / L"unins000.exe";
        auto reg = arp + wstring(id);
        ofstream(exe) << "dummy";
        wchar_t self[MAX_PATH]{};
        check(GetModuleFileNameW(nullptr, self, MAX_PATH) && fs::copy_file(self, un),
              "copy fixture executable");
        setValue(reg, L"DisplayName", L"QaSuite54");
        setValue(reg, L"DisplayIcon", L"\"" + exe.wstring() + L"\",0");
        setValue(reg, L"InstallLocation", folder.wstring() + L"\\");
        auto command = L"\"" + un.wstring() + L"\"";
        setValue(reg, L"UninstallString", command + L" --cancel");
        Plan input;
        input.app = {L"QaSuite54", exe.wstring()};
        Progress progress;
        auto plan = identify(input, progress);
        check(plan.route == Route::Win32 && plan.record.icon == lower(exe.wstring()) &&
                  plan.tool == lower(un.wstring()),
              "exact Win32 binding");
        setValue(reg + L"other", L"DisplayName", L"QaSuite54");
        setValue(reg + L"other", L"DisplayIcon", exe.wstring());
        check(identify(input, progress).route == Route::System, "refuse ambiguous entries");
        RegDeleteKeyW(HKEY_CURRENT_USER, (reg + L"other").c_str());
        setValue(reg, L"UninstallString", L"cmd.exe /c test");
        check(identify(input, progress).route == Route::System, "no cmd fallback");
        check(!absent(plan.record) && !gone(plan.exe), "installed state detected");
        setValue(reg, L"UninstallString", command + L" --cancel");
        check(!removal::launch(plan, progress) && fs::exists(exe), "cancel keeps target intact");
        auto label = L"Local\\LanTest" + wstring(id);
        auto event = CreateEventW(nullptr, TRUE, FALSE, label.c_str());
        check(event && GetLastError() != ERROR_ALREADY_EXISTS, "isolated completion event");
        setValue(reg, L"UninstallString", command + L" --sample " + label);
        plan = identify(input, progress);
        check(plan.route == Route::Win32 && plan.tool == lower(un.wstring()) && plan.record.key == id,
              "fixture only");
        jthread simulator([&] {
            if (WaitForSingleObject(event, 8000) == WAIT_OBJECT_0) {
                Sleep(650);
                error_code ec;
                fs::remove(exe, ec);
                RegDeleteKeyW(HKEY_CURRENT_USER, reg.c_str());
            } else
                progress.cancel = true;
        });
        auto launched = removal::launch(plan, progress);
        simulator.join();
        CloseHandle(event);
        check(launched, "external exit waits for delayed sample removal");
        fs::remove(un);
        check(absent(plan.record) && gone(plan.exe), "uninstalled state detected");
        plan.removed = true;
        auto cfg = wstring(L"Software\\qasuite54");
        setValue(cfg, L"Exe", exe.wstring());
        setValue(cfg, L"Second", exe.wstring() + L".old");
        collectValues(plan, HKEY_CURRENT_USER, cfg, false);
        check(plan.items.size() == 1 && !plan.items[0].selected, "exact path only, unchecked");
        plan.items[0].selected = true;
        setValue(cfg, L"Exe", L"changed");
        cleanSelected(plan, progress);
        check(plan.skipped == 1 && Key(HKEY_CURRENT_USER, cfg).read(L"Exe") == L"changed",
              "skip changed value");
        setValue(cfg, L"Exe", exe.wstring());
        cleanSelected(plan, progress);
        check(plan.cleaned == 1 && Key(HKEY_CURRENT_USER, cfg).read(L"Exe").empty() &&
                  Key(HKEY_CURRENT_USER, cfg).read(L"Second") == exe.wstring() + L".old",
              "only selected value removed");
        auto backup = fs::directory_iterator(dataDir / L"UninstallBackups")->path();
        check(fs::file_size(backup) > 80, "restore file present");

        vector<wchar_t> text(fs::file_size(backup) / 2);
        ifstream file(backup, ios::binary);
        file.read((char *)text.data(), text.size() * 2);
        wstring contents(text.begin(), text.end());
        check(contents.starts_with(L"\xfeffWindows Registry Editor Version 5.00") &&
                  contents.find(escapeReg(exe.wstring())) != wstring::npos,
              "restore file includes exact value");
        fs::remove(folder);
    } catch (...) {
        result = 1;
    }
    RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    RegCloseKey(fake);
    if (RegDeleteTreeW(HKEY_CURRENT_USER, temp.c_str()) != ERROR_SUCCESS)
        result = 1;
    RoUninitialize();
    return result;
}
