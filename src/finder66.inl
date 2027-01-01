// The worker owns this bounded cache. Never narrow a truncated answer or a changed snapshot.
struct QueryCache {
    struct Entry {
        wstring raw;
        int tab;
        size_t limit;
        Answer answer;
        size_t cost;
    };
    vector<Entry> items;
    weak_ptr<Store> source;
    uint64_t version = 0;
    size_t cost = 0;
    int day = 0;
    unsigned repeated = 0, narrowed = 0;
    template <class Cancel>
    Answer run(const shared_ptr<Store> &db, const Query &q, const wstring &raw, size_t limit, Cancel cancel) {
        auto rev = db->revision.load();
        auto today = int(library::today());
        if (source.lock() != db || version != rev || today != day) {
            items.clear();
            cost = 0;
            source = db;
            version = rev;
            day = today;
        }
        if (!q.valid || q.expensive() || q.recent || limit > 512)
            return lookupPages(db->copy(), q, limit, db->mode, cancel);
        const Entry *parent = nullptr;
        for (auto &e : items) {
            if (e.tab != q.group)
                continue;
            if (e.raw == raw && e.limit == limit) {
                ++repeated;
                auto hit = e.answer;
                rotate(items.begin(), items.begin() + (&e - items.data()),
                       items.begin() + (&e - items.data()) + 1);
                return hit;
            }
            if (!q.simple() || e.answer.hits.size() != e.answer.total || !raw.starts_with(e.raw) ||
                e.raw.empty())
                continue;
            Query prior(e.raw, e.tab);
            if (prior.simple() && q.words.front().starts_with(prior.words.front()) &&
                (!parent || e.raw.size() > parent->raw.size()))
                parent = &e;
        }
        Answer result;
        if (parent) {
            ++narrowed;
            auto subset = make_shared<Page>();
            for (auto &hit : parent->answer.hits) {
                if (cancel())
                    return {};
                auto path = fs::path(hit.path);
                subset->begin(path.parent_path().wstring());
                subset->add(path.filename().wstring(), hit.type, hit.size, hit.day);
            }
            subset->seal();
            result = lookupPages(Pages{{subset, {}}}, q, limit, 0, cancel);
        } else
            result = lookupPages(db->copy(), q, limit, db->mode, cancel);
        if (cancel() || rev != db->revision)
            return result;
        size_t bytes = sizeof(Entry) + raw.size() * 2;
        for (auto &h : result.hits)
            bytes += sizeof(Hit) + h.path.size() * 2;
        if (bytes <= 384 * 1024) {
            while (!items.empty() && (items.size() >= 12 || cost + bytes > 1024 * 1024)) {
                cost -= items.back().cost;
                items.pop_back();
            }
            cost += bytes;
            items.insert(items.begin(), Entry{raw, q.group, limit, result, bytes});
        }
        return result;
    }
};
template <class Cancel>
Answer recentProjects(const Store &db, const Keys &recent, const Query &q, size_t limit, Cancel cancel) {
    auto p = make_shared<Page>();
    set<wstring> seen;
    for (auto &path : recent) {
        if (cancel())
            return {};
        if (!seen.insert(lower(path)).second || !db.scope.visible(path))
            continue;
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a))
            continue;
        auto f = fs::path(path);
        p->begin(f.parent_path().wstring());
        p->add(f.filename().wstring(),
               (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? Folder : category(lower(path)),
               uint64_t(a.nFileSizeHigh) << 32 | a.nFileSizeLow, int(library::localDay(a.ftLastWriteTime)));
    }
    p->seal();
    auto answer = lookupPages(Pages{{p, {}}}, q, limit, 0, cancel);
    stable_sort(answer.hits.begin(), answer.hits.end(), [&](auto &a, auto &b) {
        return find(recent.begin(), recent.end(), a.path) < find(recent.begin(), recent.end(), b.path);
    });
    return answer;
}
// Group matching lengths first. Read potential twins only for an explicit duplicate search.
template <class Cancel> Answer identicalPictures(Store &db, const Query &q, size_t limit, Cancel cancel) {
    Answer out;
    auto pages = db.copy();
    unordered_map<uint64_t, unsigned> sizes;
    auto visit = [&](auto fn) {
        for (auto &s : pages) {
            auto &p = *s.page;
            for (unsigned i = 0; i < p.ndirs; i++) {
                if (cancel())
                    return;
                if (s.hidden && s.hidden->contains(i))
                    continue;
                auto &dir = p.dirs[i];
                for (unsigned j = dir.start; j < dir.start + dir.count; j++) {
                    auto &v = p.records[j];
                    if (v.type != Picture || !v.size || v.size < q.low || v.size > q.high ||
                        v.day + 134774 < q.from || v.day + 134774 > q.until)
                        continue;
                    if (!q.drive.empty() && tolower((unsigned char)p.parent(i).front()) != q.drive[0])
                        continue;
                    auto name = v.text(p.chars);
                    if (!q.ext.empty() && !name.substr(0, name.find('\t')).ends_with(q.ext))
                        continue;
                    if (any_of(q.words.begin(), q.words.end(),
                               [&](auto &word) { return name.find(word) == string_view::npos; }))
                        continue;
                    if ((j & 255) == 0 && cancel())
                        return;
                    fn(v, Candidate{0, &p, i, &v, j});
                }
            }
        }
    };
    visit([&](const Row &v, Candidate) { ++sizes[v.size]; });
    if (cancel())
        return {};
    map<array<unsigned char, 32>, vector<Candidate>> groups;
    vector<BYTE> buf(131072);
    visit([&](const Row &v, Candidate c) {
        if (sizes[v.size] < 2 || cancel())
            return;
        auto path = c.path();
        if (!db.scope.visible(path) || (!q.scope.empty() && !library::under(path, q.scope)))
            return;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return;
        BCRYPT_HASH_HANDLE hash = nullptr;
        bool ok = BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
        DWORD n = 0;
        uint64_t bytes = 0;
        while (ok && !cancel()) {
            ok = !!ReadFile(file, buf.data(), DWORD(buf.size()), &n, nullptr);
            if (!ok || !n)
                break;
            bytes += n;
            ok = BCryptHashData(hash, buf.data(), n, 0) >= 0;
        }
        CloseHandle(file);
        array<BYTE, 32> digest{};
        ok = ok && !cancel() && bytes == v.size && BCryptFinishHash(hash, digest.data(), 32, 0) >= 0;
        if (hash)
            BCryptDestroyHash(hash);
        if (ok)
            groups[digest].push_back(c);
    });
    if (cancel())
        return {};
    for (auto &[key, bucket] : groups)
        if (bucket.size() > 1) {
            out.total += bucket.size();
            for (auto &c : bucket)
                if (out.hits.size() < limit)
                    out.hits.push_back({c.path(), Picture, c.row->size, c.row->day + 134774, 0});
        }
    return out;
}
