// Isolated synthetic catalogue. No actual desktop files, shortcuts, or user settings are touched.
int verifyDesktop(bool cpu, bool window) {
    auto &u = pad;
    Renderer::forceCPU = cpu;
    auto output = home.parent_path() / L"checks";
    fs::create_directories(output);
    auto dir =
        output / (L"desk-fixture-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64()));
    fs::create_directories(dir);
    dataDir = dir;
    ofstream log(output / (window ? L"desk-window.txt" : cpu ? L"desk-cpu.txt" : L"desk-gpu.txt"));
    auto expect = [&](bool ok, const char *name) {
        log << (ok ? "PASS " : "FAIL ") << name << endl;
        if (!ok)
            throw E_FAIL;
    };
    auto &c = u.cat;
    auto &s = u.desk;
    auto &o = u.deskOpt;
    u.test = true;
    u.prefs(false);
    o.load();
    expect(!o.enabled && !s.hwnd && !s.canvas && !o.independent && o.omitted.empty(),
           "no desktop allocations by default");
    Keys names = {L"设计", L"便签",   L"日历",     L"文件管理", L"浏览器",
                  L"微信", L"播放器", L"照片",     L"邮件",     L"计算器",
                  L"相机", L"地图",   L"开发工具", L"工作台",   L"Microsoft Visual Studio 2026"};
    wstring cache;
    for (int i = 0; i < 155; ++i) {
        auto k = L"sample-" + to_wstring(i);
        auto name = i < int(names.size()) ? names[i] : L"应用 " + to_wstring(i);
        c.apps.emplace(k, App{name, L"sample.exe"});
        cache += k + L"\t" + name + L"\tS\tsample.exe\n";
        if (i < 4)
            c.groups[L"folder_1"].items.push_back(k);
        else
            c.root.push_back(k);
    }
    c.groups[L"folder_1"].name = L"常用工具";
    c.root.insert(c.root.begin(), L"folder_1");
    auto orig = c.root;
    auto insideFolder = c.groups.at(L"folder_1").items;
    expect(atomicWrite(dir / L"apps_cache_v1.tsv", cache) && c.save(), "write synthetic user layout");
    auto layout = lines(dir / L"order.tsv");
    u.committed = {c.root, c.groups};
    u.reset();
    u.t = 1;
    u.opening.set(1);
    u.setupLight({800, 80});
    u.r.init(nullptr, 1280, 800);
    u.r.wallpaper(2);
    u.arrange(true);
    u.selectTile(1, false, false);
    u.selectTile(4, true, false);
    expect(u.marks.size() == 4 && !u.marks.contains(orig[0]), "shift range skips folders");
    u.gotoPage(1);
    u.selectTile(u.grid(false).capacity() + 1, false, true);
    expect(u.marks.size() == 5, "cross-page selection");
    u.gotoPage(0);
    u.t += 1;
    u.draw();
    u.r.png(output / L"batch.png");
    auto old = u.marks;
    u.test = false;
    P click{u.cx() + 114, 96};
    u.pointerDown(click);
    u.pointerUp(click);
    u.test = true;
    expect(u.hidden == old && !u.arranging && c.root == orig && u.results.size() == orig.size() - 5,
           "batch action hides only selected apps");
    u.hidden.clear();
    u.loadShared();
    expect(u.hidden == old && lines(dir / L"order.tsv") == layout,
           "restart preserves hidden keys without layout writes");
    u.test = false;
    u.undo();
    u.test = true;
    expect(u.hidden.empty() && u.results == orig && c.root == orig, "undo restores original positions");
    auto shared = dir / L"personal.tsv";
    auto lockFile = [&]() {
        return CreateFileW(shared.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    };
    u.test = false;
    auto held = lockFile();
    if (held == INVALID_HANDLE_VALUE)
        throw E_FAIL;
    bool blocked = !u.concealMany({orig[1]}) && u.hidden.empty() && u.results == orig;
    CloseHandle(held);
    expect(blocked, "locked visibility file leaves grid and settings intact");
    held = lockFile();
    if (held == INVALID_HANDLE_VALUE)
        throw E_FAIL;
    auto releaseLock = async(launch::async, [held]() {
        Sleep(8);
        CloseHandle(held);
    });
    bool success = u.concealMany({orig[1]});
    releaseLock.get();
    expect(success && u.hidden.size() == 1, "short sharing conflict recovers");
    u.undo();
    u.test = true;
    u.openFolder(orig.front(), {400, 300});
    u.t += 1;
    u.arrange(true);
    u.selectTile(0, false, false);
    u.selectTile(2, true, false);
    u.context(0);
    u.runCommand(62);
    expect(c.groups.at(orig.front()).items == insideFolder && u.folderView.at(orig.front()).size() == 1 &&
               u.hidden.size() == 3,
           "folder context hides selection without moving files");
    u.undo();
    u.reset();
    u.opening.set(1);
    auto g = u.grid(false);
    auto q = g.pos(u.cx(), 3);
    u.arrange(true);
    u.pointerDown({u.cx() - g.pitch * 3.5f, q.y - g.size * .75f});
    u.pointerMove({q.x + 15, q.y + 16});
    u.pointerUp({q.x + 15, q.y + 16});
    expect(u.marks.size() == 3 && !u.captured && !u.boxing, "drag rectangle selects intersecting apps");
    u.arrange(false);
    u.openSettings();
    u.hubAction(750);
    u.t += 1;
    u.draw();
    expect(u.hub == 38 && !o.enabled && u.section(38) == 3, "layout settings default off");
    u.r.png(output / L"desktop-settings.png");
    u.hubAction(753);
    u.hubAction(756);
    u.hubAction(758);
    expect(o.enabled && o.single && !o.search && !s.hwnd, "independent settings switches");
    u.hubAction(226);
    expect(u.hub == 3, "back to layout");
    u.t += 1;
    u.draw();
    u.r.png(output / L"desktop-layout.png");
    u.closeChrome(true);
    u.reset();
    o = {};
    expect(!o.enabled && o.search && !o.single && o.doubleBlank, "default gestures");
    u.test = false;
    u.deskOption(754);
    u.test = true;
    expect(o.independent && lines(dir / L"desktop-order.tsv") == layout, "independent layout starts as a copy");
    s.canvas = make_unique<Renderer>();
    auto &d = *s.canvas;
    d.init(nullptr, 1920, 1080);
    d.wallpaper(2);
    u.desktopSync();
    expect(s.items.front() == Pad::desktopFilesKey && s.items.size() == orig.size() + 1,
           "desktop folder plus original grid");
    u.deskSelect(2, false, false);
    u.deskSelect(4, false, true);
    u.test = false;
    u.deskMove(s.items.at(7));
    u.test = true;
    auto moved = s.layout.root;
    u.deskLoadLayout();
    expect(s.layout.root == moved && lines(dir / L"order.tsv") == layout,
           "independent order persists across reload");
    expect(s.layout.root != c.root && c.root == orig, "independent batch drag keeps launcher intact");
    u.deskSelect(2, false, false);
    u.deskSelect(4, false, true);
    u.test = false;
    u.desktopHide();
    u.test = true;
    expect(o.omitted.size() == 3 && u.hidden.empty() && u.results == orig, "desktop hide is local");
    o.load();
    expect(o.omitted.size() == 3 && o.independent && !o.enabled, "desktop preference roundtrip");
    u.desktopHide(true);
    expect(o.omitted.empty() && c.root == orig, "undo desktop visibility");
    auto files = dir / L"documents";
    fs::create_directories(files);
    atomicWrite(files / L"一份文档.txt", L"fixture");
    s.files = Pad::desktopEntries({files});
    u.deskOpen(Pad::desktopFilesKey);
    expect(s.items.size() == 1 && Pad::deskFile(s.items[0]), "real directory enumerated in virtual folder");
    atomicWrite(files / L"设计稿.svg", L"fixture");
    s.files = Pad::desktopEntries({files});
    u.deskView();
    expect(s.items.size() == 2, "file additions appear on refresh");
    u.deskBack();
    o.files = 1;
    u.deskView();
    expect(s.items.size() == orig.size() + 2, "mixed file mode");
    o.files = 2;
    u.deskView();
    expect(s.items.size() == orig.size() && lines(dir / L"order.tsv") == layout,
           "apps only, Windows files untouched");
    u.deskOpen(orig[0]);
    expect(s.items == insideFolder, "folder view on desktop");
    u.deskBack();
    o.files = 0;
    u.deskView(true);
    u.paintDesktop();
    d.png(output / L"desktop-grid.png");
    u.r = Renderer{};
    if (window) {
        s.canvas.reset();
        o.enabled = true;
        o.files = 2;
        u.test = false;
        auto commit = []() {
            PROCESS_MEMORY_COUNTERS_EX pm{};
            GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pm, sizeof(pm));
            return pm.PrivateUsage / 1048576.;
        };
        auto before = commit();
        auto front = GetForegroundWindow();
        expect(u.desktopStart() && s.hwnd && s.canvas && IsWindowVisible(s.hwnd), "real desktop window");
        u.test = true;
        expect(GetForegroundWindow() == front && !(GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST),
               "no activation or topmost");
        RECT bounds{};
        GetWindowRect(s.hwnd, &bounds);
        expect(EqualRect(&bounds, &s.area), "taskbar work area");
        auto above = [](HWND a, HWND b) {
            for (auto h = GetWindow(a, GW_HWNDNEXT); h; h = GetWindow(h, GW_HWNDNEXT))
                if (h == b)
                    return true;
            return false;
        };
        auto zIndex = [](HWND target) {
            int i = 0;
            for (auto h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT), ++i)
                if (h == target)
                    return i;
            return -1;
        };
        log << "Z-order foreground " << zIndex(front) << " desktop " << zIndex(s.hwnd) << " shell "
            << zIndex(GetShellWindow()) << endl;
        expect(above(s.hwnd, GetShellWindow()), "above Explorer desktop");
        if (front && front != GetShellWindow())
            expect(above(front, s.hwnd), "below active window");
        expect(!GetWindow(s.hwnd, GW_OWNER), "desktop window has no owner");
        auto pump = [](DWORD ms) {
            auto end = GetTickCount64() + ms;
            do {
                MSG msg{};
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                auto t = GetTickCount64();
                if (t >= end)
                    break;
                MsgWaitForMultipleObjectsEx(0, nullptr, DWORD(end - t), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            } while (true);
        };
        auto usage = [] {
            FILETIME create, exit, kernel, user;
            GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user);
            auto ticks = [](FILETIME f) { return (ULONGLONG(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
            return double(ticks(kernel) + ticks(user)) / 10000.;
        };
        pump(250);
        log << "real_window_size " << s.canvas->width << "x" << s.canvas->height << " private_commit_delta_MiB "
            << commit() - before << endl;
        SetWindowPos(s.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
        if (front && front != GetShellWindow())
            expect(above(front, s.hwnd), "desktop does not rise above apps");
        ShowWindow(s.hwnd, SW_SHOWMINNOACTIVE);
        pump(200);
        expect(!IsIconic(s.hwnd) && IsWindowVisible(s.hwnd) && above(s.hwnd, GetShellWindow()),
               "recover minimized desktop");
        o.files = 0;
        u.deskWatch({files});
        auto until = [&](int count) {
            for (int j = 0; j < 50 && int(s.files.size()) != count; ++j)
                pump(100);
            return int(s.files.size()) == count;
        };
        expect(s.subscription && until(2), "desktop directory subscribed");
        atomicWrite(files / L"同步.txt", L"test");
        expect(until(3), "new file arrives by shell event");
        fs::rename(files / L"同步.txt", files / L"同步完成.txt");
        for (int i = 0; i < 50 && !any_of(
                                      s.files.begin(), s.files.end(),
                                      [](auto &k) { return k.ends_with(L"同步完成.txt"); });
             ++i)
            pump(100);
        expect(any_of(s.files.begin(), s.files.end(), [](auto &k) { return k.ends_with(L"同步完成.txt"); }),
               "rename arrives by shell event");
        fs::remove(files / L"同步完成.txt");
        expect(until(2), "remove arrives by shell event");
        o.files = 2;
        u.deskWatch();
        u.deskView();
        expect(!s.subscription && s.files.empty(), "apps only unsubscribes");
        pump(250);
        SendMessageW(s.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
        expect(s.page == 1, "window page wheel");
        SendMessageW(s.hwnd, WM_LBUTTONDBLCLK, 0, MAKELPARAM(34, 112));
        expect(s.clean, "double click hides icons");
        SendMessageW(s.hwnd, WM_LBUTTONDBLCLK, 0, MAKELPARAM(34, 112));
        expect(!s.clean, "double click restores icons");
        pump(300);
        auto frame = s.frames;
        double cpuStart = usage();
        pump(3000);
        log << "idle_3s_frames " << s.frames - frame << " process_cpu_ms " << usage() - cpuStart << endl;
        expect(s.frames == frame, "idle stops drawing");
        auto oldWindow = s.hwnd;
        u.deskPause();
        expect(!s.hwnd && !s.canvas && !IsWindow(oldWindow) && s.paused, "temporary desktop releases graphics");
        u.test = false;
        u.deskPause();
        expect(s.hwnd && !s.paused && GetForegroundWindow() == front, "resume without stealing focus");
        u.desktopClose();
        expect(!s.hwnd && !s.hook && !s.subscription && !s.canvas, "close restores original window state");
        return 0;
    }
    HANDLE sink = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (sink == INVALID_HANDLE_VALUE)
        throw E_FAIL;
    for (int run = 1; run <= 3; ++run) {
        vector<double> samples, batches, persisted;
        for (int i = -12; i < 90; ++i) {
            s.hot = (i + 12) % u.deskGrid().capacity();
            auto ts = now();
            u.paintDesktop();
            d.writeFrame(sink);
            if (i >= 0)
                samples.push_back((now() - ts) * 1000);
        }
        for (int j = 0; j < 50; ++j) {
            u.selectAllTiles();
            auto ts = now();
            u.concealMany(u.marks);
            u.undo();
            batches.push_back((now() - ts) * 1000);
        }
        u.test = false;
        for (int j = 0; j < 20; ++j) {
            u.selectAllTiles();
            auto ts = now();
            if (!u.concealMany(u.marks))
                throw E_FAIL;
            u.undo();
            if (!u.hidden.empty() || u.results != orig)
                throw E_FAIL;
            persisted.push_back((now() - ts) * 1000);
        }
        u.test = true;
        sort(persisted.begin(), persisted.end());
        sort(samples.begin(), samples.end());
        sort(batches.begin(), batches.end());
        log << "run " << run << " software " << d.software << " frame_median_ms " << samples[44]
            << " frame_p95_ms " << samples[85] << " batch_151_hide_undo_p95_ms " << batches[47]
            << " saved_p95_ms " << persisted[18] << endl;
    }
    CloseHandle(sink);
    expect(c.root == orig && u.hidden.empty(), "repeated hide and undo keeps complete order");
    return 0;
}
