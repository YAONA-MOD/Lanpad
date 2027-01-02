Grid deskGrid() const {
    auto &d = *desk.canvas;
    int rows = clamp(opt[Rows], 3, 6), cols = columns;
    float pitch = min(238.f, (d.W - 250) / cols);
    float dy = min(196.f, (d.H - 310) / rows);
    float size = min({(70.f + deskOpt.size * 14.f) * opt[TileScale] / 100.f, dy - 47, pitch * .68f});
    return {cols, rows, pitch, dy, d.H * .5f - 5, size, d.W, d.H - 133};
}
int deskPages() const {
    auto n = deskGrid().capacity();
    return max(1, (int(desk.items.size()) + n - 1) / n);
}
Box deskHeading() const {
    return centered(desk.canvas->W / 2, 91, 350, 54);
}
Box deskSettingsButton() const {
    auto g = deskGrid();
    return centered(desk.canvas->W / 2 + (g.cols - 1) * g.pitch * .5f, 91, 54, 54);
}
int deskHit(P pt) const {
    if (desk.clean)
        return -1;
    auto g = deskGrid();
    int first = desk.page * g.capacity();
    for (int i = first; i < min(first + g.capacity(), int(desk.items.size())); ++i) {
        auto q = g.pos(desk.canvas->W / 2, i);
        if (inside(centered(q.x, q.y, min(g.size + 59, g.pitch - 8), min(g.dy - 4, g.size + 48)), pt))
            return i;
    }
    return -1;
}
wstring deskLabel(const wstring &key) const {
    if (key == desktopFilesKey)
        return L"桌面文件";
    if (deskFile(key))
        return PathFindFileNameW(key.c_str());
    if (auto it = desk.layout.groups.find(key); it != desk.layout.groups.end())
        return it->second.name;
    return cat.apps.contains(key) ? displayName(key) : L"";
}
void paintDesktop() {
    auto &d = *desk.canvas;
    ++desk.frames;
    ++d.drawStamp;
    d.mipBudget = 8;
    d.iconStyle = iconMode;
    d.radiusPC = opt[Roundness];
    float center = d.W * .5f;
    d.begin();
    if (desk.clean) {
        d.end(1);
        return;
    }
    auto g = deskGrid();
    auto plate = [&](Box b, float radius) {
        d.roundBox(b, radius, 0x071428, .40f);
        d.roundBox(b, radius, 0xffffff, .23f, 1.1f);
    };
    if (!desk.folder.empty() || deskOpt.search) {
        auto b = deskHeading();
        plate(b, 27);
        bool root = desk.folder.empty();
        d.symbol(root ? 0xe721 : 0xe72b, b.left + 30, 91, 19, .94f);
        d.caption(root ? L"搜索应用与文件" : deskLabel(desk.folder), center, 91, 244, 18, 1, 540);
    }
    auto gear = deskSettingsButton();
    plate(gear, 27);
    d.symbol(0xe713, gear.left + 27, 91, 21, .95f);
    if (desk.items.empty()) {
        d.caption(desk.folder == desktopFilesKey ? L"桌面文件夹为空" : L"暂无应用 · 点右上角打开桌面设置",
                  center, d.H * .5f, 520, 22, .87f);
    }
    int first = desk.page * g.capacity();
    for (int i = first; i < min(first + g.capacity(), int(desk.items.size())); ++i) {
        const auto &k = desk.items[i];
        auto q = g.pos(center, i);
        float x = q.x, y = q.y - 15, s = g.size;
        bool chosen = desk.selected.contains(k);
        if (i == desk.hot || chosen) {
            auto b = centered(x, q.y, min(g.pitch - 8, s + 59), min(g.dy - 4, s + 48));
            d.roundBox(b, 21, chosen ? 0x287cf2 : 0xffffff, chosen ? .39f : .13f);
            d.roundBox(b, 21, 0xffffff, chosen ? .54f : .22f, 1.2f);
        }
        if (k == desktopFilesKey || deskFile(k)) {
            auto b = centered(x, y, s, s);
            bool folderIcon = k == desktopFilesKey || k.front() == 29;
            d.gradient(b, s * .24f, folderIcon ? 0x62caff : 0x9bb7df, folderIcon ? 0x2560f3 : 0x384e81, 1, 1,
                       true);
            d.roundBox(b, s * .24f, 0xffffff, .38f, 1);
            auto ext = lower(PathFindExtensionW(k.c_str()));
            wchar_t glyph = folderIcon                                                               ? 0xe8b7
                            : ext == L".lnk" || ext == L".url"                                       ? 0xe8a7
                            : ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".webp" ? 0xeb9f
                            : ext == L".mp4" || ext == L".mov"                                       ? 0xe714
                            : ext == L".mp3" || ext == L".wav"                                       ? 0xe8d6
                                                                                                     : 0xe8a5;
            d.symbol(glyph, x, y, int(s * .53f));
        } else if (auto it = desk.layout.groups.find(k); it != desk.layout.groups.end()) {
            auto b = centered(x, y, s, s);
            d.dc->DrawBitmap(d.folderGlass.Get(), b);
            int j = 0;
            for (auto &a : it->second.items)
                if (desktopVisibleKey(a)) {
                    d.icon(cat.apps.at(a), x + (j % 2 - .5f) * s * .405f, y + (j / 2 - .5f) * s * .405f,
                           s * .36f, 1);
                    if (++j == 4)
                        break;
                }
        } else if (cat.apps.contains(k))
            d.icon(cat.apps.at(k), x, y, s, 1);
        if (!opt[Names] && !deskFile(k) && k != desktopFilesKey)
            continue;
        float labelY = y + s * .5f + 19;
        auto name = deskLabel(k);
        d.caption(name, x, labelY + 1, g.pitch - 22, 17, .66f, 510, 0x000819);
        d.caption(name, x, labelY, g.pitch - 22, 17, 1, 510);
    }
    int pagesCount = deskPages();
    if (deskOpt.dots && pagesCount > 1) {
        if (pagesCount > 12) {
            plate(centered(center, g.dots, 156, 36), 18);
            d.caption(to_wstring(desk.page + 1) + L" / " + to_wstring(pagesCount), center, g.dots, 144, 16, 1,
                      560);
        } else {
            plate(centered(center, g.dots, 22.f * pagesCount + 26, 36), 18);
            for (int i = 0; i < pagesCount; ++i)
                d.circle(center + (i - (pagesCount - 1) * .5f) * 22, g.dots, 4.6f, i == desk.page ? 1.f : .38f);
        }
    }
    if (desk.dragging) {
        auto p = desk.start, q = desk.cursor;
        if (desk.originKey.empty()) {
            auto b = RectF(min(p.x, q.x), min(p.y, q.y), max(p.x, q.x), max(p.y, q.y));
            d.roundBox(b, 4, 0x4199ff, .19f);
            d.roundBox(b, 4, 0x9ed7ff, .9f, 1.4f);
        } else {
            plate(centered(q.x, q.y, 164, 42), 21);
            d.caption(L"移动 " + to_wstring(desk.selected.size()) + L" 个图标", q.x, q.y, 145, 16, 1, 540);
        }
    }
    d.end(1);
}
