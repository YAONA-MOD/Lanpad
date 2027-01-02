// Standalone off-screen benchmark. Use the product's thumbnail mailbox and
// renderer, never open an app or put anything onto the user's clipboard.
int benchmarkShelf(bool cpu) {
    Island s;
    s.scale = 2;
    s.createSurface(cpu);
    s.visible = true;
    auto &r = *s.renderer;
    Keys page;
    for (auto name : {L"lan.png", L"preview.webp", L"grid.webp", L"appearance.webp"})
        page.push_back((fs::current_path() / L"docs" / L"assets" / name).wstring());
    auto items = page;
    while (items.size() < 64)
        items.emplace_back(L"demo-" + to_wstring(items.size()) + L".txt");
    s.setShelf(items, 0);
    s.shelfPage = 0;
    fs::create_directories(L"checks");
    auto shot = [&](double t, const wchar_t *name) {
        auto paper = r.bitmap(r.width, r.height, vector<uint32_t>(r.width * r.height, 0xff527496).data());
        s.paint(t, paper);
        r.png(fs::path(L"checks") / name);
    };
    shot(.8, L"island-shelf-compact.png");
    s.showShelf(1);
    auto box = make_shared<notch::ShelfImages>();
    HWND sink = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    if (!sink)
        return 1;
    auto started = chrono::steady_clock::now();
    notch::ShelfImages::request(box, sink, page);
    for (int i = 0; i < 5000; ++i) {
        {
            lock_guard lock(box->guard);
            if (!box->running)
                break;
        }
        Sleep(1);
    }
    auto elapsed = chrono::duration<double, milli>(chrono::steady_clock::now() - started).count();
    s.shelfImages = box;
    s.receiveShelfImages();
    box->cancel();
    DestroyWindow(sink);
    auto thumbnails = s.shelfTextures.size();
    s.shelfSelection = {page[0], page[2]};
    shot(1.6, L"island-shelf.png");
    shot(1.1, L"island-shelf-open.png");
    auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, r.fmt());
    Bitmap pixels;
    check(r.dc->CreateBitmap(SizeU(r.width, r.height), nullptr, 0, &props, &pixels));
    vector<double> times;
    int failed = 0;
    for (int i = -20; i < 240; ++i) {
        if (i == 120)
            s.expand(false, 2);
        double t = i < 0 ? 1.5 : i < 120 ? 1. + .5 * i / 119 : 2. + .45 * (i - 120) / 119;
        auto begin = chrono::steady_clock::now();
        s.tick(t);
        s.paint(t);
        check(pixels->CopyFromBitmap(nullptr, r.screen.Get(), nullptr));
        D2D1_MAPPED_RECT map;
        check(pixels->Map(D2D1_MAP_OPTIONS_READ, &map));
        if (i >= 0)
            times.push_back(chrono::duration<double, milli>(chrono::steady_clock::now() - begin).count());
        auto alpha = [&](float x, float y) {
            return map.bits[unsigned(y * 2) * map.pitch + unsigned(x * 2) * 4 + 3];
        };
        failed += alpha(s.cx, 4) < 160 || alpha(4, 3) != 0;
        auto shape = s.shape(t);
        // Sample the transparent area outside both moving lower corners.
        if (shape.open > .62f)
            for (float side : {-1.f, 1.f})
                for (float offset : {2.f, 4.f, 6.f})
                    failed += alpha(s.cx + side * (shape.half - offset), shape.height - 2) != 0;
        check(pixels->Unmap());
    }
    if (!s.shelfTextures.empty())
        ++failed;
    s.tick(3);
    s.paint(3);
    int idle = 0;
    for (int i = 1; i <= 180; ++i) {
        double t = 3 + i / 60.;
        if (s.tick(t) || s.animated(t)) {
            ++idle;
            s.paint(t);
        }
    }
    s.track.available = s.track.playing = true;
    s.media.set(1);
    auto badge = s.shelfBadge(7);
    failed += badge.cx <= s.cx || s.hit({badge.cx, 18}, 7) != Island::OpenShelf;
    shot(7, L"island-shelf-music.png");
    s.work = {0xe896, L"下载更新", L"68%", .68f};
    s.updateActivity(7);
    badge = s.shelfBadge(8);
    failed += badge.cx >= s.cx || s.hit({badge.cx, 18}, 8) != Island::OpenShelf;
    shot(8, L"island-shelf-tasks.png");
    s.movePointer({badge.cx, 18}, 8);
    s.tick(8.3);
    failed += !s.shelfOpen;
    sort(times.begin(), times.end());
    cout << "Shelf WARP=" << r.software << " frames=" << times.size() << " median_ms=" << times[119]
         << " p95_ms=" << times[227] << " thumbnails=" << thumbnails << " icons_ms=" << elapsed
         << " idle_draw_requests=" << idle << " failed=" << failed << endl;
    return failed || idle || thumbnails != 4 || (cpu && !r.software);
}
