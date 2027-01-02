#include "bluetooth_battery.h"
#include <setupapi.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#pragma comment(lib, "setupapi.lib")

namespace headset {
using namespace winrt::Windows::Devices::Enumeration;
using namespace winrt::Windows::Devices::Bluetooth;
using namespace winrt::Windows::Devices::Bluetooth::Advertisement;
using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Endpoint {
    std::wstring id, name;
    bool ble;
};
struct Sources {
    std::mutex lock;
    std::map<std::wstring, Endpoint> connected;
    std::map<unsigned, Signal> signals;
    std::weak_ptr<Monitor> target;
    bool changed = false;
    void notify() {
        if (auto box = target.lock()) {
            std::lock_guard guard(box->lock);
            changed = true;
            box->wake.notify_one();
        }
    }
    void added(const DeviceInformation &info, bool le) {
        auto address = winrt::unbox_value_or<winrt::hstring>(
            info.Properties().TryLookup(L"System.Devices.Aep.DeviceAddress"), L"");
        std::wstring key;
        for (auto c : address)
            if (iswxdigit(c))
                key += wchar_t(towupper(c));
        if (key.size() != 12 || !info.Pairing().IsPaired())
            return;
        auto name = info.Name();
        {
            std::lock_guard guard(lock);
            connected[info.Id().c_str()] = {key, name.empty() ? L"蓝牙设备" : name.c_str(), le};
        }
        if (auto box = target.lock())
            box->update();
    }
    void removed(const DeviceInformationUpdate &info) {
        {
            std::lock_guard guard(lock);
            connected.erase(info.Id().c_str());
        }
        if (auto box = target.lock())
            box->update();
    }
    void packet(const BluetoothLEAdvertisementReceivedEventArgs &args) {
        if (args.RawSignalStrengthInDBm() < -75)
            return;
        auto data = args.Advertisement().GetManufacturerDataByCompanyId(0x004c);
        for (auto entry : data) {
            auto buffer = entry.Data();
            if (!buffer || buffer.Length() < 27)
                continue;
            std::span<const uint8_t> bytes(buffer.data(), buffer.Length());
            for (size_t i = 0; i + 2 <= bytes.size();) {
                size_t length = 2u + bytes[i + 1];
                if (i + length > bytes.size())
                    break;
                auto record = bytes.subspan(i, length);
                i += length;
                if (length != 27 || record[0] != 7)
                    continue;
                auto product = record[3] + (unsigned(record[4]) << 8);
                auto value = decode(record, product);
                bool dirty = false;
                {
                    std::lock_guard guard(lock);
                    auto it = signals.find(product);
                    if (it == signals.end())
                        continue;
                    auto &s = it->second;
                    auto address = args.BluetoothAddress();
                    dirty = s.source != address || s.value != value || Clock::now() - s.seen >= 30s;
                    s.receive(address, value, Clock::now());
                }
                if (dirty)
                    notify();
            }
        }
    }
};
// AEP connection events are the authority for presence. A remembered Windows
// battery property by itself must never bring a disconnected device back.
static DeviceWatcher endpoints(const std::shared_ptr<Sources> &state, bool le) {
    auto status = BluetoothConnectionStatus::Connected;
    auto query = le ? BluetoothLEDevice::GetDeviceSelectorFromConnectionStatus(status)
                    : BluetoothDevice::GetDeviceSelectorFromConnectionStatus(status);
    auto watcher = DeviceInformation::CreateWatcher(query, {L"System.Devices.Aep.DeviceAddress"},
                                                    DeviceInformationKind::AssociationEndpoint);
    watcher.Added([state, le](auto const &, auto const &info) noexcept {
        try {
            state->added(info, le);
        } catch (...) {
        }
    });
    watcher.Removed([state](auto const &, auto const &info) noexcept {
        try {
            state->removed(info);
        } catch (...) {
        }
    });
    watcher.Updated([](auto const &, auto const &) {});
    watcher.Start();
    return watcher;
}
static void properties(Devices &list) {
    if (list.empty())
        return;
    constexpr DEVPROPKEY level = {
        {0x104ea319, 0x6ee2, 0x4701, {0xbd, 0x47, 0x8d, 0xdb, 0xf4, 0x25, 0xbb, 0xe5}}, 2};
    for (auto bus : {L"BTHENUM", L"BTHLE", L"BTHLEDEVICE"}) {
        auto devices = SetupDiGetClassDevsW(nullptr, bus, nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
        if (devices == INVALID_HANDLE_VALUE)
            continue;
        SP_DEVINFO_DATA node{};
        node.cbSize = sizeof(node);
        for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &node); ++i) {
            wchar_t instance[512]{};
            if (!SetupDiGetDeviceInstanceIdW(devices, &node, instance, DWORD(std::size(instance)), nullptr))
                continue;
            CharUpperBuffW(instance, DWORD(wcslen(instance)));
            for (auto &d : list) {
                if (!wcsstr(instance, d.id.c_str()))
                    continue;
                BYTE data[4]{};
                DEVPROPTYPE kind{};
                if (SetupDiGetDevicePropertyW(devices, &node, &level, &kind, data, sizeof(data), nullptr, 0) &&
                    kind == DEVPROP_TYPE_BYTE && data[0] <= 100)
                    d.power.parts[Whole] = {int(data[0]), false};
                if (!d.product)
                    d.product = appleProduct(instance);
                if (!d.product) {
                    wchar_t ids[2048]{};
                    DWORD size = 0;
                    if (SetupDiGetDeviceRegistryPropertyW(devices, &node, SPDRP_HARDWAREID, nullptr,
                                                          reinterpret_cast<BYTE *>(ids), sizeof(ids), &size))
                        d.product = appleProduct(std::wstring(ids, size / sizeof(wchar_t)));
                }
                if (auto type = model(d.product))
                    d.name = type->name;
            }
        }
        SetupDiDestroyDeviceInfoList(devices);
    }
}
// Read only a previously discovered, accessible standard Battery Service.
// No discovery, writes, pairing, or requests for access to restricted services.
static int gattLevel(const std::wstring &id) {
    try {
        auto device =
            playing::result(BluetoothLEDevice::FromBluetoothAddressAsync(wcstoull(id.c_str(), nullptr, 16)));
        if (!device || device.ConnectionStatus() != BluetoothConnectionStatus::Connected)
            return -1;
        auto services = playing::result(
            device.GetGattServicesForUuidAsync(GattServiceUuids::Battery(), BluetoothCacheMode::Cached));
        if (!services || services.Status() != GattCommunicationStatus::Success)
            return -1;
        for (auto service : services.Services()) {
            if (service.DeviceAccessInformation().CurrentStatus() != DeviceAccessStatus::Allowed)
                continue;
            auto chars = playing::result(service.GetCharacteristicsForUuidAsync(
                GattCharacteristicUuids::BatteryLevel(), BluetoothCacheMode::Cached));
            if (!chars || chars.Status() != GattCommunicationStatus::Success)
                continue;
            for (auto ch : chars.Characteristics()) {
                auto result = playing::result(ch.ReadValueAsync(BluetoothCacheMode::Uncached));
                if (!result || result.Status() != GattCommunicationStatus::Success)
                    continue;
                auto data = result.Value();
                if (data && data.Length() == 1 && data.data()[0] <= 100)
                    return data.data()[0];
            }
        }
    } catch (...) {
    }
    return -1;
}
struct Session {
    DeviceWatcher classic{nullptr}, ble{nullptr};
    BluetoothLEAdvertisementWatcher air{nullptr};
    ~Session() {
        try {
            if (classic)
                classic.Stop();
        } catch (...) {
        }
        try {
            if (ble)
                ble.Stop();
        } catch (...) {
        }
        try {
            if (air)
                air.Stop();
        } catch (...) {
        }
    }
    void passive(const std::shared_ptr<Sources> &state, bool enabled) {
        if (!enabled) {
            try {
                if (air)
                    air.Stop();
            } catch (...) {
            }
            air = nullptr;
            return;
        }
        if (air && air.Status() == BluetoothLEAdvertisementWatcherStatus::Started)
            return;
        try {
            air = BluetoothLEAdvertisementWatcher{};
            air.ScanningMode(BluetoothLEScanningMode::Passive);
            air.Received([state](auto const &, auto const &data) noexcept {
                try {
                    state->packet(data);
                } catch (...) {
                }
            });
            air.Start();
        } catch (...) {
            air = nullptr;
        }
    }
};
static void monitor(const std::shared_ptr<Monitor> &box) {
    preview::Apartment apartment;
    auto sources = std::make_shared<Sources>();
    sources->target = box;
    Session session;
    try {
        session.classic = endpoints(sources, false);
    } catch (...) {
    }
    try {
        session.ble = endpoints(sources, true);
    } catch (...) {
    }
    Devices base;
    auto next = Time::max();
    for (;;) {
        bool refresh = false;
        {
            std::unique_lock lock(box->lock);
            auto until = std::min(next, session.air ? Clock::now() + 3s : Time::max());
            auto ready = [&] { return box->stop || box->refresh || sources->changed; };
            if (until == Time::max())
                box->wake.wait(lock, ready);
            else
                box->wake.wait_until(lock, until, ready);
            if (box->stop)
                return;
            if (box->refresh)
                box->wake.wait_for(lock, 300ms, [&] { return box->stop; });
            if (box->stop)
                return;
            refresh = box->refresh || Clock::now() >= next;
            box->refresh = sources->changed = false;
        }
        if (refresh) {
            std::map<std::wstring, Endpoint> paired;
            {
                std::lock_guard guard(sources->lock);
                for (auto &[_, e] : sources->connected)
                    paired[e.id] = e;
            }
            Devices fresh;
            for (auto &[id, e] : paired)
                fresh.push_back({id, e.name});
            properties(fresh);
            std::map<unsigned, int> count;
            for (auto &d : fresh)
                if (d.product)
                    ++count[d.product];
            bool needAir = false;
            {
                std::lock_guard guard(sources->lock);
                std::map<unsigned, Signal> current;
                for (auto &d : fresh)
                    if (d.product && count[d.product] == 1) {
                        for (auto &old : base)
                            if (old.id == d.id && old.product == d.product)
                                current[d.product] = sources->signals[d.product];
                        current.try_emplace(d.product);
                    }
                sources->signals.swap(current);
                needAir = !sources->signals.empty();
            }
            session.passive(sources, needAir);
            base = std::move(fresh);
            for (auto &d : base) {
                {
                    std::lock_guard guard(box->lock);
                    if (box->stop)
                        return;
                }
                if (!d.product && !d.power.valid() && paired[d.id].ble)
                    d.power.parts[Whole].percent = gattLevel(d.id);
            }
            next = base.empty() ? Time::max() : Clock::now() + 60s;
        }
        auto current = base;
        {
            std::lock_guard guard(sources->lock);
            for (auto &d : current) {
                auto it = sources->signals.find(d.product);
                if (it != sources->signals.end())
                    it->second.apply(d, Clock::now());
            }
        }
        std::lock_guard guard(box->lock);
        if (box->stop)
            return;
        if (!box->refresh && current != box->latest) {
            box->latest = std::move(current);
            PostMessageW(box->sink, Changed, 0, 0);
        }
    }
}
std::shared_ptr<Monitor> watch(HWND window) {
    auto box = std::make_shared<Monitor>();
    box->sink = window;
    try {
        std::thread([box] {
            try {
                monitor(box);
            } catch (...) {
            }
        }).detach();
    } catch (...) {
    }
    return box;
}
} // namespace headset