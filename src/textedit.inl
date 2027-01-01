// Locations are UTF-16 offsets, exactly as returned by DirectWrite and the IME.
size_t caretAt = wstring::npos, selectionAt = wstring::npos;
bool selectingText = false;
size_t insertion() const {
    return min(query.size(), caretAt);
}
pair<size_t, size_t> rangeText() const {
    auto a = insertion(), b = min(selectionAt, query.size());
    return {min(a, b), max(a, b)};
}
void positionText(size_t pos, bool extend = false) {
    // npos also marks an anchor at the end when extending over several keystrokes.
    caretAt = pos >= query.size() ? wstring::npos : pos;
    if (!extend)
        selectionAt = caretAt;
    resetBlink = true;
    wakeUntil = max(wakeUntil, t + .04);
}
size_t stepText(size_t pos, bool forward) const {
    if (forward && pos < query.size()) {
        ++pos;
        if (pos < query.size() && IS_LOW_SURROGATE(query[pos]) && IS_HIGH_SURROGATE(query[pos - 1]))
            ++pos;
    } else if (!forward && pos) {
        --pos;
        if (pos && IS_LOW_SURROGATE(query[pos]) && IS_HIGH_SURROGATE(query[pos - 1]))
            --pos;
    }
    return pos;
}
void insertText(wstring text, int eraseDir = 0) {
    auto [a, b] = rangeText();
    if (a == b && eraseDir < 0)
        a = stepText(a, false);
    if (a == b && eraseDir > 0)
        b = stepText(b, true);
    erase_if(text, [](wchar_t c) { return c < 32 || c == 127; });
    auto space = 80 - min<size_t>(80, query.size() - (b - a));
    if (text.size() > space) {
        text.resize(space);
        if (!text.empty() && IS_HIGH_SURROGATE(text.back()))
            text.pop_back();
    }
    if (text.empty() && !eraseDir)
        return;
    query.replace(a, b - a, text);
    positionText(a + text.size());
    search();
    if (!quick && query.empty())
        animate(focus, 1, .2f);
}
bool editSearch(UINT vk, bool ctrl, bool shift) {
    if (!searchEditing() || captured || !composition.empty())
        return false;
    auto [a, b] = rangeText();
    if (ctrl && vk == 'A') {
        selectionAt = 0;
        caretAt = wstring::npos;
        resetBlink = true;
        return true;
    }
    if (ctrl && (vk == 'X' || vk == 'C') && a != b) {
        if (test)
            return true;
        auto value = query.substr(a, b - a);
        auto bytes = (value.size() + 1) * sizeof(wchar_t);
        auto h = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (h) {
            if (auto p = GlobalLock(h)) {
                memcpy(p, value.c_str(), bytes);
                GlobalUnlock(h);
                if (OpenClipboard(win)) {
                    if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, h))
                        h = nullptr;
                    CloseClipboard();
                }
            }
            if (h)
                GlobalFree(h);
            else if (vk == 'X')
                insertText({}, -1);
        }
        return true;
    }
    if (vk == VK_DELETE) {
        insertText({}, 1);
        return true;
    }
    if (query.empty())
        return false;
    if (vk == VK_HOME || vk == VK_END) {
        positionText(vk == VK_HOME ? 0 : query.size(), shift);
        return true;
    }
    if (vk != VK_LEFT && vk != VK_RIGHT)
        return false;
    bool right = vk == VK_RIGHT;
    auto pos = stepText(insertion(), right);
    if (!shift && a != b)
        pos = right ? b : a;
    else if (ctrl)
        while (pos > 0 && pos < query.size() && !iswspace(query[pos - (right ? 0 : 1)]))
            pos = stepText(pos, right);
    positionText(pos, shift);
    return true;
}
void pickCaret(P pt, bool extend) {
    if (query.empty()) {
        positionText(0);
        return;
    }
    auto b = quick ? spotBox() : searchBox();
    auto line = searchLine(b.left + (quick ? 77 : 46), b.right - (quick ? 140 : 46), quick ? 24 : 17);
    DWRITE_HIT_TEST_METRICS hit{};
    BOOL trail = FALSE, within = FALSE;
    if (SUCCEEDED(line.layout->HitTestPoint(pt.x - line.origin, quick ? 24.f : 17.f, &trail, &within, &hit)))
        positionText(hit.textPosition + (trail ? hit.length : 0), extend);
}
