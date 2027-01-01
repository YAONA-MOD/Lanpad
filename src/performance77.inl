// Only the performance page samples process and video memory. No polling while hidden.
struct Perf {
    double last = -1, cpu = -1, memory = -1, gpu = -1;
    uint64_t process = 0;
    double frame = -1, start = 0, fps = -1;
    unsigned frames = 0;
    void presented(double stamp) {
        if (frame < 0 || stamp - frame > .080) {
            frames = 0;
            start = stamp;
        } else if (++frames >= 8 && stamp - start >= .115) {
            fps = frames / (stamp - start);
            frames = 0;
            start = stamp;
        }
        frame = stamp;
    }
    void sample(Renderer &r) {
        double stamp = now();
        if (last >= 0 && stamp - last < .65)
            return;
        PROCESS_MEMORY_COUNTERS_EX data{};
        data.cb = sizeof(data);
        if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&data, sizeof(data)))
            memory = data.WorkingSetSize / 1048576.;
        FILETIME creation{}, exitTime{}, kernel{}, user{};
        if (GetProcessTimes(GetCurrentProcess(), &creation, &exitTime, &kernel, &user)) {
            auto ticks = [](FILETIME x) { return (uint64_t(x.dwHighDateTime) << 32) | x.dwLowDateTime; };
            auto used = ticks(kernel) + ticks(user);
            if (last >= 0 && process && used >= process)
                cpu = clamp(100. * double(used - process) / 10000000. / (stamp - last) /
                                max(1UL, GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)),
                            0., 100.);
            process = used;
        }
        DXGI_QUERY_VIDEO_MEMORY_INFO local{};
        gpu = -1;
        if (!r.software && r.memoryAdapter &&
            SUCCEEDED(r.memoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)))
            gpu = local.CurrentUsage / 1048576.;
        last = stamp;
    }
} perf;
Motion speedChoice, forecastSwitch;
static wstring metric(double value, const wchar_t *unit) {
    if (value < 0)
        return L"—";
    wchar_t text[64]{};
    swprintf_s(text, L"%.1f%s", value, unit);
    return text;
}
void saveFinder() {
    if (!test &&
        !atomicWrite(dataDir / L"finder.cfg", to_wstring(diskSearch) + L" " + to_wstring(fileMode) + L" " +
                                                  to_wstring(linkEverything) + L" " + to_wstring(autoVideo) +
                                                  L" " + to_wstring(anticipate)))
        notice(L"设置保存失败");
}
void speedProfile(int id) {
    if (fileMode == id)
        return;
    fileMode = id;
    animate(speedChoice, float(id), .34f, 4);
    if (files60)
        files60->mode = id;
    if (!id)
        engine60.retireCache(true);
    r.nextBudget = 0;
    saveFinder();
}
