// The catalog and view models belong to the window thread. The walker only sends
// paths and product titles. Periodic snapshots use the same atomic file as normal scans.
unique_ptr<library::DriveScan> driveScan;
unique_ptr<library::change::Watch> watch;
library::change::Work changedPaths;
bool finishPending = false, fullWalk = false, firstWalk = true, pausedWalk = false;
bool scanDue() const {
    error_code ec;
    auto last = fs::last_write_time(dataDir / L"verified-drives.txt", ec);
    if (ec)
        return true;
    auto age = fs::file_time_type::clock::now() - last;
    return ec || age < chrono::hours(0) || age >= chrono::hours(24 * 7) ||
           fs::exists(dataDir / L"pending-scan.tsv", ec);
}
static constexpr UINT appChangeMsg=WM_APP+49;
void syncWatcher() {
    if (test || !win)
        return;
    if (!sources.drives) {
        watch.reset();
        KillTimer(win, 91);
        return;
    }
    if (!watch) {
        watch = make_unique<library::change::Watch>();
        watch->onPending=[window=win]{PostMessageW(window, appChangeMsg, 0, 0);};
        watch->start(sources.omitted);
    }
}
void collectChanges() {
    if (!watch || driveScan || scanning.valid() || pausedWalk)
        return;
    auto work = watch->take();
    if (work.empty())
        return;
    if (work.overflow)
        driveRequested = true;
    else if (!work.shallow.empty() || !work.deep.empty())
        changedPaths = move(work);
    scanAsync(false);
}
future<bool> driveWrite;
set<wstring> drivePaths, driveProducts;
set<wstring> driveIcons, driveIconBatch;
bool driveDirty = false, driveRequested = true, driveWriteError = false;
double nextDriveScan = 0, nextDriveWrite = 0, nextDriveIcons = 0, nextProgress = 0;
unsigned driveAdded = 0;
wstring driveOutcome;
static constexpr UINT_PTR driveTimer = 84;
wstring driveProgress() const {
    if (!sources.drives)
        return L"全盘扫描已关闭";
    if (pausedWalk)
        return L"扫描已暂停";
    if (driveWriteError)
        return L"清单保存失败";
    if (driveScan)
        return L"已扫 " + to_wstring(driveScan->folders.load()) + L" 个目录";
    if (scanning.valid())
        return L"检查快捷方式…";
    if (watch && watch->degraded)
        return L"部分磁盘定时检查";
    return driveOutcome.empty() ? L"正在监听变化" : driveOutcome;
}
bool driveWriting() {
    if (!driveWrite.valid())
        return false;
    if (driveWrite.wait_for(chrono::seconds(0)) != future_status::ready)
        return true;
    try {
        driveWriteError = !driveWrite.get();
    } catch (...) {
        driveWriteError = true;
    }
    driveDirty |= driveWriteError;
    return false;
}
void persistDrives() {
    if (!driveDirty || driveWriting() || test)
        return;
    try {
        driveWrite =
            async(launch::async, [snapshot = cat] { return snapshot.writeDiscovery({}, snapshot.rules); });
        driveDirty = false;
    } catch (...) {
        driveWriteError = true;
    }
    nextDriveWrite = t + 6;
}
void stopDrives() {
    watch.reset();
    if (driveScan)
        driveScan->worker.request_stop();
    if (driveWrite.valid())
        driveWrite.wait();
    driveWriting();
    if (driveAdded)
        saveNew();
    if (driveDirty && !test)
        cat.writeDiscovery({}, cat.rules);
}
wstring driveProduct(const wstring &path, const wstring &name) const {
    return lower(fs::path(path).parent_path().wstring()) + L"\t" + lower(name);
}
void startDrives() {
    syncWatcher();
    if (firstWalk && sources.drives && !test && win && driveRequested && !scanDue()) {
        driveRequested = false;
        firstWalk = false;
        nextDriveScan = t + 3600;
    }
    if (!sources.drives || test || !win || pausedWalk ||
        (!driveScan && !driveRequested && changedPaths.empty() &&
         (t < nextDriveScan || (!scanDue() && !(watch && watch->degraded)))))
        return;
    if (driveScan || finishPending)
        return; // Keep the restart request until the cancelled worker has drained.
    drivePaths.clear();
    driveProducts.clear();
    for (auto &[k, a] : cat.apps) {
        if (a.packaged || broken.contains(k))
            continue;
        auto it = executables.find(k);
        auto path = lower(it != executables.end() ? it->second : a.target);
        if (!path.ends_with(L".exe"))
            continue;
        drivePaths.insert(path);
        driveProducts.insert(driveProduct(path, a.name));
    }
    fullWalk = driveRequested || changedPaths.empty();
    driveRequested = false;
    driveAdded = 0;
    nextDriveWrite = nextDriveIcons = nextProgress = 0;
    try {
        auto job = make_unique<library::DriveScan>();
        library::change::Plan plan;
        plan.omit = sources.omitted;
        plan.full = fullWalk;
        plan.resume = firstWalk;
        if (!fullWalk)
            plan.changes = move(changedPaths);
        changedPaths = {};
        firstWalk = false;
        job->start(drivePaths, {}, shortcutTargets, move(plan));
        driveScan = move(job);
        SetTimer(win, driveTimer, 250, nullptr);
    } catch (...) {
        driveOutcome = L"扫描启动失败";
        nextDriveScan = t + 180;
    }
}
void appendDriveApps(vector<library::DriveScan::Candidate> &batch) {
    bool changed = false;
    for (auto &item : batch) {
        auto &app = item.app;
        auto path = lower(app.target);
        auto product = driveProduct(path, app.name);
        if (!drivePaths.insert(path).second || !driveProducts.insert(product).second)
            continue;
        auto base = app.name, key = lower(base);
        // 软件自身的版本目录变化时复用原布局键，不把失效的旧版当作同名冲突。
        if (broken.contains(key) && cat.apps.contains(key) && cat.rules.contains(key) &&
            (cat.rules.at(key) & library::Drive) && !item.companion) {
            fs::path before(lower(cat.apps.at(key).target)), after(path);
            auto a = before.parent_path(), b = after.parent_path();
            if (a.parent_path() == b.parent_path() && before.filename() == after.filename() &&
                library::volumes::versionFolder(a.filename().wstring()) &&
                library::volumes::versionFolder(b.filename().wstring())) {
                cat.apps.at(key).target = app.target;
                broken.erase(key);
                executables[key] = path;
                driveDirty = true;
                driveIcons.insert(key);
                applyFilters();
                refreshVisible();
                continue;
            }
        }
        bool companion = item.companion || (cat.apps.contains(key) && !broken.contains(key));
        for (int n = 2; cat.apps.contains(key) || cat.groups.contains(key); ++n) {
            app.name = base + L" (" + to_wstring(n) + L")";
            key = lower(app.name);
        }
        unsigned mask = library::Drive;
        if (companion)
            mask |= library::Companion;
        cat.rules[key] = mask;
        cat.apps.emplace(key, app);
        cat.discovered.push_back(key);
        cat.root.push_back(key);
        committed.root.push_back(key);
        executables[key] = path;
        driveDirty = true;
        if (sources.reason(key, app, mask))
            filtered.insert(key);
        if (!item.duplicateOf.empty()) {
            auto group = find_if(alternatives.begin(), alternatives.end(), [&](auto &entries) {
                return find(entries.begin(), entries.end(), item.duplicateOf) != entries.end();
            });
            if (group == alternatives.end()) {
                alternatives.push_back({item.duplicateOf, key});
                foldAlternatives(alternatives.back());
            } else {
                group->push_back(key);
                foldAlternatives(*group);
            }
        }
        if (excluded(key))
            continue;
        ++driveAdded;
        newKeys.insert(key);
        visibleRoot.push_back(key);
        if (!searching())
            results.push_back(key);
        driveIcons.insert(key);
        changed = true;
    }
    if (!changed)
        return;
    if (searching() && !query.empty() && photoPath.empty() && metadata.empty()) {
        auto saved = selected >= 0 && selected < int(results.size()) ? results[selected] : L"";
        results = matches();
        auto hit = find(results.begin(), results.end(), saved);
        selected = hit != results.end() ? int(hit - results.begin()) : results.empty() ? -1 : 0;
        over = -1;
        fitQuick();
    }
    needsLayer = true;
    if (visible)
        wakeUntil = max(wakeUntil, t + .02);
}
void pollDrives() {
    bool writing = driveWriting();
    bool busy = visible && (captured || moving || swiping || gesture || arranging || !dockDown.empty() ||
                            menu || folder.active(t) || ui.kind == Pop::Items || opening.active(t) ||
                            page.active(t) || filter.active(t) || !composition.empty());
    if (driveScan) {
        driveScan->interacting = busy || (visible && wakeUntil > t);
        if (!sources.drives)
            driveScan->worker.request_stop();
        if (!scanning.valid() && (!busy || !sources.drives)) {
            vector<library::DriveScan::Candidate> batch;
            bool cancelled = !sources.drives || driveScan->worker.get_stop_token().stop_requested();
            bool done = driveScan->take(batch, cancelled ? 64 : (visible ? 8 : 24));
            if (!cancelled && !batch.empty())
                appendDriveApps(batch);
            if (done) {
                if (driveAdded)
                    saveNew();
                if (fullWalk && !cancelled && !driveScan->failed && !test) {
                    finishPending = true;
                }
                driveOutcome = driveScan->failed ? L"扫描中断" : L"完成 · 新增 " + to_wstring(driveAdded);
                driveScan.reset();
                drivePaths.clear();
                driveProducts.clear();
                if (fullWalk)
                    nextDriveScan = t + 6 * 3600;
                nextProgress = 0;
                if (driveRequested && sources.drives)
                    startDrives();
            }
        }
    }
    if (!writing && driveDirty && (t >= nextDriveWrite || (!driveScan && !driveWriteError)))
        persistDrives();
    if (finishPending && !driveWrite.valid() && !driveDirty) {
        finishPending = false;
        error_code ec;
        fs::remove(dataDir / L"pending-scan.tsv", ec);
        atomicWrite(dataDir / L"verified-drives.txt", L"5.3");
        if (!visible && !desktopBar && opt[Energy])
            idleSoon();
        if (driveRequested && sources.drives)
            startDrives();
    }
    if (!test && !driveIcons.empty() && !busy && driveIconBatch.empty() && !glass::busy &&
        (t >= nextDriveIcons || !driveScan)) {
        for (auto &k : driveIcons)
            if (!excluded(k) && cat.apps.contains(k))
                driveIconBatch.insert(cat.name(k));
        if (!driveIconBatch.empty())
            glass::asyncRefresh(win, cat, false, excludedKeys(), driveIcons);
        driveIcons.clear();
        nextDriveIcons = t + 4;
    }
    if (visible && ui.settings() && (hub == 6 || hub == 21 || hub == 24) && t >= nextProgress) {
        nextProgress = t + 1;
        wakeUntil = max(wakeUntil, t + .02);
    }
    if (!driveScan && !driveWrite.valid() && !driveDirty && driveIcons.empty() && win)
        KillTimer(win, driveTimer);
}
