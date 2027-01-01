#pragma once

// Test-only overlay. Labels come from the rendered layout's actual bounds.
inline void saveInsetGuide(Renderer &r, const fs::path &file, Box outline, Box content, P offset = {}) {
    constexpr UINT ink = 0x90f3df;
    r.dc->SetTarget(r.screen.Get());
    r.dc->BeginDraw();
    r.dc->SetTransform(Mat::Translation(-offset.x, -offset.y) * Mat::Scale(r.unit, r.unit));
    r.roundBox(content, notch::Layout::bandRadius, ink, .88f, .7f);
    auto dimension = [&](float a, float z, float center, bool vertical) {
        float middle = (a + z) * .5f;
        if (vertical)
            r.line(center, a, center, z, .85f, .9f, ink);
        else
            r.line(a, center, z, center, .85f, .9f, ink);
        r.caption(to_wstring(lround(z - a)), vertical ? center + 13 : middle, vertical ? middle : center + 10,
                  20, 10, 1, 580, ink);
    };
    dimension(outline.top, content.top, notch::Layout::midX(outline), true);
    dimension(content.bottom, outline.bottom, notch::Layout::midX(outline), true);
    dimension(outline.left, content.left, notch::Layout::rowY(outline), false);
    dimension(content.right, outline.right, notch::Layout::rowY(outline), false);
    r.end(1);
    r.png(file);
}
