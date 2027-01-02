{
    using namespace listening;
    using Bytes = vector<BYTE>;
    auto until = [](auto check) {
        for (int i = 0; i < 240; ++i) {
            if (check())
                return true;
            Sleep(10);
        }
        return false;
    };
    auto name = L"\\\\.\\pipe\\Lanpad-test-" + to_wstring(GetCurrentProcessId()) + L"-aap";
    auto makeServer = [&] {
        return CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                    PIPE_REJECT_REMOTE_CLIENTS,
                                1, 8192, 8192, 0, nullptr);
    };
    auto server = makeServer();
    auto receive = [&](Bytes expected) {
        DWORD got = 0;
        BYTE data[256]{};
        return until([&] { return PeekNamedPipe(server, nullptr, 0, nullptr, &got, nullptr) && got; }) &&
               ReadFile(server, data, sizeof(data), &got, nullptr) && Bytes(data, data + got) == expected;
    };
    auto send = [&](Bytes value) {
        DWORD wrote = 0;
        return WriteFile(server, value.data(), DWORD(value.size()), &wrote, nullptr) && wrote == value.size();
    };
    auto invalid = listening::connect(nullptr, 0x2024, true, L"000000000000");
    expect(until([&] { return invalid->read().link == Link::Offline; }), "ignore unknown remote address");
    invalid->close();
    auto channel = listening::connect(nullptr, 0x2024, true, L"112233445566");
    expect(receive({'A', 'P', 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0, 0}),
           "open pipe only for selected paired address");
    expect(send({2, 0, 0, 0, 0}) && receive({0, 0, 4, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0}),
           "AAP open response and handshake");
    expect(send({0, 1, 0, 4, 0}) && receive({4, 0, 4, 0, 77, 0, 255, 0, 0, 0, 0, 0, 0, 0}) &&
               receive({4, 0, 4, 0, 15, 0, 255, 255, 255, 255}),
           "subscribe after handshake");
    send({0, 4, 0, 4, 0, 4, 0, 3, 4, 1, 83, 2, 0, 2, 1, 91, 1, 0, 8, 1, 60, 2, 0});
    send({0, 4, 0, 4, 0, 9, 0, 0x28, 2, 0, 0, 0});
    send({0, 4, 0, 4, 0, 9, 0, 0x0d, 2, 0, 0, 0});
    expect(until([&] { return channel->read().link == Link::Ready; }), "integrated mode report");
    auto before = channel->read();
    expect(before.power.parts[headset::Left].percent == 83 && before.power.parts[headset::Right].charging &&
               before.power.parts[headset::Case].percent == 60 && before.mode == CancelNoise &&
               !channel->send(before, PersonalVolume) && !channel->send(before, Off),
           "split battery and reported capabilities");
    expect(channel->send(before, Adaptive) && !channel->send(before, Transparent) &&
               receive({4, 0, 4, 0, 9, 0, 13, 4, 0, 0, 0}) && channel->read().mode == CancelNoise,
           "single AAP request pending until confirmed");
    send({0, 4, 0, 4, 0, 9, 0, 13, 4, 0, 0, 0});
    expect(until([&] { return channel->read().mode == Adaptive && channel->read().pending == None; }),
           "device confirmed adaptive mode");
    expect(channel->send(channel->read(), Conversation) && receive({4, 0, 4, 0, 9, 0, 0x28, 1, 0, 0, 0}),
           "conversation request");
    send({0, 4, 0, 4, 0, 9, 0, 0x28, 1, 0, 0, 0});
    expect(until([&] { return active(channel->read(), Conversation); }), "received conversation status");
    if (GetEnvironmentVariableW(L"LANPAD_BENCH_AIR", nullptr, 0)) {
        auto micros = [] {
            FILETIME start{}, exit{}, kernel{}, user{};
            GetProcessTimes(GetCurrentProcess(), &start, &exit, &kernel, &user);
            auto ticks = [](FILETIME f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
            return (ticks(kernel) + ticks(user)) / 10;
        };
        auto cpu = micros();
        Sleep(2000);
        auto idle = micros() - cpu;
        DWORD available = 0;
        expect(PeekNamedPipe(server, nullptr, 0, nullptr, &available, nullptr) && !available,
               "no idle control traffic");
        vector<double> times;
        for (int i = 0; i < 24; ++i) {
            auto target = i % 2 ? Adaptive : Transparent;
            auto start = chrono::steady_clock::now();
            if (!channel->send(channel->read(), target) ||
                !receive({4, 0, 4, 0, 9, 0, 13, BYTE(target), 0, 0, 0}) ||
                !send({0, 4, 0, 4, 0, 9, 0, 13, BYTE(target), 0, 0, 0}) ||
                !until([&] { return channel->read().mode == target && channel->read().pending == None; }))
                break;
            times.push_back(chrono::duration<double, milli>(chrono::steady_clock::now() - start).count());
        }
        expect(times.size() == 24, "24 AAP round trips");
        if (times.size() == 24) {
            sort(times.begin(), times.end());
            cout << "Air loopback idle_2s_process_cpu_us=" << idle << " median_ms=" << times[11]
                 << " p95_ms=" << times[22] << endl;
        }
    }
    send({1});
    expect(until([&] { return channel->read().link == Link::Stale; }) && !channel->send(before, Transparent),
           "stop on channel closed");
    channel->close();
    CloseHandle(server);
    server = makeServer();
    channel = listening::connect(nullptr, 0x2024, true, L"112233445566");
    expect(receive({'A', 'P', 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0, 0}) && send({2, 1, 0, 0, 0}) &&
               until([&] { return channel->read().link == Link::Stale; }),
           "busy WPods channel is left alone");
    channel->close();
    CloseHandle(server);
    server = makeServer();
    channel = listening::connect(nullptr, 0x2024, true, L"112233445566");
    expect(receive({'A', 'P', 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0, 0}), "reopen after peer disconnect");
    std::weak_ptr<Channel> ref = channel;
    channel->close();
    channel.reset();
    expect(until([&] { return ref.expired(); }), "dismiss cancels the outstanding pipe read");
    CloseHandle(server);
}
