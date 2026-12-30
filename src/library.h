#pragma once
#include <future>
#include <optional>
#pragma warning(push)
#pragma warning(disable : 4146 4192 4278)
#import "C:\Program Files\Common Files\System\ado\msado15.dll" rename("EOF", "adoEOF") rename_namespace("LanADO")
#pragma warning(pop)
#pragma comment(lib, "comsuppw.lib")
#pragma comment(lib, "oleaut32.lib")
namespace library {
struct Result {
    map<wstring, App> fresh;
    map<wstring, wstring> executables;
    set<wstring> duplicates;
    Keys recent;
    map<wstring, long long> modified;
    int indexed = -1;
    map<wstring, wstring> textFiles;
    map<wstring, pair<wstring, wstring>> repairs;
    set<wstring> broken;
    vector<pair<wstring, bool>> files;
};
wstring identity(const App &a) {
    if (a.packaged || PathIsUNCW(a.target.c_str()) ||
        lower(fs::path(a.target).extension().wstring()) != L".lnk")
        return L"";
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    Microsoft::WRL::ComPtr<IPersistFile> file;
    wchar_t path[32768] = {}, args[32768] = {}, dir[32768] = {};
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) ||
        FAILED(link.As(&file)) || FAILED(file->Load(a.target.c_str(), STGM_READ)) ||
        link->GetPath(path, 32768, nullptr, SLGP_RAWPATH) != S_OK || !path[0] ||
        FAILED(link->GetArguments(args, 32768)) || FAILED(link->GetWorkingDirectory(dir, 32768)))
        return L"";
    return lower(path) + L"\t" + args + L"\t" + lower(dir);
}
bool ignore(wstring key) {
    for (auto s : {L"uninstall", L"卸载", L"帮助文档", L"readme", L"remove ", L"help ", L"使用手册",
                   L"说明文档", L"更新日志"})
        if (key.starts_with(s))
            return true;
    return key.ends_with(L"卸载") || key.ends_with(L"日志") || key.ends_with(L"release notes") ||
           key.starts_with(L"report a problem") || key.ends_with(L" help") || key.ends_with(L"卸载程序") ||
           key.ends_with(L"帮助文档");
}
wstring category(wstring name) {
    name = lower(name);
    auto has = [&](initializer_list<const wchar_t *> words) {
        for (auto s : words)
            if (name.find(s) != wstring::npos)
                return true;
        return false;
    };
    if (has({L"blender", L"cinema 4d", L"maya", L"3ds max", L"houdini", L"daz ", L"zbrush", L"unreal editor",
             L"substance", L"c4d", L"三维", L"动画"}))
        return L"三维与动画";
    if (has({L"adobe", L"设计", L"剪映", L"davinci", L"photoshop", L"illustrator", L"lightroom",
             L"blackmagic", L"figma", L"affinity", L"capcut", L"premiere", L"after effects", L"obs studio",
             L"inkscape"}))
        return L"创意设计";
    if (has({L"visual studio", L"python", L"git ", L"idea", L"code", L"开发", L"terminal", L"powershell",
             L"anaconda", L"docker", L"node.js", L"sql", L"java", L"wsl", L"cmake", L"stack builder",
             L"verifier", L"android studio"}))
        return L"开发工具";
    if (has({L"游戏", L"game", L"steam", L"战网", L"epic", L"minecraft", L"xbox", L"腾讯手游",
             L"playground"}))
        return L"游戏与娱乐";
    if (has({L"音乐", L"微信", L"qq", L"video", L"music", L"影音", L"播放器", L"网易云", L"抖音", L"discord",
             L"vlc", L"spotify", L"telegram", L"bilibili", L"wechat", L"youtube", L"钉钉"}))
        return L"社交与影音";
    if (has({L"gpt",     L"office",     L"wps",    L"word",    L"笔记",    L"claude", L"deepseek",
             L"excel",   L"powerpoint", L"豆包",   L"ollama",  L"gemini",  L"notion", L"翻译",
             L"copilot", L"效率",       L"飞书",   L"outlook", L"comfyui", L"浏览器", L"chrome",
             L"edge",    L"firefox",    L"cursor", L" ai",     L"codex"}) ||
        name.ends_with(L"ai"))
        return L"AI 与效率";
    if (has({L"windows", L"设置", L"系统",   L"工具", L"管理",  L"硬件",     L"计算器",  L"截图",
             L"驱动",    L"控制", L"nvidia", L"amd ", L"intel", L"zip",      L"winrar",  L"时钟",
             L"画图",    L"文件", L"安全",   L"相机", L"clash", L"settings", L"manager", L"installer"}))
        return L"系统工具";
    return L"应用";
}
void recentFiles(Result &out) {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Recent, KF_FLAG_DONT_VERIFY, nullptr, &raw)))
        return;
    fs::path root = raw;
    CoTaskMemFree(raw);
    if (PathIsUNCW(root.c_str()) || GetDriveTypeW(root.root_path().c_str()) != DRIVE_FIXED)
        return;
    vector<pair<fs::file_time_type, fs::path>> links;
    error_code ec;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec && links.size() < 1000; it.increment(ec))
        if (lower(it->path().extension().wstring()) == L".lnk")
            links.emplace_back(it->last_write_time(ec), it->path());
    sort(links.rbegin(), links.rend());
    set<wstring> found;
    int count = 0;
    for (auto &[timestamp, link] : links) {
        if (++count > 72 || out.recent.size() >= 24)
            break;
        auto s = identity({L"", link.wstring()});
        auto path = s.substr(0, s.find(L'\t'));
        if (path.size() < 4 || path[1] != ':' || GetDriveTypeW(path.substr(0, 3).c_str()) != DRIVE_FIXED)
            continue;
        static const set<wstring> types = {L".jpg",   L".jpeg", L".png",  L".webp", L".mp4",  L".mp3",
                                           L".pdf",   L".txt",  L".docx", L".pptx", L".xlsx", L".csv",
                                           L".md",    L".zip",  L".psd",  L".ai",   L".aep",  L".prproj",
                                           L".blend", L".c4d",  L".sln"};
        if (!types.contains(fs::path(path).extension().wstring()) || !found.insert(path).second)
            continue;
        auto attr = GetFileAttributesW(path.c_str());
        if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM |
                    FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        out.recent.push_back(path);
    }
}
#include "project.inl"
void documents(Result &out) {
    for (auto folder : {&FOLDERID_Desktop, &FOLDERID_Documents, &FOLDERID_Downloads}) {
        PWSTR path = nullptr;
        if (FAILED(SHGetKnownFolderPath(*folder, KF_FLAG_DONT_VERIFY, nullptr, &path)))
            continue;
        fs::path root = path;
        CoTaskMemFree(path);
        if (PathIsUNCW(root.c_str()) || GetDriveTypeW(root.root_path().c_str()) != DRIVE_FIXED)
            continue;
        error_code ec;
        int limit = 0;
        for (fs::directory_iterator i(root, fs::directory_options::skip_permission_denied, ec), end;
             i != end && !ec && limit < 600; i.increment(ec), limit++) {
            auto p = i->path();
            auto attr = GetFileAttributesW(p.c_str());
            if (attr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_OFFLINE |
                        FILE_ATTRIBUTE_REPARSE_POINT))
                continue;
            bool dir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            static const set<wstring> allowed = {L".png",   L".jpg", L".webp", L".jpeg", L".txt",  L".mp3",
                                                 L".mp4",   L".pdf", L".docx", L".xlsx", L".pptx", L".md",
                                                 L".csv",   L".zip", L".psd",  L".ai",   L".aep",  L".prproj",
                                                 L".blend", L".c4d", L".sln"};
            if (dir || allowed.contains(lower(p.extension().wstring())))
                out.files.emplace_back(p.wstring(), dir);
        }
    }
}
long long localDay(FILETIME ft) {
    FILETIME local = {};
    if (!FileTimeToLocalFileTime(&ft, &local))
        return -1;
    return (((long long)local.dwHighDateTime << 32) + local.dwLowDateTime) / 864000000000LL;
}
long long today() {
    FILETIME ft = {};
    GetSystemTimeAsFileTime(&ft);
    return localDay(ft);
}
void windowsFiles(Result &out) {
    try {
        LanADO::_ConnectionPtr db;
        if (FAILED(db.CreateInstance(__uuidof(LanADO::Connection))))
            return;
        db->ConnectionTimeout = 3;
        db->CommandTimeout = 4;
        db->Open(L"Provider=Search.CollatorDSO.1;Extended Properties='Application=Windows';", L"", L"", 0);
        auto rows = db->Execute(
            L"SELECT TOP 1000 System.ItemPathDisplay FROM SYSTEMINDEX WHERE "
            L"System.FileExtension = '.psd' OR System.FileExtension = '.aep' OR System.FileExtension = '.ai' "
            L"OR System.FileExtension = '.blend' OR System.FileExtension = '.c4d' OR System.FileExtension = "
            L"'.prproj' OR System.FileExtension = '.drp' OR System.FileExtension = '.fig' OR "
            L"System.FileExtension = '.fbx' OR System.FileExtension = '.glb' OR System.FileExtension = "
            L"'.sln' OR System.FileExtension = '.sketch' "
            L"ORDER BY System.DateModified DESC",
            nullptr, LanADO::adCmdText);
        out.indexed = 0;
        while (rows && !rows->adoEOF) {
            _variant_t val = rows->Fields->GetItem(_variant_t(long(0)))->Value;
            if (val.vt == VT_BSTR && val.bstrVal) {
                fs::path path(val.bstrVal);
                if (path.is_absolute() && !PathIsUNCW(path.c_str()) &&
                    GetDriveTypeW(path.root_path().c_str()) == DRIVE_FIXED) {
                    DWORD attr = GetFileAttributesW(path.c_str());
                    if (!(attr &
                          (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_HIDDEN |
                           FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_DIRECTORY))) {
                        out.files.emplace_back(path.wstring(), false);
                        ++out.indexed;
                    }
                }
            }
            rows->MoveNext();
        }
        rows->Close();
        db->Close();
    } catch (const _com_error &) {
        out.indexed = -1;
    }
}
Result inspect(const Catalog &cat, bool content = false) {
    Result out;
    map<wstring, Keys> candidates;
    set<wstring> seen, manual;
    for (auto &line : lines(dataDir / L"targets.tsv"))
        manual.insert(split(line + L"\t!", '\t')[0]);
    for (auto &[key, a] : cat.apps) {
        if (a.packaged || PathIsUNCW(a.target.c_str()))
            continue;
        if (missing(a.target))
            out.broken.insert(key);
        else {
            auto id = identity(a);
            if (!id.empty()) {
                if (!seen.insert(id).second)
                    out.duplicates.insert(key);
                out.executables[key] = id.substr(0, id.find(L'\t'));
            } else if (lower(a.target).ends_with(L".exe"))
                out.executables[key] = lower(a.target);
        }
    }
    for (int folder : {CSIDL_PROGRAMS, CSIDL_COMMON_PROGRAMS}) {
        wchar_t root[MAX_PATH] = {};
        error_code ec;
        if (FAILED(SHGetFolderPathW(nullptr, folder, nullptr, 0, root)) || PathIsUNCW(root))
            continue;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
             end;
             it != end && !ec; it.increment(ec)) {
            auto p = it->path();
            auto ext = lower(p.extension().wstring());
            auto k = lower(p.stem().wstring());
            if ((ext != L".lnk" && ext != L".url") || k.empty() || ignore(k) || cat.groups.contains(k) ||
                k.find(L'|') != wstring::npos || k.find(L'\t') != wstring::npos)
                continue;
            if (cat.apps.contains(k) && !out.broken.contains(k))
                continue;
            if (!missing(p.wstring()))
                candidates[k].push_back(p.wstring());
        }
    }
    for (auto &[k, v] : candidates) {
        if (v.size() != 1)
            continue;
        App a{fs::path(v.front()).stem().wstring(), v.front()};
        auto id = identity(a);
        auto exe = lower(fs::path(id.substr(0, id.find(L'\t'))).filename().wstring());
        static const set<wstring> wrappers = {L"cmd.exe",     L"powershell.exe", L"powershell_ise.exe",
                                              L"control.exe", L"rundll32.exe",   L"msiexec.exe",
                                              L"wscript.exe", L"explorer.exe"};
        static const set<wstring> folders = {L"administrative tools", L"system tools", L"accessibility",
                                             L"windows powershell",   L"accessories",  L"documentation"};
        if (exe == L"lanpad.exe")
            continue;
        if (folders.contains(lower(fs::path(a.target).parent_path().filename().wstring())) ||
            wrappers.contains(exe) || exe.starts_with(L"unins") || (!id.empty() && !exe.ends_with(L".exe")))
            continue;
        if (out.broken.contains(k)) {
            auto &old = cat.apps.at(k);
            auto before = fs::path(old.target), after = fs::path(a.target);
            if (!manual.contains(k) && !id.empty() &&
                lower(before.filename().wstring()) == lower(after.filename().wstring()) &&
                lower(before.parent_path().filename().wstring()) ==
                    lower(after.parent_path().filename().wstring()) &&
                !fs::exists(before) && !seen.contains(id)) {
                out.repairs[k] = {old.target, a.target};
                seen.insert(id);
            }
        } else if (id.empty() || seen.insert(id).second)
            out.fresh[k] = a;
    }
    for (auto &[k, a] : out.fresh) {
        auto id = identity(a);
        if (!id.empty())
            out.executables[k] = id.substr(0, id.find(L'\t'));
    }
    recentFiles(out);
    documents(out);
    auto configured = lines(dataDir / L"project.txt");
    if (!configured.empty())
        projectFiles(out, configured.front(), content);
    auto config = lines(dataDir / L"search.cfg");
    if (config.size() > 1 && config[1] == L"1")
        windowsFiles(out);
    auto addTime = [&](const wstring &path) {
        WIN32_FILE_ATTRIBUTE_DATA info = {};
        if (!PathIsUNCW(path.c_str()) && GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info))
            out.modified[path] = localDay(info.ftLastWriteTime);
    };
    for (auto &path : out.recent)
        addTime(path);
    for (auto &[path, dir] : out.files)
        if (!dir)
            addTime(path);
    return out;
}
Result background(Catalog snapshot, bool content = false) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    struct Guard {
        HRESULT hr;
        ~Guard() {
            if (SUCCEEDED(hr))
                CoUninitialize();
        }
    } guard{hr};
    return inspect(snapshot, content);
}
} // namespace library
