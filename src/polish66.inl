Motion tabGlass, swipe66, ambientFade;
double rowsTime = -1, seekStamp = -1;
map<wstring, int> rowMemory;
vector<pair<wstring, int>> oldRows;
Bitmap transitionImage, priorImage;
Box flightFrom{}, flightTo{};
int slideSign = 1;
UINT ambientColor = 0x6a9dec, previousTint = 0x6a9dec;
future<pair<wstring, preview::Image>> vectorJob;
unsigned vectorTarget = 0;
void rememberRows() {
    rowMemory.clear();
    oldRows.clear();
    rowsTime = t;
    if (!searching() || inFolder())
        return;
    int start = currentSpot() * 8;
    for (int j = start; j < min(start + 8, int(results.size())); ++j) {
        auto &k = results[j];
        rowMemory[k] = j - start;
        if (index.extra.contains(k))
            oldRows.emplace_back(index.extra.at(k).title, j - start);
    }
}
void highlight66(const wstring &title, float x, float y, float width, float a) {
    auto word = lower(query);
    if (word.starts_with(L"@"))
        word.erase(0, 1);
    if (word.empty())
        return;
    auto name = lower(title);
    auto pos = name.find(word);
    if (pos == name.npos)
        return;
    auto line = r.layout(title, int(width), 36, 18, 550);
    DWRITE_TEXT_METRICS metrics{};
    line->GetMetrics(&metrics);
    DWRITE_HIT_TEST_METRICS region[10];
    UINT32 n = 0;
    if (FAILED(line->HitTestTextRange(UINT32(pos), UINT32(word.size()), x + (metrics.width - width) * .5f,
                                      y - 18, region, 10, &n)))
        return;
    for (unsigned j = 0; j < n; j++) {
        float left = max(x, region[j].left), right = min(x + width, region[j].left + region[j].width);
        if (right > left)
            r.roundBox(RectF(left - 2, y - 11, right + 2, y + 11), 5, 0x8bdfff, .28f * a);
    }
}
void glow66(Box b, UINT rgb, float a) {
    if (a < .005f)
        return;
    D2D1_GRADIENT_STOP stops[] = {{0, D2D1::ColorF(rgb, clamp1(a))}, {1, D2D1::ColorF(rgb, 0)}};
    ComPtr<ID2D1GradientStopCollection> ramp;
    ComPtr<ID2D1RadialGradientBrush> light;
    auto mid = P{Chrome::midX(b), Chrome::midY(b)};
    if (SUCCEEDED(r.dc->CreateGradientStopCollection(stops, 2, &ramp)) &&
        SUCCEEDED(r.dc->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(mid, {0, 0}, Chrome::w(b) * .5f, Chrome::h(b) * .5f),
            ramp.Get(), &light)))
        r.dc->FillRectangle(b, light.Get());
}
void setTint(const preview::Image &img) {
    uint64_t red = 0, green = 0, blue = 0, sum = 0;
    for (size_t i = 0; i < img.pixels.size(); i += max<size_t>(1, img.pixels.size() / 320)) {
        auto value = img.pixels[i];
        if ((value >> 24) < 165)
            continue;
        unsigned rr = (value >> 16) & 255, gg = (value >> 8) & 255, bb = value & 255;
        auto weight = 1 + max({rr, gg, bb}) - min({rr, gg, bb});
        red += rr * weight;
        green += gg * weight;
        blue += bb * weight;
        sum += weight;
    }
    previousTint = ambientColor;
    ambientColor = sum ? UINT((red / sum << 16) | (green / sum << 8) | (blue / sum)) : 0x6389be;
    ambientFade.set(0);
    animate(ambientFade, 1, .32f, 1);
}
void glassTab66(float x, float y, float a) {
    auto state = tabGlass.state(t);
    float mid = x + 48 + clamp(state.first, -.07f, 7.07f) * 64,
          stretch = reduced ? 0 : min(16.f, abs(state.second) * .46f);
    auto b = centered(mid, y + 28, 60 + stretch, 32 - stretch * .12f);
    r.roundBox(RectF(b.left, b.top + 2, b.right, b.bottom + 3), 16, 0x091a30, .14f * a);
    r.gradient(b, 16, 0xf0fcff, 0x86c9ff, .35f * a, .17f * a, true);
    r.roundBox(b, 16, 0xcbeeff, .46f * a, .9f);
    r.line(mid - 12, y + 13, mid + 12, y + 13, .95f, .42f * a);
}
void mediaHover66(P p) {
    auto player = mediaData.player;
    if (!player || !autoVideo || reduced || t - previewStamp < .23 || t - seekStamp < .092)
        return;
    int i = previewIndex();
    if (!fileAt(i) || finder::category(lower(previewPath)) != finder::Video)
        return;
    Box region = canvas60();
    if (galleryOn() && !solo60() && inside(tileBox(i % 8), p))
        region = tileBox(i % 8);
    if (!inside(region, p) || abs(p.x - mouse.x) < 1)
        return;
    auto st = player->status();
    if (st.length > 0 && st.muted && st.playing) {
        player->seek(st.length * clamp1((p.x - region.left) / Chrome::w(region)));
        seekStamp = t;
    }
}
void listThumb66(const lookup::Extra &e, Box b, float alpha) {
    auto it = minis.find(e.path);
    if (it == minis.end() && !test && !miniJob.valid() && t - rowsTime > .07) {
        miniJob = async(launch::async, [path = e.path, db = files60] {
            if ((db && !db->scope.visible(path)) ||
                (GetFileAttributesW(path.c_str()) & library::volumes::skip))
                return Thumb{path};
            return thumbnail(path, false);
        });
        wakeUntil = max(wakeUntil, t + .065);
    }
    if (it != minis.end() && it->second) {
        P zero{};
        drawMediaImage(it->second, b, 11, alpha, true, 1, zero);
    } else
        r.symbol(e.glyph, Chrome::midX(b), Chrome::midY(b), 23, alpha);
}
void startFlight66(bool opening66) {
    if (reduced)
        return;
    int i = previewIndex();
    auto item = fileAt(i);
    if (!item)
        return;
    auto it = minis.find(item->path);
    transitionImage.Reset();
    if (previewPath == item->path)
        transitionImage = frameReady ? videoArt : photoArt;
    if (!transitionImage && it != minis.end())
        transitionImage = it->second;
    if (!transitionImage)
        return;
    auto sz = transitionImage->GetSize();
    float z = min(690.f / sz.width, 442.f / sz.height);
    flightTo = centered(r.W * .5f, 443.f, sz.width * z, sz.height * z);
    auto pos = spotBox();
    flightFrom = galleryOn() && !solo60() ? tileBox(i % 8)
                 : solo60()               ? canvas60()
                                          : centered(pos.left + 54, pos.top + 88 + 74 * (i % 8), 44, 44);
    if (!opening66 && quick) {
        float dx = r.W * .5f - cx() - (sidePanel() ? 192.f : 0.f);
        flightFrom.left += dx;
        flightFrom.right += dx;
    }
}
void paintFlight66() {
    if (!photoShow.active(t) || reduced) {
        transitionImage.Reset();
        return;
    }
    if (!transitionImage)
        return;
    float f = clamp(photoShow.value(t), 0.f, 1.028f);
    auto b = RectF(lerp(flightFrom.left, flightTo.left, f), lerp(flightFrom.top, flightTo.top, f),
                   lerp(flightFrom.right, flightTo.right, f), lerp(flightFrom.bottom, flightTo.bottom, f));
    P pos{};
    float a = photoShow.to ? 1 : clamp1(f * 10);
    drawMediaImage(transitionImage, b, 16, a, true, 1, pos);
    r.roundBox(b, 16, 0xe0f4ff, .28f * a, 1);
}
void vectorZoom66() {
    if (vectorJob.valid() && vectorJob.wait_for(chrono::seconds(0)) == future_status::ready) {
        auto [path, img] = vectorJob.get();
        if (!img.pixels.empty() && path == previewPath)
            photoArt = r.bitmap(img.w, img.h, img.pixels.data());
    }
    if (test || !photoArt || !lower(previewPath).ends_with(L".svg"))
        return;
    auto b = canvas60();
    unsigned wanted = unsigned(
        clamp(ceil(max(Chrome::w(b), Chrome::h(b)) * r.unit * zoom60.to / 512.) * 512., 1024., 4096.));
    auto old = photoArt->GetPixelSize();
    if (wanted > max(old.width, old.height) && wanted > vectorTarget && !vectorJob.valid() &&
        !zoom60.active(t)) {
        vectorTarget = wanted;
        vectorJob = async(launch::async, [path = previewPath, wanted] {
            return make_pair(path, preview::vectorImage(path, wanted));
        });
    }
    if (vectorJob.valid() && win)
        SetTimer(win, 96, 35, nullptr);
}
