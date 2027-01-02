// All completion and selection state belongs to the island thread. The worker
// owns its arguments and never posts to an HWND that may have been reused.
struct WordsAt {
    vector<pair<double, UINT32>> starts;
    wstring translation;
};
struct LyricResult {
    Lyrics lines;
    vector<WordsAt> detail;
    double duration = 0;
    bool online = false, plain = false, instrumental = false;
};
inline LyricResult timedLyrics(const string &bytes) {
    LyricResult out;
    int offset = 0;
    auto raw = parseLyrics(bytes, &offset, &out.duration);
    for (auto &[time, text] : raw) {
        WordsAt detail;
        wstring visible;
        for (size_t i = 0; i < text.size() && visible.size() < 180;) {
            if (text[i] == L'<') {
                size_t end = text.find(L'>', i + 1);
                if (end != wstring::npos && end - i <= 16) {
                    auto token = text.substr(i + 1, end - i - 1);
                    int m = 0, n = 0;
                    double s = 0;
                    if (token.find_first_not_of(L"0123456789:.") == wstring::npos &&
                        swscanf_s(token.c_str(), L"%d:%lf%n", &m, &s, &n) == 2 && n == int(token.size()) &&
                        m >= 0 && m < 10000 && s >= 0 && s < 60) {
                        double when = m * 60. + s - offset * .001;
                        if (detail.starts.empty() || when >= detail.starts.back().first)
                            detail.starts.emplace_back(when, UINT32(visible.size()));
                        i = end + 1;
                        continue;
                    }
                }
            }
            visible += text[i++];
        }
        if (!out.lines.empty() && time == out.lines.back().first && !out.lines.back().second.empty()) {
            if (visible != out.lines.back().second && out.detail.back().translation.empty())
                out.detail.back().translation = move(visible);
            continue;
        }
        out.lines.emplace_back(time, move(visible));
        out.detail.push_back(move(detail));
    }
    return out;
}
inline LyricResult localLyrics(const fs::path &path) {
    ifstream f(path, ios::binary | ios::ate);
    if (!f || f.tellg() <= 0 || f.tellg() > 524288)
        return {};
    string bytes(size_t(f.tellg()), 0);
    f.seekg(0);
    if (!f.read(bytes.data(), bytes.size()))
        return {};
    return timedLyrics(bytes);
}
inline fs::path localSong(const playing::Track &t, const fs::path &folder) {
    if (folder.empty() || t.title.empty() || t.artist.empty())
        return {};
    auto file = t.artist + L" - " + t.title;
    if (file.size() > 210 || file.find_first_of(L"\\/:*?\"<>|\r\n\t") != wstring::npos)
        return {};
    return folder / (file + L".lrc");
}
inline LyricResult textLyrics(const playing::SongText &song) {
    auto out = timedLyrics(song.synced);
    out.online = true;
    out.instrumental = song.instrumental;
    out.duration = song.duration;
    if (out.lines.empty() && !song.plain.empty()) {
        out.plain = true;
        wistringstream stream(wide(song.plain));
        for (wstring line; out.lines.size() < 2048 && getline(stream, line);) {
            if (line.ends_with(L'\r'))
                line.pop_back();
            if (!line.empty())
                out.lines.emplace_back(0, line.substr(0, 180));
        }
    }
    return out;
}
