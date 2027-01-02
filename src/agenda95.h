#pragma once
#include <chrono>
#include <ctime>
namespace notch {
constexpr UINT SearchRequest = WM_APP + 196;
constexpr UINT TaskRequest = WM_APP + 197;
enum class Task { None, Download, Files, Focus, Meeting };
// The original desktop-island switch stays in center.tsv. These options
// control only what can surface on the island, never the underlying work.
struct Options {
    enum Kind {
        Media,
        FileJobs,
        Focus,
        Meetings,
        Levels,
        System,
        ShowTitle,
        WeChat,
        Notifications,
        Bluetooth,
        Count
    };
    array<bool, Count> on{true, true, true, true, true, true, false, false, false, false};
    bool operator[](Kind kind) const { return on[kind]; }
    void load(const wstring &value) {
        // Older preferences have no messaging opt-in. Append new flags only.
        constexpr size_t legacyCount = 7;
        static_assert(WeChat == legacyCount);
        if ((value.size() > Count || value.size() < legacyCount) ||
            value.find_first_not_of(L"01") != value.npos)
            return;
        *this = {};
        for (size_t i = 0; i < value.size(); ++i)
            on[i] = value[i] == L'1';
    }
};
// Calendar days use civil dates. Local time is only applied when scheduling a reminder.
using Date = std::chrono::sys_days;
inline Date localDay(time_t stamp = time(nullptr)) {
    tm t{};
    localtime_s(&t, &stamp);
    return Date{chrono::year(t.tm_year + 1900) / unsigned(t.tm_mon + 1) / unsigned(t.tm_mday)};
}
inline wstring dayText(Date d) {
    chrono::year_month_day y(d);
    return to_wstring(unsigned(y.month())) + L"月" + to_wstring(unsigned(y.day())) + L"日";
}
inline wstring hm(int minutes) {
    if (minutes < 0)
        return {};
    wchar_t s[8];
    swprintf_s(s, L"%02d:%02d", minutes / 60, minutes % 60);
    return s;
}
inline int timeInput(wstring s) {
    if (s.empty())
        return -1;
    if ((s.size() != 4 && s.size() != 5) || s[s.size() - 3] != L':' || count(s.begin(), s.end(), L':') != 1 ||
        s.find_first_not_of(L"0123456789:") != wstring::npos)
        return -2;
    int h = _wtoi(s.c_str()), m = _wtoi(s.c_str() + s.size() - 2);
    return h < 24 && m < 60 ? h * 60 + m : -2;
}
struct Item {
    Date day{};
    int minute = -1;
    wstring title;
    bool done = false;
    int reminded = 0;
    time_t when() const {
        chrono::year_month_day y(day);
        tm v{};
        v.tm_year = int(y.year()) - 1900;
        v.tm_mon = int(unsigned(y.month())) - 1;
        v.tm_mday = int(unsigned(y.day()));
        v.tm_hour = minute / 60;
        v.tm_min = minute % 60;
        v.tm_isdst = -1;
        return mktime(&v);
    }
};
struct Agenda {
    vector<Item> items;
    Date today = localDay(), selected = today;
    int scroll = 0;
    fs::path path;
    static constexpr int limit = 2000;
    Date monday() const { return selected - chrono::days(chrono::weekday(selected).iso_encoding() - 1); }
    void select(Date day) {
        selected = day;
        scroll = 0;
    }
    void order() {
        stable_sort(items.begin(), items.end(), [](auto &a, auto &b) {
            if (a.day != b.day)
                return a.day < b.day;
            return (a.minute < 0 ? 1440 : a.minute) < (b.minute < 0 ? 1440 : b.minute);
        });
    }
    void load(const fs::path &file) {
        path = file;
        items.clear();
        scroll = 0;
        error_code ec;
        if (!fs::exists(path, ec) || fs::file_size(path, ec) > 2 * 1024 * 1024)
            return;
        for (auto &line : lines(path)) {
            auto cols = split(line, L'\t');
            if (cols.size() != 4 || cols[3].empty() || cols[3].size() > 90)
                continue;
            int d = _wtoi(cols[0].c_str()), m = _wtoi(cols[1].c_str());
            if (d < 0 || d > 100000 || m < -1 || m >= 1440)
                continue;
            items.push_back({Date(chrono::days(d)), m, cols[3], cols[2] == L"1"});
            if (items.size() >= limit)
                break;
        }
        order();
    }
    bool store(int id, Item item, bool erase = false) {
        if (path.empty() || id < -1 || id >= int(items.size()) ||
            (id < 0 && (erase || items.size() >= limit)))
            return false;
        if (!erase &&
            (item.title.empty() || item.title.size() > 90 ||
             item.title.find_first_of(L"\t\r\n") != wstring::npos || item.minute < -1 || item.minute >= 1440))
            return false;
        auto backup = items;
        if (erase)
            items.erase(items.begin() + id);
        else if (id < 0)
            items.push_back(item);
        else
            items[id] = item;
        order();
        wstring s;
        for (auto &i : items)
            s += to_wstring(i.day.time_since_epoch().count()) + L"\t" + to_wstring(i.minute) + L"\t" +
                 (i.done ? L"1\t" : L"0\t") + i.title + L"\n";
        if (!atomicWrite(path, s)) {
            items = move(backup);
            return false;
        }
        scroll = min(scroll, max(0, countDay() - 3));
        return true;
    }
    // order() keeps days contiguous. The renderer and hit tests can look
    // up a day without scanning the entire calendar on every frame.
    int first(Date day) const {
        return int(lower_bound(items.begin(), items.end(), day,
                               [](const Item &i, Date d) { return i.day < d; }) - items.begin());
    }
    int countDay() const { return first(selected + chrono::days(1)) - first(selected); }
    bool hasOpenItem(Date day) const {
        for (int j = first(day); j < int(items.size()) && items[j].day == day; ++j)
            if (!items[j].done)
                return true;
        return false;
    }
    int at(int row) const {
        int n = first(selected) + scroll + row;
        return n >= 0 && n < int(items.size()) && items[n].day == selected ? n : -1;
    }
    int next(time_t stamp) const {
        for (int j = first(today); j < int(items.size()); ++j) {
            auto &i = items[j];
            if (i.day < today || i.done || i.minute < 0)
                continue;
            if (i.day > today + chrono::days(1))
                break;
            auto delta = i.when() - stamp;
            if (delta >= -59 && delta <= 900)
                return j;
        }
        return -1;
    }
    struct Form {
        Item item;
        bool existing;
        bool dark = false;
    };
    static void styleEditor(HWND h, Form &f) {
        HIGHCONTRASTW hc{sizeof(hc)};
        if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) ||
            (hc.dwFlags & HCF_HIGHCONTRASTON))
            return;
        f.dark = true;
        BOOL dark = TRUE;
        COLORREF bg = RGB(24, 31, 46);
        DwmSetWindowAttribute(h, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(h, 35, &bg, sizeof(bg));
        for (int id : {9613, IDCANCEL, IDOK})
            SendDlgItemMessageW(h, id, BM_SETSTYLE, BS_OWNERDRAW, TRUE);
        SendMessageW(h, DM_SETDEFID, IDOK, 0);
    }
    static void paintButton(DRAWITEMSTRUCT &btn) {
        auto dc = btn.hDC;
        int saved = SaveDC(dc);
        bool action = btn.CtlID == IDOK, pressed = btn.itemState & ODS_SELECTED;
        RECT area = btn.rcItem;
        int radius = (area.bottom - area.top) * 2 / 3;
        COLORREF fill = action ? (pressed ? RGB(112, 182, 229) : RGB(169, 220, 255))
                               : (pressed ? RGB(77, 89, 111) : RGB(47, 57, 76));
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc, fill);
        SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, (btn.itemState & ODS_FOCUS) ? RGB(236, 245, 255) : fill);
        RoundRect(dc, area.left, area.top, area.right, area.bottom, radius, radius);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, action              ? RGB(12, 38, 58)
                         : btn.CtlID == 9613 ? RGB(255, 165, 161)
                                             : RGB(230, 237, 252));
        wchar_t text[16]{};
        GetWindowTextW(btn.hwndItem, text, 16);
        SelectObject(dc, (HFONT)SendMessageW(btn.hwndItem, WM_GETFONT, 0, 0));
        DrawTextW(dc, text, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RestoreDC(dc, saved);
    }
    static INT_PTR CALLBACK editor(HWND h, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_INITDIALOG) {
            auto f = (Form *)l;
            SetWindowLongPtrW(h, DWLP_USER, l);
            styleEditor(h, *f);
            SetWindowTextW(h,
                           (dayText(f->item.day) + (f->existing ? L" · 编辑事项" : L" · 添加事项")).c_str());
            SendDlgItemMessageW(h, 9611, EM_SETLIMITTEXT, 90, 0);
            SendDlgItemMessageW(h, 9612, EM_SETLIMITTEXT, 5, 0);
            SetDlgItemTextW(h, 9611, f->item.title.c_str());
            SetDlgItemTextW(h, 9612, hm(f->item.minute).c_str());
            if (!f->existing)
                ShowWindow(GetDlgItem(h, 9613), SW_HIDE);
            return TRUE;
        }
        auto f = reinterpret_cast<Form *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!f)
            return FALSE;
        if (f->dark) {
            if (msg == WM_DRAWITEM && l) {
                paintButton(*reinterpret_cast<DRAWITEMSTRUCT *>(l));
                return TRUE;
            }
            if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT) {
                auto dc = reinterpret_cast<HDC>(w);
                bool edit = msg == WM_CTLCOLOREDIT;
                COLORREF bg = edit ? RGB(43, 54, 74) : RGB(24, 31, 46);
                SetTextColor(dc, edit ? RGB(254, 254, 255) : RGB(202, 218, 242));
                SetDCBrushColor(dc, bg);
                SetBkColor(dc, bg);
                return INT_PTR(GetStockObject(DC_BRUSH));
            }
        }
        if (msg != WM_COMMAND)
            return FALSE;
        switch (LOWORD(w)) {
        case IDCANCEL:
            EndDialog(h, IDCANCEL);
            return TRUE;
        case 9613:
            if (f->existing && MessageBoxW(h, L"删除这条本地事项？", L"岚",
                                           MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES)
                EndDialog(h, 9613);
            return TRUE;
        case IDOK: {
            wchar_t text[92]{}, when[8]{};
            GetDlgItemTextW(h, 9611, text, 92);
            GetDlgItemTextW(h, 9612, when, 8);
            wstring title(text);
            int minute = timeInput(when);
            if (title.find_first_not_of(L" \t") == wstring::npos || minute == -2) {
                SetDlgItemTextW(h, 9614, L"请填写标题。时间可留空，或输入 14:30 这样的时间。");
                return TRUE;
            }
            replace(title.begin(), title.end(), L'\t', L' ');
            if (f->item.minute != minute)
                f->item.reminded = 0;
            f->item.title = title;
            f->item.minute = minute;
            EndDialog(h, IDOK);
            return TRUE;
        }
        }
        return FALSE;
    }
};
struct Status {
    wchar_t icon = 0;
    wstring title, value;
    float level = -1;
    UINT tint = 0x8fd5ff;
    wstring detail;
    bool operator==(const Status &) const = default;
};
} // namespace notch
