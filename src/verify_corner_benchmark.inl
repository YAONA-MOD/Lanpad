// Exercise the same mouse-position check as the application with Windows
// WM_TIMER messages. Never move the pointer, switch windows, or open anything.
int verifyCornerCost() {
    auto dir = home.parent_path() / L"checks";
    fs::create_directories(dir);
    ofstream report(dir / L"corners.txt");
    auto &u = pad;
    u.test = true;
    auto sink = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    if (!sink)
        return 1;
    bool device = wake::Touchpad::present();
    wake::Touchpad raw;
    bool registered = raw.enable(sink, true, false) && !raw.background && raw.enable(sink, true, true) &&
                      raw.background && raw.enable(sink, false) && !raw.listening;
    report << "touchpad_present=" << device << " registration_ok=" << registered << endl;
    if (!registered || u.cornerTimer || u.wakeOptions.corners())
        return 2;
    for (int i = wake::TL; i <= wake::BR; ++i)
        u.wakeOptions.values[i] = wake::Action::Launcher;
    for (int pass = 0; pass < 3; pass++) {
        u.resetEdges();
        u.cornerTimer = true;
        if (!SetTimer(sink, Pad::cornerId, 100, nullptr))
            return 3;
        double start = now();
        vector<double> costs;
        while (costs.size() < 30) {
            MSG msg{};
            if (GetMessageW(&msg, sink, WM_TIMER, WM_TIMER) <= 0)
                return 4;
            if (msg.wParam != Pad::cornerId)
                continue;
            auto stamp = now();
            u.checkCorner(stamp);
            costs.push_back((now() - stamp) * 1.e6);
        }
        KillTimer(sink, Pad::cornerId);
        u.cornerTimer = false;
        double duration = now() - start;
        sort(costs.begin(), costs.end());
        report << "samples=" << costs.size() << " elapsed_ms=" << duration * 1000 << " median_us=" << costs[14]
               << " p95_us=" << costs[28] << " total_us=" << accumulate(costs.begin(), costs.end(), 0.) << endl;
    }
    DestroyWindow(sink);
    return 0;
}
