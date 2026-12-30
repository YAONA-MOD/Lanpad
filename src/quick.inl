bool searching() const {
    return quick || !query.empty();
}
Keys suggestions() {
    index.extra.clear();
    Keys out;
    auto add = [&](const wstring &k) {
        if (out.size() < 5 && cat.apps.contains(k) && !excluded(k) &&
            find(out.begin(), out.end(), k) == out.end())
            out.push_back(k);
    };
    if (historyOn && !recentQueries.empty()) {
        auto best = *max_element(recentQueries.begin(), recentQueries.end(),
                                 [&](auto &a, auto &b) { return queryUses[a] < queryUses[b]; });
        auto addQuery = [&](wstring text, wstring kind) {
            auto key = L"\x1f" + to_wstring(out.size());
            index.extra[key] = {text, kind, L"", 0xe81c};
            out.push_back(key);
        };
        if (queryUses[best] > 1)
            addQuery(best, L"常用搜索");
        for (auto &q : recentQueries)
            if (out.size() < 3 && (q != best || queryUses[best] <= 1))
                addQuery(q, L"最近搜索");
    }
    for (auto &k : recent)
        add(k);
    for (auto &k : pins)
        add(k);
    for (auto &path : index.recentFiles) {
        if (out.size() >= 8)
            break;
        auto key = L"\x1f" + to_wstring(out.size());
        index.extra[key] = {fs::path(path).filename().wstring(), L"最近打开", path, 0xe823};
        out.push_back(key);
    }
    if (out.empty())
        for (auto &k : visibleRoot)
            add(k);
    return out;
}
Motion quickHeight;
bool resizeAtRest = false;
void fitQuick(bool finalSize = false) {
    if (quick && !finalSize) {
        float height = spotBox().bottom;
        if (reduced || !quickHeight.to)
            quickHeight.set(height);
        else if (height != quickHeight.to)
            animate(quickHeight, height, .235f, 1);
        resizeAtRest = quickHeight.active(t);
    }
    if (!quick || test || !win || !visible)
        return;
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(activeScreen, &mi))
        return;
    auto b = mi.rcMonitor;
    int w = int(800 * r.unit + .5f),
        h = int((max(spotBox().bottom, quickHeight.value(t)) + 6) * r.unit + .5f);
    int y = b.top + int((r.H - 910) * r.unit * .43f);
    quickOffset = {cx() - 400, 32};
    // SetWindowPos 同步派发消息，保留当前动画帧的统一时间。
    auto frameTime = t;
    SetWindowPos(win, HWND_TOPMOST, b.left + (b.right - b.left - w) / 2, y, w, h, SWP_NOACTIVATE);
    t = frameTime;
}
void drawQuick() {
    auto &lens = r.liquid;
    auto dc = r.dc.Get();
    pointed = reduced ? P{cx(), 80} : P{lightX.value(t), lightY.value(t)};
    auto b = spotBox();
    if (resizeAtRest && !quickHeight.active(t)) {
        resizeAtRest = false;
        fitQuick(true);
    }
    b.bottom = max(324.f, quickHeight.value(t));
    b.top = 58;
    lens.draw(dc, lens.spot, b, 31, pointed, 0, 8, 1);
    lens.finish();
    r.beginUI(0, quickOffset, true);
    if (test && !win) {
        dc->DrawBitmap(r.wall.Get(), RectF(0, 0, r.W, r.H));
    }
    float v = reduced ? 1 : opening.value(t);
    auto pivot = P{cx(), 99};
    Mat base;
    dc->GetTransform(&base);
    dc->SetTransform(Mat::Scale(.94f + .06f * v, .94f + .06f * v, pivot) * Mat::Translation(0, 12 * (1 - v)) *
                     base);
    panelSurface(b, 31, 1, lens.spot.art);
    r.symbol(0xe721, b.left + 43, 101, 26, .91f);
    auto display = query + composition;
    while (display.size() > 36)
        display.erase(0, 1);
    if (display.empty())
        r.caption(L"搜索应用、文件或系统设置", b.left + 77, 100, 554, 24, .65f, 420, 0xffffff, -1);
    else
        r.caption(display, b.left + 77, 100, 554, 24, 1, 500, 0xffffff, -1);
    if (!composition.empty())
        r.line(b.left + 77, 120, b.left + 77 + min(506.f, 24.f * float(display.size())), 120, 1, .78f);
    keyCap(L"Esc", b.right - 48, 101, 45, .87f);
    r.line(b.left + 23, 143, b.right - 23, 143, 1, .17f);
    dc->PushAxisAlignedClip(RectF(b.left, b.top, b.right, b.bottom - 8), D2D1_ANTIALIAS_MODE_ALIASED);
    drawSpot();
    dc->PopAxisAlignedClip();
    if (noticeEnd > t && !quickHeight.active(t)) {
        auto toast = centered(cx(), b.bottom - 22, 700, 36);
        r.roundBox(toast, 14, 0x0f203a, .98f);
        r.caption(tip, cx(), b.bottom - 22, 440, 15, 1);
    }
    r.end(clamp1(v));
}
void quickAction(UINT vk, int n) {
    if (n < 0 || n >= int(results.size()))
        return;
    auto k = results[n];
    wstring value;
    if (cat.apps.contains(k)) {
        if (vk == 'D') {
            pin(k, !pinned(k));
            return;
        }
        value = cat.apps.at(k).shell();
    } else if (index.extra.contains(k)) {
        auto &e = index.extra.at(k);
        value = e.path.empty() ? e.title : e.path;
    } else
        value = cat.name(k);
    if (vk == 'D') {
        notice(L"仅应用可以加入收藏");
        return;
    }
    if (vk == 'C') {
        launchExtra({value, L"", L"", 0});
        return;
    }
    if (test)
        return;
    if (!fs::path(value).is_absolute()) {
        notice(L"该项目没有本地路径");
        return;
    }
    auto pidl = ILCreateFromPathW(value.c_str());
    bool ok = pidl && SUCCEEDED(SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0));
    if (pidl)
        ILFree(pidl);
    if (ok)
        hide();
    else
        notice(L"无法显示所在位置");
}
bool searchButton(P p) {
    if (!searching() || inFolder())
        return false;
    if (!query.empty() && abs(p.y - spotBox().top - 28) < 20) {
        int tab = int(floor((p.x - spotBox().left - 20) / 89));
        if (tab >= 0 && tab < 5) {
            changeGroup(tab);
            return true;
        }
    }
    int i = hit(p);
    if (i < 0 || p.x < spotBox().right - 151)
        return false;
    float x = spotBox().right - p.x;
    if (x < 59)
        return false;
    selected = i;
    quickAction(x < 104 ? 'C' : cat.apps.contains(results[i]) ? 'D' : VK_RETURN, i);
    return true;
}
