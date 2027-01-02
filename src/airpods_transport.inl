// Local WPods-compatible message pipe. Keep the control channel scoped to the
// open details view and to the paired classic Bluetooth address.
#pragma comment(lib, "advapi32.lib")
static bool airServer(HANDLE pipe, const wchar_t *service) {
    ULONG pid = 0;
    if (!GetNamedPipeServerProcessId(pipe, &pid))
        return false;
    if (!service)
        return pid == GetCurrentProcessId();
    auto manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager)
        return false;
    auto svc = OpenServiceW(manager, service, SERVICE_QUERY_STATUS);
    CloseServiceHandle(manager);
    if (!svc)
        return false;
    SERVICE_STATUS_PROCESS status{};
    DWORD n = 0;
    bool ok = QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE *>(&status),
                                   sizeof(status), &n) &&
              status.dwCurrentState == SERVICE_RUNNING && status.dwProcessId == pid;
    CloseServiceHandle(svc);
    return ok;
}
static void airPacket(State &s, const BYTE *p, DWORD n) {
    if (n < 7 || p[0] != 4 || p[1] || p[2] != 4 || p[3] || p[5])
        return;
    if (p[4] == 4 && n == 7u + p[6] * 5u) {
        for (unsigned i = 7; i < n; i += 5) {
            auto part = p[i] == 1   ? headset::Whole
                        : p[i] == 2 ? headset::Right
                        : p[i] == 4 ? headset::Left
                        : p[i] == 8 ? headset::Case
                                    : -1;
            if (part < 0)
                continue;
            int level = p[i + 2], status = p[i + 3];
            s.power.parts[part] =
                level > 100 || status == 4 ? headset::Cell{} : headset::Cell{level, status == 1 || status == 5};
        }
    } else if (p[4] == 9 && n >= 8) {
        int value = p[7];
        if (p[6] == 13 && value >= Off && value <= (adaptive(s.product) ? Adaptive : Transparent)) {
            s.mode = value;
            s.link = Link::Ready;
        } else if (value == 1 || value == 2) {
            if (p[6] == 0x28)
                s.conversation = value == 1;
            if (p[6] == 0x26)
                s.volume = value == 1;
            if (p[6] == 0x34)
                s.allowOff = value == 1;
        }
    }
}

