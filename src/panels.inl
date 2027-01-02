// These members are included inside Pad so all input and animations stay on the Win32 thread.
Chrome ui;
bool needsLayer = true;
double recapture = 0;
float chromeSpeed(float v) const {
    return reduced ? 1 : clamp(v, 0.f, 1.1f);
}
float chromeAlpha(const Motion &m) const {
    return reduced ? clamp1(m.value(t)) : smooth(clamp1(m.value(t)) * 1.28f);
}
void invalidateLayer(float duration = .3f) {
    needsLayer = true;
    recapture = t + duration;
    wakeUntil = max(wakeUntil, recapture + .02);
}
Box animatedChrome(bool child = false) const {
    auto frame = child ? ui.sub : ui.frame;
    auto pivot = child ? P{ui.leftSide ? frame.right : frame.left, frame.top + 24} : ui.anchor;
    float from = ui.settings() ? .072f : ui.dialog() ? .85f : .74f;
    float v = chromeSpeed(child ? ui.child.value(t) : ui.open.value(t));
    float scale = lerp(from, 1.f, v);
    // 面板和触发按钮沿同一轨迹交接。只改变玻璃轮廓，文字保持等比。
    if (ui.settings() && !child && !reduced) {
        auto source = centered(pivot.x, pivot.y, 42, 42);
        return RectF(lerp(source.left, frame.left, v), lerp(source.top, frame.top, v),
                     lerp(source.right, frame.right, v), lerp(source.bottom, frame.bottom, v));
    }
    return Chrome::scale(frame, pivot, scale);
}
void prepareChrome() {
    auto &lens = r.liquid;
    auto dc = r.dc.Get();
    auto &plate = ui.settings()      ? lens.sheet
                  : ui.editingIcon() ? lens.editor
                  : ui.dialog()      ? lens.prompt
                                     : lens.popover;
    float rad = ui.settings() ? 34.f : ui.dialog() ? 28.f : 22.f;
    lens.draw(dc, plate, animatedChrome(), rad, pointed, 0,
              ui.settings()      ? 4
              : ui.editingIcon() ? 9
              : ui.dialog()      ? 7
                                 : 5,
              1);
    if (ui.childVisible() || ui.child.active(t))
        lens.draw(dc, lens.flyout, animatedChrome(true), 21, pointed, 0, 6, 1);
    lens.finish();
}
void panelSurface(Box box, float radius, float alpha, Bitmap b) {
    // 带柔边的环境阴影和贴近玻璃的接触阴影分开绘制。
    for (int i = 0; i < 14; i++) {
        float altitude = ui.active() ? clamp1(ui.open.value(t)) : .55f;
        float pad = .65f + i * (.88f + .61f * altitude);
        r.roundBox(RectF(box.left - pad, box.top - pad * .55f, box.right + pad, box.bottom + pad * 1.58f),
                   radius + pad, 0x010517, alpha * (.028f - .00165f * i));
    }
    r.dc->DrawBitmap(b.Get(), box, clamp1(alpha));
}
void overlayOrigin(bool sub = false) {
    auto b = sub ? ui.sub : ui.frame;
    auto dest = animatedChrome(sub);
    float scale = min(Chrome::w(dest) / Chrome::w(b), Chrome::h(dest) / Chrome::h(b));
    dest.left += (Chrome::w(dest) - Chrome::w(b) * scale) * .5f;
    r.dc->SetTransform(Mat::Scale(scale, scale) *
                       Mat::Translation(dest.left - ui.offset.x, dest.top - ui.offset.y) *
                       Mat::Scale(r.unit, r.unit));
}
float rowAlpha(int i, bool child = false) const {
    auto &m = child ? ui.child : ui.open;
    if (reduced)
        return chromeAlpha(m);
    if (!m.to)
        return chromeAlpha(m) * (ui.settings() ? smooth((m.value(t) - .39f) / .53f) : 1.f);
    double stagger = ui.settings() ? .032 : .030;
    return chromeAlpha(m) * out(float(t - m.start - (ui.settings() ? .065 : .019) - stagger * min(i,6)) / .165f);
}
float rise(int i, bool child = false) const {
    if (reduced)
        return 0;
    auto &m = child ? ui.child : ui.open;
    if (!m.to)
        return 0;
    return (1 - rowAlpha(i, child)) * (ui.settings() ? 13 : 6);
}
float downAmount(int id) const {
    return ui.pressed == id ? clamp1(ui.press.value(t)) : 0;
}
void mark(float x, float y, float size, float a) {
    r.line(x - size * .45f, y - .04f * size, x - size * .10f, y + .31f * size, 1.9f, a);
    r.line(x - size * .14f, y + .31f * size, x + size * .46f, y - .33f * size, 1.9f, a);
}
void keyCap(wstring text, float x, float y, float width, float a) {
    auto b = centered(x, y, width, 24);
    r.roundBox(b, 7, 0xffffff, .095f * a);
    r.roundBox(b, 7, 0xffffff, .16f * a, .7f);
    r.caption(text, x, y, width - 4, 13, a * .94f, 500);
}
void brand(float x, float y, float size, float a) {
    auto b = centered(x, y, size, size);
    if (auto icon = r.brandImage())
        r.dc->DrawBitmap(icon, &b, clamp1(a), D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
    else
        r.caption(L"岚", x, y, size, size * .74f, a, 600);
}
void focusRect(int id, Box b, float radius, float a) {
    if (ui.keyboard && ui.keyFocus == id)
        r.roundBox(b, radius, 0xc4e8ff, a * .95f, 1.3f);
}
#include "hub.inl"
#include "removal_view.inl"
void paintList(bool sub) {
    auto box = sub ? ui.sub : ui.frame;
    float width = Chrome::w(box);
    float a = chromeAlpha(sub ? ui.child : ui.open);
    if (!sub) {
        auto title = ui.key.empty() ? L"岚 · 启动台" : displayName(ui.key);
        bool group = cat.groups.contains(ui.key);
        if (ui.key.empty())
            brand(34, 34, 34, a);
        else if (group) {
            auto &v = folderView.at(ui.key);
            r.dc->DrawBitmap(r.folderGlass.Get(), centered(34, 34, 36, 36), a);
            for (int j = 0; j < min(4, int(v.size())); j++)
                r.icon(cat.apps.at(v[j]), 34 + (j % 2 - .5f) * 14, 34 + (j / 2 - .5f) * 14, 12, a);
        } else
            r.icon(cat.apps.at(ui.key), 34, 34, 35, a);
        r.caption(title, 63, 25, width - 82, 16, a, 600, 0xffffff, -1);
        wstring note = group            ? to_wstring(folderView.at(ui.key).size()) + L" 个应用"
                       : ui.key.empty() ? L"版本 10.2.0"

                       : cat.apps.at(ui.key).packaged ? L"打包应用"
                                                      : library::category(title);
        r.caption(note, 63, 45, width - 82, 12, a * .68f, 400, 0xffffff, -1);
        r.line(17, 62, width - 17, 62, .8f, a * .16f);
    }
    int count = sub ? ui.visibleCount() : int(ui.rows.size());
    int hot = sub ? ui.childHot : ui.hover;
    float barY = (sub ? ui.childBar : ui.bar).value(t);
    float level = clamp1((sub ? ui.childFade : ui.barFade).value(t)) * a;
    if (level > 0) {
        auto b = centered(width * .5f, barY, width - 17, 38);
        r.gradient(b, 11, accent(), accentDark(), level * .98f, level * .94f, true);
        r.roundBox(b, 11, 0xc2efff, .24f * level, .8f);
    }
    for (int i = 0; i < count; i++) {
        int id = sub ? 100 + ui.first + i : ui.rows[i].id;
        float y = (sub ? ui.topChild(id) : ui.top(i)) + 19.5f;
        float dy = rise(i, sub);
        float opacity = rowAlpha(i, sub);
        if (!sub && i && ui.rows[i].section != ui.rows[i - 1].section)
            r.line(17, y - 25, width - 17, y - 25, .7f, .17f * opacity);
        bool selectedRow = hot == id;
        bool destructive = id == 5 || id == 13 || id == 77;
        UINT ink = destructive && !selectedRow ? 0xffadab : 0xffffff;
        wstring label = sub ? cat.name(ui.targets[id - 100]) : ui.rows[i].label;
        wstring hint = sub ? L"" : ui.rows[i].hint;
        float push = downAmount(id);
        y += dy + push * .9f;
        if (push > 0)
            r.roundBox(centered(width * .5f, y, width - 21, 35), 10, 0x05162f, .13f * opacity * push);
        if (sub) {
            r.symbol(0xe8b7, 30, y, 17, opacity, selectedRow ? 0xffffff : 0xaddcff);
        } else
            r.symbol(ui.rows[i].glyph, 30, y, 17, opacity * (selectedRow ? 1 : .91f), ink);
        r.caption(label, 50, y, width - 67 - (hint.empty() ? 0 : 87), 15, opacity, 450, ink, -1);
        if (!hint.empty())
            r.caption(hint, width - 22, y, 108, 13, opacity * .73f, 400, 0xffffff, 1);
        if (id == 7)
            r.symbol(ui.leftSide ? 0xe76b : 0xe76c, width - 26, y, 13, opacity * .9f);
    }
    if (sub && int(ui.targets.size()) > count) {
        float h = Chrome::h(box) - 30, thumb = h * count / ui.targets.size();
        r.roundBox(RectF(width - 6, 15 + ui.first * h / ui.targets.size(), width - 3,
                         15 + ui.first * h / ui.targets.size() + thumb),
                   1.5f, 0xffffff, .42f * a);
    }
}
void paintDialog() {
    auto a = chromeAlpha(ui.open);
    bool confirm = ui.kind == Pop::Confirm;
    r.symbol(commandDialog ? 0xe756
             : aliasDialog ? 0xe70f
             : confirm     ? 0xe8b7
                           : 0xe8f4,
             38, 43, 23, a, 0x9cdcff);
    r.caption(commandDialog    ? L"快捷指令 · 输入名称"
              : aliasDialog    ? L"应用别名"
              : confirm        ? L"解散文件夹？"
              : ui.key.empty() ? L"新建文件夹"
                               : L"重命名文件夹",
              62, 43, 264, 21, a, 600, 0xffffff, -1);
    if (confirm) {
        r.caption(L"「" + cat.name(ui.key) + L"」", 184, 87, 320, 16, a, 500);
        r.caption(L"里面的应用将回到启动台。", 184, 113, 318, 15, a * .77f);
    } else {
        auto box = RectF(25, 80, 343, 126);
        r.roundBox(box, 13, 0x010a1c, .34f * a);
        r.roundBox(box, 13, 0x94d4ff, .91f * a, 1.5f);
        wstring value = ui.name + composition;
        DWRITE_TEXT_METRICS mt = {};
        while (!value.empty()) {
            r.layout(value, 3000, 36, 16, 400)->GetMetrics(&mt);
            if (mt.widthIncludingTrailingWhitespace < 278)
                break;
            value.erase(0, 1);
        }
        float width = value.empty() ? 0 : mt.widthIncludingTrailingWhitespace;
        if (ui.selectAll && width > 0)
            r.roundBox(RectF(39, 91, 43 + width, 115), 4, 0x1c83fc, .85f * a);
        else
            r.line(41 + width, 93, 41 + width, 113, 1.6f, a, 0x81d4ff);
        r.caption(value.empty() ? (commandDialog ? L"指令名，留空可移除"
                                   : aliasDialog ? L"输入搜索别名"
                                                 : L"输入文件夹名称")
                                : value,
                  42, 103, 287, 16, value.empty() ? .48f * a : a, 400, 0xffffff, -1);
    }
    for (int j = 0; j < 2; j++) {
        auto b = centered(j ? 266.5f : 101.5f, 167.5f, 153, 39);
        int id = 90 + j;
        r.roundBox(b, 13, j ? (confirm ? 0xde514e : 0x1779ef) : 0xffffff, (j ? .9f : .13f) * a);
        if (ui.hover == id)
            r.roundBox(b, 13, 0xffffff, (.10f + .07f * downAmount(id)) * a);
        r.roundBox(b, 13, 0xffffff, .16f * a, .8f);
        r.caption(j ? (confirm          ? L"解散"
                       : ui.key.empty() ? L"创建"
                                        : L"保存")
                    : L"取消",
                  Chrome::midX(b), 167 + downAmount(id), 130, 15, a, 550);
        focusRect(id, b, 13, a);
    }
}
void paintChrome() {
    auto &lens = r.liquid;
    auto a = chromeAlpha(ui.open);
    auto &plate = ui.settings()      ? lens.sheet
                  : ui.editingIcon() ? lens.editor
                  : ui.dialog()      ? lens.prompt
                                     : lens.popover;
    auto scale = Chrome::w(animatedChrome()) / Chrome::w(ui.frame);
    panelSurface(animatedChrome(), (ui.settings() ? 34.f : ui.dialog() ? 28.f : 22.f) * scale, a, plate.art);
    overlayOrigin();
    if (ui.settings())
        paintSettings();
    else if (ui.removing())
        paintRemoval();
    else if (ui.editingIcon())
        paintEditor();
    else if (ui.dialog())
        paintDialog();
    else
        paintList(false);
    auto screen = Mat::Translation(-ui.offset.x, -ui.offset.y) * Mat::Scale(r.unit, r.unit);
    r.dc->SetTransform(screen);
    if (ui.childVisible() || ui.child.active(t)) {
        // 子菜单和选中行之间保留一段随展开速度收窄的液桥。
        float phase = clamp1(ui.child.value(t));
        if (!reduced && phase > 0) {
            auto row = ui.bounds(7);
            float x = ui.leftSide ? ui.frame.left : ui.frame.right;
            float y = clamp(Chrome::midY(row), ui.sub.top + 25, ui.sub.bottom - 25);
            float direction = ui.leftSide ? -1.f : 1.f;
            float span = abs((ui.leftSide ? ui.sub.right : ui.sub.left) - x);
            float tension = sinf(phase * 3.14159f);
            for (int j = 0; j <= 12; j++) {
                float u = j / 12.f, radius = (4.8f + 8 * tension + 10 * powf(2 * u - 1, 2)) * phase;
                r.circle(x + direction * u * span, y, radius, a * .081f * phase, 0, 0xa3c5ee);
            }
            r.line(x, y - 4, x + direction * span, y - 4, 1, a * .5f * phase);
        }
        panelSurface(animatedChrome(true), 21, chromeAlpha(ui.child) * a, lens.flyout.art);
        overlayOrigin(true);
        paintList(true);
        r.dc->SetTransform(screen);
    }
}

void hoverCommand(int id, bool keyboard = false) {
    if (!ui.open.to)
        return;
    ui.keyboard = keyboard;
    if (keyboard)
        ui.keyFocus = id;
    bool child = id >= 100;
    if (ui.settings() || ui.dialog()) {
        ui.hover = id;
        wakeUntil = max(wakeUntil, t + .04);
        return;
    }
    if ((id == -1 || id == 0) && ui.childVisible() && id == -1)
        return;
    if (child && ui.childHot == id)
        return;
    if (!child && id == ui.hover && !ui.childHot && (id != 7 || ui.childVisible() || !keyboard))
        return;
    auto &bar = child ? ui.childBar : ui.bar;
    auto &fade = child ? ui.childFade : ui.barFade;
    if (!child) {
        ui.hover = id;
        ui.childHot = 0;
        if (id != 7 && ui.childVisible()) {
            animate(ui.child, 0, .15f, 1);
            animate(ui.childFade, 0, .12f, 1);
        }
    } else
        ui.childHot = id;
    if (id <= 0) {
        animate(fade, 0, .12f, 1);
        return;
    }
    auto b = ui.bounds(id);
    float y = Chrome::midY(b) - (child ? ui.sub.top : ui.frame.top);
    if (!fade.to || reduced)
        bar.set(y);
    else
        animate(bar, y, .215f);
    animate(fade, 1, .14f, 1);
    if (id == 7 && !keyboard && !ui.childVisible()) {
        ui.entered = t;
        if (win)
            SetTimer(win, 25, 148, nullptr);
    }
}
void expandTargets(bool keyboard) {
    if (ui.targets.empty() || !ui.open.to)
        return;
    ui.hover = 7;
    ui.first = 0;
    ui.childHot = 0;
    ui.childFade.set(0);
    auto b = ui.bounds(7);
    float y = clamp(b.top - 10, 18.f, r.H - ui.subHeight() - 18);
    float x = ui.frame.right + 5;
    ui.leftSide = (x + 236 > r.W - 18);
    if (ui.leftSide)
        x = ui.frame.left - 241;
    ui.sub = RectF(x, y, x + 236, y + ui.subHeight());
    if (!ui.childVisible())
        animate(ui.child, 1, .245f);
    if (keyboard)
        hoverCommand(100, true);
}
void closeChrome(bool immediate = false) {
    if (!ui.active())
        return;
    if (win)
        KillTimer(win, 25);
    if (ui.kind == Pop::Name)
        composition.clear();
    if (ui.settings() && ui.pressed >= 400 && ui.pressed<400+OptionCount)
        tuning(true);
    recording = -1;
    ui.pressed = 0;
    if (ui.trayOnly && !immediate) {
        hide();
        return;
    }
    if (immediate) {
        if (ui.editingIcon()) {
            sourceArt = {};
            design.clear();
            iconPreview.Reset();
        }
        ui = Chrome{};
        needsLayer = true;
        return;
    }
    if (ui.open.to) {
        animate(ui.open, 0, ui.settings() ? .34f : .20f, 1);
        animate(ui.child, 0, .145f, 1);
        animate(settingsHover, 0, .2f);
    }
}
void beginChrome(Pop which, P pivot) {
    clearHover();
    ui = Chrome{};
    aliasDialog = commandDialog = false;
    recording = -1;
    ui.kind = which;
    ui.anchor = pivot;
    ui.entered = t;
    invalidateLayer(.26f);
    animate(ui.open, 1, ui.settings() ? .445f : ui.dialog() ? .36f : .355f, 4);
}
void openSettings() {
    if (arranging)
        arrange(false);
    if (gesture)
        finishGesture();
    if (captured)
        return;
    auto b = settings();
    P pin = {Chrome::midX(b), Chrome::midY(b)};
    if (ui.settings() && !ui.open.to) {
        animate(ui.open, 1, .38f);
        return;
    }
    beginChrome(Pop::Settings, pin);

    ui.frame = centered(cx(), cy(), 800, 682);
    hub = 0;
    for (int j = 0; j < OptionCount; j++)
        knobs[j].set(float(opt[j]));
    hubFocus.set(0);
    hubEnter.set(1);
    ui.selection[4].set(float(theme));
    ui.selection[0].set(float(style));
    ui.selection[1].set(float(columns - 6));
    ui.selection[2].set(float(iconMode));
    ui.selection[3].set(float(mode));
    animate(settingsHover, 1, .25f);
}
void context(int idx, bool tray = false) {
    if (quick && !tray)
        return;
    if (gesture)
        finishGesture();
    if (captured || folder.active(t))
        return;
    if (idx >= int(list(inFolder()).size()))
        idx = -1;
    if (idx >= 0 && index.extra.contains(list(inFolder())[idx])) {
        selected = idx;
        return;
    }
    P point = mouse;
    beginChrome(tray ? Pop::Tray : idx < 0 ? Pop::Blank : Pop::Items, point);
    ui.trayOnly = tray;
    auto &rows = ui.rows;
    ui.idx = idx;
    if (idx >= 0) {
        ui.key = list(inFolder())[idx];
        rows.emplace_back(10, L"打开", 0xe8a7, 0, L"Enter");
        rows.emplace_back(11, L"移到首页最前", 0xe840);
        if (cat.groups.contains(ui.key)) {
            rows.emplace_back(12, L"重命名文件夹", 0xe8ac);
            rows.emplace_back(13, L"解散文件夹", 0xe8a1, 1);
        } else {
            for (auto &k : cat.root)
                if (cat.groups.contains(k) && k != opened)
                    ui.targets.push_back(k);
            if (!ui.targets.empty())
                rows.emplace_back(7, L"移入文件夹", 0xe8b7);
            if (inFolder())
                rows.emplace_back(14, L"移出文件夹", 0xe8de);
            rows.emplace_back(60, pinned(ui.key) ? L"取消收藏" : L"加入收藏", 0xe734, 1);
            rows.emplace_back(61, L"设置搜索别名…", 0xe70f, 1);
            rows.emplace_back(64, L"加入工作流…", 0xe8a9, 1);
            rows.emplace_back(63, L"快捷指令…", 0xe756, 1);
            rows.emplace_back(62, marks.contains(ui.key) && marks.size()>1 ?
                L"隐藏这 " + to_wstring(marks.size()) + L" 个应用" : L"隐藏应用", 0xe890, 1);
            rows.emplace_back(76, L"编辑图标", 0xe790, 1);
            rows.emplace_back(17, L"选择本地图标…", 0xeb9f, 1);
            error_code ec;
            if (fs::exists(glass::custom(cat.apps.at(ui.key)), ec))
                rows.emplace_back(18, L"恢复自动图标", 0xe72c, 1);
            if (!cat.apps.at(ui.key).packaged) {
                rows.emplace_back(15, L"显示快捷方式位置", 0xe838, 1);
                rows.emplace_back(16, L"重新指定启动文件…", 0xe71b, 1);
            }
            rows.emplace_back(77, L"卸载应用…", 0xe74d, 2);
        }
    } else if (tray) {
        rows.emplace_back(1, L"显示启动台", 0xe80f, 0, hotkey ? combination(0) : L"");
        rows.emplace_back(8, L"启动台设置", 0xe713);
        if (deskOpt.enabled) rows.emplace_back(78,desk.paused?L"返回岚桌面":L"显示 Windows 桌面",0xe7f4);
        rows.emplace_back(5, L"退出启动台", 0xe7e8, 1);
    } else {
        rows.emplace_back(2, L"新建文件夹", 0xe8f4);
        rows.emplace_back(8, L"启动台设置", 0xe713, 0, L"Ctrl ,");
        rows.emplace_back(3, L"扫描开始菜单", 0xe721, 1);
        rows.emplace_back(6, L"刷新高清图标", 0xe72c, 1);
        rows.emplace_back(9, L"撤销整理", 0xe7a7, 1, L"Ctrl Z");
        rows.emplace_back(4, L"收起启动台", 0xe74b, 2, L"Esc");
        rows.emplace_back(5, L"退出启动台", 0xe7e8, 2);
    }
    float h = ui.top(int(rows.size()) - 1) + Chrome::rowH + 10;
    ui.frame = Chrome::place(point, tray ? 246 : 266, h, r.W, r.H);
    ui.leftSide = ui.frame.right + 241 > r.W - 18;
    ui.anchor = {clamp(point.x, ui.frame.left, ui.frame.right),
                 clamp(point.y, ui.frame.top, ui.frame.bottom)};
}
void openTray() {
    leaveBar();
    KillTimer(win, 71);
    if (visible && !ui.trayOnly) {
        show();
        openSettings();
        return;
    }
    POINT pt;
    GetCursorPos(&pt);
    MONITORINFO info = {sizeof(info)};
    activeScreen = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    useMonitor(activeScreen);
    GetMonitorInfoW(activeScreen, &info);
    auto b = info.rcMonitor;
    if (!r.dc || r.width != UINT(b.right - b.left) || r.height != UINT(b.bottom - b.top)) {
        r = Renderer{};
        r.init(win, b.right - b.left, b.bottom - b.top, false, activeScreen);
        r.theme = theme;
        r.wallpaper(wallStyle());
    }
    reset();
    t = now();
    setupLight({(pt.x - b.left) / r.unit, (pt.y - b.top) / r.unit});
    opening.set(1);
    context(-1, true);
    ui.offset = {max(0.f, ui.frame.left - 29), max(0.f, ui.frame.top - 29)};
    int x = b.left + int(ui.offset.x * r.unit), y = b.top + int(ui.offset.y * r.unit);
    int w = min(int(b.right - x), int(ceil((Chrome::w(ui.frame) + 58) * r.unit)));
    int h = min(int(b.bottom - y), int(ceil((Chrome::h(ui.frame) + 64) * r.unit)));
    visible = true;
    SetWindowPos(win, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    draw();
    ShowWindow(win, SW_SHOW);
    if (!IsWindowVisible(win))
        ShowWindow(win, SW_SHOW);
    SetForegroundWindow(win);
    SetFocus(win);
}
void dialogChrome(int id, wstring k) {
    beginChrome(id == 13 ? Pop::Confirm : Pop::Name, {cx(), cy()});
    ui.key = id == 2 ? L"" : k;
    ui.frame = centered(cx(), cy(), 368, 212);
    if (id == 12) {
        ui.name = cat.name(k);
        ui.selectAll = true;
    }
}
void updateAppearance(int id) {
    int group;
    int dest;
    if (id >= 26 && id <= 28) {
        if (columns == id - 20)
            return;
        auto old = grid(false);
        int offset = current(false) * old.capacity();
        map<wstring, P> from;
        for (int i = offset; i < min(int(results.size()), offset + old.capacity()); i++)
            from[results[i]] = old.pos(cx(), i);
        columns = id - 20;
        group = 1;
        dest = columns - 6;
        auto g = grid(false);
        page.set(float(offset / g.capacity()));
        shifts.clear();
        for (int i = 0; i < int(results.size()) && !reduced; i++) {
            auto k = results[i];
            if (!from.contains(k))
                continue;
            auto p = g.pos(cx(), i);
            auto &shift = shifts[k];
            shift.x.set(from[k].x - p.x);
            shift.y.set(from[k].y - p.y);
            animate(shift.x, 0, .34f, 3);
            animate(shift.y, 0, .34f, 3);
        }
    } else if (id >= 30 && id <= 33) {
        if (style == id - 30 && !opt[LinkDesktop])
            return;
        setOption(Schedule, 0);
        setOption(LinkDesktop, 0);
        style = id - 30;
        dest = style;
        group = 0;
        r.wallpaper(wallStyle());
    } else if (id >= 50 && id <= 55) {
        if (iconMode == id - 50)
            return;
        iconMode = id - 50;
        group = 2;
        dest = iconMode;
    } else {
        if (mode == id - 40)
            return;
        mode = id - 40;
        group = 3;
        dest = mode;
    }
    prefs(true);
    r.blurReady = false;
    if (reduced)
        ui.selection[group].set(float(dest));
    else
        animate(ui.selection[group], float(dest), .33f);
    invalidateLayer(.36f);
}
void runCommand(int id) {
    if (id <= 0 || !ui.open.to)
        return;
    if(ui.removing()){
        removalAction(id);
        return;
    }
    if(id==77 && ui.kind==Pop::Items){
        startRemoval();
        return;
    }
    if (ui.settings() && id >= 200) {
        hubAction(id);
        return;
    }
    if (id == 64) {
        candidateApp = ui.key;
        closeChrome(true);
        openSettings();
        setHub(19);
        return;
    }
    if (id >= 60 && id <= 63) {
        auto k = ui.key;
        closeChrome(true);
        if (id == 60)
            pin(k, !pinned(k));
        if (id == 63) {
            dialogChrome(12, k);
            commandDialog = true;
            ui.name = index.commands.contains(k) ? index.commands[k] : L"";
            ui.selectAll = true;
        }
        if (id == 61) {
            dialogChrome(12, k);
            aliasDialog = true;
            ui.name = index.aliases.contains(k) ? index.aliases[k] : L"";
            ui.selectAll = true;
        }
        if (id == 62) {
            if (marks.contains(k)) concealMany(marks);
            else concealMany({k});
        }
        return;
    }
    if (id == 90) {
        closeChrome();
        return;
    }
    if (ui.editingIcon()) {
        iconAction(id);
        return;
    }
    if (id == 76) {
        auto key = ui.key;
        closeChrome(true);
        editCurrent(key);
        return;
    }
    if (id == 19) {
        iconPack();
        return;
    }
    if (id >= 70 && id < 74) {
        customize(id - 70);
        return;
    }
    if (id == 74) {
        cycleScreen();
        return;
    }
    if (id == 92) {
        ui.selectAll = false;
        return;
    }
    if (id == 91) {
        auto k = ui.key;
        if (commandDialog) {
            auto idText = lookup::compact(ui.name);
            for (auto &[other, name] : index.commands)
                if (other != k && lookup::compact(name) == idText) {
                    notice(L"指令名已被使用");
                    return;
                }
            if (idText.empty())
                index.commands.erase(k);
            else
                index.commands[k] = ui.name;
            saveShared();
            closeChrome(true);
            notice(idText.empty() ? L"已移除指令" : L"搜索 >" + idText + L" 即可打开");
            return;
        }
        if (aliasDialog) {
            if (lookup::compact(ui.name).empty())
                index.aliases.erase(k);
            else
                index.aliases[k] = ui.name;
            saveShared();
            closeChrome(true);
            if (!query.empty())
                search();
            notice(L"已更新搜索别名");
            return;
        }
        if (ui.kind == Pop::Confirm) {
            closeChrome(true);
            cat.dissolve(k);
            save();
            notice(L"文件夹已解散，应用已保留");
            return;
        }
        if (ui.name.find_first_not_of(L" 　") == wstring::npos) {
            notice(L"请输入文件夹名称");
            return;
        }
        auto name = ui.name;
        closeChrome(true);
        if (k.empty()) {
            cat.group(name);
            reset();
        } else
            cat.groups.at(k).name = name;
        save();
        return;
    }
    if (id == 7) {
        expandTargets(ui.keyboard);
        return;
    }
    if (id==78 && ui.trayOnly) {
        closeChrome();
        deskPause();
        return;
    }
    if (id == 1 || id == 8) {
        bool tray = ui.trayOnly;
        closeChrome(true);
        if (tray && !test) {
            visible = false;
            show();
        }
        if (id == 8)
            openSettings();
        return;
    }
    if (id == 2 || id == 12 || id == 13) {
        dialogChrome(id, ui.key);
        return;
    }
    if (ui.settings() && id >= 26 && id < 60) {
        updateAppearance(id);
        return;
    }
    auto k = ui.key;
    auto targets = ui.targets;
    int idx = ui.idx;
    bool stay = ui.settings() && (id == 3 || id == 6);
    if (!stay)
        closeChrome(true);
    if (id == 5) {
        if (!test)
            DestroyWindow(win);
        return;
    }
    if (id == 3) {
        firstWalk=false;pausedWalk=false;
        if(driveScan)driveScan->paused=false;
        driveRequested = !fullWalk || !driveScan;
        scanAsync(true);
        return;
    }
    if (id == 9) {
        undo();
        return;
    }
    if (id == 6) {
        if (!test) {
            notice(glass::busy ? L"正在更新图标" : L"正在从本机提取高清图标");
            glass::asyncRefresh(win, cat, true);
        }
        return;
    }
    if (id == 4) {
        hide();
        return;
    }
    if (id == 10) {
        activate(idx);
        return;
    }
    if (id == 11 || id == 14) {
        cat.detach(k);
        cat.root.insert(cat.root.begin(), k);
        reset();
        save();
        return;
    }
    externalCommand(unsigned(id), k, targets);
}
void dismissChild() {
    if (!ui.childVisible())
        return;
    animate(ui.child, 0, .17f, 1);
    ui.childHot = 0;
    ui.childFade.set(0);
    ui.keyFocus = 7;
}
void editChrome(wchar_t ch) {
    if(ui.settings()&&hub==24){editManager(ch);return;}
    if (ui.kind != Pop::Name || !ui.open.to)
        return;
    if (ch != 8 && ch < 32)
        return;
    if (ui.selectAll) {
        ui.name.clear();
        ui.selectAll = false;
    }
    if (ch == 8) {
        if (ui.name.empty())
            return;
        bool low = IS_LOW_SURROGATE(ui.name.back());
        ui.name.pop_back();
        if (low && !ui.name.empty() && IS_HIGH_SURROGATE(ui.name.back()))
            ui.name.pop_back();
    } else if (ch != 127 && ui.name.size() < 64)
        ui.name += ch;
}
void chromeKey(UINT vk) {
    if(ui.settings()&&hub==24&&vk==VK_ESCAPE&&!managerText.empty()){editManager(0);managerText.clear();return;}
    if (recording >= 0) {
        setBinding(vk);
        return;
    }
    if (ui.settings() && hub >= 10 && vk == VK_ESCAPE) {
        hubAction(226);
        return;
    }
    if (ui.settings() && ui.keyFocus >= 400 && ui.keyFocus < 400 + OptionCount &&
        (vk == VK_LEFT || vk == VK_RIGHT)) {
        hubAction(300 + 2 * (ui.keyFocus - 400) + (vk == VK_RIGHT));
        return;
    }
    if (!ui.open.to)
        return;
    if (ui.settings() && vk == VK_OEM_COMMA && GetKeyState(VK_CONTROL) < 0) {
        closeChrome();
        return;
    }
    if (vk == VK_ESCAPE || vk == VK_LEFT && ui.childVisible()) {
        if (ui.childVisible())
            dismissChild();
        else
            closeChrome();
        return;
    }
    if (ui.kind == Pop::Name) {
        if (vk == 'A' && GetKeyState(VK_CONTROL) < 0) {
            ui.selectAll = true;
            return;
        }
        if (vk == 'V' && GetKeyState(VK_CONTROL) < 0 && OpenClipboard(win)) {
            if (auto h = GetClipboardData(CF_UNICODETEXT)) {
                if (auto p = (wchar_t *)GlobalLock(h)) {
                    for (int i = 0; p[i] && i < 64; i++)
                        if (p[i] >= 32)
                            editChrome(p[i]);
                    GlobalUnlock(h);
                }
            }
            CloseClipboard();
            return;
        }
    }
    if (vk == VK_RETURN || (vk == VK_SPACE && ui.kind != Pop::Name)) {
        if (ui.removing()){
            if(ui.keyFocus && ui.keyboard)runCommand(ui.keyFocus);
        } else if (ui.editingIcon())
            runCommand(ui.keyFocus ? ui.keyFocus : 91);
        else if (ui.dialog())
            runCommand(ui.keyFocus == 90 ? 90 : 91);
        else if (ui.keyFocus > 0)
            runCommand(ui.keyFocus);
        else if (ui.idx >= 0)
            runCommand(10);
        return;
    }
    if (vk == VK_RIGHT && ui.keyFocus == 7) {
        expandTargets(true);
        return;
    }
    if (vk != VK_TAB && vk != VK_UP && vk != VK_DOWN && vk != VK_RIGHT && vk != VK_LEFT)
        return;
    auto order = ui.order();
    if (order.empty())
        return;
    auto it = find(order.begin(), order.end(), ui.keyFocus);
    int dir = vk == VK_UP || vk == VK_LEFT || (vk == VK_TAB && GetKeyState(VK_SHIFT) < 0) ? -1 : 1;
    int n = int(order.size()),
        j = it == order.end() ? (dir > 0 ? 0 : n - 1) : (int(it - order.begin()) + n + dir) % n;
    if (ui.childVisible()) {
        if (j < ui.first)
            ui.first = j;
        if (j >= ui.first + ui.visibleCount())
            ui.first = j - ui.visibleCount() + 1;
    }
    hoverCommand(order[j], true);
}
void chromeWheel(int d) {
    if(ui.removing()){
        removalAction(d>0?703:704);
        return;
    }
    if (ui.settings() && hub >= 30) {
        if(hub==32)hubAction(d>0?828:829);
        return;
    }
    if (ui.settings() && hub >= 11) {
        hubAction(d > 0 ? 238 : 239);
        return;
    }
    if (!ui.childVisible() || !d)
        return;
    int count = ui.visibleCount();
    ui.first = clamp(ui.first + (d > 0 ? -1 : 1), 0, int(ui.targets.size()) - count);
    ui.childHot = 0;
    ui.childFade.set(0);
    hoverCommand(ui.at(mouse));
}
void chromeDown(P p) {
    if (!ui.open.to) {
        if (ui.settings() && inside(settings(), p))
            openSettings();
        return;
    }
    int id = ui.at(p);
    if (!id) {
        closeChrome();
        return;
    }
    if (id < 0)
        return;
    hoverCommand(id);
    ui.pressed = id;
    scrub(p);
    ui.press.set(0);
    animate(ui.press, 1, .12f, 1);
    if (win && !finger)
        SetCapture(win);
}
void chromeUp(P p) {
    int action = ui.pressed;
    if (ui.settings() && action >= 400 && action < 400 + OptionCount) {
        scrub(p);
        tuning(true);
        action = 0;
    }
    ui.pressed = 0;
    if (win && GetCapture() == win)
        ReleaseCapture();
    if (action > 0 && ui.open.to && action == ui.at(p))
        runCommand(action);
}
