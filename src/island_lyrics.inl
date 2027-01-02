playing::MusicOptions music;
Motion compactWords;
vector<WordsAt> wordTiming;
double lookupAt = 0, lyricDuration = 0;
bool plainText = false, remoteText = false, manualText = false, instrumental = false;
uint64_t lyricGeneration = 0, workerGeneration = 0;
future<LyricResult> lookupJob;
shared_ptr<atomic_bool> cancelLookup;
struct CachedLyrics {
    wstring key;
    playing::SongText text;
};
vector<CachedLyrics> cache;
wstring workerKey;
shared_ptr<playing::SongText> workerText;
map<wstring, fs::path> picked;
wstring songKey() const {
    return track.source + L"\n" + track.title + L"\n" + track.artist + L"\n" + track.album;
}
bool hasClock() const {
    return !plainText && (track.duration > 0 || (track.fraction >= 0 && lyricDuration > 0));
}
double linePosition(double at) const {
    return (track.duration > 0 ? elapsed(at) : track.fraction * lyricDuration) + music.offset * .001;
}
void stopLookup() {
    ++lyricGeneration;
    lookupAt = 0;
    if (cancelLookup)
        cancelLookup->store(true);
}
void resetLyrics(double at) {
    stopLookup();
    lyrics.clear();
    wordTiming.clear();
    lyricIndex = -1;
    lyricDuration = 0;
    instrumental = plainText = remoteText = manualText = false;
    go(compactWords, 0, at, .3f);
    go(lyricsOpen, 0, at, .32f);
}
void queueLyrics(double at) {
    if (track.available && !track.title.empty() && options[Options::Media])
        lookupAt = at + .42;
}
void applyLyrics(LyricResult result, double at, bool manual = false) {
    stopLookup();
    lyrics = move(result.lines);
    wordTiming = move(result.detail);
    lyricDuration = result.duration;
    plainText = result.plain;
    instrumental = result.instrumental;
    remoteText = result.online;
    manualText = manual;
    lyricIndex = -1;
    lyricFade.set(1);
    if (!lyrics.empty())
        go(lyricsOpen, 1, at, .32f);
    dirty = true;
}
void updateMusic(const playing::MusicOptions &next, double at) {
    bool changed = music.online != next.online;
    music = next;
    if (source)
        source->configure(music, options[Options::Media]);
    if (!music.online)
        cache.clear();
    if (changed && !manualText) {
        if (remoteText)
            resetLyrics(at);
        else
            stopLookup();
        if (lyrics.empty())
            queueLyrics(at);
    }
    dirty = true;
}
void pumpLyrics(double at) {
    if (lookupJob.valid()) {
        if (lookupJob.wait_for(chrono::seconds(0)) != future_status::ready)
            return;
        try {
            auto result = lookupJob.get();
            if (workerGeneration == lyricGeneration && track.available && options[Options::Media]) {
                if (result.online && workerText && music.online) {
                    size_t total = workerText->plain.size() + workerText->synced.size();
                    for (auto &c : cache)
                        total += c.text.plain.size() + c.text.synced.size();
                    while (!cache.empty() && (cache.size() >= 24 || total > 3145728)) {
                        total -= cache.front().text.plain.size() + cache.front().text.synced.size();
                        cache.erase(cache.begin());
                    }
                    if (workerText->instrumental || !result.lines.empty())
                        cache.push_back({workerKey, move(*workerText)});
                }
                if (!result.online || music.online)
                    applyLyrics(move(result), at);
            }
        } catch (...) {
        }
        workerText.reset();
    }
    if (!visible || !lookupAt || at < lookupAt || !track.available || !options[Options::Media])
        return;
    lookupAt = 0;
    auto key = songKey();
    auto file = localSong(track, dataDir.empty() ? fs::path{} : dataDir / L"Lyrics");
    if (picked.contains(key))
        file = picked.at(key);
    bool online = music.online;
    if (file.empty() && !online)
        return;
    workerKey = key + L"\n" + to_wstring(int(track.duration));
    workerGeneration = lyricGeneration;
    cancelLookup = make_shared<atomic_bool>(false);
    workerText = make_shared<playing::SongText>();
    bool hit = false;
    if (online)
        for (auto &c : cache)
            if (c.key == workerKey) {
                *workerText = c.text;
                hit = true;
                break;
            }
    playing::Track request;
    request.title = track.title;
    request.artist = track.artist;
    request.album = track.album;
    request.duration = track.duration;
    request.source = track.source;
    try {
        packaged_task<LyricResult()> worker(
            [file, online, hit, request, cancel = cancelLookup, text = workerText] {
                if (!file.empty()) {
                    auto local = localLyrics(file);
                    if (!local.lines.empty())
                        return local;
                }
                if (!online || cancel->load())
                    return LyricResult{};
                if (!hit)
                    *text = playing::findLyrics(request);
                return textLyrics(*text);
            });
        lookupJob = worker.get_future();
        thread(move(worker)).detach();
    } catch (...) {
    }
}
void paintLine(Renderer &r, float y, float width, int size, float alpha, UINT tint, double at,
               float origin = cx) {
    if (alpha <= .001f || lyricIndex < 0 || lyricIndex >= int(lyrics.size()))
        return;
    const auto &line = lyrics[lyricIndex].second;
    if (line.empty())
        return;
    if (!music.word || !hasClock() || reduced || lyricIndex >= int(wordTiming.size()) ||
        wordTiming[lyricIndex].starts.empty()) {
        r.caption(line, origin, y, width, size, alpha, 560, tint);
        return;
    }
    auto &stamps = wordTiming[lyricIndex].starts;
    auto pos = linePosition(at);
    auto next = upper_bound(stamps.begin(), stamps.end(), pos, [](double t, auto &v) { return t < v.first; });
    r.caption(line, origin, y, width, size, alpha * .6f, 560);
    if (next == stamps.begin())
        return;
    auto wordStart = prev(next);
    auto l = r.layout(line, int(width), size * 2, size, 560);
    auto x = [&](UINT32 i) {
        DWRITE_HIT_TEST_METRICS metrics{};
        float left = 0, top = 0;
        l->HitTestTextPosition(min(i, UINT32(line.size())), FALSE, &left, &top, &metrics);
        return left;
    };
    float begin = x(wordStart->second);
    float end = x(next == stamps.end() ? UINT32(line.size()) : next->second);
    double until = next == stamps.end() ? wordStart->first + .38 : next->first;
    float edge = lerp(begin, end, clamp1(float((pos - wordStart->first) / max(.01, until - wordStart->first))));
    if (edge <= 0)
        return;
    float left = origin - int(width) * .5f;
    r.dc->PushAxisAlignedClip(RectF(left, y - size, left + edge, y + size), D2D1_ANTIALIAS_MODE_ALIASED);
    r.caption(line, origin, y, width, size, alpha, 560, tint);
    r.dc->PopAxisAlignedClip();
}
