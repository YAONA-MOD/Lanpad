#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <psapi.h>
#include "catalog.h"
#include "library.h"
#include <array>
#include "find.h"
#include <iostream>
double now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }
#include "finder.h"
using namespace finder;
void check(bool yes, const char *s) {
    if (!yes)
        throw runtime_error(s);
    cout << "PASS " << s << endl;
}
void memory() {
    PROCESS_MEMORY_COUNTERS_EX m{};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof(m));
    cout << "WS MiB " << m.WorkingSetSize / 1048576. << " commit MiB " << m.PrivateUsage / 1048576. << endl;
}
int wmain(int argc, wchar_t **argv) {
    if (argc < 2 || !fs::create_directory(argv[1]))
        return 2;
    home = fs::absolute(L"Lanpad");
    dataDir = fs::absolute(argv[1]);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try {
        {
            Store live;
            live.scope.roots = library::volumes::roots();
            live.enumerate(live.scope.roots, false, {}, [&](auto p) { live.pages.push_back({p, {}}); });
            for (auto &d : live.scope.roots) {
                auto letter = d.root_name().wstring();
                auto result = lookupPages(live.pages, Query(letter, 0), 512, 1, [] { return false; });
                cout << "Root " << utf8(letter) << " visible entries " << result.total << endl;
                for (auto &h : result.hits)
                    if (!h.path.starts_with(letter))
                        throw runtime_error("drive filter");
            }
            check(!live.pages.empty(), "read-only root enumeration and drive filter");
        }
        auto root = dataDir / L"files";
        fs::create_directories(root / L"hidden");
        fs::create_directories(root / L"empty");
        ofstream(root / L"hidden" / L"hidden.png") << "hidden";
        ofstream(root / L"新年海报.png") << "one";
        ofstream(root / L"新年片段.mp4") << "two";
        ofstream(root / L"Demo.blend") << "abcdef";
        Scope scope{{root}, {(root / L"hidden").wstring()}, dataDir / L"search.bin"};
        Store s;
        s.scope = scope;
        s.rebuild({});
        auto lookupFile = [&](wstring q, int tab = 0) {
            return lookupPages(s.copy(), Query(q, tab), 512, 1, [] { return false; });
        };
        check(s.count == 4, "recursive enumeration and omissions");
        check(lookupFile(L"新年 mp4").total == 1 && lookupFile(L"@图片").total == 1,
              "media type and multiple terms");
        check(lookupFile(L"新年", Video).total == 1 && lookupFile(L"新年", Audio).total == 0, "media tabs");
        check(lookupFile(L"xnhb").total == 1 && lookupFile(L"xinnian").total == 2, "initials and pinyin");
        check(lookupFile(L"最近7天 图片").total == 1 && lookupFile(L"今天 视频").total == 1 &&
                  lookupFile(L"昨天 视频").total == 0,
              "relative dates");
        check(lookupFile(L"ext:blend size:>5b").total == 1 && lookupFile(L"size:>1GB").total == 0,
              "size and extension");
        check(lookupFile(L"空文件夹").total == 1, "empty folder");
        FileHead h;
        check(s.restore(h) && lookupFile(L"海报").hits.front().path.ends_with(L"海报.png"), "mapped restart");
        check(lookupFile(L"今天的视频").total == 1 && lookupFile(L"大于5B的工程").total == 1,
              "Chinese size and date phrases");
        check(Query(L"横屏4K视频", 0).aspect == 1 && Query(L"去年拍的照片", 0).shotYear > 2000 &&
                  Query(L"下载的安装包", 0).installers,
              "advanced search parsing");
        check(recentProjects(
                  s, {(root / L"Demo.blend").wstring()}, Query(L"最近用的工程", 0), 10,
                  [] {
                      return false;
                  }).total == 1,
              "recent projects");
        auto db = make_shared<Store>();
        db->scope = scope;
        db->replace(s.copy());
        QueryCache memo;
        auto ask = [&](wstring term) {
            return memo.run(db, Query(term, 0), term, 512, [] { return false; });
        };
        auto a = ask(L"de");
        auto b = ask(L"demo");
        auto c = ask(L"demo");
        check(a.total == 1 && b.total == 1 && c.hits[0].path.ends_with(L"Demo.blend") && memo.narrowed == 1 &&
                  memo.repeated == 1,
              "narrow, repeat, preserve case");
        db->replace({});
        check(ask(L"demo").hits.empty(), "cache invalidation");
        db.reset();
        auto parent = root / L"new";
        fs::create_directories(parent);
        ofstream(parent / L"sample.wav") << "data";
        Dirty d{{root.wstring(), false}, {parent.wstring(), true}};
        s.patch(d, {});
        check(lookupFile(L"@音频").total == 1, "live subtree add");
        fs::rename(parent, root / L"renamed");
        d[(root / L"renamed").wstring()] = true;
        s.patch(d, {});
        check(lookupFile(L"sample").total == 1 &&
                  lookupFile(L"sample").hits.front().path.find(L"renamed") != wstring::npos,
              "no stale rename");
        auto snapshot = s.copy();
        ofstream(root / L"Other.jpg") << "one";
        ofstream(root / L"Third.jpg") << "xyz";
        ofstream(root / L"Poster.psd") << "design";
        s.rebuild({});
        check(lookupPages(snapshot, Query(L"@图片", 0), 512, 1, [] { return false; }).total == 1 &&
                  lookupFile(L"@图片").total == 3,
              "mapped snapshot and new catalog");
        snapshot.clear();
        for (auto &file : fs::directory_iterator(dataDir))
            if (file.path().extension() == L".old")
                throw runtime_error("retired cache left behind");
        check(identicalPictures(s, Query(L"重复的图片", 0), 512, [] { return false; }).total == 2,
              "exact duplicates, same size with different content excluded");
        check(lookupFile(L"ps").hits.at(0).path.ends_with(L"Poster.psd"), "creative format association");
        s.start(scope, 1, true);
        Sleep(700);
        auto t = now();
        ofstream(root / L"live-note.txt") << "live";
        while (now() - t < 6 && !lookupFile(L"live-note").total)
            Sleep(10);
        check(lookupFile(L"live-note").total == 1, "real directory notification");
        cout << "add delay ms " << (now() - t) * 1000 << endl;
        fs::remove(root / L"live-note.txt");
        t = now();
        while (now() - t < 6 && lookupFile(L"live-note").total)
            Sleep(10);
        check(!lookupFile(L"live-note").total, "real removal notification");
        s.builder.request_stop();
        s.builder.join();
        s.replace({});
        if (argc > 2 && _wtoi(argv[2])>0) {
            int count = _wtoi(argv[2]);
            ofstream out(scope.cache, ios::binary | ios::trunc);
            h.key = scope.identity();
            out.write((char *)&h, sizeof(h));
            for (int i = 0; i < count;) {
                Page page;
                for (int k = 0; k < 128 && i < count; k++) {
                    page.begin(root.wstring() + L"\\Folder" + to_wstring(i));
                    for (int j = 0; j < 128 && i < count; j++, i++) {
                        auto title = (i % 53 == 0 ? L"新年海报" : L"PhotoArchive") + to_wstring(i) +
                                     (i % 3 ? L".jpg" : L".mov");
                        page.add(title, i % 3 ? finder::Picture : Video, 500000 + i, 155000 + i % 2500);
                    }
                }
                page.seal();
                page.write(out);
            }
            out.close();
            auto start = now();
            check(s.restore(h) && s.count == unsigned(count), "synthetic catalog");
            cout << count << " records: load " << (now() - start) * 1000 << "ms; disk "
                 << fs::file_size(scope.cache) / 1048576. << " MiB" << endl;
            memory();
            vector<double> times;
            for (int i = 0; i < 11; i++)
                for (auto term :
                     {L"PhotoArchive123", L"xnhb", L"新年", L"@视频", L"notfound", L"ext:jpg size:>600KB"}) {
                    auto r = lookupFile(term);
                    if (i)
                        times.push_back(r.ms);
                    if (i == 10)
                        cout << utf8(term) << " " << r.total << " hits " << r.ms << "ms" << endl;
                }
            sort(times.begin(), times.end());
            cout << "median " << times[30] << "ms p95 " << times[56] << "ms" << endl;
            memory();
            auto hot = make_shared<Store>();
            hot->scope = scope;
            hot->replace(s.copy());
            QueryCache quick;
            vector<double> cached;
            for (int i = 0; i < 11; i++)
                for (auto term :
                     {L"PhotoArchive123", L"xnhb", L"新年", L"@视频", L"notfound", L"ext:jpg size:>600KB"}) {
                    auto t0 = now();
                    auto answer = quick.run(hot, Query(term, 0), term, 512, [] { return false; });
                    if (i)
                        cached.push_back((now() - t0) * 1000);
                }
            sort(cached.begin(), cached.end());
            cout << "repeat median " << cached[30] << "ms p95 " << cached[56] << "ms; hits " << quick.repeated
                 << endl;
            check(quick.repeated == 60, "warm query results");
            auto broad =
                quick.run(hot, Query(L"PhotoArchive", 0), L"PhotoArchive", 512, [] { return false; });
            auto narrow =
                quick.run(hot, Query(L"PhotoArchive124", 0), L"PhotoArchive124", 512, [] { return false; });
            check(narrow.total == lookupFile(L"PhotoArchive124").total,
                  "truncated parent must not drop results");
        }
    } catch (exception &e) {
        cerr << e.what() << endl;
        return 1;
    }
    CoUninitialize();
    return 0;
}
