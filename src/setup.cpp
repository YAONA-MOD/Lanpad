#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "packed_resource.h"
#include <shlobj.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <gdiplus.h>
#include <shlwapi.h>
#include <windowsx.h>
#include <memory>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "dwmapi.lib")
#include <dwmapi.h>
using namespace std;
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

fs::path installationPath(fs::path parent) {
    if (!parent.is_absolute() || parent.empty() || PathIsUNCW(parent.c_str()))
        return {};
    parent = parent.lexically_normal();
    while (parent != parent.root_path() && parent.filename().empty())
        parent = parent.parent_path();
    if (_wcsicmp(parent.filename().c_str(), L"Lanpad") != 0)
        parent /= L"Lanpad";
    return parent;
}
constexpr wchar_t appKey[] = L"Software\\Lanpad";
bool existing(const fs::path &dir) {
    auto path = dir / L"Lanpad.exe";
    DWORD ignored = 0, len = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (!len || len > 1048576)
        return false;
    auto p = make_unique<BYTE[]>(len);
    wchar_t *title = nullptr;
    UINT count = 0;
    return GetFileVersionInfoW(path.c_str(), 0, len, p.get()) &&
           VerQueryValueW(p.get(), L"\\StringFileInfo\\080404B0\\ProductName", (void **)&title, &count) &&
           count > 0 && title && wstring(title) == L"Lanpad";
}
fs::path lastInstall() {
    wchar_t path[32768]{};
    DWORD len = sizeof(path);
    if (RegGetValueW(HKEY_CURRENT_USER, appKey, L"InstallDir", RRF_RT_REG_SZ, nullptr, path, &len) ==
            ERROR_SUCCESS &&
        installationPath(path) == fs::path(path) && existing(path))
        return path;
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path)))
        return {};
    return installationPath(fs::path(path) / L"Programs");
}
bool installFile(int id, fs::path where, HMODULE module = nullptr) {
    auto data = FindResourceW(module, MAKEINTRESOURCE(id), RT_RCDATA);
    if (!data)
        return false;
    auto payload = LockResource(LoadResource(module, data));
    if (!payload)
        return false;
    auto size = SizeofResource(module, data);
    vector<BYTE> program;
    if (id == 207) {
        if (!unpackResource(static_cast<const BYTE *>(payload), size, 64u << 20, program))
            return false;
        payload = program.data();
        size = DWORD(program.size());
    }
    auto tmp = where;
    tmp += L".installing";
    ofstream f(tmp, ios::binary | ios::trunc);
    f.write((const char *)payload, size);
    f.close();
    if (!f.good())
        return false;
    if (id == 201 || id == 207) {
        // Reuse the corresponding source in the staged program, without executing it.
        auto image = LoadLibraryExW(tmp.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE |
                                                         LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        bool saved = image && installFile(205, where.parent_path() / L"LanpadAir-source.zip", image);
        if (image)
            FreeLibrary(image);
        if (!saved) {
            DeleteFileW(tmp.c_str());
            return false;
        }
    }
    error_code ec;
    if (fs::exists(where, ec)) {
        if (id == 206)
            return ReplaceFileW(where.c_str(), tmp.c_str(), nullptr, 0, nullptr, nullptr) != FALSE;
        auto old = where.parent_path() / L"Updates" / where.filename();
        old += L".bak";
        return ReplaceFileW(where.c_str(), tmp.c_str(), old.c_str(), 0, nullptr, nullptr) != FALSE;
    }
    return MoveFileExW(tmp.c_str(), where.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
}
bool install(fs::path dir, bool check) {
    error_code ec;
    if (dir.empty() || dir.wstring().size() > 225 || installationPath(dir) != dir)
        return false;
    if (fs::exists(dir, ec) && !existing(dir) && !fs::is_empty(dir, ec))
        return false;
    fs::create_directories(dir / L"Updates", ec);
    if (ec)
        return false;
    fs::create_directories(dir / L"data", ec);
    if (ec)
        return false;
    auto exe = dir / L"Lanpad.exe";
    // The offline package keeps a versioned driver cache across app updates.
    if (FindResourceW(nullptr, MAKEINTRESOURCEW(206), RT_RCDATA) &&
        !installFile(206, dir / L"Updates" / L"USBip-0.9.8.1-x64.bin"))
        return false;
    if (!installFile(202, dir / L"pypinyin-LICENSE.txt") ||
        !installFile(FindResourceW(nullptr, MAKEINTRESOURCEW(207), RT_RCDATA) ? 207 : 201, exe))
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
    auto target = dir.wstring();
    RegSetKeyValueW(HKEY_CURRENT_USER, appKey, L"InstallDir", REG_SZ, target.c_str(),
                    DWORD((target.size() + 1) * sizeof(wchar_t)));
    return true;
}

namespace ui {
using namespace Gdiplus;
constexpr int W = 580, H = 442;
constexpr wchar_t title[] = L"岚 · 启动台安装程序";
constexpr wchar_t version[] = L"10.5.0";
fs::path dir, initial;
float scale = 1;
HWND mainWindow, chooseBtn, primary, secondary;
bool done = false, busy = false, upgrade = false, relocation = false;
unique_ptr<Bitmap> mountain;
IStream *stream = nullptr;
HICON icon = nullptr;
int px(int v) {
    return int(v * scale + .5f);
}
void art() {
    auto res = FindResourceW(nullptr, MAKEINTRESOURCEW(203), RT_RCDATA);
    if (res) {
        stream = SHCreateMemStream(static_cast<const BYTE *>(LockResource(LoadResource(nullptr, res))),
                                   SizeofResource(nullptr, res));
        if (stream)
            mountain.reset(Bitmap::FromStream(stream));
    }
    icon = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, px(68), px(68), 0));
}
void text(Graphics &g, const wstring &s, float x, float y, float w, float h, float size, DWORD color,
          bool bold = false, bool center = false) {
    Font font(L"Microsoft YaHei UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    StringFormat fmt;
    fmt.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    fmt.SetTrimming(StringTrimmingEllipsisPath);
    SolidBrush brush{Color(color)};
    g.DrawString(s.c_str(), -1, &font, RectF(x, y, w, h), &fmt, &brush);
}
void box(Graphics &g, REAL x, REAL y, REAL w, REAL h, REAL r, DWORD fill, DWORD stroke) {
    GraphicsPath path;
    REAL d = r * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush brush{Color(fill)};
    Pen pen{Color(stroke), 1};
    g.FillPath(&brush, &path);
    g.DrawPath(&pen, &path);
}
void button(Graphics &g, int id, int width, int height, UINT state) {
    bool on = id == 2, focus = state & ODS_FOCUS, pressed = state & ODS_SELECTED;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush panel(Color(0xfff6f8fc));
    g.FillRectangle(&panel, 0, 0, width, height);
    box(g, 1, 1, float(width - 2), float(height - 2), 12,
        on ? (pressed ? 0xff1545bc : 0xff146af5) : (pressed ? 0xffdfeaff : 0xffffffff),
        focus ? 0xff58acff
        : on  ? 0xff0962ee
              : 0xffd5deec);
    auto label = id == 1 ? L"更改位置"
                 : on    ? (done      ? L"立即启动"
                            : busy    ? L"正在安装…"
                            : upgrade ? L"更新安装"
                                      : L"立即安装")
                         : (done ? L"完成" : L"取消");
    text(g, label, 0, pressed ? 1.f : 0.f, float(width), float(height), 15, on ? 0xffffffff : 0xff233d64, on,
         true);
}
void paint(HDC dc, bool preview) {
    Graphics g(dc);
    g.ScaleTransform(scale, scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(0xfff6f8fc));
    if (mountain)
        g.DrawImage(mountain.get(), Rect(0, 0, W, 156), 0, 80, int(mountain->GetWidth()), 720, UnitPixel);
    LinearGradientBrush glow(Rect(0, 0, W, 156), Color(0xc0ebf6ff), Color(0x15ffffff), 0.f);
    g.FillRectangle(&glow, 0, 0, W, 156);
    g.Flush();
    DrawIconEx(dc, px(34), px(42), icon, px(68), px(68), 0, nullptr, DI_NORMAL);
    text(g, L"岚 · 启动台", 120, 33, 396, 50, 30, 0xff132b53, true);
    text(g, wstring(L"Lanpad  ") + version + L"    ·    Windows x64", 122, 82, 390, 29, 15, 0xff374e76);
    text(g, done ? L"安装完成" : L"安装位置", 34, 178, 236, 33, 19, 0xff142d50, true);
    text(g,
         done ? L"可从开始菜单打开岚，或按 Ctrl + Alt + J 唤起。"
              : L"选择目录后，所有程序文件会放入同一个 Lanpad 文件夹。",
         34, 213, 520, 27, 15, 0xff4c637e);
    box(g, 34, 257, done ? 512.f : 392.f, 45, 12, 0xffffffff, 0xffd6e0ef);
    text(g, dir.wstring(), 48, 257, done ? 480.f : 363.f, 45, 14, 0xff244268);
    auto tip = done         ? L"程序会在后台检查更新，下载和重启前会征得你的确认。"
               : relocation ? L"安装到新位置时，原目录的数据不会自动迁移。"
               : upgrade    ? L"已找到旧版本。更新会保留你的应用布局和设置。"
                            : L"仅为当前用户安装，并创建开始菜单快捷方式。";
    text(g, tip, 34, 311, 518, 28, 14, 0xff4a6385);
    Pen line(Color(0xffdce4ee));
    g.DrawLine(&line, 34, 357, W - 34, 357);
    text(g, done ? L"已准备就绪" : L"无需注册  ·  免费开源", 34, 376, 252, 44, 14, 0xff56708c);
    if (preview) {
        auto at = [&](int id, int x, int y, int w, int h) {
            auto state = g.Save();
            g.TranslateTransform(float(x), float(y));
            button(g, id, w, h, 0);
            g.Restore(state);
        };
        if (!done)
            at(1, 438, 257, 108, 45);
        at(3, 286, 376, 99, 44);
        at(2, 398, 376, 148, 44);
    }
}
void refresh() {
    upgrade = existing(dir);
    relocation = !upgrade && dir != initial && existing(initial);
    SetWindowTextW(primary, done ? L"立即启动" : upgrade ? L"更新安装" : L"立即安装");
    SetWindowTextW(secondary, done ? L"完成" : L"取消");
    InvalidateRect(mainWindow, nullptr, TRUE);
    if (done)
        ShowWindow(chooseBtn, SW_HIDE);
}
void choose() {
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker))))
        return;
    DWORD flags = 0;
    picker->GetOptions(&flags);
    picker->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                       FOS_DONTADDTORECENT);
    picker->SetTitle(L"选择安装位置 · 自动创建 Lanpad 文件夹");
    picker->SetOkButtonLabel(L"选择此位置");
    ComPtr<IShellItem> folder, item;
    if (SUCCEEDED(SHCreateItemFromParsingName(dir.parent_path().c_str(), nullptr, IID_PPV_ARGS(&folder))))
        picker->SetFolder(folder.Get());
    PWSTR p = nullptr;
    if (SUCCEEDED(picker->Show(mainWindow)) && SUCCEEDED(picker->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
        auto path = installationPath(p);
        CoTaskMemFree(p);
        error_code ec;
        if (path.empty() || path.wstring().size() > 225)
            MessageBoxW(mainWindow, L"请选一个较短的本地路径。", title, MB_ICONWARNING);
        else if (fs::exists(path, ec) && !existing(path) && !fs::is_empty(path, ec))
            MessageBoxW(mainWindow, L"目标 Lanpad 文件夹已有其他文件，请另选位置。", title, MB_ICONWARNING);
        else {
            dir = path;
            refresh();
        }
    }
}
void action() {
    if (done) {
        if (INT_PTR(ShellExecuteW(mainWindow, L"open", (dir / L"Lanpad.exe").c_str(), nullptr, dir.c_str(),
                                  SW_SHOWNORMAL)) <= 32)
            MessageBoxW(mainWindow, L"启动失败，请从开始菜单重试。", title, MB_ICONWARNING);
        else
            DestroyWindow(mainWindow);
        return;
    }
    if (FindWindowW(L"Lanpad.Native.Launcher.1", nullptr)) {
        MessageBoxW(mainWindow, L"请先从系统托盘退出正在运行的岚，再点击安装。", title, MB_ICONINFORMATION);
        return;
    }
    busy = true;
    InvalidateRect(primary, nullptr, FALSE);
    UpdateWindow(primary);
    try {
        done = install(dir, false);
    } catch (...) {
        done = false;
    }
    busy = false;
    refresh();
    if (!done)
        MessageBoxW(mainWindow, L"安装未完成。请选择可写的本地文件夹，并确认旧版已退出。", title,
                    MB_ICONERROR);
}
LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(w, &ps);
        auto buf = CreateCompatibleDC(dc);
        auto bmp = CreateCompatibleBitmap(dc, px(W), px(H));
        auto old = SelectObject(buf, bmp);
        paint(buf, false);
        BitBlt(dc, 0, 0, px(W), px(H), buf, 0, 0, SRCCOPY);
        SelectObject(buf, old);
        DeleteObject(bmp);
        DeleteDC(buf);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        auto d = (DRAWITEMSTRUCT *)lp;
        Graphics g(d->hDC);
        g.ScaleTransform(scale, scale);
        button(g, d->CtlID,
               d->CtlID == 1   ? 108
               : d->CtlID == 2 ? 148
                               : 99,
               d->CtlID == 1 ? 45 : 44, d->itemState);
        return TRUE;
    }
    case WM_COMMAND:
        if (busy)
            return 0;
        if (LOWORD(wp) == 1)
            choose();
        else if (LOWORD(wp) == 2)
            action();
        else if (LOWORD(wp) == 3)
            DestroyWindow(w);
        return 0;
    case WM_CLOSE:
        if (!busy)
            DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
