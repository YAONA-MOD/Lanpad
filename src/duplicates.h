// Included inside library. All shell, file and package queries run on discovery workers.
// Keep original targets and arguments for launching and for reversible overrides.
namespace duplicate {
wstring installerTarget(const wstring &link, const wstring &exe) {
    if (exe.find(L"\\windows\\installer\\") == wstring::npos &&
        !fs::path(exe).filename().wstring().starts_with(L"newshortcut"))
        return exe;
    wchar_t product[39]{}, feature[256]{}, component[39]{}, path[MAX_PATH + 1]{};
    DWORD size = DWORD(std::size(path));
    if (MsiGetShortcutTargetW(link.c_str(), product, feature, component) == ERROR_SUCCESS &&
        MsiGetComponentPathW(product, component, path, &size) == INSTALLSTATE_LOCAL && !PathIsUNCW(path) &&
        lower(path).ends_with(L".exe"))
        return lower(path);
    return exe;
}
wstring launchId(const wstring &id, const wstring &exe) {
    auto tab = id.find(L'\t');
    if (exe.empty() || !id.starts_with(L"exe:") || tab == wstring::npos)
        return id;
    auto args = id.substr(tab + 1);
    auto file = fs::path(exe).filename().wstring();
    // Only known, standalone origin markers. Never strip a profile, a document or a subcommand.
    if ((file == L"chrome.exe" && (args == L"--source-shortcut-location=start-menu" ||
                                   args == L"--source-shortcut-location=desktop")) ||
        (file == L"mumunxmain.exe" && args == L"--from-shortcut") ||
        (file == L"jianyingpro.exe" && (args == L"--src1" || args == L"--src3")))
        return id.substr(0, tab + 1);
    return id;
}
bool support(const wstring &file) {
    static const set<wstring> tools = {
        L"acrobatinfo.exe",     L"skypeserver.exe",        L"msoadfsb.exe",
        L"msoasb.exe",          L"msoxmled.exe",           L"ose.exe",
        L"vboxnetdhcp.exe",     L"venvwlauncher.exe",      L"venvlauncher.exe",
        L"ie_to_edge_stub.exe", L"nvoawrappercache.exe",   L"nvfvsdksvc_x64.exe",
        L"ace-service64.exe",   L"pcyybcontextmenuapp.exe"};
    return tools.contains(file);
}
bool sameBinary(const fs::path &a, const fs::path &b) {
    constexpr DWORD omit = FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT |
                           FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN |
                           FILE_ATTRIBUTE_DIRECTORY;
    if (PathIsUNCW(a.c_str()) || PathIsUNCW(b.c_str()) || (GetFileAttributesW(a.c_str()) & omit) ||
        (GetFileAttributesW(b.c_str()) & omit))
        return false;
    error_code ec;
    if (fs::equivalent(a, b, ec) && !ec)
        return true;
    auto size = fs::file_size(a, ec);
    if (ec || !size || size > 8 * 1024 * 1024 || fs::file_size(b, ec) != size || ec)
        return false;
    ifstream x(a, ios::binary), y(b, ios::binary);
    char left[16384], right[16384];
    while (size) {
        auto n = min<uintmax_t>(size, sizeof(left));
        if (!x.read(left, n) || !y.read(right, n) || memcmp(left, right, n) != 0)
            return false;
        size -= n;
    }
    return true;
}
// Only compare auto-discovered files with explicit, argument-free shortcuts of the same filename.
wstring matchDrive(const Targets &known, const wstring &path) {
    fs::path p(lower(path));
    auto name = p.filename().wstring();
    auto it = known.find(name);
    if (it == known.end())
        return {};
    for (auto &[key, exe] : it->second) {
        fs::path other(exe);
        auto parent = p.parent_path(), alt = other.parent_path();
        if (name == L"epicgameslauncher.exe" && parent.parent_path() == alt.parent_path() &&
            parent.filename() == L"win32" && alt.filename() == L"win64")
            return key;
        if (sameBinary(p, other))
            return key;
    }
    return {};
}
wstring baseName(wstring name) {
    auto pos = name.rfind(L" (");
    if (pos != wstring::npos && name.ends_with(L")") && name.size() > pos + 3 &&
        name.find_first_not_of(L"0123456789", pos + 2) == name.size() - 1 && name.size() - pos <= 6)
        name.resize(pos);
    return name;
}
wstring packageVersion(const wstring &appId) {
    auto family = appId.substr(0, appId.find(L'!'));
    UINT32 count = 0, len = 0;
    if (GetPackagesByPackageFamily(family.c_str(), &count, nullptr, &len, nullptr) !=
            ERROR_INSUFFICIENT_BUFFER ||
        count != 1 || !len || len > 2048)
        return {};
    vector<wchar_t> buf(len);
    PWSTR full = nullptr;
    if (GetPackagesByPackageFamily(family.c_str(), &count, &full, &len, buf.data()) != ERROR_SUCCESS ||
        count != 1 || !full)
        return {};
    auto fields = split(full, L'_');
    return fields.size() >= 2 ? fields[1] : L"";
}
wstring version(const App &a, const wstring &exe) {
    if (a.packaged)
        return packageVersion(a.target);
    if (exe.empty() || PathIsUNCW(exe.c_str()))
        return {};
    auto v = versionField(exe, L"ProductVersion");
    auto end = v.find_first_not_of(L"0123456789.,");
    if (end != wstring::npos)
        v.resize(end);
    replace(v.begin(), v.end(), L',', L'.');
    return v.find(L'.') != wstring::npos && v.size() < 28 ? v : L"";
}
} // namespace duplicate
