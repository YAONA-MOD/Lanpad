lookup::Index index;
Motion cursorY;
int resultGroup = 0;
wstring previousQuery, previewPath;
double previewStamp = 0;
struct Thumb {
    wstring path;
    int w = 0, h = 0;
    vector<UINT32> pixels;
};
static Thumb thumbnail(wstring path, bool large) {
    Thumb result;
    result.path = path;
    if (lower(fs::path(path).extension().wstring()) == L".svg") {
        auto img = preview::vectorImage(path, large ? 1280 : 384);
        if (!img.pixels.empty())
            return {path, int(img.w), int(img.h), move(img.pixels)};
    }
    auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr))
        return result;
    {
        ComPtr<IShellItemImageFactory> item;
        HBITMAP hb = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))) &&
            SUCCEEDED(item->GetImage(large ? SIZE{1080, 765} : SIZE{448, 448}, SIIGBF_THUMBNAILONLY, &hb))) {
            BITMAP bm = {};
            GetObjectW(hb, sizeof(bm), &bm);
            if (bm.bmWidth > 0 && bm.bmWidth <= 1536 && bm.bmHeight > 0 && bm.bmHeight <= 1536) {
                result.w = bm.bmWidth;
                result.h = bm.bmHeight;
                result.pixels.resize(result.w * result.h);
                BITMAPINFO info = {};
                auto &head = info.bmiHeader;
                head.biSize = sizeof(head);
                head.biWidth = result.w;
                head.biHeight = -result.h;
                head.biPlanes = 1;
                head.biBitCount = 32;
                HDC device = CreateCompatibleDC(nullptr);
                if (GetDIBits(device, hb, 0, result.h, result.pixels.data(), &info, DIB_RGB_COLORS) !=
                    result.h)
                    result.pixels.clear();
                DeleteDC(device);
                bool opaque =
                    all_of(result.pixels.begin(), result.pixels.end(), [](auto p) { return !(p >> 24); });
                if (opaque)
                    for (auto &p : result.pixels)
                        p |= 0xff000000;
            }
            DeleteObject(hb);
        }
    }
    CoUninitialize();
    return result;
}
#include "search60.inl"
void changeGroup(int tab) {
    if (tab >= 5 && (query == L"@图片" || query == L"@音频" || query == L"@视频")) {
        query = L"@" + finder::label(finder::Type(tab));
        positionText(query.size());
    }
    resultGroup = tab;
    search();
}
Keys matches() {
    cancelFiles();
    if (quick && query.empty())
        return suggestions();
    if (query == L"@收藏" || query == L"@固定") {
        index.extra.clear();
        Keys saved;
        addSaved66(saved, true);
        return saved;
    }
    index.rankTime = !!opt[UsageRank];
    finder::Query spec(query, resultGroup);
    bool indexed = files60 && spec.valid;
    static const vector<pair<wstring, bool>> noPaths;
    auto keys = index.run(query, cat, excludedKeys(), indexed ? noPaths : localFiles);
    if (indexed && spec.explicitFiles)
        keys.clear();
    else if (indexed)
        erase_if(keys, [&](auto &key) {
            auto it = index.extra.find(key);
            return it != index.extra.end() && fs::path(it->second.path).is_absolute();
        });
    if (!resultGroup) add90(keys);
    if (query.starts_with(L">")) {
        auto raw = lookup::compact(query.substr(1));
        for (int i = 2; i >= 0; --i) {
            auto name = L"工作流 " + to_wstring(i + 1);
            if (!flows[i].empty() && lookup::compact(name).starts_with(raw)) {
                auto key = L"\x1fworkflow" + to_wstring(i);
                index.extra[key] = {name, L"创意工作流", L"", 0xe8a9};
                keys.insert(keys.begin(), key);
            }
        }
    }
    if (resultGroup && !query.empty())
        erase_if(keys, [&](auto &k) {
            int group = cat.apps.contains(k) ? 1 : cat.groups.contains(k) ? 3 : 0;
            if (index.extra.contains(k)) {
                auto &e = index.extra.at(k);
                group = e.kind == L"文件夹"                   ? 3
                        : e.path.starts_with(L"ms-settings:") ? 4
                        : e.path.empty()                      ? 0
                                                              : 2;
            }
            if (resultGroup >= 5 && group == 2)
                return int(finder::category(lower(index.extra.at(k).path))) != resultGroup;
            return group != resultGroup;
        });
    if (indexed) {
        baseResults = keys;
        sendFiles();
    }
    return keys;
}
Box spotBox() const {
    if (!photoPath.empty())
        return RectF(cx() - 368, 151, cx() + 368, 749);
    int n = min(8, max(1, int(results.size()) - currentSpot() * 8));
    float bottom = galleryOn() ? (solo60() ? 800.f : quick && attached96 ? 644.f : 638.f) :
                   max((quick && attached96 ? 260 : 250) + 74.f * n, sidePanel() ? 650.f : 0.f);
    return RectF(cx() - 368, 151, cx() + 368, max(bottom, actionOpen.to && !quick ? 388.f : 0.f));
}
int currentSpot() const { return int(page.to + .5f); }
void drawSpot() {
    float a = filter.value(t);
    auto box = spotBox();
    float x = box.left, y = box.top;
    bool attached = quick && attached96;
    float inset = attached ? notch::Layout::inset : 25;
    float rowWidth = attached ? box.right - box.left - inset * 2 : 708.f;
    float slide = reduced ? 0 : (1 - a) * 12;
    auto dc = r.dc.Get();
    Mat original;
    dc->GetTransform(&original);
    dc->SetTransform(Mat::Translation(0, slide) * original);
    if (!quick)
        panelSurface(outerSpot(), 29, .70f + .3f * a, r.liquid.spot.art);
    if (!photoPath.empty()) {
        paintPhoto(box);
        paintFlight66();
        paintFileMenu();
        dc->SetTransform(original);
        return;
    }
    int base = currentSpot() * 8;
    int n = min(8, int(results.size()) - base);
    if (attached || !query.empty() || !(quick && noticeEnd > t)) {
        if (query.empty())
            r.caption(L"建议与最近打开", x + (attached ? inset : 29), y + 29, 280, 15, .8f, 550, 0xffffff, -1);
        else {
            const wchar_t *labels[] = {L"全部", L"应用", L"文件", L"文件夹",
                                       L"设置", L"图片", L"视频", L"音频"};
            float tabOrigin = x + (attached ? 2.f : 0.f);
            glassTab66(tabOrigin, y, 1);
            for (int j = 0; j < 8; j++) {
                float mid = tabOrigin + 48 + j * 64.f;
                if (j != resultGroup && abs(mouse.x - mid) < 31 && abs(mouse.y - y - 28) < 17)
                    r.roundBox(centered(mid, y + 28, 62, 31), 15, 0xffffff, j == resultGroup ? .19f : .08f);
                r.caption(labels[j], mid, y + 28, 61, 15, j == resultGroup ? 1 : .75f, 520);
            }
        }
    }
    if (resultGroup >= 5)
        r.symbol(layout66 == 0 ? 0xe80a : layout66 == 1 ? 0xe8a9 : 0xe8fd, box.left + 555, y + 29, 17, .9f);
    auto count60 = to_wstring(max<uint64_t>(results.size(), fileTotal)) + L" 项";
    if (filePending)
        count60 = L"搜索中…";
    else if (!pickedFiles66.empty())
        count60 = L"已选 " + to_wstring(pickedFiles66.size());
    r.caption(count60, box.right - inset, y + 29, 135, 14, .72f, 450, 0xffffff, 1);
    if (n < 1)
        r.caption(filePending                    ? L"正在搜索本机文件…"
                  : files60 && files60->building ? L"索引建立中，稍后会自动补充结果"
                                                 : L"没有匹配项，试试拼音、首字母或文件名",
                  cx(), y + 86, 640, 18, .92f);
    int active = over >= base && over < base + n ? over : selected;
    if (active < base || active >= base + n)
        active = base;
    if (solo60())
        paintPhoto(mediaBox());
    else if (galleryOn())
        paintTiles(base, n, active, clamp1(a));
    else {
        float local = float(active - base);
        float gone = reduced ? 0 : 1 - clamp1(float((t - rowsTime) / .115));
        if (gone > 0 && n == 0 && filePending)
            for (auto &[title, pos] : oldRows)
                r.caption(title, x + 94 + 7 * (1 - gone), y + 88 + 74 * pos, 465, 17, .34f * gone, 490,
                          0xffffff, -1);
        if (cursorY.to != local) {
            if (reduced || !n)
                cursorY.set(local);
            else
                animate(cursorY, local, .19f, 1);
        }
        if (n > 0) {
            auto bar = centered(cx(), y + 88 + 74 * clamp(cursorY.value(t), 0.f, float(n - 1)), rowWidth, 70);
            r.gradient(bar, 17, accent(), accentDark(), .55f, .68f, true);
            r.gradient(bar, 17, 0xffffff, 0x87caff, .16f, .035f);
            r.roundBox(bar, 17, 0xffffff, .27f, 1);
        }
        for (int i = 0; i < n; i++) {
            int j = base + i;
            auto &key = results[j];
            float yy = y + 88 + 74 * i;
            bool currentRow = j == active;
            wstring title, detail;
            float entry = reduced ? 1 : out(float(t - rowsTime - i * .023) / .245f);
            float opacity = .42f + .58f * entry;
            if (auto prior = rowMemory.find(key); prior != rowMemory.end()) {
                yy += 74 * (prior->second - i) * (1 - entry);
                opacity = 1;
            } else
                yy += 9 * (1 - entry);
            if (index.extra.contains(key) && pickedFiles66.contains(index.extra.at(key).path))
                r.roundBox(centered(cx(), yy, rowWidth, 70), 17, 0x78c9ff, .23f);
            if (index.extra.contains(key)) {
                auto &e = index.extra.at(key);
                title = e.title;
                detail = e.kind;
                if (!e.path.empty() && fs::path(e.path).is_absolute())
                    detail += L"  ·  " + fs::path(e.path).parent_path().filename().wstring();
                r.roundBox(centered(x + 54, yy, 44, 44), 12, 0xffffff, .13f);
                if (!e.path.empty() && fs::path(e.path).is_absolute()) {
                    listThumb66(e, centered(x + 54, yy, 44, 44), opacity);
                    if (starred66(e.path))
                        r.symbol(0xe735, x + 74, yy - 17, 13, opacity, 0xffe59d);
                    if (pickedFiles66.contains(e.path)) {
                        r.circle(x + 71, yy + 16, 10, 1, 0, accent());
                        r.symbol(0xe73e, x + 71, yy + 16, 12, opacity);
                    }
                } else
                    r.symbol(e.glyph, x + 54, yy, 24, opacity);
            } else {
                title = displayName(key);
                if (cat.groups.contains(key)) {
                    detail = L"启动台文件夹 · " + to_wstring(folderView.at(key).size()) + L" 个应用";
                    r.dc->DrawBitmap(r.folderGlass.Get(), centered(x + 54, yy, 46, 46), opacity);
                    auto &v = folderView.at(key);
                    for (int m = 0; m < min(4, int(v.size())); m++)
                        r.icon(cat.apps.at(v[m]), x + 54 + (m % 2 - .5f) * 18, yy + (m / 2 - .5f) * 18, 15,
                               opacity);
                } else {
                    detail = library::category(title);
                    for (auto &[id, folderItem] : cat.groups)
                        if (find(folderItem.items.begin(), folderItem.items.end(), key) !=
                            folderItem.items.end()) {
                            detail = L"应用  ·  " + folderItem.name;
                            break;
                        }

                    r.icon(cat.apps.at(key), x + 54, yy, 46, opacity);
                }
            }
            float span = 468.f;
            highlight66(title, x + 94, yy - 10, span, opacity);
            r.caption(title, x + 94, yy - 10, span, 18, opacity, 550, 0xffffff, -1);
            r.caption(detail, x + 94, yy + 14, span, 14, opacity * .77f, 400, 0xffffff, -1);
            if (currentRow) {
                bool app = cat.apps.contains(key);
                for (int slot = 0; slot < 2; slot++) {
                    float ax = box.right - 126 + 45 * slot;
                    if (abs(mouse.x - ax) < 22 && abs(mouse.y - yy) < 32)
                        r.circle(ax, yy, 17, .22f);
                    r.symbol(slot  ? 0xe8c8
                             : app ? (pinned(key) ? 0xe735 : 0xe734)
                                   : 0xe8b7,
                             ax, yy, 18, .96f);
                }
                r.symbol(0xe751, box.right - 40, yy, 18, .91f);
            }
        }
    }
    if (sidePanel())
        paintPhoto(mediaBox());
    if (!attached || !quickFeedback()) {
        float footY = box.bottom - (attached ? inset + 9 : 21);
        float ruleY = attached ? quickNotice(box).top : box.bottom - 41;
        r.line(x + inset, ruleY, box.right - inset, ruleY, .7f, .16f);
        r.caption(quick && query.empty()
                      ? L"# 分类       @ 文件       > 系统设置       输入算式可计算"
                      : L"F3  预览    Ctrl 多选    右键操作    Ctrl + Enter 定位" +
                            (fileMillis >= 0
                                 ? wstring(externalHits ? L"     含 Everything  ·  " : L"     本地  ·  ") +
                                       (fileMillis < 1 ? wstring(L"<1") : to_wstring(int(fileMillis + .5))) +
                                       L" ms"
                                 : L""),
                  x + (attached ? inset : 30), footY, 583, 13, .72f, 450, 0xffffff, -1);
        if (pages(false) > 1 && !(quick && noticeEnd > t))
            r.caption(to_wstring(currentSpot() + 1) + L" / " + to_wstring(pages(false)),
                      box.right - (attached ? 42 : 29), footY, 90, 13, .8f, 450, 0xffffff, 1);
    }
    paintFlight66();
    paintFileMenu();
    dc->SetTransform(original);
}
void launchExtra(const lookup::Extra &e) {
    if (e.kind == L"创意工作流") {
        runFlow(int(e.title.back() - L'1'));
        return;
    }
    if (e.kind == L"固定搜索" || e.kind == L"最近搜索" || e.kind == L"常用搜索") {
        query = e.title;
        positionText(query.size());
        search();
        return;
    }
    if (test)
        return;
    if (e.path.empty()) {
        size_t bytes = (e.title.size() + 1) * sizeof(wchar_t);
        auto h = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (h) {
            if (auto p = GlobalLock(h)) {
                memcpy(p, e.title.c_str(), bytes);
                GlobalUnlock(h);
                if (OpenClipboard(win)) {
                    if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, h))
                        h = nullptr;
                    CloseClipboard();
                }
            }
            if (h)
                GlobalFree(h);
            else {
                if(e.kind!=L"临时文本")rememberQuery();
                notice(L"已复制到剪贴板");
                return;
            }
        }
        notice(L"剪贴板不可用");
        return;
    }
    if (e.path == L"ms-screenclip:") {
        if (SetTimer(win, 76, 340, nullptr)) {
            rememberQuery();
            hide();
        } else
            notice(L"无法启动截图");
        return;
    }
    if (INT_PTR(ShellExecuteW(win, L"open", e.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32) {
        if (historyOn && fs::path(e.path).is_absolute()) {
            erase(index.recentFiles, e.path);
            index.recentFiles.insert(index.recentFiles.begin(), e.path);
            if (index.recentFiles.size() > 128)
                index.recentFiles.resize(128);
        }
        rememberQuery();
        hide();
    } else
        notice(L"无法打开该项目");
}
