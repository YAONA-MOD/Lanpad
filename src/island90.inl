// Keep the opt-in key from v9.0. The music surface owns its entire lifetime.
bool islandOn90 = false;
notch::Options islandOptions;
playing::MusicOptions musicOptions;
void changeMusic(int id) {
    auto o = musicOptions;
    switch (id) {
    case 900:
        o.preferred = (o.preferred + 1) % playing::PlayerCount;
        break;
    case 901:
        o.musicFirst = !o.musicFirst;
        break;
    case 902:
        o.web = !o.web;
        break;
    case 903:
        o.bridge = !o.bridge;
        break;
    case 904:
        o.online = !o.online;
        break;
    case 905:
        o.compact = !o.compact;
        break;
    case 906:
        o.word = !o.word;
        break;
    case 907:
        o.translation = !o.translation;
        break;
    case 908:
        o.offset = max(-5000, o.offset - 200);
        break;
    case 909:
        o.offset = 0;
        break;
    case 910:
        o.offset = min(5000, o.offset + 200);
        break;
    default:
        return;
    }
    if (!test && !atomicWrite(dataDir / L"music.tsv", o.save())) {
        notice(L"未能保存音乐设置");
        return;
    }
    musicOptions = o;
    if (island)
        island->updateMusic(o, playing::clock());
}
array<Motion, notch::Options::Count> islandSwitch;
void loadIslandOptions() {
    auto music = lines(dataDir / L"music.tsv");
    if (!music.empty())
        musicOptions.load(music.front());
    auto v = lines(dataDir / L"island.tsv");
    if (!v.empty())
        islandOptions.load(v.front());
}
double timer90 = 0;
shared_ptr<notch::Island> island;
double nextStatus96 = 0;
UINT_PTR noticeRequest = 0;
bool noticePending = false;
void switchIslandOption(int slot, bool granted = false) {
    if (!test && slot == notch::Options::Notifications && !islandOptions[notch::Options::Notifications] &&
        !granted) {
        ++noticeRequest;
        noticePending = !noticePending;
        if (noticePending)
            notices::request(win, noticeRequest);
        return;
    }
    auto next = islandOptions;
    next.on[slot] = !next.on[slot];
    wstring value;
    for (bool enabled : next.on)
        value += enabled ? L'1' : L'0';
    if (!test && !atomicWrite(dataDir / L"island.tsv", value + L"\n")) {
        notice(L"未能保存灵动岛设置");
        return;
    }
    islandOptions = next;
    animate(islandSwitch[slot], float(next.on[slot]), .28f, 4);
    if (island) {
        auto at = playing::clock();
        island->options = next;
        if (slot == notch::Options::FileJobs) syncShelf(false);
        if (slot == notch::Options::WeChat || slot == notch::Options::Notifications ||
            slot == notch::Options::Bluetooth) {
            island->configureSignals(at);
            if (slot == notch::Options::WeChat && next[notch::Options::WeChat] && !island->wechat.sink)
                notice(L"Windows 暂时无法接收微信任务栏提醒");
        }
        if (slot == notch::Options::Media && island->source) {
            island->source->configure(musicOptions, next[notch::Options::Media]);
            island->checkVisibility = true;
            island->receive(island->source->read(), at);
        }
        island->calendarTick(time(nullptr), at);
        nextStatus96 = 0;
    }
}
void finishPermission(WPARAM token, LPARAM value) {
    if (!noticePending || token != noticeRequest)
        return;
    noticePending = false;
    if (notices::Access(value) == notices::Access::Allowed) {
        if (!islandOptions[notch::Options::Notifications])
            switchIslandOption(notch::Options::Notifications, true);
    } else
        notice(L"无法访问通知，请检查 Windows 的通知隐私设置");
}
void islandWork96() {
    if (!island)
        return;
    double at = playing::clock();
    if (at < nextStatus96)
        return;
    nextStatus96 = at + .124;
    if (!shelfZipResult.empty() && shelfPercent96) {
        int progress = shelfPercent96->load();
        if (island->shelfProgress != progress) {
            island->shelfProgress = progress;
            if (island->shelfOpen) island->dirty = true;
        }
    }
    notch::Status work, fileWork, focusTask;
    if (islandOptions[notch::Options::Focus] && timer90 > now()) {
        double seconds = ceil(max(0., timer90 - now()));
        focusTask = {0xe916, L"专注计时", notch::timestamp(seconds), clamp1(float(seconds / 1500.)),
                     0xaadcff};
    }
    if (islandOptions[notch::Options::FileJobs] && downloading && offered.size && !download.cancel) {
        auto received = download.received.load();
        float value = clamp1(float(received) / offered.size);
        work = {0xe896, L"下载更新", to_wstring(int(value * 100)) + L"%", value};
        work.detail = finder::bytes(received) + L" / " + finder::bytes(offered.size);
    }
    if (islandOptions[notch::Options::FileJobs] && task90.valid() && shelfPercent96 &&
        at - shelfStarted >= .6) {
        int n = clamp(shelfPercent96->load(), 0, 100);
        fileWork = {wchar_t(shelfKind96 == 824 ? 0xe7b8 : 0xeb9f), shelfKind96 == 824 ? L"压缩文件" : L"转换图片",
                    to_wstring(n) + L"%", n * .01f, 0x81e2cb};
        fileWork.detail = to_wstring(shelfFileCount) + L" 项 · " +
                          (shelfKind96 == 824 ? L"ZIP" : shelfKind96 == 825 ? L"PNG" : L"WebP");
    }
    if (work != island->work || fileWork != island->fileWork || focusTask != island->focusTime) {
        island->work = move(work);
        island->fileWork = move(fileWork);
        island->focusTime = move(focusTask);
        island->dirty = true;
        island->updateActivity(at);
    }
}
void syncIsland90() {
    if (test)
        return;
    if (!islandOn90) {
        island.reset();
        return;
    }
    if (!island) {
        island = make_shared<notch::Island>();
        island->options = islandOptions;
        island->music = musicOptions;
        island->wakeOptions = wakeOptions;
        island->shelfAction = [this](notch::Island::ShelfOp op,const Keys &paths) {
            return islandShelfAction(op,paths);
        };
        syncShelf(false);
        island->devicesChanged = [this] {
            if (visible && ui.settings() && hub == 40)
                wakeUntil = max(wakeUntil, now() + .05);
        };
        island->stageFiles = [this](const Keys &paths) {
            return islandOn90 && islandOptions[notch::Options::FileJobs] ? stageShelf90(paths) : size_t{};
        };
        nextStatus96 = 0;
        if (!island->create()) {
            island.reset();
            islandOn90 = false;
            notice(L"无法创建灵动岛");
        } else
            island->startEvents(win);
    }
}
