// Use Windows' archive implementation only when the complete API for an
// operation is present. Never extract a path supplied by a preview.
struct Archive90 {
    HMODULE lib = LoadLibraryExW(L"archiveint.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    using ptr = void *;
    using Sink = intptr_t (*)(ptr, ptr, const void *, size_t);
#define API90(name, ret, ...)                                                                                \
    using name##Fn = ret (*)(__VA_ARGS__);                                                                   \
    name##Fn name = lib ? reinterpret_cast<name##Fn>(GetProcAddress(lib, "archive_" #name)) : nullptr;
#pragma warning(push)
#pragma warning(disable : 4191)
    API90(read_new, ptr)
    API90(read_support_format_zip, int, ptr)
    API90(read_support_format_7zip, int, ptr)
    API90(read_support_format_rar, int, ptr)
    API90(read_support_format_rar5, int, ptr)
    API90(read_open_filename_w, int, ptr, const wchar_t *, size_t)
    API90(read_next_header, int, ptr, ptr *)
    API90(entry_pathname_w, const wchar_t *, ptr)
    API90(read_data, intptr_t, ptr, ptr, size_t)
    API90(read_free, int, ptr)
    API90(write_new, ptr)
    API90(write_set_format_zip, int, ptr)
    API90(write_open, int, ptr, ptr, ptr, Sink, ptr)
    API90(write_header, int, ptr, ptr)
    API90(write_data, intptr_t, ptr, const void *, size_t)
    API90(write_close, int, ptr)
    API90(write_free, int, ptr)
    API90(entry_new, ptr)
    API90(entry_free, void, ptr)
    API90(entry_set_pathname_utf8, void, ptr, const char *)
    API90(write_set_format_option, int, ptr, const char *, const char *, const char *)
    API90(entry_set_size, void, ptr, int64_t)
    API90(entry_set_filetype, void, ptr, unsigned)
    API90(entry_set_perm, void, ptr, unsigned)
#pragma warning(pop)
#undef API90
    ptr reader = nullptr, writer = nullptr;
    ~Archive90() {
        if (reader)
            read_free(reader);
        if (writer)
            write_free(writer);
        if (lib)
            FreeLibrary(lib);
    }
    static intptr_t sink(ptr, ptr file, const void *bytes, size_t len) {
        DWORD n = 0;
        return len <= MAXDWORD && WriteFile(file, bytes, DWORD(len), &n, nullptr) && n == len ? intptr_t(n)
                                                                                              : -1;
    }
    bool pack(const std::vector<std::wstring> &paths, HANDLE file, std::atomic<int> *percent) {
        if (!write_new || !write_set_format_zip || !write_open || !write_header || !write_data ||
            !write_close || !write_free || !entry_new || !entry_free || !entry_set_pathname_utf8 ||
            !write_set_format_option ||
            !entry_set_size || !entry_set_filetype || !entry_set_perm)
            return false;
        writer = write_new();
        if (!writer || write_set_format_zip(writer) ||
            write_set_format_option(writer, "zip", "hdrcharset", "UTF-8") ||
            write_open(writer, file, nullptr, sink, nullptr))
            return false;
        std::vector<char> buffer(1024 * 128);
        std::vector<std::wstring> names;
        uint64_t total = 0, processed = 0;
        if (percent)
            for (const auto &entry : paths) {
                if (!readable(entry))
                    return false;
                total += fs::file_size(entry);
            }
        for (auto &path : paths) {
            if (!readable(path))
                return false;
            auto name = fs::path(path).filename().wstring();
            for (auto &used : names)
                if (!_wcsicmp(used.c_str(), name.c_str()))
                    return false;
            names.push_back(name);
            auto size = fs::file_size(path);
            std::ifstream in(path, std::ios::binary);
            if (!in)
                return false;
            // Use UTF-8 for both the libarchive entry and the ZIP name on disk.
            auto encoded = fs::path(name).u8string();
            auto e = entry_new();
            if (!e)
                return false;
            entry_set_pathname_utf8(e, reinterpret_cast<const char *>(encoded.c_str()));
            entry_set_size(e, size);
            entry_set_filetype(e, 0100000);
            entry_set_perm(e, 0644);
            int result = write_header(writer, e);
            entry_free(e);
            if (result)
                return false;
            while (size) {
                size_t n = std::min<size_t>(buffer.size(), size);
                if (!in.read(buffer.data(), n) || write_data(writer, buffer.data(), n) != intptr_t(n))
                    return false;
                size -= n;
                processed += n;
                if (percent && total)
                    percent->store(std::min(99, int(100. * processed / total)), std::memory_order_relaxed);
            }
        }
        return write_close(writer) == 0;
    }
    void load(Content &out, bool office) {
        if (!read_new || !read_free || !read_open_filename_w || !read_next_header || !entry_pathname_w ||
            !read_data || !read_support_format_zip)
            return;
        reader = read_new();
        if (!reader)
            return;
        read_support_format_zip(reader);
        if (!office) {
            if (read_support_format_7zip)
                read_support_format_7zip(reader);
            if (read_support_format_rar)
                read_support_format_rar(reader);
            if (read_support_format_rar5)
                read_support_format_rar5(reader);
        }
        if (read_open_filename_w(reader, out.path.c_str(), 65536) != 0)
            return;
        void *e = nullptr;
        auto start = GetTickCount64();
        for (int i = 0; i < 400 && out.lines.size() < 240 && GetTickCount64() - start < 450; i++) {
            if (read_next_header(reader, &e) != 0 || !e)
                break;
            auto raw = entry_pathname_w(e);
            if (!raw)
                continue;
            std::wstring name(raw, wcsnlen_s(raw, 260));
            if (!office) {
                out.lines.push_back(name);
                continue;
            }
            if (name != L"word/document.xml" && name != L"xl/sharedStrings.xml" &&
                !(name.starts_with(L"ppt/slides/slide") && name.ends_with(L".xml")))
                continue;
            std::string buf(256 * 1024, 0);
            auto used = read_data(reader, buf.data(), buf.size());
            if (used <= 0)
                continue;
            buf.resize(used);
            std::wstring text(used, 0);
            text.resize(MultiByteToWideChar(CP_UTF8, 0, buf.data(), int(used), text.data(), int(used)));
            bool tag = false;
            std::wstring line;
            for (auto ch : text) {
                if (ch == L'<')
                    tag = true;
                else if (ch == L'>')
                    tag = false;
                else if (!tag && ch >= 32)
                    line += ch;
                if ((tag && !line.empty()) || line.size() >= 48) {
                    out.lines.push_back(line);
                    line.clear();
                }
                if (out.lines.size() >= 240)
                    break;
            }
        }
        out.description =
            office ? L"Office · 文本摘录" : L"压缩包 · " + std::to_wstring(out.lines.size()) + L" 项预览";
    }
};
bool pack90(const std::vector<std::wstring> &paths, const std::wstring &dest, std::atomic<int> *percent) {
    if (paths.empty())
        return false;
    HANDLE file =
        CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    bool ok = false;
    try {
        Archive90 a;
        ok = a.pack(paths, file, percent);
    } catch (...) {
    }
    CloseHandle(file);
    if (!ok)
        DeleteFileW(dest.c_str());
    return ok;
}
bool convert90(const std::wstring &path, const std::wstring &encoder) {
    auto dest = path + (encoder.empty() ? L".png" : L".webp");
    if (!readable(path) || GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES)
        return false;
    try {
        auto img = clipboardImage(path);
        if (img.pixels.empty())
            return false;
        if (!encoder.empty()) {
            // Pass a verified local image to the user-selected encoder.
            auto cmd =
                L"\"" + encoder +
                L"\" -nostdin -v error -n -f image2 -pattern_type none -protocol_whitelist file -i \"" +
                path + L"\" -frames:v 1 -c:v libwebp -quality 90 \"" + dest + L"\"";
            STARTUPINFOW si = {sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(encoder.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                                nullptr, nullptr, &si, &pi))
                return false;
            CloseHandle(pi.hThread);
            DWORD code = 1;
            if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0)
                GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess);
            return code == 0;
        }
        Apartment apt;
        Streams::InMemoryRandomAccessStream stream;
        auto png = BitmapEncoder::CreateAsync(BitmapEncoder::PngEncoderId(), stream).get();
        auto bytes = reinterpret_cast<uint8_t *>(img.pixels.data());
        png.SetPixelData(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied, img.w, img.h, 96, 96,
                         winrt::array_view<const uint8_t>(bytes, bytes + img.pixels.size() * 4));
        png.FlushAsync().get();
        stream.Seek(0);
        Streams::DataReader reader(stream);
        unsigned n = unsigned(stream.Size());
        if (!n || reader.LoadAsync(n).get() != n)
            return false;
        std::vector<uint8_t> data(n);
        reader.ReadBytes(data);
        auto file =
            CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        DWORD written = 0;
        bool ok = WriteFile(file, data.data(), n, &written, nullptr) && written == n;
        CloseHandle(file);
        if (!ok)
            DeleteFileW(dest.c_str());
        return ok;
    } catch (...) {
        return false;
    }
}
