#pragma once
#include <cwctype>
#include <sstream>
#include <string>
#include <array>
namespace playing {
enum Player { Other, QQ, Cloud, Kugou, Bodian, Soda, Kuwo, Spotify, Apple, Local, Web, PlayerCount };
inline constexpr std::array<const wchar_t *, PlayerCount> names{
    L"自动选择", L"QQ 音乐", L"网易云音乐",  L"酷狗音乐",   L"波点音乐", L"汽水音乐",
    L"酷我音乐", L"Spotify", L"Apple Music", L"本地播放器", L"浏览器"};
inline Player identify(std::wstring id) {
    for (auto &c : id)
        c = towlower(c);
    auto has = [&](const wchar_t *s) { return id.find(s) != std::wstring::npos; };
    if (has(L"chrome") || has(L"msedge") || has(L"firefox") || has(L"brave") || has(L"opera") ||
        has(L"browser"))
        return Web;
    if (has(L"qqmusic") || has(L"qq music") || has(L"qq音乐"))
        return QQ;
    if (has(L"cloudmusic") || has(L"neteasemusic") || has(L"netease.cloud") || has(L"网易云") ||
        has(L"betterncm") || has(L"inflink"))
        return Cloud;
    if (has(L"kugou") || has(L"酷狗"))
        return Kugou;
    if (has(L"bodian") || has(L"波点"))
        return Bodian;
    if (has(L"sodamusic") || has(L"qishui") || has(L"汽水") || has(L"soda music") || has(L"com.bytedance.soda"))
        return Soda;
    if (has(L"kuwo") || has(L"kwmusic") || has(L"酷我"))
        return Kuwo;
    if (has(L"spotify"))
        return Spotify;
    if (has(L"applemusic") || has(L"itunes"))
        return Apple;
    if (has(L"zunemusic") || has(L"foobar2000") || has(L"musicbee") || has(L"wmplayer") || has(L"aimp"))
        return Local;
    return Other;
}
struct MusicOptions {
    int preferred = 0, offset = 0;
    bool musicFirst = true, web = true, bridge = true, online = false, compact = true, word = true,
         translation = true;
    std::wstring save() const {
        std::wostringstream s;
        s << preferred << L' ' << offset << L' ' << musicFirst << L' ' << web << L' ' << bridge << L' '
          << online << L' ' << compact << L' ' << word << L' ' << translation << L'\n';
        return s.str();
    }
    void load(const std::wstring &value) {
        MusicOptions o;
        std::wistringstream s(value);
        if (s >> o.preferred >> o.offset >> o.musicFirst >> o.web >> o.bridge >> o.online >> o.compact >>
                o.word >> o.translation &&
            o.preferred >= 0 && o.preferred < PlayerCount && o.offset >= -5000 && o.offset <= 5000)
            *this = o;
    }
    bool operator==(const MusicOptions &) const = default;
};
inline int score(Player id, bool playing, bool current, bool retained, const MusicOptions &opt) {
    if (id == Web && !opt.web)
        return -1;
    // Never let an idle pinned app displace a playing session.
    return (playing ? 1000 : 0) + (id != Other && opt.preferred == id ? 400 : 0) +
           (opt.musicFirst && id > Other && id < Web ? 100 : 0) + (current ? 12 : 0) + (retained ? 6 : 0);
}
} // namespace playing
