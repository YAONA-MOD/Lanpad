{
    using namespace listening;
    expect(!noise(0x2002) && !noise(0x200f) && !noise(0x2013) && !noise(0x2019) && !noise(0),
           "no ANC controls on unsupported products");
    expect(noise(0x200e) && noise(0x200a) && noise(0x201f) && !adaptive(0x200e) && !adaptive(0x201f),
           "Pro 1 and Max 1 expose only classic modes");
    for (auto id : {0x201b, 0x2014, 0x2024, 0x2027, 0x202d, 0x2036, 0x2037, 0x2030, 0x2032})
        expect(adaptive(id) && noise(id), "adaptive generation recognized");
    State s{Link::Ready, 0x2024, CancelNoise, false, false, true};
    expect(command(s, Off).empty() && command(s, CancelNoise).empty() && !command(s, Transparent).empty(),
           "Off must be available and active mode is a no-op");
    s.product = 0x200e;
    expect(command(s, Adaptive).empty() && command(s, Conversation).empty() && !command(s, Off).empty(),
           "feature gating also applies to outgoing commands");

    // Only test pipes in this process. Never contact a real headset while testing.
    struct PipePair {
        HANDLE events = INVALID_HANDLE_VALUE, commands = INVALID_HANDLE_VALUE;
        ~PipePair() {
            if (events != INVALID_HANDLE_VALUE)
                CloseHandle(events);
            if (commands != INVALID_HANDLE_VALUE)
                CloseHandle(commands);
        }
    } pipes;
    auto prefix = L"\\\\.\\pipe\\Lanpad-test-" + to_wstring(GetCurrentProcessId()) + L"-";
    auto serve = [&](wstring suffix, DWORD direction) {
        return CreateNamedPipeW((prefix + suffix).c_str(), direction | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                8192, 8192, 0, nullptr);
    };
    pipes.events = serve(L"events", PIPE_ACCESS_OUTBOUND);
    pipes.commands = serve(L"cmds", PIPE_ACCESS_INBOUND);
    auto channel = listening::connect(nullptr, 0x2024, true);
    auto until = [](auto check) {
        for (int i = 0; i < 120; ++i) {
            if (check())
                return true;
            Sleep(10);
        }
        return false;
    };
    auto receive = [&](std::string expected) {
        DWORD got = 0;
        char msg[256]{};
        return until(
                   [&] { return PeekNamedPipe(pipes.commands, nullptr, 0, nullptr, &got, nullptr) && got; }) &&
               ReadFile(pipes.commands, msg, sizeof(msg), &got, nullptr) && string(msg, got) == expected;
    };
    auto publish = [&](string line) {
        DWORD wrote = 0;
        return WriteFile(pipes.events, line.data(), DWORD(line.size()), &wrote, nullptr) &&
               wrote == line.size();
    };
    expect(receive("{\"cmd\":\"get_state\"}\n"), "local NTPods client requests state only on open");
    auto body = std::string("{\"event\":\"state\",\"connected\":true,\"allow_off\":true,\"model\":\"A3047\",");
    publish("{\"event\":\"overlay\"}\n" + body);
    publish("\"anc\":2,\"conversational_awareness\":false,\"adaptive_volume\":true}\n");
    expect(until([&] { return channel->read().link == Link::Ready; }),
           "partial JSON and multiple local messages");
    Island panel;
    panel.visible = panel.reduced = true;
    panel.options.on[notch::Options::Bluetooth] = true;
    headset::Device device{L"fixture", L"AirPods Pro 2", 0x2024};
    panel.batteryUpdate({device}, 1);
    panel.click(Island::OpenBluetooth, 1.1);
    expect(panel.airView.to && panel.airState.link == Link::Offline && panel.hit({x, 76}, 1.2) == Island::Body,
           "no service shows instructions instead of synthetic switches");
    panel.airChannel = channel;
    panel.airState = channel->read();
    auto centerOf = [&](Island::Hit h) {
        auto b = panel.airBox(h);
        return P{notch::Layout::midX(b), notch::Layout::rowY(b)};
    };
    for (auto h : {Island::AirOff, Island::AirNoise, Island::AirTransparent, Island::AirAdaptive,
                   Island::AirTalk, Island::AirVolume, Island::AirClose, Island::AirSound})
        expect(panel.hit(centerOf(h), 1.3) == h, "AirPods control and hit box aligned");
    auto press = [&](Island::Hit h) {
        panel.pointerDown(centerOf(h), 2);
        panel.pointerUp(centerOf(h), 2.1);
    };
    press(Island::AirAdaptive);
    expect(receive("{\"cmd\":\"set_anc\",\"mode\":4}\n") && panel.airState.pending == Adaptive &&
               panel.airState.mode == CancelNoise && panel.hit(centerOf(Island::AirTalk), 2.2) == Island::Body,
           "request adaptive mode once and wait for backend state");
    publish(body + "\"anc\":4,\"conversational_awareness\":false,\"adaptive_volume\":true}\n");
    expect(until([&] { return channel->read().mode == Adaptive; }), "backend mode update");
    panel.airState = channel->read();
    press(Island::AirTalk);
    expect(receive("{\"cmd\":\"set_feature\",\"feature\":40,\"on\":true}\n"), "conversation awareness on");
    publish(body + "\"anc\":4,\"conversational_awareness\":true,\"adaptive_volume\":true}\n");
    expect(until([&] { return active(channel->read(), Conversation); }), "conversation status updated");
    panel.airState = channel->read();
    press(Island::AirVolume);
    expect(receive("{\"cmd\":\"set_feature\",\"feature\":38,\"on\":false}\n"), "personalized volume off");
    publish(body + "\"anc\":4,\"link_stale\":true}\n");
    expect(until([&] { return channel->read().link == Link::Stale; }) &&
               !channel->send(channel->read(), Transparent),
           "stale connections stop commands");
    publish("{\"event\":\"state\",\"connected\":true,\"anc\":2,\"model\":\"A3063\"}\n");
    expect(until([&] { return channel->read().link == Link::Ambiguous; }), "reject wrong product");
    auto other = device;
    other.id = L"second";
    panel.batteryUpdate({device, other}, 3);
    expect(!panel.airChannel && panel.airState.link == Link::Ambiguous, "a second pair closes the session");
    panel.reduced = false;
    panel.applyAirState({Link::Ready, 0x2024, CancelNoise, true, false, true}, 3.1);
    panel.applyAirState({Link::Ready, 0x2024, Transparent, true, true, false}, 3.2);
    expect(panel.airMode.value(3.31) > 2 && panel.airMode.value(3.31) < 3 &&
               panel.airConversation.value(3.31) > 0 && panel.airPersonal.value(3.31) < 1,
           "mode highlight and feature switches animate on backend changes");
    panel.reduced = true;
    panel.applyAirState({Link::Ready, 0x2024, Adaptive, true, false, true}, 3.32);
    expect(panel.airMode.value(3.32) == float(Adaptive) && !panel.airConversation.active(3.32),
           "reduced motion snaps to the reported setting");
    panel.batteryUpdate({}, 4);
    expect(!panel.airView.to && !panel.flow.to, "disconnect closes the panel");
    channel->close();
}