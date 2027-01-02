#pragma once
// The signed update format carries only Lanpad.exe. Keep the companion and its
// corresponding source in RCDATA, never map or start them during normal startup.
namespace airsetup {
inline bool extract(int id, const fs::path &file) {
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    auto size = resource ? SizeofResource(nullptr, resource) : 0;
    auto bytes = size ? LockResource(LoadResource(nullptr, resource)) : nullptr;
    if (!bytes)
        return false;
    auto handle =
        CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    DWORD wrote = 0;
    bool ok = WriteFile(handle, bytes, size, &wrote, nullptr) && wrote == size;
    CloseHandle(handle);
    if (!ok)
        DeleteFileW(file.c_str());
    return ok;
}
inline bool run(bool check, bool sourceOnly = false) {
    GUID nonce{};
    wchar_t name[40]{};
    if (FAILED(CoCreateGuid(&nonce)) || !StringFromGUID2(nonce, name, 40))
        return false;
    auto updates = home / L"Updates";
    auto dir = updates / name;
    std::error_code ec;
    fs::create_directories(updates, ec);
    if (ec || !CreateDirectoryW(dir.c_str(), nullptr))
        return false;
    auto exe = dir / L"LanpadAir.exe", zip = dir / L"LanpadAir-source.zip";
    bool ok = extract(205, zip);
    if (ok && !check)
        ok = MoveFileExW(zip.c_str(), (updates / L"LanpadAir-source.zip").c_str(), MOVEFILE_REPLACE_EXISTING);
    if (ok && !sourceOnly) {
        ok = extract(204, exe);
        if (ok) {
            auto line = L"\"" + exe.wstring() + (check ? L"\" --check" : L"\" --manage");
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            ok = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si,
                                &pi);
            if (ok) {
                CloseHandle(pi.hThread);
                DWORD rc = 1;
                ok = WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                     GetExitCodeProcess(pi.hProcess, &rc) && (!check || !rc);
                CloseHandle(pi.hProcess);
            }
        }
    }
    DeleteFileW(exe.c_str());
    DeleteFileW(zip.c_str());
    RemoveDirectoryW(dir.c_str());
    return ok;
}
inline void manage() {
    static std::atomic_bool busy{false};
    if (busy.exchange(true))
        return;
    try {
        std::thread([] {
            bool launched = false;
            try {
                launched = run(false);
            } catch (...) {
            }
            if (!launched)
                MessageBoxW(nullptr,
                            L"无法启动耳机组件。请确认安装目录可写，且使用包含 AirPods 增强的岚安装包。", L"岚",
                            MB_OK | MB_ICONINFORMATION);
            busy = false;
        }).detach();
    } catch (...) {
        busy = false;
    }
}
} // namespace airsetup
