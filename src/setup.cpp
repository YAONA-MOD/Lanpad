#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
using namespace std;
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
bool installFile(int id, fs::path where) {
    auto data = FindResourceW(nullptr, MAKEINTRESOURCE(id), RT_RCDATA);
    if (!data)
        return false;
    auto payload = LockResource(LoadResource(nullptr, data));
    if (!payload)
        return false;
    auto tmp = where;
    tmp += L".installing";
    ofstream f(tmp, ios::binary | ios::trunc);
    f.write((const char *)payload, SizeofResource(nullptr, data));
    f.close();
    if (!f.good())
        return false;
    error_code ec;
    if (fs::exists(where, ec)) {
        auto old = where;
        old += L".bak";
        return ReplaceFileW(where.c_str(), tmp.c_str(), old.c_str(), 0, nullptr, nullptr) != FALSE;
    }
    return MoveFileExW(tmp.c_str(), where.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
}
bool install(fs::path dir, bool check) {
    error_code ec;
    fs::create_directories(dir / L"Updates", ec);
    if (ec)
        return false;
    fs::create_directories(dir / L"data", ec);
    if (ec)
        return false;
    auto exe = dir / L"Lanpad.exe";
    if (!installFile(202, dir / L"pypinyin-LICENSE.txt") || !installFile(201, exe))
        return false;
    if (check)
        return true;
    wchar_t programs[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PROGRAMS | CSIDL_FLAG_CREATE, nullptr, 0, programs)))
        return false;
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
        FAILED(link.As(&file)) || FAILED(link->SetPath(exe.c_str())) ||
        FAILED(link->SetWorkingDirectory(dir.c_str())) ||
        FAILED(file->Save((fs::path(programs) / L"岚 · 启动台.lnk").c_str(), TRUE)))
        return false;
    return INT_PTR(ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL)) > 32;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmd, int) {
    bool check = wstring(cmd) == L"--test-install";
    wchar_t root[32768] = {};
    const auto title = L"岚 · 启动台";
    if (check)
        GetModuleFileNameW(nullptr, root, 32768);
    else if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, root)))
        return 1;
    fs::path dir =
        check ? fs::path(root).parent_path() / L"install-check" : fs::path(root) / L"Programs" / L"Lanpad";
    if (!check) {
        if (FindWindowW(L"Lanpad.Native.Launcher.1", nullptr)) {
            MessageBoxW(nullptr, L"请先从托盘退出正在运行的岚启动台，再进行安装。", title,
                        MB_ICONINFORMATION);
            return 1;
        }
        auto note = L"将为当前用户安装到\n" + dir.wstring() +
                    L"\n\n创建开始菜单快捷方式，保留安装目录中已有的数据。\n独立安装不会复制便携版的个人布局"
                    L"。继续安装吗？";
        if (MessageBoxW(nullptr, note.c_str(), title, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
            return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool ok = false;
    try {
        ok = install(dir, check);
    } catch (...) {
    }
    CoUninitialize();
    if (!ok && !check)
        MessageBoxW(nullptr, L"安装失败，请确认文件可写且旧版已经退出。", title, MB_ICONERROR);
    return ok ? 0 : 1;
}