int show(HINSTANCE h, bool preview) {
    scale = preview ? 1.f : GetDpiForSystem() / 96.f;
    art();
    dir = initial = preview ? fs::path(L"D:\\应用\\Lanpad") : lastInstall();
    if (preview) {
        Bitmap out(W, H, PixelFormat32bppRGB);
        {
            Graphics g(&out);
            HDC dc = g.GetHDC();
            paint(dc, true);
            g.ReleaseHDC(dc);
        }
        CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
        return out.Save(L"setup-preview.png", &png, nullptr) == Ok ? 0 : 1;
    }
    WNDCLASSW c{};
    c.hInstance = h;
    c.hIcon = icon;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpfnWndProc = proc;
    c.lpszClassName = L"Lanpad.Install.Window";
    if (!RegisterClassW(&c))
        return 1;
    constexpr DWORD style = WS_OVERLAPPED | WS_SYSMENU | WS_CAPTION | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT box = {0, 0, px(W), px(H)};
    AdjustWindowRectExForDpi(&box, style, FALSE, 0, GetDpiForSystem());
    int width = box.right - box.left, height = box.bottom - box.top;
    mainWindow = CreateWindowExW(
        0, c.lpszClassName, title, style, (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
        (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr, nullptr, h, nullptr);
    if (!mainWindow)
        return 1;
    auto control = [&](int id, const wchar_t *name, int x, int y, int w, int ht) {
        return CreateWindowW(L"BUTTON", name, WS_TABSTOP | WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, px(x), px(y),
                             px(w), px(ht), mainWindow, (HMENU)INT_PTR(id), h, nullptr);
    };
    chooseBtn = control(1, L"更改位置", 438, 257, 108, 45);
    secondary = control(3, L"取消", 286, 376, 99, 44);
    primary = control(2, L"立即安装", 398, 376, 148, 44);
    refresh();
    ShowWindow(mainWindow, SW_SHOWNORMAL);
    SetFocus(primary);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) {
                SendMessageW(mainWindow, WM_CLOSE, 0, 0);
                continue;
            }
            if (msg.wParam == VK_RETURN) {
                auto target = GetFocus();
                SendMessageW(target == chooseBtn || target == secondary ? target : primary, BM_CLICK, 0, 0);
                continue;
            }
        }
        if (!IsDialogMessageW(mainWindow, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}
} // namespace ui
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmd, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int result = 1;
    Gdiplus::GdiplusStartupInput gd;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &gd, nullptr) != Gdiplus::Ok)
        return 1;
    try {
        if (wstring(cmd) == L"--test-install") {
            wchar_t path[32768]{};
            GetModuleFileNameW(nullptr, path, 32768);
            auto base = fs::path(path).parent_path() / L"install-check";
            auto dir = installationPath(base);
            if (dir == base / L"Lanpad" && installationPath(dir) == dir &&
                installationPath(dir / L"") == dir &&
                installationPath(L"D:\\软件") == fs::path(L"D:\\软件\\Lanpad") &&
                installationPath(L"D:\\lanpad") == fs::path(L"D:\\lanpad") && install(dir, true) &&
                existing(dir) && install(dir, true))
                result = 0;
        } else
            result = ui::show(instance, wstring(cmd) == L"--preview-install");
    } catch (...) {
        result = 1;
    }
    ui::mountain.reset();
    if (ui::icon)
        DestroyIcon(ui::icon);
    if (ui::stream)
        ui::stream->Release();
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return result;
}
