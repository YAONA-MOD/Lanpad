// Inside library. Directory notifications are hints; full verification is still scheduled.
// Never traverse an arbitrary path from a saved queue, a link, or a cloud placeholder.
namespace change {
struct Work {
    set<fs::path> shallow, deep;
    bool overflow = false, links = false;
    bool empty() const { return !overflow && !links && shallow.empty() && deep.empty(); }
};
bool allowed(const fs::path &p, const Keys &omit, bool inspect) {
    if (!p.is_absolute() || p.root_name().wstring().size() != 2 || p.lexically_normal() != p || p == home ||
        p == dataDir)
        return false;
    auto path = lower(p.wstring());
    for (auto &o : omit)
        if (path == lower(o) || under(p, o))
            return false;
    if (under(p, home) || under(p, dataDir))
        return false;
    for (auto &part : p.relative_path())
        if (volumes::skipFolder(lower(part.wstring())))
            return false;
    if (inspect) {
        auto drive = GetDriveTypeW(p.root_path().c_str());
        if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE)
            return false;
        auto cur = p.root_path();
        for (auto &part : p.relative_path()) {
            cur /= part;
            auto attr = GetFileAttributesW(cur.c_str());
            if ((attr & volumes::skip) || !(attr & FILE_ATTRIBUTE_DIRECTORY))
                return false;
        }
    }
    return true;
}
struct Watch {
    // Optional file-index client consumes raw paths, independently of the app-catalog filters.
    function<void(const fs::path &,DWORD)> fileEvent;
    function<void()> onPending,onDegraded;
    void fallback() {
        if (!degraded.exchange(true) && onDegraded) onDegraded();
    }
    mutex gate;
    Work pending;
    atomic<ULONGLONG> first = 0, last = 0;
    Keys omit;
    atomic<bool> degraded = false, ready = false;
    jthread thread;
    void note(const fs::path &p, bool subtree, bool shortcut = false) {
        lock_guard lock(gate);
        auto now = GetTickCount64();
        if (!first) {
            first = now;
            if (onPending) onPending();
        }
        last = now;
        if (p.empty() && !shortcut)
            pending.overflow = true;
        else if (shortcut)
            pending.links = true;
        else if (pending.shallow.size() + pending.deep.size() < 256)
            (subtree ? pending.deep : pending.shallow).insert(p);
        else
            pending.overflow = true;
    }
    Work take() {
        auto now = GetTickCount64();
        if (!first || (now < last + 1800 && now < first + 12000))
            return {};
        unique_lock guard(gate, try_to_lock);
        if (!guard)
            return {};
        Work work;
        swap(work, pending);
        first = last = 0;
        return work;
    }
    struct Slot {
        fs::path dir;
        HANDLE file = INVALID_HANDLE_VALUE;
        OVERLAPPED ov{};
        alignas(4) BYTE buf[32768];
        bool active = false;
        bool fileChanges = false;
        bool arm() {
            ResetEvent(ov.hEvent);
            return active = !!ReadDirectoryChangesW(
                       file, buf, sizeof(buf), TRUE,
                       FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                       (fileChanges ? FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE : 0), nullptr, &ov, nullptr);
        }
        ~Slot() {
            if (file != INVALID_HANDLE_VALUE) {
                if (active) {
                    CancelIoEx(file, &ov);
                    DWORD n = 0;
                    GetOverlappedResult(file, &ov, &n, TRUE);
                }
                CloseHandle(file);
            }
            if (ov.hEvent)
                CloseHandle(ov.hEvent);
        }
    };
    void start(Keys excluded, vector<fs::path> disks = {}) {
        omit = move(excluded);
        thread = jthread([this, roots = move(disks)](stop_token stop) mutable {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr);
            try {
                if (roots.empty())
                    roots = volumes::roots();
                vector<unique_ptr<Slot>> slots;
                vector<HANDLE> events;
                for (auto &root : roots) {
                    if (stop.stop_requested())
                        return;
                    auto s = make_unique<Slot>();
                    s->dir = root;
                    s->fileChanges = bool(fileEvent);
                    s->file = CreateFileW(root.c_str(), FILE_LIST_DIRECTORY,
                                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                          OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                                          nullptr);
                    s->ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                    if (s->file == INVALID_HANDLE_VALUE || !s->ov.hEvent || !s->arm()) {
                        fallback();
                        continue;
                    }
                    events.push_back(s->ov.hEvent);
                    slots.push_back(move(s));
                }
                HANDLE wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                if (!wake) {
                    fallback();
                    return;
                }
                struct Cleanup {
                    HANDLE h;
                    ~Cleanup() { CloseHandle(h); }
                } cleanup{wake};
                stop_callback signal(stop, [wake] { SetEvent(wake); });
                events.push_back(wake);
                ready = true;
                while (!stop.stop_requested() && !slots.empty()) {
                    DWORD i = WaitForMultipleObjects(DWORD(events.size()), events.data(), FALSE, INFINITE);
                    if (stop.stop_requested())
                        return;
                    if (i >= slots.size()) {
                        fallback();
                        break;
                    }
                    auto &s = *slots[i];
                    DWORD n = 0;
                    bool ok = GetOverlappedResult(s.file, &s.ov, &n, FALSE);
                    s.active = false;
                    if (!ok || !n) {
                        if(fileEvent)fileEvent({},0);
                        else note({}, false);
                    }
                    else
                        for (DWORD pos = 0; pos < n;) {
                            auto e = (FILE_NOTIFY_INFORMATION *)(s.buf + pos);
                            fs::path path = s.dir / wstring(e->FileName, e->FileNameLength / 2);
                            if(fileEvent){
                                fileEvent(path,e->Action);
                                if(!e->NextEntryOffset)break;
                                pos+=e->NextEntryOffset;
                                continue;
                            }
                            auto ext = lower(path.extension().wstring());
                            auto dir = path.parent_path();
                            if ((ext == L".exe" || ext == L".lnk" || ext == L".url") &&
                                allowed(dir, omit, false))
                                note(dir, false, ext != L".exe");
                            else if ((e->Action == FILE_ACTION_RENAMED_NEW_NAME ||
                                      e->Action == FILE_ACTION_ADDED) &&
                                     (ext.empty() ||
                                      volumes::versionFolder(lower(path.filename().wstring()))) &&
                                     allowed(path, omit, false)) {
                                auto attr = GetFileAttributesW(path.c_str());
                                if (!(attr & volumes::skip) && (attr & FILE_ATTRIBUTE_DIRECTORY))
                                    note(path, true);
                            }
                            if (!e->NextEntryOffset)
                                break;
                            pos += e->NextEntryOffset;
                        }
                    if (!ok || !s.arm()) {
                        fallback();
                        slots.erase(slots.begin() + i);
                        events.erase(events.begin() + i);
                    }
                }
            } catch (...) {
                fallback();
            }
        });
    }
};
struct Plan {
    Keys omit;
    Work changes;
    bool full = false, resume = false;
    atomic<bool> *pause = nullptr;
    bool excluded(const fs::path &p) const {
        for (auto &o : omit)
            if (lower(p.wstring()) == lower(o) || under(p, o))
                return true;
        return false;
    }
    fs::path checkpoint() const { return dataDir / L"pending-scan.tsv"; }
    void restore(vector<vector<fs::path>> &stacks) {
        if (!full || !resume)
            return;
        error_code ec;
        if (fs::file_size(checkpoint(), ec) > 2 * 1024 * 1024 || ec)
            return;
        auto rows = lines(checkpoint());
        if (rows.empty() || rows.front() != L"LANQUEUE1")
            return;
        auto tmp = stacks;
        for (auto &v : tmp)
            v.clear();
        for (size_t i = 1; i < rows.size(); ++i) {
            fs::path p(rows[i]);
            if (!allowed(p, omit, true))
                return;
            size_t j = 0;
            while (j < stacks.size() && (stacks[j].empty() || stacks[j][0] != p.root_path()))
                ++j;
            if (j == stacks.size())
                return;
            tmp[j].push_back(p);
        }
        if (rows.size() > 1)
            stacks.swap(tmp);
    }
    void save(const vector<vector<fs::path>> &stacks) {
        wstring s = L"LANQUEUE1\n";
        for (auto &stack : stacks)
            for (auto &p : stack) {
                s += p.wstring() + L"\n";
                if (s.size() > 480000)
                    return;
            }
        atomicWrite(checkpoint(), s);
    }
};
} // namespace change
