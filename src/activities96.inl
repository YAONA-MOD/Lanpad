HWND owner = nullptr;
Agenda agenda;
Motion peek, taskFill, swapTask, counterFade;
Status lastTask;
wstring priorValue;
Motion alertMotion, levelMotion, activityMotion, agendaMotion, dayMotion, alertSize;
bool levelOnly() const {
    return alert.icon == 0xe767 || alert.icon == 0xe74f || alert.icon == 0xe706;
}
float alertWidth(double at) const {
    return alertSize.value(at);
}
Status alert, active, work, focusTime, upcoming;
bool calendarTab = false;
int taskIndex = 0, dayDirection = 1;
double alertUntil = 0;
int caps = -1, brightness = -1, lastVolume = -1;
bool muted = false;
SYSTEM_POWER_STATUS battery{};
array<HPOWERNOTIFY, 3> registrations{};
bool calendar() const {
    return !track.available || calendarTab;
}
float banner(double at) const {
    return clamp1(alertMotion.value(at));
}
float live(double at) const {
    return clamp1(activityMotion.value(at));
}
float footer(double at) const {
    return max(live(at), banner(at));
}
float contentHeight(double at) const {
    return lerp(198.f + 32.f * clamp1(lyricsOpen.value(at)), 220.f, calendarAmount(at));
}
float footerOpacity(const Shape &b, double at) const {
    // A notification can retract while the calendar is opening. Require room
    // below the last row, even when the two springs have opposite velocities.
    float spare = b.height - contentHeight(at);
    return smooth((spare - 24) / 9) * smooth((footer(at) - .46f) / .54f) * smooth((b.open - .82f) / .18f);
}
float calendarAmount(double at) const {
    return 1 - smooth(clamp1(media.value(at))) * (1 - clamp1(agendaMotion.value(at)));
}
void flash(Status note, double at) {
    if (!note.icon)
        return;
    if (note.icon != alert.icon || !alertMotion.to) {
        levelMotion.set(0);
        counterFade.set(1);
    } else if (note.value != alert.value) {
        priorValue = alert.value;
        counterFade.set(0);
        go(counterFade, 1, at, .156f, 2);
    }
    alert = move(note);
    alertUntil = at + 2.05;
    float width = levelOnly() ? 221.f : (alert.title.size() > 7 ? 282.f : 211.f);
    if (!alertMotion.to)
        alertSize.set(width);
    else
        go(alertSize, width, at, .24f, 2);
    go(alertMotion, 1, at, .305f);
    go(levelMotion, max(0.f, alert.level), at, .235f);
    dirty = true;
}
void eventVolume(unsigned percent, bool silent, double at) {
    if (percent > 100 || (int(percent) == lastVolume && muted == silent))
        return;
    lastVolume = int(percent);
    muted = silent;
    flash({wchar_t(silent ? 0xe74f : 0xe767), silent ? L"已静音" : L"系统音量", to_wstring(percent) + L"%",
           silent ? 0.f : percent * .01f},
          at);
}
void powerEvent(const POWERBROADCAST_SETTING &event, double at) {
    if (event.PowerSetting == GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS && event.DataLength == sizeof(DWORD)) {
        DWORD n;
        memcpy(&n, event.Data, sizeof(n));
        if (n <= 100 && int(n) != brightness) {
            if (brightness >= 0)
                flash({0xe706, L"屏幕亮度", to_wstring(n) + L"%", n * .01f, 0xffcf72}, at);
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
        flash({0xe945, (now.BatteryFlag & 8) ? L"正在充电" : L"已接入电源", percent, n * .01f, 0x62edb0}, at);
    else if (!now.ACLineStatus && n <= 20 &&
             (prev.ACLineStatus == 1 || prev.BatteryLifePercent > 20 ||
              (n <= 10 && prev.BatteryLifePercent > 10)))
        flash({0xe850, L"电量较低", percent, n * .01f, 0xff8177}, at);
}
void startEvents(HWND sink) {
    owner = sink;
    agenda.load(dataDir / L"agenda.tsv");
    caps = GetKeyState(VK_CAPITAL) & 1;
    GetSystemPowerStatus(&battery);
    const GUID *types[] = {&GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS, &GUID_ACDC_POWER_SOURCE,
                           &GUID_BATTERY_PERCENTAGE_REMAINING};
    for (int i = 0; i < 3; ++i)
        registrations[i] = RegisterPowerSettingNotification(window, types[i], DEVICE_NOTIFY_WINDOW_HANDLE);
}
void updateActivity(double at, bool advance = false) {
    array<const Status *, 3> jobs{};
    int count = 0;
    for (auto s : {&work, &focusTime, &upcoming})
        if (s->icon)
            jobs[count++] = s;
    if (!count) {
        taskIndex = 0;
        go(peek, 0, at, .14f, 1);
        go(activityMotion, 0, at, .39f, 5);
        return;
    }
    taskIndex = (taskIndex + int(advance)) % count;
    auto next = *jobs[taskIndex];
    if (active != next) {
        bool replacing = active.icon && (active.icon != next.icon || active.title != next.title);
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
        active = move(next);
        dirty = true;
    }
    go(activityMotion, 1, at, .45f, 5);
}
void calendarTick(time_t stamp, double at) {
    auto day = localDay(stamp);
    if (day != agenda.today) {
        if (agenda.selected == agenda.today)
            agenda.select(day);
        agenda.today = day;
        dirty = true;
    }
    upcoming = {};
    int index = agenda.next(stamp);
    if (index >= 0) {
        auto &m = agenda.items[index];
        upcoming = {0xe787, m.title, hm(m.minute), -1, 0xffcf79};
    }
    wstring first, firstTime;
    int total = 0;
    for (auto &m : agenda.items) {
        if (m.done || m.minute < 0 || m.day < day || m.day > day + chrono::days(1))
            continue;
        auto diff = m.when() - stamp;
        int stage = diff <= 0 && diff >= -59 ? 2 : diff > 0 && diff <= 300 ? 1 : 0;
        if (visible && !dialog && stage > m.reminded) {
            m.reminded = stage;
            if (!total++) {
                first = m.title;
                firstTime = hm(m.minute);
            }
        }
    }
    if (total)
        flash({0xe787, first, total > 1 ? to_wstring(total) + L" 项" : firstTime, -1, 0xffcf79}, at);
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
            flash({0xe7ba, L"事项保存失败", L"", -1, 0xff8177}, at);
        else {
            if (code == IDOK)
                for (int j = 0; j < int(agenda.items.size()); j++)
                    if (agenda.items[j].title == form.item.title && agenda.items[j].day == agenda.selected &&
                        agenda.items[j].minute == form.item.minute) {
                        agenda.scroll = max(
                            0, j -
                                   int(lower_bound(agenda.items.begin(), agenda.items.end(), agenda.selected,
                                                   [](auto &i, auto d) { return i.day < d; }) -
                                       agenda.items.begin()) -
                                   2);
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
    float t = live(at) * clamp1(media.value(at)) * (1 - banner(at)) * (1 - smooth(b.open / .55f));
    if (t <= .001f)
        return {};
    float bloom = smooth(t / .58f), detached = smooth((t - .62f) / .32f);
    float settle = smooth((t - .72f) / .14f) * (1 - smooth((t - .86f) / .14f));
    float gap = -26 + 32 * smooth(t / .63f) + 4 * detached + 1.75f * settle;
    float cy = min(b.height * .5f, 19.5f);
    float r = min(cy - 1.5f, 17 * bloom + .55f * settle);
    float readout = clamp1(peek.value(at)) * detached;
    float half = r + bloom * (1.25f + 2.4f * (1 - detached)) + 18.f * readout;
    float neck = 15.f * bloom * smooth((10 - gap) / 2.5f);
    return {cx + b.half + gap + half, half, 2 * r, r, 0, t, cy - r, neck};
}
Hit calendarHit(P p) const {
    float x = p.x - cx;
    if (p.y < 53) {
        if (x > 130)
            return Search;
        if (x > 91)
            return Add;
        if (x > 48 && track.available)
            return Calendar;
        if (x >= -67 && x < -31)
            return WeekBack;
        if (x >= -31 && x < 5)
            return WeekNext;
        if (x < -67)
            return Today;
    }
    if (p.y >= 54 && p.y < 107 && abs(x) < 168)
        return Hit(int(Day0) + clamp(int((x + 168) / 48), 0, 6));
    if (p.y >= 110 && p.y < 209 && abs(x) < 172) {
        int row = int((p.y - 110) / 33);
        if (agenda.at(row) >= 0)
            return Hit(int(Row0) + 2 * row + (x > 126 ? 0 : 1));
        if (!agenda.countDay())
            return Add;
    }
    return Body;
}
bool calendarClick(Hit target, double at) {
    if (target == Search) {
        requestSearch();
        return true;
    }
    if (target == Calendar) {
        calendarTab = !calendarTab;
        go(agendaMotion, calendarTab ? 1.f : 0.f, at, .31f, 2);
        return true;
    }
    if (target == Badge) {
        if (!flow.to)
            expand(true, at);
        else
            updateActivity(at, true);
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
                    flash({0xe7ba, L"事项保存失败", L""}, at);
                calendarTick(time(nullptr), at);
                dirty = true;
            }
        }
    } else
        return false;
    return true;
}
