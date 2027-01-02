#pragma once
extern "C" {
#include <hidsdi.h>
}
#pragma comment(lib, "hid.lib")
namespace wake {
// Register only the Digitizers / Touch Pad collection. Never claim the mouse,
// screen or keyboard, and never disable the Windows-provided gestures.
struct Touchpad {
    bool listening = false, background = false;
    HANDLE device = nullptr;
    vector<DWORD> descriptor;
    struct Axis {
        LONG low = 0, high = 0;
        float norm(ULONG raw) const {
            return clamp(float(double(raw) - low) / float(double(high) - low), 0.f, 1.f);
        }
    };
    struct Finger {
        USHORT link = 0;
        Axis x, y;
    };
    array<Finger, 5> fingers{};
    unsigned slots = 0;
    USHORT length = 0;
    Frame pending;
    unsigned remaining = 0;
    double frameTime = -1;
    Touch recognition;
    static bool present() {
        UINT n = 0;
        if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || !n || n > 4096)
            return false;
        vector<RAWINPUTDEVICELIST> devices(n);
        auto count = GetRawInputDeviceList(devices.data(), &n, sizeof(RAWINPUTDEVICELIST));
        if (count > devices.size())
            return false;
        for (UINT i = 0; i < count; ++i)
            if (devices[i].dwType == RIM_TYPEHID) {
                RID_DEVICE_INFO info{};
                UINT size = info.cbSize = sizeof(info);
                if (GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICEINFO, &info, &size) == sizeof(info) &&
                    info.hid.usUsagePage == 13 && info.hid.usUsage == 5)
                    return true;
            }
        return false;
    }
    PHIDP_PREPARSED_DATA data() {
        return reinterpret_cast<PHIDP_PREPARSED_DATA>(descriptor.data());
    }
    void reset() {
        device = nullptr;
        descriptor.clear();
        slots = length = 0;
        pending = {};
        remaining = 0;
        recognition = {};
    }
    bool enable(HWND h, bool on, bool global = false) {
        if (on == listening && (!on || background == global))
            return true;
        RAWINPUTDEVICE request{13, 5,
                               DWORD(on ? ((global ? RIDEV_INPUTSINK : 0) | RIDEV_DEVNOTIFY) : RIDEV_REMOVE),
                               on ? h : nullptr};
        if (!RegisterRawInputDevices(&request, 1, sizeof(request)))
            return false;
        listening = on;
        background = on && global;
        reset();
        if (!on)
            vector<DWORD>().swap(descriptor);
        return true;
    }
    bool prepare(HANDLE handle) {
        reset();
        device = handle;
        UINT size = 0;
        if (GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA, nullptr, &size) != 0 || !size ||
            size > 1024 * 1024)
            return false;
        descriptor.resize((size + 3) / 4);
        if (GetRawInputDeviceInfoW(handle, RIDI_PREPARSEDDATA, data(), &size) == UINT(-1))
            return false;
        HIDP_CAPS caps{};
        if (HidP_GetCaps(data(), &caps) != HIDP_STATUS_SUCCESS || caps.UsagePage != 13 || caps.Usage != 5 ||
            !caps.NumberInputValueCaps || caps.NumberInputValueCaps > 1024 ||
            caps.NumberLinkCollectionNodes > 512)
            return false;
        vector<HIDP_LINK_COLLECTION_NODE> nodes(caps.NumberLinkCollectionNodes);
        ULONG count = ULONG(nodes.size());
        if (!count || HidP_GetLinkCollectionNodes(nodes.data(), &count, data()) != HIDP_STATUS_SUCCESS)
            return false;
        vector<HIDP_VALUE_CAPS> axes(caps.NumberInputValueCaps);
        if (HidP_GetValueCaps(HidP_Input, axes.data(), &caps.NumberInputValueCaps, data()) !=
            HIDP_STATUS_SUCCESS)
            return false;
        for (USHORT j = 1; j < count && slots < fingers.size(); ++j) {
            if (nodes[j].LinkUsagePage != 13 || nodes[j].LinkUsage != 0x22)
                continue;
            Finger f{};
            f.link = j;
            for (auto &v : axes)
                if (v.LinkCollection == j && v.UsagePage == 1 && v.LogicalMax > v.LogicalMin) {
                    auto a = v.IsRange ? v.Range.UsageMin : v.NotRange.Usage;
                    auto b = v.IsRange ? v.Range.UsageMax : v.NotRange.Usage;
                    if (a <= 0x30 && b >= 0x30)
                        f.x = {v.LogicalMin, v.LogicalMax};
                    if (a <= 0x31 && b >= 0x31)
                        f.y = {v.LogicalMin, v.LogicalMax};
                }
            if (f.x.high > f.x.low && f.y.high > f.y.low)
                fingers[slots++] = f;
        }
        if (!slots)
            return false;
        length = caps.InputReportByteLength;
        return length != 0;
    }
    Action report(char *bytes, double time, const Options &opt, bool local) {
        auto value = [&](USHORT page, USHORT link, USHORT usage, ULONG &out) {
            return HidP_GetUsageValue(HidP_Input, page, link, usage, &out, data(), bytes, length) ==
                   HIDP_STATUS_SUCCESS;
        };
        ULONG count = 0;
        if (!value(13, 0, 0x54, count))
            return {};
        if (count > 5 || time - frameTime > .07) {
            remaining = 0;
            pending = {};
            if (count > 5) {
                recognition = {};
                return {};
            }
        }
        frameTime = time;
        if (count) {
            if (remaining)
                recognition = {};
            remaining = count;
            pending = {};
        }
        USAGE buttons[24]{};
        ULONG capacity = ULONG(std::size(buttons));
        if (HidP_GetUsages(HidP_Input, 9, 0, buttons, &capacity, data(), bytes, length) ==
                HIDP_STATUS_SUCCESS &&
            capacity)
            pending.reject = true;
        // Hybrid reports continue the contact count of the first packet.
        for (unsigned i = 0; i < slots && remaining; ++i, --remaining) {
            auto &f = fingers[i];
            capacity = ULONG(std::size(buttons));
            if (HidP_GetUsages(HidP_Input, 13, f.link, buttons, &capacity, data(), bytes, length) !=
                HIDP_STATUS_SUCCESS) {
                pending.reject = true;
                continue;
            }
            auto has = [&](USAGE u) { return find(buttons, buttons + capacity, u) != buttons + capacity; };
            if (!has(0x42))
                continue;
            ULONG x = 0, y = 0, id = 0;
            if (!has(0x47) || !value(1, f.link, 0x30, x) || !value(1, f.link, 0x31, y) ||
                !value(13, f.link, 0x51, id)) {
                pending.reject = true;
                continue;
            }
            pending.add({unsigned(id), f.x.norm(x), f.y.norm(y)});
        }
        if (remaining)
            return {};
        Frame frame = exchange(pending, Frame{});
        return recognition.feed(frame, time, opt, local);
    }
    Action read(HRAWINPUT input, double time, const Options &opt, bool local) {
        if (!listening || !opt.touch())
            return {};
        alignas(RAWINPUT) BYTE storage[8192];
        UINT size = sizeof(storage);
        auto got = GetRawInputData(input, RID_INPUT, storage, &size, sizeof(RAWINPUTHEADER));
        constexpr size_t prefix = offsetof(RAWINPUT, data) + offsetof(RAWHID, bRawData);
        if (got > sizeof(storage) || got < prefix)
            return {};
        auto &raw = *reinterpret_cast<RAWINPUT *>(storage);
        auto &hid = raw.data.hid;
        if (raw.header.dwType != RIM_TYPEHID || !raw.header.hDevice || !hid.dwSizeHid || !hid.dwCount ||
            hid.dwCount > (got - prefix) / hid.dwSizeHid)
            return {};
        if (device != raw.header.hDevice && !prepare(raw.header.hDevice))
            return {};
        if (hid.dwSizeHid != length)
            return {};
        Action result{};
        for (DWORD i = 0; i < hid.dwCount; ++i) {
            auto a = report(reinterpret_cast<char *>(hid.bRawData + i * length), time, opt, local);
            if (a != Action::Off)
                result = a;
        }
        return result;
    }
};
} // namespace wake
