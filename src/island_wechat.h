#pragma once

namespace notch {
// The taskbar exposes an attention signal, not a message or an unread count.
// Keep only the live window identity. No chat, window text or notification store.
struct WeChatSignal {
    struct Target {
        HWND window = nullptr;
        DWORD process = 0;
        bool operator==(const Target &) const = default;
    };
    HWND sink = nullptr;
    UINT message = 0;
    Target last;
    double lastPulse = 0;

    static DWORD processOf(HWND h) {
        DWORD pid = 0;
        if (h)
            GetWindowThreadProcessId(h, &pid);
        return pid;
    }
    static bool matches(const wchar_t *path) {
        auto name = wcsrchr(path, L'\\');
        name = name ? name + 1 : path;
        return !_wcsicmp(name, L"Weixin.exe") || !_wcsicmp(name, L"WeChat.exe");
    }
    static Target identify(HWND h) {
        auto pid = processOf(h);
        if (!pid || h != GetAncestor(h, GA_ROOT))
            return {};
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process)
            return {};
        wchar_t path[2048]{};
        DWORD n = DWORD(size(path));
        bool found = QueryFullProcessImageNameW(process, 0, path, &n) && matches(path);
        CloseHandle(process);
        return found ? Target{h, pid} : Target{};
    }
    bool listen(HWND window, bool enabled) {
        if (sink && (!enabled || window != sink)) {
            DeregisterShellHookWindow(sink);
            sink = nullptr;
            last = {};
        }
        if (enabled && !sink && window) {
            message = RegisterWindowMessageW(L"SHELLHOOK");
            if (message && RegisterShellHookWindow(window))
                sink = window;
        }
        return !enabled || sink != nullptr;
    }
    // A single attention request can pulse repeatedly. A continuous burst
    // must neither keep the island open nor make it pop back up after timeout.
    bool accept(Target incoming, DWORD foreground, double at) {
        if (!incoming.window || !incoming.process || foreground == incoming.process)
            return false;
        bool repeat = last == incoming && at - lastPulse < 4.0;
        last = incoming;
        lastPulse = at;
        return !repeat;
    }
    static bool activate(Target target) {
        if (!target.window || identify(target.window) != target)
            return false;
        if (IsIconic(target.window))
            ShowWindowAsync(target.window, SW_RESTORE);
        else if (!IsWindowVisible(target.window))
            ShowWindowAsync(target.window, SW_SHOW);
        return SetForegroundWindow(target.window) || processOf(GetForegroundWindow()) == target.process;
    }
};
} // namespace notch
