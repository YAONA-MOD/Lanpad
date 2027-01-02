#pragma once
#include "bluetooth_battery.h"
#include <utility>
#include <optional>

namespace listening {
constexpr UINT Changed = WM_APP + 201;
enum class Link { Checking, Offline, Unsupported, Ambiguous, Stale, Ready, NoReply };
enum Action { None, Off, CancelNoise, Transparent, Adaptive, Conversation, PersonalVolume };
struct State {
    Link link = Link::Offline;
    unsigned product = 0;
    int mode = 0;
    bool allowOff = false;
    std::optional<bool> conversation, volume;
    Action pending = None;
    headset::Reading power;
    bool operator==(const State &) const = default;
};
inline bool adaptive(unsigned pid) {
    switch (pid) {
    case 0x201b:
    case 0x2014:
    case 0x2024:
    case 0x2027:
    case 0x202d:
    case 0x2030:
    case 0x2032:
    case 0x2036:
    case 0x2037:
        return true;
    default:
        return false;
    }
}
inline bool noise(unsigned pid) {
    return adaptive(pid) || pid == 0x200e || pid == 0x200a || pid == 0x201f;
}
inline bool supported(const State &s, Action action) {
    if (s.link != Link::Ready || !noise(s.product))
        return false;
    switch (action) {
    case Off:
        return s.allowOff || !adaptive(s.product) || s.mode == Off;
    case CancelNoise:
    case Transparent:
        return true;
    case Adaptive:
        return adaptive(s.product);
    case Conversation:
        return adaptive(s.product) && s.conversation.has_value();
    case PersonalVolume:
        return adaptive(s.product) && s.volume.has_value();
    default:
        return false;
    }
}
inline bool active(const State &s, Action action) {
    if (!supported(s, action))
        return false;
    if (action == Conversation)
        return *s.conversation;
    if (action == PersonalVolume)
        return *s.volume;
    return s.mode == action;
}
inline std::string command(const State &s, Action action) {
    if (s.pending != None || !supported(s, action))
        return {};
    if (action == Conversation || action == PersonalVolume) {
        return std::string("{\"cmd\":\"set_feature\",\"feature\":") + (action == Conversation ? "40" : "38") +
               ",\"on\":" + (active(s, action) ? "false" : "true") + "}\n";
    }
    if (s.mode == action)
        return {};
    return "{\"cmd\":\"set_anc\",\"mode\":" + std::to_string(int(action)) + "}\n";
}
struct Channel {
    HWND sink = nullptr;
    std::mutex lock;
    std::condition_variable wake;
    HANDLE signal = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~Channel() {
        if (signal)
            CloseHandle(signal);
    }
    void notify() {
        if (signal)
            SetEvent(signal);
        wake.notify_one();
    }
    State current;
    bool stopped = false;
    Action request = None;
    void close() {
        std::lock_guard guard(lock);
        stopped = true;
        sink = nullptr;
        request = None;
        notify();
    }
    State read() {
        std::lock_guard guard(lock);
        return current;
    }
    bool send(const State &expected, Action action) {
        std::lock_guard guard(lock);
        if (stopped || request != None || expected != current || command(current, action).empty())
            return false;
        current.pending = request = action;
        notify();
        return true;
    }
    void publish(const State &s) {
        std::lock_guard guard(lock);
        if (stopped || current == s)
            return;
        if (s.link != Link::Ready)
            request = None;
        else if (request != None)
            return;
        current = s;
        if (sink)
            PostMessageW(sink, Changed, 0, 0);
    }
};
// Keep all I/O outside the window procedure. No service is installed or started.
std::shared_ptr<Channel> connect(HWND window, unsigned product, bool localFixture = false,
                                 std::wstring address = {});
} // namespace listening