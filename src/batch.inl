// Select stable keys. A rescan or page change may invalidate numeric indices.
wstring markAnchor;
bool boxing = false;
set<wstring> beforeBox;
void clearBatch() {
    marks.clear();
    markAnchor.clear();
}
void selectTile(int i, bool range, bool additive) {
    auto &v = list(inFolder());
    if (i < 0 || i >= int(v.size()) || !cat.apps.contains(v[i]))
        return;
    auto anchorIt = find(v.begin(), v.end(), markAnchor);
    if (range && anchorIt != v.end()) {
        int j = int(anchorIt - v.begin());
        if (!additive)
            marks.clear();
        for (int n = min(i, j); n <= max(i, j); ++n)
            if (cat.apps.contains(v[n]))
                marks.insert(v[n]);
    } else {
        markAnchor = v[i];
        if (!marks.erase(v[i]))
            marks.insert(v[i]);
    }
}
void selectAllTiles() {
    for (auto &k : list(inFolder()))
        if (cat.apps.contains(k))
            marks.insert(k);
}
Box selectionRect() const {
    return RectF(min(mouse.x, anchor.x), min(mouse.y, anchor.y), max(mouse.x, anchor.x),
                 max(mouse.y, anchor.y));
}
void boxTiles() {
    bool sub = inFolder();
    auto g = grid(sub);
    auto &v = list(sub);
    auto b = selectionRect();
    marks = beforeBox;
    int base = current(sub) * g.capacity();
    for (int i = base; i < min(int(v.size()), base + g.capacity()); ++i) {
        auto q = g.pos(cx(), i);
        auto a = centered(q.x, q.y - 11, g.size, g.size);
        if (cat.apps.contains(v[i]) && a.left <= b.right && a.right >= b.left && a.top <= b.bottom &&
            a.bottom >= b.top)
            marks.insert(v[i]);
    }
}
bool concealMany(const set<wstring> &keys) {
    Layout delta;
    for (auto &k : keys)
        if (cat.apps.contains(k) && !broken.contains(k) && hidden.insert(k).second)
            delta.concealed.push_back(k);
    if (delta.concealed.empty()) {
        notice(L"没有需要隐藏的应用");
        return false;
    }
    if (!saveShared()) {
        for (auto &k : delta.concealed)
            hidden.erase(k);
        return false;
    }
    auto count = delta.concealed.size();
    if (history.size() >= 20)
        history.erase(history.begin());
    history.push_back(move(delta));
    clearBatch();
    arrange(false);
    applyFilters();
    refreshVisible();
    if (inFolder() && list(true).empty())
        closeFolder();
    notice(L"已隐藏 " + to_wstring(count) + L" 个应用   ·   Ctrl + Z 撤销");
    return true;
}
void groupBatch() {
    Keys ordered;
    for (auto &k : list(false))
        if (marks.contains(k) && cat.apps.contains(k))
            ordered.push_back(k);
    if (!inFolder() && ordered.size() > 1)
        collect(move(ordered), L"新建文件夹");
}
bool batchBar(P *click = nullptr) {
    if (marks.empty() || searching() || ui.active() || quick)
        return false;
    const float x = cx(), y = inFolder() ? r.H - 53 : 96;
    auto b = centered(x, y, 526, 52);
    if (click && !inside(b, *click))
        return false;
    if (!click) {
        r.gradient(b, 26, 0x233858, 0x101d34, 1, 1, true);
        r.roundBox(b, 26, 0xffffff, .24f, 1);
        r.caption(L"已选 " + to_wstring(marks.size()) + L" 项", x - 191, y, 127, 16, 1, 570);
        r.line(x - 124, y - 10, x - 124, y + 10, 1, .22f);
    }
    const wchar_t *labels[]{L"全选", L"新建文件夹", L"隐藏", L"取消"};
    for (int i = 0; i < 4; ++i) {
        float px = x - 76 + 95 * i;
        bool enabled = i != 1 || (!inFolder() && marks.size() > 1);
        auto item = centered(px, y, 92, 38);
        if (!click) {
            bool hot = enabled && inside(item, mouse);
            if (i == 2 || hot)
                r.roundBox(item, 19, i == 2 ? 0x2685ff : 0xffffff, i == 2 ? (hot ? 1.f : .85f) : .14f);
            r.caption(labels[i], px, y, 89, 15, enabled ? 1.f : .4f, 540);
        } else if (enabled && inside(item, *click)) {
            if (i == 0)
                selectAllTiles();
            if (i == 1)
                groupBatch();
            if (i == 2)
                concealMany(marks);
            if (i == 3)
                arrange(false);
            return true;
        }
    }
    return true;
}
