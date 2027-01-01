// 主屏沿用已有配置。副屏只覆盖外观和排序，新应用、路径、图标数据共享。
wstring profile;
wstring layoutFile() const { return profile + L"order.tsv"; }
wstring previousFile() const { return profile + L"order.previous.tsv"; }
wstring prefFile() const { return profile + L"prefs.txt"; }
static wstring screenId(const MONITORINFOEXW &mi) {
    if (mi.dwFlags & MONITORINFOF_PRIMARY)
        return {};
    wstring id = mi.szDevice;
    erase_if(id, [](wchar_t c) { return !iswalnum(c); });
    return L"screen-" + id + L"-";
}
void useMonitor(HMONITOR mon) {
    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi))
        return;
    auto id = screenId(mi);
    if (profile == id)
        return;
    profile = id;
    auto file = layoutFile();
    if (lines(dataDir / file).empty() && lines(dataDir / previousFile()).empty())
        file = L"order.tsv";
    Catalog old;
    old.load(file);
    for (auto &[k, a] : cat.apps)
        if (!old.apps.contains(k))
            old.root.push_back(k);
    cat.groups = move(old.groups);
    cat.root = move(old.root);
    applyFilters();
    committed = {cat.root, cat.groups};
    history.clear();
    auto pinned = output;
    prefs(false);
    output = pinned;
    generation++;
    reset();
    clearThumb();
    r = Renderer{};
}
void rebuildGraphics(bool fallback = false) {
    auto w = r.width, h = r.height;
    if (!w || !h)
        return;
    generation++;
    iconPreview.Reset();
    packPreview.clear();
    clearThumb();
    r = Renderer{};
    r.init(win, w, h, fallback, activeScreen);
    r.theme = theme;
    r.wallpaper(wallStyle());
    if (ui.editingIcon())
        iconPreview = r.upload(design);
    if (ui.settings() && hub == 18)
        inspectPack();
    needsLayer = true;
    r.blurReady = false;
}
static bool deviceError(HRESULT hr) {
    return hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ||
           hr == DXGI_ERROR_DEVICE_HUNG || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
}
void draw() {
    try {
        drawFrame();
        if (visible && !test)
            perf.presented(now());
    } catch (HRESULT e) {
        if (!deviceError(e))
            throw;
        try {
            rebuildGraphics();
            drawFrame();
        } catch (HRESULT) {
            rebuildGraphics(true);
            drawFrame();
        }
    }
}
HANDLE lowMemory77 = nullptr;
bool pressureHandled77 = false, standby77 = false;
LensPass::Programs programs;
ComPtr<IDCompositionDevice> composition90;
double lastWake77 = -1;
int previousIdle77 = -1;
// Rebind at most 48 existing icon textures, without a CPU readback. The
// generation also changes on icon pack, catalog and per-monitor layout changes.
map<wstring, ComPtr<IDXGISurface>> restingIcons;
unsigned restingGeneration = 0;
void forgetDevice() {
    restingIcons.clear();
    composition90.Reset();
    programs = {};
    restingWall = {};
    parked.Reset();
}
void expireGraphics() {
    if (visible || desktopBar || !parked)
        return;
    forgetDevice();
    engine60.retireCache(true);
    releaseIdlePages();
}
void releasePressure77() {
    pressureHandled77 = true;
    standby();
    if (r.dc)
        deepIdle();
    forgetDevice();
    engine60.retireCache(true);
}
void idleSoon() {
    if (!win || test)
        return;
    KillTimer(win, 67);
    if (!opt[Energy]) {
        KillTimer(win, 66);
        return;
    }
    SetTimer(win, 66, memoryTight() ? 1800 : fileMode == 0 ? 4500 : fileMode == 2 ? 30000 : 11000, nullptr);
}
bool memoryTight() const {
    MEMORYSTATUSEX m = {sizeof(m)};
    return pressureHandled77 || (GlobalMemoryStatusEx(&m) && (m.dwMemoryLoad >= 85 || m.ullAvailPhys < (1024ULL << 20)));
}
Renderer::RestingWall restingWall;
void restoreBackground() {
    r.theme = theme;
    r.wallpaper(quick && wallStyle() == 3 ? 1 : wallStyle(), parked.Get() == r.gpu.Get() ? &restingWall : nullptr);
    if (generation == restingGeneration && parked && parked.Get() == r.gpu.Get() && !quick) {
        auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, r.fmt());
        r.iconStyle = iconMode;
        for (auto &[name, surface] : restingIcons) {
            Bitmap bitmap;
            if (SUCCEEDED(r.dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap)))
                r.icons.emplace(name, move(bitmap));
        }
    }
    forgetDevice();
}
void standby() {
    if (visible || desktopBar || test || !opt[Energy])
        return;
    if (preparing.valid() || !ready.empty() || glass::busy) {
        idleSoon();
        return;
    }
    releaseSearchView();
    index.terms.clear();
    standby77 = true;
    engine60.retireCache(memoryTight() || fileMode != 2);
    if (!r.dc) {
        if (memoryTight()) {
            forgetDevice();
        }
        releaseIdlePages();
        return;
    }
    r.trim();
    ComPtr<IDXGIDevice3> dx;
    if (SUCCEEDED(r.gpu.As(&dx)))
        dx->Trim();
    // 短时休眠保留设备，避免重复加载驱动。低内存时立即转为深度空闲。
    if (memoryTight()) {
        deepIdle();
        return;
    }
    SetTimer(win, 67, fileMode == 0 ? 11000 : fileMode == 2 ? 90000 : 31000, nullptr);
}
ComPtr<ID3D11Device> parked;
void deepIdle() {
    if (visible || desktopBar || test || !r.dc)
        return;
    if (preparing.valid() || !ready.empty() || glass::busy) {
        idleSoon();
        return;
    }
    generation++;
    sourceArt = {};
    decltype(design)().swap(design);
    iconPreview.Reset();
    forgetDevice();
    if (fileMode && !memoryTight()) {
        programs = {r.liquid.vs, r.liquid.ps, r.software};
        restingGeneration = generation;
        if (!r.software && r.iconStyle == iconMode && r.radiusPC == opt[Roundness] && r.theme == theme) {
            for (auto &[name, art] : r.icons) {
                if (restingIcons.size() >= 48)
                    break;
                ComPtr<IDXGISurface> surface;
                if (art && art->GetPixelSize().width == 256 && SUCCEEDED(art->GetSurface(&surface)))
                    restingIcons.emplace(name, move(surface));
            }
        }
        if (win)
            SetTimer(win, 98, fileMode == 2 ? 240000 : 60000, nullptr);
        // Retain the composition connection, never its window or back buffers.
        if(r.comp && !r.software) composition90=r.comp;
        parked = r.gpu;
        restingWall = r.saveWall();
    }
    ReadyIcons().swap(ready);
    if (restingWall.surface || !parked) {
        vector<UINT32>().swap(Renderer::wallpaperCache().rgba);
        vector<UINT32>().swap(Renderer::silkPixels());
    }
    clearThumb();
    packPreview.clear();
    r.dc->SetTarget(nullptr);
    r.resizeDC->SetTarget(nullptr);
    auto ctx = r.liquid.ctx;
    ctx->ClearState();
    ctx->Flush();
    r = Renderer{};
    ctx->ClearState();
    ctx->Flush();
    ctx.Reset();
    if (parked) {
        ComPtr<IDXGIDevice3> dx;
        if (SUCCEEDED(parked.As(&dx)))
            dx->Trim();
    }
    releaseIdlePages();
}
void releaseIdlePages() {
    index.terms.clear();
    CoFreeUnusedLibrariesEx(0, 0);
    HEAP_OPTIMIZE_RESOURCES_INFORMATION heapOptions = {HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    HeapSetInformation(nullptr, HeapOptimizeResources, &heapOptions, sizeof(heapOptions));
    // 在后台空闲时交还可回收的驻留页。
    EmptyWorkingSet(GetCurrentProcess());
}
