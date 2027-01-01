// Only the builder mutates a local snapshot. In-flight queries keep the old slices alive.
// Adjacent dirty directories are packed in their original order to preserve ranking ties.
static size_t heapBytes(const Pages &segments) {
    size_t n = 0;
    for (auto &s : segments)
        if (!s.page->mapped)
            n += s.page->rows.capacity() * sizeof(Row) + s.page->groups.capacity() * sizeof(Group) +
                 s.page->pool.capacity() + s.page->index.owned.capacity() * 8;
    return n;
}
static void appendDir(Page &out, const Page &src, unsigned index) {
    auto g = src.dirs[index];
    auto path = src.parent(index);
    auto start = g.start;
    g.start = unsigned(out.rows.size());
    g.offset = unsigned(out.pool.size());
    out.groups.push_back(g);
    out.pool.append(path);
    for (unsigned j = 0; j < g.count; j++) {
        Row r = src.records[start + j];
        auto offset = r.offset;
        r.offset = unsigned(out.pool.size());
        out.pool.append(src.chars + offset, r.prefix() + r.length());
        out.rows.push_back(r);
    }
}
// A large burst must not become permanent private heap. This scratch file is never
// used at restart, and Windows removes it when the last reader closes the mapping.
bool spill(Pages &out, stop_token token) const {
    if (scope.cache.empty())
        return false;
    static atomic<unsigned> serial = 0;
    auto name = scope.cache.wstring() + L"." + to_wstring(GetCurrentProcessId()) + L"." +
                to_wstring(++serial) + L".delta";
    auto file = make_shared<Mapping>();
    file->file = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file->file == INVALID_HANDLE_VALUE)
        return false;
    auto write = [&](const void *data, size_t bytes) {
        if (!bytes)
            return true;
        DWORD done = 0;
        if (bytes > MAXDWORD || !WriteFile(file->file, data, DWORD(bytes), &done, nullptr) || done != bytes)
            return false;
        file->size += bytes;
        return true;
    };
    for (auto &s : out)
        if (!s.page->mapped) {
            if (token.stop_requested())
                return false;
            auto &p = *s.page;
            Header h;
            h.rows = p.nrows;
            h.groups = p.ndirs;
            h.pool = unsigned(p.pool.size());
            uint64_t pad = 0;
            if (!write(&h, sizeof(h)) || !write(p.records, sizeof(Row) * h.rows) ||
                !write(p.dirs, sizeof(Group) * h.groups) || !write(p.chars, h.pool) ||
                !write(&pad, (8 - h.pool % 8) % 8) || !write(p.index.bits, Postings::words(h.rows) * 8))
                return false;
        }
    file->map = CreateFileMappingW(file->file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!file->map)
        return false;
    file->data = (const char *)MapViewOfFile(file->map, FILE_MAP_READ, 0, 0, 0);
    if (!file->data)
        return false;
    size_t pos = 0;
    Pages mapped = out;
    for (auto &s : mapped)
        if (!s.page->mapped) {
            auto p = make_shared<Page>();
            if (token.stop_requested() || !p->read(file, pos))
                return false;
            s.page = move(p);
        }
    if (pos != file->size)
        return false;
    out.swap(mapped);
    return true;
}
void compact(Pages &segments, stop_token token) {
    size_t loose = 0, stale = 0;
    for (auto &s : segments)
        if (!s.page->mapped) {
            ++loose;
            if (s.hidden)
                stale += s.hidden->size();
        }
    size_t limit = (mode == 0 ? 2ULL : mode == 2 ? 12ULL : 5ULL) * 1024 * 1024;
    bool excess = heapBytes(segments) > limit;
    if (!excess && loose < 64 && stale < 128)
        return;
    Pages out;
    auto dst = make_shared<Page>();
    auto finish = [&] {
        if (dst->groups.empty())
            return;
        dst->rows.shrink_to_fit();
        dst->groups.shrink_to_fit();
        dst->pool.shrink_to_fit();
        dst->seal();
        out.push_back({move(dst), {}});
        dst = make_shared<Page>();
    };
    for (auto &s : segments) {
        if (token.stop_requested())
            return;
        if (s.page->mapped) {
            finish();
            out.push_back(s);
            continue;
        }
        for (unsigned i = 0; i < s.page->ndirs; i++) {
            if (s.hidden && s.hidden->contains(i))
                continue;
            appendDir(*dst, *s.page, i);
            if (dst->rows.size() >= 16384 || dst->groups.size() >= 4096)
                finish();
        }
    }
    finish();
    if (excess && heapBytes(out) > limit)
        spill(out, token);
    if (!token.stop_requested())
        segments.swap(out);
}
