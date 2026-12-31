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
future<Thumb> thumbRequest;
Bitmap previewArt;
wstring thumbDone;
wstring photoPath;
Bitmap photoArt;
future<Thumb> photoTask;
Motion photoShow;
void togglePhoto() {
    if (!photoPath.empty()) {
        photoPath.clear();
        photoArt.Reset();
        fitQuick();
        wakeUntil = max(wakeUntil, t + .35);
        return;
    }
    if (selected < 0 || selected >= int(results.size()) || !index.extra.contains(results[selected]))
        return;
    auto &item = index.extra.at(results[selected]);
    if (item.path.empty() || !fs::path(item.path).is_absolute() || item.kind == L"文件夹" ||
        PathIsUNCW(item.path.c_str()))
        return;
    if (photoTask.valid()) {
        if (photoTask.wait_for(chrono::seconds(0)) != future_status::ready)
            return;
        photoTask.get();
    }
    photoPath = item.path;
    photoShow.set(0);
    animate(photoShow, 1, .33f, 4);
    if (!test)
        photoTask = async(launch::async, thumbnail, photoPath, true);
    fitQuick();
}
void paintPhoto(Box b) {
    if (photoTask.valid()) {
        if (photoTask.wait_for(chrono::seconds(0)) == future_status::ready) {
            auto p = photoTask.get();
            if (!p.pixels.empty() && p.path == photoPath)
                photoArt = r.bitmap(p.w, p.h, p.pixels.data());
        } else if (t - photoShow.start < 2)
            wakeUntil = max(wakeUntil, t + .04);
        else if (win)
            SetTimer(win, 9, 200, nullptr);
    }
    float a = clamp1(photoShow.value(t)), y = Chrome::midY(b);
    r.caption(fs::path(photoPath).filename().wstring(), cx(), b.top + 35, 640, 19, a, 550);
    if (photoArt) {
        auto size = photoArt->GetSize();
        float f = min(680 / size.width, 458 / size.height) * (reduced ? 1 : .88f + .12f * photoShow.value(t));
        r.dc->DrawBitmap(photoArt.Get(), centered(cx(), y, size.width * f, size.height * f), a);
    } else
        r.caption(photoTask.valid() ? L"正在加载预览…" : L"此文件没有可用的预览", cx(), y, 535, 19, a);
    r.caption(L"回车打开     ·     点击或按 Esc 返回", cx(), b.bottom - 30, 540, 15, .78f * a);
}
void clearThumb() {
    photoPath.clear();
    photoArt.Reset();
    previewPath.clear();
    thumbDone.clear();
    previewArt.Reset();
}
static Thumb thumbnail(wstring path, bool large) {
    Thumb result;
    result.path = path;
    auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr))
        return result;
    {
        ComPtr<IShellItemImageFactory> item;
        HBITMAP hb = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))) &&
            SUCCEEDED(item->GetImage(
                large ? SIZE{1080, 765} : SIZE{160, 160},
                large ? SIIGBF_THUMBNAILONLY : (SIIGBF_INCACHEONLY | SIIGBF_THUMBNAILONLY), &hb))) {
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
void previewFile(const lookup::Extra &e, float x, float y) {
    if (e.path != previewPath) {
        previewStamp = t;
        previewPath = e.path;
        wakeUntil = max(wakeUntil, t + .55);
    }
    if (t - previewStamp < .28)
        return;
    if (thumbRequest.valid() && thumbRequest.wait_for(chrono::seconds(0)) == future_status::ready) {
        auto data = thumbRequest.get();
        if (data.path == e.path) {
            thumbDone = data.path;
            previewArt.Reset();
            if (!data.pixels.empty())
                previewArt = r.bitmap(data.w, data.h, data.pixels.data());
        }
    }
    if (!test && thumbDone != e.path && !thumbRequest.valid())
        thumbRequest = async(launch::async, thumbnail, e.path, false);
    if (thumbRequest.valid() && t - previewStamp < 1)
        wakeUntil = max(wakeUntil, t + .04);
    float a = reduced ? 1 : out(float(t - previewStamp - .28) / .18f);
    float xx = x + 494 + 10 * (1 - a);
    auto box = centered(xx, y, 123, 62);
    r.roundBox(box, 13, 0x101d32, a * .93f);
    r.roundBox(box, 13, 0xffffff, a * .26f, 1);
    if (previewArt && thumbDone == e.path) {
        auto sz = previewArt->GetSize();
        float scale = min(114 / sz.width, 56 / sz.height);
        r.dc->DrawBitmap(previewArt.Get(), centered(xx, y, sz.width * scale, sz.height * scale), a);
    } else {
        auto ext = fs::path(e.path).extension().wstring();
        r.caption(ext.empty() ? L"文件" : ext, xx, y - 10, 110, 15, a, 600);
        auto days = index.modified.contains(e.path) ? library::today() - index.modified.at(e.path) : -1;
        r.caption(days < 0    ? L"本地文件"
                  : days == 0 ? L"今天修改"
                  : days == 1 ? L"昨天修改"
                              : to_wstring(days) + L" 天前",
                  xx, y + 12, 109, 13, .75f * a);
    }
}
void changeGroup(int tab) {
    resultGroup = tab;
    search();
}
Keys matches() {
    if (quick && query.empty())
        return suggestions();
    index.rankTime = !!opt[UsageRank];
    auto keys = index.run(query, cat, excludedKeys(), localFiles);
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
            return group != resultGroup;
        });
    return keys;
}
Box spotBox() const {
    if (!photoPath.empty())
        return RectF(cx() - 368, 151, cx() + 368, 749);
    int n = min(8, max(1, int(results.size()) - currentSpot() * 8));
    return RectF(cx() - 368, 151, cx() + 368, 250 + 74.f * n);
}
int currentSpot() const {
    return int(page.to + .5f);
}
void drawSpot() {
    float a = filter.value(t);
    auto box = spotBox();
    float x = box.left, y = box.top;
    float slide = reduced ? 0 : (1 - a) * 12;
    auto dc = r.dc.Get();
    Mat original;
    dc->GetTransform(&original);
    dc->SetTransform(Mat::Translation(0, slide) * original);
    if (!quick)
        panelSurface(box, 29, .70f + .3f * a, r.liquid.spot.art);
    if (!photoPath.empty()) {
        paintPhoto(box);
        dc->SetTransform(original);
        return;
    }
    int base = currentSpot() * 8;
    int n = min(8, int(results.size()) - base);
    if (!query.empty() || !(quick && noticeEnd > t)) {
        if (query.empty())
            r.caption(L"建议与最近打开", x + 29, y + 29, 280, 15, .8f, 550, 0xffffff, -1);
        else {
            const wchar_t *labels[] = {L"全部", L"应用", L"文件", L"文件夹", L"设置"};
            for (int j = 0; j < 5; j++) {
                float mid = x + 64 + j * 89.f;
                if (j == resultGroup || abs(mouse.x - mid) < 42 && abs(mouse.y - y - 28) < 17)
                    r.roundBox(centered(mid, y + 28, 80, 31), 15, 0xffffff, j == resultGroup ? .19f : .08f);
                r.caption(labels[j], mid, y + 28, 77, 15, j == resultGroup ? 1 : .75f, 520);
            }
        }
    }
    if (over < 0 || over >= int(results.size()) || !index.extra.contains(results[over]))
        previewPath.clear();
    r.caption(to_wstring(results.size()) + L" 项结果", box.right - 30, y + 29, 150, 14, .66f, 450, 0xffffff,
              1);
    if (n < 1)
        r.caption(L"没有匹配项，试试拼音、首字母或应用名称", cx(), y + 86, 640, 18, .92f);
    int active = over >= base && over < base + n ? over : selected;
    if (active < base || active >= base + n)
        active = base;
    float local = float(active - base);
    if (cursorY.to != local) {
        if (reduced || !n)
            cursorY.set(local);
        else
            animate(cursorY, local, .19f, 1);
    }
    if (n > 0) {
        auto bar = centered(cx(), y + 88 + 74 * clamp(cursorY.value(t), 0.f, float(n - 1)), 708, 70);
        r.gradient(bar, 17, accent(), accentDark(), .78f, .86f, true);
        r.roundBox(bar, 17, 0xffffff, .27f, 1);
    }
    for (int i = 0; i < n; i++) {
        int j = base + i;
        auto &key = results[j];
        float yy = y + 88 + 74 * i;
        bool currentRow = j == active;
        wstring title, detail;
        float opacity = .55f + .45f * a;
        if (index.extra.contains(key)) {
            auto &e = index.extra.at(key);
            title = e.title;
            detail = e.kind;
            if (!e.path.empty() && fs::path(e.path).is_absolute())
                detail += L"  ·  " + fs::path(e.path).parent_path().filename().wstring();
            r.roundBox(centered(x + 54, yy, 44, 44), 12, 0xffffff, .13f);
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
        bool preview = j == over && index.extra.contains(key) && !index.extra.at(key).path.empty() &&
                       fs::path(index.extra.at(key).path).is_absolute() &&
                       index.extra.at(key).kind != L"文件夹";
        if (preview)
            previewFile(index.extra.at(key), x, yy);
        float span = preview && t - previewStamp > .28 ? 320.f : 468.f;
        r.caption(title, x + 94, yy - 10, span, 18, opacity, 550, 0xffffff, -1);
        r.caption(detail, x + 94, yy + 14, span, 14, opacity * .77f, 400, 0xffffff, -1);
        if (currentRow) {
            bool app = cat.apps.contains(key);
            for (int slot = 0; slot < 2; slot++) {
                float ax = box.right - 126 + 45 * slot;
                if (abs(mouse.x - ax) < 22 && abs(mouse.y - yy) < 32)
                    r.circle(ax, yy, 17, .22f);
                r.symbol(slot ? 0xe8c8 : app ? (pinned(key) ? 0xe735 : 0xe734) : 0xe8b7, ax, yy, 18, .96f);
            }
            r.symbol(0xe751, box.right - 40, yy, 18, .91f);
        }
    }
    r.line(x + 25, box.bottom - 41, box.right - 25, box.bottom - 41, .7f, .16f);
    r.caption(quick && query.empty()
                  ? L"# 分类       @ 文件       > 系统设置       输入算式可计算"
                  : L"Enter  打开     F3  大图预览     Ctrl + C  复制     Ctrl + Enter  定位",
              x + 30, box.bottom - 21, 583, 13, .72f, 450, 0xffffff, -1);
    if (pages(false) > 1 && !(quick && noticeEnd > t))
        r.caption(to_wstring(currentSpot() + 1) + L" / " + to_wstring(pages(false)), box.right - 29,
                  box.bottom - 21, 90, 13, .8f, 450, 0xffffff, 1);
    dc->SetTransform(original);
}
void launchExtra(const lookup::Extra &e) {
    if (e.kind == L"创意工作流") {
        runFlow(int(e.title.back() - L'1'));
        return;
    }
    if (e.kind == L"最近搜索" || e.kind == L"常用搜索") {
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
                rememberQuery();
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
        rememberQuery();
        hide();
    } else
        notice(L"无法打开该项目");
}
