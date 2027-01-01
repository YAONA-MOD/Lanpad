wstring lastClicked66;
double clickStamp66 = -1;
Keys fileStars, savedFilters;
set<wstring> pickedFiles66;
int selectionStart = -1, fileMenuIndex = -1, fileMenuDown = -1, layout66 = 1;
bool rename66 = false, renameAll = false, scaleDrag = false;
wstring renameValue;
float searchScale = 1, dragScale = 1;
POINT scaleOrigin{};
Motion actionOpen;
P menuPoint{};
future<preview::Image> copyImageJob;
static bool validLeaf(const wstring &name) {
    if (name.empty() || name.size() > 255 || name.ends_with(L'.') || name.ends_with(L' ') ||
        name.find_first_of(L"\\/:*?\"<>|") != name.npos)
        return false;
    if (any_of(name.begin(), name.end(), [](auto c) { return c < 32; }))
        return false;
    auto prefix = lower(name.substr(0, name.find(L'.')));
    return prefix != L"con" && prefix != L"nul" && prefix != L"aux" && prefix != L"prn" &&
           !(prefix.size() == 4 && (prefix.starts_with(L"com") || prefix.starts_with(L"lpt")) &&
             iswdigit(prefix[3]));
}
void saveSearchView() {
    if (test)
        return;
    wstring body = to_wstring(layout66) + L" " + to_wstring(int(searchScale * 100 + .5f)) + L"\n";
    for (auto &v : fileStars)
        body += L"F" + v + L"\n";
    for (auto &v : savedFilters)
        body += L"Q" + v + L"\n";
    if (!atomicWrite(dataDir / L"search-view66.txt", body))
        notice(L"无法保存搜索偏好");
}
void loadSearchView() {
    auto rows = lines(dataDir / L"search-view66.txt");
    if (rows.empty())
        return;
    int scale = 100;
    wistringstream(rows.front()) >> layout66 >> scale;
    layout66 = clamp(layout66, 0, 2);
    galleryMode = layout66 != 0;
    searchScale = clamp(scale * .01f, .82f, 1.09f);
    for (auto &row : rows) {
        if (row.size() < 2)
            continue;
        if (row[0] == L'F' && fileStars.size() < 512)
            fileStars.push_back(row.substr(1));
        if (row[0] == L'Q' && savedFilters.size() < 32)
            savedFilters.push_back(row.substr(1));
    }
}
bool starred66(const wstring &v) const {
    return find(fileStars.begin(), fileStars.end(), v) != fileStars.end();
}
void pinQuery() {
    if (query.empty())
        return;
    if (erase(savedFilters, query))
        notice(L"已取消固定");
    else {
        savedFilters.insert(savedFilters.begin(), query);
        if (savedFilters.size() > 32)
            savedFilters.pop_back();
        notice(L"已固定到搜索首页");
    }
    saveSearchView();
}
void addSaved66(Keys &out, bool all) {
    if (query != L"@收藏")
        for (auto &q : savedFilters) {
            if (!all && out.size() >= 2)
                break;
            auto k = L"\x1fpinned:" + q;
            index.extra[k] = {q, L"固定搜索", L"", 0xe718};
            out.push_back(k);
        }
    if (query == L"@固定")
        return;
    int countStars = 0;
    for (auto &path : fileStars) {
        if (!all && countStars >= 2)
            break;
        if (!fs::path(path).is_absolute() || PathIsUNCW(path.c_str()) ||
            (files60 && !files60->scope.allowed(path)))
            continue;
        auto k = L"\x1fstar:" + path;
        auto fileFlags = GetFileAttributesW(path.c_str());
        if (fileFlags == INVALID_FILE_ATTRIBUTES || fileFlags & library::volumes::skip)
            continue;
        index.extra[k] = {fs::path(path).filename().wstring(),
                          fileFlags & FILE_ATTRIBUTE_DIRECTORY ? L"文件夹" : L"收藏文件", path, 0xe735};
        out.push_back(k);
        countStars++;
    }
}
void choose66(int i, bool range) {
    auto e = fileAt(i);
    if (!e)
        return;
    if (range && selectionStart >= 0) {
        for (int j = min(i, selectionStart); j <= max(i, selectionStart) && pickedFiles66.size() < 512; ++j)
            if (auto item = fileAt(j))
                pickedFiles66.insert(item->path);
    } else {
        if (!pickedFiles66.erase(e->path) && pickedFiles66.size() < 512)
            pickedFiles66.insert(e->path);
        selectionStart = i;
    }
    selected = i;
    over = -1;
}
Keys actionPaths(int i) const {
    auto e = fileAt(i);
    if (!e)
        return {};
    if (!pickedFiles66.contains(e->path))
        return {e->path};
    Keys paths;
    for (int j = 0; j < int(results.size()); j++)
        if (auto item = fileAt(j); item && pickedFiles66.contains(item->path))
            paths.push_back(item->path);
    return paths;
}
static ComPtr<IDataObject> data66(const Keys &paths) {
    ComPtr<IDataObject> obj;
    if (paths.empty())
        return obj;
    vector<PCIDLIST_ABSOLUTE> ids;
    for (auto &path : paths) {
        auto id = ILCreateFromPathW(path.c_str());
        if (!id)
            break;
        ids.push_back(id);
    }
    ComPtr<IShellItemArray> array66;
    if (paths.size() == ids.size() &&
        SUCCEEDED(SHCreateShellItemArrayFromIDLists(UINT(ids.size()), ids.data(), &array66)))
        array66->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&obj));
    for (auto id : ids)
        CoTaskMemFree(const_cast<PIDLIST_ABSOLUTE>(id));
    return obj;
}
bool validTarget66(const wstring &path, bool change = false) const {
    if (!fs::path(path).is_absolute() || PathIsUNCW(path.c_str()) || path.find(L':', 2) != path.npos)
        return false;
    if (files60 && !files60->scope.visible(path))
        return false;
    auto attr = GetFileAttributesW(path.c_str());
    return !(attr & library::volumes::skip) && (!change || !removal::protectedPath(path));
}
void dragFiles66(int i) {
    auto paths = actionPaths(i);
    cancelPointer(false);
    if (test || paths.empty())
        return;
    for (auto &path : paths)
        if (!validTarget66(path))
            return;
    auto obj = data66(paths);
    if (!obj)
        return;
    menu = true;
    releaseMedia();
    ShowWindow(win, SW_HIDE);
    DWORD effect66 = 0;
    SHDoDragDrop(win, obj.Get(), nullptr, DROPEFFECT_COPY | DROPEFFECT_LINK, &effect66);
    menu = false;
    if (effect66) {
        hide();
    } else {
        ShowWindow(win, SW_SHOW);
        SetForegroundWindow(win);
        wakeUntil = max(wakeUntil, t + .15);
    }
}
void finishCopy66() {
    if (!copyImageJob.valid() || copyImageJob.wait_for(chrono::seconds(0)) != future_status::ready)
        return;
    auto img = copyImageJob.get();
    KillTimer(win, 97);
    if (img.pixels.empty()) {
        notice(L"无法复制这张图片");
        return;
    }
    auto mem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(BITMAPV5HEADER) + img.pixels.size() * 4);
    if (mem) {
        auto h = (BITMAPV5HEADER *)GlobalLock(mem);
        if (h) {
            h->bV5Size = sizeof(*h);
            h->bV5Width = img.w;
            h->bV5Height = -LONG(img.h);
            h->bV5Planes = 1;
            h->bV5BitCount = 32;
            h->bV5Compression = BI_BITFIELDS;
            h->bV5RedMask = 0xff0000;
            h->bV5GreenMask = 0xff00;
            h->bV5BlueMask = 0xff;
            h->bV5AlphaMask = 0xff000000;
            h->bV5CSType = LCS_sRGB;
            memcpy(h + 1, img.pixels.data(), img.pixels.size() * 4);
            GlobalUnlock(mem);
            if (OpenClipboard(win)) {
                if (EmptyClipboard() && SetClipboardData(CF_DIBV5, mem))
                    mem = nullptr;
                CloseClipboard();
            }
            if (!mem) {
                notice(L"已复制图片");
                return;
            }
        }
        GlobalFree(mem);
    }
    notice(L"剪贴板不可用");
}
bool changeFiles66(const Keys &paths, int op, const wstring &leaf) {
    if (test || paths.empty() || (op == 5 && (!validLeaf(leaf) || paths.size() != 1)))
        return false;
    ComPtr<IShellItem> destination;
    if (op == 6) {
        ComPtr<IFileOpenDialog> picker;
        if (FAILED(
                CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker))))
            return false;
        picker->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        picker->SetTitle(L"移动到文件夹");
        if (FAILED(picker->Show(win)) || FAILED(picker->GetResult(&destination)))
            return false;
    }
    if (op == 7) {
        auto msg = L"确定要将这 " + to_wstring(paths.size()) + L" 项移到回收站吗？\n文件夹包含其全部内容。\n";
        for (size_t i = 0; i < min<size_t>(paths.size(), 6); i++)
            msg += L"\n" + paths[i];
        if (paths.size() > 6)
            msg += L"\n…";
        if (MessageBoxW(win, msg.c_str(), L"岚 · 确认删除", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) !=
            IDYES)
            return false;
    }
    ComPtr<IFileOperation> op66;
    if (FAILED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&op66))))
        return false;
    op66->SetOwnerWindow(win);
    if (FAILED(op66->SetOperationFlags(FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_WANTNUKEWARNING |
                                       FOFX_EARLYFAILURE)))
        return false;
    for (auto &path : paths) {
        if (!validTarget66(path, true))
            return false;
        ComPtr<IShellItem> item;
        if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))))
            return false;
        auto hr = op == 5   ? op66->RenameItem(item.Get(), leaf.c_str(), nullptr)
                  : op == 6 ? op66->MoveItem(item.Get(), destination.Get(), nullptr, nullptr)
                            : op66->DeleteItem(item.Get(), nullptr);
        if (FAILED(hr))
            return false;
    }
    BOOL stopped = TRUE;
    return SUCCEEDED(op66->PerformOperations()) && SUCCEEDED(op66->GetAnyOperationsAborted(&stopped)) &&
           !stopped;
}
void closeFileMenu() {
    rename66 = false;
    fileMenuDown = -1;
    animate(actionOpen, 0, .17f, 1);
}
void openFileMenu(int i, P p) {
    if (!fileAt(i))
        return;
    selected = fileMenuIndex = i;
    over = -1;
    menuPoint = p;
    rename66 = false;
    if (!pickedFiles66.contains(fileAt(i)->path))
        pickedFiles66.clear();
    actionOpen.set(0);
    animate(actionOpen, 1, .315f, 4);
}
Box actionsBox() const {
    auto b = spotBox();
    float h = rename66 ? 146.f : 253.f;
    float top = quick ? 70.f : b.top + 8;
    return centered(clamp(menuPoint.x, b.left + 188, b.right - 188),
                    clamp(menuPoint.y + 56, top + h * .5f, max(top + h * .5f, b.bottom - h * .5f - 9)), 354,
                    h);
}
Box actionCell(int j) const {
    auto b = actionsBox();
    return centered(b.left + 93 + 168 * (j % 2), b.top + (rename66 ? 115.f : 61 + 41.f * (j / 2)), 163, 37);
}
int fileMenuHit(P p) const {
    for (int i = 0; i < (rename66 ? 2 : 10); i++)
        if (inside(actionCell(i), p))
            return i;
    return -1;
}
void fileAction(int op) {
    int i = fileMenuIndex;
    auto paths = actionPaths(i);
    if (paths.empty()) {
        closeFileMenu();
        return;
    }
    auto first = paths.front();
    if(op>=8){closeFileMenu();if(op==8)addShelf90(paths);else action90(802);return;}
    if (op == 5 && !rename66) {
        if (paths.size() != 1)
            return;
        renameValue = fs::path(first).filename().wstring();
        renameAll = true;
        rename66 = true;
        fileMenuDown = -1;
        return;
    }
    if (op == 5 && !validLeaf(renameValue)) {
        notice(L"文件名无效");
        return;
    }
    closeFileMenu();
    if (op == 4) {
        bool remove = all_of(paths.begin(), paths.end(), [&](auto &path) { return starred66(path); });
        for (auto &path : paths) {
            erase(fileStars, path);
            if (!remove)
                fileStars.insert(fileStars.begin(), path);
        }
        if (fileStars.size() > 512)
            fileStars.resize(512);
        saveSearchView();
        notice(remove ? L"已取消收藏" : L"已收藏，输入 @收藏 查看");
        if (query == L"@收藏" || query.empty())
            search();
        return;
    }
    if (test)
        return;
    for (auto &path : paths)
        if (!validTarget66(path, op >= 5)) {
            notice(L"文件已移动或此操作不可用");
            return;
        }
    if (op == 0) {
        auto obj = data66(paths);
        notice(obj && SUCCEEDED(OleSetClipboard(obj.Get())) && SUCCEEDED(OleFlushClipboard())
                   ? L"已复制文件"
                   : L"无法复制文件");
    } else if (op == 1) {
        wstring text;
        for (auto &v : paths) {
            if (!text.empty())
                text += L"\r\n";
            text += v;
        }
        launchExtra({text, L"", L"", 0});
    } else if (op == 2) {
        if (paths.size() != 1 || finder::category(lower(first)) != finder::Picture || copyImageJob.valid()) {
            notice(L"请选择一张图片");
            return;
        }
        copyImageJob = async(launch::async, preview::clipboardImage, first);
        SetTimer(win, 97, 60, nullptr);
    } else if (op == 3)
        quickAction(VK_RETURN, i);
    else {
        menu = true;
        releaseMedia();
        bool ok = changeFiles66(paths, op, renameValue);
        menu = false;
        pickedFiles66.clear();
        notice(ok ? L"操作完成" : L"操作已取消或未全部完成");
        search();
    }
}
void paintFileMenu() {
    if (!actionOpen.to && !actionOpen.active(t))
        return;
    auto e = fileAt(fileMenuIndex);
    if (!e)
        return;
    auto b = actionsBox();
    float v = actionOpen.value(t), a = clamp1(v);
    Mat old;
    r.dc->GetTransform(&old);
    r.dc->SetTransform(Mat::Scale(.92f + .08f * v, .92f + .08f * v, menuPoint) * old);
    for (int i = 1; i <= 9; i++)
        r.roundBox(RectF(b.left - i, b.top - i * .4f, b.right + i, b.bottom + i * 1.35f), 22 + i, 0x030918,
                   .055f * a);
    auto &glass = r.liquid.fileLens.art;
    if (glass)
        r.dc->DrawBitmap(glass.Get(), b, a);
    r.gradient(b, 22, 0x263954, 0x0c172d, (glass ? .49f : .965f) * a, (glass ? .73f : .982f) * a, true);
    if (!rename66) {
        r.line(b.left + 19, b.top + 40, b.right - 19, b.top + 40, 1, .17f * a);
        r.line(b.left + 177, b.top + 51, b.left + 177, b.bottom - 18, 1, .1f * a);
    }
    r.gradient(b, 22, 0xffffff, 0x87caff, .11f * a, .025f * a);
    r.roundBox(b, 22, 0xffffff, .38f * a, 1);
    auto n = actionPaths(fileMenuIndex).size();
    r.caption(rename66 ? L"重命名"
              : n > 1  ? L"已选 " + to_wstring(n) + L" 项"
                       : e->title,
              b.left + 20, b.top + 23, 314, 14, .8f * a, 510, 0xffffff, -1);
    if (rename66) {
        r.roundBox(centered(b.left + 177, b.top + 63, 322, 39), 12, renameAll ? accent() : 0x080e18,
                   .69f * a);
        r.caption(renameValue + composition + L"│", b.left + 25, b.top + 63, 296, 16, a, 470, 0xffffff, -1);
    }
    const wchar_t *labels[] = {L"复制文件", L"复制路径", L"复制图片", L"打开位置",
                               L"收藏",     L"重命名",   L"移动到…",  L"移到回收站", L"加入中转站",L"打开中转站"};
    const wchar_t icons[] = {0xe8c8, 0xe71b, 0xeb9f, 0xe8b7, 0xe734, 0xe8ac, 0xe8de, 0xe74d, 0xe710,0xe8b7};
    for (int j = 0; j < (rename66 ? 2 : 10); j++) {
        auto cell = actionCell(j);
        float y = Chrome::midY(cell);
        bool disabled = !rename66 && ((n > 1 && (j == 2 || j == 3 || j == 5)) ||
                                      (j == 2 && finder::category(lower(e->path)) != finder::Picture));
        if (!disabled && (inside(cell, mouse) || fileMenuDown == j || rename66))
            r.roundBox(cell, 12, rename66 && j == 1 ? accent() : 0xffffff,
                       (fileMenuDown == j     ? .27f
                        : inside(cell, mouse) ? .17f
                        : rename66 && j == 1  ? .88f
                                              : .07f) *
                           a);
        float fade = disabled ? .34f * a : a;
        if (!rename66)
            r.symbol(icons[j], cell.left + 23, y, 16, fade, j == 7 ? 0xffadab : 0xe3efff);
        auto label = rename66                                 ? (j ? L"保存" : L"取消")
                     : j == 4 && n == 1 && starred66(e->path) ? L"取消收藏"
                                                              : labels[j];
        r.caption(label, cell.left + 45, y, 115, 15, fade, 510, j == 7 ? 0xffbfbd : 0xffffff, -1);
    }
    r.dc->SetTransform(old);
}
