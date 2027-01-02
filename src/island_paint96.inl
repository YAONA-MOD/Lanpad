// The same leading icon, baseline and trailing value are used for a compact
// task, a temporary reading, and the band below an expanded panel.
void compactInfo(Renderer &r, const Status &s, float alpha, Box area, bool meter, double at,
                 bool privateMeeting = false) {
    if (alpha < .002f || !s.icon)
        return;
    if (&s == &alert && feedback == Feedback::Accessory) {
        paintBattery(r, area, alpha);
        return;
    }
    float y = Layout::rowY(area);
    float margin = (area.bottom - area.top - 20) * .5f;
    float left = area.left + margin, right = area.right - margin;
    r.symbol(s.icon, left + 10, y, meter ? 18 : 16, alpha, s.tint);
    if (&s == &alert && (feedback == Feedback::WeChat || feedback == Feedback::WindowsNotice ||
                         feedback == Feedback::Staged)) {
        r.caption(s.title, left + 28, y, max(1.f, right - left - 48), 14, alpha, 520, 0xffffff, -1);
        r.symbol(0xe76c, right - 9, y, 11,
                 alpha * (hot == OpenWeChat || hot == OpenNotifications || hot == OpenShelf ? 1.f : .68f));
        return;
    }
    if (meter) {
        float value = clamp1(levelMotion.value(at)), start = left + 30, end = right - 48;
        if (end > start + 6) {
            r.roundBox(RectF(start, y - 2.5f, end, y + 2.5f), 2.5f, 0xffffff, .18f * alpha);
            if (value > 0)
                r.roundBox(RectF(start, y - 2.5f, start + max(5.f, (end - start) * value), y + 2.5f), 2.5f,
                           s.tint, alpha);
        }
    } else {
        float reserved = s.value.empty() ? 0.f : 58.f;
        r.caption(privateMeeting ? L"会议提醒" : s.title, left + 28, y, max(1.f, right - left - 28 - reserved),
                  14, alpha, 510, 0xffffff, -1);
    }
    if (!meter || !s.value.ends_with(L"%")) {
        r.caption(s.value, right, y, 50, 13, alpha, 560, s.tint, 1);
        return;
    }
    // Roll just the digits that changed, never the unit or an unchanged digit.
    r.caption(L"%", right, y, 21, 13, alpha, 560, s.tint, 1);
    float q = clamp1(counterFade.value(at));
    bool rolling = !reduced && q < 1 && priorValue.ends_with(L"%") && !r.soft.drawing;
    auto digit = [](const wstring &value, size_t i) -> wchar_t {
        return i + 1 < value.size() ? value[value.size() - 2 - i] : 0;
    };
    auto paintDigit = [&](wchar_t c, float x, float shift, float opacity) {
        if (c)
            r.caption(wstring(1, c), x, y + shift, 16, 13, opacity * alpha, 560, s.tint);
    };
    bool changed = false;
    for (size_t i = 0; i < 3; ++i) {
        auto c = digit(s.value, i);
        if (rolling && digit(priorValue, i) != c)
            changed = true;
        else
            paintDigit(c, right - 15.5f - i * 7.85f, 0, 1);
    }
    if (changed) {
        auto digits = RectF(right - 43, y - 15, right - 9, y + 15);
        float distance = _wtoi(priorValue.c_str()) > _wtoi(s.value.c_str()) ? -5.f : 5.f;
        r.soften(1.2f * 4 * q * (1 - q), digits, {right - 24, y}, 1);
        for (size_t i = 0; i < 3; ++i) {
            auto before = digit(priorValue, i), after = digit(s.value, i);
            if (before == after)
                continue;
            float x = right - 15.5f - i * 7.85f;
            paintDigit(before, x, -distance * q, 1 - q);
            paintDigit(after, x, distance * (1 - q), q);
        }
        r.resolveSoft(digits);
    }
}
void navigation(Renderer &r, Hit button, Box area, wchar_t icon, float a, double at, bool plain = false) {
    float zoom = 1 + (hot == button ? .045f * emphasis.value(at) : 0) -
                 (pressed == button ? .085f * press.value(at) : 0);
    float alpha = hot == button ? .17f : plain ? 0 : .075f;
    bool add = button == Add;
    float x = Layout::midX(area), y = Layout::rowY(area);
    if (alpha > 0)
        r.circle(x, y, Layout::bandRadius * min(1.f, zoom), a * alpha * (add ? 1.7f : 1.f), 0,
                 add ? 0x9bdcff : 0xffffff);
    r.symbol(icon, x, y, lroundf((plain ? 12 : 15) * zoom),
             a * (plain && hot != button ? .70f : 1.f), add ? 0xaee5ff : 0xffffff);
}
void panelNav(Renderer &r, bool jobs, float a, double at) {
    if (media.to)
        navigation(r, Music, layout.nav(2), 0xe8d6, a, at);
    navigation(r, jobs ? Calendar : Add, layout.nav(1), jobs ? 0xe787 : 0xe710, a, at);
    navigation(r, Search, layout.nav(0), 0xe721, a, at);
}
void paintAgenda(Renderer &r, float a, double at) {
    if (a < .002f)
        return;
    r.caption(dayText(agenda.selected), layout.left(), Layout::navY, 96, 17, a, 575,
              hot == Today ? 0xb3e2ff : 0xffffff, -1);
    navigation(r, WeekBack, layout.week(0), 0xe76b, a, at, true);
    navigation(r, WeekNext, layout.week(1), 0xe76c, a, at, true);
    panelNav(r, false, a, at);
    auto mon = agenda.monday();
    for (int j = 0; j < 7; ++j) {
        float x = Layout::midX(layout.day(j));
        auto d = mon + chrono::days(j);
        bool chosen = d == agenda.selected, today = d == agenda.today;
        r.caption(wstring(1, L"一二三四五六日"[j]), x, Layout::dayTop + 8, 40, 11,
                  a * (today ? .95f : .62f), 470, today ? 0xa6ddff : 0xffffff);
        float numberY = Layout::dayTop + 28;
        if (chosen || hot == Hit(Day0 + j))
            r.circle(x, numberY, 12.5f, a * (chosen ? .98f : .12f), 0, chosen ? 0xbbe5ff : 0xffffff);
        r.caption(to_wstring(unsigned(chrono::year_month_day(d).day())), x, numberY, 42, 14, a, chosen ? 630 : 480,
                  chosen ? 0x122237 : today ? 0xa0deff : 0xffffff);
        if (agenda.hasOpenItem(d))
            r.circle(x, numberY + 17, 1.6f, a, 0, 0x9ddaff);
    }
    auto count = agenda.countDay();
    float progress = clamp1(dayMotion.value(at)), shift = dayDirection * (1 - progress) * 6;
    float bottom = min(agendaExtent.value(at), contentHeight(at)) - Layout::inset;
    float fade = a * (.4f + .6f * progress) * smooth((bottom - Layout::listTop) / Layout::dayRow);
    if (fade < .002f)
        return;
    auto list = RectF(layout.left(), Layout::listTop, layout.right(), bottom);
    r.roundBox(list, Layout::bandRadius, 0xffffff, fade * ((!count && hot == Add) ? .14f : .062f));
    r.dc->PushAxisAlignedClip(list, D2D1_ANTIALIAS_MODE_ALIASED);
    if (!count) {
        float x = layout.left() + 30 + shift, y = Layout::rowY(layout.emptyDay());
        r.circle(x, y, 18, .11f * fade, 0, 0x9cdfff);
        r.symbol(0xe787, x, y, 17, fade, 0xb4dfff);
        r.caption(agenda.selected == agenda.today ? L"今天暂无安排" : L"当天暂无安排",
                  x + 30, y - 10, 248, 15, fade, 550, 0xffffff, -1);
        r.caption(L"添加待办或会议提醒", x + 30, y + 11, 248, 13, fade * .85f, 440, 0xaedfff, -1);
    }
    for (int row = 0; row < 3; ++row) {
        int i = agenda.at(row);
        if (i < 0)
            break;
        auto &item = agenda.items[i];
        auto area = layout.agendaRow(row);
        float y = Layout::rowY(area), x = area.left + 13 + shift;
        float opacity = fade * smooth((bottom - area.top) / Layout::dayRow);
        bool check = hot == Hit(Row0 + 2 * row);
        if (check || hot == Hit(Row0 + 2 * row + 1))
            r.roundBox(area, Layout::bandRadius, 0xffffff, .085f * opacity);
        auto tint = item.done ? 0x81eabf : item.minute < 0 ? 0xa6daff : 0xffcf92;
        float text = opacity * (item.done ? .61f : 1.f);
        r.caption(item.minute < 0 ? (item.done ? L"完成" : L"待办") : hm(item.minute), x, y, 48, 13, text,
                  550, tint, -1);
        r.roundBox(centered(x + 51, y, 2.5f, 14), 1.25f, tint, text * .85f);
        r.caption(item.title, x + 64, y, 216, 14, text, 460, 0xffffff, -1);
        float tick = area.right - Layout::dayRow / 2;
        r.circle(tick, y, check ? 8.5f : 7.75f, opacity * (item.done || check ? 1 : .58f), item.done ? 0 : 1.25f,
                 item.done ? 0x7de1ba : 0xc4d7eb);
        if (item.done || check)
            r.symbol(0xe73e, tick, y, 10, opacity * (item.done ? 1 : .8f), item.done ? 0x143029 : 0xc4d7eb);
    }
    if (count > 3) {
        float span = 3 * Layout::dayRow - 20;
        r.roundBox(centered(layout.right() - 3, Layout::listTop + 10 + (agenda.scroll + 1.5f) * span / count,
                            2, max(4.f, 3 * span / count)), 1, 0xffffff, fade * .48f);
    }
    r.dc->PopAxisAlignedClip();
}
// 环的中心与图形的视觉中心一致。进度用短圆弧表达，悬停后才让出文字位置。
void activityRing(Renderer &r, float x, float y, float radius, float progress, float alpha, UINT tint) {
    r.circle(x, y, radius, .21f * alpha, 1.55f, tint);
    if (progress < .002f)
        return;
    if (progress >= .997f) {
        r.circle(x, y, radius, alpha, 1.55f, tint);
        return;
    }
    ComPtr<ID2D1Factory> factory;
    r.dc->GetFactory(&factory);
    ComPtr<ID2D1PathGeometry> arc;
    check(factory->CreatePathGeometry(&arc));
    ComPtr<ID2D1GeometrySink> sink;
    check(arc->Open(&sink));
    float angle = progress * 6.2831853f;
    P end{x + sinf(angle) * radius, y - cosf(angle) * radius};
    sink->BeginFigure({x, y - radius}, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(ArcSegment(end, SizeF(radius, radius), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                            progress > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    check(sink->Close());
    r.dc->DrawGeometry(arc.Get(), r.color(tint, alpha), 1.55f);
    r.circle(end.x, end.y, .775f, alpha, 0, tint);
    r.circle(x, y - radius, .775f, alpha, 0, tint);
}
void paintTasks(Renderer &r, float a, double at) {
    if (a < .002f || !taskCount)
        return;
    float note = smooth(footerNotice(at));
    auto head = layout.taskHeader();
    r.caption(L"进行中", head.left, Layout::navY, 90, 17, a * (1 - note), 575, 0xffffff, -1);
    if (taskCount > 1)
        r.caption(to_wstring(taskCount) + L" 项", head.left + 65, Layout::navY, 75, 13,
                  .7f * a * (1 - note), 500, 0xffffff, -1);
    if ((hot == OpenWeChat && chatTarget.window) || hot == OpenNotifications || hot == OpenShelf)
        r.roundBox(head, Layout::bandRadius, 0xffffff, a * note * .1f);
    compactInfo(r, alert, a * note, head, levelOnly(), at);
    panelNav(r, true, a, at);
    float bottom = min(contentHeight(at), taskExtent.value(at)) - Layout::inset;
    float height = taskRowSize.value(at);
    float more = smooth((height - Layout::taskRow) / (Layout::tallTask - Layout::taskRow));
    for (int i = 0; i < taskCount; ++i) {
        auto box = layout.job(i, height);
        auto &item = taskStatus(tasks[i]);
        float alpha = a * smooth((bottom - box.bottom + 12) / 12);
        if (alpha < .002f)
            continue;
        bool focus = selectedTask == tasks[i], over = hot == Hit(Task0 + i);
        float y = Layout::rowY(box), x = box.left + 20 + more * 6;
        r.roundBox(box, Layout::bandRadius, focus ? item.tint : 0xffffff,
                   alpha * ((focus ? .13f : .07f) + (over ? .09f : 0.f)));
        bool ring = item.level >= 0;
        if (ring)
            activityRing(r, x, y, 11.5f, focus ? clamp1(taskFill.value(at)) : item.level, alpha, item.tint);
        r.symbol(item.icon, x, y, ring ? 13 : 18, alpha, item.tint);
        float textX = x + 24;
        r.caption(item.title, textX, y - more * 10, box.right - 102 - textX, 15, alpha, 520, 0xffffff, -1);
        if (more > .001f) {
            const wchar_t *fallback = tasks[i] == Task::Download ? L"查看软件更新" :
                                      tasks[i] == Task::Focus ? L"本轮专注 25 分钟" :
                                      tasks[i] == Task::Meeting ? L"查看周历" : L"打开文件中转站";
            r.caption(item.detail.empty() ? fallback : item.detail, textX, y + 11, box.right - 102 - textX,
                      12, alpha * more * .74f, 450, 0xffffff, -1);
        }
        r.caption(item.value, box.right - 36, y, 55, 14, alpha, 570, item.tint, 1);
        r.symbol(0xe76c, box.right - 17, y, 11, alpha * (over ? 1.f : .62f));
    }
}
void paintActivity(Renderer &r, const Shape &b, const Shape &second, double at) {
    float u = b.open, m = clamp1(media.value(at)), notice = sideNotice() ? 0.f : shapedAlert(at);
    float a = live(at), bar = banner(at);
    if (second.open > .47f && active.icon) {
        float show = smooth((second.open - .47f) / .42f);
        float x = second.cx, y = second.inset + second.radius;
        float open = clamp1((second.half - second.radius) / 22.f);
        float iconX = x - 22.f * open;
        float push = pressed == Badge ? clamp1(press.value(at)) : 0;
        float zoom = (.8f + .20f * show) * (1 - .05f * push);
        if (!reduced)
            r.soften(2.1f * (1 - show), RectF(x - 44, 0, x + 44, 44), {iconX, y}, zoom);
        if (hot == Badge)
            r.roundBox(centered(x, y, 2 * second.half - 8, 26), 13, 0xffffff, (.06f + push * .08f) * show);
        float labelFade = smooth((open - .60f) / .40f);
        if (active.level >= 0)
            activityRing(r, iconX, y, 11.5f * zoom, clamp1(taskFill.value(at)), show, active.tint);
        r.symbol(active.icon, iconX, y, lroundf((active.level >= 0 ? 13 : 17) * zoom), show, active.tint);
        r.caption(active.value, x + 12, y + (1 - labelFade) * 3, 40, 12, show * labelFade, 570, active.tint);
        r.resolveSoft(RectF(x - second.half + 2, second.inset + 1, x + second.half - 2,
                            second.inset + second.height - 1));
    }
    auto dot = bell(at);
    if (dot.radius > 0) {
        float y = dot.inset + dot.radius;
        r.circle(dot.cx, y, dot.radius, 1.f, 0, 0x000000);
        r.circle(dot.cx, y, dot.radius, .32f, .8f / r.unit, alert.tint);
        if (dot.open > .6f)
            r.symbol(alert.icon, dot.cx, y, 16, smooth((dot.open - .6f) / .4f),
                     hot == OpenNotifications ? 0xffffff : alert.tint);
    }
    float noticeFade = smooth((notice - .48f) / .52f);
    auto compact = centered(cx, b.height * .5f, b.half * 2, min(b.height, Layout::alertHeight));
    if (noticeFade > .002f) {
        if (!reduced)
            r.soften(2.8f * (1 - noticeFade), RectF(cx - 160, 0, cx + 160, 64), {cx, b.height * .5f},
                     .94f + .06f * noticeFade);
        if (displayingMeter(at)) {
            r.symbol(alert.icon, cx - 15, b.height * .5f, 12, noticeFade, alert.tint);
            r.caption(alert.value, cx + 9, b.height * .5f, 36, 12, noticeFade, 550, 0xffffff);
        } else
            compactInfo(r, alert, noticeFade, compact, levelOnly(), at);
        r.resolveSoft(compact);
    }
    auto hideTitle = [&](const Status &item) {
        return item.icon == 0xe787 && !options[Options::ShowTitle];
    };
    float compactAlpha = smooth((a - .65f) / .35f) * (1 - smooth(3 * m)) * (1 - smooth(u * 3)) *
                         (1 - smooth((sideNotice() ? 0.f : bar) * 2));
    compactInfo(r, active, compactAlpha, compact, false, at, hideTitle(active));
    auto band = b.trayBox();
    if (b.tray > .001f) {
        r.roundBox(band, Layout::bandRadius * b.tray, 0x000000, clamp1(b.tray * 2));
        r.roundBox(band, Layout::bandRadius * b.tray, active.icon ? active.tint : alert.tint, .24f * b.tray,
                   1.f / r.unit);
    }
    float ft = footerOpacity(b, at);
    if (ft <= .001f)
        return;
    a = footerTask(at);
    float reminder = sameReminder() ? smooth(bar) : 0.f;
    bar = footerNotice(at);
    float y = Layout::rowY(band), both = smooth(a) * smooth(bar);
    auto cell = band;
    cell.right -= Layout::half * both;
    if (hot == Badge && taskCount)
        r.roundBox(cell, Layout::bandRadius, 0xffffff, .085f * ft);
    if (both > .01f)
        r.line(cx, y - 7, cx, y + 7, 1, .22f * ft * both);
    float switchT = clamp1(swapTask.value(at));
    float defocus = max(2.6f * (1 - ft), 2.15f * 4 * switchT * (1 - switchT));
    if (!reduced)
        r.soften(defocus, RectF(band.left - 3, band.top - 3, band.right + 3, band.bottom + 3),
                 {cx, y}, .96f + .04f * ft);
    if (switchT < 1)
        compactInfo(r, lastTask, ft * a * (1 - switchT), cell, false, at, hideTitle(lastTask));
    compactInfo(r, active, ft * a * switchT * (1 - reminder), cell, false, at, hideTitle(active));
    compactInfo(r, alert, ft * a * switchT * reminder, cell, false, at);
    r.resolveSoft(band);
    auto hint = band;
    hint.left += Layout::half * smooth(a);
    if ((hot == OpenWeChat && chatTarget.window) || hot == OpenNotifications || hot == OpenShelf)
        r.roundBox(hint, Layout::bandRadius, 0xffffff, ft * bar * .1f);
    compactInfo(r, alert, ft * smooth((bar - .70f) / .30f), hint, levelOnly(), at);
}
float shapedAlert(double at) const {
    return banner(at) * (1 - smooth(clamp1(flow.value(at)) * 2));
}
