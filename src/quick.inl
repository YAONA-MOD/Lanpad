bool searching() const { return quick || !query.empty(); }
Keys suggestions() {
    index.extra.clear();
    Keys out;
    addSaved66(out, false);
    auto add = [&](const wstring &k) {
        if (out.size() < 5 && cat.apps.contains(k) && !excluded(k) &&
            find(out.begin(), out.end(), k) == out.end())
            out.push_back(k);
    };
    if (historyOn && !recentQueries.empty() && out.size() < 4) {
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
    if(auto next=next90();!next.empty())add(next);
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
// 两栏共用同一块透明画布，输入时仅移动玻璃，不让窗口边缘追赶弹簧。
static constexpr float quickCanvas = 1184.f;
bool attached96 = false;
Motion searchFocus96;
notch::Shape startShape96{0, 50, 12, 7.68f, 4.32f, 0};
static constexpr float quickTop = 58;
Box attachedField() const {
    auto box = spotBox();
    box.top = quickTop;
    return notch::Layout::search(box);
}
Box quickInput() const {
    auto b = spotBox();
    if (!attached96)
        return RectF(b.left + 77, 78, b.right - 140, 122);
    auto field = attachedField();
    return RectF(field.left + 48, field.top, field.right - 114, field.bottom);
}
Box escapeKey() const {
    auto field = attachedField();
    return centered(field.right - 33, notch::Layout::rowY(field), 46, 24);
}
Box resizeGrip(Box b) const {
    float offset = attached96 ? notch::Layout::gripMid : 15;
    float side = attached96 ? 28.f : 30.f;
    return centered(b.right - offset, b.bottom - offset, side, side);
}
bool quickFeedback() const { return quick && noticeEnd > t && !quickHeight.active(t); }
Box quickNotice(Box b) const {
    if (!attached96)
        return centered(cx(), b.bottom - 22, 700, 36);
    constexpr float inset = notch::Layout::inset;
    return notch::Layout::bottomBand(b.left + inset, b.right - inset, b.bottom);
}
notch::Shape searchShape96(Box box, float v) const {
    float u = clamp1(v);
    float scale = max(.01f, r.unit * searchScale);
    float factor = island ? island->scale / scale : 1.f;
    auto start = !opening.to && island ? island->shape(playing::clock()) : startShape96;
    float half = min(568.f, lerp(start.half * factor, (box.right - box.left) * .5f, u + .25f * u * (1 - u)) +
                                max(0.f, v - 1) * 85);
    float h = lerp(start.height * factor, box.bottom - quickTop, u - .26f * u * (1 - u)) + max(0.f, v - 1) * 94;
    float shoulder = min(h * .36f, lerp(start.shoulder * factor, notch::Layout::shoulder, u));
    auto radius = min(h - shoulder, lerp(start.radius * factor, notch::Layout::corner, u));
    return {quickCanvas * .5f, half, h, radius, shoulder, u};
}
void attachedLens96(const notch::Shape &b) {
    auto &lens = r.liquid;
    auto &surface = lens.attached;
    auto density = min(r.unit * searchScale, r.software ? 1.f : 1.6f);
    int width = int(ceil(quickCanvas * density)), height = int(ceil(864 * density));
    if (!surface.art || int(surface.w) != width || int(surface.h) != height) {
        surface = {};
        lens.allocate(r.dc.Get(), surface, width, height);
    }
    array<float, 24> params = {b.cx,
                               b.half,
                               b.height,
                               b.radius,
                               b.shoulder,
                               density,
                               b.open,
                               .84f,
                               pointed.x - r.W / 2 + quickCanvas / 2,
                               pointed.y - quickTop,
                               .38f,
                               .085f,
                               0,
                               0,
                               0,
                               1,
                               .21f,
                               .48f,
                               .80f,
                               0,
                               .27f,
                               .27f,
                               .52f,
                               0};
    lens.finish();
    lens.render(surface, params, -2);
    lens.finish();
}
unsigned quickMoves = 0;
void fitQuick(bool finalSize = false) {
    if (quick && !finalSize) {
        float height = spotBox().bottom;
        if (filePending && !query.empty() && quickHeight.to)
            height = max(quickHeight.to, height);
        if (reduced || !quickHeight.to)
            quickHeight.set(height);
        else if (height != quickHeight.to)
            animate(quickHeight, height, .325f, 4);
        resizeAtRest = quickHeight.active(t) || sideOpen.active(t);
    }
    if (!quick || test || !win || !visible)
        return;
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(activeScreen, &mi))
        return;
    auto b = mi.rcMonitor;
    float scale = searchScale * r.unit;
    int w = int(quickCanvas * scale + .5f);
    int h = int((max(quickHeight.to, quickHeight.value(t)) +
                (quickHeight.active(t) ? abs(quickHeight.from - quickHeight.to) * .1f : 0) + 6) * scale + .5f);
    int y = attached96 ? b.top : b.top + int((r.H - 910) * r.unit * .43f);
    int x = b.left + (b.right - b.left - w) / 2;
    quickOffset = {(r.W - quickCanvas) * .5f, attached96 ? quickTop : 32.f};
    RECT current{};
    if (GetWindowRect(win, &current) && current.left == x && current.top == y &&
        current.right - x == w) {
        // Expand once before drawing. Contract only after the animation has settled.
        if (current.bottom - y == h || (!finalSize && resizeAtRest && current.bottom - y > h))
            return;
    }
    ++quickMoves;
    auto frameTime = t;
    SetWindowPos(win, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_NOCOPYBITS);
    t = frameTime;
}
// Blink only while a search field has keyboard focus. A tick requests a single frame.
static constexpr UINT_PTR caretTimer = 83;
bool caretActive = false, caretLit = false, resetBlink = true;
int imeCursor = -1;
#include "textedit.inl"
bool searchEditing() const {
    return !desktopBar && !ui.active() && !arranging && opened.empty() && opening.to &&
           (quick || focus.to || !query.empty() || !composition.empty());
}
void syncCaret() {
    bool active = searchEditing() && (test || (visible && win && GetFocus() == win));
    if (!resetBlink && active == caretActive)
        return;
    resetBlink = false;
    caretLit = caretActive = active;
    if (!win || test)
        return;
    KillTimer(win, caretTimer);
    if (active && composition.empty() && !reduced) {
        UINT interval = GetCaretBlinkTime();
        if (interval && interval != INFINITE)
            SetTimer(win, caretTimer, interval, nullptr);
    }
}
struct SearchLine {
    IDWriteTextLayout *layout;
    float origin, caret, underline, end, selectLeft, selectRight;
};
SearchLine searchLine(float left, float right, int size) {
    auto [a, b] = rangeText();
    auto pos = composition.empty() ? insertion() : a;
    auto value = composition.empty() ? query : query.substr(0, a) + composition + query.substr(b);
    // Shape the whole line once, including trailing spaces and UTF-16 clusters.
    auto layout = r.layout(value, 8192, size * 2, size, quick ? 500 : 400);
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    float width = m.widthIncludingTrailingWhitespace;
    float start = quick ? left : max(left, (left + right - width) * .5f);
    auto advance = [&](size_t pos) {
        if (pos >= value.size())
            return width;
        float x = 0, y = 0;
        DWRITE_HIT_TEST_METRICS hit{};
        return SUCCEEDED(layout->HitTestTextPosition(UINT32(pos), FALSE, &x, &y, &hit)) ? x - m.left : width;
    };
    float cursor = advance(pos + (composition.empty() ? 0
                                  : imeCursor < 0     ? composition.size()
                                                      : min<size_t>(imeCursor, composition.size())));
    start -= max(0.f, start + cursor - right + 5);
    return {layout,
            start - m.left,
            start + cursor,
            start + advance(pos),
            start + advance(pos + composition.size()),
            start + advance(a),
            start + advance(b)};
}
void paintCaret(float x, float y, float height) {
    if (caretLit)
        r.roundBox(RectF(x - 1, y - height * .5f, x + 1, y + height * .5f), 1, 0xa6dfff, 1);
}
void paintSearch(float left, float right, float y, int size) {
    auto line = searchLine(left, right, size);
    auto dc = r.dc.Get();
    dc->PushAxisAlignedClip(RectF(left - 2, y - size, right, y + size), D2D1_ANTIALIAS_MODE_ALIASED);
    if (composition.empty() && line.selectLeft != line.selectRight)
        r.roundBox(RectF(min(line.selectLeft, line.selectRight), y - size * .61f,
                         max(line.selectLeft, line.selectRight), y + size * .67f),
                   3, 0x439aff, .66f);
    dc->DrawTextLayout({line.origin, y - size}, line.layout, r.color(0xffffff, 1),
                       D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    if (!composition.empty())
        r.line(line.underline, y + size * .77f, line.end, y + size * .77f, 1, .8f);
    paintCaret(line.caret + (insertion() == query.size() && composition.empty() ? 2.5f : 0.f), y + .5f,
               size * 1.10f);
    dc->PopAxisAlignedClip();
}
void drawQuick() {
    auto &lens = r.liquid;
    auto dc = r.dc.Get();
    pointed = reduced ? P{cx(), 80} : P{lightX.value(t), lightY.value(t)};
    auto b = spotBox();
    if (resizeAtRest && !quickHeight.active(t) && !sideOpen.active(t)) {
        resizeAtRest = false;
        fitQuick(true);
    }
    b.bottom = max(324.f, quickHeight.value(t));
    b.top = quickTop;
    auto glass60 = b;
    glass60.right = outerSpot().right;
    float v = reduced ? 1 : opening.value(t);
    auto cap = searchShape96(glass60, v);
    if (attached96)
        attachedLens96(cap);
    else
        lens.draw(dc, lens.spot, glass60, 31, pointed, 0, 8, 1);
    if (actionOpen.to || actionOpen.active(t))
        lens.draw(dc, lens.fileLens, actionsBox(), 22, pointed, .4f, 7, 1);
    lens.finish();
    r.beginUI(0, quickOffset, true);
    if (!test)
        dc->SetTransform(Mat::Translation(-quickOffset.x, -quickOffset.y) *
                         Mat::Scale(r.unit * searchScale, r.unit * searchScale));
    if (test && !win) {
        dc->DrawBitmap(r.wall.Get(),
                       RectF(quickOffset.x, quickOffset.y, r.W + quickOffset.x, r.H + quickOffset.y));
    }
    auto pivot = P{cx(), 99};
    Mat base;
    dc->GetTransform(&base);
    bool layer96 = false;
    Box focusBounds{};
    if (attached96) {
        float lensLeft = r.W * .5f - quickCanvas * .5f;
        auto bounds96 = RectF(lensLeft, quickTop, lensLeft + quickCanvas, quickTop + 864);
        dc->DrawBitmap(lens.attached.art.Get(), bounds96);
        if (v < .38f) {
            r.end(1);
            return;
        }
        float amount = smooth((v - .38f) / .62f);
        if (!reduced && searchFocus96.active(t))
            amount = min(amount, clamp1(searchFocus96.value(t)));
        if (amount < .999f) {
            focusBounds =
                RectF(r.W * .5f - cap.half + 12, quickTop, r.W * .5f + cap.half - 12, quickTop + cap.height - 12);
            if (!reduced && amount > .015f) {
                r.soften(5.2f * (1 - amount), bounds96,
                         {r.W * .5f, 99}, .974f + .026f * amount);
                dc->GetTransform(&base);
            }
            auto fade = LayerParameters1(focusBounds, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                         Mat::Identity(), amount);
            dc->PushLayer(fade, nullptr);
            layer96 = true;
            dc->SetTransform(Mat::Translation(0, -16 * (1 - amount)) * base);
        }
    } else {
        dc->SetTransform(Mat::Scale(.94f + .06f * v, .94f + .06f * v, pivot) *
                         Mat::Translation(0, 12 * (1 - v)) * base);
        panelSurface(glass60, 31, 1, lens.spot.art);
    }
    auto input = quickInput();
    auto field = attachedField();
    if (attached96)
        r.roundBox(field, notch::Layout::bandRadius, 0xffffff, .085f);
    r.symbol(0xe721, attached96 ? field.left + 22 : b.left + 43, attached96 ? 100 : 101,
             attached96 ? 21 : 26, .91f);
    float left = input.left;
    if (query.empty() && composition.empty()) {
        r.caption(L"搜索应用、文件或系统设置", left + 5, 100, 548, 24, .65f, 420, 0xffffff, -1);
        paintCaret(left, 100.5f, 26);
    } else
        paintSearch(left, input.right, 100, 24);
    if (!query.empty())
        r.symbol(find(savedFilters.begin(), savedFilters.end(), query) == savedFilters.end() ? 0xe718
                                                                                             : 0xe840,
                 b.right - 111, attached96 ? 100 : 101, 18, .88f);
    if (attached96) {
        auto esc = escapeKey();
        keyCap(L"Esc", notch::Layout::midX(esc), notch::Layout::rowY(esc), esc.right - esc.left, .87f);
        r.line(field.left, 142, field.right, 142, 1, .15f);
    } else {
        keyCap(L"Esc", b.right - 48, 101, 45, .87f);
        r.line(b.left + 23, 143, b.right - 23, 143, 1, .17f);
    }
    dc->PushAxisAlignedClip(RectF(b.left, b.top, glass60.right, b.bottom - 8), D2D1_ANTIALIAS_MODE_ALIASED);
    drawSpot();
    dc->PopAxisAlignedClip();
    if (quickFeedback()) {
        auto toast = quickNotice(b);
        if (attached96 && photoPath.empty())
            r.roundBox(toast, notch::Layout::bandRadius, 0xffffff, .085f);
        else
            r.roundBox(toast, attached96 ? notch::Layout::bandRadius : 14, 0x0f203a, .98f);
        r.caption(tip, notch::Layout::midX(toast), notch::Layout::rowY(toast), 440, 15, 1);
    }
    if (photoPath.empty())
        for (int i = 0; i < 3; i++) {
            float offset = attached96 ? notch::Layout::gripMid - 3.5f : 13;
            float q = offset + 2 + 5 * i;
            r.line(glass60.right - q, b.bottom - offset, glass60.right - offset, b.bottom - q, 1.35f, .44f);
        }
    if (layer96) {
        dc->PopLayer();
        r.resolveSoft(focusBounds);
    }
    r.end(attached96 ? 1.f : clamp1(v));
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
        if(k.starts_with(L"\x1f" L"action90")&&_wtoi(k.c_str()+9)>=1000){action90(_wtoi(k.c_str()+9));return;}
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
    if (quick && !query.empty() && abs(p.y - (attached96 ? 100 : 101)) < 21 &&
        abs(p.x - spotBox().right + 111) < 21) {
        pinQuery();
        return true;
    }
    if (!query.empty() && abs(p.y - spotBox().top - 28) < 20) {
        if (resultGroup >= 5 && abs(p.x - spotBox().left - 555) < 21) {
            layout66 = (layout66 + 1) % 3;
            galleryMode = layout66 != 0;
            saveSearchView();
            animate(sideOpen, sidePanel() ? 1.f : 0.f, .32f, 4);
            fitQuick();
            return true;
        }
        int tab = int(floor((p.x - spotBox().left - (quick && attached96 ? 18 : 16)) / 64));
        if (tab >= 0 && tab < 8) {
            changeGroup(tab);
            return true;
        }
    }
    int i = hit(p);
    if (galleryOn() || i < 0 || p.x < spotBox().right - 151)
        return false;
    float x = spotBox().right - p.x;
    if (x < 59)
        return false;
    selected = i;
    quickAction(x < 104 ? 'C' : cat.apps.contains(results[i]) ? 'D' : VK_RETURN, i);
    return true;
}
