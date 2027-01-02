// No media session, real keyboard events or user calendar required.
{
    using notch::Layout;
    using notch::Task;
    using notch::Options;
    const auto &grid = Island::layout;
    const notch::Status download{0xe896, L"下载更新", L"68%", .68f};
    const notch::Status files{0xe7b8, L"压缩文件", L"37%", .37f};
    const notch::Status timer{0xe916, L"专注计时", L"12:34", .50f};
    const notch::Status meeting{0xe787, L"项目会", L"13:30", -1};
    auto paused = sample;
    paused.track.playing = false;
    Island music;
    music.receive(paused, 0);
    music.tick(1);
    expect(music.resting(1), "stale paused browser session does not surface");
    music.receive(sample, 2);
    music.receive(paused, 3);
    music.receive(paused, 25);
    music.tick(30);
    expect(music.media.to && music.pauseUntil == 33, "pause grace not prolonged by metadata callbacks");
    music.tick(34);
    expect(!music.media.to && music.resting(35), "inactive media returns to sleeping grip");
    music.receive(sample, 36);
    music.pointerDown({x, 5}, 37);
    music.pointerUp({x, 5}, 37.04);
    expect(music.flow.to && !music.calendar() && !music.taskTab, "quick click opens playing session");
    music.receive(paused, 38);
    music.tick(69);
    expect(music.media.to, "paused session stays while controls in use");
    music.leave(70);
    music.tick(70.26);
    music.tick(71);
    expect(music.resting(72), "pause grace ends after pointer exit");
    music.tick(72);
    expect(!music.track.available && !music.cover.photo, "expired paused session releases display metadata");
    auto stale = paused;
    stale.track.source = L"browser";
    stale.track.revision += 5;
    music.receive(sample, 73);
    music.receive(stale, 74);
    expect(!music.pauseUntil && !music.media.to && !music.track.available,
           "switch to an unrelated paused session cannot inherit grace");
    music.receive(sample, 75);
    music.receive(paused, 76);
    music.receive(stale, 77);
    expect(!music.pauseUntil && !music.media.to && music.resting(78),
           "unrelated paused session cannot replace an existing pause");
    Island filtered;
    filtered.options.on.fill(false);
    filtered.receive(sample, 0);
    filtered.eventVolume(55, false, .1);
    filtered.flash({0xe74a, L"大写锁定", L"ABC"}, .2, Island::Feedback::Input);
    filtered.work = download;
    filtered.fileWork = files;
    filtered.focusTime = timer;
    filtered.upcoming = meeting;
    filtered.updateActivity(.3);
    expect(!filtered.media.to && filtered.resting(1) && !filtered.taskCount && !filtered.alertUntil,
           "filtered sources cannot wake the island");
    filtered.options.on[Options::Focus] = true;
    filtered.updateActivity(2);
    expect(filtered.taskCount == 1 && filtered.selectedTask == Task::Focus, "allow just focus sessions");
    filtered.pointerDown({x, 17}, 3);
    filtered.pointerUp({x, 17}, 3.04);
    expect(filtered.taskTab && !filtered.calendar(), "single task opens its details");
    filtered.options.on[Options::FileJobs] = true;
    filtered.options.on[Options::Meetings] = true;
    filtered.updateActivity(4);
    expect(filtered.taskCount == 4 && filtered.selectedTask == Task::Focus &&
               filtered.shape(5).height == Layout::taskHeight(4),
           "all sources coexist without stealing selection");
    filtered.work = {};
    filtered.updateActivity(5);
    expect(filtered.taskCount == 3 && filtered.selectedTask == Task::Focus, "removed predecessor keeps selected task");
    filtered.focusTime = {};
    filtered.updateActivity(6);
    expect(filtered.taskCount == 2 && filtered.selectedTask == Task::Files, "selected task ends and hands off");
    filtered.fileWork = filtered.upcoming = {};
    filtered.updateActivity(7);
    filtered.leave(7.02);
    expect(!filtered.taskTab && !filtered.flow.to && filtered.resting(8), "last task retires and retracts");

    Island playing;
    playing.receive(sample, 0);
    playing.work = download;
    playing.updateActivity(0);
    auto base = playing.shape(1), drop = playing.satellite(1);
    playing.eventVolume(99, false, 1);
    playing.eventVolume(100, false, 1.25);
    bool noDrift = true;
    for (int i = 0; i <= 240; ++i) {
        double at = 1.25 + i / 120.;
        playing.tick(at);
        auto b = playing.shape(at), d = playing.satellite(at);
        noDrift &= b.half == base.half && b.height == base.height && d.cx == drop.cx &&
                   d.open == 1 && playing.selectedTask == Task::Download;
    }
    expect(noDrift, "volume updates preserve media and satellite geometry");
    playing.expand(true, 4);
    auto b = playing.shape(5);
    auto band = grid.footer(b.height);
    for (float scale : {1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f}) {
        auto px = [=](float v) { return lround(v * scale); };
        auto target = [&](Box area) {
            return playing.hit({px(Layout::midX(area)) / scale, px(Layout::rowY(area)) / scale}, 5);
        };
        long edge = px(Layout::inset);
        bool valid =
            px(grid.left()) - px(b.cx - b.half) == edge && px(b.cx + b.half) - px(grid.right()) == edge &&
            px(grid.cover().top) == edge && px(b.bodyHeight()) - px(grid.transport().bottom) == edge &&
            px(band.top) - px(b.bodyHeight()) == px(Layout::gap) && target(grid.cover()) == Island::CoverArt &&
            target(grid.progress()) == Island::Progress && target(grid.nav(1)) == Island::Calendar &&
            target(grid.nav(0)) == Island::Search && target(band) == Island::Badge;
        for (int i = -2; i <= 2; ++i)
            valid &= target(grid.control(i)) == array{Island::Words, Island::Previous, Island::Toggle,
                                                      Island::Next, Island::Output}[i + 2];
        expect(valid, "four physical margins and control centers at DPI");
        auto mask = b.region(scale);
        bool separated = mask && !PtInRegion(mask, px(x), px(b.bodyHeight() + Layout::gap * .5f)) &&
                         PtInRegion(mask, px(x), px(Layout::rowY(band))) && !PtInRegion(mask, px(band.left), 0);
        for (int row = 0; row < px(b.height); row++) {
            float y = (row + .5f) / scale;
            float right = b.cx + b.span(y);
            if (b.span(y) < 1)
                continue;
            separated &= PtInRegion(mask, px(right) - 1, row) && !PtInRegion(mask, px(right) + 1, row);
            if (y < b.bodyHeight())
                separated &= abs(b.depth({right, y})) < .01f;
        }
        DeleteObject(mask);
        expect(separated, "rounded silhouette, detached footer gap and native mask agree at DPI");
    }
    bool separated = true;
    for (float n : {0.f, .5f, 1.f}) {
        for (double time : {12., 3729., 48733.}) {
            auto popup = grid.seekPreview(lerp(grid.left(), grid.right(), n), time);
            separated &= popup.top > Layout::progressY + 5.6f && popup.bottom < grid.transport().top &&
                         popup.left >= grid.left() + 70 + Layout::gap &&
                         popup.right <= grid.right() - 70 - Layout::gap;
        }
    }
    expect(separated, "seek preview clears metadata, handle, timestamps and playback controls");
    expect(band.left == x - b.half + Layout::inset && band.right == x + b.half - Layout::inset &&
               band.bottom == b.height && band.top - b.bodyHeight() == Layout::gap &&
               b.bodyHeight() == Layout::playerHeight && b.radius - Layout::inset == Layout::bandRadius &&
               grid.cover().top == Layout::inset && grid.cover().left == band.left &&
               grid.progress().left == band.left && grid.progress().right == band.right &&
               grid.nav(0).right == band.right,
           "player outline, cover, controls, progress and band share insets");
    expect(playing.hit({x, band.top + 1}, 5) == Island::Badge &&
               playing.hit({band.left + 1, band.top + 1}, 5) == Island::Outside &&
               playing.hit({x, b.bodyHeight() + Layout::gap / 2}, 5) == Island::Outside &&
               playing.hit({x, b.height - 3}, 5) == Island::Badge &&
               playing.hit({band.left - 3, Layout::rowY(band)}, 5) == Island::Outside,
           "footer hit area follows its rounded outline");
    playing.pointerDown({x, Layout::progressY}, 5.1);
    playing.eventVolume(30, false, 5.12);
    playing.movePointer({x + 30, Layout::progressY}, 5.5);
    expect(playing.dragging() && playing.elapsed(5.5) > sample.track.duration / 2 &&
               playing.hit({x + 60, Layout::rowY(band)}, 5.5) == Island::Notice &&
               playing.hit({x - 60, Layout::rowY(band)}, 5.5) == Island::Badge,
           "volume is passive and leaves task and scrubber intact");
    playing.pointerUp({x + 30, Layout::progressY}, 5.6);
    playing.click(Island::Notice, 5.61);
    expect(!playing.taskTab && playing.selectedTask == Task::Download, "feedback is never a task switch");
    playing.tick(7);
    playing.pointerDown({x, Layout::rowY(band)}, 7.45);
    playing.pointerUp({x, Layout::rowY(band)}, 7.5);
    expect(playing.taskTab && playing.hit({x, 90}, 8) == Island::Task0, "footer opens the running job");
    expect(playing.hot == Island::Outside, "task view drops the old footer highlight");
    P musicButton{Layout::midX(grid.nav(2)), Layout::navY};
    playing.pointerDown(musicButton, 8.06);
    playing.pointerUp(musicButton, 8.1);
    expect(playing.hot == Island::Outside, "returning to music clears the previous header hover");
    expect(!playing.taskTab && !playing.calendar() && playing.hit({x, Layout::transportY}, 8.6) == Island::Toggle,
           "return from activities to player");

    Island calendar;
    calendar.visible = true;
    calendar.reduced = true;
    auto day = calendar.agenda.today;
    notch::Item entry{day, 13 * 60, L"未公开的会议"};
    auto start = entry.when();
    calendar.agenda.items = {{day, -1, L"普通待办"}, entry};
    calendar.agenda.order();
    calendar.calendarTick(start - 901, 0);
    expect(!calendar.taskCount && !calendar.alertUntil, "untimed and distant events stay off island");
    calendar.calendarTick(start - 900, 1);
    expect(calendar.selectedTask == Task::Meeting && !calendar.alertUntil, "meeting visible at fifteen minutes");
    calendar.calendarTick(start - 300, 2);
    expect(calendar.alert.title != entry.title && calendar.alert.value == L"13:00",
           "compact meeting reminder hides private title");
    calendar.openPrimary(2.01);
    expect(!calendar.footerNotice(2.02) && calendar.taskTab && calendar.taskCount == 1,
           "a live meeting does not duplicate itself in the task header");
    calendar.click(Island::Task0, 2.03);
    expect(!calendar.footer(2.04), "a visible appointment suppresses its own reminder band");
    calendar.expand(false, 2.05);
    calendar.eventVolume(80, false, 2.1);
    expect(calendar.feedback == Island::Feedback::Reminder, "volume cannot displace a meeting reminder");
    calendar.tick(5);
    calendar.agenda.select(day + chrono::days(4));
    calendar.openPrimary(6);
    calendar.click(Island::Task0, 7);
    expect(calendar.calendar() && calendar.agenda.selected == day && calendar.footer(7) == 0,
           "meeting opens its day without duplicate footer");
    calendar.calendarTick(start + 60, 8);
    expect(!calendar.taskCount, "expired event leaves immediately after start window");
    calendar.agenda.items = {entry, {day, -1, L"待办一"}, {day, -1, L"待办二"}, {day, -1, L"待办三"}};
    calendar.calendarTick(start - 500, 8.1);
    calendar.reduced = false;
    calendar.pointerDown({grid.right() - 16, Layout::rowY(grid.agendaRow(0))}, 8.15);
    calendar.event(WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
    calendar.pointerUp({grid.right() - 16, Layout::rowY(grid.agendaRow(0))}, 8.2);
    expect(calendar.agenda.scroll == 1 && !calendar.alertUntil && calendar.visibleMeeting.to == 0,
           "scroll during a calendar press cannot complete another item");
    calendar.reduced = true;
    calendar.agenda.scroll = 0;
    calendar.agenda.items.clear();
    calendar.calendarTick(start + 60, 8.3);
    notch::Item midnight{day + chrono::days(1), 2, L"零点会议"};
    calendar.agenda.items = {{day, -1, L"当天待办"}, midnight};
    calendar.calendarTick(midnight.when() - 240, 8.4);
    expect(calendar.upcomingIndex == 1 && calendar.upcoming.detail.starts_with(L"明天") &&
               calendar.alert.value == L"00:02", "meeting just after midnight is included on the previous day");
    calendar.retireAlert(8.5);
    calendar.agenda.items.clear();
    calendar.calendarTick(start, 8.6);
    for (int count = 0; count <= 4; ++count) {
        calendar.agenda.items.assign(count, {day, -1, L"待办"});
        calendar.refreshAgendaHeight(9);
        auto header = calendar.shape(9);
        auto last = count ? grid.agendaRow(min(3, count) - 1) : grid.emptyDay();
        expect(last.bottom == header.height - Layout::inset && last.left == x - header.half + Layout::inset &&
                   last.right == x + header.half - Layout::inset && grid.nav(0).top == Layout::inset,
               "calendar height and insets follow visible rows");
    }
    Island source;
    expect(source.create(false), "test navigation sink");
    source.owner = source.window;
    source.reduced = true;
    source.focusTime = timer;
    source.updateActivity(0);
    source.showTasks(0);
    source.pointerDown({x, 90}, 1);
    source.work = download;
    source.updateActivity(1.05);
    source.pointerUp({x, 90}, 1.1);
    MSG navigation{};
    expect(!PeekMessageW(&navigation, source.window, notch::TaskRequest, notch::TaskRequest, PM_REMOVE),
           "insertion while pressed never opens a different job");
    source.pointerDown({x, 90}, 2);
    auto switched = sample;
    switched.track.revision += 11;
    source.receive(switched, 2.05);
    source.pointerUp({x, 90}, 2.1);
    expect(PeekMessageW(&navigation, source.window, notch::TaskRequest, notch::TaskRequest, PM_REMOVE) &&
               navigation.wParam == WPARAM(Task::Download), "media change does not consume download click");
    source.click(Island::Hit(Island::Task0 + 1), 3);
    expect(PeekMessageW(&navigation, source.window, notch::TaskRequest, notch::TaskRequest, PM_REMOVE) &&
               navigation.wParam == WPARAM(Task::Focus), "focus routes to management without cancelling timer");

    using notch::WeChatSignal;
    Options legacy;
    legacy.load(L"1011001");
    expect(legacy[Options::Media] && !legacy[Options::FileJobs] && legacy[Options::ShowTitle] &&
               !legacy[Options::WeChat], "existing options retain values and never enable WeChat");
    legacy.load(L"100x0001");
    expect(!legacy[Options::WeChat] && legacy[Options::ShowTitle], "malformed preferences are ignored");
    legacy.load(L"11111101");
    expect(legacy[Options::WeChat] && !legacy[Options::ShowTitle], "WeChat and calendar privacy are independent");
    expect(WeChatSignal::matches(L"D:\\Apps\\Weixin\\Weixin.EXE") && WeChatSignal::matches(L"WeChat.exe") &&
               !WeChatSignal::matches(L"WeChatAppEx.exe") && !WeChatSignal::matches(L"NotWeixin.exe") &&
               !WeChatSignal::identify(source.window).window, "only exact Weixin/WeChat executable names match");
    Island chat;
    chat.visible = chat.reduced = true;
    const WeChatSignal::Target incoming{source.window, GetCurrentProcessId()};
    chat.chatSignal(incoming, 0, 1);
    expect(!chat.chatTarget.window && !chat.alertUntil && !chat.wechat.sink, "WeChat is opt-in only");
    chat.options = legacy;
    chat.source = make_unique<Commands>();
    auto &controller = *static_cast<Commands *>(chat.source.get());
    controller.quiet = true;
    chat.chatSignal(incoming, 0, 2);
    controller.quiet = false;
    chat.chatSignal(incoming, incoming.process, 3);
    chat.visible = false;
    chat.chatSignal(incoming, 0, 4);
    chat.visible = true;
    chat.dialog = true;
    chat.chatSignal(incoming, 0, 5);
    chat.dialog = false;
    expect(!chat.alertUntil && !chat.wechat.last.window, "do not alert in quiet, foreground, hidden or dialog states");
    chat.chatSignal(incoming, 0, 6);
    expect(chat.hit({x, 15}, 6.1) == Island::OpenWeChat && chat.alert.title == L"微信有新消息" &&
               chat.alert.value.empty() && chat.alert.detail.empty() && chat.alertUntil == 9.5,
           "generic clickable WeChat pulse contains no sender, body or count");
    chat.chatSignal(incoming, 0, 8);
    chat.eventVolume(85, false, 8.5);
    expect(chat.alertUntil == 9.5 && chat.feedback == Island::Feedback::WeChat,
           "repeated flashes and volume never replace or prolong a message");
    chat.pointerDown({x, 15}, 9.4);
    chat.tick(9.6);
    chat.pointerUp({x, 15}, 9.65);
    chat.chatSignal(incoming, 0, 10);
    expect(!chat.alertUntil && !chat.flow.to && !chat.chatTarget.window, "holding past expiry cannot open another target");
    chat.receive(sample, 14);
    chat.work = download;
    chat.updateActivity(14);
    chat.chatSignal(incoming, 0, 15);
    auto secondary = chat.satellite(15);
    expect(secondary.inset + secondary.radius == chat.shape(15).height / 2,
           "satellite stays on the compact notification centerline");
    chat.expand(true, 15);
    auto combined = grid.footer(chat.shape(15).height);
    expect(chat.hit({x - 80, Layout::rowY(combined)}, 15) == Island::Badge &&
               chat.hit({x + 80, Layout::rowY(combined)}, 15) == Island::OpenWeChat &&
               chat.hit({x, Layout::transportY}, 15) == Island::Toggle,
           "WeChat and job share the footer without moving playback controls");
    chat.showTasks(15.1);
    expect(chat.hit({grid.left() + 24, Layout::navY}, 15.2) == Island::OpenWeChat &&
               chat.hit({x, 90}, 15.2) == Island::Task0, "task header alert leaves job row actionable");
    chat.onShellEvent(HSHELL_WINDOWACTIVATED, incoming.window, 15.3);
    expect(!chat.alertUntil && !chat.chatTarget.window, "switching to WeChat retires the alert");
    chat.chatSignal(incoming, 0, 20);
    chat.click(Island::OpenWeChat, 20.1);
    expect(chat.feedback == Island::Feedback::Error && !chat.chatTarget.window,
           "click revalidates process identity before activation");
    chat.tick(23);
    chat.chatSignal(incoming, 0, 25);
    chat.options.on[Options::WeChat] = false;
    chat.configureSignals(25.1);
    expect(!chat.alertUntil && !chat.chatTarget.window, "disabling WeChat immediately retires its target");
    chat.options = legacy;
    chat.expand(false, 26);
    chat.chatSignal(incoming, 0, 30);
    chat.pointerDown({x, 15}, 30.10);
    chat.chatSignal({HWND_MESSAGE, 99}, 0, 30.15);
    chat.pointerUp({x, 15}, 30.20);
    expect(chat.chatTarget.window == HWND_MESSAGE && chat.feedback == Island::Feedback::WeChat,
           "a different WeChat window cannot take a pending click");
    chat.event(playing::Quiet, 1, 0);
    expect(!chat.chatTarget.window, "quiet mode retires an existing WeChat target");
}
