#pragma once
namespace release {
struct Process {
    PROCESS_INFORMATION pi{};
    ~Process() {
        if (pi.hThread)
            CloseHandle(pi.hThread);
        if (pi.hProcess)
            CloseHandle(pi.hProcess);
    }
    bool start(const fs::path &exe, const wstring &args, DWORD flags = 0) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        auto command = L"\"" + exe.wstring() + L"\" " + args;
        return CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, flags, nullptr,
                              exe.parent_path().c_str(), &si, &pi) != FALSE;
    }
};
wstring readyName(DWORD pid) {
    return L"Local\\Lanpad.Boot." + to_wstring(pid);
}
void signalReady() {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, readyName(GetCurrentProcessId()).c_str());
    if (event) {
        SetEvent(event);
        CloseHandle(event);
    }
}
// The updater controls only its own newly launched child. Require a fully initialized UI.
bool boot(const fs::path &exe, bool tray) {
    Process child;
    if (!child.start(exe, tray ? L"--updated-tray" : L"--updated", CREATE_SUSPENDED))
        return false;
    auto event = CreateEventW(nullptr, TRUE, FALSE, readyName(child.pi.dwProcessId).c_str());
    if (event && ResumeThread(child.pi.hThread) != DWORD(-1)) {
        HANDLE objects[] = {child.pi.hProcess, event};
        auto status = WaitForMultipleObjects(2, objects, FALSE, 45000);
        CloseHandle(event);
        if (status == WAIT_OBJECT_0 + 1 && WaitForSingleObject(child.pi.hProcess, 1250) == WAIT_TIMEOUT)
            return true;
    } else if (event)
        CloseHandle(event);
    if (WaitForSingleObject(child.pi.hProcess, 0) == WAIT_TIMEOUT) {
        TerminateProcess(child.pi.hProcess, 3);
        WaitForSingleObject(child.pi.hProcess, 5000);
    }
    return false;
}
bool startHelper(const fs::path &exe, bool tray, bool online) {
    if (exe.filename() != L"Lanpad.exe")
        return false;
    auto dir = exe.parent_path() / L"Updates";
    auto file = dir / (online ? L"online.lpu" : L"Lanpad.lpu");
    if (verify(read(file)) <= current)
        return false;
    auto runner = dir / L"Lanpad.apply.exe";
    if (!CopyFileW(exe.c_str(), runner.c_str(), FALSE))
        return false;
    Process helper;
    return helper.start(runner, L"--apply " + to_wstring(GetCurrentProcessId()) +
                                    (tray ? L" tray" : L" show") + (online ? L" online" : L" offline"));
}
int apply(const fs::path &runner, const wstring &args) {
    if (runner.filename() != L"Lanpad.apply.exe" || runner.parent_path().filename() != L"Updates")
        return 2;
    auto fields = split(args, L' ');
    if (fields.size() != 4 || fields[1].find_first_not_of(L"0123456789") != wstring::npos)
        return 2;
    auto dir = runner.parent_path(), root = dir.parent_path();
    bool tray = fields[2] == L"tray";
    auto file = dir / (fields[3] == L"online" ? L"online.lpu" : L"Lanpad.lpu");
    auto exe = root / L"Lanpad.exe", backup = root / L"Lanpad.previous.exe";
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(fields[1].c_str(), nullptr, 10));
    if (parent) {
        auto status = WaitForSingleObject(parent, 45000);
        CloseHandle(parent);
        if (status != WAIT_OBJECT_0)
            return 3;
    }
    if (FindWindowW(ClassName, nullptr))
        return 4;
    // A leftover helper must never install over a different build.
    auto original = read(exe);
    if (original.empty() || original != read(runner))
        return 7;
    auto data = read(file);
    auto pending = dir / L"applying.lpu";
    bool moved = MoveFileExW(file.c_str(), pending.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (moved && swapPayload(root, data, current)) {
        if (boot(exe, tray)) {
            DeleteFileW(pending.c_str());
            MoveFileExW(backup.c_str(), (dir / L"Lanpad.previous.exe").c_str(), MOVEFILE_REPLACE_EXISTING);
            return 0;
        }
        if (!MoveFileExW(backup.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            MessageBoxW(nullptr, L"恢复失败，请在安装目录中保留数据并重新安装岚。", L"岚 · 更新",
                        MB_ICONERROR);
            return 5;
        }
    }
    if (moved)
        MoveFileExW(pending.c_str(), (dir / L"failed.lpu").c_str(), MOVEFILE_REPLACE_EXISTING);
    Process restored;
    restored.start(exe, tray ? L"--restored-tray" : L"--restored");
    MessageBoxW(nullptr, L"更新没有完成，已保留原版本。请稍后重试。", L"岚 · 更新", MB_ICONINFORMATION);
    return 6;
}
} // namespace release
