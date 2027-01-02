future<library::Result> scanning;
bool reportScan = false;
#include "drive_scan.inl"
set<wstring> broken, marks;
Keys visibleRoot;
map<wstring, Keys> folderView;
void buildViews() {
    auto omitted = excludedKeys();
    visibleRoot = visibleKeys(cat.root, omitted);
    folderView.clear();
    for (auto &[k, g] : cat.groups)
        folderView.emplace(k, visibleKeys(g.items, omitted));
}
void refreshVisible() {
    deskChanged();
    buildViews();
    results = matches();
    clearHover();
    shifts.clear();
    erase_if(marks, [&](auto &k) { return excluded(k); });
    selected = -1;
    rebuildDock();
    if (gesture)
        finishGesture();
    page.set(float(clamp(current(false), 0, pages(false) - 1)));
    fitQuick();
    if (inFolder())
        fp.set(float(clamp(current(true), 0, pages(true) - 1)));
    r.blurReady = false;
    needsLayer = true;
    wakeUntil = max(wakeUntil, t + .08);
}
void checkStartup() {
    applyFilters();
    for (auto &[k, a] : cat.apps) {
        // Validate cached drive paths in the first background scan, including sleeping USB disks.
        auto rule = cat.rules.find(k);
        if ((rule != cat.rules.end() && (rule->second & library::Drive)) ||
            (!a.packaged && !PathIsUNCW(a.target.c_str()) && missing(a.target)))
            broken.insert(k);
    }
}
vector<pair<wstring, bool>> localFiles;
struct Layout {
    Keys root;
    map<wstring, AppFolder> groups;
    Keys concealed; // Visibility-only undo never rewrites an order file.
};
Layout committed;
vector<Layout> history;
double dropStart = 0;
int edge = 0;
void scanAsync(bool manual) {
    if (test)
        return;
    reportScan |= manual;
    if (manual)
        notice(L"正在检查快捷方式与图标…");
    if (scanning.valid())
        return;
    scanning = async(launch::async, library::background, cat, !!opt[Content]);
    SetTimer(win, 61, 300, nullptr);
}
void pollScan() {
    if (captured || !dockDown.empty() || menu || ui.kind == Pop::Items || !scanning.valid() ||
        scanning.wait_for(chrono::seconds(0)) != future_status::ready)
        return;
    if (driveWriting())
        return;
    KillTimer(win, 61);
    library::Result out;
    try {
        out = scanning.get();
    } catch (...) {
        if (reportScan)
            notice(L"扫描未完成");
        reportScan = false;
        return;
    }
    if (rescanProject) {
        rescanProject = false;
        scanAsync(false);
        return;
    }
    localFiles = move(out.files);
    systemFiles = out.indexed;
    index.modified = move(out.modified);
    index.recentFiles = move(out.recent);
    index.textFiles.clear();
    if (opt[Content])
        index.textFiles = move(out.textFiles);
    executables = move(out.executables);
    alternatives = move(out.alternatives);
    shortcutTargets = move(out.shortcutTargets);
    displayLabels = move(out.labels);
    auto oldBroken = move(broken);
    broken = move(out.broken);
    int added = 0, fixed = 0;
    auto oldFiltered = filtered;
    auto first = cat.discovered.size();
    bool ok = cat.mergeDiscovery(out.fresh, out.rules);
    for (size_t i = first; i < cat.discovered.size(); i++) {
        auto &k = cat.discovered[i];
        committed.root.push_back(k);
    }
    for (auto &[k, pair] : out.repairs) {
        if (cat.apps.at(k).target != pair.first) {
            broken.erase(k);
            continue;
        }
        if (cat.relink(k, pair.second)) {
            broken.erase(k);
            fixed++;
            generation++;
            r.icons.erase(cat.name(k));
        }
    }
    applyFilters();
    for (size_t i = first; i < cat.discovered.size(); i++)
        if (!excluded(cat.discovered[i])) {
            if(first||cat.apps.size()>out.fresh.size())newKeys.insert(cat.discovered[i]);
            added++;
        }
    if(added)saveNew();
    if (added || fixed || broken != oldBroken || oldFiltered != filtered || quick || !query.empty())
        refreshVisible();
    if (reportScan && visible)
        notice(!ok ? L"无法保存新增应用" : L"新增 " + to_wstring(added) + L" · 修复 " + to_wstring(fixed));
    rebuildDock();
    updateRunning();
    reportScan = false;
    wakeUntil = max(wakeUntil, t + .05);
    glass::asyncRefresh(win, cat, false, filtered);
    startDrives();
    // Shell discovery can finish well after graphics entered deep idle.
    if(!visible && !desktopBar && !r.dc && !driveScan && opt[Energy])idleSoon();
}
void checkpoint() {
    if (committed.root.empty())
        return;
    if (history.size() >= 20)
        history.erase(history.begin());
    history.push_back(committed);
    if (!test) {
        Catalog old;
        old.root = committed.root;
        old.groups = committed.groups;
        old.save(previousFile());
    }
}
void undo() {
    if (captured)
        return;
    if (history.empty()) {
        if (test || lines(dataDir / previousFile()).empty()) {
            notice(L"没有可撤销的整理");
            return;
        }
        Catalog old;
        old.load(previousFile());
        history.push_back({old.root, old.groups});
    }
    auto prev = move(history.back());
    history.pop_back();
    if (!prev.concealed.empty()) {
        auto old = hidden;
        for (auto &k : prev.concealed)
            hidden.erase(k);
        if (!saveShared()) {
            hidden = move(old);
            history.push_back(move(prev));
            return;
        }
        applyFilters();
        refreshVisible();
        notice(L"已撤销隐藏");
        return;
    }
    set<wstring> seen(prev.root.begin(), prev.root.end());
    for (auto &[k, g] : prev.groups)
        seen.insert(g.items.begin(), g.items.end());
    for (auto &[k, a] : cat.apps)
        if (!seen.contains(k))
            prev.root.push_back(k);
    cat.root = move(prev.root);
    cat.groups = move(prev.groups);
    reset();
    save(false);
    notice(L"已还原上一次布局");
    if (!test && history.empty())
        atomicWrite(dataDir / previousFile(), L"");
}
void collect(Keys keys, wstring title) {
    if (keys.size() < 2)
        return;
    auto idx = find(cat.root.begin(), cat.root.end(), keys.front()) - cat.root.begin();
    for (auto &key : keys)
        cat.detach(key);
    auto k = cat.group(title);
    cat.groups.at(k).items = move(keys);
    cat.root.erase(cat.root.begin());
    cat.root.insert(cat.root.begin() + min(size_t(idx), cat.root.size()), k);
    reset();
    save();
    dialogChrome(12, k);
}
void edgePage() {
    if (!moving || !edge)
        return;
    bool sub = inFolder();
    int dest = current(sub) + edge;
    if (dest < 0 || dest >= pages(sub))
        return;
    shifts.clear();
    gotoPage(dest);
    dropStart = t;
    if (win)
        SetTimer(win, 62, 730, nullptr);
}
void edgeCheck(P p) {
    float limit = inFolder() ? panel().left : 0;
    int side = p.x < limit + 50 ? -1 : p.x > r.W - limit - 50 ? 1 : 0;
    if (edge != side) {
        edge = side;
        if (win) {
            KillTimer(win, 62);
            if (edge)
                SetTimer(win, 62, 430, nullptr);
        }
    }
}
void drawStatus(const wstring &key, float x, float y, float, float a) {
    if (arranging && cat.apps.contains(key) && !marks.contains(key)) {
        r.circle(x, y, 10, .45f * a, 0, 0x122139);
        r.circle(x, y, 10, .9f * a, 1.4f);
    }
    if (marks.contains(key)) {
        r.circle(x, y, 10, a, 0, 0x228bff);
        r.circle(x, y, 10, a, 1.4f);
        mark(x, y, 10, a);
    }
}
