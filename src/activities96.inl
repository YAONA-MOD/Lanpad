HWND owner = nullptr;
Agenda agenda;
Options options;
Motion peek, taskFill, swapTask, counterFade;
Status lastTask;
wstring priorValue;
Motion alertMotion, levelMotion, activityMotion, agendaMotion, dayMotion, alertSize;
Motion taskView, taskExtent, taskRowSize, agendaExtent, visibleMeeting;
enum class Feedback { Meter, Input, Device, Power, Result, WindowsNotice, Accessory, WeChat, DropHint, Staged, Reminder, Error };
Feedback feedback = Feedback::Result;
WeChatSignal wechat;
WeChatSignal::Target chatTarget;
uint64_t alertSerial = 0, pressedAlert = 0;
bool levelOnly() const {
    return feedback == Feedback::Meter;
}
float alertWidth(double at) const {
    return alertSize.value(at);
}
Status alert, active, work, fileWork, focusTime, upcoming;
bool calendarTab = false, taskTab = false;
int dayDirection = 1, taskCount = 0;
array<Task, 4> tasks{};
Task selectedTask = Task::None, pressedTask = Task::None;
bool pressedMedia = false;
int pressedMeeting = -1, pressedEntry = -1;
Date pressedDay{};
int upcomingIndex = -1;
double alertUntil = 0, pauseUntil = 0;
int caps = -1, brightness = -1, lastVolume = -1;
bool muted = false;
SYSTEM_POWER_STATUS battery{};
array<HPOWERNOTIFY, 3> registrations{};
bool calendar() const {
    return !taskTab && (!media.to || calendarTab);
}
float banner(double at) const {
    return clamp1(alertMotion.value(at));
}
float live(double at) const {
    return clamp1(activityMotion.value(at));
}
void refreshMeeting(double at) {
    // The appointment can move in or out of view on a day change or scroll.
    // Reserve a way back to the activity list if it contains other jobs.
    bool duplicate = taskCount == 1 && selectedTask == Task::Meeting && upcomingIndex >= 0 &&
                     (agenda.at(0) == upcomingIndex || agenda.at(1) == upcomingIndex ||
                      agenda.at(2) == upcomingIndex);
    if (flow.to && calendar())
        go(visibleMeeting, float(duplicate), at, .24f, 2);
    else
        visibleMeeting.set(float(duplicate));
}
float footerTask(double at) const {
    return live(at) * (1 - clamp1(visibleMeeting.value(at)) * calendarAmount(at));
}
bool sameReminder() const {
    return feedback == Feedback::Reminder && selectedTask == Task::Meeting && alert.value == active.value;
}
float footerNotice(double at) const {
    return sameReminder() ? 0.f : banner(at);
}
float footer(double at) const {
    return max(footerTask(at), footerNotice(at)) * (1 - clamp1(taskView.value(at)));
}
float contentHeight(double at) const {
    float player = Layout::playerHeight - missingTime(at) * Layout::timelineSpace;
    float base = lerp(lerp(player, agendaExtent.value(at), calendarAmount(at)), taskExtent.value(at),
                      clamp1(taskView.value(at)));
    base = lerp(base, Layout::playerHeight, clamp1(airView.value(at)));
    return lerp(base, shelfHeight, clamp1(shelfView.value(at)));
}
float footerOpacity(const Shape &b, double) const {
    return smooth((b.tray - .7f) / .3f);
}
float calendarAmount(double at) const {
    return 1 - smooth(clamp1(media.value(at))) * (1 - clamp1(agendaMotion.value(at)));
}
bool flash(Status note, double at, Feedback kind = Feedback::Result) {
    if (!note.icon || dialog || (window && !visible) ||
        (kind == Feedback::WindowsNotice && !options[Options::Notifications]) ||
        (kind == Feedback::WeChat && !options[Options::WeChat]) ||
        (kind == Feedback::Meter && !options[Options::Levels]) ||
        ((kind == Feedback::Device || kind == Feedback::Power || kind == Feedback::Input) &&
         !options[Options::System]))
        return false;
    // Coalesce repeated callbacks. A key repeat must not hide a meeting reminder
    // or a failure that still requires attention.
    if (alertUntil > at && !(kind == Feedback::DropHint && feedback == Feedback::Staged) &&
        ((feedback == kind && kind != Feedback::WeChat && kind != Feedback::Accessory && note == alert) ||
         (feedback >= Feedback::Accessory && kind < feedback)))
        return false;
    ++alertSerial;
    chatTarget = {};
    if (note.icon != alert.icon || !alertMotion.to) {
        levelMotion.set(0);
        counterFade.set(1);
    } else if (note.value != alert.value) {
        priorValue = alert.value;
        counterFade.set(0);
        go(counterFade, 1, at, .156f, 2);
    }
    feedback = kind;
    alert = move(note);
    alertUntil = at + (levelOnly() || kind == Feedback::Input ? 1.15 : kind == Feedback::WeChat ? 3.5 :
                       kind == Feedback::Result ? 1.65 : 2.05);
    float width =
        kind == Feedback::Accessory       ? Layout::inner
        : kind == Feedback::WindowsNotice ? clamp(68.f + float(alert.title.size()) * 14, 158.f, 280.f)
        : levelOnly()                     ? Layout::meterWidth
        : kind == Feedback::WeChat
            ? Layout::activityWidth
            : clamp(58.f + min(12.f, float(alert.title.size())) * 14 + (alert.value.empty() ? 0.f : 60.f),
                    134.f, 286.f);
    if (!alertMotion.to)
        alertSize.set(width);
    else
        go(alertSize, width, at, .24f, 2);
    go(alertMotion, 1, at, .305f);
    go(levelMotion, max(0.f, alert.level), at, .235f);
    dirty = true;
    return true;
}
void retireAlert(double at) {
    alertUntil = 0;
    windowBatch = {};
    chatTarget = {};
    go(alertMotion, 0, at, .285f, 3);
}
#include "island_alerts.inl"
#include "island_bluetooth.inl"
#include "island_airpods.inl"
void chatSignal(WeChatSignal::Target target, DWORD foreground, double at) {
    if (!options[Options::WeChat] || !visible || dialog || (source && source->notificationsMuted()) ||
        !wechat.accept(target, foreground, at))
        return;
    if (flash({0xe8f2, L"微信有新消息", L"", -1, 0x78ebae}, at, Feedback::WeChat))
        chatTarget = target;
}
void onShellEvent(WPARAM event, HWND h, double at) {
    if (!options[Options::WeChat] || !visible || dialog)
        return;
    if (event == HSHELL_FLASH) {
        auto target = WeChatSignal::identify(h);
        if (!target.window || blocked(window))
            return;
        QUERY_USER_NOTIFICATION_STATE state{};
        if (SUCCEEDED(SHQueryUserNotificationState(&state)) && state != QUNS_ACCEPTS_NOTIFICATIONS)
            return;
        chatSignal(target, WeChatSignal::processOf(GetForegroundWindow()), at);
    } else if (wechat.last.window &&
               ((event == HSHELL_WINDOWDESTROYED && h == wechat.last.window) ||
                ((event == HSHELL_WINDOWACTIVATED || event == HSHELL_RUDEAPPACTIVATED) &&
                 WeChatSignal::processOf(h) == wechat.last.process))) {
        if (chatTarget == wechat.last)
            retireAlert(at);
        wechat.last = {};
    }
}
Hit noticeHit(double at) const {
    if (alertUntil <= at || banner(at) <= .93f)
        return Notice;
    if (feedback == Feedback::Staged && options[Options::FileJobs])
        return OpenShelf;
    if (feedback == Feedback::Accessory && options[Options::Bluetooth])
        return OpenBluetooth;
    if (feedback == Feedback::WindowsNotice && options[Options::Notifications])
        return OpenNotifications;
    return chatTarget.window && options[Options::WeChat] ? OpenWeChat : Notice;
}
void configureSignals(double at) {
    if (!options[Options::Notifications]) {
        notificationStatus = notices::Access::Allowed;
        if (feedback == Feedback::WindowsNotice)
            retireAlert(at);
    }
    watchWindows(true);
    watchBatteries(true, at);
    wechat.listen(window, options[Options::WeChat]);
    if (!options[Options::WeChat] && chatTarget.window)
        retireAlert(at);
}
void eventVolume(unsigned percent, bool silent, double at) {
    if (percent > 100 || (int(percent) == lastVolume && muted == silent))
        return;
    lastVolume = int(percent);
    muted = silent;
    flash({wchar_t(silent ? 0xe74f : 0xe767), silent ? L"已静音" : L"系统音量",
           silent ? L"静音" : to_wstring(percent) + L"%",
           silent ? 0.f : percent * .01f},
          at, Feedback::Meter);
}
void powerEvent(const POWERBROADCAST_SETTING &event, double at) {
    if (event.PowerSetting == GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS && event.DataLength == sizeof(DWORD)) {
        DWORD n;
        memcpy(&n, event.Data, sizeof(n));
        if (n <= 100 && int(n) != brightness) {
            if (brightness >= 0)
                flash({0xe706, L"屏幕亮度", to_wstring(n) + L"%", n * .01f, 0xffcf72}, at, Feedback::Meter);
            brightness = int(n);
        }
        return;
    }
    SYSTEM_POWER_STATUS current{};
    if (!GetSystemPowerStatus(&current))
        return;
    powerChanged(current, at);
}
void powerChanged(SYSTEM_POWER_STATUS now, double at) {
    auto prev = battery;
    battery = now;
    auto n = now.BatteryLifePercent;
    if (n > 100 || now.BatteryFlag == 255 || (now.BatteryFlag & 128))
        return;
    auto percent = to_wstring(n) + L"%";
    if (now.ACLineStatus == 1 && prev.ACLineStatus == 0)
        flash({0xe945, (now.BatteryFlag & 8) ? L"正在充电" : L"已接入电源", percent, n * .01f, 0x62edb0},
              at, Feedback::Power);
    else if (!now.ACLineStatus && n <= 20 &&
             (prev.ACLineStatus == 1 || prev.BatteryLifePercent > 20 ||
              (n <= 10 && prev.BatteryLifePercent > 10)))
        flash({0xe850, L"电量较低", percent, n * .01f, 0xff8177}, at, Feedback::Power);
}
void startEvents(HWND sink) {
    owner = sink;
    configureSignals(playing::clock());
    agenda.load(dataDir / L"agenda.tsv");
    caps = GetKeyState(VK_CAPITAL) & 1;
    GetSystemPowerStatus(&battery);
    const GUID *types[] = {&GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS, &GUID_ACDC_POWER_SOURCE,
                           &GUID_BATTERY_PERCENTAGE_REMAINING};
    for (int i = 0; i < 3; ++i)
        registrations[i] = RegisterPowerSettingNotification(window, types[i], DEVICE_NOTIFY_WINDOW_HANDLE);
}
const Status &taskStatus(Task id) const {
    switch (id) {
    case Task::Download: return work;
    case Task::Files: return fileWork;
    case Task::Focus: return focusTime;
    case Task::Meeting: return upcoming;
    default: {
        static const Status empty{};
        return empty;
    }
    }
}
void updateActivity(double at, int advance = 0) {
    // Keep the user's selection by source. A new download must not silently
    // replace a selected timer when the order or count of visible jobs changes.
    array<Task, 4> nextTasks{};
    int count = 0, selected = -1;
    auto add = [&](Task id, Options::Kind option) {
        if (!options[option] || !taskStatus(id).icon)
            return;
        if (id == selectedTask)
            selected = count;
        nextTasks[count++] = id;
    };
    add(Task::Download, Options::FileJobs);
    add(Task::Files, Options::FileJobs);
    add(Task::Focus, Options::Focus);
    add(Task::Meeting, Options::Meetings);
    if (tasks != nextTasks) {
        tasks = nextTasks;
        taskCount = count;
        if (count) {
            float row = count <= 2 ? Layout::tallTask : Layout::taskRow;
            if (taskTab && flow.to) {
                go(taskExtent, Layout::taskHeight(count), at, .25f, 2);
                go(taskRowSize, row, at, .25f, 2);
            } else {
                taskExtent.set(Layout::taskHeight(count));
                taskRowSize.set(row);
            }
        }
        dirty = true;
    }
    if (!count) {
        selectedTask = Task::None;
        visibleMeeting.set(0);
        if (taskTab)
            expand(false, at);
        go(peek, 0, at, .14f, 1);
        go(activityMotion, 0, at, .39f, 5);
        return;
    }
    auto id = tasks[(max(0, selected) + advance % count + count) % count];
    auto &next = taskStatus(id);
    if (active != next || selectedTask != id) {
        bool replacing = active.icon && (id != selectedTask || active.icon != next.icon ||
                                         active.title != next.title);
        if (replacing && live(at) > .4f && !reduced) {
            lastTask = active;
            swapTask.set(0);
            go(swapTask, 1, at, .246f, 2);
        } else if (!activityMotion.to || !active.icon) {
            swapTask.set(1);
        }
        if (replacing || !activityMotion.to)
            taskFill.set(max(0.f, next.level));
        else
            go(taskFill, max(0.f, next.level), at, .19f, 1);
        selectedTask = id;
        active = next;
        dirty = true;
    }
    go(activityMotion, 1, at, .45f, 5);
    refreshMeeting(at);
}
void refreshAgendaHeight(double at) {
    float extent = Layout::agendaHeight(agenda.countDay());
    if (calendar() && flow.to)
        go(agendaExtent, extent, at, .24f, 2);
    else
        agendaExtent.set(extent);
}
void calendarTick(time_t stamp, double at) {
    auto day = localDay(stamp);
    if (day != agenda.today) {
        if (agenda.selected == agenda.today)
            agenda.select(day);
        agenda.today = day;
        dirty = true;
    }
    auto previous = move(upcoming);
    upcoming = {};
    upcomingIndex = options[Options::Meetings] ? agenda.next(stamp) : -1;
    if (upcomingIndex >= 0) {
        auto &m = agenda.items[upcomingIndex];
        upcoming = {0xe787, m.title, hm(m.minute), -1, 0xffcf79};
        int minutes = int(ceil(difftime(m.when(), stamp) / 60.));
        upcoming.detail = minutes <= 0 ? L"正在开始" :
                          (m.day == day ? L"今天 · " : L"明天 · ") + to_wstring(minutes) + L" 分钟后开始";
    }
    wstring first, firstTime;
    int total = 0;
    if (taskTab && previous != upcoming)
        dirty = true;
    for (int j = agenda.first(day); options[Options::Meetings] && visible && !dialog &&
                                    j < int(agenda.items.size()); ++j) {
        auto &m = agenda.items[j];
        if (m.day > day + chrono::days(1))
            break;
        if (m.done || m.minute < 0)
            continue;
        auto diff = m.when() - stamp;
        int stage = diff <= 0 && diff >= -59 ? 2 : diff > 0 && diff <= 300 ? 1 : 0;
        if (stage > m.reminded) {
            m.reminded = stage;
            if (!total++) {
                first = options[Options::ShowTitle] ? m.title : stage == 2 ? L"会议开始" : L"会议将开始";
                firstTime = hm(m.minute);
            }
        }
    }
    if (total)
        flash({0xe787, first, total > 1 ? to_wstring(total) + L" 项" : firstTime, -1, 0xffcf79},
              at, Feedback::Reminder);
    refreshAgendaHeight(at);
    updateActivity(at);
}
void editEntry(int index, double at) {
    if (dialog || !owner || index >= int(agenda.items.size()))
        return;
    auto hold = weak_from_this().lock();
    Agenda::Form form{index >= 0 ? agenda.items[index] : Item{agenda.selected, -1, L""}, index >= 0};
    dialog = true;
    auto code = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(961), window, Agenda::editor,
                                LPARAM(&form));
    dialog = false;
    at = playing::clock();
    if (code == IDOK || code == 9613) {
        if (!agenda.store(index, form.item, code == 9613))
            flash({0xe7ba, L"事项保存失败", L"", -1, 0xff8177}, at, Feedback::Error);
        else {
            if (code == IDOK)
                for (int j = 0; j < int(agenda.items.size()); j++)
                    if (agenda.items[j].title == form.item.title && agenda.items[j].day == agenda.selected &&
                        agenda.items[j].minute == form.item.minute) {
                        agenda.scroll = max(0, j - agenda.first(agenda.selected) - 2);
                        break;
                    }
            calendarTick(time(nullptr), at);
        }
    }
    if (!insideIsland)
        leave(at);
    dirty = true;
}
void chooseDay(Date day, double at) {
    if (day == agenda.selected)
        return;
    dayDirection = day > agenda.selected ? 1 : -1;
    agenda.select(day);
    refreshAgendaHeight(at);
    refreshMeeting(at);
    dayMotion.set(0);
    go(dayMotion, 1, at, .22f, 2);
    dirty = true;
}
void requestSearch() {
    if (owner && !dialog)
        PostMessageW(owner, SearchRequest, 0, 0);
}
// 先鼓起，再拉细，最后脱离。回收沿同一条轨迹，悬停时向外让出读数空间。
Shape satellite(double at) const {
    auto b = shape(at);
    // The satellite belongs to a running task. A temporary volume reading
    // never starts a second split/merge or changes the selected task.
    float t = live(at) * clamp1(media.value(at)) * (1 - smooth(b.open / .55f));
    if (t <= .001f)
        return {};
    float bloom = smooth(t / .58f), detached = smooth((t - .62f) / .32f);
    float settle = smooth((t - .72f) / .14f) * (1 - smooth((t - .86f) / .14f));
    float gap = -26 + 32 * smooth(t / .63f) + 4 * detached + 1.75f * settle;
    float rail =
        lerp(Layout::compactHeight, Layout::alertHeight, levelOnly() || sideNotice() ? 0.f : shapedAlert(at));
    float cy = min(b.height, rail) * .5f;
    float r = min(cy, Layout::compactHeight * .5f * bloom + .55f * settle);
    float readout = clamp1(peek.value(at)) * detached;
    float half = r + bloom * 3.5f * (1 - detached) + 22.f * readout;
    float neck = 15.f * bloom * smooth((10 - gap) / 2.5f);
    return {cx + b.half + gap + half, half, 2 * r, r, t, cy - r, neck};
}
Hit panelHit(P p, double at) const {
    if (Layout::contains(layout.nav(0), p, Layout::bandRadius))
        return Search;
    if (Layout::contains(layout.nav(1), p, Layout::bandRadius))
        return taskTab ? Calendar : Add;
    if (media.to && Layout::contains(layout.nav(2), p, Layout::bandRadius))
        return Music;
    if (taskTab) {
        if (footerNotice(at) > .2f && Layout::contains(layout.taskHeader(), p, Layout::bandRadius))
            return noticeHit(at);
        for (int i = 0; i < taskCount; ++i) {
            auto row = layout.job(i, taskRowSize.value(at));
            if (row.bottom <= taskExtent.value(at) - Layout::inset + .5f &&
                Layout::contains(row, p, Layout::bandRadius))
                return Hit(int(Task0) + i);
        }
        return Body;
    }
    if (Layout::contains(layout.week(0), p))
        return WeekBack;
    if (Layout::contains(layout.week(1), p))
        return WeekNext;
    if (Layout::contains(layout.today(), p))
        return Today;
    for (int i = 0; i < 7; ++i)
        if (Layout::contains(layout.day(i), p))
            return Hit(int(Day0) + i);
    if (p.y >= Layout::listTop && p.y < agendaExtent.value(at) - Layout::inset) {
        if (!agenda.countDay() && Layout::contains(layout.emptyDay(), p, Layout::bandRadius))
            return Add;
        for (int i = 0; i < 3; ++i)
            if (Layout::contains(layout.agendaRow(i), p) && agenda.at(i) >= 0)
                return Hit(int(Row0) + i * 2 + (p.x >= layout.right() - Layout::dayRow ? 0 : 1));
    }
    return Body;
}
void showTasks(double at) {
    closeShelf(at);
    if (airView.to)
        closeAir(at);
    if (!taskCount)
        return;
    // The cursor may stay still while the old controls move out from under it.
    hot = Outside;
    go(seekLift, 0, at, .18f);
    taskTab = true;
    calendarTab = false;
    if (!flow.to && flow.value(at) < .03f)
        taskView.set(1);
    else
        go(taskView, 1, at, .28f, 2);
    go(agendaMotion, 0, at, .26f, 2);
    expand(true, at);
}
void showCalendar(bool on, double at) {
    closeShelf(at);
    hot = Outside;
    go(seekLift, 0, at, .18f);
    taskTab = false;
    calendarTab = on;
    refreshAgendaHeight(at);
    go(taskView, 0, at, .28f, 2);
    go(agendaMotion, on ? 1.f : 0.f, at, .28f, 2);
    dirty = true;
}
void visitTask(Task id, double at) {
    if (id == Task::Files && shelfEnabled()) {
        showShelf(at);
        return;
    }
    if (id == Task::Meeting) {
        if (upcomingIndex >= 0 && upcomingIndex < int(agenda.items.size())) {
            auto day = agenda.items[upcomingIndex].day;
            chooseDay(day, at);
            int start = agenda.first(day);
            agenda.scroll = clamp(upcomingIndex - start - 1, 0, max(0, agenda.countDay() - 3));
            refreshMeeting(at);
            showCalendar(true, at);
        }
    } else if (id != Task::None && owner && !dialog) {
        // Only request navigation. A click must never start, cancel or install a job.
        PostMessageW(owner, TaskRequest, WPARAM(id), 0);
    }
}
bool calendarClick(Hit target, double at) {
    if (target == Search) {
        requestSearch();
        return true;
    }
    if (target == Calendar || target == Music) {
        showCalendar(target == Calendar && !calendarTab, at);
        return true;
    }
    if (target >= Task0 && target <= Task3) {
        visitTask(tasks[target - Task0], at);
        return true;
    }
    if (target == Badge) {
        showTasks(at);
        return true;
    }
    if (target == WeekBack || target == WeekNext)
        chooseDay(agenda.selected + chrono::days(target == WeekBack ? -7 : 7), at);
    else if (target == Today)
        chooseDay(agenda.today, at);
    else if (target >= Day0 && target <= Day6)
        chooseDay(agenda.monday() + chrono::days(target - Day0), at);
    else if (target == Add)
        editEntry(-1, at);
    else if (target >= Row0 && target <= Row5) {
        int i = agenda.at((target - Row0) / 2);
        if (i >= 0) {
            if ((target - Row0) % 2)
                editEntry(i, at);
            else {
                auto item = agenda.items[i];
                item.done = !item.done;
                if (!agenda.store(i, item))
                    flash({0xe7ba, L"事项保存失败", L""}, at, Feedback::Error);
                calendarTick(time(nullptr), at);
                dirty = true;
            }
        }
    } else
        return false;
    return true;
}
