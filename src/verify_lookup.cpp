// Deterministic app-only workloads. No local profile, files or running windows.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <array>
#include <shellapi.h>
#include "catalog.h"
#include "library.h"
#include "find.h"
#include <iostream>

int main() {
    constexpr const wchar_t *names[] = {
        L"设计工具",   L"Studio Helper", L"Adobe Photoshop", L"Visual Studio Code",
        L"照片查看器", L"WinRAR",        L"网易云音乐",      L"Blender",
        L"Browser",    L"常用软件"};
    for (int n : {300, 3000, 10000}) {
        lookup::Index index;
        Catalog cat;
        set<wstring> hidden;
        for (int i = 0; i < n; ++i) {
            auto key = L"Program-" + to_wstring(100000 + i);
            auto name = wstring(names[i % size(names)]) + L" " + to_wstring(i);
            cat.apps[key] = {name, key};
            if (i % 73 == 0)
                hidden.insert(key);
            if (i % 91 == 0)
                index.aliases[key] = L"常用" + to_wstring(i);
        }
        auto measure = [&](const char *kind, Keys queries) {
            vector<double> samples;
            uint64_t checksum = 0;
            for (int run = 0; run < 13; ++run)
                for (auto &query : queries) {
                    auto begin = chrono::steady_clock::now();
                    auto rows = index.run(query, cat, hidden, {});
                    auto ms = chrono::duration<double, milli>(chrono::steady_clock::now() - begin).count();
                    if (run)
                        samples.push_back(ms);
                    for (auto &key : rows)
                        for (auto c : key)
                            checksum = checksum * 31 + c;
                }
            sort(samples.begin(), samples.end());
            cout << n << " " << kind << " median_ms=" << samples[samples.size() / 2]
                 << " p95_ms=" << samples[samples.size() * 95 / 100] << " digest=" << checksum << endl;
        };
        measure("apps", {L"ps", L"code", L"bl", L"wyyyy", L"图片", L"newentry123", L"常用91"});
        measure("category", {L"#设计", L"#3d", L"#开发", L"#系统"});
        measure("category_miss", {L"#摄影", L"#金融", L"#教育", L"#notfound"});
        measure("commands", {L"@图片", L"@最近", L">蓝牙", L">截图"});
        const auto key = L"Program-100002";
        cat.apps[key].name = L"Blender";
        auto rows = index.run(L"#3d", cat, hidden, {});
        if (find(rows.begin(), rows.end(), key) == rows.end())
            return 1;
        hidden.insert(key);
        rows = index.run(L"#3d", cat, hidden, {});
        if (find(rows.begin(), rows.end(), key) != rows.end())
            return 1;
    }
}
