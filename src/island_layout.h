#pragma once

namespace notch {
// Logical desktop units. Use one inset for all four edges. The inner
// curves are concentric with the surrounding capsule.
struct Layout {
    static constexpr float width = 382, inset = 16, corner = 32;
    static constexpr float inner = width - 2 * inset, half = inner / 2;
    static constexpr float bandRadius = corner - inset, bandHeight = bandRadius * 2;
    static constexpr float gap = 8, extra = gap + bandHeight;
    static constexpr float art = 48, smallArt = 25, smallInset = 6;
    static constexpr float compactHeight = smallArt + 2 * smallInset, pairedWidth = 82, wordsWidth = 266;
    static constexpr float headerY = inset + art / 2, navY = inset + bandRadius;
    static constexpr float progressY = inset + art + 10, timeY = progressY + 16;
    static constexpr float transportY = timeY + 32, controlSide = 44;
    // The glyphs occupy a 28-unit band. Their invisible 44-unit mouse
    // targets may extend into the free margin, never the neighboring island.
    static constexpr float iconSide = 28;
    static constexpr float playerHeight = transportY + iconSide / 2 + inset, timelineSpace = 30;
    static constexpr float lyricY = headerY;
    static_assert(playerHeight <= 160 && bandRadius == 16);
    static constexpr float dayTop = inset + bandHeight + 4, dayHeight = 48;
    static constexpr float listTop = dayTop + dayHeight + 6, dayRow = 32;
    static constexpr float tasksTop = inset + bandHeight + gap, taskRow = 40, tallTask = 60;
    static constexpr float activityHeight = compactHeight, alertHeight = compactHeight;
    static constexpr float meterWidth = 208, activityWidth = 172;
    static constexpr float searchHeight = 44;
    // The diagonal resize mark sits halfway between the two corner arcs.
    static constexpr float gripMid = corner - (corner + bandRadius) * .5f * .70710678f;

    float center;
    float left() const { return center - half; }
    float right() const { return center + half; }
    static constexpr float agendaHeight(int n) {
        return listTop + (n ? min(n, 3) * dayRow : 60.f) + inset;
    }
    static constexpr float taskHeight(int n) {
        return tasksTop + max(n, 1) * ((n <= 2 ? tallTask : taskRow) + gap) - gap + inset;
    }
    static float rowY(Box box) { return (box.top + box.bottom) / 2; }
    static float midX(Box box) { return (box.left + box.right) / 2; }
    static bool contains(Box box, P p, float radius = 0) {
        if (p.x < box.left || p.x >= box.right || p.y < box.top || p.y >= box.bottom)
            return false;
        if (!radius)
            return true;
        float x = max({box.left + radius - p.x, p.x - box.right + radius, 0.f});
        float y = max({box.top + radius - p.y, p.y - box.bottom + radius, 0.f});
        return x * x + y * y <= radius * radius;
    }
    // Trailing buttons are laid out right-to-left; the two week arrows follow the date.
    Box nav(int index, float y = navY) const {
        return centered(right() - bandRadius - index * (bandHeight + gap), y, bandHeight, bandHeight);
    }
    Box week(int i) const { return centered(left() + 114 + i * 36, navY, 32, 32); }
    Box today() const { return RectF(left(), inset, left() + 96, inset + bandHeight); }
    Box taskHeader() const { return RectF(left(), inset, nav(2).left - gap, inset + bandHeight); }
    Box day(int i) const {
        return RectF(left() + inner * i / 7, dayTop, left() + inner * (i + 1) / 7, dayTop + dayHeight);
    }
    Box agendaRow(int i) const {
        return RectF(left(), listTop + i * dayRow, right(), listTop + (i + 1) * dayRow);
    }
    Box emptyDay() const { return RectF(left(), listTop, right(), listTop + 60); }
    Box job(int i, float height) const {
        float top = tasksTop + i * (height + gap);
        return RectF(left(), top, right(), top + height);
    }
    static Box bottomBand(float x1, float x2, float bottom) {
        return RectF(x1, bottom - inset - bandHeight, x2, bottom - inset);
    }
    Box footer(float height) const {
        return RectF(left(), height - bandHeight, right(), height);
    }
    Box control(int i) const {
        float x = center + i * (half - iconSide / 2) / 2;
        return centered(x, transportY, controlSide, controlSide);
    }
    Box transport() const {
        return centered(center, transportY, inner, iconSide);
    }
    Box progress() const {
        return centered(center, progressY + 2, inner, 24);
    }
    Box seekPreview(float x, double seconds) const {
        // Fit below the scrubber between the timestamps. Above the track a
        // bubble can hide a long artist name or the lower edge of the cover.
        float w = seconds >= 36000 ? 76.f : seconds >= 3600 ? 66.f : 58.f;
        float safe = 70 + gap + w * .5f;
        return centered(clamp(x, left() + safe, right() - safe), timeY, w, 18);
    }
    Box cover() const { return RectF(left(), inset, left() + art, inset + art); }
    static Box search(Box box) {
        return RectF(box.left + inset, box.top + inset, box.right - inset, box.top + inset + searchHeight);
    }
};
} // namespace notch
