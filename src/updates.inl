ReleaseCard releaseCard;
release::Preferences updatePrefs;
release::Transfer download;
future<release::Result> updateTask;
release::Info offered;
wstring updateMessage;
Motion updateToggle;
bool downloading = false, manualCheck = false, pendingOffer = false;
bool hasOffer() const { return offered.version > release::current; }
void updateBalloon(const wstring &title, const wstring &body) {
    if (test || !win)
        return;
    NOTIFYICONDATAW ni = {sizeof(ni)};
    ni.hWnd = win;
    ni.uID = 1;
    ni.uFlags = NIF_INFO;
    ni.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcsncpy_s(ni.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(ni.szInfo, body.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &ni);
}
void beginTransfer(bool install, bool manual) {
    if (updateTask.valid()) {
        if (manual)
            manualCheck = true;
        return;
    }
    if (test || !win || (install && !hasOffer()))
        return;
    updateMessage.clear();
    releaseCard.close();
    pendingOffer = false;
    downloading = install;
    manualCheck = manual;
    download.cancel = false;
    download.received = 0;
    try {
        updateTask = async(launch::async, release::transfer, install ? offered : release::Info{},
                           ref(download), home / L"Updates");
        SetTimer(win, 81, install ? 65 : 180, nullptr);
    } catch (...) {
        downloading = false;
        updateMessage = L"后台任务启动失败，请重试";
    }
    wakeUntil = max(wakeUntil, t + .28);
}
void displayOffer() {
    if (test || !win || !pendingOffer || !hasOffer() || !updatePrefs.prompt(offered.version, time(nullptr)))
        return;
    if (ui.settings() && hub == 20) {
        pendingOffer = false;
        return;
    }
    QUERY_USER_NOTIFICATION_STATE state{};
    bool quiet = SUCCEEDED(SHQueryUserNotificationState(&state)) && state != QUNS_ACCEPTS_NOTIFICATIONS;
    if (quiet || captured || moving || (visible && quick)) {
        SetTimer(win, 82, 60000, nullptr);
        return;
    }
    pendingOffer = false;
    if (releaseCard.open(win, offered, reduced)) {
        updatePrefs.notified = offered.version;
        updatePrefs.save();
    } else
        updateBalloon(L"岚 " + release::label(offered.version) + L" 已发布",
                      L"点击查看更新内容，确认后下载并重启。");
}
// Consume only the button actually released inside this card. Never use a
// message parameter or notification text to choose the download target.
void cardAction() {
    int id = exchange(releaseCard.clicked, 0);
    if (!id || !hasOffer() || updateTask.valid() || !updatePrefs.enabled ||
        offered.version != releaseCard.clickedVersion)
        return;
    if (id == ReleaseCard::Later) {
        updatePrefs.notified = 0;
        updatePrefs.postponed = offered.version;
        updatePrefs.remindAt = time(nullptr) + 86400;
        if (!test && !updatePrefs.save())
            updateBalloon(L"岚 · 稍后提醒", L"未能保存提醒时间，请检查目录权限。");
    } else if (id == ReleaseCard::Update) {
        beginTransfer(true, true);
        if (!test && downloading)
            updateBalloon(L"岚 · 正在更新", L"校验完成后将自动重启岚，保留布局和设置。");
    }
}
void updatePoll() {
    if (visible && ui.settings() && (hub == 20 || hub == 8))
        wakeUntil = max(wakeUntil, t + .09);
    if (!updateTask.valid()) {
        KillTimer(win, 81);
        return;
    }
    if (updateTask.wait_for(chrono::milliseconds(0)) != future_status::ready)
        return;
    KillTimer(win, 81);
    release::Result result;
    try {
        result = updateTask.get();
    } catch (...) {
        result.error = L"操作失败，请重试";
    }
    bool install = downloading;
    downloading = false;
    if (!install && !manualCheck && !updatePrefs.enabled)
        return;
    updateMessage = result.error;
    if (install) {
        if (download.cancel) {
            error_code ec;
            fs::remove(home / L"Updates" / L"online.lpu", ec);
            updateMessage = L"已取消下载";
        } else if (updateMessage.empty()) {
            wchar_t exe[32768]{};
            GetModuleFileNameW(nullptr, exe, 32768);
            if (release::startHelper(exe, !visible, true)) {
                DestroyWindow(win);
                return;
            }
            updateMessage = L"无法启动安装，请检查目录权限后重试";
        }
        if (!visible && !download.cancel)
            updateBalloon(L"岚 · 更新未完成", updateMessage);
        return;
    }
    if (!updateMessage.empty())
        return;
    offered = move(result.info);
    if (!hasOffer()) {
        updateMessage = L"已是最新版本";
        return;
    }
    if (!manualCheck && updatePrefs.prompt(offered.version, time(nullptr))) {
        pendingOffer = true;
        displayOffer();
    }
}
void updateAction(int id) {
    if (id == 540) {
        releaseCard.close();
        setHub(20);
        pendingOffer = false;
        return;
    }
    if (id == 541) {
        updatePrefs.enabled = !updatePrefs.enabled;
        if (!test && !updatePrefs.save()) {
            updatePrefs.enabled = !updatePrefs.enabled;
            notice(L"无法保存更新偏好");
            return;
        }
        if (!updatePrefs.enabled) {
            pendingOffer = false;
            releaseCard.close();
        }
        animate(updateToggle, float(updatePrefs.enabled), .28f, 4);
        if (updatePrefs.enabled)
            beginTransfer(false, false);
        return;
    }
    if (id == 542) {
        beginTransfer(false, true);
        return;
    }
    if (id == 546) {
        if (downloading)
            download.cancel = true;
        return;
    }
    if (!hasOffer() || updateTask.valid())
        return;
    if (id == 543) {
        beginTransfer(true, true);
        return;
    }
    if (id != 544 && id != 545)
        return;
    auto before = updatePrefs;
    updatePrefs.skipped = id == 545 ? offered.version : 0;
    updatePrefs.notified = 0;
    updatePrefs.postponed = id == 544 ? offered.version : 0;
    updatePrefs.remindAt = id == 544 ? time(nullptr) + 86400 : 0;
    if (!test && !updatePrefs.save()) {
        updatePrefs = before;
        notice(L"无法保存更新偏好");
        return;
    }
    pendingOffer = false;
    releaseCard.close();
    closeChrome();
    notice(id == 545 ? L"已跳过此版本，可手动检查更新" : L"将在 24 小时后提醒");
}
void updateSchedule() {
    KillTimer(win, 80);
    SetTimer(win, 80, 60 * 60 * 1000, nullptr);
    if (updatePrefs.enabled && !updateTask.valid() && !test)
        beginTransfer(false, false);
}
