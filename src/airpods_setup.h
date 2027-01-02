#pragma once
#include "packed_resource.h"

// Only opened by the explicit settings action or the packaging self-tests.
namespace airsetup {
constexpr wchar_t driver[] = L"USBip-0.9.8.1-x64.exe";
constexpr wchar_t driverUrl[] = L"/vadimgrn/usbip-win2/releases/download/v.0.9.8.1/USBip-0.9.8.1-x64.exe";
constexpr char digest[] = "38cad6d4432b52d5bb9409d9ad03b72fdffc4ada4cd3a48fbeca1a2752a8518a";
constexpr DWORD driverSize = 26083632;

inline bool saveNew(const fs::path &file, const void *bytes, DWORD size) {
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
inline bool extract(int id, const fs::path &file) {
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    auto n = resource ? SizeofResource(nullptr, resource) : 0;
    auto bytes = n ? static_cast<BYTE *>(LockResource(LoadResource(nullptr, resource))) : nullptr;
    if (!bytes || n <= 4)
        return false;
    if (id != 204)
        return saveNew(file, bytes, n);
    std::vector<BYTE> out;
    return unpackResource(bytes, n, 8u << 20, out) && saveNew(file, out.data(), DWORD(out.size()));
}
inline DWORD launch(const fs::path &exe, const wchar_t *argument) {
    auto line = L"\"" + exe.wstring() + L"\" " + argument;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        exe.parent_path().c_str(), &si, &pi))
        return DWORD(-1);
    CloseHandle(pi.hThread);
    DWORD rc = DWORD(-1);
    if (WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess);
    return rc;
}
struct Temp {
    fs::path dir;
    ~Temp() {
        for (const auto *name : {driver, L"LanpadAir.exe", L"LanpadAir-source.zip"})
            DeleteFileW((dir / name).c_str());
        RemoveDirectoryW(dir.c_str());
    }
};
inline bool valid(const release::Bytes &file) {
    return file.size() == driverSize && release::hashOf(file) == digest;
}
inline bool run(bool check, bool sourceOnly = false, bool testDownload = false) {
    GUID nonce{};
    wchar_t name[40]{};
    if (FAILED(CoCreateGuid(&nonce)) || !StringFromGUID2(nonce, name, 40))
        return false;
    const auto updates = home / L"Updates", dir = updates / name;
    std::error_code ec;
    fs::create_directories(updates, ec);
    if (ec || !CreateDirectoryW(dir.c_str(), nullptr))
        return false;
    Temp cleanup{dir};
    auto exe = dir / L"LanpadAir.exe", zip = dir / L"LanpadAir-source.zip";
    if ((sourceOnly || check) && !extract(205, zip))
        return false;
    if (sourceOnly)
        return MoveFileExW(zip.c_str(), (updates / L"LanpadAir-source.zip").c_str(),
                           MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (!extract(204, exe) || (check && launch(exe, L"--check") != 0))
        return false;
    auto cache = updates / L"USBip-0.9.8.1-x64.bin";
    bool local = !testDownload && fs::is_regular_file(cache, ec);
    if (!check) {
        auto probe = launch(exe, L"--needs-driver");
        if (probe == 0)
            return launch(exe, L"--manage") != DWORD(-1);
        if (probe != 20)
            return false;
    } else if (!local && !testDownload)
        return true;
    {
        auto payload = local ? release::read(cache) : release::Bytes{};
        if (!valid(payload)) {
            if (check && !testDownload)
                return false;
            if (!check &&
                MessageBoxW(
                    nullptr,
                    L"首次启用需要从 GitHub 下载 USB/IP 组件（24.88 MiB）。下载并校验后，将单独确认安装。"
                    L"\n\n仅查看蓝牙电量无需下载。现在下载吗？",
                    L"岚 · AirPods 增强",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONINFORMATION | MB_SETFOREGROUND) != IDYES)
                return true;
            release::Transfer state;
            Microsoft::WRL::ComPtr<IProgressDialog> progress;
            if (!check && SUCCEEDED(CoCreateInstance(CLSID_ProgressDialog, nullptr, CLSCTX_INPROC_SERVER,
                                                     IID_PPV_ARGS(&progress)))) {
                progress->SetTitle(L"岚 · AirPods 增强");
                progress->SetLine(1, L"正在下载 USB/IP 组件", FALSE, nullptr);
                progress->SetProgress64(0, driverSize);
                progress->StartProgressDialog(nullptr, nullptr, PROGDLG_AUTOTIME, nullptr);
            }
            payload = release::fetchHost(L"github.com", driverUrl, driverSize, state, progress.Get(), true);
            if (progress)
                progress->StopProgressDialog();
            if (state.cancel)
                return !check;
            if (!valid(payload)) {
                if (!check)
                    MessageBoxW(nullptr,
                                L"下载未完成或文件校验未通过，没有安装驱动。可稍后重试或使用岚离线安装包。",
                                L"岚 · AirPods 增强", MB_ICONWARNING | MB_OK);
                return !check;
            }
        }
        if (!saveNew(dir / driver, payload.data(), driverSize))
            return false;
    }
    // The elevated installer rechecks the copy in Program Files before executing it.
    if (launch(exe, L"--check-usb") != 0)
        return false;
    return check || launch(exe, L"--manage") != DWORD(-1);
}
inline void manage() {
    static std::atomic_bool busy{false};
    if (busy.exchange(true))
        return;
    try {
        std::thread([] {
            const auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            bool ok = false;
            try {
                ok = run(false);
            } catch (...) {
            }
            if (SUCCEEDED(hr))
                CoUninitialize();
            if (!ok)
                MessageBoxW(nullptr, L"无法启动耳机组件。请检查安装目录写入权限，或重新安装完整版岚。", L"岚",
                            MB_OK | MB_ICONWARNING);
            busy = false;
        }).detach();
    } catch (...) {
        busy = false;
    }
}
} // namespace airsetup
