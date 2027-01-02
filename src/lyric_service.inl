// Online lookup is opt-in, text-only and restricted to the LRCLIB API. No
// account, playback URL, local path, or client identifier is included.
namespace playing {
static std::string lyricBytes(const std::wstring &s) {
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string value(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), value.data(), n, nullptr, nullptr);
    return value;
}
static std::wstring normalize(std::wstring text) {
    CharLowerBuffW(text.data(), DWORD(text.size()));
    std::erase_if(text, [](wchar_t ch) { return iswspace(ch) || wcschr(L"·-_,，、/&()（）.。'’", ch); });
    return text;
}
SongText matchLyrics(const std::wstring &json, const Track &song) {
    using namespace winrt::Windows::Data::Json;
    SongText best;
    auto name = normalize(song.title), artist = normalize(song.artist);
    if (name.empty() || artist.empty() || json.size() > 1048576)
        return {};
    JsonArray rows{nullptr};
    if (!JsonArray::TryParse(json, rows))
        return {};
    int highest = 0;
    bool conflict = false;
    for (unsigned i = 0; i < std::min(30u, rows.Size()); ++i)
        try {
            auto item = rows.GetObjectAt(i);
            if (normalize(field(item.GetNamedString(L"trackName", L""))) != name ||
                normalize(field(item.GetNamedString(L"artistName", L""))) != artist)
                continue;
            double length = item.GetNamedNumber(L"duration", 0);
            if (!std::isfinite(length) || length <= 0 || length > 86400)
                continue;
            if (song.duration > 0 && std::abs(length - song.duration) > 2.1)
                continue;
            bool exactAlbum = !song.album.empty() &&
                              normalize(field(item.GetNamedString(L"albumName", L""))) == normalize(song.album);
            auto optionalText = [&](const wchar_t *key) {
                if (!item.HasKey(key))
                    return std::string{};
                auto value = item.Lookup(key);
                if (value.ValueType() != JsonValueType::String)
                    return std::string{};
                return lyricBytes(value.GetString().c_str());
            };
            auto lrc = optionalText(L"syncedLyrics");
            auto plain = optionalText(L"plainLyrics");
            bool instrumental = item.GetNamedBoolean(L"instrumental", false);
            if (lrc.size() > 524288 || plain.size() > 524288 || (!instrumental && lrc.empty() && plain.empty()))
                continue;
            int weight =
                1 + (exactAlbum ? 8 : 0) + (song.duration > 0 && std::abs(length - song.duration) < 1 ? 4 : 0);
            if (weight == highest && std::abs(best.duration - length) > 2.1)
                conflict = true;
            if (weight < highest || (weight == highest && (conflict || !best.synced.empty() || lrc.empty())))
                continue;
            if (weight > highest)
                conflict = false;
            highest = weight;
            best = {std::move(lrc), std::move(plain), length, instrumental};
        } catch (...) {
        }
    return conflict ? SongText{} : best;
}
static std::wstring escaped(const std::wstring &s) {
    std::wstring out;
    const wchar_t *hex = L"0123456789ABCDEF";
    for (unsigned char c : lyricBytes(s)) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '.' || c == '_')
            out += wchar_t(c);
        else {
            out += L'%';
            out += hex[c / 16];
            out += hex[c % 16];
        }
    }
    return out;
}
SongText findLyrics(const Track &song) {
    auto kind = identify(song.source);
    if (kind == Other || kind == Web || song.title.empty() || song.artist.empty() || song.title.size() > 160 ||
        song.artist.size() > 140 || song.title.find_first_of(L"\\/:") != song.title.npos ||
        song.artist.find_first_of(L"\\/") != song.artist.npos)
        return {};
    preview::Apartment apartment;
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    Handle api(WinHttpOpen(L"Lanpad/10.3.0 (https://github.com/YAONA-MOD/Lanpad)",
                           WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS,
                           0),
               WinHttpCloseHandle);
    if (!api || !WinHttpSetTimeouts(api.get(), 3000, 3000, 3500, 4500))
        return {};
    Handle conn(WinHttpConnect(api.get(), L"lrclib.net", INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!conn)
        return {};
    auto path = L"/api/search?track_name=" + escaped(song.title) + L"&artist_name=" + escaped(song.artist);
    Handle req(WinHttpOpenRequest(conn.get(), L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                  WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE),
               WinHttpCloseHandle);
    DWORD flags = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    if (!req || !WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &flags, sizeof(flags)) ||
        !WinHttpSendRequest(req.get(), L"Accept: application/json\r\n", DWORD(-1), nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(req.get(), nullptr))
        return {};
    DWORD status = 0, n = sizeof(status);
    if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                             &n, nullptr) ||
        status != 200)
        return {};
    std::string response;
    for (;;) {
        char bytes[16384];
        DWORD got = 0;
        if (!WinHttpReadData(req.get(), bytes, sizeof(bytes), &got))
            return {};
        if (!got)
            break;
        if (response.size() + got > 1048576)
            return {};
        response.append(bytes, got);
    }
    return matchLyrics(winrt::to_hstring(response).c_str(), song);
}
} // namespace playing
