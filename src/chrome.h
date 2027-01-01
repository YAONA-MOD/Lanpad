#pragma once
// 与启动台共用同一个窗口。弹层状态独立于网格、文件夹以及输入法编辑状态。
enum class Pop { None, Settings, Items, Blank, Tray, Name, Confirm, Editor, Remove };
struct Command {
    int id;
    wstring label;
    wchar_t glyph = 0;
    int section = 0;
    wstring hint;
    Command(int i, wstring s, wchar_t glyph = 0, int section = 0, wstring hint = L"")
        : id(i), label(s), glyph(glyph), section(section), hint(hint) {}
};
struct Chrome {
    Pop kind = Pop::None;
    Box frame = {}, sub = {};
    P anchor{}, offset = {};
    int idx = -1, hover = 0, pressed = 0, keyFocus = 0, first = 0, childHot = 0;

    bool leftSide = false, keyboard = false, selectAll = false, trayOnly = false;
    wstring key, name;
    Keys targets;
    vector<Command> rows;
    vector<pair<int, Box>> zones;
    Motion open, child, bar, barFade, childBar, childFade, press;
    array<Motion, 5> selection;
    double entered = 0;
    bool active() const { return kind != Pop::None; }
    bool lowResolution = false;
    bool editingIcon() const { return kind == Pop::Editor; }
    bool removing() const {return kind == Pop::Remove;}
    bool dialog() const { return kind == Pop::Name || kind == Pop::Confirm || editingIcon() || removing(); }
    bool settings() const { return kind == Pop::Settings; }
    bool childVisible() const { return child.to > 0; }
    static constexpr float rowH = 39, gap = 11, header = 68;
    static constexpr int limit = 10;
    float top(int index) const { return header + index * rowH + rows.at(index).section * gap; }
    float subHeight() const { return 20 + min(limit, int(targets.size())) * rowH; }
    int visibleCount() const { return min(limit, int(targets.size())); }
    float topChild(int id) const { return 10 + (id - 100 - first) * rowH; }
    static Box place(P pt, float w, float h, float W, float H) {
        float x = pt.x + 6, y = pt.y + 7;
        if (x + w > W - 18)
            x = pt.x - w - 6;
        if (y + h > H - 18)
            y = pt.y - h - 7;
        x = clamp(x, 18.f, W - w - 18);
        y = clamp(y, 18.f, H - h - 18);
        return RectF(x, y, x + w, y + h);
    }
    static Box local(Box b, float x, float y, float w, float h) {
        return RectF(b.left + x, b.top + y, b.left + x + w, b.top + y + h);
    }
    static float midX(Box b) { return (b.left + b.right) * .5f; }
    static float midY(Box b) { return (b.top + b.bottom) * .5f; }
    static float w(Box b) { return b.right - b.left; }
    static float h(Box b) { return b.bottom - b.top; }
    static Box scale(Box b, P pivot, float by) {
        return RectF(lerp(pivot.x, b.left, by), lerp(pivot.y, b.top, by), lerp(pivot.x, b.right, by),
                     lerp(pivot.y, b.bottom, by));
    }
    // 每个弹层围绕触发位置衔接，键盘 / 鼠标共用以下控件几何。
    Box bounds(int id) const {
        if (settings() || removing()) {
            for (auto &[zoneId, b] : zones)
                if (zoneId == id)
                    return b;
            return {};
        }
        if (id >= 100)
            return local(sub, 9, topChild(id), w(sub) - 18, rowH);
        if (editingIcon()) {
            if (id == 88)
                return local(frame, 338, 17, 82, 40);
            if (id >= 80 && id <= 87)
                return local(frame, id % 2 ? 362 : 242, 249 + (id - 80) / 2 * 40, 42, 34);
            if (id >= 20 && id < 26)
                return local(frame, 184 + (id - 20) * 38, 415, 34, 34);
            if (id == 89 && lowResolution)
                return local(frame, 26, 456, 380, 38);
            if (id == 90 || id == 91)
                return local(frame, id == 90 ? 29 : 221, 505, 182, 42);
        } else if (dialog()) {
            if (id == 90)
                return local(frame, 25, 148, 153, 39);
            if (id == 91)
                return local(frame, 190, 148, 153, 39);
            if (id == 92)
                return local(frame, 25, 80, 318, 46);
        } else
            for (int i = 0; i < int(rows.size()); i++)
                if (rows[i].id == id)
                    return local(frame, 9, top(i), w(frame) - 18, rowH);
        return {};
    }
    vector<int> order() const {
        vector<int> ids;
        if (settings() || removing()) {
            for (auto &[zoneId, b] : zones)
                if (zoneId != 471)
                    ids.push_back(zoneId);
            return ids;
        }
        if (editingIcon()) {
            ids = {88, 80, 81, 82, 83, 84, 85, 86, 87, 20, 21, 22, 23, 24, 25};
            if (lowResolution)
                ids.push_back(89);
            ids.push_back(90);
            ids.push_back(91);
            return ids;
        }
        if (dialog())
            return {91, 90};
        if (childVisible()) {
            for (int j = 0; j < int(targets.size()); j++)
                ids.push_back(j + 100);
        } else
            for (auto &row : rows)
                ids.push_back(row.id);
        return ids;
    }
    int at(P p) const {
        if (childVisible() && inside(sub, p)) {
            for (int i = first; i < first + visibleCount(); i++)
                if (inside(bounds(i + 100), p))
                    return 100 + i;
            return -1;
        }
        if (!inside(frame, p)) {
            if (childVisible() && p.y >= sub.top && p.y <= sub.bottom && p.x >= min(sub.right, frame.right) &&
                p.x <= max(sub.left, frame.left))
                return -1;
            return 0;
        }
        if (kind == Pop::Name && inside(bounds(92), p))
            return 92;
        if (childVisible()) {
            for (auto &cmd : rows)
                if (inside(bounds(cmd.id), p))
                    return cmd.id;
        } else
            for (auto i : order())
                if (inside(bounds(i), p))
                    return i;
        return -1;
    }
};
