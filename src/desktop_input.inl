void deskBack() {
    desk.clean = false;
    if (!desk.folder.empty()) {
        desk.folder.clear();
        desk.page = desk.parentPage;
    }
    deskView(true);
}
void deskOpen(wstring k) {
    if (k == desktopFilesKey || desk.layout.groups.contains(k)) {
        desk.parentPage = desk.page;
        desk.page = 0;
        desk.folder = k;
        deskView(true);
    } else if (deskFile(k)) {
        if (!test && find(desk.files.begin(), desk.files.end(), k) != desk.files.end())
            ShellExecuteW(desk.hwnd, L"open", k.c_str() + 1, nullptr, nullptr, SW_SHOWNORMAL);
    } else if (desktopVisibleKey(k))
        launchApp(k);
}
void deskSelect(int i, bool ctrl, bool shift) {
    auto &v = desk.items;
    auto prev = find(v.begin(), v.end(), desk.anchorKey);
    if (!ctrl)
        desk.selected.clear();
    if (i >= 0 && i < int(v.size())) {
        if (shift && prev != v.end()) {
            int start = int(prev - v.begin());
            for (int n = min(start, i); n <= max(start, i); ++n)
                desk.selected.insert(v[n]);
        } else {
            desk.anchorKey = v[i];
            if (!ctrl || !desk.selected.erase(v[i]))
                desk.selected.insert(v[i]);
        }
    } else if (!ctrl)
        desk.anchorKey.clear();
    deskInvalidate();
}
void deskDragSelect() {
    auto a = desk.start, b = desk.cursor;
    auto g = deskGrid();
    int first = g.capacity() * desk.page;
    desk.selected = desk.prior;
    for (int i = first; i < min(int(desk.items.size()), first + g.capacity()); ++i) {
        auto q = g.pos(desk.canvas->W / 2, i);
        auto rc = centered(q.x, q.y - 15, g.size, g.size);
        if (rc.left <= max(a.x, b.x) && rc.right >= min(a.x, b.x) && rc.top <= max(a.y, b.y) &&
            rc.bottom >= min(a.y, b.y))
            desk.selected.insert(desk.items[i]);
    }
}
void deskMove(const wstring &to) {
    if (desk.folder == desktopFilesKey || desk.selected.contains(to) || deskFile(to) || to == desktopFilesKey)
        return;
    auto &c = desk.layout;
    auto &v = desk.folder.empty() ? c.root : c.groups.at(desk.folder).items;
    auto old = v;
    Keys order, batch;
    set<wstring> skip;
    for (auto &k : v) {
        if (!desktopVisibleKey(k) && !c.groups.contains(k))
            skip.insert(k);
        else if (desk.selected.contains(k))
            batch.push_back(k);
        else
            order.push_back(k);
    }
    auto it = find(order.begin(), order.end(), to);
    if (batch.empty() || it == order.end())
        return;
    if (find(v.begin(), v.end(), batch.front()) < find(v.begin(), v.end(), to))
        ++it;
    order.insert(it, batch.begin(), batch.end());
    reorderVisible(v, order, skip);
    if (v == old)
        return;
    bool active = !deskOpt.independent && desk.profileId == profile;
    if (!test && !c.save(deskOpt.independent ? wstring(deskOrder) : desk.profileId + L"order.tsv")) {
        v = move(old);
        MessageBeep(MB_ICONWARNING);
        return;
    }
    if (active) {
        checkpoint();
        cat.root = c.root;
        cat.groups = c.groups;
        committed = {cat.root, cat.groups};
        refreshVisible();
    }
    deskView(true);
}
void desktopHide(bool undoIt = false) {
    auto old = deskOpt.omitted;
    if (undoIt) {
        if (desk.undo.empty())
            return;
        deskOpt.omitted = desk.undo.back();
    } else
        for (auto &k : desk.selected)
            if (desktopVisibleKey(k))
                deskOpt.omitted.insert(k);
    if (!test && !deskOpt.save()) {
        deskOpt.omitted = move(old);
        MessageBeep(MB_ICONWARNING);
        return;
    }
    if (undoIt)
        desk.undo.pop_back();
    else if (old != deskOpt.omitted) {
        if (desk.undo.size() >= 20)
            desk.undo.erase(desk.undo.begin());
        desk.undo.push_back(move(old));
    }
    deskView(true);
}
void deskMenu(P p) {
    int i = deskHit(p);
    if (i >= 0 && !desk.selected.contains(desk.items[i]))
        deskSelect(i, false, false);
    HMENU m = CreatePopupMenu();
    if (!m)
        return;
    auto add = [&](UINT id, wstring s) { AppendMenuW(m, MF_STRING, id, s.c_str()); };
    if (i >= 0)
        add(1, L"打开");
    auto count =
        count_if(desk.selected.begin(), desk.selected.end(), [&](auto &k) { return desktopVisibleKey(k); });
    if (count)
        add(2, L"仅在桌面隐藏 " + to_wstring(count) + L" 个应用");
    if (!desk.undo.empty())
        add(3, L"撤销桌面隐藏\tCtrl+Z");
    if (!desk.folder.empty())
        add(4, L"返回上一级");
    add(5, desk.clean ? L"显示图标" : L"暂时隐藏全部图标");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    add(6, L"打开启动台");
    add(7, L"桌面模式设置…");
    add(8, L"临时显示 Windows 桌面");
    add(9, L"刷新");
    POINT pt{};
    GetCursorPos(&pt);
    auto key = i >= 0 ? desk.items[i] : wstring{};
    int result = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, desk.hwnd, nullptr);
    DestroyMenu(m);
    if (!desk.hwnd)
        return;
    switch (result) {
    case 1:
        deskOpen(key);
        break;
    case 2:
        desktopHide();
        break;
    case 3:
        desktopHide(true);
        break;
    case 4:
        deskBack();
        break;
    case 5:
        desk.clean = !desk.clean;
        desk.selected.clear();
        deskInvalidate();
        break;
    case 6:
        show();
        break;
    case 7:
        show();
        openSettings();
        setHub(38);
        break;
    case 8:
        deskPause();
        break;
    case 9:
        deskReadFiles();
        deskChanged();
        break;
    }
}
LRESULT desktopMessage(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto pos = [&]() { return P{GET_X_LPARAM(l) / desk.canvas->unit, GET_Y_LPARAM(l) / desk.canvas->unit}; };
    auto flip = [&](int delta) {
        int n = clamp(desk.page + delta, 0, deskPages() - 1);
        if (n != desk.page) {
            desk.page = n;
            desk.hot = -1;
            deskInvalidate();
        }
    };
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        if (desk.canvas && !IsIconic(h))
            paintDesktop();
        return 0;
    }
    case WM_WINDOWPOSCHANGING:
        if (!desk.placing)
            reinterpret_cast<WINDOWPOS *>(l)->flags |= SWP_NOZORDER;
        break;
    case WM_APP + 147:
        deskPlace();
        return 0;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED)
            PostMessageW(h, WM_APP + 147, 0, 0);
        return 0;
    case DeskFiles:
        SetTimer(h, 1, 260, nullptr);
        return 0;
    case DeskSync:
        if (desk.pressed)
            SetTimer(h, 3, 140, nullptr);
        else
            desktopSync();
        return 0;
    case WM_TIMER:
        if (w == 1) {
            KillTimer(h, 1);
            deskReadFiles();
        }
        if (w == 2 && !desk.pressed && desk.worker.valid() &&
            desk.worker.wait_for(chrono::seconds(0)) == future_status::ready) {
            KillTimer(h, 2);
            auto v = desk.worker.get();
            if (deskOpt.files != 2 && v != desk.files) {
                desk.files = move(v);
                deskView();
            }
            if (exchange(desk.fileAgain, false))
                deskReadFiles();
        }
        if (w == 3 && !desk.pressed) {
            KillTimer(h, 3);
            desktopSync();
        }
        return 0;
    case WM_CLOSE:
        deskPause();
        return 0;
    case WM_MOUSEWHEEL:
        if (!desk.clean && !desk.pressed)
            flip(GET_WHEEL_DELTA_WPARAM(w) < 0 ? 1 : -1);
        return 0;
    case WM_RBUTTONUP:
        if (!desk.pressed)
            deskMenu(pos());
        return 0;
    case WM_LBUTTONDBLCLK: {
        auto p = pos();
        int i = deskHit(p);
        if (i >= 0 && !deskOpt.single && !(w & (MK_CONTROL | MK_SHIFT)) && desk.originKey == desk.items[i])
            deskOpen(desk.items[i]);
        else if (i < 0 && deskOpt.doubleBlank &&
                 (desk.clean || (!inside(deskHeading(), p) && !inside(deskSettingsButton(), p) &&
                                 abs(p.y - deskGrid().dots) > 20))) {
            desk.clean = !desk.clean;
            desk.selected.clear();
            deskInvalidate();
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        if (desk.clean)
            return 0;
        auto p = pos();
        if (inside(deskSettingsButton(), p)) {
            show();
            openSettings();
            setHub(38);
            return 0;
        }
        if (inside(deskHeading(), p)) {
            if (!desk.folder.empty()) {
                deskBack();
                return 0;
            }
            if (deskOpt.search) {
                show(true);
                return 0;
            }
        }
        int n = deskPages();
        if (deskOpt.dots && n > 1 && abs(p.y - deskGrid().dots) <= 19) {
            float x = p.x - desk.canvas->W * .5f;
            if (n <= 12 && abs(x) <= n * 11) {
                flip(int(x / 22 + n * .5f) - desk.page);
                return 0;
            }
            if (n > 12 && abs(x) < 78) {
                flip(x > 0 ? 1 : -1);
                return 0;
            }
        }
        desk.pressed = true;
        desk.dragging = false;
        desk.start = desk.cursor = p;
        int i = deskHit(p);
        desk.originKey = i >= 0 ? desk.items[i] : L"";
        desk.extend = !!(w & (MK_CONTROL | MK_SHIFT));
        if (i < 0 || desk.extend || !desk.selected.contains(desk.originKey))
            deskSelect(i, !!(w & MK_CONTROL), !!(w & MK_SHIFT));
        desk.prior = desk.selected;
        SetCapture(h);
        return 0;
    }
    case WM_MOUSEMOVE: {
        auto p = pos();
        int i = deskHit(p);
        if (desk.hot != i) {
            desk.hot = i;
            TRACKMOUSEEVENT ev{sizeof(ev), TME_LEAVE, h, 0};
            TrackMouseEvent(&ev);
            deskInvalidate();
        }
        if (desk.pressed &&
            (desk.dragging || hypotf(p.x - desk.start.x, p.y - desk.start.y) > opt[Threshold])) {
            if (deskFile(desk.originKey) || desk.originKey == desktopFilesKey) {
                desk.extend = true;
                return 0;
            }
            desk.dragging = true;
            desk.cursor = p;
            if (desk.originKey.empty())
                deskDragSelect();
            deskInvalidate();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        desk.hot = -1;
        deskInvalidate();
        return 0;
    case WM_CAPTURECHANGED:
        if (desk.pressed) {
            desk.pressed = desk.dragging = false;
            deskInvalidate();
        }
        return 0;
    case WM_LBUTTONUP: {
        if (!desk.pressed)
            return 0;
        int i = deskHit(pos());
        bool drag = desk.dragging;
        desk.pressed = desk.dragging = false;
        ReleaseCapture();
        if (i >= 0 && !desk.originKey.empty()) {
            auto k = desk.items[i];
            if (drag)
                deskMove(k);
            else if (!desk.extend && desk.originKey == k) {
                deskSelect(i, false, false);
                if (deskOpt.single)
                    deskOpen(k);
            }
        }
        deskInvalidate();
        return 0;
    }
    case WM_KEYDOWN:
        if (desk.pressed && w != VK_ESCAPE)
            return 0;
        if (w == VK_ESCAPE) {
            if (desk.pressed)
                ReleaseCapture();
            if (!desk.selected.empty()) {
                desk.selected.clear();
                deskInvalidate();
            } else
                deskBack();
        } else if (w == VK_BACK)
            deskBack();
        else if (w == VK_NEXT || w == VK_RIGHT)
            flip(1);
        else if (w == VK_PRIOR || w == VK_LEFT)
            flip(-1);
        else if (w == VK_F5) {
            deskReadFiles();
            deskChanged();
        } else if (w == 'Z' && GetKeyState(VK_CONTROL) < 0)
            desktopHide(true);
        else if (w == 'A' && GetKeyState(VK_CONTROL) < 0) {
            desk.selected = {desk.items.begin(), desk.items.end()};
            deskInvalidate();
        } else if (w == VK_RETURN && desk.selected.size() == 1)
            deskOpen(*desk.selected.begin());
        return 0;
    case WM_CHAR:
        if (w >= 32 && w != 127 && GetKeyState(VK_CONTROL) >= 0) {
            show(true);
            type(wchar_t(w));
        }
        return 0;
    case WM_IME_STARTCOMPOSITION:
        show(true);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
