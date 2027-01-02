// Explicit detail view. A connection alert never opens a control session.
Motion airView, airMode, airConversation, airPersonal;
void applyAirState(const listening::State &next, double at) {
    bool animate = airState.link == listening::Link::Ready && next.link == listening::Link::Ready &&
                   airState.product == next.product && airState.allowOff == next.allowOff;
    auto change = [&](Motion &m, float goal) {
        if (animate)
            go(m, goal, at, .22f, 2);
        else
            m.set(goal);
    };
    change(airMode, float(next.mode));
    change(airConversation, float(next.conversation.value_or(false)));
    change(airPersonal, float(next.volume.value_or(false)));
    airState = next;
    dirty = true;
}
headset::Device airDevice;
std::shared_ptr<listening::Channel> airChannel;
listening::State airState, airPressed;
bool airReturn = false;
bool uniqueAir() const {
    return std::count_if(accessories.begin(), accessories.end(), [](auto &d) { return d.product != 0; }) == 1 &&
           std::any_of(accessories.begin(), accessories.end(),
                       [&](auto &d) { return d.id == airDevice.id && d.product == airDevice.product; });
}
void endAirSession() {
    if (airChannel)
        airChannel->close();
    airChannel.reset();
}
void startAirSession() {
    using listening::Link;
    endAirSession();
    airState = {Link::Offline, airDevice.product};
    if (!listening::noise(airDevice.product))
        airState.link = Link::Unsupported;
    else if (!uniqueAir())
        airState.link = Link::Ambiguous;
    else if (window && owner && options[Options::Bluetooth]) {
        airChannel = listening::connect(window, airDevice.product, false, airDevice.id);
        applyAirState(airChannel->read(), playing::clock());
    }
    dirty = true;
}
void closeAir(double at) {
    endAirSession();
    go(airView, 0, at, .21f, 2);
    if (hot >= AirClose)
        hot = Outside;
    dirty = true;
}
void openAir(const headset::Device &device, double at) {
    if (!device.product || !visible || !options[Options::Bluetooth])
        return;
    closeShelf(at);
    airDevice = device;
    if (!airView.to)
        airReturn = flow.to != 0;
    if (feedback == Feedback::Accessory)
        retireAlert(at);
    hot = Outside;
    go(headerTools, 0, at, .16f, 2);
    if (flow.to)
        go(airView, 1, at, .24f, 2);
    else
        airView.set(1);
    startAirSession();
    expand(true, at);
}
void updateAir(const headset::Devices &devices, double at) {
    if (!airView.to)
        return;
    auto d = std::find_if(devices.begin(), devices.end(), [&](auto &entry) {
        return entry.id == airDevice.id && entry.product == airDevice.product;
    });
    if (d == devices.end()) {
        if (airReturn)
            closeAir(at);
        else
            expand(false, at);
        return;
    }
    airDevice = *d;
    if (!uniqueAir()) {
        endAirSession();
        airState = {listening::Link::Ambiguous, airDevice.product};
    }
    dirty = true;
}
bool airExtras() const {
    return listening::supported(airState, listening::Conversation) ||
           listening::supported(airState, listening::PersonalVolume);
}
int firstMode() const {
    return listening::supported(airState, listening::Off) ? 1 : 2;
}
int lastMode() const {
    return listening::adaptive(airDevice.product) ? 4 : 3;
}
Box airBox(Hit target) const {
    if (target == AirClose)
        return layout.nav(0);
    if (target == AirSound)
        return layout.nav(1);
    if (target >= AirOff && target <= AirAdaptive) {
        int index = int(target) - AirOff + 1 - firstMode();
        float width = (Layout::inner - 6) / (lastMode() - firstMode() + 1);
        return centered(layout.left() + 3 + (index + .5f) * width, 76, width, 34);
    }
    float half = (Layout::inner - Layout::gap) * .5f;
    bool right = target == AirVolume || target == AirRetry || target == AirSettings;
    return centered(right ? layout.right() - half * .5f : layout.left() + half * .5f, 120, half,
                    Layout::bandHeight);
}
static listening::Action airAction(Hit h) {
    return listening::Action(int(h) - AirOff + 1);
}
bool airReady() const {
    return airState.link == listening::Link::Ready;
}
bool airRetry() const {
    using listening::Link;
    return !airReady() && airState.link != Link::Unsupported && airState.link != Link::Checking;
}
Hit airHit(P p) const {
    auto has = [&](Hit h) { return Layout::contains(airBox(h), p, Layout::bandRadius); };
    if (has(AirClose))
        return AirClose;
    if (has(AirSound))
        return AirSound;
    if (airState.pending != listening::None)
        return Body;
    if (airReady()) {
        for (int i = AirOff; i <= AirVolume; i++) {
            auto h = Hit(i);
            if (listening::supported(airState, airAction(h)) && has(h))
                return h;
        }
        if (airExtras())
            return Body;
    }
    if (has(AirBluetooth))
        return AirBluetooth;
    if (airRetry() && has(AirRetry))
        return AirRetry;
    if (has(AirSettings))
        return AirSettings;
    return Body;
}
bool airClick(Hit h, double at) {
    if (h < AirClose)
        return false;
    if (!airView.to)
        return true;
    if (h == AirClose) {
        if (airReturn)
            closeAir(at);
        else
            expand(false, at);
    } else if (h == AirRetry)
        startAirSession();
    else if (h == AirSound || h == AirBluetooth || h == AirSettings) {
        auto url = h == AirBluetooth ? L"ms-settings:bluetooth" : L"ms-settings:sound";
        if (INT_PTR(ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            flash({0xe7ba, L"未能打开系统设置", L""}, at, Feedback::Error);
        else
            expand(false, at);
    } else if (airChannel && uniqueAir() && airChannel->send(airState, airAction(h))) {
        applyAirState(airChannel->read(), at);
    }
    return true;
}
wstring batterySummary() const {
    auto p = airDevice.power;
    for (size_t i = 0; i < p.parts.size(); ++i)
        if (airState.power.parts[i].percent >= 0)
            p.parts[i] = airState.power.parts[i];
    if (!p.valid())
        return L"已连接";
    if (!p.split())
        return L"电量 " + to_wstring(p.parts[headset::Whole].percent) + L"%";
    wstring summary;
    const wchar_t *labels[] = {L"", L"左", L"右", L"盒"};
    for (int i = headset::Left; i <= headset::Case; ++i) {
        const auto &part = p.parts[i];
        if (!summary.empty())
            summary += L"    ";
        summary += labels[i];
        summary += part.percent < 0 ? L" —" : L" " + to_wstring(part.percent) + L"%";
    }
    return summary;
}
void paintAir(Renderer &r, float a, double at) {
    if (a < .001f)
        return;
    using listening::Link;
    auto model = headset::model(airDevice.product);
    if (!model)
        return;
    float left = layout.left();
    r.circle(left + 16, 32, 16, a * .13f, 0, 0x90d5ff);
    r.symbol(0xe7f6, left + 16, 32, 17, a, 0x9bd9ff);
    r.caption(model->name, left + 42, 23.5f, 222, 15, a, 600, 0xffffff, -1);
    r.caption(airState.pending != listening::None ? L"等待耳机响应…" : batterySummary(), left + 42, 41.5f, 222,
              12, a * .72f, 480, 0xffffff, -1);
    navigation(r, AirSound, airBox(AirSound), 0xe767, a, at);
    navigation(r, AirClose, airBox(AirClose), airReturn ? 0xe72b : 0xe711, a, at);
    if (airReady()) {
        r.roundBox(centered(cx, 76, Layout::inner, 40), 20, 0xffffff, .105f * a);
        const wchar_t *modes[] = {L"关闭", L"降噪", L"通透", L"自适应"};
        auto first = airBox(Hit(AirOff + firstMode() - 1));
        float width = first.right - first.left;
        float selectedIndex = airMode.active(at) ? airMode.value(at) : float(airState.mode);
        float position = Layout::midX(first) + (selectedIndex - firstMode()) * width;
        r.roundBox(centered(position, 76, width, 34), 17, 0xffffff, a * .97f);
        for (int i = firstMode(); i <= lastMode(); ++i) {
            auto h = Hit(AirOff + i - 1);
            auto box = airBox(h);
            bool selected = airState.mode == i;
            if (!selected && h == hot)
                r.roundBox(box, 17, 0xffffff, .12f * a);
            bool pending = airState.pending == i;
            float ink = smooth((abs(selectedIndex - float(i)) - .22f) / .55f);
            auto color = unsigned(lerp(16.f, 255.f, ink)) * 0x010101;
            r.caption(pending ? L"…" : modes[i - 1], Layout::midX(box), 76, 76, 14, a, selected ? 620 : 500,
                      color);
        }
        if (airExtras()) {
            for (auto h : {AirTalk, AirVolume}) {
                auto action = airAction(h);
                auto box = airBox(h);
                bool enabled = listening::supported(airState, action), on = listening::active(airState, action);
                auto opacity = enabled ? a : a * .38f;
                r.roundBox(box, 16, 0xffffff, opacity * (h == hot ? .17f : .095f));
                r.caption(h == AirTalk ? L"对话感知" : L"个性化音量", box.left + 15, 120, 108, 13, opacity, 520,
                          0xffffff, -1);
                if (enabled) {
                    float x = box.right - 29;
                    auto &m = h == AirTalk ? airConversation : airPersonal;
                    float amount = m.active(at) ? clamp1(m.value(at)) : float(on);
                    r.roundBox(centered(x, 120, 32, 18), 9, 0x55555a, opacity);
                    r.roundBox(centered(x, 120, 32, 18), 9, 0x36cb78, amount * opacity);
                    r.circle(x - 7 + 14 * amount, 120, 7, opacity);
                }
            }
            return;
        }
    } else {
        const wchar_t *reason = L"耳机控制未连接";
        if (airState.link == Link::Checking)
            reason = L"正在检查耳机连接…";
        else if (airState.link == Link::Unsupported)
            reason = L"这款耳机不支持主动降噪";
        else if (airState.link == Link::Ambiguous)
            reason = L"请确认只连接了一副匹配的耳机";
        else if (airState.link == Link::Stale)
            reason = L"耳机控制状态暂不可用";
        else if (airState.link == Link::NoReply)
            reason = L"未收到模式更新";
        r.caption(reason, cx, 68, Layout::inner, 14, a, 550);
        auto instruction = airState.link == Link::Unsupported ? L"可在系统声音设置中调整播放音量"
                           : airState.link == Link::Offline   ? L"可在「上岛内容」中启用 AirPods 增强"
                           : model->maxHeadphones             ? L"按下耳罩上的聆听模式按钮切换降噪和通透"
                                                              : L"按住耳机柄可切换已设置的聆听模式";
        r.caption(instruction, cx, 87, Layout::inner, 12, a * .69f, 450);
    }
    for (auto h : {AirBluetooth, airRetry() ? AirRetry : AirSettings}) {
        auto box = airBox(h);
        r.roundBox(box, 16, 0xffffff, a * (h == hot ? .19f : .105f));
        auto label = h == AirRetry ? L"重新检测" : h == AirBluetooth ? L"蓝牙设置" : L"声音设置";
        r.caption(label, Layout::midX(box), 120, 148, 13, a, 530);
    }
}