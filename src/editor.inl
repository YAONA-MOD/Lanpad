IconPixels sourceArt;
glass::Recipe recipe;
vector<UINT32> design;
Bitmap iconPreview;
Motion adjust;
void redrawIcon() {
    design = glass::compose(sourceArt, recipe);
    iconPreview = r.upload(design);
    adjust.set(reduced ? 1 : .954f);
    animate(adjust, 1, .23f, 4);
}
void editIcon(wstring k, IconPixels art) {
    if (art.extent() < 8) {
        notice(L"未能读取图标，请选择本地图片");
        return;
    }
    beginChrome(Pop::Editor, {cx(), cy()});
    ui.frame = centered(cx(), cy(), 432, 568);
    ui.key = k;
    ui.lowResolution = art.extent() < 96;
    sourceArt = move(art);
    recipe = {};
    redrawIcon();
}
void editCurrent(wstring key) {
    IconPixels src;
    error_code ec;
    if (fs::exists(glass::custom(cat.apps.at(key)), ec)) {
        src.pixels = Renderer::decode(cat.apps.at(key), 0);
        if (src.pixels.size() == 65536) {
            src.w = src.h = 256;
            src.measure();
        }
    }
    if (!src.extent())
        src = extractArt(cat.apps.at(key));
    editIcon(key, move(src));
}
void paintEditor() {
    float a = chromeAlpha(ui.open);
    r.caption(L"编辑图标", 27, 37, 231, 22, a, 600, 0xffffff, -1);
    r.caption(L"重置", 379, 37, 64, 15, a, 500, 0xc1e6ff);
    float s = 124 * adjust.value(t);
    for (int j = 0; j < 9; j++)
        r.circle(216, 139, 69 + j * 5, .023f * a, 0, accent());
    r.dc->DrawBitmap(r.shadow.Get(), centered(216, 145, s * 1.43f, s * 1.43f), a * .45f);
    if (iconPreview)
        r.dc->DrawBitmap(iconPreview.Get(), centered(216, 137, s, s), a);
    r.caption(cat.name(ui.key), 216, 221, 389, 16, a, 500);
    int values[] = {recipe.zoom, recipe.dx, recipe.dy, recipe.radius};
    const wchar_t *titles[] = {L"图案大小", L"水平位置", L"垂直位置", L"圆角"};
    for (int i = 0; i < 4; i++) {
        float y = 266 + 40.f * i;
        r.caption(titles[i], 29, y, 190, 15, a * .92f, 450, 0xffffff, -1);
        r.roundBox(centered(323, y, 162, 33), 11, 0x051128, a * .24f);
        r.caption(to_wstring(values[i]) + L"%", 323, y, 70, 15, a, 550);
        for (int j = 0; j < 2; j++) {
            int id = 80 + 2 * i + j;
            float x = j ? 383.f : 263.f;
            if (ui.hover == id)
                r.roundBox(centered(x, y, 39, 30), 10, 0xffffff, .14f * a);
            r.symbol(j ? 0xe710 : 0xe738, x, y + downAmount(id), 14, a);
        }
    }
    r.caption(L"底色", 29, 432, 127, 15, a, 450, 0xffffff, -1);
    constexpr UINT palette[] = {0xf2f6ff, 0x152338, 0x3d88ed, 0x875ee6, 0x14ac97, 0xf27865};
    for (int i = 0; i < 6; i++) {
        float x = 201 + 38 * i;
        r.circle(x, 432, 12, a, 0, palette[i]);
        r.circle(x, 432, 12, a * .32f, .75f);
        if (recipe.color == i)
            r.circle(x, 432, 15, a, 1.65f);
    }
    r.caption(L"本地 AI 超分", 29, 475, 155, 15, a, 450, 0xffffff, -1);
    r.caption(ui.lowResolution ? (recipe.ai ? L"已启用 2×" : L"点此开启") : L"原图已足够清晰", 398, 475, 190,
              14, a * (ui.lowResolution ? 1.f : .59f), 500, 0xc1e6ff, 1);
    for (int i = 0; i < 2; i++) {
        float x = i ? 312.f : 120.f;
        auto b = centered(x, 526, 182, 41);
        r.roundBox(b, 14, i ? accentDark() : 0xffffff, (i ? .93f : .13f) * a);
        if (ui.hover == 90 + i)
            r.roundBox(b, 14, 0xffffff, .11f * a);
        r.roundBox(b, 14, 0xffffff, .21f * a, .9f);
        r.caption(i ? L"保存" : L"取消", x, 526 + downAmount(90 + i), 154, 16, a, 550);
    }
    if (ui.keyFocus) {
        auto b = ui.bounds(ui.keyFocus);
        focusRect(ui.keyFocus,
                  Chrome::local({0, 0, 0, 0}, b.left - ui.frame.left, b.top - ui.frame.top, Chrome::w(b),
                                Chrome::h(b)),
                  12, a);
    }
}
void iconAction(int id) {
    if (id == 91) {
        if (!test && !glass::write(cat.apps.at(ui.key), design, true)) {
            notice(L"图标保存失败");
            return;
        }
        generation++;
        r.icons.erase(cat.name(ui.key));
        r.blurReady = false;
        needsLayer = true;
        closeChrome();
        return;
    }
    if (id == 88)
        recipe = {};
    if (id == 89 && ui.lowResolution)
        recipe.ai = !recipe.ai;
    if (id >= 20 && id < 26)
        recipe.color = id - 20;
    if (id >= 80 && id < 88) {
        int j = (id - 80) / 2, dir = id % 2 ? 1 : -1;
        if (j == 0)
            recipe.zoom = clamp(recipe.zoom + 5 * dir, 50, 160);
        if (j == 1)
            recipe.dx = clamp(recipe.dx + 2 * dir, -30, 30);
        if (j == 2)
            recipe.dy = clamp(recipe.dy + 2 * dir, -30, 30);
        if (j == 3)
            recipe.radius = clamp(recipe.radius + 2 * dir, 0, 50);
    }
    redrawIcon();
}
int importSet(const fs::path &root) {
    map<wstring, fs::path> paths;
    error_code ec;
    int count = 0;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec; it.increment(ec)) {
        auto p = it->path();
        auto ext = lower(p.extension().wstring());
        if ((ext == L".png" || ext == L".ico") && it->is_regular_file(ec))
            paths[lower(p.stem().wstring())] = p;
    }
    for (auto &[k, app] : cat.apps) {
        auto id = lower(app.name);
        if (paths.contains(id) && r.importIcon(app, paths.at(id).c_str())) {
            count++;
            r.icons.erase(app.name);
        }
    }
    generation++;
    r.blurReady = false;
    needsLayer = true;
    return count;
}
int setSlot = 1;
vector<Bitmap> packPreview;
array<int, 4> packCounts{};
void inspectPack() {
    packPreview.clear();
    int count = 0;
    for (auto &[key, app] : cat.apps) {
        error_code ec;
        auto path = glass::setPath(app, setSlot);
        if (excluded(key) || fs::file_size(path, ec) != 256 * 256 * 4)
            continue;
        count++;
        if (packPreview.size() < 6) {
            vector<UINT32> v(65536);
            ifstream f(path, ios::binary);
            if (f.read((char *)v.data(), v.size() * 4))
                packPreview.push_back(r.upload(v));
        }
    }
    packCounts[setSlot] = count;
}
void selectPack(int slot) {
    if (!test && !atomicWrite(dataDir / L"active-pack.txt", to_wstring(slot))) {
        notice(L"未能保存图标包选择");
        return;
    }
    glass::currentSet = slot;
    generation++;
    r.icons.clear();
    r.atlas.clear();
    invalidateLayer();
}
int addPack(const fs::path &root) {
    error_code ec;
    map<wstring, fs::path> paths;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec; it.increment(ec)) {
        auto file = it->path();
        auto ext = lower(file.extension().wstring());
        if ((ext == L".ico" || ext == L".png") && it->is_regular_file(ec) && !it->is_symlink(ec))
            paths[lower(file.stem().wstring())] = file;
    }
    int count = 0;
    for (auto &[k, a] : cat.apps) {
        auto f = paths.find(lower(a.name));
        if (f == paths.end())
            continue;
        IconPixels img;
        if (!r.readArtwork(f->second.c_str(), img))
            continue;
        trimMatte(img);
        if (img.extent() >= 8 && glass::storePixels(glass::setPath(a, setSlot), glass::finish(img)))
            count++;
    }
    if (count && glass::currentSet == setSlot)
        selectPack(setSlot);
    inspectPack();
    return count;
}
void iconPack() {
    if (test)
        return;
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker))))
        return;
    picker->SetTitle(L"将同名 PNG 或 ICO 添加到当前图标包");
    picker->SetOkButtonLabel(L"导入同名图标");
    picker->SetOptions(FOS_FORCEFILESYSTEM | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    menu = true;
    SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    auto result = picker->Show(win);
    SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    menu = false;
    ComPtr<IShellItem> folderItem;
    PWSTR path = nullptr;
    if (SUCCEEDED(result) && SUCCEEDED(picker->GetResult(&folderItem)) &&
        SUCCEEDED(folderItem->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        int n = addPack(path);
        CoTaskMemFree(path);
        t = now();
        notice(n ? L"已更新 " + to_wstring(n) + L" 个图标" : L"没有同名的 PNG 或 ICO 文件");
    }
    t = now();
    invalidateLayer();
}
