// Immutable on-disk postings. Each bucket selects 128-name blocks. Per-row
// character planes remove collisions before the original UTF-8 key is checked.
// No pointers or row numbers from disk are used as posting offsets.
struct Postings {
    static constexpr unsigned buckets = 2048, group = 16384;
    struct Summary {
        uint64_t low, high;
        uint16_t first, last;
        uint8_t kinds[11], extensions[24];
    };
    static_assert(sizeof(Summary) == 56);
    Summary stats(unsigned rows, unsigned block) const {
        Summary a;
        memcpy(&a, bits + words(rows) - 7 * ((rows + 127) / 128 - block), sizeof(a));
        return a;
    }
    static size_t words(unsigned rows) {
        if (rows < 2048)
            return 0;
        return 2ull * buckets * ((rows + group - 1) / group) + 39ull * ((rows + 127) / 128);
    }
    static unsigned bucket(unsigned value) { return (value * 2654435761u) >> 21; }
    template <class Emit> static void grams(string_view key, Emit emit) {
        unsigned k = 0, n = 0;
        for (unsigned char c : key) {
            k = ((k << 8) | c) & 0xffffff;
            ++n;
            if (n >= 2)
                emit(bucket(k & 65535));
            if (n >= 3)
                emit(bucket(k | 0x1000000));
        }
    }
    // Orthogonal to the row's bigram filter. In particular pinyin initials
    // must not touch millions of unrelated ASCII keys on a hash collision.
    static unsigned alphabet(string_view text) {
        unsigned mask = 0;
        for (unsigned char c : text) {
            unsigned slot = c >= 'a' && c <= 'z'   ? c - 'a'
                            : c >= 128             ? 26
                            : c == '.'             ? 27
                            : c == '-'             ? 28
                            : c == '_'             ? 29
                            : c >= '0' && c <= '9' ? 30
                                                   : 31;
            // Two symbols may share a plane. A final literal check rejects collisions.
            // Keep non-ASCII isolated from all Latin entries.
            mask |= 1u << (slot==26 ? 15 : slot%15);
        }
        return mask;
    }
    vector<uint64_t> owned;
    const uint64_t *bits = nullptr;
    void build(const Row *records, const char *chars, unsigned rows) {
        owned.assign(words(rows), 0);
        bits = owned.empty() ? nullptr : owned.data();
        if (!bits)
            return;
        auto plane = owned.data() + 2 * buckets * ((rows + group - 1) / group);
        auto summary = plane + 32 * ((rows + 127) / 128);
        Summary a{};
        for (unsigned i = 0; i < rows; ++i) {
            auto &r = records[i];
            if (!(i & 127)) {
                a = {};
                a.low = UINT64_MAX;
                a.first = USHRT_MAX;
            }
            a.low = min(a.low, r.size);
            a.high = max(a.high, r.size);
            a.first = min(a.first, r.day);
            a.last = max(a.last, r.day);
            ++a.kinds[r.type];
            if (r.type != Folder && r.extId < size(a.extensions))
                ++a.extensions[r.extId];
            if ((i & 127) == 127 || i + 1 == rows)
                memcpy(summary + 7 * (i / 128), &a, sizeof(a));
            auto p = owned.data() + 2 * buckets * (i / group) + ((i >> 13) & 1);
            auto bit = 1ull << ((i >> 7) & 63);
            grams(r.text(chars), [&](unsigned b) { p[2 * b] |= bit; });
            auto block = plane + 32 * (i / 128) + ((i >> 6) & 1);
            for (auto mask = alphabet(r.text(chars)); mask; mask &= mask - 1)
                block[2 * std::countr_zero(mask)] |= 1ull << (i & 63);
        }
    }
    struct Plan {
        unsigned n = 0, count = 0, ids[32]{}, planes[32]{};
        explicit Plan(const Query &q) {
            if (!q.simple() || !q.mask || !q.drive.empty() || !q.scope.empty())
                return;
            auto &s = q.words[0];
            grams(s, [&](unsigned b) {
                if (n < 32)
                    ids[n++] = 2 * b;
            });
            for (auto mask = alphabet(s); mask; mask &= mask - 1)
                planes[count++] = 2 * std::countr_zero(mask);
        }
    };
    static __m128i intersect(const uint64_t *p, const unsigned *ids, unsigned n) {
        auto a = _mm_loadu_si128((const __m128i *)(p + ids[0]));
        for (unsigned j = 1; j < n; ++j)
            a = _mm_and_si128(a, _mm_loadu_si128((const __m128i *)(p + ids[j])));
        return a;
    }
    template <class Visit, class Cancel>
    bool candidates(const Plan &plan, unsigned rows, Visit visit, Cancel cancel) const {
        const unsigned groups = (rows + group - 1) / group;
        const auto planes = bits + 2 * buckets * groups;
        for (unsigned g = 0; g < groups; ++g) {
            uint64_t blocks[2];
            _mm_storeu_si128((__m128i *)blocks, intersect(bits + 2 * buckets * g, plan.ids, plan.n));
            for (unsigned h = 0; h < 2; ++h)
                for (auto b = blocks[h]; b; b &= b - 1) {
                    auto block = g * 128 + h * 64 + std::countr_zero(b);
                    if (block * 128 >= rows)
                        break;
                    if (cancel())
                        return false;
                    uint64_t hits[2];
                    _mm_storeu_si128((__m128i *)hits,
                                     intersect(planes + 32 * block, plan.planes, plan.count));
                    for (unsigned k = 0; k < 2; ++k)
                        for (auto set = hits[k]; set; set &= set - 1) {
                            unsigned row = block * 128 + k * 64 + std::countr_zero(set);
                            if (row < rows)
                                visit(row);
                        }
                }
        }
        return true;
    }
};
