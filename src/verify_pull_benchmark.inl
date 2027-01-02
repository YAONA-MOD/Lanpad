// Feed synthetic pointer coordinates to the real island without moving the cursor.
int benchmarkPull(bool cpu) {
    Island strip;
    strip.scale = 2;
    strip.visible = true;
    strip.createSurface(cpu);
    auto &r = *strip.renderer;
    auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, r.fmt());
    Bitmap pixels;
    check(r.dc->CreateBitmap(SizeU(r.width, r.height), nullptr, 0, &props, &pixels));
    auto paper = r.bitmap(r.width, r.height, vector<uint32_t>(r.width * r.height, 0xff527496).data());
    fs::create_directories(L"checks");
    vector<double> times;
    int bad = 0, idle = 0;
    for (int i = -20; i < 240; i++) {
        double t = 1. + i * .003;
        auto started = chrono::steady_clock::now();
        if (!i)
            bad += !strip.beginPull({strip.cx, 4}, t);
        if (i >= 0 && i < 120)
            strip.movePull({strip.cx, 4 + 80.f * i / 119}, t);
        if (i == 120)
            strip.endPull({strip.cx, 84}, t, true);
        strip.tick(t);
        strip.paint(t);
        check(pixels->CopyFromBitmap(nullptr, r.screen.Get(), nullptr));
        D2D1_MAPPED_RECT map;
        check(pixels->Map(D2D1_MAP_OPTIONS_READ, &map));
        if (i >= 0)
            times.push_back(chrono::duration<double, milli>(chrono::steady_clock::now() - started).count());
        auto alpha = [&](float x, float y) {
            return map.bits[unsigned(y * 2) * map.pitch + unsigned(x * 2) * 4 + 3];
        };
        auto b = strip.shape(t);
        bad += alpha(strip.cx, 4) < 160 || alpha(4, 3) != 0 || alpha(strip.cx, b.height + 3) != 0 ||
               alpha(b.cx - b.half - 3, b.height * .5f) != 0 || alpha(b.cx + b.half + 3, b.height * .5f) != 0;
        check(pixels->Unmap());
        if (i == 60 || i == 119) {
            strip.paint(t, paper);
            r.png(fs::path(L"checks") / (i == 60 ? L"pull-middle.png" : L"pull-ready.png"));
        }
    }
    strip.tick(2);
    strip.paint(2);
    for (int i = 1; i <= 180; ++i) {
        auto t = 2. + i / 60.;
        if (strip.tick(t) || strip.animated(t)) {
            ++idle;
            strip.paint(t);
        }
    }
    sort(times.begin(), times.end());
    cout << "Pull WARP=" << r.software << " frames=" << times.size() << " median_ms=" << times[119]
         << " p95_ms=" << times[227] << " idle_draw_requests=" << idle << " failed=" << bad << endl;
    return bad || idle || !strip.resting(5) || cpu != r.software;
}
