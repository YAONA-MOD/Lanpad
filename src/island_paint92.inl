static wstring sourceName(wstring app) {
    auto known = playing::identify(app);
    if (known > playing::Other && known < playing::Local)
        return playing::names[known];
    auto key = lower(app);
    for (auto [id, label] :
         {pair{L"cloudmusic", L"网易云音乐"}, pair{L"qqmusic", L"QQ 音乐"}, pair{L"spotify", L"Spotify"},
          pair{L"applemusic", L"Apple Music"}, pair{L"chrome", L"Chrome"}, pair{L"msedge", L"Microsoft Edge"},
          pair{L"firefox", L"Firefox"}, pair{L"bilibili", L"哔哩哔哩"}})
        if (key.find(id) != wstring::npos)
            return label;
    if (app.empty() || app.size() > 35 || app.find_first_of(L"!{}\\") != wstring::npos)
        return L"系统媒体";
    return app;
}
void artwork(Renderer &r, Cover &art, float x, float y, float side, float alpha) {
    if (alpha <= .001f || side < 1)
        return;
    if (!art.texture && art.photo && !art.photo->pixels.empty()) {
        auto &image = *art.photo;
        unsigned size = min(image.w, image.h);
        vector<UINT32> pixels(size * size);
        for (unsigned line = 0; line < size; line++)
            for (unsigned k = 0; k < size; k++) {
                float u = abs(k + .5f - size * .5f), v = abs(line + .5f - size * .5f),
                      radius = size * (Layout::bandRadius / Layout::art);
                float dx = max(0.f, u + radius - size * .5f), dy = max(0.f, v + radius - size * .5f);
                float fade = clamp1((radius - hypotf(dx, dy)) * .34f + .5f);
                auto c = image.pixels[(line + (image.h - size) / 2) * image.w + k + (image.w - size) / 2];
                if (fade < 1) {
                    auto a = unsigned(fade * 256);
                    c = ((((c & 0x00ff00ff) * a) >> 8) & 0x00ff00ff) |
                        ((((c >> 8) & 0x00ff00ff) * a) & 0xff00ff00);
                }
                pixels[line * size + k] = c;
            }
        art.texture = r.bitmap(size, size, pixels.data());
    }
    auto area = centered(x, y, side, side);
    if (art.texture)
        r.dc->DrawBitmap(art.texture.Get(), &area, clamp1(alpha), D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,
                         nullptr, nullptr);
    else {
        r.gradient(area, side * (Layout::bandRadius / Layout::art), 0x80bdfe, 0x4852aa, alpha, alpha, true);
        r.symbol(0xe8d6, x, y, int(side * .48f), alpha);
    }
    r.roundBox(area, side * (Layout::bandRadius / Layout::art), 0xffffff, alpha * .16f, .62f);
}
void triangle(Renderer &r, float x, float y, float size, int facing, float alpha) {
    if (alpha <= .001f)
        return;
    ComPtr<ID2D1Factory> factory;
    r.dc->GetFactory(&factory);
    ComPtr<ID2D1PathGeometry> geometry;
    check(factory->CreatePathGeometry(&geometry));
    ComPtr<ID2D1GeometrySink> path;
    check(geometry->Open(&path));
    auto pt = [&](float dx, float dy) -> P { return {x + dx * size * facing, y + dy * size}; };
    path->BeginFigure(pt(-.4f, -.39f), D2D1_FIGURE_BEGIN_FILLED);
    path->AddBezier(BezierSegment(pt(-.4f, -.504f), pt(-.334f, -.536f), pt(-.236f, -.48f)));
    path->AddLine(pt(.436f, -.091f));
    path->AddBezier(BezierSegment(pt(.53f, -.036f), pt(.53f, .036f), pt(.436f, .091f)));
    path->AddLine(pt(-.236f, .48f));
    path->AddBezier(BezierSegment(pt(-.334f, .536f), pt(-.4f, .504f), pt(-.4f, .39f)));
    path->EndFigure(D2D1_FIGURE_END_CLOSED);
    check(path->Close());
    r.dc->FillGeometry(geometry.Get(), r.color(0xffffff, alpha));
}
void control(Renderer &r, Hit item, float x, float y, float a, bool enabled, double at) {
    float focus = hot == item ? clamp1(emphasis.value(at)) : 0;
    float push = pressed == item ? press.value(at) : 0;
    float size = 1.f + .043f * focus - .073f * push;
    float alpha = a * (enabled ? 1.f : .28f);
    if (item == Words || item == Output)
        alpha *= .76f + .24f * focus;
    if (focus > 0 && enabled)
        r.circle(x, y, (item == Toggle ? 19 : 17) * size, alpha * focus * (.105f + .085f * push));
    if (item == Toggle) {
        float pause = clamp1(play.value(at));
        triangle(r, x + 1.65f * size, y, (1 - .25f * pause) * size * 24, 1, alpha * (1 - pause));
        for (int dx : {-1, 1})
            r.roundBox(centered(x + dx * 5.5f * size, y, 6.75f * size, (17 + 7 * pause) * size), 2.06f,
                       0xffffff, alpha * pause);
    } else if (item == Previous || item == Next) {
        int sign = item == Next ? 1 : -1;
        for (int i : {-1, 1})
            triangle(r, x + i * 5.65f * size - .9f * sign, y, 14 * size, sign, alpha);
    } else if (item == Words) {
        r.roundBox(centered(x, y - 1, 18 * size, 14 * size), 4 * size, 0xffffff, alpha, 1.45f);
        r.line(x - 4 * size, y + 6 * size, x - 4 * size, y + 10 * size, 1.45f, alpha);
        r.line(x - 4 * size, y + 10 * size, x + .4f * size, y + 6 * size, 1.45f, alpha);
        for (int i : {-1, 1}) {
            r.circle(x + i * 2.7f * size, y - 2 * size, 1.5f * size, alpha);
            r.line(x + (i * 2.7f + 1) * size, y - 1.4f * size, x + (i * 2.7f - .6f) * size, y + 1.7f * size,
                   1.2f, alpha);
        }
        if (!lyrics.empty())
            r.circle(x, y + 13, 1.4f, alpha, 0, 0x98deff);
    } else if (item == Output) {
        auto clip = RectF(x - 14, y - 15, x + 14, y + 1);
        r.dc->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int radius : {5, 9})
            r.circle(x, y, float(radius) * size, alpha, 1.45f);
        r.dc->PopAxisAlignedClip();
        auto transform = Mat::Identity();
        r.dc->GetTransform(&transform);
        r.dc->SetTransform(Mat::Rotation(-90, {x, y + 5 * size}) * transform);
        triangle(r, x, y + 5 * size, 11 * size, 1, alpha);
        r.dc->SetTransform(transform);
    }
}
void paint(double at, Bitmap demo = {}) {
    auto &r = *renderer;
    auto b = shape(at);
    float u = b.open, v = clamp1(media.value(at)), cut = clamp1(transition.value(at));
    float dx = cx - b.half;
    auto &device = r.liquid;
    if (!lens.art)
        device.allocate(r.dc.Get(), lens, r.width, r.height);
    auto &from = prior.photo ? prior : cover;
    auto &to = track.available ? cover : prior;
    auto mix = [&](float a, float z) { return lerp(a, z, cut); };
    // Only the hairline surrounding the opaque black surface takes on the
    // activity tint. Keep the 24-float buffer shared with the launcher.
    float jobs = clamp1(taskView.value(at)) * smooth(u / .75f);
    float replace = sideNotice() ? 0.f : shapedAlert(at);
    array<float, 24> params{cx, b.half, b.bodyHeight(), b.radius, 0, r.unit};
    auto tintAt = [&](UINT rgb, int channel) { return float((rgb >> (16 - 8 * channel)) & 255) / 255; };
    for (int i = 0; i < 3; i++) {
        float base = mix(from.a[i], to.a[i]);
        float accent = lerp(base, tintAt(0x8bd5ff, i), calendarAmount(at));
        accent = lerp(accent, tintAt(active.tint, i), max(jobs, live(at) * (1 - v)));
        params[16 + i] = lerp(accent, tintAt(alert.tint, i), replace);
    }
    // Rasterize the primary and secondary silhouettes together.
    auto second = satellite(at);
    if (second.open > 0) {
        params[12] = second.cx;
        params[13] = second.half;
        params[14] = second.radius;
        params[19] = second.inset + second.radius;
        params[23] = second.neck;
        params[15] = float(active.tint & 0xffffff);
    }
    device.render(lens, params, -1);
    device.finish();
    r.dc->SetTarget(r.screen.Get());
    r.dc->BeginDraw();
    r.dc->SetTransform(Mat::Scale(r.unit, r.unit));
    r.dc->Clear(ColorF(0u, 0.f));
    auto viewport = RectF(0, 0, r.W, r.H);
    if (demo)
        r.dc->DrawBitmap(demo.Get(), viewport);
    r.dc->DrawBitmap(lens.art.Get(), viewport);
    // 封面先行，信息、进度和播放键稍后聚焦。收起时沿同一组位置返回。
    float e = smooth(u);
    float phase = clamp1(reveal.value(at));
    float show = smooth((u - .39f) / .61f) * smooth(phase / .52f);
    float air = smooth(clamp1(airView.value(at)));
    float other = 1 - smooth(clamp1(shelfView.value(at))*1.65f) * smooth(u * 3);
    float song = other * (1 - air) * smooth((v - .47f) / .53f) * (1 - smooth(replace * 1.6f)) *
                 (1 - smooth(agendaMotion.value(at) * 1.47f)) * (1 - smooth(jobs * 1.47f));
    float songAlpha = show * song;
    auto where = RectF(dx + 1, 0, cx + b.half - 1, b.bodyHeight() - 1);
    auto peak = [](float t) {
        t = clamp1(t);
        float z = 4 * t * (1 - t);
        return z * z;
    };
    // Use the same spring phase in both directions. A scrub, new meter
    // sample or ordinary progress update must never defocus the controls.
    float exchange = peak(cut);
    float change = max({peak(calendarAmount(at)), peak(replace), peak(v), peak(jobs)});
    bool headerOnly = exchange > 0 && change < .01f;
    bool sameTrack = u > 0 && u < 1 && v >= .999f && cut >= .999f &&
                     calendarAmount(at) <= .001f && replace <= .001f && jobs <= .001f;
    if (!reduced && !dragging() && !sameTrack) {
        float amount = max(exchange, change);
        r.soften(3.85f * amount, RectF(0, 0, r.W, headerOnly ? 96.f : r.H),
                 {cx, headerOnly ? min(50.f, b.height * .5f) : b.height * .48f}, 1 - .055f * amount);
    }
    r.dc->PushAxisAlignedClip(where, D2D1_ANTIALIAS_MODE_ALIASED);
    float reading = lyrics.empty() ? 0.f : smooth(clamp1(lyricsOpen.value(at)));
    float tools = smooth(clamp1(headerTools.value(at)));
    if (v < 1) {
        r.roundBox(centered(cx, b.height * .5f, 27 + 10 * hover.value(at), 2.25f), 1.125f, 0xffffff,
                   (1 - smooth(pullStretch.value(at)*3)) * (1 - smooth(soloShelf(at))) * (1 - e) * (1 - v) * .43f * (1 - footer(at)));
    }
    float panel = other * smooth((u - .65f) / .35f);
    paintAgenda(r, (1 - air) * panel * smooth((calendarAmount(at) - .32f) / .68f) * (1 - smooth(jobs * 1.6f)),
                at);
    paintTasks(r, (1 - air) * panel * smooth((jobs - .35f) / .65f), at);
    if (song > .001f) {
        float side = lerp(Layout::smallArt, Layout::art, e);
        float edge = lerp(Layout::smallInset, Layout::inset, e);
        float x = dx + edge + side * .5f, y = min(b.height / 2, edge + side * .5f);
        float labelX = x + side * .5f + 14; // Cover hover changes the image, never the text origin.
        float waveX = cx + b.half - edge - lerp(Layout::smallArt / 2, Layout::bandRadius, e);
        float waveY = y;
        if (hot == CoverArt)
            side += 1.5f * emphasis.value(at);
        if (pressed == CoverArt)
            side -= 3 * press.value(at);
        auto coverArea = centered(x, y, side + 2, side + 2);
        if (cut < 1)
            r.dc->PushAxisAlignedClip(coverArea, D2D1_ANTIALIAS_MODE_ALIASED);
        if (cut < 1)
            artwork(r, prior, x - direction * side * .16f * cut, y, side * (1 - .16f * cut),
                    song * (1 - smooth(cut / .78f)));
        artwork(r, to, x + direction * side * .16f * (1 - cut), y, side * (.84f + .16f * cut),
                song * smooth((cut - .22f) / .78f));
        if (cut < 1)
            r.dc->PopAxisAlignedClip();
        auto tint = [&](int i) { return int((.64f + .36f * mix(from.a[i], to.a[i])) * 255); };
        UINT color = UINT(tint(0) * 65536 + tint(1) * 256 + tint(2));
        float compactAlpha = song * smooth((clamp1(compactWords.value(at)) - .72f) / .28f) *
                             (1 - smooth(e * 3)) * smooth((b.half * 2 - 236) / 30) * (1 - smooth(live(at) * 3));
        if (compactAlpha > .001f) {
            if (lyricIndex < 0 || lyrics.empty() || lyrics[lyricIndex].second.empty())
                r.caption(track.title, cx, y, 182, 13, compactAlpha * .85f, 520);
            else
                paintLine(r, y, 182, 13, compactAlpha * clamp1(lyricFade.value(at)), color, at);
        }
        for (int j = 0; j < 6; j++) {
            float energy = clamp1(levels[j].value(at));
            float height = 3 + (track.playing && reduced ? float(j % 3) * 3.f : lerp(15.f, 21.f, e) * energy);
            r.roundBox(centered(waveX + 4.25f * (j - 2.5f), waveY, 2.75f, height), 1.375f, color,
                       song * (1 - smooth(tools * 1.6f)) * lerp(.52f, 1.f, clamp1(play.value(at))));
        }
        if (songAlpha > .001f) {
            // The cover and waveform already existed in the compact island.
            // Only newly revealed content needs to come into focus.
            if (sameTrack && !reduced && !dragging()) {
                r.dc->PopAxisAlignedClip();
                r.soften(3.25f * (1 - show), RectF(0, 0, r.W, r.H), {cx, b.height * .48f}, 1 - .025f * (1 - show));
                r.dc->PushAxisAlignedClip(where, D2D1_ANTIALIAS_MODE_ALIASED);
            }
            float top = 5 * (1 - show);
            float textRight = cx + b.half - edge - (tools > .01f ? 80.f : 44.f);
            float headWidth = max(1.f, textRight - labelX);
            float metadata = 1 - smooth(reading * 1.45f);
            float bubble = clamp1(toast.value(at));
            wstring hint;
            if (hot == Output)
                hint = options[Options::Bluetooth] ? L"声音设置 · 右键查看蓝牙电量"
                       : track.device.empty()      ? L"声音设置"
                                                   : track.device;
            else if (hot == Words || hot == CoverArt)
                hint = lyrics.empty() ? (instrumental ? L"纯音乐 · 载入本地歌词" : L"载入本地 LRC 歌词")
                       : !hasClock()  ? L"滚轮浏览 · 右键换歌词"
                                      : L"点击切换歌词 · 右键换歌词";
            // With no timeline, feedback occupies the secondary label instead
            // of adding another row or covering the transport buttons.
            wstring inlineHint;
            if (missingTime(at) > .5f)
                inlineHint = bubble > .01f ? tip : hint;
            auto labels = [&](const playing::Track &info, float shift, float alpha) {
                float left = labelX + shift;
                auto label = info.title.empty() ? sourceName(info.source) : info.title;
                auto artist = info.title.empty()    ? (info.playing ? L"正在播放" : L"已暂停")
                              : info.artist.empty() ? sourceName(info.source)
                                                    : info.artist;
                float baseline = Layout::headerY + top - 3 * reading;
                r.caption(label, left, baseline - 11, headWidth, 18, alpha * metadata, 620, 0xffffff, -1);
                r.caption(inlineHint.empty() ? artist : inlineHint, left, baseline + 12, headWidth, 14,
                          alpha * metadata * .74f, 510, 0xffffff, -1);
            };
            if (cut < 1)
                labels(old, -direction * cut * 13, songAlpha * (1 - smooth(cut / .78f)));
            labels(track, direction * (1 - cut) * 13, songAlpha * smooth((cut - .22f) / .78f));
            if (reading > .01f && !lyrics.empty()) {
                float fade = clamp1(lyricFade.value(at));
                float alpha = songAlpha * smooth((reading - .32f) / .68f) * smooth((cut - .4f) / .6f);
                float mid = labelX + headWidth * .5f;
                float line = Layout::lyricY + top + 3 * (1 - fade);
                bool activeLine = lyricIndex >= 0 && !lyrics[lyricIndex].second.empty();
                wstring above = lyricIndex > 0 ? lyrics[lyricIndex - 1].second : track.title;
                wstring below;
                if (music.translation && lyricIndex >= 0 && lyricIndex < int(wordTiming.size()))
                    below = wordTiming[lyricIndex].translation;
                bool translated = !below.empty();
                if (!translated && lyricIndex + 1 < int(lyrics.size()))
                    below = lyrics[lyricIndex + 1].second;
                r.caption(above, mid, line - 18, headWidth, 12, alpha * .55f, 500);
                if (activeLine)
                    paintLine(r, line, headWidth, 16, alpha * fade, color, at, mid);
                else
                    r.caption(L"♪", mid, line, headWidth, 15, alpha * .8f, 560, color);
                r.caption(inlineHint.empty() ? below : inlineHint, mid, line + 18, headWidth, 12,
                          alpha * (translated ? .82f : .55f), 500);
            }
            if (headerOnly && r.soft.drawing) {
                r.dc->PopAxisAlignedClip();
                r.resolveSoft(RectF(where.left, 0, where.right, min(where.bottom, 96.f)));
                r.dc->PushAxisAlignedClip(where, D2D1_ANTIALIAS_MODE_ALIASED);
            }
            float nav = songAlpha * smooth((u - .78f) / .22f) * smooth((tools - .4f) / .6f);
            navigation(r, Calendar, layout.nav(1, Layout::headerY), 0xe787, nav, at);
            navigation(r, Search, layout.nav(0, Layout::headerY), 0xe721, nav, at);
            float commands = songAlpha * smooth((u - .61f) / .39f) * smooth((b.bodyHeight() - 97) / 24) *
                             smooth((phase - .14f) / .56f);
            float row = commands * (1 - smooth(missingTime(at) * 2));
            bool timed = track.duration > 0;
            float thick = clamp1(seekLift.value(at)), scaleY = 1 + (1 - e) * .05f;
            float center = lineY * scaleY;
            float full = halfBar * 2, ht = 4 + 2 * thick;
            float pos = timed ? clamp1(float(elapsed(at) / track.duration)) : clamp1(float(track.fraction));
            float px = cx - halfBar + pos * full;
            r.roundBox(centered(cx, center, full, ht), ht * .5f, 0xffffff, row * .19f);
            if (pos > 0)
                r.roundBox(
                    RectF(cx - halfBar, center - ht * .5f, max(cx - halfBar + ht, px), center + ht * .5f),
                    ht * .5f, 0xffffff, row * (.78f + .22f * thick));
            if (timed && track.seek && thick > 0)
                r.circle(px, center, 5.6f * thick, row);
            float timeY = center + Layout::timeY - Layout::progressY;
            if (timed) {
                double played = floor(elapsed(at));
                r.caption(timestamp(played), cx - halfBar, timeY, 70, 13, row * .67f, 520, 0xffffff, -1);
                r.caption(L"−" + timestamp(track.duration - played), cx + halfBar, timeY, 70, 13, row * .67f,
                          520, 0xffffff, 1);
            } else if (hint.empty() && bubble < .01f)
                r.caption(track.fraction >= 0 ? to_wstring(int(round(track.fraction * 100))) + L"%"
                                              : L"未提供时长",
                          cx, timeY, 152, 12, row * .57f);
            if (timed && bubble < .01f && (dragging() || (hot == Progress && track.seek && thick > .08f))) {
                double time = dragging() ? dragTime : seekAt(pointerX);
                float previewX = cx - halfBar + full * float(time / track.duration);
                float strength = row * (dragging() ? 1.f : thick);
                auto bubbleBox = layout.seekPreview(previewX, time);
                r.roundBox(bubbleBox, 9, 0x0b1120, .94f * strength);
                r.roundBox(bubbleBox, 9, 0xffffff, .27f * strength, .85f);
                r.caption(timestamp(time), Layout::midX(bubbleBox), Layout::rowY(bubbleBox),
                          bubbleBox.right - bubbleBox.left - 4, 12, strength, 570);
            }
            if (!hint.empty() && bubble < .01f)
                r.caption(hint, cx, timeY, 192, 12, row * .86f, 510);
            if (bubble > .001f) {
                r.roundBox(centered(cx, timeY, 195, 22), 10, 0x070b19, row * bubble * .93f);
                r.caption(tip, cx, timeY, 187, 12, row * bubble, 480);
            }
            float rise = smooth((u - .76f) / .24f) * smooth((phase - .32f) / .56f);
            float iconsY = min(controlY(at) + 5 * (1 - rise), b.bodyHeight() - 24);
            float iconA = commands * rise * smooth((iconsY - controlY(at) + 18) / 18);
            control(r, Toggle, Layout::midX(layout.control(0)), iconsY, iconA, track.toggle, at);
            control(r, Previous, Layout::midX(layout.control(-1)), iconsY, iconA, track.previous, at);
            control(r, Next, Layout::midX(layout.control(1)), iconsY, iconA, track.next, at);
            control(r, Words, Layout::midX(layout.control(-2)), iconsY, iconA, true, at);
            control(r, Output, Layout::midX(layout.control(2)), iconsY, iconA, true, at);
        }
    }
    if (shelfView.value(at) > .001f && b.open > .62f) {
        // Keep the whole grid within the moving capsule, including during a reversal.
        float fit = min({1.f, 2 * b.half / Layout::width, b.bodyHeight() / shelfHeight});
        Mat original;
        r.dc->GetTransform(&original);
        if (fit < 1)
            r.dc->SetTransform(Mat::Scale(fit, fit, Point2F(cx, 0)) * original);
        paintShelf(r, b, at);
        if (fit < 1)
            r.dc->SetTransform(original);
    }
    r.dc->PopAxisAlignedClip();
    r.resolveSoft(where);
    paintAir(r, air * smooth((u - .8f) / .2f), at);
    paintActivity(r, b, second, at);
    paintShelfChip(r,b,at);
    paintPull(r,b,at);
    r.end(1);
    if (r.labels.size() > 58)
        r.labels.clear();
    lastDraw = at;
    dirty = false;
}
