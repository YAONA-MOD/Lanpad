// 与右键菜单共用玻璃表面和弹簧。工作线程只接收快照，不访问正在更新的网格。
using RemoveState = removal::State;
using Route = removal::Route;
static constexpr UINT_PTR removalTimer = 94;
removal::Plan removalPlan;
RemoveState removalState = RemoveState::Identify;
future<removal::Plan> removalJob;
shared_ptr<removal::Progress> removeProgress;
bool resumeRemoval = false, approveCleanup = false;
int removalPage = 0, removalDetail = -1;
Motion removeIn;
double removalSince = 0;

static wstring removalSize(uint64_t bytes) {
    wchar_t s[64];
    if (bytes >= 1073741824ULL)
        swprintf_s(s, L"%.2f GiB", bytes / 1073741824.);
    else if (bytes >= 1048576)
        swprintf_s(s, L"%.1f MiB", bytes / 1048576.);
    else
        swprintf_s(s, L"%.1f KiB", bytes / 1024.);
    return s;
}
void removalStep(RemoveState state) {
    removalState = state;
    removalSince = t;
    removalPage = 0;
    removalDetail = -1;
    approveCleanup = false;
    if (ui.removing()) {
        ui.hover = ui.pressed = ui.keyFocus = 0;
        ui.keyboard = false;
        ui.zones.clear();
        removeIn.set(0);
        animate(removeIn, 1, .21f, 1);
    }
}
void presentRemoval(P pivot) {
    beginChrome(Pop::Remove, pivot);
    ui.key = removalPlan.key;
    ui.frame = centered(cx(), cy(), 648, 532);
    removeIn.set(1);
    if (!removalJob.valid())
        resumeRemoval = false;
}
void queueRemoval(RemoveState state) {
    if (test || removalJob.valid())
        return;
    removalStep(state);
    removeProgress = make_shared<removal::Progress>();
    resumeRemoval = state != RemoveState::Identify;
    try {
        removalJob = async(launch::async, [p = removalPlan, state, progress = removeProgress]() mutable {
            auto init = RoInitialize(state == RemoveState::Identify || p.route == Route::Store
                                         ? RO_INIT_MULTITHREADED
                                         : RO_INIT_SINGLETHREADED);
            if (FAILED(init))
                throw runtime_error("COM");
            struct Guard {
                ~Guard() { RoUninitialize(); }
            } guard;
            if (state == RemoveState::Identify)
                return removal::identify(move(p), *progress);
            if (state == RemoveState::Waiting) {
                if (!removal::launch(p, *progress))
                    throw runtime_error("unconfirmed");
                p.removed = true;
            } else if (state == RemoveState::Scanning)
                removal::residuals(p, *progress);
            else if (state == RemoveState::Cleaning)
                removal::cleanSelected(p, *progress);
            return move(p);
        });
        SetTimer(win, removalTimer, 90, nullptr);
    } catch (...) {
        resumeRemoval = false;
        removalPlan.reason = L"无法启动后台任务，请稍后重试。";
        removalStep(RemoveState::Failed);
    }
}
void startRemoval() {
    if (!cat.apps.contains(ui.key))
        return;
    auto pivot = ui.idx >= 0 ? grid(inFolder()).pos(cx(), ui.idx) : mouse;
    if (removalJob.valid() || resumeRemoval) {
        presentRemoval(pivot);
        return;
    }
    removalPlan = {};
    removalPlan.key = ui.key;
    removalPlan.app = cat.apps.at(ui.key);
    removalPlan.name = displayName(ui.key);
    presentRemoval(pivot);
    removalStep(RemoveState::Identify);
    queueRemoval(RemoveState::Identify);
}
void removedFromGrid() {
    if (cat.apps.contains(removalPlan.key) && cat.apps.at(removalPlan.key).target == removalPlan.app.target) {
        bool sub = inFolder();
        auto g = grid(sub);
        auto before = list(sub);
        broken.insert(removalPlan.key);
        applyFilters();
        refreshVisible();
        auto &after = list(sub);
        // 只在确认原目标消失后，让同页相邻图标沿原坐标弹回空位。
        int start = current(sub) * g.capacity();
        for (int i = start; !reduced && i < min(int(after.size()), start + g.capacity()); i++) {
            if (i + 1 >= int(before.size()) || after[i] != before[i + 1])
                continue;
            auto from = g.pos(cx(), i + 1), to = g.pos(cx(), i);
            auto &d = shifts[after[i]];
            d.x.set(from.x - to.x);
            d.y.set(from.y - to.y);
            animate(d.x, 0, .34f, 4);
            animate(d.y, 0, .34f, 4);
        }
        invalidateLayer(.38f);
    }
    if (scanning.valid())
        rescanProject = true;
    scanAsync(false);
}
void pollRemoval() {
    if (!removalJob.valid()) {
        KillTimer(win, removalTimer);
        return;
    }
    if (removalJob.wait_for(chrono::seconds(0)) != future_status::ready) {
        if (ui.removing() && visible)
            wakeUntil = max(wakeUntil, t + .12);
        return;
    }
    KillTimer(win, removalTimer);
    auto prev = removalState;
    bool canceled = removeProgress->cancel;
    try {
        removalPlan = removalJob.get();
        if (prev == RemoveState::Waiting) {
            if (!canceled && (!visible || !opening.to)) {
                if (!visible)
                    show();
                else
                    reveal(true);
            }
            if (!canceled && !quick && (!ui.active() || ui.removing()))
                presentRemoval({cx(), cy()});
            removedFromGrid();
            if (canceled) {
                resumeRemoval = false;
                return;
            }
            queueRemoval(RemoveState::Scanning);
            return;
        }
        removalStep(prev == RemoveState::Identify   ? RemoveState::Confirm
                    : prev == RemoveState::Scanning ? RemoveState::Review
                                                    : RemoveState::Done);
    } catch (...) {
        removalPlan.reason =
            prev == RemoveState::Waiting    ? L"未确认卸载完成，可能已取消、仍在进行或需要重启。"
            : prev == RemoveState::Cleaning ? L"清理已停止。请检查文件或应用状态是否发生变化。"
            : prev == RemoveState::Scanning ? L"未能完成关联项目检查。"
                                            : L"无法读取应用信息，请使用系统设置。";
        removalStep(RemoveState::Failed);
    }
    if (!canceled && resumeRemoval && prev == RemoveState::Cleaning) {
        if (!visible)
            show();
        else if (!opening.to) {
            reveal(true);
            presentRemoval({cx(), cy()});
        }
    }
    resumeRemoval = !canceled && prev != RemoveState::Identify && !(ui.removing() && ui.open.to && visible);
    wakeUntil = max(wakeUntil, t + .2);
}
void removalAction(int id) {
    auto &p = removalPlan;
    if (id == 700) {
        if (removalDetail >= 0 || approveCleanup) {
            removalDetail = -1;
            approveCleanup = false;
            ui.keyFocus = ui.pressed = 0;
            ui.zones.clear();
            wakeUntil = max(wakeUntil, t + .12);
            return;
        }
        if (removalJob.valid() && removalState != RemoveState::Cleaning)
            removeProgress->cancel = true;
        resumeRemoval = false;
        closeChrome();
        return;
    }
    if (removalJob.valid() || !ui.open.to)
        return;
    if (id == 705 && p.route == Route::System && p.record.hive && !p.shared) {
        p.inspectOnly = true;
        queueRemoval(RemoveState::Scanning);
        return;
    }
    if (removalState == RemoveState::Review && removalDetail < 0 && !approveCleanup) {
        int pages = max(1, (int(p.items.size()) + 3) / 4);
        if (id == 703 || id == 704) {
            removalPage = clamp(removalPage + (id == 703 ? -1 : 1), 0, pages - 1);
            ui.pressed = ui.keyFocus = 0;
            ui.zones.clear();
        }
        if (id >= 710 && id < 714) {
            int i = removalPage * 4 + id - 710;
            removal::toggle(p.items, i);
        }
        if (id >= 720 && id < 724) {
            int i = removalPage * 4 + id - 720;
            if (i < int(p.items.size())) {
                removalDetail = i;
                ui.zones.clear();
                ui.keyFocus = 0;
            }
        }
        wakeUntil = max(wakeUntil, t + .1);
    }
    if (id == 702) {
        if (!test) {
            closeChrome(true);
            hide();
            ShellExecuteW(nullptr, L"open", L"ms-settings:appsfeatures", nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }
    if (id != 701 || t - removalSince < .35 || removalDetail >= 0)
        return;
    if (removalState == RemoveState::Confirm && p.route != Route::System) {
        if (test)
            return;
        queueRemoval(RemoveState::Waiting);
        if (removalJob.valid() && p.route != Route::Store)
            hide();
    } else if (removalState == RemoveState::Review && any_of(p.items.begin(), p.items.end(), [](auto &i) {
                   return i.selected && i.kind != removal::Kind::Inspect;
               })) {
        if (!approveCleanup) {
            approveCleanup = true;
            ui.zones.clear();
            ui.pressed = ui.keyFocus = 0;
            removalSince = t;
            removeIn.set(0);
            animate(removeIn, 1, .22f, 1);
        } else {
            queueRemoval(RemoveState::Cleaning);
            // 让 Windows 的回收站确认窗口显示在前面。
            if (removalJob.valid() && any_of(p.items.begin(), p.items.end(), [](auto &i) {
                    return i.selected && i.kind == removal::Kind::File;
                }))
                hide();
        }
    }
}
void paintRemoval() {
    auto &p = removalPlan;
    auto state = removalState;
    auto a = chromeAlpha(ui.open);
    ui.zones.clear();
    auto zone = [&](int id, Box b) {
        ui.zones.emplace_back(id, Chrome::local(ui.frame, b.left, b.top, Chrome::w(b), Chrome::h(b)));
        focusRect(id, b, 12, a);
        return ui.hover == id;
    };
    auto button = [&](int id, float x, float y, float w, wstring label, bool danger = false) {
        auto b = centered(x, y, w, 46);
        bool hot = zone(id, b);
        b = Chrome::scale(b, {x, y}, 1 - .035f * downAmount(id));
        if (danger)
            r.gradient(b, 15, 0xec5962, 0xca2944, a, hot ? a * .78f : a, true);
        else
            r.roundBox(b, 15, 0xffffff, (hot ? .22f : .11f) * a);
        r.roundBox(b, 15, 0xffffff, .18f * a, .8f);
        r.caption(label, x, y, w - 10, 16, a, 550);
    };
    auto text = [&](wstring str, float y, int sz = 16, float alpha = .85f, UINT color = 0xffffff) {
        r.caption(str, 324, y, 576, sz, alpha * a, sz >= 22 ? 620 : 450, color);
    };
    auto path = [&](wstring s, float y, int rows) {
        // 固定宽度分行呈现真实路径，不让末尾的文件名被单行省略号遮住。
        int pos = 0;
        for (int row = 0; row < rows && pos < int(s.size()); ++row) {
            int end = pos, width = 0;
            while (end < int(s.size()) && width + (s[end] < 128 ? 9 : 16) <= 552) {
                width += s[end] < 128 ? 9 : 16;
                end++;
            }
            text(s.substr(pos, end - pos), y + row * 21, 14, .93f, 0xc4e7ff);
            pos = end;
        }
    };
    r.roundBox(RectF(1, 1, 647, 531), 28, 0x06162f, .35f * a);
    if (auto found = cat.apps.find(p.key); found != cat.apps.end()) {
        // 打开时图标从网格飞到标题栏，退出沿同一路径收回。
        auto box = animatedChrome();
        float scale = Chrome::w(box) / Chrome::w(ui.frame);
        float v = reduced ? 1.f : clamp1(ui.open.value(t));
        r.icon(found->second, lerp((ui.anchor.x - box.left) / scale, 59.f, v),
               lerp((ui.anchor.y - box.top) / scale, 56.f, v), lerp(80.f, 54.f, v), a);
    } else
        brand(59, 56, 54, a);
    r.caption(p.name, 103, 45, 510, 22, a, 600, 0xffffff, -1);
    wstring route = p.route == Route::Win32      ? L"官方卸载程序"
                    : p.route == Route::MSI      ? L"Windows Installer"
                    : p.route == Route::Steam    ? L"Steam"
                    : p.route == Route::Store    ? L"Windows 应用包"
                    : p.route == Route::Portable ? L"疑似便携应用"
                                                 : L"Windows 应用管理";
    if (lower(p.name) != lower(p.app.name))
        route += L"  ·  " + p.app.name;
    r.caption(state == RemoveState::Identify ? L"识别应用来源" : route, 103, 73, 500, 14, a * .75f, 450,
              0xffffff, -1);
    r.line(32, 106, 616, 106, 1, .16f * a);
    a *= clamp1(removeIn.value(t));
    if (state == RemoveState::Identify || state == RemoveState::Waiting || state == RemoveState::Scanning ||
        state == RemoveState::Cleaning) {
        int n = removeProgress ? removeProgress->visited.load() : 0;
        auto bytes = removeProgress ? removeProgress->bytes.load() : 0;
        // 流光仅表示工作进行中，不虚构完成百分比。
        r.circle(324, 195, 34, .15f * a, 4);
        for (int i = 0; i < 32; i++) {
            float v = i / 32.f, angle = v * 4.5f + (reduced ? 0 : float(t * 4 + .24 * sin(t * 4)));
            r.circle(324 + 34 * cosf(angle), 195 + 34 * sinf(angle), 2.2f, a * v, 0, 0x9ee6ff);
        }
        text(state == RemoveState::Identify   ? L"正在核对安装信息"
             : state == RemoveState::Waiting  ? L"等待卸载完成"
             : state == RemoveState::Cleaning ? L"正在复核并清理"
                                              : L"正在检查残留",
             278, 25, 1);
        text(state == RemoveState::Waiting
                 ? L"请在卸载窗口中完成操作。停止等待不会中断外部程序。"
                 : L"已检查 " + to_wstring(n) + L" 个文件   ·   " + removalSize(bytes),
             329);
        button(700, 324, 475, 205,
               state == RemoveState::Waiting    ? L"停止等待"
               : state == RemoveState::Cleaning ? L"后台继续"
                                                : L"取消");
    } else if (state == RemoveState::Confirm) {
        bool portable = p.route == Route::Portable;
        text(portable                   ? L"将整个文件夹移入回收站？"
             : p.route == Route::System ? L"请在系统中核对应用"
                                        : L"卸载这个应用？",
             157, 26, 1);
        text(p.route == Route::System  ? p.reason
             : portable                ? L"包括其中的配置、存档和个人文件。请先确认这是独立目录。"
             : p.route == Route::Store ? L"将移除当前用户的整个应用包及其本地数据，请先备份。"
                                       : L"先运行原卸载程序，确认完成后再列出残留供你选择。",
             209, 16, .94f);
        r.roundBox(RectF(30, 244, 618, 407), 18, 0x061329, .28f * a);
        text(portable ? to_wstring(p.portable.files) + L" 个文件   ·   " + removalSize(p.portable.bytes)
             : p.route == Route::Store  ? L"应用包"
             : p.route == Route::MSI    ? L"产品代码"
             : p.route == Route::System ? L"启动目标"
                                        : L"卸载程序",
             269, 14, .75f);
        path(portable                   ? removal::parent(p)
             : p.route == Route::Store  ? p.identity
             : p.route == Route::MSI    ? p.record.key
             : p.route == Route::System ? p.app.target
                                        : p.tool,
             302, 5);
        if (p.route == Route::System && p.record.hive && !p.shared) {
            button(700, 112, 475, 158, L"取消");
            button(705, 298, 475, 185, L"查看关联项目");
            button(702, 512, 475, 208, L"打开已安装的应用");
        } else {
            button(700, 173, 475, 282, L"取消");
            if (p.route == Route::System)
                button(702, 475, 475, 282, L"打开已安装的应用");
            else
                button(701, 475, 475, 282, portable ? L"移入回收站" : L"确认卸载", true);
        }
    } else if (state == RemoveState::Review && !p.items.empty()) {
        int count = 0;
        uint64_t bytes = 0;
        for (auto &item : p.items)
            if (item.selected && item.kind != removal::Kind::Inspect) {
                count++;
                bytes += item.snapshot.bytes;
            }
        if (removalDetail >= 0) {
            auto &item = p.items.at(removalDetail);
            text(item.title, 154, 23, 1);
            path(item.path, 202, 9);
            text(item.kind == removal::Kind::Inspect ? L"归属不确定或受系统管理，仅供核对。"
                 : item.kind == removal::Kind::Value
                     ? L"只移除这个值。备份保存在 data\\UninstallBackups。"
                     : to_wstring(item.snapshot.files) + L" 个文件   ·   " + removalSize(item.snapshot.bytes),
                 413);
            button(700, 324, 475, 220, L"返回清单");
            return;
        }
        if (approveCleanup) {
            text(L"清理选中的 " + to_wstring(count) + L" 项？", 192, 26, 1);
            text(removalSize(bytes), 242, 22, 1, 0xb2ddff);
            text(L"选中的目录会连同全部内容一起移入回收站。", 311);
            text(L"注册表值先备份到 data\\UninstallBackups，再移除。", 347);
            button(700, 173, 475, 282, L"返回清单");
            button(701, 475, 475, 282, L"确认清理", true);
            return;
        }
        text(wstring(p.inspectOnly ? L"关联项目   ·   " : L"卸载完成   ·   ") + to_wstring(p.items.size()) +
                 L" 项待核对",
             137, 21, 1);
        int pages = (int(p.items.size()) + 3) / 4;
        for (int row = 0; row < 4; row++) {
            int itemIndex = removalPage * 4 + row;
            if (itemIndex >= int(p.items.size()))
                break;
            auto &item = p.items[itemIndex];
            float y = 199 + row * 59;
            auto b = centered(324, y, 588, 54);
            bool view = item.kind == removal::Kind::Inspect;
            bool hot = zone(720 + row, RectF(89, y - 26, 616, y + 26));
            if (!view)
                hot = zone(710 + row, RectF(30, y - 26, 88, y + 26)) || hot;
            r.roundBox(b, 13, 0xffffff, a * (hot ? .15f : .065f));
            if (view)
                r.symbol(0xe72e, 59, y, 17, .68f * a);
            else {
                r.roundBox(centered(59, y, 21, 21), 6, item.selected ? accent() : 0xffffff,
                           a * (item.selected ? 1 : .45f), item.selected ? 0 : 1.3f);
                if (item.selected)
                    mark(59, y, 13, a);
            }
            r.caption(item.title, 91, y - 10, 360, 16, a, 550, 0xffffff, -1);
            r.caption(item.path, 91, y + 12, 449, 13, a * .77f, 400, 0xffffff, -1);
            r.caption(view                                ? L"仅查看"
                      : item.kind == removal::Kind::Value ? L"备份后移除"
                                                          : removalSize(item.snapshot.bytes),
                      576, y - 8, 130, 14, a * .85f, 450, 0xffffff, 1);
            r.symbol(0xe76c, 596, y, 13, a * .75f);
        }
        text(L"已选 " + to_wstring(count) + L" 项  ·  " + removalSize(bytes) + L"      " +
                 to_wstring(removalPage + 1) + L" / " + to_wstring(pages),
             428, 14);
        for (int j = 0; j < 2; j++)
            if (j ? removalPage + 1 < pages : removalPage > 0) {
                float x = j ? 586 : 62;
                bool hot = zone(703 + j, centered(x, 428, 50, 34));
                r.symbol(j ? 0xe76c : 0xe76b, x, 428, 15, a * (hot ? 1 : .72f));
            }
        button(700, 173, 480, 282, p.inspectOnly ? L"返回" : L"跳过");
        if (count)
            button(701, 475, 480, 282, L"清理选中项…", true);
        else if (p.inspectOnly)
            button(702, 475, 480, 282, L"打开已安装的应用");
        else
            r.caption(L"勾选左侧方框后清理", 475, 480, 275, 14, .74f * a);
    } else {
        bool fail = state == RemoveState::Failed;
        float size = clamp1(removeIn.value(t));
        r.circle(324, 205, 36 * size, .19f * a, 0, fail ? 0xff9868 : 0x75e9cc);
        if (fail)
            r.symbol(0xe946, 324, 205, 34, a);
        else
            mark(324, 205, 30 * size, a);
        text(fail                         ? L"操作未完成"
             : state == RemoveState::Done ? L"清理结束"
             : p.inspectOnly              ? L"检查完成"
                                          : L"卸载完成",
             282, 25, 1);
        text(fail ? p.reason
             : state == RemoveState::Done
                 ? L"已处理 " + to_wstring(p.cleaned) + L" 项，跳过 " + to_wstring(p.skipped) + L" 项"
             : p.route == Route::Store ? L"当前用户的应用包已移除。"
                                       : L"未发现可列出的关联项目。",
             331);
        if (fail) {
            button(700, 173, 475, 282, L"关闭");
            button(702, 475, 475, 282, L"打开已安装的应用");
        } else
            button(700, 324, 475, 216, L"完成");
    }
}
