#pragma once
#include <mutex>
// Shell work is serialized per island. The UI replaces pending requests on a
// page change and never waits for a thumbnail provider or hands it a GPU object.
namespace notch {
struct ShelfOptions {
    enum Key { Drop, Hover, Remove, CountBadge, HideEmpty, Persist, Count };
    array<bool, Count> flags{true, true, false, true, true, false};
    bool operator[](Key k) const {
        return flags[k];
    }
};
struct ShelfImages {
    static constexpr UINT Ready = WM_APP + 215;
    mutex guard;
    Keys pending;
    map<wstring, IconPixels> results;
    HWND sink = nullptr;
    uint64_t revision = 0;
    bool running = false;

    void cancel() {
        lock_guard lock(guard);
        ++revision;
        pending.clear();
        results.clear();
        sink = nullptr;
    }
    static void request(shared_ptr<ShelfImages> box, HWND window, Keys files) {
        lock_guard lock(box->guard);
        ++box->revision;
        box->pending = move(files);
        box->results.clear();
        box->sink = window;
        if (box->running || box->pending.empty())
            return;
        box->running = true;
        try {
            thread([box] {
                HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                for (;;) {
                    wstring path;
                    uint64_t ticket;
                    {
                        lock_guard lock(box->guard);
                        if (box->pending.empty()) {
                            box->running = false;
                            break;
                        }
                        path = move(box->pending.back());
                        box->pending.pop_back();
                        ticket = box->revision;
                    }
                    try {
                        DWORD attr = GetFileAttributesW(path.c_str());
                        if (FAILED(hr) || attr == INVALID_FILE_ATTRIBUTES ||
                            (attr & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT |
                                     FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN)))
                            continue;
                        static const set<wstring> images{L".png", L".jpg",  L".jpeg", L".bmp",  L".webp",
                                                         L".gif", L".heic", L".tif",  L".tiff", L".avif"};
                        bool photo = !(attr & FILE_ATTRIBUTE_DIRECTORY) &&
                                     images.contains(lower(fs::path(path).extension().wstring()));
                        auto img = shellArt(path, 96, photo);
                        lock_guard lock(box->guard);
                        if (ticket != box->revision || !box->sink || img.pixels.empty())
                            continue;
                        box->results.emplace(move(path), move(img));
                        PostMessageW(box->sink, Ready, 0, 0);
                    } catch (...) {
                    }
                }
                if (SUCCEEDED(hr))
                    CoUninitialize();
            }).detach();
        } catch (...) {
            box->running = false;
        }
    }
};
} // namespace notch
