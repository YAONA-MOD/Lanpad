enum class ShelfOp { Copy, Paths, Locate, Remove, Drag, Pack, Clear };
std::function<wstring(ShelfOp, const Keys &)> shelfAction;
ShelfOptions shelfOptions;
Keys shelfItems;
set<wstring> shelfSelection;
static constexpr int shelfColumns = 4;
static constexpr float shelfHeight = 212;
static constexpr float shelfCell = (Layout::inner - 3 * Layout::gap) / 4;
int shelfPage = 0, shelfAnchor = -1, shelfWheel = 0;
bool shelfOpen = false, shelfDragging = false;
Motion shelfPresence, shelfView, shelfArrival, shelfTurn;
P shelfOrigin{};
uint64_t shelfRevision = 0, shelfPress = 0;
double shelfHintUntil = 0, shelfClearUntil = 0;
wstring shelfHint;
Shape lastShelf{};
int shelfProgress = -1;
shared_ptr<ShelfImages> shelfImages;
map<wstring, Bitmap> shelfTextures;
int shelfPages() const {
    return max(1, (int(shelfItems.size()) + shelfColumns - 1) / shelfColumns);
}
bool shelfEnabled() const {
    return options[Options::FileJobs] && (!shelfItems.empty() || !shelfOptions[ShelfOptions::HideEmpty]);
}
float soloShelf(double at) const {
    return clamp1(shelfPresence.value(at)) * (1 - smooth(clamp1(media.value(at)))) * (1 - smooth(live(at)));
}
Shape shelfBadge(double at) const {
    const float a = clamp1(shelfPresence.value(at)) * (1 - smooth(clamp1(flow.value(at)) / .54f));
    if (a <= .001f)
        return {};
    const float musicAmount = clamp1(media.value(at)), task = live(at);
    float amount = a * smooth(max(musicAmount, task));
    // When the right side already contains a job, use the left rail. Yield to
    // notifications instead of covering their hit target.
    bool left = musicAmount * task > .32f;
    amount *=
        1 - smooth(min(musicAmount * task, .32f) / .32f) * (1 - smooth((musicAmount * task - .32f) / .38f));
    if (left && sideNotice())
        amount *= 1 - smooth(banner(at) * 2);
    if (amount <= .01f)
        return {};
    auto b = shape(at);
    float half = (shelfOptions[ShelfOptions::CountBadge] ? 32.f : 18.5f) * amount;
    float r = Layout::compactHeight * .5f * amount;
    return {cx + (left ? -1.f : 1.f) * (b.half + 10 + half),
            half,
            2 * r,
            r,
            amount,
            Layout::compactHeight * .5f - r};
}
void releaseShelfImages() {
    if (shelfImages)
        shelfImages->cancel();
    shelfTextures.clear();
}
void requestShelfImages() {
    releaseShelfImages();
    if (!window || !shelfOpen || !visible || shelfItems.empty())
        return;
    if (!shelfImages)
        shelfImages = make_shared<ShelfImages>();
    int first = shelfPage * shelfColumns;
    Keys page;
    for (int i = min(int(shelfItems.size()), first + shelfColumns) - 1; i >= first; --i)
        page.push_back(shelfItems[i]);
    ShelfImages::request(shelfImages, window, move(page));
}
void receiveShelfImages() {
    if (!shelfImages || !shelfOpen || !visible || !renderer)
        return;
    map<wstring, IconPixels> ready;
    {
        lock_guard lock(shelfImages->guard);
        ready.swap(shelfImages->results);
    }
    for (auto &[key, img] : ready) {
        if (!img.w || !img.h)
            continue;
        try {
            shelfTextures[key] = renderer->bitmap(img.w, img.h, img.pixels.data());
            dirty = true;
        } catch (...) {
        }
    }
}
void hintShelf(wstring label, double at) {
    shelfHint = move(label);
    shelfHintUntil = at + 2.4;
    dirty = true;
}
void setShelf(const Keys &items, double at) {
    bool added = items.size() > shelfItems.size();
    ++shelfRevision;
    shelfItems = items;
    shelfClearUntil = 0;
    shelfAnchor = -1;
    erase_if(shelfSelection,
             [&](const auto &path) { return find(items.begin(), items.end(), path) == items.end(); });
    if (added) {
        shelfSelection.clear();
        shelfPage = shelfPages() - 1;
        shelfArrival.set(0);
        go(shelfArrival, 1, at, .34f);
    }
    shelfPage = clamp(shelfPage, 0, shelfPages() - 1);
    go(shelfPresence, float(shelfEnabled()), at, .32f);
    if (!shelfEnabled()) {
        if (shelfOpen)
            expand(false, at);
        if (feedback == Feedback::Staged || feedback == Feedback::DropHint)
            retireAlert(at);
    }
    requestShelfImages();
    dirty = true;
}
void showShelf(double at) {
    if (!shelfEnabled() || dialog)
        return;
    if (feedback == Feedback::Staged || feedback == Feedback::DropHint)
        retireAlert(at);
    if (airView.to)
        closeAir(at);
    if (shelfOpen)
        return;
    shelfOpen = true;
    taskTab = calendarTab = false;
    taskView.set(0);
    agendaMotion.set(0);
    hot = Outside;
    shelfWheel = 0;
    shelfClearUntil = 0;
    shelfTurn.set(1);
    enterAt = leaveAt = 0;
    if (!flow.to && flow.value(at) < .1f)
        shelfView.set(1);
    else
        go(shelfView, 1, at, .24f, 2);
    expand(true, at);
    requestShelfImages();
}
void closeShelf(double at) {
    if (!shelfOpen)
        return;
    shelfOpen = false;
    shelfSelection.clear();
    shelfAnchor = -1;
    shelfClearUntil = shelfHintUntil = 0;
    if (shelfImages)
        shelfImages->cancel();
    if (reduced) {
        shelfView.set(0);
        shelfTextures.clear();
    } else
        go(shelfView, 0, at, .32f, 2);
}
void turnShelf(int step, double at) {
    if (down != Outside)
        return;
    auto page = clamp(shelfPage + step, 0, shelfPages() - 1);
    if (page == shelfPage)
        return;
    shelfPage = page;
    shelfClearUntil = 0;
    ++shelfRevision;
    shelfTurn.set(0);
    go(shelfTurn, 1, at, .19f, 2);
    requestShelfImages();
    dirty = true;
}
Box shelfBox(int col, bool action = false) const {
    float x = layout.left() + col * (shelfCell + Layout::gap);
    return RectF(x, action ? 164.f : 56.f, x + shelfCell, action ? 196.f : 132.f);
}
Hit shelfHit(P p) const {
    if (Layout::contains(layout.nav(0), p, 16))
        return ShelfClose;
    if (shelfPage + 1 < shelfPages() && Layout::contains(layout.nav(1), p, 16))
        return ShelfNext;
    if (shelfPage > 0 && Layout::contains(layout.nav(2), p, 16))
        return ShelfBack;
    if (shelfItems.empty())
        return Body;
    for (int i = 0; i < shelfColumns; ++i) {
        if (shelfPage * shelfColumns + i < int(shelfItems.size()) && Layout::contains(shelfBox(i), p, 14))
            return Hit(ShelfItem0 + i);
        if (Layout::contains(shelfBox(i, true), p, 16))
            return Hit(ShelfAll + i);
    }
    return Body;
}
int shelfIndex(Hit which) const {
    if (which < ShelfItem0 || which > ShelfItem3)
        return -1;
    int i = shelfPage * shelfColumns + which - ShelfItem0;
    return i < int(shelfItems.size()) ? i : -1;
}
Keys shelfTargets(int origin = -1) const {
    if (origin >= 0 && !shelfSelection.contains(shelfItems[origin]))
        return {shelfItems[origin]};
    Keys targets;
    for (auto &path : shelfItems)
        if (shelfSelection.empty() || shelfSelection.contains(path))
            targets.push_back(path);
    return targets;
}
void actShelf(ShelfOp op, Keys items, double at) {
    if (!shelfAction || items.empty() || !shelfOpen)
        return;
    auto keepAlive = weak_from_this().lock();
    shelfClearUntil = 0;
    auto label = shelfAction(op, items);
    if (!label.empty())
        hintShelf(move(label), max(at, playing::clock()));
    dirty = true;
}
void shelfClick(Hit target, double at) {
    if (target == OpenShelf) {
        showShelf(at);
        return;
    }
    if (!shelfOpen)
        return;
    auto i = shelfIndex(target);
    if (target != ShelfClear)
        shelfClearUntil = 0;
    shelfHintUntil = 0;
    if (i >= 0) {
        if (shelfAnchor >= 0 && (GetKeyState(VK_SHIFT) & 0x8000)) {
            for (int j = min(i, shelfAnchor); j <= max(i, shelfAnchor); ++j)
                shelfSelection.insert(shelfItems[j]);
        } else if (!shelfSelection.erase(shelfItems[i]))
            shelfSelection.insert(shelfItems[i]);
        shelfAnchor = i;
    } else if (target == ShelfClose)
        expand(false, at);
    else if (target == ShelfBack || target == ShelfNext)
        turnShelf(target == ShelfBack ? -1 : 1, at);
    else if (target == ShelfAll) {
        if (shelfSelection.size() == shelfItems.size())
            shelfSelection.clear();
        else
            shelfSelection.insert(shelfItems.begin(), shelfItems.end());
        shelfAnchor = -1;
    } else if (target == ShelfCopy)
        actShelf(ShelfOp::Copy, shelfTargets(), at);
    else if (target == ShelfZip)
        actShelf(ShelfOp::Pack, shelfTargets(), at);
    else if (target == ShelfClear) {
        if (shelfClearUntil > at)
            actShelf(ShelfOp::Clear, shelfItems, at);
        else
            shelfClearUntil = at + 3;
    }
    dirty = true;
}
void dragFromShelf(P p, double at) {
    int i = shelfIndex(down);
    if (!shelfOpen || i < 0 || shelfPress != shelfRevision || shelfDragging)
        return;
    if (abs(p.x - shelfOrigin.x) < 5 && abs(p.y - shelfOrigin.y) < 5)
        return;
    auto targets = shelfTargets(i);
    cancel(at);
    shelfDragging = dialog = true;
    try {
        actShelf(ShelfOp::Drag, move(targets), at);
    } catch (...) {
        hintShelf(L"无法拖出文件", playing::clock());
    }
    shelfDragging = dialog = false;
    leave(playing::clock());
}
void shelfMenu(Hit target) {
    int i = shelfIndex(target);
    if (i < 0 || !window || dialog)
        return;
    auto paths = shelfTargets(i);
    auto revision = shelfRevision;
    auto menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, 1, L"复制文件");
    AppendMenuW(menu, MF_STRING, 2, L"复制路径");
    AppendMenuW(menu, MF_STRING, 3, L"打开所在位置");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 4, L"从中转站移除");
    POINT pt{};
    GetCursorPos(&pt);
    dialog = true;
    int command =
        TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, window, nullptr);
    dialog = false;
    DestroyMenu(menu);
    if (revision == shelfRevision && shelfOpen && command >= 1 && command <= 4) {
        if (command == 3)
            paths = {shelfItems[i]};
        actShelf(array{ShelfOp::Copy, ShelfOp::Paths, ShelfOp::Locate, ShelfOp::Remove}[command - 1],
                 move(paths), playing::clock());
    }
    if (!insideIsland)
        leave(playing::clock());
}
