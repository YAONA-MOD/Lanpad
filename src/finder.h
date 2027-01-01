#pragma once
#include <winioctl.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#include <unordered_map>
#include <unordered_set>
#include <queue>
#include <bit>
#include <emmintrin.h>
#include <shared_mutex>
#include <propvarutil.h>
#pragma comment(lib, "propsys.lib")

namespace finder {
enum Type : unsigned char {
    Ordinary = 2,
    Folder = 3,
    Picture = 5,
    Video = 6,
    Audio = 7,
    Document = 8,
    Design = 9,
    Project = 10
};
Type category(wstring_view name) {
    auto dot = name.rfind(L'.');
    if (dot == wstring::npos)
        return Ordinary;
    auto ext = name.substr(dot + 1);
    static const unordered_map<wstring_view, Type> types = {
        {L"jpeg", Picture},  {L"jpg", Picture},    {L"bmp", Picture},   {L"png", Picture},
        {L"webp", Picture},  {L"tif", Picture},    {L"tiff", Picture},  {L"gif", Picture},
        {L"heic", Picture},  {L"avif", Picture},   {L"svg", Picture},   {L"mp4", Video},
        {L"webm", Video},    {L"avi", Video},      {L"m4v", Video},     {L"mkv", Video},
        {L"mov", Video},     {L"wmv", Video},      {L"mp3", Audio},     {L"aac", Audio},
        {L"ogg", Audio},     {L"wav", Audio},      {L"flac", Audio},    {L"m4a", Audio},
        {L"wma", Audio},     {L"pdf", Document},   {L"txt", Document},  {L"md", Document},
        {L"log", Document},  {L"csv", Document},   {L"docx", Document}, {L"pptx", Document},
        {L"xlsx", Document}, {L"psd", Design},     {L"ai", Design},     {L"fig", Design},
        {L"sketch", Design}, {L"indd", Design},    {L"blend", Project}, {L"c4d", Project},
        {L"aep", Project},   {L"prproj", Project}, {L"drp", Project},   {L"fbx", Project},
        {L"dng", Picture},   {L"nef", Picture},    {L"arw", Picture},   {L"cr2", Picture},
        {L"cr3", Picture},   {L"raf", Picture},    {L"raw", Picture},   {L"psb", Design},
        {L"glb", Project},   {L"sln", Project}};
    auto it = types.find(ext);
    return it == types.end() ? Ordinary : it->second;
}
bool media(Type type) { return type == Picture || type == Video || type == Audio; }
wstring label(Type k) {
    static constexpr const wchar_t *tags[] = {L"",     L"",     L"本地文件", L"文件夹",   L"",    L"图片",
                                              L"视频", L"音频", L"文档",     L"设计文件", L"工程"};
    return tags[k];
}
wstring bytes(uint64_t n) {
    wchar_t b[48];
    if (n >= 1073741824)
        swprintf_s(b, L"%.2f GB", n / 1073741824.);
    else if (n >= 1048576)
        swprintf_s(b, L"%.1f MB", n / 1048576.);
    else if (n >= 1024)
        swprintf_s(b, L"%.1f KB", n / 1024.);
    else
        swprintf_s(b, L"%llu B", n);
    return b;
}
struct Hit {
    wstring path;
    Type type = Ordinary;
    uint64_t size = 0;
    int day = 0, rank = 0;
};
struct Answer {
    vector<Hit> hits;
    uint64_t ticket = 0, total = 0;
    double ms = 0;
    bool external = false;
};
unsigned signature(string_view s) {
    unsigned mask = 0;
    for (size_t i = 1; i < s.size(); ++i) {
        unsigned k = (unsigned char)s[i - 1] * 256u + (unsigned char)s[i];
        mask |= 1u << ((k * 2654435761u) >> 27);
    }
    return mask;
}
uint8_t extCode(string_view ext) {
    static const unordered_map<string_view, uint8_t> ids = {
        {".jpg", 1},  {".png", 2},   {".mp4", 3},   {".pdf", 4},         {".psd", 5},     {".mov", 6},
        {".txt", 7},  {".blend", 8}, {".docx", 9},  {".exe", 10},        {".svg", 11},    {".mp3", 12},
        {".zip", 13}, {".webp", 14}, {".ai", 15},   {".aep", 16},        {".prproj", 17}, {".jpeg", 18},
        {".msi", 19}, {".msix", 20}, {".appx", 21}, {".msixbundle", 22}, {".c4d", 23}};
    auto it = ids.find(ext);
    return it == ids.end() ? 0 : it->second;
}
struct Query {
    uint8_t extId = 0, preferred = 0;
    bool archiveOnly=false, wechatOnly=false;
    bool installers = false, duplicates = false, recent = false;
    int shotYear = 0, aspect = 0;
    bool expensive() const { return duplicates || shotYear || aspect || emptyOnly || ultraHD; }
    bool simple() const { return !explicitFiles && words.size() == 1 && group == 0 && !preferred && valid; }
    bool valid = true, explicitFiles = false, emptyOnly = false, ultraHD = false;
    Type type = Ordinary;
    int group = 0, from = 0, until = INT_MAX;
    unsigned mask = 0;
    uint64_t low = 0, high = UINT64_MAX;
    vector<string> words;
    string ext;
    wstring drive, scope;
    Query(wstring text, int tab) : group(tab) {
        text = lower(text);
        if (tab == 1 || tab == 4 || text.empty() || text.front() == L'#' || text.front() == L'>' ||
            text.starts_with(L"@正文") || text == L"@最近" || text == L"@收藏" || text == L"@固定") {
            valid = false;
            return;
        }
        if (text.front() == L'@') {
            explicitFiles = true;
            text.erase(0, 1);
        }
        auto strip = [&](wstring_view part) {
            if (!text.starts_with(part))
                return false;
            text.erase(0, part.size());
            if (text.starts_with(L'的'))
                text.erase(0, 1);
            explicitFiles = true;
            return true;
        };
        int today = int(library::today());
        SYSTEMTIME now{};
        GetLocalTime(&now);
        if (strip(L"去年拍摄的") || strip(L"去年拍的")) {
            shotYear = now.wYear - 1;
            type = Picture;
        } else if (strip(L"今年拍摄的") || strip(L"今年拍的")) {
            shotYear = now.wYear;
            type = Picture;
        } else if (strip(L"最近打开的") || strip(L"最近用的"))
            recent = true;
        else if (strip(L"重复的图片") || strip(L"重复照片") || strip(L"重复图片")) {
            type = Picture;
            duplicates = true;
        } else if (strip(L"今天"))
            from = until = today;
        else if (strip(L"昨天"))
            from = until = today - 1;
        else if (strip(L"前天"))
            from = until = today - 2;
        else if (strip(L"最近的") || strip(L"最近7天") || strip(L"最近七天")) {
            from = today - 6;
            until = today;
        } else if (strip(L"本周") || strip(L"这周")) {
            from=today-(now.wDayOfWeek+6)%7;
            until=today;
        } else if (strip(L"上周")) {
            from = today - (now.wDayOfWeek + 6) % 7 - 7;
            until = from + 6;
        } else if (strip(L"上个月")) {
            SYSTEMTIME start{};
            start.wYear = now.wYear;
            start.wMonth = now.wMonth;
            start.wDay = 1;
            auto day = [](SYSTEMTIME d) {
                FILETIME f{};
                SystemTimeToFileTime(&d, &f);
                ULARGE_INTEGER x{};
                x.LowPart = f.dwLowDateTime;
                x.HighPart = f.dwHighDateTime;
                return int(x.QuadPart / 864000000000ULL);
            };
            until = day(start) - 1;
            if (!--start.wMonth) {
                start.wMonth = 12;
                --start.wYear;
            }
            from = day(start);
            strip(L"做的");
        }
        if (explicitFiles) { strip(L"修改的"); strip(L"编辑的"); strip(L"保存的"); }
        if (strip(L"微信收到的") || strip(L"微信里的")) wechatOnly=true;
        if (strip(L"下载的")) {
            PWSTR raw = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DONT_VERIFY, nullptr, &raw)))
                scope = lower(raw);
            else
                valid = false;
            CoTaskMemFree(raw);
        }
        while (!text.empty() && iswspace(text.front()))
            text.erase(0, 1);
        if (text.starts_with(L"大于") || text.starts_with(L"小于") || text.starts_with(L"超过") ||
            text.starts_with(L"至少")) {
            auto sep = text.find(L'的');
            if (sep != text.npos)
                text = L"size:" +
                       wstring(text.starts_with(L"小于")   ? L"<"
                               : text.starts_with(L"至少") ? L">="
                                                           : L">") +
                       text.substr(2, sep - 2) + L" " + text.substr(sep + 1);
        }
        if (strip(L"横屏")) {
            aspect = 1;
            type = Video;
        } else if (strip(L"竖屏")) {
            aspect = -1;
            type = Video;
        }
        if (strip(L"4k")) {
            type = Video;
            ultraHD = true;
        }
        auto namedType = [&](wstring_view word) {
            for (auto [alias, k] :
                 {pair{L"图片", Picture}, pair{L"照片", Picture}, pair{L"视频", Video}, pair{L"音频", Audio},
                  pair{L"音乐", Audio}, pair{L"文档", Document}, pair{L"文件夹", Folder},
                  pair{L"设计文件", Design}, pair{L"动画工程", Project}, pair{L"工程", Project}}) {
                if (word == alias) {
                    type = k;
                    explicitFiles = true;
                    return true;
                }
            }
            return false;
        };
        if (text.ends_with(L" 工程") || text == L"blender 工程" || text == L"blender工程") {
            if (text.starts_with(L"blender"))
                text = L"ext:blend";
        }
        wistringstream in(text);
        for (wstring part; in >> quoted(part);) {
            if(part==L"压缩包" || part==L"压缩文件"){ archiveOnly=explicitFiles=true; continue; }
            if (part == L"安装包") {
                installers = explicitFiles = true;
                continue;
            }
            if (part == L"4k") {
                type = Video;
                ultraHD = explicitFiles = true;
                continue;
            }
            if (part == L"横屏" || part == L"竖屏") {
                type = Video;
                aspect = part == L"横屏" ? 1 : -1;
                explicitFiles = true;
                continue;
            }
            if (namedType(part))
                continue;
            if (part == L"空文件夹") {
                type = Folder;
                emptyOnly = explicitFiles = true;
                continue;
            }
            if (part.size() >= 2 && part[1] == ':' && part[0] >= L'a' && part[0] <= L'z') {
                drive = part.substr(0, 2);
                explicitFiles = true;
                if (part.size() > 2) {
                    scope = part;
                    replace(scope.begin(), scope.end(), L'/', L'\\');
                }
                continue;
            }
            if (part.starts_with(L"ext:") || part.starts_with(L"*.")) {
                auto s = part.substr(part[0] == '*' ? 2 : 4);
                if (s.starts_with(L'.'))
                    s.erase(0, 1);
                if (s.empty())
                    valid = false;
                ext = "." + utf8(s);
                explicitFiles = true;
                continue;
            }
            if (part.starts_with(L"size:")) {
                explicitFiles = true;
                auto s = part.substr(5);
                bool less = s.starts_with(L'<'), greater = s.starts_with(L'>');
                if (less || greater)
                    s.erase(0, 1);
                bool equal = s.starts_with(L'=');
                if (equal)
                    s.erase(0, 1);
                wchar_t *end = nullptr;
                double n = wcstod(s.c_str(), &end);
                auto unit = wstring(end);
                if (unit == L"gb" || unit == L"g" || unit == L"gib")
                    n *= 1073741824.;
                else if (unit == L"mb" || unit == L"m" || unit == L"mib")
                    n *= 1048576.;
                else if (unit == L"kb" || unit == L"k" || unit == L"kib")
                    n *= 1024.;
                else if (!unit.empty() && unit != L"b")
                    valid = false;
                if (end == s.c_str() || !(n >= 0 && n < 9e18)) {
                    valid = false;
                    continue;
                }
                if (less) {
                    if (!equal && n < 1)
                        valid = false;
                    else
                        high = uint64_t(n) - !equal;
                } else if (greater)
                    low = uint64_t(n) + !equal;
                else
                    low = high = uint64_t(n);
                continue;
            }
            if (explicitFiles && text == part &&
                (category(L"." + part) == Project || category(L"." + part) == Design)) {
                ext = "." + utf8(part);
                continue;
            }
            auto value = utf8(part);
            if (!value.empty() && value != "*") {
                mask |= signature(value);
                words.push_back(move(value));
            }
        }
        extId = extCode(ext);
        if (!explicitFiles && tab == 0) {
            preferred = text == L"ps"   ? 5
                        : text == L"bl" ? 8
                        : text == L"ae" ? 16
                        : text == L"pr" ? 17
                        : text == L"ai" ? 15
                                        : 0;
        }
        if (tab >= 5 && type != Ordinary && tab != type && expensive())
            valid = false;
        if (tab >= 5)
            type = Type(tab);
        if (!explicitFiles && words.empty())
            valid = false;
        if (!scope.empty() && scope.ends_with(L'\\'))
            scope.pop_back();
    }
    bool accepts(Type k) const {
        return (type == Ordinary || type == k) && (group != 2 || k != Folder) &&
               (group != 3 || k == Folder) && (k != Folder || (ext.empty() && !low && high == UINT64_MAX));
    }
};
// Variable strings and pinyin are stored once in a page. Queries scan a contiguous
// descriptor array and materialize only the highest-ranked paths.
struct Row {
    uint64_t size;
    uint32_t offset, signature;
    uint16_t nameLen, keyLen, day;
    unsigned char type, extId;
    bool compact() const { return !!(keyLen & 0x8000); }
    unsigned prefix() const { return compact() ? (nameLen + 7) / 8 : nameLen; }
    unsigned length() const { return keyLen & 0x7fff; }
    string_view text(const char *pool) const { return {pool + offset + prefix(), length()}; }
    string original(const char *pool) const {
        if (!compact())
            return string(pool + offset, nameLen);
        string name(text(pool));
        for (unsigned j = 0; j < name.size(); j++)
            if ((unsigned char)pool[offset + j / 8] & (1u << (j % 8)))
                name[j] -= 32;
        return name;
    }
};
static_assert(sizeof(Row) == 24);
struct Group {
    unsigned start, count, offset, len;
    uint64_t pathHash;
};
struct Header {
    uint32_t magic = 0x39464e46, groups = 0, rows = 0, pool = 0;
};
struct Mapping {
    HANDLE file = INVALID_HANDLE_VALUE, map = nullptr;
    const char *data = nullptr;
    size_t size = 0;
    wstring retired;
    ~Mapping() {
        if (data)
            UnmapViewOfFile(data);
        if (map)
            CloseHandle(map);
        if (file != INVALID_HANDLE_VALUE)
            CloseHandle(file);
        if (!retired.empty())
            DeleteFileW(retired.c_str());
    }
    bool open(const fs::path &p, size_t offset = 0, bool growing = false) {
        file = CreateFileW(p.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_DELETE | (growing ? FILE_SHARE_WRITE : 0), nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        LARGE_INTEGER bytes{};
        if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &bytes) || bytes.QuadPart <= 0 ||
            bytes.QuadPart > 8LL * 1024 * 1024 * 1024)
            return false;
        if (offset >= size_t(bytes.QuadPart))
            return false;
        size = size_t(bytes.QuadPart) - offset;
        map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        return map && (data = (const char *)MapViewOfFile(map, FILE_MAP_READ, DWORD(offset >> 32),
                                                          DWORD(offset), size));
    }
};
#include "postings77.inl"
struct Page {
    Postings index;
    vector<Row> rows;
    vector<Group> groups;
    string pool;
    shared_ptr<Mapping> mapped;
    const Row *records = nullptr;
    const Group *dirs = nullptr;
    const char *chars = nullptr;
    unsigned nrows = 0, ndirs = 0;
    // Reject unrelated pages without paging in their mapped directory tables.
    vector<uint64_t> dirBits;
    void summarize() {
        unsigned n = 1;
        while (n < ndirs / 4 && n < 2048)
            n *= 2;
        dirBits.assign(n, 0);
        for (unsigned i = 0; i < ndirs; i++) {
            auto h = dirs[i].pathHash;
            dirBits[h & (n - 1)] |= (1ULL << (h >> 58)) | (1ULL << ((h >> 32) & 63));
        }
    }
    bool mightContain(const unordered_set<uint64_t> &keys) const {
        if (keys.size() > 32 || dirBits.empty())
            return true;
        for (auto h : keys) {
            auto bits = (1ULL << (h >> 58)) | (1ULL << ((h >> 32) & 63));
            if ((dirBits[h & (dirBits.size() - 1)] & bits) == bits)
                return true;
        }
        return false;
    }
    void begin(const wstring &dir) {
        auto path = utf8(dir);
        groups.push_back({unsigned(rows.size()), 0, unsigned(pool.size()), unsigned(path.size()),
                          hash<wstring>{}(lower(dir))});
        pool += path;
    }
    void add(const wstring &name, Type k, uint64_t size, int date) {
        string raw = utf8(name), key = utf8(lower(name));
        auto dot = key.rfind('.');
        uint8_t ext = dot == string::npos ? 0 : extCode(string_view(key).substr(dot));
        if (any_of(name.begin(), name.end(), [](auto c) { return c >= 0x3400 && c < 0xa000; })) {
            lookup::Term term(name);
            key += '\t' + utf8(term.full) + '\t' + utf8(term.shortName);
        }
        bool ascii = raw.size() == key.size() &&
                     all_of(raw.begin(), raw.end(), [](unsigned char c) { return c < 128; });
        rows.push_back({size, unsigned(pool.size()), finder::signature(key), uint16_t(raw.size()),
                        uint16_t(key.size() | (ascii ? 0x8000 : 0)), uint16_t(clamp(date - 134774, 0, 65535)),
                        uint8_t(k), ext});
        groups.back().count++;
        if (ascii) {
            auto start = pool.size();
            pool.resize(start + (raw.size() + 7) / 8, 0);
            for (unsigned j = 0; j < raw.size(); ++j)
                if (raw[j] != key[j])
                    pool[start + j / 8] |= char(1u << (j % 8));
        } else
            pool += raw;
        pool += key;
    }
    void seal() {
        nrows = unsigned(rows.size());
        ndirs = unsigned(groups.size());
        records = rows.data();
        dirs = groups.data();
        chars = pool.data();
        index.build(records, chars, nrows);
        summarize();
    }
    string_view parent(unsigned i) const { return {chars + dirs[i].offset, dirs[i].len}; }
    void write(ostream &out) const {
        Header h;
        h.rows = nrows;
        h.groups = ndirs;
        h.pool = unsigned(pool.size());
        out.write((char *)&h, sizeof(h));
        out.write((char *)records, nrows * sizeof(Row));
        out.write((char *)dirs, ndirs * sizeof(Group));
        out.write(chars, h.pool);
        static const char zeros[8]{};
        out.write(zeros, (8 - h.pool % 8) % 8);
        if (index.bits)
            out.write((const char *)index.bits, Postings::words(nrows) * 8);
    }
    bool read(shared_ptr<Mapping> file, size_t &pos) {
        if (pos + sizeof(Header) > file->size)
            return false;
        Header h{};
        memcpy(&h, file->data + pos, sizeof(h));
        pos += sizeof(h);
        if (h.magic != 0x39464e46 || h.groups > 1000000 || h.rows > 4000000 || h.pool > 512 * 1024 * 1024)
            return false;
        size_t end = pos + h.rows * sizeof(Row) + h.groups * sizeof(Group) + ((h.pool + 7) & ~7u);
        auto length = Postings::words(h.rows) * 8;
        if (end + length > file->size)
            return false;
        mapped = file;
        nrows = h.rows;
        ndirs = h.groups;
        records = (const Row *)(file->data + pos);
        dirs = (const Group *)(records + nrows);
        chars = (const char *)(dirs + ndirs);
        index.bits = length ? (const uint64_t *)(file->data + end) : nullptr;
        pos = end + length;
        unsigned next = 0;
        for (unsigned j = 0; j < ndirs; j++) {
            auto &g = dirs[j];
            if (g.start != next || uint64_t(g.start) + g.count > nrows ||
                uint64_t(g.offset) + g.len > h.pool || g.len > 65535)
                return false;
            next += g.count;
        }
        for (unsigned j = 0; j < nrows; j++) {
            auto &v = records[j];
            if (v.type == 4 || v.type < Ordinary || v.type > Project ||
                uint64_t(v.offset) + v.prefix() + v.length() > h.pool || !v.nameLen || !v.length() ||
                (v.compact() && v.nameLen != v.length()))
                return false;
        }
        if (next != nrows)
            return false;
        summarize();
        return true;
    }
};
struct Slice {
    shared_ptr<Page> page;
    shared_ptr<unordered_set<unsigned>> hidden;
};
using Pages = vector<Slice>;
struct Candidate {
    int rank;
    const Page *page;
    unsigned dir;
    const Row *row;
    uint64_t order;
    bool operator<(const Candidate &b) const { return rank == b.rank ? order < b.order : rank > b.rank; }
    wstring path() const {
        auto dirName = wide(string(page->parent(dir)));
        auto name = wide(row->original(page->chars));
        if (name.find_first_of(L"\\/:") != wstring::npos || name == L"." || name == L"..")
            return {};
        return dirName + (dirName.ends_with(L'\\') ? L"" : L"\\") + name;
    }
};
struct Best {
    // Keep a bounded worst-first heap. Replace its root with one sift instead
    // of pop + push for every better match. Equal scores retain catalog order.
    struct Heap : vector<Candidate> {
        const Candidate &top() const { return front(); }
        void pop() { pop_heap(begin(),end()); pop_back(); }
        void push(Candidate c) { push_back(c); push_heap(begin(),end()); }
        void replaceTop(Candidate c) {
            size_t at=0;
            while(at*2+1<size()){
                size_t child=at*2+1;
                if(child+1<size() && (*this)[child]<(*this)[child+1])++child;
                if(!(c<(*this)[child]))break;
                (*this)[at]=(*this)[child];
                at=child;
            }
            (*this)[at]=c;
        }
    } heap;
    size_t total = 0;
    void push(Candidate c, size_t limit) {
        total++;
        if (heap.size() == limit) {
            if (!(c < heap.top()))
                return;
            heap.replaceTop(c);
        } else heap.push(c);
    }
};
bool checkSpecial(const Query &q, const wstring &path) {
    if (q.emptyOnly) {
        error_code ec;
        return fs::is_empty(path, ec) && !ec;
    }
    if (!q.ultraHD && !q.aspect && !q.shotYear)
        return true;
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    if (FAILED(
            SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_BESTEFFORT, IID_PPV_ARGS(&store))))
        return false;
    if (q.shotYear) {
        PROPVARIANT pv{};
        store->GetValue(PKEY_Photo_DateTaken, &pv);
        FILETIME local{};
        SYSTEMTIME date{};
        bool ok = pv.vt == VT_FILETIME && FileTimeToLocalFileTime(&pv.filetime, &local) &&
                  FileTimeToSystemTime(&local, &date) && date.wYear == q.shotYear;
        PropVariantClear(&pv);
        return ok;
    }
    PROPVARIANT width{}, height{};
    store->GetValue(PKEY_Video_FrameWidth, &width);
    store->GetValue(PKEY_Video_FrameHeight, &height);
    auto x = PropVariantToUInt32WithDefault(width, 0), y = PropVariantToUInt32WithDefault(height, 0);
    PropVariantClear(&width);
    PropVariantClear(&height);
    return x && y && (!q.aspect || (q.aspect > 0 ? x > y : x < y)) &&
           (!q.ultraHD || (max(x, y) >= 3840 && min(x, y) >= 2160));
}
template <class Cancel>
Best scan(const Pages &pages, const Query &q, size_t limit, unsigned first, unsigned step, Cancel cancel) {
    Best best;
    bool literal = q.simple();
    Postings::Plan plan(q);
    bool filters = q.words.empty() && !q.archiveOnly && !q.wechatOnly && !q.installers && !q.expensive() && (q.ext.empty() || q.extId);
    for (size_t i = first; i < pages.size(); i += step) {
        auto &s = pages[i];
        auto &p = *s.page;
        // When a block cannot beat the last ranked result, its exact cardinality
        // still contributes to the total. Only whole, visible, in-range blocks qualify.
        if (filters && p.index.bits && !s.hidden && q.drive.empty() && q.scope.empty() &&
            (!q.extId || (q.type == Ordinary && q.group != 3))) {
            unsigned j = 0;
            for (unsigned start = 0; start < p.nrows; start += 128) {
                if (cancel())
                    return {};
                auto end = min(start + 128, p.nrows);
                auto a = p.index.stats(p.nrows, start / 128);
                if (a.high < q.low || a.low > q.high || a.last + 134774 < q.from || a.first + 134774 > q.until)
                    continue;
                unsigned count = q.extId ? a.extensions[q.extId] : 0;
                if (!q.extId)
                    for (unsigned k = Ordinary; k <= Project; ++k)
                        if (q.accepts(Type(k)))
                            count += a.kinds[k];
                if (!count)
                    continue;
                if (best.heap.size() == limit && a.last <= best.heap.top().rank && a.low >= q.low &&
                    a.high <= q.high && a.first + 134774 >= q.from && a.last + 134774 <= q.until) {
                    best.total += count;
                    continue;
                }
                for (unsigned n = start; n < end; ++n) {
                    auto &v = p.records[n];
                    if ((q.extId && v.extId != q.extId) || !q.accepts(Type(v.type)) || v.size < q.low ||
                        v.size > q.high || v.day + 134774 < q.from || v.day + 134774 > q.until)
                        continue;
                    if(best.heap.size()==limit && v.day<=best.heap.top().rank){++best.total;continue;}
                    while (j + 1 < p.ndirs && p.dirs[j + 1].start <= n)
                        ++j;
                    best.push({v.day, &p, j, &v, (i << 32) + n}, limit);
                }
            }
            continue;
        }
        if (plan.n && p.index.bits) {
            unsigned j = 0;
            const auto &term = q.words[0];
            auto visit = [&](unsigned n) {
                auto &v = p.records[n];
                if ((v.signature & q.mask) != q.mask)
                    return;
                auto key = v.text(p.chars);
                auto k = key.find(term);
                if (k == string_view::npos)
                    return;
                while (j + 1 < p.ndirs && p.dirs[j + 1].start <= n)
                    ++j;
                if (s.hidden && s.hidden->contains(j))
                    return;
                auto rank = v.day + (!k ? (key.size() == term.size() ? 300000 : 200000)
                                      : key[k - 1] == '\t' ? 100000 : 0);
                best.push({rank, &p, j, &v, (i << 32) + n}, limit);
            };
            if (cancel() || !p.index.candidates(plan, p.nrows, visit, cancel))
                return {};
            continue;
        }
        for (unsigned j = 0; j < p.ndirs; j++) {
            if (cancel())
                return {};
            if (s.hidden && s.hidden->contains(j))
                continue;
            auto &g = p.dirs[j];
            auto dir = p.parent(j);
            if (!q.drive.empty() && (dir.empty() || tolower((unsigned char)dir[0]) != q.drive[0]))
                continue;
            if(q.wechatOnly) {
                auto folder=lower(wide(string(dir)));
                if(folder.find(L"\\wechat files\\")==wstring::npos && folder.find(L"\\xwechat_files\\")==wstring::npos)
                    continue;
            }
            if (!q.scope.empty()) {
                auto w = lower(wide(string(dir)));
                if (w != q.scope && !w.starts_with(q.scope + L"\\"))
                    continue;
            }
            if (literal) {
                auto &term = q.words[0];
                for (unsigned n = g.start; n < g.start + g.count; ++n) {
                    auto &v = p.records[n];
                    if ((n & 2047) == 0 && cancel())
                        return {};
                    if ((v.signature & q.mask) != q.mask)
                        continue;
                    auto key = v.text(p.chars);
                    auto k = key.find(term);
                    if (k == string_view::npos)
                        continue;
                    auto rank = v.day + (!k                   ? (key.size() == term.size() ? 300000 : 200000)
                                         : key[k - 1] == '\t' ? 100000
                                                              : 0);
                    best.push({rank, &p, j, &v, (i << 32) + n}, limit);
                }
                continue;
            }
            if (filters) {
                for (unsigned n = g.start; n < g.start + g.count; ++n) {
                    auto &v = p.records[n];
                    if ((n & 2047) == 0 && cancel())
                        return {};
                    if ((q.extId && v.extId != q.extId) || !q.accepts(Type(v.type)) || v.size < q.low ||
                        v.size > q.high || v.day + 134774 < q.from || v.day + 134774 > q.until)
                        continue;
                    best.push({v.day, &p, j, &v, (i << 32) + n}, limit);
                }
                continue;
            }
            for (unsigned n = g.start; n < g.start + g.count; ++n) {
                auto &v = p.records[n];
                if ((n & 1023) == 0 && cancel())
                    return {};
                bool affinity = q.preferred && v.extId == q.preferred;
                if ((!affinity && (v.signature & q.mask) != q.mask) || !q.accepts(Type(v.type)) ||
                    v.day + 134774 < q.from || v.day + 134774 > q.until || v.size < q.low || v.size > q.high)
                    continue;
                if (q.installers && v.extId != 10 && (v.extId < 19 || v.extId > 22))
                    continue;
                if (q.extId && q.extId != v.extId)
                    continue;
                string_view key = v.text(p.chars);
                if(q.archiveOnly) {
                    auto name=key.substr(0,key.find('\t'));
                    if(!(name.ends_with(".zip")||name.ends_with(".7z")||name.ends_with(".rar")||name.ends_with(".tar")||name.ends_with(".gz")))continue;
                }
                if (!q.extId && !q.ext.empty() && !key.substr(0, key.find('	')).ends_with(q.ext))
                    continue;
                int rank = v.day + (affinity ? 420000 : 0);
                bool found = true;
                for (auto &word : q.words) {
                    if (affinity)
                        break;
                    auto k = key.starts_with(word) ? 0 : key.find(word);
                    if (k == string_view::npos) {
                        found = false;
                        break;
                    }
                    if (!k)
                        rank += key.size() == word.size() ? 300000 : 200000;
                    else if (key[k - 1] == '\t')
                        rank += 100000;
                }
                if (!found)
                    continue;
                Candidate c{rank, &p, j, &v, (i << 32) + n};
                if ((q.ultraHD || q.emptyOnly || q.aspect || q.shotYear) &&
                    (cancel() || !checkSpecial(q, c.path())))
                    continue;
                best.push(c, limit);
            }
        }
    }
    return best;
}
template <class Cancel>
Answer lookupPages(const Pages &pages, const Query &q, size_t limit, int mode, Cancel cancel) {
    Answer out;
    if (!q.valid || !limit)
        return out;
    auto begin = now();
    unsigned workers = (mode == 0 || q.expensive())
                           ? 1
                           : min<unsigned>(mode == 2 ? 8 : (GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)>=12 ? 7 : 5), max(1u, unsigned(pages.size() / 8)));
    vector<future<Best>> jobs;
    for (unsigned i = 1; i < workers; i++)
        jobs.push_back(async(launch::async, [&, i] { return scan(pages, q, limit, i, workers, cancel); }));
    auto best = scan(pages, q, limit, 0, workers, cancel);
    out.total = best.total;
    for (auto &job : jobs) {
        auto b = job.get();
        out.total += b.total;
        for (auto &item:b.heap) best.push(item,limit);
    }
    out.hits.reserve(best.heap.size());
    while (!best.heap.empty() && !cancel()) {
        auto c = best.heap.top();
        best.heap.pop();
        auto &v = *c.row;
        auto path = c.path();
        if (path.size() > 3 && path[1] == ':' && path[2] == '\\' && path.find(L'\0') == wstring::npos)
            out.hits.push_back({move(path), Type(v.type), v.size, v.day + 134774, c.rank});
    }
    reverse(out.hits.begin(), out.hits.end());
    out.ms = (now() - begin) * 1000;
    return out;
}
// No elevation and no journal creation. Volume access is optional. The MFT pass
// discovers directories; metadata is still read under the caller's directory ACL.
struct Volume {
    HANDLE handle = INVALID_HANDLE_VALUE;
    USN_JOURNAL_DATA_V0 journal{};
    explicit Volume(const fs::path &root) {
        if (root != root.root_path())
            return;
        auto device = L"\\\\.\\" + root.root_name().wstring();
        handle =
            CreateFileW(device.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, 0, nullptr);
        DWORD n = 0;
        if (handle != INVALID_HANDLE_VALUE && !DeviceIoControl(handle, FSCTL_QUERY_USN_JOURNAL, nullptr, 0,
                                                               &journal, sizeof(journal), &n, nullptr)) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
    }
    ~Volume() {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
    template <class Fn, class Cancel> bool walk(bool mft, USN from, Fn consume, Cancel stop) {
        if (handle == INVALID_HANDLE_VALUE)
            return false;
        MFT_ENUM_DATA_V0 input{0, 0, MAXLONGLONG};
        READ_USN_JOURNAL_DATA_V0 delta{from, 0xffffffff, 0, 0, 0, journal.UsnJournalID};
        vector<BYTE> bytes(256 * 1024);
        for (;;) {
            if (stop())
                return false;
            DWORD n = 0;
            bool ok = mft ? !!DeviceIoControl(handle, FSCTL_ENUM_USN_DATA, &input, sizeof(input),
                                              bytes.data(), DWORD(bytes.size()), &n, nullptr)
                          : !!DeviceIoControl(handle, FSCTL_READ_USN_JOURNAL, &delta, sizeof(delta),
                                              bytes.data(), DWORD(bytes.size()), &n, nullptr);
            if (!ok)
                return mft && GetLastError() == ERROR_HANDLE_EOF;
            if (n < 8)
                return false;
            for (size_t offset = 8; offset < n;) {
                if (offset + offsetof(USN_RECORD_V2, FileName) > n)
                    return false;
                auto &e = *reinterpret_cast<USN_RECORD_V2 *>(bytes.data() + offset);
                if (e.MajorVersion != 2 || !e.RecordLength || offset + e.RecordLength > n ||
                    unsigned(e.FileNameOffset) + e.FileNameLength > e.RecordLength || !consume(e))
                    return false;
                offset += e.RecordLength;
            }
            uint64_t next;
            memcpy(&next, bytes.data(), 8);
            if (mft) {
                if (next <= input.StartFileReferenceNumber)
                    return false;
                input.StartFileReferenceNumber = next;
            } else {
                if (USN(next) >= journal.NextUsn)
                    return true;
                if (USN(next) <= delta.StartUsn)
                    return false;
                delta.StartUsn = USN(next);
            }
        }
    }
};
using Paths = vector<fs::path>;
using Dirty = map<wstring, bool>;
struct Scope {
    Paths roots;
    Keys omitted;
    fs::path cache;
    bool allowed(const fs::path &p) const {
        if (p.empty() || !p.is_absolute() || p.lexically_normal() != p || PathIsUNCW(p.c_str()))
            return false;
        auto s = lower(p.wstring());
        if (!any_of(roots.begin(), roots.end(),
                    [&](auto &root) { return s == lower(root.wstring()) || library::under(p, root); }))
            return false;
        for (auto &path : omitted)
            if (s == lower(path) || library::under(p, path))
                return false;
        for (auto &part : p.relative_path()) {
            auto n = lower(part.wstring());
            if (n == L"$recycle.bin" || n == L"system volume information" || n == L"windows" ||
                n == L"windows.old" || n == L"$extend" || n == L"windowsapps" || n == L".git" ||
                n == L"node_modules" || n == L"winsxs" || n == L"appdata" || n == L"programdata" ||
                n == L"msocache")
                return false;
        }
        return true;
    }
    bool visible(const fs::path &p) const {
        if (!allowed(p))
            return false;
        fs::path path = p.root_path();
        for (auto &part : p.relative_path()) {
            path /= part;
            if (GetFileAttributesW(path.c_str()) & (library::volumes::skip | FILE_ATTRIBUTE_HIDDEN))
                return false;
        }
        return true;
    }
    uint64_t identity() const {
        wstring config = L"Lanpad90";
        for (auto &p : omitted)
            config += L"\n" + lower(p);
        for (auto &p : roots) {
            DWORD serial = 0;
            GetVolumeInformationW(p.root_path().c_str(), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0);
            config += L"\n" + p.wstring() + to_wstring(serial);
        }
        return hash<wstring>{}(config);
    }
};
struct Cursor {
    uint64_t id = 0;
    int64_t usn = 0;
};
struct FileHead {
    uint64_t key = 0;
    Cursor volumes[26]{};
};
struct WorkBudget {
    ULONGLONG sample = 0, total = 0, idle = 0;
    bool busy = false;
    array<int, 26> mediaKind{};
    unsigned batch = 0;
    static int seekCost(wchar_t drive) {
        wstring device = L"\\\\.\\A:";
        device[4] = drive;
        HANDLE h = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               0, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return 1;
        STORAGE_PROPERTY_QUERY q{};
        q.PropertyId = StorageDeviceSeekPenaltyProperty;
        q.QueryType = PropertyStandardQuery;
        DEVICE_SEEK_PENALTY_DESCRIPTOR d{};
        DWORD n = 0;
        bool ok =
            !!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &d, sizeof(d), &n, nullptr) &&
            n >= sizeof(d);
        CloseHandle(h);
        return ok ? (d.IncursSeekPenalty ? 2 : 3) : 1;
    }
    void pace(unsigned drive, int mode) {
        auto tick = GetTickCount64();
        if (tick - sample > 900) {
            sample = tick;
            QUERY_USER_NOTIFICATION_STATE state{};
            SHQueryUserNotificationState(&state);
            busy = state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_BUSY ||
                   state == QUNS_PRESENTATION_MODE;
            FILETIME i{}, k{}, u{};
            if (GetSystemTimes(&i, &k, &u)) {
                auto value = [](FILETIME ft) {
                    return (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
                };
                auto all = value(k) + value(u), rest = value(i);
                if (total && all > total && (rest - idle) * 100 < (all - total) * 22)
                    busy = true;
                idle = rest;
                total = all;
            }
        }
        auto &disk = mediaKind[drive];
        if (!disk)
            disk = seekCost(wchar_t('A' + drive));
        if (++batch >= (busy ? 8u : disk == 2 ? 18u : mode == 0 ? 32u : 128u)) {
            batch = 0;
            if (busy || mode == 0 || disk == 2)
                Sleep(busy ? 36 : disk == 2 ? 6 : 3);
        }
    }
};
struct Store {
    HWND owner = nullptr;
    atomic<bool> foreground = false;
    static constexpr UINT Settled = WM_APP + 50;
    Pages pages;
    mutex gate;
    atomic<uint64_t> count = 0, revision = 0;
    atomic<bool> building = false, paused = false, degraded = false;
    atomic<unsigned> mftVolumes = 0;
    Scope scope;
    atomic<int> mode = 1;
    mutex dirtyMutex;
    condition_variable_any changedEvent;
    void setPaused(bool value) {
        {
            lock_guard lock(dirtyMutex);
            paused = value;
        }
        changedEvent.notify_all();
    }
    Dirty dirty;
    bool overflow = false;
    jthread builder;
    Pages copy() {
        lock_guard lock(gate);
        return pages;
    }
    static uint64_t sizeOf(const Pages &v) {
        uint64_t n = 0;
        for (auto &s : v) {
            n += s.page->nrows;
            if (s.hidden)
                for (auto i : *s.hidden)
                    n -= s.page->dirs[i].count;
        }
        return n;
    }
    void replace(Pages fresh) {
        auto n = sizeOf(fresh);
        {
            lock_guard lock(gate);
            pages.swap(fresh);
            count = n;
            ++revision;
        }
    }
    bool restore(FileHead &head) {
        auto file = make_shared<Mapping>();
        if (scope.cache.empty() || !file->open(scope.cache) || file->size <= sizeof(head))
            return false;
        memcpy(&head, file->data, sizeof(head));
        if (head.key != scope.identity())
            return false;
        size_t pos = sizeof(head);
        Pages fresh;
        while (pos < file->size) {
            auto page = make_shared<Page>();
            if (!page->read(file, pos))
                return false;
            fresh.push_back({move(page), {}});
        }
        MEMORYSTATUSEX available{sizeof(available)};
        if (mode == 2 && GlobalMemoryStatusEx(&available) && available.dwMemoryLoad < 75 &&
            file->size < available.ullAvailPhys / 8) {
            WIN32_MEMORY_RANGE_ENTRY range{(void *)file->data, file->size};
            PrefetchVirtualMemory(GetCurrentProcess(), 1, &range, 0);
        }
        replace(move(fresh));
        return true;
    }
    void changed(const fs::path &p, DWORD action) {
        if (!p.empty() && (!scope.allowed(p) || p.wstring().size() > 32700))
            return;
        lock_guard lock(dirtyMutex);
        if (dirty.empty() && !overflow)
            changedEvent.notify_one();
        if (!action || dirty.size() >= 4096) {
            overflow = true;
            return;
        }
        dirty.try_emplace(p.parent_path().wstring(), false);
        if (action != FILE_ACTION_MODIFIED)
            dirty[p.wstring()] = true;
    }
    bool stop(stop_token token) {
        if (paused) {
            unique_lock guard(dirtyMutex);
            changedEvent.wait(guard, token, [this] { return !paused; });
        }
        return token.stop_requested();
    }
    bool directories(Volume &vol, const fs::path &root, Paths &out, stop_token token) {
        struct Node {
            uint64_t parent;
            wstring name;
        };
        unordered_map<uint64_t, Node> nodes;
        auto read = [&](USN_RECORD_V2 &e) {
            if (e.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if ((e.FileReferenceNumber & 0xffffffffffffULL) == 5)
                    return true;
                if (e.FileAttributes & (library::volumes::skip | FILE_ATTRIBUTE_HIDDEN))
                    return true;
                auto str = (wchar_t *)((BYTE *)&e + e.FileNameOffset);
                nodes.emplace(e.FileReferenceNumber,
                              Node{e.ParentFileReferenceNumber, wstring(str, e.FileNameLength / 2)});
            }
            return nodes.size() < 400000;
        };
        if (!vol.walk(true, 0, read, [&] { return stop(token); }) || nodes.empty())
            return false;
        for (auto &[id, node] : nodes) {
            if (stop(token))
                return false;
            auto parent = node.parent;
            wstring path = node.name;
            unsigned depth = 0;
            while ((parent & 0xffffffffffffULL) != 5 && depth++ < 128) {
                auto it = nodes.find(parent);
                if (it == nodes.end())
                    break;
                path = it->second.name + L"\\" + path;
                parent = it->second.parent;
            }
            if ((parent & 0xffffffffffffULL) == 5 && scope.allowed(root / path))
                out.push_back(root / path);
        }
        return true;
    }
    bool replay(const FileHead &head, stop_token token) {
        for (auto &root : scope.roots) {
            Volume vol(root);
            auto last = head.volumes[towupper(root.wstring()[0]) - 'A'];
            if (!last.id || last.id != vol.journal.UsnJournalID || last.usn < vol.journal.FirstUsn ||
                last.usn > vol.journal.NextUsn)
                return false;
            unordered_set<uint64_t> parents;
            auto read = [&](USN_RECORD_V2 &e) {
                if (e.FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    return false;
                parents.insert(e.ParentFileReferenceNumber);
                return parents.size() < 1500;
            };
            if (last.usn != vol.journal.NextUsn &&
                !vol.walk(false, last.usn, read, [&] { return stop(token); }))
                return false;
            for (auto ref : parents) {
                FILE_ID_DESCRIPTOR d{sizeof(d), FileIdType};
                d.FileId.QuadPart = ref;
                HANDLE h = OpenFileById(vol.handle, &d, FILE_READ_ATTRIBUTES,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                        FILE_FLAG_BACKUP_SEMANTICS);
                if (h == INVALID_HANDLE_VALUE)
                    return false;
                wchar_t buf[4096];
                auto n = GetFinalPathNameByHandleW(h, buf, 4096, 0);
                CloseHandle(h);
                if (n <= 4 || n >= 4096)
                    return false;
                changed(fs::path(buf + 4) / L"_", FILE_ACTION_MODIFIED);
            }
        }
        return true;
    }
    void enumerate(Paths dirs, bool recursive, stop_token token, function<void(shared_ptr<Page>)> publish) {
        WorkBudget budget;
        auto p = make_shared<Page>();
        auto flush = [&] {
            if (p->groups.empty())
                return;
            p->seal();
            publish(p);
            p = make_shared<Page>();
        };
        auto tick = GetTickCount64();
        // Round-robin the available drives so a slow first disk cannot monopolize initial results.
        array<Paths, 26> stacks;
        size_t queued = dirs.size(), drive = 0;
        for (auto &d : dirs) {
            auto k = towupper(d.native()[0]) - 'A';
            if (k < 0 || k >= 26) {
                --queued;
                continue;
            }
            stacks[k].push_back(move(d));
        }
        while (queued && !stop(token)) {
            while (stacks[drive].empty())
                drive = (drive + 1) % 26;
            if (token.stop_possible())
                budget.pace(unsigned(drive), mode);
            auto &stack = stacks[drive];
            drive = (drive + 1) % 26;
            auto dir = move(stack.back());
            stack.pop_back();
            --queued;
            if (dir.wstring().size() > 32000)
                continue;
            WIN32_FIND_DATAW f{};
            HANDLE h = FindFirstFileExW((dir / L"*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch,
                                        nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (h == INVALID_HANDLE_VALUE)
                continue;
            p->begin(dir.wstring());
            do {
                if (f.dwFileAttributes & (library::volumes::skip | FILE_ATTRIBUTE_HIDDEN))
                    continue;
                if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L".."))
                    continue;
                bool folder = !!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
                if (folder) {
                    auto child = dir / f.cFileName;
                    if (!scope.allowed(child))
                        continue;
                    if (recursive) {
                        stack.push_back(move(child));
                        ++queued;
                    }
                }
                if ((p->rows.size() & 255) == 0 && stop(token))
                    break;
                wstring name = f.cFileName;
                p->add(name, folder ? Folder : category(lower(name)),
                       (uint64_t(f.nFileSizeHigh) << 32) + f.nFileSizeLow,
                       int(library::localDay(f.ftLastWriteTime)));
            } while (FindNextFileW(h, &f));
            FindClose(h);
            if (p->rows.size() >= 16384 || p->groups.size() > 4096 || GetTickCount64() - tick > 600) {
                flush();
                tick = GetTickCount64();
            }
        }
        if (!stop(token))
            flush();
    }
    bool publishCache(const fs::path &temp) {
        if (MoveFileExW(temp.c_str(), scope.cache.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        // A mapped destination cannot always be replaced with MoveFileEx. Keep
        // readers on the old handle until their snapshot has been released.
        auto old = scope.cache.wstring() + L"." + to_wstring(GetCurrentProcessId()) + L"." +
                   to_wstring(GetTickCount64()) + L".old";
        if (!MoveFileW(scope.cache.c_str(), old.c_str()))
            return false;
        if (!MoveFileW(temp.c_str(), scope.cache.c_str())) {
            MoveFileW(old.c_str(), scope.cache.c_str());
            return false;
        }
        if (!DeleteFileW(old.c_str())) {
            // Retry after the last reader releases its view of the previous file.
            for (auto &segment : copy())
                if (auto file = segment.page->mapped) {
                    file->retired = old;
                    break;
                }
        }
        return true;
    }
    struct StreamCursor {
        size_t pos = sizeof(FileHead), first = 0;
        bool disabled = false;
    };
    // The writer only appends to this file. Seal an immutable prefix without duplicating it on disk.
    // Existing readers keep their exact snapshot until they finish.
    bool mapBatch(ofstream &out, const fs::path &temp, StreamCursor &cursor, size_t windowBytes) {
        if (cursor.disabled || !out)
            return false;
        const auto end = out.tellp();
        if (end < 0 || size_t(end) < cursor.pos + windowBytes)
            return false;
        cursor.disabled = true;
        out.flush();
        SYSTEM_INFO sys{};
        GetSystemInfo(&sys);
        size_t base = cursor.pos - cursor.pos % sys.dwAllocationGranularity;
        auto view = make_shared<Mapping>();
        if (!out || !view->open(temp, base, true) || view->size != size_t(end) - base)
            return false;
        size_t pos = cursor.pos - base;
        Pages ready;
        while (pos < view->size) {
            auto page = make_shared<Page>();
            if (!page->read(view, pos))
                return false;
            ready.push_back({move(page), {}});
        }
        {
            lock_guard lock(gate);
            if (cursor.first + ready.size() != pages.size())
                return false;
            for (auto &s : ready)
                swap(s, pages[cursor.first++]);
        }
        cursor.pos = size_t(end);
        cursor.disabled = false;
        return true;
    }
    void rebuild(stop_token token) {
        building = true;
        mftVolumes = 0;
        bool stream = copy().empty();
        Pages memoryOnly;
        auto temp = scope.cache;
        temp += L".tmp";
        ofstream out;
        if (!scope.cache.empty())
            out.open(temp, ios::trunc | ios::binary);
        FileHead head{};
        head.key = scope.identity();
        for (auto &dir : scope.roots) {
            Volume vol(dir);
            head.volumes[towupper(dir.wstring()[0]) - 'A'] = {vol.journal.UsnJournalID, vol.journal.NextUsn};
        }
        if (out)
            out.write((char *)&head, sizeof(head));
        StreamCursor cursor;
        mutex writer;
        auto publish = [&](shared_ptr<Page> p) {
            lock_guard serial(writer);
            if (out.is_open() && out)
                p->write(out);
            if (!stream && scope.cache.empty())
                memoryOnly.push_back({p, {}});
            if (stream) {
                {
                    lock_guard lock(gate);
                    pages.push_back({p, {}});
                    count += p->nrows;
                    ++revision;
                }
                if (out.is_open())
                    mapBatch(out, temp, cursor, mode == 0 ? 4u << 20 : 8u << 20);
            }
        };
        // Only SSD roots can have a second producer. Both publish immutable pages
        // through the same writer, and share cancellation, pause and snapshot lifetime.
        Paths primary, secondary;
        for (auto &dir : scope.roots) {
            if (mode && !primary.empty() && secondary.size() < primary.size() &&
                WorkBudget::seekCost(dir.native()[0]) == 3)
                secondary.push_back(dir);
            else
                primary.push_back(dir);
        }
        auto collect = [&](const Paths &roots) {
            Paths fallback;
            for (auto &dir : roots) {
                if (stop(token))
                    return;
                Volume v(dir);
                Paths list{dir};
                if (directories(v, dir, list, token)) {
                    ++mftVolumes;
                    enumerate(move(list), false, token, publish);
                } else
                    fallback.push_back(dir);
            }
            if (!fallback.empty())
                enumerate(move(fallback), true, token, publish);
        };
        future<void> producer;
        if (!secondary.empty()) {
            try {
                producer = async(launch::async, [&] {
                    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                    SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr);
                    collect(secondary);
                });
            } catch (const system_error &) {
                primary.insert(primary.end(), secondary.begin(), secondary.end());
            }
        }
        collect(primary);
        if (producer.valid())
            producer.get();
        out.close();
        if (!stop(token)) {
            if (!out || scope.cache.empty() || !publishCache(temp) || !restore(head)) {
                // Streamed pages are already searchable, including on a read-only volume.
                if (!scope.cache.empty())
                    degraded = true;
                else if (!stream)
                    replace(move(memoryOnly));
            }
        }
        if (!scope.cache.empty())
            DeleteFileW(temp.c_str());
        building = false;
        if (owner && !token.stop_requested())
            PostMessageW(owner, Settled, 0, 0);
    }
#include "compact69.inl"
    void patch(Dirty &events, stop_token token) {
        unordered_set<uint64_t> touched;
        Paths shallow, deep;
        vector<string> removed;
        for (auto &[path, tree] : events) {
            if (stop(token))
                return;
            auto canonical = lower(path);
            auto key = utf8(canonical);
            auto attr = GetFileAttributesW(path.c_str());
            bool dir = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
            if (tree && !dir && attr != INVALID_FILE_ATTRIBUTES)
                continue;
            touched.insert(hash<wstring>{}(canonical));
            if (tree)
                removed.push_back(key + "\\");
            if (dir && scope.visible(path))
                (tree ? deep : shallow).push_back(path);
        }
        auto v = copy();
        // File removals also arrive as subtree notifications. Skip prefix work
        // unless the removed name actually occurred as an indexed directory.
        unordered_set<uint64_t> existing;
        if (!removed.empty()) {
            unordered_set<uint64_t> candidates;
            for (auto &key : removed)
                candidates.insert(hash<wstring>{}(wide(key.substr(0, key.size() - 1))));
            for (auto &s : v)
                if (s.page->mightContain(candidates))
                    for (unsigned j = 0; j < s.page->ndirs; j++) {
                        auto h = s.page->dirs[j].pathHash;
                        if (candidates.contains(h))
                            existing.insert(h);
                    }
            erase_if(removed, [&](auto &key) {
                return !existing.contains(hash<wstring>{}(wide(key.substr(0, key.size() - 1))));
            });
            sort(removed.begin(), removed.end());
            vector<string> reduced;
            for (auto &key : removed)
                if (reduced.empty() || !key.starts_with(reduced.back()))
                    reduced.push_back(key);
            removed.swap(reduced);
        }
        for (auto &s : v) {
            if (stop(token))
                return;
            auto &p = *s.page;
            if (removed.empty() && !p.mightContain(touched))
                continue;
            shared_ptr<unordered_set<unsigned>> dirtySet;
            for (unsigned i = 0; i < p.ndirs; i++) {
                if (s.hidden && s.hidden->contains(i))
                    continue;
                if (!touched.contains(p.dirs[i].pathHash)) {
                    if (removed.empty())
                        continue;
                    auto k = utf8(lower(wide(string(p.parent(i)))));
                    auto it = upper_bound(removed.begin(), removed.end(), k);
                    if (it == removed.begin() || !k.starts_with(*prev(it)))
                        continue;
                }
                if (!dirtySet)
                    dirtySet = s.hidden ? make_shared<unordered_set<unsigned>>(*s.hidden)
                                        : make_shared<unordered_set<unsigned>>();
                dirtySet->insert(i);
            }
            if (dirtySet)
                s.hidden = dirtySet;
        }
        erase_if(v, [](auto &s) { return s.hidden && s.hidden->size() == s.page->ndirs; });
        auto nested = [&](const fs::path &p) {
            return any_of(deep.begin(), deep.end(), [&](auto &d) { return library::under(p, d); });
        };
        erase_if(shallow, nested);
        Paths roots;
        for (auto &d : deep)
            if (!nested(d))
                roots.push_back(d);
        auto add = [&](auto p) { v.push_back({move(p), {}}); };
        enumerate(move(shallow), false, token, add);
        enumerate(move(roots), true, token, add);
        if (!stop(token))
            compact(v, token);
        if (!stop(token))
            replace(move(v));
    }
    void run(stop_token token, bool force) {
        if (!SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN))
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr);
        library::change::Watch watch;
        watch.fileEvent = [this](const fs::path &p, DWORD a) { changed(p, a); };
        watch.onDegraded = [this] {
            lock_guard guard(dirtyMutex);
            degraded = true;
            changedEvent.notify_one();
        };
        watch.start({}, scope.roots);
        FileHead head;
        if (force || !restore(head) || !replay(head, token))
            rebuild(token);
        uint64_t built = GetTickCount64();
        while (!stop(token)) {
            Dirty batch;
            bool full = false;
            {
                unique_lock guard(dirtyMutex);
                // Wake once on the first event. A bounded window merges rename pairs and bursts.
                auto remaining = [&] {
                    const ULONGLONG interval = overflow ? 30000ULL : degraded ? 1800000ULL : 86400000ULL;
                    auto age = GetTickCount64() - built;
                    return chrono::milliseconds(age >= interval ? 0 : interval - age);
                };
                const bool wasDegraded = degraded, wasOverflow = overflow;
                changedEvent.wait_for(guard, token, remaining(), [&] {
                    return paused || !dirty.empty() || degraded != wasDegraded || overflow != wasOverflow ||
                           (overflow && remaining().count() == 0);
                });
                if (!dirty.empty() && !paused && remaining().count() > 0)
                    changedEvent.wait_for(guard, token,
                                          chrono::milliseconds(mode == 0              ? 280
                                                               : mode == 2            ? 55
                                                               : owner && !foreground ? 240
                                                                                      : 110),
                                          [&] { return paused || dirty.size() >= 4096; });
                if (token.stop_requested())
                    break;
                if (paused)
                    continue;
                full = remaining().count() == 0;
                if (full)
                    overflow = false;
                batch.swap(dirty);
            }
            if (full) {
                rebuild(token);
                built = GetTickCount64();
            } else if (!batch.empty())
                patch(batch, token);
        }
    }
    void start(Scope input, int m, bool force = false) {
        scope = move(input);
        mode = m;
        if (scope.roots.empty())
            return;
        builder = jthread([this, force](stop_token token) {
            try {
                run(token, force);
            } catch (...) {
                degraded = true;
                building = false;
            }
        });
    }
};
// Everything SDK's Unicode IPC v1. Only explicitly enabled literal queries are
// sent, with a bounded reply and a message-only window on the search thread.
struct External {
    HWND peer = nullptr;
    DWORD id = 0;
    Keys paths;
    bool done = false;
    static LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<External *>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (msg != WM_COPYDATA || !self)
            return DefWindowProcW(w, msg, wp, lp);
        auto data = (COPYDATASTRUCT *)lp;
        if (!data || data->dwData != self->id || data->cbData < 28 || data->cbData > 4 * 1024 * 1024 ||
            !data->lpData)
            return FALSE;
        auto d = (const DWORD *)data->lpData;
        if (d[5] > 4096 || 28 + d[5] * 12 > data->cbData)
            return FALSE;
        auto get = [&](DWORD offset) -> wstring {
            if (offset >= data->cbData || offset % 2)
                return {};
            auto raw = (const wchar_t *)((const BYTE *)d + offset);
            size_t n = (data->cbData - offset) / 2, len = wcsnlen_s(raw, n);
            return len < n && len < 32767 ? wstring(raw, len) : wstring{};
        };
        for (unsigned i = 0; i < d[5]; ++i) {
            auto name = get(d[8 + 3 * i]), dir = get(d[9 + 3 * i]);
            if (!name.empty() && !dir.empty() && name.find_first_of(L"\\/:") == wstring::npos)
                self->paths.push_back((fs::path(dir) / name).wstring());
        }
        self->done = true;
        return TRUE;
    }
    template <class Cancel> bool read(const Query &q, unsigned limit, Cancel cancel) {
        if (q.words.empty() || q.explicitFiles || q.group != 0)
            return false;
        peer = FindWindowW(L"EVERYTHING_TASKBAR_NOTIFICATION", nullptr);
        if (!peer)
            return false;
        wstring text;
        for (auto &s : q.words) {
            auto w = wide(s);
            if (w.find_first_of(L"\\:*?\"<>|!") != wstring::npos)
                return false;
            text += L"\"" + w + L"\" ";
        }
        WNDCLASSW cls{};
        cls.lpfnWndProc = proc;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"Lanpad.Search.Reply";
        RegisterClassW(&cls);
        auto window = CreateWindowExW(0, cls.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                      cls.hInstance, nullptr);
        if (!window)
            return false;
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(this));
        id = GetTickCount() | 1;
        vector<DWORD> payload(5 + (text.size() + 2) / 2);
        payload[0] = HandleToULong(window);
        payload[1] = id;
        payload[4] = min(4096u, limit);
        memcpy(payload.data() + 5, text.c_str(), (text.size() + 1) * 2);
        COPYDATASTRUCT data{2, DWORD(20 + (text.size() + 1) * 2), payload.data()};
        DWORD_PTR ok = 0;
        ULONGLONG until = GetTickCount64() + 350;
        SendMessageTimeoutW(peer, WM_COPYDATA, WPARAM(window), LPARAM(&data), SMTO_ABORTIFHUNG, 120, &ok);
        while (ok && !done && !cancel() && GetTickCount64() < until) {
            MSG msg{};
            while (PeekMessageW(&msg, window, 0, 0, PM_REMOVE))
                DispatchMessageW(&msg);
            if (!done)
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 12, QS_ALLINPUT);
        }
        DestroyWindow(window);
        return done;
    }
};
constexpr UINT Changed = WM_APP + 47;
#include "finder66.inl"
struct Service {
    Keys recent;
    mutex lock;
    condition_variable_any wake;
    optional<Answer> answer;
    atomic<uint64_t> request = 0, searches = 0, reused = 0;
    atomic<double> elapsedMs = 0;
    shared_ptr<Store> store;
    wstring text;
    int group = 0;
    size_t limit = 512;
    bool external = false;
    HWND target = nullptr;
    bool idleTrim = false, purge = false;
    void retireCache(bool all = false) {
        lock_guard guard(lock);
        idleTrim = true;
        purge |= all;
        wake.notify_one();
    }
    jthread worker;
    void start(HWND hwnd) {
        target = hwnd;
        worker = jthread([this](stop_token token) {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            QueryCache cache;
            uint64_t ticket = 0;
            while (!token.stop_requested()) {
                unique_lock guard(lock);
                wake.wait(guard, token, [&] { return ticket != request || idleTrim; });
                if (token.stop_requested())
                    break;
                if (exchange(idleTrim, false)) {
                    if (exchange(purge, false))
                        cache = {};
                    while (!cache.items.empty() && (cache.items.size() > 2 || cache.cost > 128 * 1024)) {
                        cache.cost -= cache.items.back().cost;
                        cache.items.pop_back();
                    }
                    if (ticket == request)
                        continue;
                }
                ticket = request;
                auto history = move(recent);
                auto data = move(store);
                auto value = text;
                auto tab = group;
                auto maxHits = limit;
                bool useExternal = external;
                guard.unlock();
                if (!data || value.empty())
                    continue;
                auto cancel = [&] { return ticket != request || token.stop_requested(); };
                Answer result;
                try {
                    Query q(value, tab);
                    auto started = now();
                    auto before = cache.repeated + cache.narrowed;
                    if (!q.valid)
                        continue;
                    if (q.duplicates)
                        result = identicalPictures(*data, q, maxHits, cancel);
                    else if (q.recent)
                        result = recentProjects(*data, history, q, maxHits, cancel);
                    else
                        result = cache.run(data, q, value, maxHits, cancel);
                    External ipc;
                    if (useExternal && q.valid && !cancel() && ipc.read(q, unsigned(maxHits), cancel)) {
                        result.external = true;
                        set<wstring> have;
                        for (auto &h : result.hits)
                            have.insert(lower(h.path));
                        for (auto &path : ipc.paths) {
                            if (cancel())
                                break;
                            if (!have.insert(lower(path)).second || !data->scope.visible(path))
                                continue;
                            auto attr = GetFileAttributesW(path.c_str());
                            if (attr == INVALID_FILE_ATTRIBUTES)
                                continue;
                            result.hits.push_back(
                                {path, attr & FILE_ATTRIBUTE_DIRECTORY ? Folder : category(lower(path))});
                            result.total++;
                        }
                    }
                    unsigned firstPage = 0;
                    auto previousTotal = result.hits.size();
                    erase_if(result.hits, [&](auto &hit) {
                        if (cancel())
                            return true;
                        auto p = fs::path(hit.path);
                        if (hit.path.find(L':', 2) != wstring::npos || !data->scope.allowed(p))
                            return true;
                        if (firstPage >= 8)
                            return false;
                        if (!data->scope.visible(p))
                            return true;
                        ++firstPage;
                        return false;
                    });
                    result.total -= previousTotal - result.hits.size();
                    result.ms = (now() - started) * 1000;
                    if (!cancel()) {
                        ++searches;
                        if (cache.repeated + cache.narrowed != before)
                            ++reused;
                        elapsedMs = result.ms;
                    }
                } catch (...) {
                    result = {};
                }
                if (cancel())
                    continue;
                result.ticket = ticket;
                guard.lock();
                answer = move(result);
                guard.unlock();
                PostMessageW(target, Changed, 0, 0);
            }
            CoUninitialize();
        });
    }
    uint64_t submit(shared_ptr<Store> data, wstring raw, int tab, bool useExternal, size_t maxHits,
                    Keys history = {}) {
        lock_guard guard(lock);
        store = move(data);
        recent = move(history);
        text = move(raw);
        group = tab;
        limit = maxHits;
        external = useExternal;
        answer.reset();
        auto result = ++request;
        wake.notify_one();
        return result;
    }
    optional<Answer> take() {
        lock_guard guard(lock);
        return exchange(answer, nullopt);
    }
};
} // namespace finder
