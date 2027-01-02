#pragma once
#include <iomanip>
#include <unordered_map>
namespace lookup {
wstring compact(wstring s) {
    erase_if(s, [](wchar_t c) { return c < 128 && !iswalnum(c); });
    return lower(s);
}
struct Term {
    wstring text, full, shortName;
    unsigned categoryId = UINT_MAX;
    Term(wstring name) {
        text = compact(name);
        bool word = true;
        static auto table = (const char *)LockResource(
            LoadResource(nullptr, FindResourceW(nullptr, MAKEINTRESOURCE(101), RT_RCDATA)));
        for (size_t i = 0; i < name.size(); i++) {
            wchar_t c = name[i];
            if (c >= 0x3400 && c < 0xa000 && table) {
                const char *syllable = table + 8 * (c - 0x3400);
                if (name.compare(i, 2, L"重庆") == 0)
                    syllable = "chong";
                if (i && c == L'乐' && name[i - 1] == L'音')
                    syllable = "yue";
                if (i && c == L'行' && name[i - 1] == L'银')
                    syllable = "hang";
                if (*syllable) {
                    shortName += *syllable;
                    while (*syllable)
                        full += *syllable++;
                }
                word = true;
            } else if (iswalnum(c)) {
                if (word || (i && iswupper(c) && iswlower(name[i - 1])))
                    shortName += towlower(c);
                full += towlower(c);
                word = false;
            } else
                word = true;
        }
    }
    static bool typo(wstring_view q, wstring_view s) {
        if (q.size() < 4 || q.size() > s.size() + 1)
            return false;
        size_t i = 0;
        while (i < min(q.size(), s.size()) && q[i] == s[i])
            ++i;
        if (i >= q.size())
            return true;
        if (s.substr(i).starts_with(q.substr(i + 1)))
            return true;
        if (i >= s.size())
            return false;
        return s.substr(i + 1).starts_with(q.substr(i + 1)) || s.substr(i + 1).starts_with(q.substr(i)) ||
               (i + 1 < min(q.size(), s.size()) && q[i] == s[i + 1] && q[i + 1] == s[i] &&
                s.substr(i + 2).starts_with(q.substr(i + 2)));
    }
    static const wchar_t *shortcutFor(const wstring &q) {
        for (auto [id, word] :
             {pair{L"bl", L"blender"}, pair{L"ps", L"photoshop"}, pair{L"ae", L"aftereffects"},
              pair{L"pr", L"premierepro"}, pair{L"ai", L"illustrator"}, pair{L"vsc", L"visualstudiocode"},
              pair{L"wechat", L"微信"}})
            if (q == id)
                return word;
        return nullptr;
    }
    int score(const wstring &q) const {
        return score(q, shortcutFor(q));
    }
    int score(const wstring &q, const wchar_t *shortcut) const {
        if (q.empty())
            return 0;
        if (text == q || full == q)
            return 120;
        if (shortName == q)
            return 109;
        if (shortcut && text.find(shortcut) != wstring::npos)
            return 112;
        if (text.starts_with(q) || full.starts_with(q))
            return 99;
        if (q.size() > 1 && shortName.starts_with(q))
            return 90;
        if (text.find(q) != wstring::npos || full.find(q) != wstring::npos)
            return 81;
        if (q.size() >= 2 && shortName.find(q) != wstring::npos)
            return 74;
        if (typo(q, full) || typo(q, text) ||
            (full.starts_with(L"adobe") && typo(q, wstring_view(full).substr(5))))
            return 64;
        if (q.size() >= 3 && q.size() * 3 >= full.size()) {
            size_t j = 0;
            for (auto ch : full)
                if (ch == q[j] && ++j == q.size())
                    return 48;
        }
        return 0;
    }
};
struct Calculator {
    wstring s;
    size_t pos = 0;
    bool ok = true;
    bool take(wchar_t c) {
        if (pos < s.size() && s[pos] == c) {
            ++pos;
            return true;
        }
        return false;
    }
    double factor() {
        if (take('-'))
            return -factor();
        if (take('+'))
            return factor();
        if (take('(')) {
            auto v = expr();
            if (!take(')'))
                ok = false;
            return v;
        }
        auto start = s.c_str() + pos;
        wchar_t *end = nullptr;
        double v = wcstod(start, &end);
        if (start == end)
            ok = false;
        pos += end - start;
        if (take('%'))
            v /= 100;
        return v;
    }
    double term() {
        auto v = factor();
        while (ok) {
            if (take('*'))
                v *= factor();
            else if (take('/')) {
                auto d = factor();
                if (!d)
                    ok = false;
                else
                    v /= d;
            } else
                break;
        }
        return v;
    }
    double expr() {
        auto v = term();
        while (ok) {
            if (take('+'))
                v += term();
            else if (take('-'))
                v -= term();
            else
                break;
        }
        return v;
    }
    wstring solve() {
        if (s.size() > 80)
            return {};
        s = lower(s);
        erase(s, L' ');
        replace(s.begin(), s.end(), L'×', L'*');
        replace(s.begin(), s.end(), L'÷', L'/');
        bool explicitEq = take('=');
        if (pos == s.size() || wstring(L"0123456789.(+-").find(s[pos]) == wstring::npos)
            return {};
        double v = expr();
        if (!ok || !isfinite(v))
            return {};
        wstring suffix = s.substr(pos), unit;
        if (suffix.empty()) {
            if (!explicitEq && s.find_first_of(L"+-*/%", 1) == wstring::npos)
                return {};
        } else {
            struct Unit {
                int family;
                double scale;
            };
            static const map<wstring, Unit> units = {
                {L"mm", {0, .001}},      {L"cm", {0, .01}},   {L"m", {0, 1}},        {L"km", {0, 1000}},
                {L"in", {0, .0254}},     {L"ft", {0, .3048}}, {L"g", {1, .001}},     {L"kg", {1, 1}},
                {L"lb", {1, .45359237}}, {L"mb", {2, 1}},     {L"gb", {2, 1024}},    {L"tb", {2, 1048576}},
                {L"厘米", {0, .01}},     {L"米", {0, 1}},     {L"英寸", {0, .0254}}, {L"千米", {0, 1000}},
                {L"km/h",{3,1}}, {L"m/s",{3,3.6}}, {L"mph",{3,1.609344}}, {L"公里",{0,1000}},
                {L"毫秒",{4,.001}},{L"秒",{4,1}},{L"分钟",{4,60}},{L"小时",{4,3600}},
                {L"ms",{4,.001}},{L"s",{4,1}},{L"min",{4,60}},{L"h",{4,3600}},
                {L"斤", {1, .5}},        {L"公斤", {1, 1}}};
            auto split = suffix.find(L"to");
            size_t skip = 2;
            if (split == wstring::npos) {
                split = suffix.find(L"转");
                skip = 1;
            }
            if (split == wstring::npos)
                return {};
            auto src = suffix.substr(0, split);
            unit = suffix.substr(split + skip);
            if (!units.contains(src) || !units.contains(unit) ||
                units.at(src).family != units.at(unit).family)
                return {};
            v *= units.at(src).scale / units.at(unit).scale;
            unit = L" " + unit;
        }
        if (!isfinite(v))
            return {};
        wostringstream result;
        result << setprecision(12) << v << unit;
        return result.str();
    }
};
struct Extra {
    wstring title, kind, path;
    wchar_t glyph;
};
struct Index {
    unordered_map<wstring, Term> terms;
    map<wstring, wstring> aliases, commands;
    map<wstring, long long> modified;
    Keys recentFiles;
    map<wstring, Extra> extra;
    map<wstring, int> usage;
    map<wstring, wstring> textFiles;
    map<wstring, array<int, 4>> hours;
    bool rankTime = false;
    int timeBand() const {
        SYSTEMTIME time = {};
        GetLocalTime(&time);
        return time.wHour / 6;
    }
    void loadHours() {
        hours.clear();
        for (auto &line : lines(dataDir / L"usage-time.tsv")) {
            auto v = split(line, '\t');
            if (v.size() == 5)
                for (int j = 0; j < 4; j++)
                    hours[v[0]][j] = clamp(_wtoi(v[j + 1].c_str()), 0, 9999);
        }
    }
    void load() {
        for (auto &line : lines(dataDir / L"usage.tsv")) {
            auto v = split(line, '\t');
            if (v.size() == 2)
                usage[v[0]] = clamp(_wtoi(v[1].c_str()), 0, 100000);
        }
    }
    void record(const wstring &key) {
        if (rankTime) {
            auto &count = hours[key][timeBand()];
            count = min(9999, count + 1);
            wstring rows;
            for (auto &[id, times] : hours) {
                rows += id;
                for (auto n : times)
                    rows += L"\t" + to_wstring(n);
                rows += L"\n";
            }
            atomicWrite(dataDir / L"usage-time.tsv", rows);
        }
        usage[key] = min(100000, usage[key] + 1);
        wstring body;
        for (auto &[id, n] : usage)
            body += id + L"\t" + to_wstring(n) + L"\n";
        atomicWrite(dataDir / L"usage.tsv", body);
    }
    Keys run(const wstring &query, const Catalog &cat, const set<wstring> &broken,
             const vector<pair<wstring, bool>> &files) {
        extra.clear();
        if (query.empty())
            return visibleKeys(cat.root, broken);
        vector<pair<int, wstring>> rows;
        bool category = query[0] == '#', systemOnly = query[0] == '>', filesOnly = query[0] == '@';
        auto raw = category || systemOnly || filesOnly ? query.substr(1) : query;
        int age = -1;
        bool week = false;
        if (raw.starts_with(L"上周")) {
            week = true;
            filesOnly = true;
            raw.erase(0, 2);
            if (raw.starts_with(L"的"))
                raw.erase(0, 1);
        }
        if (raw.starts_with(L"最近的")) {
            filesOnly = true;
            raw.erase(0, 3);
        }
        bool inText = filesOnly && raw.starts_with(L"正文");
        if (inText) {
            raw.erase(0, 2);
            while (!raw.empty() && iswspace(raw[0]))
                raw.erase(0, 1);
        }
        bool projects = false;
        if (!category && !systemOnly) {
            for (auto &[prefix, days] : map<wstring, int>{{L"昨天", 1}, {L"今天", 0}, {L"前天", 2}})
                if (raw.starts_with(prefix)) {
                    age = days;
                    raw.erase(0, prefix.size());
                    if (raw.starts_with(L"的"))
                        raw.erase(0, 1);
                    filesOnly = true;
                    break;
                }
            if (raw == L"最近" && filesOnly) {
                raw.clear();
                projects = true;
            }
        }
        auto q = compact(raw);
        static const set<wstring> formats = {L"psd", L"blend", L"c4d", L"aep", L"prproj", L"ai",
                                             L"fbx", L"glb",   L"fig", L"drp", L"sln",    L"sketch"};
        bool byExt = filesOnly && formats.contains(q);
        static const map<wstring, set<wstring>> groups = {
            {L"图片", {L"jpg", L"jpeg", L"png", L"webp", L"svg", L"bmp", L"gif", L"heic"}},
            {L"视频", {L"mp4", L"mov", L"mkv", L"avi", L"webm"}},
            {L"设计文件", {L"psd", L"ai", L"fig", L"sketch", L"svg", L"indd"}},
            {L"动画工程", {L"blend", L"c4d", L"aep", L"prproj", L"drp", L"fbx", L"glb"}}};
        bool grouped = filesOnly && groups.contains(q);
        auto band = timeBand();
        SYSTEMTIME currentDate = {};
        GetLocalTime(&currentDate);
        auto first = library::today() - (currentDate.wDayOfWeek + 6) % 7;
        auto today = library::today();
        auto accept = [&](const wstring &path, bool dir) {
            if (inText)
                return !q.empty() && textFiles.contains(path) &&
                       textFiles.at(path).find(lower(raw)) != wstring::npos;
            if (week &&
                (!modified.contains(path) || modified.at(path) >= first || modified.at(path) < first - 7))
                return false;
            if (!projects && !byExt && age < 0 && !grouped && !week)
                return true;
            if (dir)
                return false;
            if (age >= 0 && (!modified.contains(path) || today - modified.at(path) != age))
                return false;
            auto ext = lower(fs::path(path).extension().wstring());
            if (!ext.empty())
                ext.erase(0, 1);
            if (grouped)
                return groups.at(q).contains(ext);
            return (!byExt || ext == q) && (!projects || formats.contains(ext));
        };
        if (systemOnly)
            for (auto &[k, cmd] : commands)
                if (!broken.contains(k) && cat.apps.contains(k) && compact(cmd).starts_with(q))
                    rows.emplace_back(compact(cmd) == q ? 300 : 113, k);
        auto mixed = Term(raw).full;
        // Terms are keyed by display name, not app ID. A renamed app cannot inherit
        // the previous category. The normal idle paths also drop this cache.
        const size_t budget = clamp<size_t>(cat.apps.size() + aliases.size() + 2048, 9000, 32768);
        if (terms.size() > budget)
            terms.clear();
        auto termFor = [&](const wstring &name) -> Term & {
            return terms.try_emplace(name, name).first->second;
        };
        const auto shortcut = Term::shortcutFor(q), mixedShortcut = Term::shortcutFor(mixed);
        const bool rankBoth = mixed != q && !mixed.empty();
        auto rank = [&](const Term &term) {
            int score = term.score(q, shortcut);
            if (rankBoth)
                score = max(score, term.score(mixed, mixedShortcut) - 2);
            return score;
        };
        auto score = [&](const wstring &name) { return rank(termFor(name)); };
        set<wstring> approximate;
        bool confident = false;

        if (!systemOnly && !filesOnly) {
            // A category depends on the label and the query, not on each app.
            array<bool, size(library::categoryLabels)> matches{};
            bool testCategory = false;
            const bool ascii = category && all_of(q.begin(), q.end(), [](auto c) { return c < 128; });
            for (size_t i = 0; i < matches.size(); ++i) {
                const wstring tag = library::categoryLabels[i];
                auto name = compact(tag);
                matches[i] = category ? (q.empty() || name.find(q) != wstring::npos ||
                                         (ascii && score(tag) >= 74) || (q == L"3d" && tag == L"三维与动画"))
                                      : q.size() >= 2 && q == name;
                testCategory |= matches[i];
            }
            if (!category || testCategory) {
                // All three containers have the same key order. Walk the sparse lists once.
                auto excluded = broken.begin();
                auto alias = aliases.begin();
                const wchar_t *boost = q == L"ps"   ? L"photoshop"
                                       : q == L"ae" ? L"after effects"
                                       : q == L"pr" ? L"premiere pro"
                                       : q == L"bl" ? L"blender"
                                                    : nullptr;
                for (const auto &[k, a] : cat.apps) {
                    while (excluded != broken.end() && *excluded < k)
                        ++excluded;
                    if (excluded != broken.end() && *excluded == k)
                        continue;
                    auto &term = termFor(a.name);
                    if (testCategory && term.categoryId == UINT_MAX)
                        term.categoryId = library::categoryId(a.name);
                    if (category) {
                        if (matches[term.categoryId])
                            rows.emplace_back(95, k);
                        continue;
                    }
                    int n = rank(term);
                    if (boost && n && lower(a.name).find(boost) != wstring::npos)
                        n = max(n, 151);
                    if (n && rankTime && hours.contains(k))
                        n += min(11, hours[k][band] * 2);
                    while (alias != aliases.end() && alias->first < k)
                        ++alias;
                    if (alias != aliases.end() && alias->first == k) {
                        auto &name = alias->second;
                        n = max(n, compact(name) == q && !q.empty() ? 160 : score(name));
                    }
                    if (n >= 81)
                        confident = true;
                    if (n == 48 || n == 64)
                        approximate.insert(k);
                    if (!n && testCategory && matches[term.categoryId])
                        n = 40;
                    if (n)
                        rows.emplace_back(n + (usage.contains(k) ? min(14, int(log2(usage.at(k) + 1) * 4)) : 0),
                                          k);
                }
            }
        }
        if (confident)
            erase_if(rows, [&](auto &row) { return approximate.contains(row.second); });
        if (!category && !systemOnly && !filesOnly)
            for (auto &[k, g] : cat.groups) {
                int n = score(g.name);
                if (n)
                    rows.emplace_back(n + 2, k);
            }
        auto add = [&](int n, Extra e) {
            if (n <= 0)
                return;
            auto key = L"\x1f" + to_wstring(extra.size());
            extra.emplace(key, move(e));
            rows.emplace_back(n, key);
        };
        {
            if (systemOnly && (q.empty() || q == L"截图"))
                add(175, {L"截图", L"系统工具", L"ms-screenclip:", 0xe722});
            auto answer = Calculator{query}.solve();
            if (!category && !systemOnly && !filesOnly && !answer.empty())
                add(200, {answer, L"计算结果 · 回车复制", L"", 0xe8ef});
            if (!category && !filesOnly)
                for (auto &[name, page] : map<wstring, wstring>{{L"显示设置", L"display"},
                                                                {L"蓝牙", L"bluetooth"},
                                                                {L"声音设置", L"sound"},
                                                                {L"网络和 Internet", L"network"},
                                                                {L"个性化", L"personalization"},
                                                                {L"Windows 更新", L"windowsupdate"},
                                                                {L"已安装的应用", L"appsfeatures"},
                                                                {L"系统设置", L""},
                                                                {L"鼠标设置", L"mousetouchpad"}, {L"任务栏", L"taskbar"}, {L"存储",L"storagesense"}, {L"通知",L"notifications"},
                                                                {L"电源和电池", L"powersleep"}})
                    add(systemOnly && q.empty() ? 88 : score(name) - 10,
                        {name, L"系统设置", L"ms-settings:" + page, 0xe713});
            if (!category && !systemOnly && (filesOnly || q.size() >= 2)) {
                set<wstring> included;
                for (auto &path : recentFiles) {
                    if (!accept(path, false))
                        continue;
                    auto name = fs::path(path).filename().wstring();
                    included.insert(lower(path));
                    add(byExt || grouped || inText || q.empty() ? 100 : score(name) - 13,
                        {name, L"最近打开", path, 0xe823});
                }
                for (auto &[file, dir] : files) {
                    if (!accept(file, dir) || !included.insert(lower(file)).second)
                        continue;
                    auto name = fs::path(file).filename().wstring();
                    add(projects
                            ? (modified.contains(file) ? int(max(1LL, 75 - (today - modified.at(file)))) : 1)
                        : grouped && modified.contains(file) ? int(max(1LL, 85 - (today - modified.at(file))))
                        : byExt || grouped || inText || q.empty() ? 45
                                                                  : score(name) - 29,
                        {name, dir ? L"文件夹" : L"本地文件", file, wchar_t(dir ? 0xe8b7 : 0xe8a5)});
                }
            }
        }
        stable_sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.first > b.first; });
        Keys keys;
        keys.reserve(rows.size());
        for (auto &[n, k] : rows)
            keys.push_back(move(k));
        if (projects && keys.size() > 32)
            keys.resize(32);
        return keys;
    }
};
} // namespace lookup
