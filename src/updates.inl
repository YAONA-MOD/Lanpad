release::Preferences updatePrefs;
release::Transfer download;
future<release::Result> updateTask;
release::Info offered;
wstring updateMessage;
Motion updateToggle;
bool downloading = false, manualCheck = false, pendingOffer = false;
bool hasOffer() const {
    return offered.version > release::current;
}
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
    if (!pendingOffer || !hasOffer() || !visible || quick || ui.active() || captured || arranging || moving ||
        !opened.empty() || searching() || !opening.to || !dockDown.empty())
        return;
    pendingOffer = false;
    openSettings();
    setHub(20);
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
        if (ui.settings() && hub == 20)
            pendingOffer = false;
        if (!visible)
            updateBalloon(L"岚 " + release::label(offered.version) + L" 可用",
                          L"点击查看更新内容，确认后下载并重启。");
        else if (!ui.active() && !captured && opening.to)
            SetTimer(win, 82, 350, nullptr);
    }
}
void updateAction(int id) {
    if (id == 540) {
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
        if (!updatePrefs.enabled)
            pendingOffer = false;
        animate(updateToggle, float(updatePrefs.enabled), .28f, 4);
        if (updatePrefs.enabled && !hasOffer())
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
    updatePrefs.remindAt = id == 544 ? time(nullptr) + 86400 : 0;
    if (!test && !updatePrefs.save()) {
        updatePrefs = before;
        notice(L"无法保存更新偏好");
        return;
    }
    pendingOffer = false;
    closeChrome();
    notice(id == 545 ? L"已跳过此版本，可手动检查更新" : L"将在 24 小时后提醒");
}
void updateSchedule() {
    KillTimer(win, 80);
    SetTimer(win, 80, 6 * 60 * 60 * 1000, nullptr);
    if (updatePrefs.enabled && !updateTask.valid() && !test)
        beginTransfer(false, false);
}
