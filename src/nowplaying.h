#pragma once
#include "media.h"
#include <array>
#include <algorithm>
#include <chrono>
#include <memory>
#include <string>

namespace playing {
constexpr unsigned Changed = WM_APP + 192, Volume = WM_APP + 194, Quiet = WM_APP + 195;
using Seconds = std::chrono::duration<double>;
inline double clock() {
    return Seconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}
enum class Action { None, Previous, Toggle, Next, Seek };
struct Track {
    std::wstring source, title, artist, device;
    std::shared_ptr<const preview::Image> art;
    uint64_t revision = 0;
    bool available = false, playing = false, previous = false, toggle = false, next = false, seek = false;
    double position = 0, duration = 0, captured = 0, rate = 1;
    double minSeek = 0, maxSeek = 0;
    double elapsed(double at) const {
        double x = position + (playing ? std::max(0., at - captured) * rate : 0.);
        return duration > 0 ? std::clamp(x, 0., duration) : std::max(0., x);
    }
};
struct Snapshot {
    Track track;
    std::array<float, 6> levels{};
    bool failed = false, unavailable = false;
};
struct Controller {
    virtual ~Controller() = default;
    virtual Snapshot read() = 0;
    virtual bool notificationsMuted() const { return false; }
    virtual void display(bool visible, bool meter) = 0;
    virtual void command(Action op, uint64_t revision, double position = 0) = 0;
};
std::unique_ptr<Controller> connect(HWND sink);
} // namespace playing
