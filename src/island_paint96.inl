// Shared margins for the compact banner, live activity and expanded footer.
void compactInfo(Renderer &r, const Status &s, float alpha, float y, float span, bool meter, double at) {
    if (alpha < .002f || !s.icon)
        return;
    float left = cx - span * .5f + 16, right = cx + span * .5f - 16;
    r.symbol(s.icon, left + 9, y, meter ? 18 : 16, alpha, s.tint);
    if (meter) {
        float value = clamp1(levelMotion.value(at)), start = left + 30, end = right - 46;
        r.roundBox(RectF(start, y - 2.5f, end, y + 2.5f), 2.5f, 0xffffff, .18f * alpha);
        if (value > 0)
            r.roundBox(RectF(start, y - 2.5f, start + max(5.f, (end - start) * value), y + 2.5f), 2.5f,
                       s.tint, alpha);
    } else {
        float reserved = s.value.empty() ? 0.f : 51.f;
        r.caption(s.title, left + 27, y, span - 62 - reserved, 14, alpha, 510, 0xffffff, -1);
    }
    r.caption(s.value, right, y, 51, 13, alpha, 560, s.tint, 1);
}
void paintAgenda(Renderer &r, float a, double at) {
    if (a < .002f)
        return;
    auto glyph = [&](Hit button, float dx, wchar_t icon, bool plain = false) {
        float scale = 1 + (hot == button ? .055f * emphasis.value(at) : 0) -
                      (pressed == button ? .085f * press.value(at) : 0);
        float strength = hot == button ? .19f : plain ? 0 : .078f;
        bool add = button == Add;
        if (strength > 0)
            r.circle(cx + dx, 29, 15 * scale, a * strength * (add ? 1.8f : 1.f), 0,
                     add ? 0x9bdcff : 0xffffff);
        r.symbol(icon, cx + dx, 29, roundf((plain ? 12 : 14) * scale),
                 a * (plain && hot != button ? .70f : 1.f), add ? 0xaee5ff : 0xffffff);
    };
    r.caption(dayText(agenda.selected), cx - 158, 29, 92, 17, a, 575, hot == Today ? 0xb3e2ff : 0xffffff, -1);
    glyph(WeekBack, -49, 0xe76b, true);
    glyph(WeekNext, -13, 0xe76c, true);
    if (track.available)
        glyph(Calendar, 69, 0xe8d6);
    glyph(Add, 110, 0xe710);
    glyph(Search, 151, 0xe721);
    float shift = dayDirection * (1 - dayMotion.value(at)) * 10;
    auto mon = agenda.monday();
    for (int j = 0; j < 7; ++j) {
        float x = cx + (j - 3) * 48;
        auto d = mon + chrono::days(j);
        bool chosen = d == agenda.selected, today = d == agenda.today;
        r.caption(wstring(1, L"一二三四五六日"[j]), x, 59, 40, 11, a * (today ? .95f : .54f), 440,
                  today ? 0xa6ddff : 0xffffff);
        if (chosen || hot == Hit(Day0 + j))
            r.circle(x, 82, 13.5f, a * (chosen ? .98f : .12f), 0, chosen ? 0xbbe5ff : 0xffffff);
        r.caption(to_wstring(unsigned(chrono::year_month_day(d).day())), x, 82, 42, 14, a, chosen ? 630 : 480,
                  chosen  ? 0x122237
                  : today ? 0xa0deff
                          : 0xffffff);
        if (any_of(agenda.items.begin(), agenda.items.end(), [&](auto &i) { return i.day == d && !i.done; }))
            r.circle(x, 100, 1.6f, a, 0, 0x9ddaff);
    }
    r.line(cx - 158, 108, cx + 158, 108, .7f, .135f * a);
    auto count = agenda.countDay();
    float fade = a * (.45f + .55f * dayMotion.value(at)) * smooth((shape(at).height - 196) / 24);
    if (!count) {
        r.circle(cx - 128 + shift, 157, 21, .095f * fade, 0, 0x9cdfff);
        r.symbol(0xe787, cx - 128 + shift, 157, 20, .98f * fade, 0xb4dfff);
        r.caption(agenda.selected == agenda.today ? L"今天暂无安排" : L"当天暂无安排", cx - 93 + shift, 145,
                  248, 16, fade, 560, 0xffffff, -1);
        r.caption(L"添加待办或会议提醒", cx - 93 + shift, 169, 245, 13, fade * (hot == Add ? 1.f : .79f), 440,
                  0xaedfff, -1);
    }
    for (int row = 0; row < 3; ++row) {
        int i = agenda.at(row);
        if (i < 0)
            break;
        auto &item = agenda.items[i];
        float y = 127 + row * 33, x = cx - 156 + shift;
        bool check = hot == Hit(Row0 + 2 * row);
        if (check || hot == Hit(Row0 + 2 * row + 1))
            r.roundBox(centered(cx, y, 334, 31), 12, 0xffffff, .076f * fade);
        float opacity = fade * (item.done ? .61f : 1);
        auto tint = item.done ? 0x81eabf : item.minute < 0 ? 0xa6daff : 0xffcf92;
        r.caption(item.minute < 0 ? (item.done ? L"完成" : L"待办") : hm(item.minute), x, y, 48, 13, opacity,
                  550, tint, -1);
        r.roundBox(centered(x + 51, y, 2.6f, 14), 1.3f, tint, opacity * .85f);
        r.caption(item.title, x + 65, y, 207, 14, opacity, 460, 0xffffff, -1);
        float tick = cx + 149 + shift;
        r.circle(tick, y, check ? 8.5f : 7.75f, fade * (item.done || check ? 1 : .58f), item.done ? 0 : 1.25f,
                 item.done ? 0x7de1ba : 0xc4d7eb);
        if (item.done || check)
            r.symbol(0xe73e, tick, y, 10, fade * (item.done ? 1 : .8f), item.done ? 0x143029 : 0xc4d7eb);
    }
    if (count > 3)
        r.roundBox(
            centered(cx + 171, 115 + agenda.scroll * 91.f / count + 136.5f / count, 2.6f, 273.f / count),
            1.3f, 0xffffff, fade * .48f);
}
void paintActivity(Renderer &r, const Shape &b, const Shape &second, double at) {
    float u = b.open, m = clamp1(media.value(at)), notice = shapedAlert(at);
    float a = live(at), bar = banner(at);
    if (second.open > .76f && active.icon) {
        float show = smooth((second.open - .76f) / .24f);
        float x = second.cx, y = second.inset + second.height * .5f;
        // The detached value focuses separately. No blur on the playing track.
        if (!reduced)
            r.soften(2.3f * (1 - show), RectF(x - 43, 0, x + 43, 43), {x, y}, .91f + .09f * show);
        // Keep the value legible when the secondary island is completely detached.
        if (hot == Badge)
            r.roundBox(centered(x, y, 63 * second.open, 26 * second.open), 13, 0xffffff, .09f * show);
        r.symbol(active.icon, x - 19, y, 13, show, active.tint);
        r.caption(active.value, x + 9, y, 41, 12, show, 570, active.tint);
        r.resolveSoft(RectF(x - second.half + 2, second.inset + 4, x + second.half - 2,
                            second.inset + second.height - 4));
    }
    float noticeFade = smooth((notice - .66f) / .34f);
    if (!reduced && noticeFade > .002f)
        r.soften(3.2f * (1 - noticeFade), RectF(cx - 160, 0, cx + 160, 64), {cx, b.height * .5f},
                 .94f + .06f * noticeFade);
    compactInfo(r, alert, noticeFade, b.height * .5f, min(alertWidth(at), b.half * 2), levelOnly(), at);
    r.resolveSoft(RectF(cx - b.half + 7, 2, cx + b.half - 7, b.height - 2));
    compactInfo(r, active,
                smooth((a - .65f) / .35f) * (1 - smooth(3 * m)) * (1 - smooth(u * 3)) * (1 - smooth(bar * 2)),
                b.height * .5f, min(202.f, b.half * 2), false, at);
    float ft = footerOpacity(b, at);
    if (ft > .001f) {
        float y = b.height - 28;
        auto band = centered(cx, y, 342, 32);
        r.roundBox(band, 16, 0xffffff, (hot == Badge ? .134f : .066f) * ft);
        r.roundBox(band, 16, 0xffffff, .072f * ft, .7f);
        if (!reduced)
            r.soften(2.6f * (1 - ft), RectF(cx - 173, y - 19, cx + 173, y + 19), {cx, y}, .96f + .04f * ft);
        compactInfo(r, active, ft * (1 - bar), y, 342, false, at);
        compactInfo(r, alert, ft * bar, y, 342, false, at);
        r.resolveSoft(band);
    }
}
float shapedAlert(double at) const {
    return banner(at) * (1 - smooth(clamp1(flow.value(at)) * 2));
}
