#pragma once
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <string>
#include <cmath>
#include <chrono>
#include <shlobj.h>
#include <wrl/client.h>
#include <shlwapi.h>
using namespace std;
namespace fs = std::filesystem;
using Keys = vector<wstring>;
fs::path home, dataDir;
wstring wide(const string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    wstring t(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), t.data(), n);
    return t;
}
string utf8(const wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    string t(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), t.data(), n, nullptr, nullptr);
    return t;
}
wstring lower(wstring s) {
    CharLowerBuffW(s.data(), DWORD(s.size()));
    return s;
}
Keys split(const wstring &s, wchar_t ch) {
    wistringstream in(s);
    Keys out;
    wstring v;
    while (getline(in, v, ch))
        out.push_back(v);
    return out;
}
Keys lines(const fs::path &p) {
    ifstream f(p);
    Keys l;
    string s;
    while (getline(f, s)) {
        auto t = wide(s);
        if (t.starts_with(0xfeff))
            t.erase(0, 1);
        l.push_back(t);
    }
    return l;
}
bool atomicWrite(fs::path path, const wstring &body) {
    fs::path tmp = path;
    tmp += L".new";
    ofstream f(tmp, ios::trunc);
    f << utf8(body);
    f.close();
    if (!f.good())
        return false;
    // A directory watcher or virus scanner may briefly hold the last revision.
    // Retry only sharing errors. Keep the old file intact on permanent failure.
    for (DWORD delay : {0u, 2u, 5u, 10u, 20u}) {
        if (delay)
            Sleep(delay);
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        auto err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION && err != ERROR_ACCESS_DENIED)
            break;
    }
    return false;
}
wstring unescape(const wstring &s) {
    wstring t;
    for (size_t i = 0; i < s.size(); ++i) {
        t += s[i];
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '\\')
            i++;
    }
    return t;
}
// 只读取 .lnk 保存的目标。Shell 虚拟目录和没有普通路径的应用留给系统处理。
bool missing(const wstring &path) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        return true;
    if (lower(fs::path(path).extension().wstring()) != L".lnk")
        return false;
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    Microsoft::WRL::ComPtr<IPersistFile> file;
    wchar_t dest[32768] = {};
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Load(path.c_str(), STGM_READ)) &&
        link->GetPath(dest, 32768, nullptr, 0) == S_OK && PathIsRootW(dest) == FALSE && !PathIsUNCW(dest) &&
        dest[0] && dest[1] == L':')
        return GetFileAttributesW(dest) == INVALID_FILE_ATTRIBUTES;
    return false;
}
struct App {
    wstring name, target;
    bool packaged = false;
    wstring shell() const { return packaged ? L"shell:AppsFolder\\" + target : target; }
};
struct AppFolder {
    wstring name;
    Keys items;
};
// 可见序列只用于呈现与命中。写入排序时保留隐藏项在完整布局里的槽位。
Keys visibleKeys(const Keys &all, const set<wstring> &hidden) {
    Keys out;
    out.reserve(all.size());
    for (auto &key : all)
        if (!hidden.contains(key))
            out.push_back(key);
    return out;
}
void reorderVisible(Keys &all, const Keys &ordered, const set<wstring> &hidden) {
    size_t slot = 0;
    for (auto &key : all)
        if (!hidden.contains(key))
            key = ordered.at(slot++);
}
struct Catalog {
    map<wstring, App> apps;
    map<wstring, AppFolder> groups;
    Keys root;
    // 新扫描结果独立保存。旧清单、各屏排序和用户指定的启动路径始终优先。
    Keys discovered;
    map<wstring, unsigned> rules;
    bool writeDiscovery(const map<wstring, App> &fresh, const map<wstring, unsigned> &next) const {
        wstring body;
        auto write = [&](const wstring &k, const App &a) {
            body += k + L"\t" + a.name + (a.packaged ? L"\tU\t" : L"\tS\t") + a.target + L"\n";
        };
        for (auto &k : discovered)
            write(k, apps.at(k));
        for (auto &[k, a] : fresh)
            if (!apps.contains(k) && !groups.contains(k))
                write(k, a);
        for (auto &[k, mask] : next)
            if (mask && (apps.contains(k) || fresh.contains(k)) && !groups.contains(k))
                body += L"F\t" + k + L"\t" + to_wstring(mask) + L"\n";
        return atomicWrite(dataDir / L"discovered.tsv", body);
    }
    bool mergeDiscovery(const map<wstring, App> &fresh, const map<wstring, unsigned> &next) {
        if (fresh.empty() && rules == next)
            return true;
        if (!writeDiscovery(fresh, next))
            return false;
        rules = next;
        for (auto &[k, a] : fresh)
            if (!apps.contains(k) && !groups.contains(k)) {
                apps.emplace(k, a);
                discovered.push_back(k);
                root.push_back(k);
            }
        return true;
    }
    wstring name(const wstring &k) const { return groups.contains(k) ? groups.at(k).name : apps.at(k).name; }
    void load(wstring layoutFile = L"order.tsv") {
        for (auto &line : lines(dataDir / L"apps_cache_v1.tsv")) {
            auto a = split(line, '\t');
            if (a.size() != 4 || a[0].empty())
                continue;
            apps[a[0]] = {a[1], unescape(a[3]), a[2] == L"U"};
        }
        for (auto &line : lines(dataDir / L"added.tsv")) {
            auto a = split(line, '\t');
            if (a.size() == 4)
                apps[a[0]] = {a[1], a[3], a[2] == L"U"};
        }
        Keys original;
        for (auto &[k, app] : apps)
            original.push_back(k);
        for (auto &line : lines(dataDir / L"discovered.tsv")) {
            auto a = split(line, '\t');
            if (a.size() == 3 && a[0] == L"F" && apps.contains(a[1]))
                rules[a[1]] = wcstoul(a[2].c_str(), nullptr, 10);
            if (a.size() == 4 && !a[0].empty() && !a[1].empty() && !a[3].empty() &&
                (a[2] == L"S" || a[2] == L"U") && !apps.contains(a[0])) {
                apps[a[0]] = {a[1], a[3], a[2] == L"U"};
                discovered.push_back(a[0]);
            }
        }
        for (auto &line : lines(dataDir / L"targets.tsv")) {
            auto a = split(line, '\t');
            if (a.size() == 2 && apps.contains(a[0])) {
                auto &item = apps.at(a[0]);
                item.target = a[1];
                item.packaged = false;
            }
        }
        set<wstring> used;
        auto layout = lines(dataDir / layoutFile);
        if (layoutFile.ends_with(L"order.tsv")) {
            // 异常中断或文件损坏时回退到上次确认可读的完整排序。
            auto valid = [](const Keys &rows) {
                if (rows.empty())
                    return false;
                for (auto &row : rows) {
                    auto v = split(row, L'\t');
                    if (v.size() < 2 || v[1].empty() || !(v[0] == L"A" || (v[0] == L"F" && v.size() >= 3)))
                        return false;
                }
                return true;
            };
            if (!valid(layout)) {
                auto backup =
                    lines(dataDir / (layoutFile.substr(0, layoutFile.size() - 9) + L"order.previous.tsv"));
                layout = valid(backup) ? move(backup) : Keys{};
            }
        }
        if (layout.empty())
            layout = lines(dataDir / L"layout.conf");
        for (auto &line : layout) {
            auto a = split(line, '\t');
            if (a.size() < 2)
                continue;
            if (a[0] == L"F" && a.size() >= 3 && !apps.contains(a[1]) && !groups.contains(a[1])) {
                auto &g = groups[a[1]];
                g.name = a[2];
                if (a.size() >= 4)
                    for (auto &k : split(a[3], '|'))
                        if (apps.contains(k) && used.insert(k).second)
                            g.items.push_back(k);
                root.push_back(a[1]);
            } else if (a[0] == L"A" && apps.contains(a[1]) && used.insert(a[1]).second)
                root.push_back(a[1]);
        }
        for (auto &k : original)
            if (!used.contains(k))
                root.push_back(k);
        for (auto &k : discovered)
            if (!used.contains(k))
                root.push_back(k);
    }
    bool relink(wstring key, wstring target) {
        wstring body;
        for (auto &line : lines(dataDir / L"targets.tsv"))
            if (!line.starts_with(key + L"\t"))
                body += line + L"\n";
        if (!atomicWrite(dataDir / L"targets.tsv", body + key + L"\t" + target + L"\n"))
            return false;
        apps.at(key).target = target;
        apps.at(key).packaged = false;
        return true;
    }
    bool save(wstring layoutFile = L"order.tsv") const {
        wstring s;
        for (auto &k : root) {
            if (groups.contains(k)) {
                auto &g = groups.at(k);
                s += L"F\t" + k + L"\t" + g.name + L"\t";
                for (auto &i : g.items)
                    s += i + L"|";
                s += L"\n";
            } else
                s += L"A\t" + k + L"\n";
        }
        return atomicWrite(dataDir / layoutFile, s);
    }
    void detach(const wstring &key) {
        erase(root, key);
        for (auto &[id, g] : groups)
            erase(g.items, key);
    }
    wstring group(const wstring &name, const wstring &item = L"") {
        int n = 1;
        wstring id;
        do {
            id = L"folder_" + to_wstring(n++);
        } while (groups.contains(id) || apps.contains(id));
        auto &g = groups[id];
        g.name = name;
        if (!item.empty()) {
            detach(item);
            g.items.push_back(item);
        }
        root.insert(root.begin(), id);
        return id;
    }
    void dissolve(wstring key) {
        auto i = find(root.begin(), root.end(), key);
        if (i == root.end())
            return;
        auto &v = groups.at(key).items;
        root.insert(root.erase(i), v.begin(), v.end());
        groups.erase(key);
    }
};
