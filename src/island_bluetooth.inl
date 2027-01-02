std::shared_ptr<headset::Monitor> batteryMonitor;
headset::Devices accessories;
wstring requestedAir;
std::function<void()> devicesChanged;
headset::Device shownDevice;
bool inspectPosition = false;
std::map<wstring, int> warned;
size_t nextDevice = 0;
double lastAccessory = -100;
void watchBatteries(bool enabled, double at) {
    if (!enabled || !options[Options::Bluetooth] || !window || !owner) {
        if (batteryMonitor)
            batteryMonitor->close();
        batteryMonitor.reset();
        if (airView.to) expand(false,at);
        requestedAir.clear();
        accessories.clear();
        warned.clear();
        if (feedback == Feedback::Accessory)
            retireAlert(at);
    } else if (!batteryMonitor)
        batteryMonitor = headset::watch(window);
}
void showBattery(const headset::Device &d, double at, bool explicitRequest) {
    if (!options[Options::Bluetooth] || !visible || dialog || down != Outside)
        return;
    if(airView.to)return;
    if (!explicitRequest && ((source && source->notificationsMuted()) || (window && blocked(window))))
        return;
    if (!flash({wchar_t(d.product ? 0xe7f6 : 0xe702), d.name, L"", -1, 0x91cfff}, at, Feedback::Accessory))
        return;
    shownDevice = d;
    inspectPosition = explicitRequest;
    lastAccessory = at;
    alertUntil = at + (explicitRequest ? 6. : 4.5);
}
void inspectBattery(double at) {
    if (!options[Options::Bluetooth])
        return;
    if (batteryMonitor)
        batteryMonitor->update();
    if (accessories.empty()) {
        flash({0xe702, L"暂无已连接的蓝牙设备", L""}, at, Feedback::Input);
        return;
    }
    showBattery(accessories[nextDevice++ % accessories.size()], at, true);
}
void batteryUpdate(headset::Devices devices, double at) {
    if (!options[Options::Bluetooth])
        return;
    auto findById = [](const headset::Devices &list, const wstring &id) {
        return std::find_if(list.begin(), list.end(), [&](auto &d) { return d.id == id; });
    };
    bool showing = feedback == Feedback::Accessory && alertUntil > at;
    if (showing && findById(devices, shownDevice.id) == devices.end()) {
        retireAlert(at);
        showing = false;
    }
    for (auto &previousDevice : accessories)
        if (findById(devices, previousDevice.id) == devices.end())
            warned.erase(previousDevice.id);
    for (auto &d : devices) {
        auto previousDevice = findById(accessories, d.id);
        auto &mask = warned[d.id];
        for (unsigned i = 0; i < d.power.parts.size(); ++i) {
            auto &c = d.power.parts[i];
            if (c.charging || c.percent >= 40)
                mask &= ~(1 << i);
        }
        bool low = (d.power.low() & ~mask) != 0;
        mask |= d.power.low();
        if (showing && shownDevice.id == d.id) {
            shownDevice = d;
            dirty = true;
        } else if (!showing && (d.power.valid() || d.product) &&
                   (previousDevice == accessories.end() || low ||
                    (!previousDevice->power.valid() && d.power.valid() && at - lastAccessory > 10))) {
            showBattery(d, at, false);
            showing = feedback == Feedback::Accessory && alertUntil > at;
        }
    }
    bool changed = accessories.size()!=devices.size() || !std::equal(devices.begin(), devices.end(), accessories.begin(),
                        [](auto &a,auto &b){return a.id==b.id;});
    accessories = std::move(devices);
    updateAir(accessories,at);
    if (devicesChanged)
        devicesChanged();
    if(changed)nextDevice = 0;
}
void paintBattery(Renderer &r, Box box, float alpha) {
    using namespace headset;
    float y = Layout::rowY(box);
    float left = box.left + (box.bottom - box.top - 20) * .5f;
    float right = box.right - (left - box.left);
    auto &power = shownDevice.power;
    bool full = right - left >= 286;
    bool split = power.split();
    int start = split ? Left : Whole, end = split ? Case : Whole;
    float step = split ? (full ? 64.f : (right - left) / 3) : full ? 80.f : 50.f;
    if (!split || full) {
        r.symbol(alert.icon, left + 10, y, 17, alpha, alert.tint);
        float width = right - left - 30 - step * (end - start + 1);
        const auto *title = inspectPosition && *power.status() ? power.status() : shownDevice.name.c_str();
        r.caption(title, left + 27, y, max(1.f, width), full ? 14 : 12, alpha, 550, 0xffffff, -1);
    }
    if (!power.valid()) {
        r.caption(full ? L"电量未上报" : L"已连接", right - 3, y, step, full ? 13 : 12, alpha * .72f, 450,
                  0xffffff, 1);
        return;
    }
    static constexpr const wchar_t *names[] = {L"", L"左", L"右", L"盒"};
    for (int i = start; i <= end; ++i) {
        float x = right - step * (end - i + .5f);
        const auto &c = power.parts[i];
        bool known = c.percent >= 0;
        UINT tint = !known ? 0x99999f : c.charging ? 0x78eca6 : c.percent <= 20 ? 0xff886e : 0xffffff;
        if (split) {
            if (i > start)
                r.line(x - step * .5f, y - 6, x - step * .5f, y + 6, 1, alpha * .18f);
            r.caption(names[i], x - step * .5f + 10, y, 15, 11, .7f * alpha, 480);
            x += 7;
        }
        auto text = known ? to_wstring(c.percent) + L"%" : L"—";
        if (c.charging && known) {
            if (full)
                r.symbol(0xe945, x - 15, y, 10, alpha, tint);
            else
                r.circle(x, y + 8, 1.25f, alpha, 0, tint);
            if (full)
                x += 5;
        }
        r.caption(text, x, y, full ? 40 : 34, full ? 13 : 11, alpha, 560, tint);
    }
}