// One outstanding read. Device input, a click, and closing the panel all wake
// the same worker. An idle session has no timer and sends no keep-alive traffic.
struct AirRead {
    HANDLE pipe;
    winrt::handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    OVERLAPPED io{};
    BYTE data[8192]{};
    bool waiting = false;
    explicit AirRead(HANDLE h) : pipe(h) {
        if (!event)
            throw E_FAIL;
        begin();
    }
    void begin() {
        io = {};
        io.hEvent = event.get();
        ResetEvent(io.hEvent);
        if (!ReadFile(pipe, data, sizeof(data), nullptr, &io) && GetLastError() != ERROR_IO_PENDING)
            throw E_FAIL;
        waiting = true;
    }
    DWORD finish() {
        DWORD n = 0;
        if (!GetOverlappedResult(pipe, &io, &n, FALSE) || !n)
            throw E_FAIL;
        waiting = false;
        return n;
    }
    ~AirRead() {
        if (waiting) {
            DWORD n;
            CancelIoEx(pipe, &io);
            GetOverlappedResult(pipe, &io, &n, TRUE);
        }
    }
};
static bool airTransport(const std::shared_ptr<Channel> &channel, unsigned product, bool fixture,
                         const std::wstring &address) {
    if (address.size() != 12 || address.find_first_not_of(L"0123456789ABCDEF") != address.npos ||
        address == L"000000000000" || address == L"FFFFFFFFFFFF" || !noise(product))
        throw E_FAIL;
    const wchar_t *service = fixture ? nullptr : L"LanpadAir";
    // Exclude FILE_CREATE_PIPE_INSTANCE, which the local user ACL deliberately denies.
    constexpr DWORD access =
        FILE_READ_DATA | FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE;
    auto pipe =
        endpoint(fixture ? L"\\\\.\\pipe\\Lanpad-test-" + std::to_wstring(GetCurrentProcessId()) + L"-aap"
                         : std::wstring(L"\\\\.\\pipe\\LanpadAir.Aap"),
                 access);
    if (!pipe && !fixture) {
        service = L"WPodsService";
        pipe = endpoint(L"\\\\.\\pipe\\WPods.Aap", access);
        if (!pipe)
            return false;
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!pipe || !airServer(pipe.get(), service) ||
        !SetNamedPipeHandleState(pipe.get(), &mode, nullptr, nullptr))
        throw E_FAIL;
    auto write = [&](std::initializer_list<BYTE> bytes) {
        BYTE data[16]{};
        if (bytes.size() > sizeof(data))
            throw E_FAIL;
        std::copy(bytes.begin(), bytes.end(), data);
        transfer(pipe.get(), data, DWORD(bytes.size()), true);
    };
    BYTE open[10]{'A', 'P'};
    uint64_t mac = wcstoull(address.c_str(), nullptr, 16);
    memcpy(open + 2, &mac, sizeof(mac));
    transfer(pipe.get(), open, sizeof(open), true);
    State latest{Link::Checking, product};
    enum { Opening, Handshake, Listening } phase = Opening;
    auto deadline = Steady::now() + 10s;
    Action pending = None;
    bool desired = false;
    AirRead input(pipe.get());
    HANDLE events[]{channel->signal, input.event.get()};
    for (;;) {
        DWORD timeout = INFINITE;
        if (latest.link != Link::Ready || pending != None) {
            auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Steady::now());
            timeout = left <= 0ms ? 0 : DWORD(left.count());
        }
        if (WaitForMultipleObjects(2, events, FALSE, timeout) == WAIT_FAILED)
            throw E_FAIL;
        Action action = None;
        {
            std::lock_guard guard(channel->lock);
            if (channel->stopped)
                return true;
            action = std::exchange(channel->request, None);
        }
        auto before = latest;
        for (unsigned count = 0; WaitForSingleObject(input.event.get(), 0) == WAIT_OBJECT_0; ++count) {
            if (count == 128)
                throw E_FAIL;
            DWORD n = input.finish();
            const BYTE *msg = input.data;
            if (phase == Opening) {
                if (n != 5 || msg[0] != 2 || msg[1] || msg[2] || msg[3] || msg[4]) {
                    channel->publish({Link::Stale, product});
                    return true;
                }
                write({0, 0, 4, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0});
                phase = Handshake;
                deadline = Steady::now() + 10s;
            } else if (msg[0] == 1) {
                channel->publish({Link::Stale, product});
                return true;
            } else if (msg[0] == 0 && n > 1) {
                if (phase == Handshake) {
                    std::unique_lock lock(channel->lock);
                    if (channel->wake.wait_for(lock, 100ms, [&] { return channel->stopped; }))
                        return true;
                    lock.unlock();
                    write({4, 0, 4, 0, 77, 0, 255, 0, 0, 0, 0, 0, 0, 0});
                    write({4, 0, 4, 0, 15, 0, 255, 255, 255, 255});
                    phase = Listening;
                    deadline = Steady::now() + 4s;
                }
                airPacket(latest, msg + 1, n - 1);
                if (pending != None && active(latest, pending) == desired)
                    pending = None;
            }
            input.begin();
        }
        before.power = latest.power;
        if (action != None && before == latest && pending == None && !command(latest, action).empty()) {
            {
                std::lock_guard guard(channel->lock);
                if (channel->stopped)
                    return true;
            }
            desired = !active(latest, action);
            BYTE id = action == Conversation ? 0x28 : action == PersonalVolume ? 0x26 : 13;
            BYTE value = id == 13 ? BYTE(action) : BYTE(desired ? 1 : 2);
            write({4, 0, 4, 0, 9, 0, id, value, 0, 0, 0});
            pending = action;
            deadline = Steady::now() + 1800ms;
        }
        if ((latest.link != Link::Ready || pending != None) && Steady::now() >= deadline) {
            channel->publish({Link::NoReply, product});
            return true;
        }
        auto state = latest;
        state.pending = pending;
        channel->publish(state);
    }
}
