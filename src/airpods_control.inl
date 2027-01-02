#include "airpods_control.h"
// Interoperate with the state and command interface documented by NTPods.
// No driver, raw control sockets, microphone or device pairing are used here.
namespace listening {
using namespace std::chrono_literals;
using Steady = std::chrono::steady_clock;
static bool matches(unsigned pid, std::wstring_view model) {
    if (model.size() != 5 || model.front() != L'A' ||
        model.substr(1).find_first_not_of(L"0123456789") != model.npos)
        return false;
    int id = 0;
    for (auto c : model.substr(1))
        id = id * 10 + int(c - L'0');
    switch (pid) {
    case 0x200e:
        return id == 2083 || id == 2084;
    case 0x200a:
        return id == 2096;
    case 0x201f:
        return id == 3184;
    case 0x201b:
        return id >= 3055 && id <= 3057;
    case 0x2014:
        return id == 2931 || id == 2698 || id == 2699;
    case 0x2024:
        return id >= 3047 && id <= 3049;
    case 0x2027:
        return id >= 3063 && id <= 3065;
    case 0x202d:
        return id == 3454;
    case 0x2036:
    case 0x2037:
    case 0x2030:
    case 0x2032:
        return (id >= 3531 && id <= 3533) || (id >= 3439 && id <= 3441);
    default:
        return false;
    }
}
static std::optional<State> snapshot(std::string_view line, unsigned product) {
    using namespace winrt::Windows::Data::Json;
    State s{Link::Stale, product};
    try {
        auto data = JsonObject::Parse(winrt::to_hstring(line));
        if (data.GetNamedString(L"event", L"") != L"state")
            return std::nullopt;
        if (!data.GetNamedBoolean(L"connected", false) || data.GetNamedBoolean(L"link_stale", false))
            return s;
        auto model = data.GetNamedString(L"model", L"");
        if (!matches(product, std::wstring_view(model))) {
            s.link = model.empty() ? Link::Stale : Link::Ambiguous;
            return s;
        }
        double mode = data.GetNamedNumber(L"anc", 0);
        if (mode < 1 || mode > 4 || int(mode) != mode || (int(mode) == Adaptive && !adaptive(product)))
            return s;
        s.mode = int(mode);
        s.allowOff = data.GetNamedBoolean(L"allow_off", false);
        if (data.HasKey(L"conversational_awareness"))
            s.conversation = data.GetNamedBoolean(L"conversational_awareness");
        if (data.HasKey(L"adaptive_volume"))
            s.volume = data.GetNamedBoolean(L"adaptive_volume");
        s.link = Link::Ready;
    } catch (...) {
        return State{Link::Stale, product};
    }
    return s;
}
static winrt::handle endpoint(const std::wstring &name, DWORD access) {
    auto h = CreateFileW(name.c_str(), access, 0, nullptr, OPEN_EXISTING,
                         FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    return winrt::handle{h == INVALID_HANDLE_VALUE ? nullptr : h};
}
static bool sameServer(HANDLE input, HANDLE output, bool fixture) {
    ULONG a = 0, b = 0;
    if (!GetNamedPipeServerProcessId(input, &a) || !GetNamedPipeServerProcessId(output, &b) || a != b)
        return false;
    if (fixture)
        return a == GetCurrentProcessId();
    winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, a)};
    wchar_t path[1024]{};
    DWORD n = DWORD(std::size(path));
    if (!process || !QueryFullProcessImageNameW(process.get(), 0, path, &n))
        return false;
    return _wcsicmp(PathFindFileNameW(path), L"ntpodsd.exe") == 0;
}
static DWORD transfer(HANDLE file, void *data, DWORD size, bool writing) {
    winrt::handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!event)
        throw E_FAIL;
    OVERLAPPED io{};
    io.hEvent = event.get();
    DWORD n = 0;
    BOOL success = writing ? WriteFile(file, data, size, &n, &io) : ReadFile(file, data, size, &n, &io);
    if (!success) {
        if (GetLastError() != ERROR_IO_PENDING)
            throw E_FAIL;
        if (WaitForSingleObject(io.hEvent, 400) != WAIT_OBJECT_0) {
            CancelIoEx(file, &io);
            GetOverlappedResult(file, &io, &n, TRUE);
            throw E_ABORT;
        }
        if (!GetOverlappedResult(file, &io, &n, FALSE))
            throw E_FAIL;
    }
    if (!n || (writing && n != size))
        throw E_FAIL;
    return n;
}
#include "airpods_transport.inl"
static void run(const std::shared_ptr<Channel> &channel, unsigned product, bool fixture) {
    preview::Apartment apartment;
    std::wstring prefix = fixture ? L"\\\\.\\pipe\\Lanpad-test-" + std::to_wstring(GetCurrentProcessId()) + L"-"
                                  : L"\\\\.\\pipe\\NTPods-";
    auto events = endpoint(prefix + L"events", GENERIC_READ);
    if (!events)
        throw E_FAIL;
    auto commands = endpoint(prefix + L"cmds", GENERIC_WRITE);
    if (!commands || !sameServer(events.get(), commands.get(), fixture))
        throw E_FAIL;
    auto write = [&](std::string data) { transfer(commands.get(), data.data(), DWORD(data.size()), true); };
    constexpr auto query = "{\"cmd\":\"get_state\"}\n";
    write(query);
    auto now = Steady::now(), deadline = now + 1800ms, heartbeat = now + 4s;
    State latest{Link::Checking, product};
    Action inFlight = None;
    bool desired = false, probe = false;
    std::string buffer;
    for (;;) {
        Action action = None;
        {
            std::unique_lock lock(channel->lock);
            channel->wake.wait_for(lock, 70ms, [&] { return channel->stopped || channel->request != None; });
            if (channel->stopped)
                return;
            action = std::exchange(channel->request, None);
        }
        now = Steady::now();
        // Drain queued device changes before writing a click. A disconnected
        // or different pair must never inherit a pending command.
        State before = latest;
        DWORD available = 0;
        if (!PeekNamedPipe(events.get(), nullptr, 0, nullptr, &available, nullptr) || available > 65536)
            throw E_FAIL;
        if (available) {
            auto start = buffer.size();
            buffer.resize(start + available);
            auto n = transfer(events.get(), buffer.data() + start, available, false);
            buffer.resize(start + n);
            if (buffer.size() > 65536)
                throw E_FAIL;
            size_t pos = 0;
            for (;;) {
                auto end = buffer.find('\n', pos);
                if (end == buffer.npos)
                    break;
                auto next = snapshot(std::string_view(buffer).substr(pos, end - pos), product);
                pos = end + 1;
                if (!next)
                    continue;
                latest = *next;
                probe = false;
                heartbeat = now + 4s;
                if (latest.link != Link::Ready || (inFlight != None && active(latest, inFlight) == desired))
                    inFlight = None;
            }
            buffer.erase(0, pos);
        }
        if (action != None && before == latest && inFlight == None && buffer.empty()) {
            auto line = command(latest, action);
            if (!line.empty()) {
                {
                    std::lock_guard guard(channel->lock);
                    if (channel->stopped)
                        return;
                }
                write(line);
                desired = !active(latest, action);
                inFlight = action;
                deadline = now + 1800ms;
            }
        }
        if ((probe || latest.link == Link::Checking || inFlight != None) && now >= deadline) {
            channel->publish(State{Link::NoReply, product});
            return;
        }
        if (now >= heartbeat) {
            write(query);
            heartbeat = now + 4s;
            if (latest.link == Link::Ready) {
                probe = true;
                deadline = now + 1800ms;
            }
        }
        auto state = latest;
        state.pending = inFlight;
        channel->publish(state);
    }
}
std::shared_ptr<Channel> connect(HWND window, unsigned product, bool localFixture, std::wstring address) {
    auto channel = std::make_shared<Channel>();
    channel->sink = window;
    channel->current = {Link::Checking, product};
    try {
        std::thread([channel, product, localFixture, address = std::move(address)] {
            try {
                if (address.empty() || !airTransport(channel, product, localFixture, address))
                    run(channel, product, localFixture);
            } catch (...) {
                channel->publish(State{Link::Offline, product});
            }
        }).detach();
    } catch (...) {
        channel->publish(State{Link::Offline, product});
    }
    return channel;
}
} // namespace listening