shared_ptr<finder::Store> files60;
finder::Service engine60;
bool diskSearch = true, linkEverything = false, autoVideo = true, filePending = false, galleryMode = true;
int fileMode = 1;
bool anticipate = false;
bool canPredict() const { return anticipate && fileMode && !memoryTight(); }
uint64_t fileTicket = 0, fileRevision = 0, fileTotal = 0;
size_t fileLimit = 512;
Keys baseResults;
unordered_map<wstring, finder::Hit> metadata;
double fileMillis = -1;
bool externalHits = false;
void restartFiles(bool rebuild = false) {
    if (test || !win)
        return;
    fileTicket = engine60.submit({}, L"", 0, false, 0);
    filePending = false;
    if (files60)
        files60->builder.request_stop();
    files60.reset();
    finder::Scope scope;
    auto local = removal::known(FOLDERID_LocalAppData);
    if (!local.empty()) {
        error_code ec;
        auto dir = fs::path(local) / L"Lanpad" / L"FileSearch";
        fs::create_directories(dir, ec);
        if (!ec)
            scope.cache = dir / L"names-v6.bin";
    }
    if (diskSearch && sources.drives) {
        scope.roots = library::volumes::roots();
        scope.omitted = sources.omitted;
        scope.omitted.push_back(home.wstring());
        scope.omitted.push_back(dataDir.wstring());
        files60 = make_shared<finder::Store>();
        files60->owner = win;
        files60->foreground = visible;
        files60->paused = pausedWalk;
        files60->start(move(scope), fileMode, rebuild);
    } else if (!scope.cache.empty()) {
        DeleteFileW(scope.cache.c_str());
        DeleteFileW((scope.cache.wstring() + L".tmp").c_str());
    }
    if (searching() && !query.empty())
        search();
}
void startFiles() {
    loadSearchView();
    auto data = lines(dataDir / L"finder.cfg");
    if (!data.empty()) {
        wistringstream in(data.front());
        in >> diskSearch >> fileMode >> linkEverything >> autoVideo;
        if (!(in >> anticipate))
            anticipate = false;
        fileMode = clamp(fileMode, 0, 2);
    }
    engine60.start(win);
    restartFiles();
    if (visible)
        SetTimer(win, 95, 850, nullptr);
}
void sendFiles() {
    if (!files60 || !finder::Query(query, resultGroup).valid)
        return;
    fileRevision = files60->revision.load();
    fileTicket = engine60.submit(files60, query, resultGroup, linkEverything, fileLimit, index.recentFiles);
    filePending = true;
}
void pollFiles() {
    if (!visible) {
        if (mediaJob.valid() && mediaJob.wait_for(chrono::seconds(0)) == future_status::ready)
            mediaJob.get();
        if (miniJob.valid() && miniJob.wait_for(chrono::seconds(0)) == future_status::ready)
            miniJob.get();
        if (vectorJob.valid() && vectorJob.wait_for(chrono::seconds(0)) == future_status::ready)
            vectorJob.get();
        if (win && !mediaJob.valid() && !miniJob.valid() && !vectorJob.valid())
            KillTimer(win, 95);
        return;
    }
    if (ui.settings() && (hub == 28 || hub == 29))
        wakeUntil = max(wakeUntil, t + .03);
    if (actionOpen.to || !files60 || filePending || !searching() || query.empty() || !photoPath.empty() ||
        captured || ui.active())
        return;
    if (fileTotal > results.size() && currentSpot() * 8 + 16 >= results.size() && fileLimit < 65536) {
        fileLimit *= 2;
        sendFiles();
    } else if (fileRevision != files60->revision)
        sendFiles();
}
static wchar_t fileGlyph(finder::Type type) {
    return type == finder::Picture  ? 0xeb9f
           : type == finder::Video  ? 0xe714
           : type == finder::Audio  ? 0xe8d6
           : type == finder::Folder ? 0xe8b7
                                    : 0xe8a5;
}
void receiveFiles() {
    auto a = engine60.take();
    if (!a || a->ticket != fileTicket || !filePending)
        return;
    filePending = false;
    if (actionOpen.to || !searching() || !photoPath.empty() || captured || inFolder()) {
        fileRevision = UINT64_MAX;
        return;
    }
    if (!results.empty() && !metadata.empty())
        rememberRows();
    rowsTime = t;
    auto keep = selected >= 0 && selected < int(results.size()) ? results[selected] : wstring();
    auto oldPage = currentSpot();
    for (auto &[key, h] : metadata)
        index.extra.erase(key);
    metadata.clear();
    results = baseResults;
    fileTotal = baseResults.size() + a->total;
    fileMillis = a->ms;
    externalHits = a->external;
    for (auto &h : a->hits) {
        auto k = L"\x1f"
                 L"file:" +
                 h.path;
        index.extra[k] = {fs::path(h.path).filename().wstring(), finder::label(h.type), h.path,
                          fileGlyph(h.type)};
        results.push_back(k);
        metadata.emplace(move(k), move(h));
    }
    if (query == L"ps" || query == L"ae" || query == L"pr" || query == L"bl" || query == L"ai") {
        auto split = results.begin() + baseResults.size();
        auto recentRank = [&](const wstring &key) {
            auto &hit = metadata.at(key);
            if (hit.rank < 420000)
                return 9999;
            auto it = find(index.recentFiles.begin(), index.recentFiles.end(), hit.path);
            return it == index.recentFiles.end() ? 999 : int(it - index.recentFiles.begin());
        };
        stable_sort(split, results.end(), [&](auto &l, auto &b) { return recentRank(l) < recentRank(b); });
        auto end = find_if(split, results.end(), [&](auto &k) { return recentRank(k) == 9999; });
        if (!baseResults.empty())
            rotate(results.begin() + 1, split, end);
    }
    auto it = find(results.begin(), results.end(), keep);
    int offset = min(oldPage, max(0, (int(results.size()) - 1) / 8)) * 8;
    selected = results.empty() ? -1 : it == results.end() ? offset : int(it - results.begin());
    page.set(float(max(0, selected) / 8));
    over = -1;
    fitQuick();
    needsLayer = true;
    r.blurReady = false;
    wakeUntil = max(wakeUntil, t + .45);
}
void releaseSearchView() {
    // No result points into these containers across a close. Preserve the catalog, stars and queries.
    index.extra.clear();
    Keys().swap(baseResults);
    Keys().swap(results);
    decltype(metadata)().swap(metadata);
    decltype(minis)().swap(minis);
    pickedFiles66.clear();
    query.clear();
    previousQuery.clear();
    positionText(0);
}
void cancelFiles() {
    if (files60)
        fileTicket = engine60.submit({}, L"", 0, false, 0);
    filePending = false;
    fileMillis = -1;
    fileTotal = 0;
    fileLimit = 512;
    baseResults.clear();
    metadata.clear();
}
struct Loaded60 {
    preview::Content content;
    shared_ptr<preview::Player> player;
    int page = 0;
    bool startMuted = false;
};
Loaded60 mediaData;
future<Loaded60> mediaJob;
future<Thumb> miniJob;
unordered_map<wstring, Bitmap> minis;
Bitmap photoArt, videoArt;
ComPtr<IDXGISurface> surface60;
bool frameReady = false, skipSpace = false, keyboardFile = false, mediaDrag = false;
wstring photoPath;
Motion sideOpen, photoShow, zoom60, artShow;
P pan60 = {}, grab60 = {};
Motion orbit90;
int pdfPage = 0, lineTop = 0, frameIndex = -1;
double nextImage = 0;
void releaseMedia() {
    if (mediaData.player)
        mediaData.player->stop();
    mediaData = {};
    vectorTarget = 0;
    surface60.Reset();
    videoArt.Reset();
    photoArt.Reset();
    frameReady = false;
    pdfPage = lineTop = 0;orbit90.set(.4f);
    frameIndex = -1;
    zoom60.set(1);
    pan60 = {};
    mediaDrag = false;
}
void clearThumb() {
    releaseMedia();
    priorImage.Reset();
    transitionImage.Reset();
    rowMemory.clear();
    oldRows.clear();
    photoPath.clear();
    previewPath.clear();
    minis.clear();
    photoShow.set(0);
    sideOpen.set(0);
    keyboardFile = false;
}
bool galleryOn() const { return galleryMode && resultGroup >= 5 && !query.empty() && photoPath.empty(); }
Box tileBox(int i) const {
    float h = 180.f, top = spotBox().top + 61;
    if (layout66 == 2) {
        auto ratio = [&](int k) {
            auto item = fileAt(currentSpot() * 8 + k);
            if (!item)
                return 1.f;
            auto it = minis.find(item->path);
            if (it == minis.end() || !it->second)
                return 1.f;
            auto sz = it->second->GetSize();
            return clamp(sz.height / max(1.f, sz.width), .54f, 1.8f);
        };
        float first = ratio(i % 4), second = ratio(i % 4 + 4);
        float split = clamp(360 * first / (first + second) + (i % 2 ? -14 : 14), 125.f, 235.f);
        if (i >= 4) {
            top += split + 12;
            h = 360 - split;
        } else
            h = split;
    } else if (i >= 4)
        top += 192;
    float width = quick && attached96 ? (736 - 2 * notch::Layout::inset - 3 * 12) / 4 : 162.f;
    return centered(cx() + (width + 12) * (i % 4 - 1.5f), top + h / 2, width, h);
}
int previewIndex() const {
    int base = currentSpot() * 8;
    return selected >= base && selected < base + 8 ? selected : base;
}
const lookup::Extra *fileAt(int n) const {
    if (n < 0 || n >= int(results.size()))
        return nullptr;
    auto it = index.extra.find(results[n]);
    if (it == index.extra.end() || it->second.path.empty() || !fs::path(it->second.path).is_absolute() ||
        PathIsUNCW(it->second.path.c_str()))
        return nullptr;
    return &it->second;
}
bool solo60() const { return galleryOn() && results.size() == 1 && fileAt(0); }
bool sidePanel() const { return photoPath.empty() && !previewPath.empty() && !solo60(); }
Box outerSpot() const {
    auto b = spotBox();
    b.right += 384 * clamp(sideOpen.value(t), 0.f, 1.026f);
    return b;
}
void togglePhoto() {
    zoom60.set(1);
    pan60 = {};
    if (!photoPath.empty()) {
        priorImage.Reset();
        photoPath.clear();
        startFlight66(false);
        animate(photoShow, 0, .26f, 4);
        animate(sideOpen, solo60() ? 0.f : 1.f, .34f, 4);
    } else {
        int i = previewIndex();
        auto item = fileAt(i);
        if (!item)
            return;
        selected = i;
        startFlight66(true);
        photoPath = item->path;
        animate(sideOpen, 0, .32f, 4);
        photoShow.set(0);
        animate(photoShow, 1, .36f, 4);
    }
    fitQuick();
    wakeUntil = max(wakeUntil, t + .4);
}
void movePhoto(int d) {
    for (int i = selected + d; i >= 0 && i < int(results.size()); i += d)
        if (auto e = fileAt(i)) {
            priorImage = frameReady ? videoArt : photoArt;
            slideSign = d;
            swipe66.set(0);
            selected = i;
            over = -1;
            page.set(float(i / 8));
            photoPath = e->path;
            return;
        }
}
static Loaded60 load60(wstring path, finder::Type type, int page, bool still, bool play,
                       shared_ptr<finder::Store> db) {
    Loaded60 item;
    item.page = page;
    item.content.path = path;
    try {
        if (db && !db->scope.visible(path))
            return item;
        if (GetFileAttributesW(path.c_str()) & library::volumes::skip)
            return item;
        if (type == finder::Video || type == finder::Audio) {
            item.player = preview::open(path, type == finder::Video, false);
            item.startMuted = type == finder::Video && play && !still;
        }
        item.content = preview::load(path, page, type == finder::Folder, type == finder::Audio, still);
        if (type == finder::Picture || type == finder::Video)
            item.content.detail = preview::details(path, type == finder::Video);
        if (item.content.images.empty() && item.content.lines.empty() && item.content.mesh.empty() && type != finder::Folder &&
            type != finder::Audio && (!item.player || type != finder::Video || !play || still)) {
            auto img = thumbnail(path, true);
            if (!img.pixels.empty())
                item.content.images.push_back({unsigned(img.w), unsigned(img.h), move(img.pixels)});
        }
    } catch (...) {
    }
    return item;
}
void syncPreview() {
    if (mediaJob.valid() && mediaJob.wait_for(chrono::seconds(0)) == future_status::ready) {
        auto item = mediaJob.get();
        if (item.content.path == previewPath && item.page == pdfPage) {
            mediaData = move(item);
            if (priorImage)
                animate(swipe66, 1, .335f, 4);
            if (mediaData.player && mediaData.startMuted && opening.to)
                mediaData.player->toggle();
            frameIndex = -1;
            artShow.set(0);
            animate(artShow, 1, .29f, 4);
        }
    }
    if (miniJob.valid() && miniJob.wait_for(chrono::seconds(0)) == future_status::ready) {
        auto img = miniJob.get();
        // Keep current thumbnails resident while pruning older pages.
        if (minis.size() >= (fileMode == 0 || memoryTight() ? 9 : fileMode == 1 ? 16 : 24)) {
            int first = currentSpot() * 8;
            erase_if(minis, [&](auto &kv) {
                for (int i = first; i < first + 8; ++i)
                    if (auto e = fileAt(i); e && e->path == kv.first)
                        return false;
                return true;
            });
        }
        if (!img.path.empty() && searching() && (test || opening.to))
            minis[img.path] = img.pixels.empty() ? Bitmap{} : r.bitmap(img.w, img.h, img.pixels.data());
    }
    auto e = searching() && (!query.empty() || !photoPath.empty()) && !inFolder() && !desktopBar &&
                     !ui.active() && (test || opening.to)
                 ? fileAt(previewIndex())
                 : nullptr;
    auto path = e ? e->path : wstring{};
    if (path != previewPath) {
        releaseMedia();
        previewPath = path;
        previewStamp = t;
    }
    // search() may clear previewPath before an asynchronous reply restores the
    // same target. Reconcile height as well, even without a new spring.
    if (bool(sideOpen.to) != sidePanel() && !(filePending && !e && !query.empty())) {
        animate(sideOpen, sidePanel() ? 1.f : 0.f, .355f, 4);
        fitQuick();
    } else if (quick && !filePending && quickHeight.to != spotBox().bottom)
        fitQuick();
    if (!e) {
        if (win && !test && (miniJob.valid() || mediaJob.valid()))
            SetTimer(win, 96, 80, nullptr);
        return;
    }
    if (!test && mediaData.content.path != path && !mediaJob.valid() &&
        (t - previewStamp > .105 || !photoPath.empty())) {
        auto k = e->kind == L"文件夹" ? finder::Folder : finder::category(lower(path));
        mediaJob = async(launch::async, load60, path, k, pdfPage, reduced, autoVideo,
                         metadata.contains(results[previewIndex()]) ? files60 : nullptr);
    }
    // A single, low-priority thumbnail request may run after the visible page.
    // Video uses a shell poster only. Never start a neighbouring player.
    if (!test && !filePending && !miniJob.valid() && !mediaJob.valid() &&
        t - previewStamp > .18 && canPredict()) {
        int first = currentSpot() * 8;
        bool readyPage = true;
        for (int i = first; i < first + 8; ++i)
            if (auto item = fileAt(i); item && !minis.contains(item->path))
                readyPage = false;
        if (readyPage)
            for (int i : {first + 8, first - 1, first + 9, first - 2}) {
                auto item = fileAt(i);
                if (!item || minis.contains(item->path))
                    continue;
                auto type = finder::category(lower(item->path));
                if (type != finder::Picture && type != finder::Video)
                    continue;
                miniJob = async(launch::async, [path = item->path, db = files60] {
                    if ((db && !db->scope.visible(path)) ||
                        (GetFileAttributesW(path.c_str()) & library::volumes::skip))
                        return Thumb{path};
                    return thumbnail(path, false);
                });
                break;
            }
    }
    if (!test && (mediaData.content.path != path || miniJob.valid())) {
        if (t - previewStamp < .5)
            wakeUntil = max(wakeUntil, t + .035);
        else if (win)
            SetTimer(win, 96, 70, nullptr);
    }
    auto &c = mediaData.content;
    if (!c.images.empty() && (frameIndex < 0 || c.images.size() > 1 && t >= nextImage)) {
        frameIndex = (frameIndex + 1) % int(c.images.size());
        auto &img = c.images[frameIndex];
        if (!frameIndex)
            setTint(img);
        if(!frameIndex&&!img.pixels.empty()){
            for(int j=0;j<6;j++)c.palette.push_back(img.pixels[img.pixels.size()*(j*2+1)/12]);
        }
        photoArt = r.bitmap(img.w, img.h, img.pixels.data());
        nextImage = t + (frameIndex < int(c.delays.size()) ? c.delays[frameIndex] * .001 : .10);
        if (c.images.size() == 1)
            c.images.clear();
    }
    vectorZoom66();
    if (c.images.size() > 1 && win)
        SetTimer(win, 96, UINT(clamp((nextImage - t) * 1000., 10., 2000.)), nullptr);
}
void videoImage(preview::Status s) {
    if (!s.width || !s.height || s.error)
        return;
    if (!surface60) {
        float ratio = min(1.f, 1280.f / max(s.width, s.height));
        D3D11_TEXTURE2D_DESC desc = {max(1u, UINT(s.width * ratio)),
                                     max(1u, UINT(s.height * ratio)),
                                     1,
                                     1,
                                     DXGI_FORMAT_B8G8R8A8_UNORM,
                                     {1, 0},
                                     D3D11_USAGE_DEFAULT,
                                     D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET};
        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(r.gpu->CreateTexture2D(&desc, nullptr, &tex)) || FAILED(tex.As(&surface60)))
            return;
        auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        r.dc->CreateBitmapFromDxgiSurface(surface60.Get(), &props, &videoArt);
    }
    if (videoArt && mediaData.player->frame(surface60.Get()))
        frameReady = true;
}
static wstring clock60(double t) {
    wchar_t a[32];
    int n = max(0, int(t));
    swprintf_s(a, L"%d:%02d", n / 60, n % 60);
    return a;
}
Box mediaBox() const {
    auto b = spotBox();
    if (!photoPath.empty())
        return b;
    if (solo60() && quick && attached96)
        return RectF(b.left + notch::Layout::inset, b.top + 53, b.right - notch::Layout::inset, b.bottom - 60);
    if (solo60())
        return RectF(b.left + 5, b.top + 49, b.right - 5, b.bottom - 43);
    return RectF(b.right, quick ? quickTop : b.top, b.right + 384, b.bottom);
}
bool attachedPreview() const {
    return quick && attached96 && photoPath.empty();
}
Box previewSurface(Box b) const {
    if (!attachedPreview())
        return RectF(b.left + 9, b.top + 10, b.right - 10, b.bottom - 10);
    if (solo60())
        return b;
    constexpr float in = notch::Layout::inset;
    return RectF(b.left + in, b.top + in, b.right - in, b.bottom - in);
}
Box previewButton(Box b, int j) const {
    if (!attachedPreview())
        return centered(Chrome::midX(b) + (j - 1) * 110, b.bottom - 46, 102, 38);
    auto panel = previewSurface(b);
    constexpr float margin = 14, gap = notch::Layout::gap;
    // Keep the outside edges exact even when the width is not divisible by three.
    float left = panel.left + margin, right = panel.right - margin, bottom = panel.bottom - margin;
    float side = roundf((right - left - 2 * gap) / 3);
    if (j == 0)
        return RectF(left, bottom - 38, left + side, bottom);
    if (j == 2)
        return RectF(right - side, bottom - 38, right, bottom);
    return RectF(left + side + gap, bottom - 38, right - side - gap, bottom);
}
int previewButtonHit(Box b, P p) const {
    if (!attachedPreview())
        return p.x < Chrome::midX(b) - 55 ? 0 : p.x < Chrome::midX(b) + 55 ? 1 : 2;
    for (int j = 0; j < 3; ++j)
        if (notch::Layout::contains(previewButton(b, j), p, 14))
            return j;
    return -1;
}
Box canvas60() const {
    auto b = mediaBox();
    if (attachedPreview()) {
        auto panel = previewSurface(b);
        return RectF(panel.left + 14, panel.top + 74, panel.right - 14, panel.bottom - 136);
    }
    bool big = !photoPath.empty();
    return RectF(b.left + 23, b.top + (big ? 71 : 94), b.right - 23, b.bottom - (big ? 85 : 156));
}
// Fit a bitmap through a rounded mask without allocating an intermediate surface.
// A single uniform scale preserves proportions. Clamp the pan to the visible crop.
void drawMediaImage(const Bitmap &img, Box frame, float radius, float opacity, bool cover, float zoom,
                    P &pan) {
    auto size = img->GetSize();
    float w = frame.right - frame.left, h = frame.bottom - frame.top;
    if (w <= 0 || h <= 0 || !size.width || !size.height)
        return;
    float fit = min(w / size.width, h / size.height);
    float z = (cover ? max(w / size.width, h / size.height) : fit) * max(1.f, zoom);
    float dx = max(0.f, (size.width * z - w) * .5f), dy = max(0.f, (size.height * z - h) * .5f);
    pan.x = clamp(pan.x, -dx, dx);
    pan.y = clamp(pan.y, -dy, dy);
    auto rect =
        centered(Chrome::midX(frame) + pan.x, Chrome::midY(frame) + pan.y, size.width * z, size.height * z);
    ComPtr<ID2D1BitmapBrush1> fill;
    auto tiling = D2D1::BitmapBrushProperties1(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                               D2D1_INTERPOLATION_MODE_LINEAR);
    auto props =
        D2D1::BrushProperties(clamp1(opacity), Mat::Scale(z, z) * Mat::Translation(rect.left, rect.top));
    if (FAILED(r.dc->CreateBitmapBrush(img.Get(), &tiling, &props, &fill)))
        return;
    auto mask = cover ? frame
                      : RectF(max(frame.left, rect.left), max(frame.top, rect.top),
                              min(frame.right, rect.right), min(frame.bottom, rect.bottom));
    r.dc->FillRoundedRectangle(D2D1::RoundedRect(mask, radius, radius), fill.Get());
}
void paintPhoto(Box b) {
    bool big = !photoPath.empty();
    bool attached = attachedPreview();
    auto panel = previewSurface(b);
    float phase = big ? photoShow.value(t) : solo60() ? filter.value(t) : sideOpen.value(t);
    float a = clamp1(phase), x = (b.left + b.right) / 2, y = b.top, w = b.right - b.left;
    if (a < .02f)
        return;
    Mat save;
    r.dc->GetTransform(&save);
    auto origin60 = P{x, (b.top + b.bottom) * .5f};
    float scale = 1 - (1 - phase) * (big ? .10f : .045f);
    r.dc->SetTransform(Mat::Scale(scale, scale, origin60) * Mat::Translation(big ? 0 : 18 * (phase - 1), 0) *
                       save);
    if (!big) {
        if (!solo60())
            r.line(b.left, attached ? panel.top : y + 21, b.left, attached ? panel.bottom : b.bottom - 21,
                   1, .14f * a);
        r.roundBox(panel, attached ? notch::Layout::bandRadius : 23, 0xffffff, .043f * a);
    }
    auto &content = mediaData.content;
    float change = clamp1(ambientFade.value(t));
    if (photoArt && !big) {
        auto glowBox = attached ? panel : RectF(b.left + 5, b.top + 5, b.right - 5, b.bottom - 5);
        glow66(glowBox, previousTint, .39f * (1 - change) * a);
        glow66(glowBox, ambientColor, .39f * change * a);
        auto tintBox = attached ? panel : RectF(b.left + 12, b.top + 12, b.right - 12, b.bottom - 12);
        r.gradient(tintBox, attached ? notch::Layout::bandRadius : 21, ambientColor, 0x062446,
                   .085f * change * a, .028f * a, true);
    }
    auto player = mediaData.player;
    preview::Status status;
    auto file = fs::path(previewPath);
    if (player) {
        status = player->status();
        videoImage(status);
        if (!test && win && !status.error &&
            (status.playing || !status.length && t - previewStamp < 4 ||
             status.width && !frameReady && t - previewStamp < 2))
            SetTimer(win, 96, status.width ? 16 : 55, nullptr);
    }
    auto name = file.filename().wstring();
    auto art = canvas60();
    float mid = Chrome::midY(art), aw = art.right - art.left, ah = art.bottom - art.top;
    float alpha = a * clamp1(artShow.value(t));
    if (big) {
        r.caption(name, x, y + 35, w - 165, 18, a, 590);
        r.symbol(0xe72b, b.left + 38, y + 35, 19, a);
    } else if (attached) {
        r.symbol(0xe740, panel.right - 23, panel.top + 24, 18, .8f * a);
        r.caption(name, panel.left + 14, panel.top + 23, Chrome::w(panel) - 60, 18, a, 590, 0xffffff, -1);
        r.caption(file.parent_path().wstring(), panel.left + 14, panel.top + 50,
                  Chrome::w(panel) - 28, 13, .65f * a, 430, 0xffffff, -1);
    } else {
        r.symbol(0xe740, b.right - 39, y + 44, 18, .8f * a);
        r.caption(name, b.left + 27, y + 39, w - 88, 18, a, 590, 0xffffff, -1);
        r.caption(file.parent_path().wstring(), b.left + 27, y + 66, w - 59, 13, .65f * a, 430, 0xffffff, -1);
    }
    auto img = frameReady ? videoArt : photoArt;
    if (!img && !frameReady && !test) {
        auto it = minis.find(previewPath);
        auto kind = finder::category(lower(previewPath));
        if (it != minis.end() && (kind == finder::Picture || kind == finder::Video))
            img = it->second;
    }
    bool photo = img && !player && !content.pages;
    bool crop =
        photo && !big && !solo60() && finder::category(lower(file.filename().wstring())) == finder::Picture;
    if (!img || player)
        r.roundBox(art, 17, 0x07111f, .24f * a);
    if (priorImage && big) {
        float u = clamp1(swipe66.value(t));
        Box previous = art;
        previous.left -= slideSign * u * 64;
        previous.right -= slideSign * u * 64;
        P pan{};
        r.dc->PushAxisAlignedClip(art, D2D1_ANTIALIAS_MODE_ALIASED);
        drawMediaImage(priorImage, previous, 17, (1 - u) * a, false, 1, pan);
        r.dc->PopAxisAlignedClip();
        if (u >= 1)
            priorImage.Reset();
    }
    if(!content.mesh.empty()){
        float theta=orbit90.value(t),s=sinf(theta),c=cosf(theta),meshScale=min(aw,ah)*.61f;
        auto project90=[&](const auto &pt)->P{
            float dx=c*pt[0]-s*pt[2],dz=s*pt[0]+c*pt[2];
            return {Chrome::midX(art)+dx*meshScale,mid+(.38f*dz-.92f*pt[1])*meshScale};
        };
        r.dc->PushAxisAlignedClip(art,D2D1_ANTIALIAS_MODE_ALIASED);
        for(size_t i=0;i+2<content.mesh.size();i+=3)for(int j=0;j<3;j++){
            auto p=project90(content.mesh[i+j]),q=project90(content.mesh[i+(j+1)%3]);
            r.line(p.x,p.y,q.x,q.y,1,alpha*.63f,0x9edfff);
        }
        r.dc->PopAxisAlignedClip();
    } else if (img) {
        float z = zoom60.value(t) * (1.f + (reduced ? 0.f : .045f) * (1.f - clamp1(artShow.value(t))));
        auto dest = art;
        if (big && priorImage) {
            dest.left += slideSign * (1 - swipe66.value(t)) * 54;
            dest.right += slideSign * (1 - swipe66.value(t)) * 54;
        }
        if (!big || !transitionImage || !photoShow.active(t)) {
            r.dc->PushAxisAlignedClip(art, D2D1_ANTIALIAS_MODE_ALIASED);
            drawMediaImage(img, dest, 17, alpha, crop, z, pan60);
            r.dc->PopAxisAlignedClip();
        }
        if (crop)
            r.roundBox(art, 17, 0xffffff, .22f * a, 1.f);
        if(!content.lines.empty()){
            r.roundBox(RectF(art.left+8,art.bottom-78,art.right-8,art.bottom-8),12,0x09182a,alpha*.81f);
            for(int i=0;i<3&&i+lineTop<int(content.lines.size());i++)
                r.caption(content.lines[lineTop+i],art.left+22,art.bottom-64+21*i,aw-47,13,alpha,480,0xffffff,-1);
        }else if(big&&!content.palette.empty()&&!player){
            auto &pixels=content.palette;
            for(int i=0;i<6&&!pixels.empty();i++){
                auto color=pixels[i];
                r.circle(art.left+28+25*i,art.bottom-24,10,alpha,0,color&0xffffff);
                r.circle(art.left+28+25*i,art.bottom-24,10,alpha*.58f,1);
            }
        }
    } else if (!content.lines.empty()) {
        int n = int((ah - 25) / 22);
        for (int i = 0; i < n && i + lineTop < int(content.lines.size()); i++)
        {
            auto &line=content.lines[i+lineTop];
            auto begin=line.find_first_not_of(L" \t");
            auto code=wstring_view(line).substr(begin==line.npos?0:begin);
            UINT ink=!content.code?0xffffff:code.starts_with(L"//")||code.starts_with(L"#")?0x9bd9a3:
                code.starts_with(L"def ")||code.starts_with(L"class ")||code.starts_with(L"import ")||code.starts_with(L"function ")?0xe4baff:
                code.find(L'"')!=code.npos?0xffd7a0:0xc5e7ff;
            r.caption(content.lines[i + lineTop], art.left + 17, art.top + 24 + 22 * i, aw - 34, 14, alpha,
                      430, ink, -1);
        }
    } else if (!content.wave.empty()) {
        float dx = (aw - 42) / 64;
        for (int i = 0; i < 64; i++)
            r.roundBox(centered(art.left + 21 + (i + .5f) * dx, mid, dx * .61f,
                                3 + content.wave[i] * min(135.f, ah * .7f)),
                       dx * .3f, 0xa9ddff, alpha * .92f);
    } else if (!big || !priorImage) {
        bool wait =
            mediaData.content.path != previewPath || (player && !status.error && t - previewStamp < 3);
        r.symbol(fileGlyph(finder::category(lower(name))), x, mid - 19, 43, .75f * a);
        r.caption(wait ? L"正在载入…" : L"暂无预览，回车打开文件", x, mid + 37, aw - 16, 15, .72f * a);
    }
    float cy = art.bottom + 32;
    wstring info = content.description;
    if (player && !status.error) {
        r.symbol(status.playing ? 0xe769 : 0xe768, art.left + 16, cy, 18, a);
        r.symbol(status.muted ? 0xe74f : 0xe767, art.right - 16, cy, 18, a);
        float start = art.left + 41, end = art.right - 41;
        float at = lerp(start, end, clamp1(float(status.pos / max(.01, status.length))));
        r.roundBox(RectF(start, cy - 2, end, cy + 2), 2, 0xffffff, .24f * a);
        if (at > start)
            r.roundBox(RectF(start, cy - 2, at, cy + 2), 2, 0xa5d7ff, a);
        r.circle(at, cy, 5, a);
        info = clock60(status.pos) + L" / " + clock60(status.length);
        if (status.width)
            info += L"    ·    " + to_wstring(status.width) + L" × " + to_wstring(status.height);
        if (!content.detail.empty())
            info += L"    ·    " + content.detail;
        r.caption(info, x, cy + 27, aw, 13, .77f * a);
    } else {
        if (content.pages > 1) {
            r.symbol(0xe76b, art.left + 18, cy, 17, a);
            r.symbol(0xe76c, art.right - 18, cy, 17, a);
        }
        if (auto it = metadata.find(L"\x1f"
                                    L"file:" +
                                    previewPath);
            it != metadata.end()) {
            auto &h = it->second;
            if (info.empty())
                info = finder::label(h.type);
            if (h.type != finder::Folder && h.day)
                info += L"    ·    " + finder::bytes(h.size);
        }
        r.caption(info, x, cy, aw - 76, 14, a * .84f);
        if (!big)
            r.caption(!content.detail.empty()  ? content.detail
                      : content.pages > 1      ? L"滚轮翻页"
                      : !content.lines.empty() ? L"滚轮浏览"
                      : img                    ? L"滚轮缩放   ·   F3 查看全图"
                                               : L"F3  快速查看",
                      x, cy + 27, aw, 13, a * .58f);
    }
    if (!big) {
        for (int j = 0; j < 3; j++) {
            auto button = previewButton(b, j);
            r.roundBox(button, 14, j == 2 ? accent() : 0xffffff,
                       a * (j == 2                  ? .88f
                            : inside(button, mouse) ? .23f
                                                    : .105f));
            r.roundBox(button, 14, 0xffffff, a * .15f, .8f);
            r.caption(j == 0   ? L"复制路径"
                      : j == 1 ? L"定位"
                               : L"打开",
                      Chrome::midX(button), Chrome::midY(button), 98, 15, a, 530);
        }
    } else if (!player)
        r.caption(L"←  →  切换文件      ·      Esc 返回      ·      回车打开", x, b.bottom - 21, 580, 13,
                  .68f * a);
    r.dc->SetTransform(save);
}
void previewWheel(int d) {
    auto &c = mediaData.content;
    if (c.pages > 1) {
        int next = clamp(pdfPage + (d < 0 ? 1 : -1), 0, int(c.pages - 1));
        if (pdfPage != next) {
            pdfPage = next;
            c.path.clear();
            zoom60.set(1);
            pan60 = {};
            wakeUntil = max(wakeUntil, t + .15);
        }
    } else if (!c.mesh.empty()) {animate(orbit90,orbit90.to+(d>0?.35f:-.35f),.29f,4);
    } else if (!c.lines.empty()) {
        auto b = canvas60();
        lineTop = clamp(lineTop + (d < 0 ? 3 : -3), 0,
                        max(0, int(c.lines.size()) - (!photoArt?int((b.bottom - b.top - 25) / 22):3)));
    } else if (photoArt || videoArt)
        animate(zoom60, clamp(zoom60.to * (d > 0 ? 1.26f : 1 / 1.26f), 1.f, 6.f), .26f, 4);
}
bool mediaClick(P p) {
    if (previewPath.empty() || ui.active() || !inside(mediaBox(), p))
        return false;
    auto b = mediaBox(), c = canvas60();
    if (attachedPreview() && !notch::Layout::contains(previewSurface(b), p, notch::Layout::bandRadius))
        return true;
    auto player = mediaData.player;
    float x = (b.left + b.right) / 2;
    if (abs(p.y - c.bottom - 32) < 23) {
        if (player) {
            if (p.x < c.left + 34)
                player->toggle();
            else if (p.x > c.right - 34)
                player->sound();
            else
                player->seek(player->status().length * clamp1((p.x - c.left - 41) / (c.right - c.left - 82)));
        } else if (mediaData.content.pages > 1)
            previewWheel(p.x < x ? 120 : -120);
        return true;
    }
    if (inside(c, p) && zoom60.to > 1) {
        grab60 = {p.x - pan60.x, p.y - pan60.y};
        mediaDrag = true;
        if (win)
            SetCapture(win);
    } else if (photoPath.empty() && abs(p.y - Chrome::midY(previewButton(b, 1))) < 23) {
        auto i = previewIndex();
        int col = previewButtonHit(b, p);
        if (col < 0)
            return true;
        if (col == 0)
            quickAction('C', i);
        else if (col == 1)
            quickAction(VK_RETURN, i);
        else
            activate(i);
    } else if (inside(c, p) && player)
        player->toggle();
    else if (inside(c, p) || p.y < c.top)
        togglePhoto();
    return true;
}
void paintTiles(int base, int n, int active, float a) {
    for (int i = 0; i < n; i++) {
        auto e = fileAt(base + i);
        if (!e)
            continue;
        float appear = reduced ? 1 : out(float(t - filter.start - i * .019) / .25f);
        auto b = tileBox(i);
        b.top += 9 * (1 - appear);
        b.bottom += 9 * (1 - appear);
        float x = (b.left + b.right) / 2, y = Chrome::midY(b);
        bool on = active == i + base;
        if (captured && down == base + i) {
            b.left += 3;
            b.right -= 3;
            b.top += 4;
            b.bottom -= 4;
        }
        const float fade = a * appear;
        r.roundBox(b, 16, 0x0a1321, .23f * fade);
        float lift66 = 0;
        if (!reduced) {
            auto target = hover.find(results[base + i]);
            if (target != hover.end())
                lift66 = target->second.value(t);
        }
        auto it = minis.find(e->path);
        if (it == minis.end() && !test && !miniJob.valid()) {
            miniJob = async(launch::async, [path = e->path, db = files60] {
                if ((db && !db->scope.visible(path)) ||
                    (GetFileAttributesW(path.c_str()) & library::volumes::skip))
                    return Thumb{path};
                return thumbnail(path, false);
            });
            wakeUntil = max(wakeUntil, t + .06);
        }
        if (it != minis.end() && it->second) {
            P center{};
            drawMediaImage(it->second, b, 16, fade, true, 1.f + .072f * lift66, center);
            if (lift66 > 0)
                r.gradient(b, 16, 0xffffff, 0xd2efff, .19f * lift66, 0, true);
        } else {
            r.gradient(b, 16, 0x6f90b6, 0x344868, .29f * fade, .25f * fade, true);
            r.symbol(e->glyph, x, y - 16, 36, .79f * fade);
        }
        r.gradient(RectF(b.left, b.bottom - 70, b.right, b.bottom), 16, 0x07111f, 0x020813, 0, .83f * fade);
        r.roundBox(b, 16, 0xffffff, (on ? .93f : .18f) * fade, on ? 1.7f : .9f);
        if (on) {
            float offset = quick && attached96 ? -.75f : 3.f;
            auto ring = RectF(b.left - offset, b.top - offset, b.right + offset, b.bottom + offset);
            r.roundBox(ring, 16 + offset, 0x9addff, .82f * fade, 1.45f);
        }
        if (pickedFiles66.contains(e->path)) {
            r.roundBox(b, 16, accent(), .31f);
            r.circle(b.left + 22, b.top + 22, 12, 1, 0, accent());
            r.symbol(0xe73e, b.left + 22, b.top + 22, 14);
        } else if (starred66(e->path))
            r.symbol(0xe735, b.left + 21, b.top + 21, 16, fade, 0xffdf91);
        if (resultGroup == 6) {
            r.circle(b.right - 22, b.top + 22, 13, .45f * fade, 0, 0x081224);
            r.symbol(0xe768, b.right - 22, b.top + 22, 12, fade);
        }
        r.caption(e->title, x, b.bottom - 21, 143, 14, fade, 560);
    }
}

#include "actions66.inl"
#include "polish66.inl"
