// Keep the opt-in key from v9.0. The music surface owns its entire lifetime.
bool islandOn90 = false;
double timer90 = 0;
shared_ptr<notch::Island> island;
double nextStatus96 = 0;
void islandWork96() {
    if (!island)
        return;
    double at = playing::clock();
    if (at < nextStatus96)
        return;
    nextStatus96 = at + .124;
    notch::Status work, focusTask;
    if (timer90 > 0) {
        double seconds = ceil(max(0., timer90 - now()));
        focusTask = {0xe916, L"专注计时", notch::timestamp(seconds), clamp1(float(seconds / 1500.)),
                     0xaadcff};
    }
    if (downloading && offered.size && !download.cancel) {
        float value = clamp1(float(download.received.load()) / offered.size);
        work = {0xe896, L"下载更新", to_wstring(int(value * 100)) + L"%", value};
    } else if (task90.valid() && shelfPercent96) {
        int n = clamp(shelfPercent96->load(), 0, 100);
        work = {wchar_t(shelfKind96 == 824 ? 0xe7b8 : 0xeb9f), shelfKind96 == 824 ? L"压缩文件" : L"转换图片",
                to_wstring(n) + L"%", n * .01f, 0x81e2cb};
    }
    if (work != island->work || focusTask != island->focusTime) {
        island->work = move(work);
        island->focusTime = move(focusTask);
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
        if (!island->create()) {
            island.reset();
            islandOn90 = false;
            notice(L"无法创建灵动岛");
        } else
            island->startEvents(win);
    }
}
