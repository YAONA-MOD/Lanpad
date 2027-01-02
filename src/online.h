#pragma once
#include <winhttp.h>
#include <atomic>
#include <future>
#include <ctime>
#pragma comment(lib, "winhttp.lib")
namespace release {
constexpr wchar_t server[] = L"lanpad.yhclai.cn";
constexpr wchar_t channel[] = L"/updates/windows-x64/v3/stable.bin";
constexpr size_t limit = 64 * 1024 * 1024;
struct Info {
    DWORD version = 0, size = 0;
    string digest;
    Keys notes;
};
wstring label(DWORD v) {
    return to_wstring(v / 10000) + L"." + to_wstring(v / 100 % 100) + L"." + to_wstring(v % 100);
}
wstring package(DWORD v) { return L"/updates/windows-x64/v3/Lanpad-" + label(v) + L".lpu"; }
string hashOf(const Bytes &data) {
    BYTE out[32]{};
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return {};
    auto hr =
        BCryptHash(alg, nullptr, 0, const_cast<PUCHAR>(data.data()), ULONG(data.size()), out, sizeof(out));
    BCryptCloseAlgorithmProvider(alg, 0);
    if (hr < 0)
        return {};
    string hex;
    for (auto byte : out) {
        constexpr char digits[] = "0123456789abcdef";
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    return hex;
}
Info parse(const Bytes &data) {
    if (data.size() > 8192 || !authentic(data) || memcmp(data.data(), "LANFEED1\n", 9))
        return {};
    auto fields = split(wide(string((const char *)data.data(), data.size() - 64)), L'\n');
    if (fields.size() < 5 || fields.size() > 7)
        return {};
    for (int i : {1, 2})
        if (fields[i].empty() || fields[i].size() > 8 ||
            fields[i].find_first_not_of(L"0123456789") != wstring::npos)
            return {};
    Info info;
    info.version = _wtoi(fields[1].c_str());
    info.size = _wtoi(fields[2].c_str());
    info.digest = utf8(fields[3]);
    if (!info.version || info.size < 80 || info.size > limit || info.digest.size() != 64 ||
        info.digest.find_first_not_of("0123456789abcdef") != string::npos)
        return {};
    for (size_t i = 4; i < fields.size(); i++) {
        if (fields[i].empty() || fields[i].size() > 75 || fields[i].find_first_of(L"\r\t") != wstring::npos)
            return {};
        info.notes.push_back(fields[i]);
    }
    return info;
}
struct Http {
    HINTERNET h;
    ~Http() {
        if (h)
            WinHttpCloseHandle(h);
    }
};
struct Transfer {
    atomic<DWORD> received{0};
    atomic<bool> cancel{false};
};
Bytes fetchHost(const wchar_t *domain, const wstring &path, size_t maxBytes, Transfer &state, IProgressDialog *progress = nullptr,
                bool githubAsset = false) {
    Http session{WinHttpOpen(L"Lanpad/Windows", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                             WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h || !WinHttpSetTimeouts(session.h, 5000, 8000, 8000, 12000))
        return {};
    Http host{WinHttpConnect(session.h, domain, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!host.h)
        return {};
    Http req{WinHttpOpenRequest(host.h, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
    // Only the pinned USB/IP release may follow GitHub's HTTPS asset redirect.
    if (githubAsset && wcscmp(domain, L"github.com") != 0)
        return {};
    DWORD redirects = githubAsset ? WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP
                                  : WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD cookies = WINHTTP_DISABLE_COOKIES;
    if (!req.h || !WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSetOption(req.h, WINHTTP_OPTION_DISABLE_FEATURE, &cookies, sizeof(cookies)) ||
        !WinHttpSendRequest(req.h, L"Cache-Control: no-cache\r\n", DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0) ||
        !WinHttpReceiveResponse(req.h, nullptr))
        return {};
    DWORD code = 0, len = sizeof(code);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code,
                             &len, nullptr) ||
        code != 200)
        return {};
    Bytes out;
    DWORD length = 0;
    len = sizeof(length);
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            nullptr, &length, &len, nullptr)) {
        if (length > maxBytes)
            return {};
        out.reserve(length);
    }
    BYTE block[32768];
    auto start = GetTickCount64();
    while (!state.cancel && GetTickCount64() - start < 120000) {
        DWORD got = 0;
        if (!WinHttpReadData(req.h, block, sizeof(block), &got) || out.size() + got > maxBytes)
            return {};
        if (!got)
            return out;
        out.insert(out.end(), block, block + got);
        state.received = DWORD(out.size());
        if (progress) {
            if (progress->HasUserCancelled()) {
                state.cancel = true;
                return {};
            }
            progress->SetProgress64(out.size(), maxBytes);
        }
    }
    return {};
}
Bytes fetch(const wstring &path, size_t maxBytes, Transfer &state) {
    return fetchHost(server, path, maxBytes, state);
}
bool matches(const Info &info, const Bytes &bytes) {
    return info.version && bytes.size() == info.size && hashOf(bytes) == info.digest &&
           verify(bytes) == info.version;
}
bool savePackage(const fs::path &dir, const Info &info, const Bytes &bytes) {
    if (info.version <= current || !matches(info, bytes))
        return false;
    error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
        return false;
    auto temp = dir / L"online.part";
    ofstream out(temp, ios::binary | ios::trunc);
    out.write((const char *)bytes.data(), bytes.size());
    out.close();
    if (out.good() && MoveFileExW(temp.c_str(), (dir / L"online.lpu").c_str(),
                                  MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING))
        return true;
    fs::remove(temp, ec);
    return false;
}
struct Result {
    Info info;
    wstring error;
};
Result transfer(Info target, Transfer &state, fs::path dir) {
    try {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        if (!target.version) {
            auto bytes = fetch(channel, 8192, state);
            if (bytes.empty())
                return {{}, L"无法连接更新服务器，请检查网络后重试"};
            auto info = parse(bytes);
            if (!info.version)
                return {{}, L"更新信息未通过校验"};
            return {info, {}};
        }
        auto bytes = fetch(package(target.version), target.size, state);
        if (state.cancel)
            return {{}, L"已取消下载"};
        if (bytes.empty())
            return {{}, L"下载失败，请检查网络后重试"};
        if (!matches(target, bytes))
            return {{}, L"更新包校验失败，已停止安装"};
        if (!savePackage(dir, target, bytes))
            return {{}, L"无法写入更新，请检查安装目录权限"};
        return {target, {}};
    } catch (...) {
        return {{}, L"更新暂时不可用，请稍后重试"};
    }
}
struct Preferences {
    bool enabled = true;
    DWORD skipped = 0, notified = 0, postponed = 0;
    long long remindAt = 0;
    bool prompt(DWORD version, long long stamp) const {
        return enabled && version > current && skipped != version && notified != version &&
               (stamp >= remindAt || (postponed && version > postponed));
    }
    void load() {
        auto v = lines(dataDir / L"updates.ini");
        if (v.size() != 3 && v.size() != 5)
            return;
        enabled = v[0] != L"0";
        skipped = _wtoi(v[1].c_str());
        remindAt = _wtoi64(v[2].c_str());
        notified = v.size() == 5 ? _wtoi(v[3].c_str()) : 0;
        postponed = v.size() == 5 ? _wtoi(v[4].c_str()) : 0;
    }
    bool save() const {
        return atomicWrite(dataDir / L"updates.ini",
                           to_wstring(enabled) + L"\n" + to_wstring(skipped) + L"\n" + to_wstring(remindAt) +
                               L"\n" + to_wstring(notified) + L"\n" + to_wstring(postponed) + L"\n");
    }
};
} // namespace release
