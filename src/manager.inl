// One list for search, multi-select, version preferences and automatic visibility.
set<wstring> newKeys, stacked, librarySelection;
map<wstring, wstring> families;
wstring managerText;
int managerFilter = 0;
bool managerFocus = false;
void saveNew() {
    if (test)
        return;
    wstring body;
    for (auto &k : newKeys)
        body += k + L"\n";
    atomicWrite(dataDir / L"new-apps.tsv", body);
}
void buildFamilies() {
    families.clear();
    stacked.clear();
    map<wstring, Keys> sets;
    for (auto &[key, app] : cat.apps) {
        if (broken.contains(key))
            continue;
        auto label = displayName(key);
        auto dot = label.rfind(L" · ");
        auto base = dot == wstring::npos ? glass::product(label) : lower(label.substr(0, dot));
        if (!base.empty())
            sets[base].push_back(key);
    }
    for (auto &[base, items] : sets)
        if (items.size() >= 2) {
            auto pref = sources.preferred.find(base);
            bool have = pref != sources.preferred.end() &&
                        find(items.begin(), items.end(), pref->second) != items.end() &&
                        !excluded(pref->second);
            for (auto &key : items) {
                families[key] = base;
                if (have && key != pref->second && !excluded(key) && !organized(key) &&
                    !sources.shown.contains(key)) {
                    stacked.insert(key);
                    filtered.insert(key);
                }
            }
        }
}
void toggleManagerPause() {
    pausedWalk = !pausedWalk;
    if(files60)files60->setPaused(pausedWalk);
    if(!pausedWalk && watch && watch->first && win)SetTimer(win,91,250,nullptr);
    if (driveScan)
        driveScan->paused = pausedWalk;
    if (!pausedWalk && !driveScan)
        scanAsync(false);
}
const wstring &installPath(const wstring &key) const {
    auto it = executables.find(key);
    if (it != executables.end() && !it->second.empty())
        return it->second;
    return cat.apps.at(key).target;
}
void managerAction(int id) {
    if (id >= 670 && id < 677) {
        size_t indexInList = managePage * 7 + id - 670;
        if (test || indexInList >= ui.targets.size() || !cat.apps.contains(ui.targets[indexInList]))
            return;
        auto path = installPath(ui.targets[indexInList]);
        if (!fs::path(path).is_absolute() || PathIsUNCW(path.c_str())) {
            notice(L"该项目没有本地路径");
            return;
        }
        auto pidl = ILCreateFromPathW(path.c_str());
        bool ok = pidl && SUCCEEDED(SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0));
        if (pidl)
            ILFree(pidl);
        if (ok)
            hide();
        else
            notice(L"无法显示所在位置");
        return;
    }
    if (id == 600) {
        setHub(24);
        return;
    }
    if (id == 601) {
        toggleManagerPause();
        return;
    }
    if (id == 602) {
        setHub(25);
        return;
    }
    if (id == 603) {
        pickDirectory(false, true, true);
        return;
    }
    if (id == 604) {
        managerFocus = true;
        return;
    }
    if (id == 605) {
        managerText.clear();
        managerFocus = true;
        managePage = 0;
        return;
    }
    if (id >= 610 && id <= 615) {
        managerFilter = id - 610;
        managePage = 0;
        managerFocus = false;
        librarySelection.clear();
        return;
    }
    if (id >= 620 && id <= 626) {
        size_t i = managePage * 7 + id - 620;
        if (i >= ui.targets.size())
            return;
        auto key = ui.targets[i];
        managerFocus = false;
        if (hub == 25) {
            auto next = sources;
            erase(next.omitted, key);
            changeSources(move(next));
            return;
        }
        if (managerFilter == 4 && families.contains(key)) {
            auto base = families.at(key);
            auto next = sources;
            if (next.preferred[base] == key)
                next.preferred.erase(base);
            else
                next.preferred[base] = key;
            changeSources(move(next));
            return;
        }
        if (!librarySelection.erase(key))
            librarySelection.insert(key);
        return;
    }
    if (id == 630) {
        if (!librarySelection.empty())
            librarySelection.clear();
        else
            for (size_t i = managePage * 7; i < min(ui.targets.size(), size_t(managePage * 7 + 7)); i++)
                librarySelection.insert(ui.targets[i]);
        return;
    }
    if (librarySelection.empty()) {
        notice(L"请先选择应用");
        return;
    }
    if (id == 631 || id == 632) {
        auto next = sources;
        auto prior = hidden;
        for (auto &key : librarySelection)
            if (cat.apps.contains(key)) {
                if (id == 631)
                    hidden.insert(key);
                else {
                    hidden.erase(key);
                    if (filtered.contains(key))
                        next.shown.insert(key);
                }
            }
        if (!changeSources(move(next))) {
            hidden = move(prior);
            return;
        }
        saveShared();
        notice((id == 631 ? wstring(L"已隐藏 ") : wstring(L"已显示 ")) + to_wstring(librarySelection.size()) +
               L" 个应用");
    } else if (id == 633) {
        for (auto &key : librarySelection)
            newKeys.erase(key);
        saveNew();
    }
    librarySelection.clear();
}
void editManager(wchar_t ch) {
    if (ch == 8) {
        if (!managerText.empty()) {
            bool low = IS_LOW_SURROGATE(managerText.back());
            managerText.pop_back();
            if (low && !managerText.empty() && IS_HIGH_SURROGATE(managerText.back()))
                managerText.pop_back();
        }
    } else if (ch >= 32 && ch != 127 && managerText.size() < 60)
        managerText += ch;
    managerFocus = true;
    managePage = 0;
    librarySelection.clear();
}
template <class Zone, class Button, class Group, class Caption>
void paintManager(float a, Zone zone, Button button, Group group, Caption caption) {
    bool omit = hub == 25;
    if (omit) {
        caption(L"全盘扫描将跳过这些目录。点击移除排除项，不会删除文件。", 121);
        button(603, 509, 176, 525, L"添加排除目录", true);
    } else {
        auto b = centered(509, 122, 526, 43);
        bool hot = zone(604, RectF(b.left, b.top, 718, b.bottom));
        r.roundBox(b, 16, 0x061226, .39f * a);
        r.roundBox(b, 16, managerFocus ? 0x81caff : 0xffffff,
                   (managerFocus ? .88f
                    : hot        ? .38f
                                 : .16f) *
                       a,
                   1);
        r.symbol(0xe721, 269, 122, 17, .87f * a);
        auto txt = managerText + composition;
        r.caption(txt.empty() ? L"搜索应用名称、分类或安装路径" : txt, 291, 122, 411, 16,
                  (txt.empty() ? .68f : 1) * a, 450, 0xffffff, -1);
        if (managerFocus) {
            DWRITE_TEXT_METRICS m{};
            if (!txt.empty())
                r.layout(txt, 3000, 38, 16, 450)->GetMetrics(&m);
            auto x = 293 + min(408.f, m.widthIncludingTrailingWhitespace);
            r.line(x, 112, x, 132, 1.6f, a, 0x99dbff);
        }
        if (zone(605, centered(745, 122, 39, 40)))
            r.circle(745, 122, 15, .15f * a);
        cross(745, 122, 4, .8f * a);
        const wchar_t *titles[] = {L"全部", L"新增", L"重复", L"隐藏", L"多版本", L"磁盘"};
        for (int i = 0; i < 6; i++)
            button(610 + i, 286 + 89 * i, 176, 81, titles[i], managerFilter == i);
    }
    Keys list;
    if (omit)
        list = sources.omitted;
    else {
        auto q = lower(managerText);
        for (auto &[k, app] : cat.apps) {
            if (broken.contains(k))
                continue;
            if (managerFilter == 1 && !newKeys.contains(k))
                continue;
            if (managerFilter == 2 && !folded.contains(k))
                continue;
            if (managerFilter == 3 && !excluded(k))
                continue;
            if (managerFilter == 4 && !families.contains(k))
                continue;
            if (managerFilter == 5 && (!cat.rules.contains(k) || !(cat.rules.at(k) & library::Drive)))
                continue;
            if (!q.empty() && lower(displayName(k)).find(q) == wstring::npos &&
                lower(installPath(k)).find(q) == wstring::npos &&
                lower(app.target).find(q) == wstring::npos &&
                lower(library::category(app.name)).find(q) == wstring::npos)
                continue;
            list.push_back(k);
        }
        if (!managerFilter)
            stable_partition(list.begin(), list.end(), [&](auto &k) { return !excluded(k); });
    }
    ui.targets = move(list);
    int count = max(1, (int(ui.targets.size()) + 6) / 7);
    managePage = clamp(managePage, 0, count - 1);
    group(211, 324);
    if (ui.targets.empty())
        caption(L"没有符合条件的项目", 256);
    for (int j = 0; j < 7 && j + managePage * 7 < int(ui.targets.size()); j++) {
        auto &k = ui.targets[j + 7 * managePage];
        float y = 235 + j * 46.f;
        bool chosen = librarySelection.contains(k);
        auto rect = centered(509, y, 518, 43);
        bool locate = !omit && !cat.apps.at(k).packaged;
        bool hotRow = zone(620 + j, locate ? RectF(rect.left, rect.top, 716, rect.bottom) : rect);
        if (hotRow || chosen)
            r.roundBox(rect, 12, chosen ? accent() : 0xffffff, a * (chosen ? .47f : .1f));
        if (omit) {
            r.caption(k.size() > 40 ? L"…" + k.substr(k.size() - 39) : k, 265, y, 405, 15, a, 460, 0xffffff,
                      -1);
            r.caption(L"移除", 728, y, 62, 15, a);
            continue;
        }
        bool preferred = families.contains(k) && sources.preferred.contains(families.at(k)) &&
                         sources.preferred.at(families.at(k)) == k;
        auto state = preferred              ? L"默认版本"
                     : folded.contains(k)   ? L"重复入口"
                     : stacked.contains(k)  ? L"已折叠"
                     : hidden.contains(k)   ? L"手动隐藏"
                     : filtered.contains(k) ? L"自动隐藏"
                     : newKeys.contains(k)  ? L"新发现"
                                            : L"显示中";
        if (chosen)
            r.symbol(0xe73e, 271, y, 16, a);
        else
            r.circle(271, y, 7, .45f * a, 1);
        r.caption(displayName(k), 292, y - 8, 341, 15, a, 530, 0xffffff, -1);
        auto &path = installPath(k);
        r.caption(path.size() > 46 ? L"…" + path.substr(path.size() - 45) : path, 292, y + 10, 332, 12,
                  .62f * a, 430, 0xffffff, -1);
        if (locate) {
            bool glow = zone(670 + j, centered(741, y, 44, 42));
            if (glow)
                r.circle(741, y, 16, a * .19f);
            r.symbol(0xe838, 741, y, 15, a * (glow ? 1 : .74f));
        }
        r.caption(state, locate ? 709 : 749, y, 82, 14, a * .86f, 480,
                  newKeys.contains(k) ? 0x88d2ff : 0xffffff, 1);
    }
    button(238, 299, 566, 104, L"上一页");
    button(239, 720, 566, 104, L"下一页");
    r.caption(to_wstring(managePage + 1) + L" / " + to_wstring(count) + L"   ·   " +
                  to_wstring(ui.targets.size()) + L" 项",
              509, 566, 282, 15, .8f * a);
    if (!omit && managerFilter == 4)
        caption(L"点击版本设为默认并折叠其他版本，再点一次展开。", 620);
    else if (!omit) {
        button(630, 311, 622, 131,
               librarySelection.empty() ? L"本页全选" : L"取消 " + to_wstring(librarySelection.size()));
        button(631, 452, 622, 125, L"隐藏");
        button(632, 588, 622, 125, L"恢复", true);
        button(633, 719, 622, 108, L"清除蓝点");
    }
}
