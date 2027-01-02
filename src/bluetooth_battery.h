#pragma once
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace headset {
constexpr UINT Changed = WM_APP + 200;
struct Model {
    unsigned product;
    const wchar_t *name;
    bool maxHeadphones = false;
};
// Product IDs from Apple's Bluetooth device services, distinct from A-numbers.
// Keep both case variants and connector revisions separate in matching.
inline constexpr Model models[] = {
    {0x2002, L"AirPods 1"},          {0x200f, L"AirPods 2"},         {0x2013, L"AirPods 3"},
    {0x2019, L"AirPods 4"},          {0x201b, L"AirPods 4 降噪版"},  {0x2036, L"AirPods 5"},
    {0x2037, L"AirPods 5"},          {0x2030, L"AirPods 5"},         {0x2032, L"AirPods 5"},
    {0x200e, L"AirPods Pro"},        {0x2014, L"AirPods Pro 2"},     {0x2024, L"AirPods Pro 2"},
    {0x2027, L"AirPods Pro 3"},      {0x200a, L"AirPods Max", true}, {0x201f, L"AirPods Max", true},
    {0x202d, L"AirPods Max 2", true}};
inline const Model *model(unsigned product) {
    for (auto &m : models)
        if (m.product == product)
            return &m;
    return nullptr;
}
inline unsigned appleProduct(std::wstring hardware) {
    CharUpperBuffW(hardware.data(), DWORD(hardware.size()));
    for (auto key : {L"VID&0001004C_PID&", L"VID&004C_PID&"}) {
        size_t i = hardware.find(key);
        if (i == hardware.npos)
            continue;
        i += wcslen(key);
        if (i + 4 > hardware.size())
            continue;
        auto hex = hardware.substr(i, 4);
        if (hex.find_first_not_of(L"0123456789ABCDEF") != hex.npos)
            continue;
        auto pid = unsigned(wcstoul(hex.c_str(), nullptr, 16));
        if (model(pid))
            return pid;
    }
    return 0;
}
struct Cell {
    int percent = -1;
    bool charging = false;
    bool operator==(const Cell &) const = default;
};
enum Part { Whole, Left, Right, Case };
struct Reading {
    std::array<Cell, 4> parts{};
    enum class Position { Unknown, LeftEar, RightEar, BothEars, CaseOpen, CaseClosed };
    Position position = Position::Unknown;
    const wchar_t *status() const {
        switch (position) {
        case Position::LeftEar:
            return L"左耳佩戴中";
        case Position::RightEar:
            return L"右耳佩戴中";
        case Position::BothEars:
            return L"双耳佩戴中";
        case Position::CaseOpen:
            return L"充电盒已打开";
        case Position::CaseClosed:
            return L"充电盒已合上";
        default:
            return L"";
        }
    }
    bool split() const {
        return parts[Left].percent >= 0 || parts[Right].percent >= 0 || parts[Case].percent >= 0;
    }
    bool valid() const {
        return parts[Whole].percent >= 0 || split();
    }
    int low() const {
        int mask = 0;
        for (int i = split() ? Left : Whole; i <= (split() ? Case : Whole); ++i) {
            auto c = parts[i];
            if (c.percent >= 0 && c.percent <= 20 && !c.charging)
                mask |= 1 << i;
        }
        return mask;
    }
    bool operator==(const Reading &) const = default;
};
// Only the public status prefix is used. No pairing payloads, identifiers or
// encrypted extension data are needed. Missing nibbles must never become 0%.
inline Reading decode(std::span<const uint8_t> data, unsigned expected) {
    auto type = model(expected);
    if (!type || data.size() < 27 || data[0] != 7 || data[1] != 25 || data[2] != 1 ||
        (data[3] | unsigned(data[4]) << 8) != expected)
        return {};
    auto cell = [](int n, bool charge) { return n <= 10 ? Cell{10 * n, charge} : Cell{}; };
    auto a = cell(data[6] & 15, (data[7] & 16) != 0);
    auto b = cell(data[6] >> 4, (data[7] & 32) != 0);
    Reading result;
    if (type->maxHeadphones) {
        result.parts[Whole] = a.percent >= 0 ? a : b;
    } else {
        bool left = (data[5] & 0x20) != 0;
        result.parts[left ? Left : Right] = a;
        result.parts[left ? Right : Left] = b;
        result.parts[Case] = cell(data[7] & 15, (data[7] & 64) != 0);
        // Ear flags use the same reporting-side convention as the levels.
        // The lid bit has no meaning when both buds are out of the case.
        bool l = (data[5] & (left ? 2 : 8)) != 0, r = (data[5] & (left ? 8 : 2)) != 0;
        using Position = Reading::Position;
        if (l && r)
            result.position = Position::BothEars;
        else if (l || r)
            result.position = l ? Position::LeftEar : Position::RightEar;
        else if ((data[5] & 0x54) && result.parts[Case].percent >= 0)
            result.position = (data[8] & 8) ? Position::CaseClosed : Position::CaseOpen;
    }
    return result;
}
struct Device {
    std::wstring id, name;
    unsigned product = 0;
    Reading power;
    bool operator==(const Device &) const = default;
};
using Devices = std::vector<Device>;
using Time = std::chrono::steady_clock::time_point;
struct Signal {
    uint64_t source = 0;
    Time seen{}, conflict{};
    Reading value;
    void receive(uint64_t address, const Reading &reading, Time now) {
        if (source && source != address && now - seen < std::chrono::seconds(12))
            conflict = now + std::chrono::seconds(12);
        source = address;
        seen = now;
        value = reading;
    }
    bool apply(Device &device, Time now) const {
        if (!source || now < conflict || now - seen >= std::chrono::seconds(30) || !value.valid())
            return false;
        device.power = value;
        return true;
    }
};
struct Monitor {
    std::mutex lock;
    std::condition_variable wake;
    bool stop = false, refresh = false;
    Devices latest;
    HWND sink = nullptr;
    void close() {
        std::lock_guard guard(lock);
        stop = true;
        sink = nullptr;
        wake.notify_one();
    }
    void update() {
        std::lock_guard guard(lock);
        refresh = true;
        wake.notify_one();
    }
    Devices read() {
        std::lock_guard guard(lock);
        return latest;
    }
};
std::shared_ptr<Monitor> watch(HWND window);
} // namespace headset