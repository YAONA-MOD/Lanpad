// 只索引用户选择的本地工程目录，不跟随符号链接或云端占位文件。
bool projectRoot(const fs::path &base) {
    if (!base.is_absolute() || base == base.root_path() || PathIsUNCW(base.c_str()) ||
        GetDriveTypeW(base.root_path().c_str()) != DRIVE_FIXED)
        return false;
    auto attr = GetFileAttributesW(base.c_str());
    return (attr & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_SYSTEM));
}
void projectFiles(Result &out, const fs::path &base, bool content = false) {
    size_t budget = 4 * 1024 * 1024;
    if (!projectRoot(base))
        return;
    static const set<wstring> formats = {L".png",    L".jpg",
                                         L".jpeg",   L".webp",
                                         L".svg",    L".pdf",
                                         L".md",     L".txt",
                                         L".docx",   L".pptx",
                                         L".xlsx",   L".mp4",
                                         L".mov",    L".mp3",
                                         L".wav",    L".aep",
                                         L".psd",    L".ai",
                                         L".prproj", L".blend",
                                         L".c4d",    L".fbx",
                                         L".glb",    L".sln",
                                         L".slnx",   L".code-workspace",
                                         L".fig",    L".sketch",
                                         L".drp"};
    error_code ec;
    int count = 0;
    for (fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec && count < 5000; it.increment(ec), count++) {
        auto path = it->path();
        auto name = lower(path.filename().wstring());
        auto attr = GetFileAttributesW(path.c_str());
        if ((attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_HIDDEN |
                     FILE_ATTRIBUTE_SYSTEM)) ||
            name.starts_with(L".") || name == L"node_modules" || name == L"__pycache__") {
            it.disable_recursion_pending();
            continue;
        }
        if (it.depth() >= 4)
            it.disable_recursion_pending();
        bool dir = bool(attr & FILE_ATTRIBUTE_DIRECTORY);
        if (content && budget && !dir && (name.ends_with(L".txt") || name.ends_with(L".md"))) {
            ifstream input(path, ios::binary);
            string data(min<size_t>(budget, 65536), 0);
            if (input) {
                input.read(data.data(), data.size());
                data.resize(input.gcount());
                budget -= data.size();
                if (!data.empty() && data.find(char(0)) == string::npos)
                    out.textFiles[path.wstring()] = lower(wide(data));
            }
        }
        if (dir || formats.contains(lower(path.extension().wstring())))
            out.files.emplace_back(path.wstring(), dir);
    }
}
