{
    // Exercise a real HWND and swap chain. Hold the side spring open while
    // consecutive asynchronous searches temporarily clear the selected path.
    auto startTest = pad.t = now();
    auto samplePath = fs::absolute(home.parent_path() / L"docs" / L"assets" / L"lan.svg").wstring();
    POINT margin = {24, 100};
    ClientToScreen(win, &margin);
    if (SendMessageW(win, WM_NCHITTEST, 0, MAKELPARAM(margin.x, margin.y)) != HTTRANSPARENT)
        throw E_FAIL;
    pad.query = L"psd";
    pad.results.clear();
    for (int j = 0; j < 8; j++) {
        auto key = L"asset" + to_wstring(j);
        pad.index.extra[key] = {L"psd", L"图片", samplePath, 0xeb9f};
        pad.results.push_back(key);
    }
    pad.selected = 0;
    pad.fitQuick();
    auto before = pad.quickMoves;
    vector<double> costs;
    for (int f = 0; f < 129; f++) {
        pad.t = startTest + f / 120.;
        if (f == 57 || f == 69) {
            pad.filePending = true;
            pad.previewPath.clear();
            pad.selected = 7;
            pad.fitQuick();
        }
        if (f == 61 || f == 72) {
            pad.filePending = false;
            pad.fitQuick();
        }
        if (f == 84) {
            pad.results.clear();
            pad.fitQuick();
        }
        auto tick = now();
        pad.draw();
        costs.push_back(1000 * (now() - tick));
        RECT actual{};
        GetClientRect(win, &actual);
        auto glass = pad.outerSpot();
        float scale = pad.r.unit * pad.searchScale;
        if ((glass.left - pad.quickOffset.x) * scale < 0 ||
            (glass.right - pad.quickOffset.x) * scale > actual.right + 1 ||
            (pad.quickHeight.value(pad.t) - pad.quickOffset.y) * scale > actual.bottom + 1)
            throw E_FAIL;
        if (f == 74 && (!pad.sidePanel() || pad.sideOpen.value(pad.t) < .98f))
            throw E_FAIL;
    }
    if (pad.sideOpen.to || pad.quickMoves - before > 4)
        throw E_FAIL;
    sort(costs.begin(), costs.end());
    report << "Quick preview 129 frames, unclipped; window changes " << pad.quickMoves - before
           << " median ms " << costs[64] << " p95 " << costs[122] << " max " << costs.back() << endl;
}
