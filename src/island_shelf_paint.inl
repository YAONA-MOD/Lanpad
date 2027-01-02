void paintShelfChip(Renderer &r, const Shape &b, double at) {
    float pulse = clamp1(shelfArrival.value(at));
    float kick = 4 * pulse * (1 - pulse);
    const UINT blue = 0x83d3ff;
    auto icon = [&](float x, float a) {
        r.symbol(0xe8b7, x, 18.5f + kick * 2, 18, a, blue);
        if (kick > .001f)
            r.symbol(0xe8a5, x, 7 + kick * 6, 11, kick * a);
    };
    auto chip = shelfBadge(at);
    if (chip.open > .01f) {
        auto box = centered(chip.cx, 18.5f, chip.half * 2, chip.height);
        r.roundBox(box, chip.radius, 0, chip.open);
        r.roundBox(box, chip.radius, blue, chip.open * (hot == OpenShelf ? .55f : .24f), 1.f / r.unit);
        float a = smooth((chip.open - .66f) / .34f);
        if (a > .001f) {
            bool count = shelfOptions[ShelfOptions::CountBadge];
            icon(chip.cx - (count ? 11.f : 0.f), a);
            if (count)
                r.caption(to_wstring(shelfItems.size()), chip.cx + 12, 18.5f, 22, 14, a, 580);
        }
    }
    float alpha = smooth((soloShelf(at) - .5f) * 2) * (1 - smooth(b.open * 3)) * (1 - smooth(banner(at) * 2));
    if (alpha > .001f) {
        bool count = shelfOptions[ShelfOptions::CountBadge];
        icon(cx - (count ? 32 : 19), alpha);
        if (count)
            r.caption(to_wstring(shelfItems.size()), cx - 5, 18.5f, 29, 15, alpha, 560);
        r.line(cx + 18, 11, cx + 18, 26, 1, .23f * alpha);
        r.symbol(0xe721, cx + 35, 18.5f, 15, alpha * (hot == Search ? 1 : .72f));
    }
}
void paintShelf(Renderer &r, const Shape &b, double at) {
    float a = smooth((b.open - .62f) / .38f) * smooth(clamp1(shelfView.value(at)));
    if (a <= .001f)
        return;
    constexpr UINT blue = 0x85d2ff;
    float left = layout.left();
    r.symbol(0xe8b7, left + 16, 32, 19, a, blue);
    r.caption(L"中转站", left + 35, 32, 70, 16, a, 600, 0xffffff, -1);
    r.caption(to_wstring(shelfItems.size()) + L" 项", left + 95, 32, 56, 13, .7f * a, 460, 0xffffff, -1);
    auto nav = [&](Hit id, int index, wchar_t glyph, bool enabled) {
        auto rect = layout.nav(index);
        r.roundBox(rect, 16, 0xffffff, a * (enabled && hot == id ? .21f : .095f));
        r.symbol(glyph, Layout::midX(rect), 32, 13, a * (enabled ? .93f : .25f));
    };
    if (shelfPages() > 1) {
        r.caption(to_wstring(shelfPage + 1) + L" / " + to_wstring(shelfPages()), layout.nav(2).left - 12, 32,
                  62, 13, .78f * a, 480, 0xffffff, 1);
        nav(ShelfBack, 2, 0xe76b, shelfPage > 0);
        nav(ShelfNext, 1, 0xe76c, shelfPage + 1 < shelfPages());
    }
    nav(ShelfClose, 0, 0xe711, true);
    if (shelfItems.empty()) {
        r.roundBox(RectF(left, 56, layout.right(), 196), 16, 0xffffff, .065f * a);
        r.symbol(0xe896, cx, 101, 27, a, blue);
        r.caption(L"拖放本机文件到这里", cx, 142, 300, 16, a, 530);
        r.caption(L"只暂存路径，原文件留在原处", cx, 168, 300, 13, .6f * a);
        return;
    }
    float turn = smooth(clamp1(shelfTurn.value(at)));
    for (int i = 0; i < shelfColumns; ++i) {
        int index = shelfPage * shelfColumns + i;
        if (index >= int(shelfItems.size()))
            break;
        const auto &file = shelfItems[index];
        bool selected = shelfSelection.contains(file);
        auto cell = shelfBox(i);
        bool over = hot == ShelfItem0 + i;
        float pressAmount = pressed == ShelfItem0 + i ? clamp1(press.value(at)) : 0;
        float appear = turn * smooth((b.open - .62f - .035f * i) / (.38f - .035f * i));
        float rise = (1 - appear) * 8 + pressAmount * 1.5f;
        cell.top += rise;
        cell.bottom += rise;
        float alpha = a * (.38f + .62f * appear);
        r.roundBox(cell, 14, selected ? 0x268dff : 0xffffff, (selected ? .31f : over ? .155f : .083f) * alpha);
        r.roundBox(cell, 14, selected ? blue : 0xffffff,
                   (selected ? .9f
                    : over   ? .20f
                             : .09f) *
                       alpha,
                   selected ? 1.3f : 1.f / r.unit);
        float x = Layout::midX(cell), y = cell.top + 27;
        auto it = shelfTextures.find(file);
        if (it != shelfTextures.end() && it->second) {
            auto sz = it->second->GetSize();
            float k = (39.f - 3 * pressAmount + (over ? 1 : 0)) / max(sz.width, sz.height);
            r.dc->DrawBitmap(it->second.Get(), centered(x, y, sz.width * k, sz.height * k), alpha,
                             D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        } else {
            r.symbol(0xe8a5, x, y, 30, alpha, selected ? blue : 0xb5c6db);
        }
        auto name = fs::path(file).filename().wstring();
        r.caption(name, x, cell.bottom - 15, shelfCell - 10, 12, alpha * .95f, 470);
        if (selected) {
            r.circle(cell.right - 11, cell.top + 11, 8, alpha, 0, 0x60c1ff);
            r.symbol(0xe73e, cell.right - 11, cell.top + 11, 10, alpha, 0x04172e);
        }
    }
    int i = shelfIndex(hot);
    wstring info;
    if (shelfClearUntil > at)
        info = L"再次点击确认，仅清空暂存记录";
    else if (shelfHintUntil > at)
        info = shelfHint;
    else if (shelfProgress >= 0)
        info = L"正在打包 ZIP  ·  " + to_wstring(shelfProgress) + L"%";
    else if (i >= 0)
        info = fs::path(shelfItems[i]).filename().wstring();
    else if (!shelfSelection.empty())
        info = L"已选 " + to_wstring(shelfSelection.size()) + L" 项  ·  从选中项拖出";
    else
        info = L"单击多选，拖出发送，右键查看更多操作";
    r.caption(info, cx, 148, Layout::inner - 12, 12, a * .82f, 450, shelfClearUntil > at ? 0xffaca8 : 0xd6e0ef);
    for (int k = 0; k < 4; ++k) {
        auto rect = shelfBox(k, true);
        Hit id = Hit(ShelfAll + k);
        bool hoverAction = hot == id;
        auto label = array{shelfSelection.size() == shelfItems.size() ? L"取消全选" : L"全选", L"复制",
                           L"打包 ZIP", shelfClearUntil > at ? L"确认清空" : L"清空"}[k];
        bool confirm = id == ShelfClear && shelfClearUntil > at;
        UINT tint = confirm ? 0xe54249 : id == ShelfCopy ? 0x1b7cdd : 0xffffff;
        r.roundBox(rect, 16, tint, a * ((confirm || id == ShelfCopy) ? .88f : hoverAction ? .18f : .095f));
        if (hoverAction)
            r.roundBox(rect, 16, 0xffffff, a * .1f);
        r.caption(label, Layout::midX(rect), 180 + (pressed == id ? press.value(at) : 0), shelfCell - 6, 13, a,
                  530, id == ShelfClear && !confirm ? 0xffafa8 : 0xffffff);
    }
}
