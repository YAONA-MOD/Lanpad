Keys shelf90, clips90, plugins90;
shared_ptr<atomic<int>> shelfPercent96;
int shelfKind96 = 0;
size_t shelfFileCount = 0;
double shelfStarted = 0;
future<wstring> task90;
#include "shelf_bridge.inl"
bool listening90 = false, predict90 = false;
map<pair<wstring, wstring>, unsigned> links90;
void learn90(const wstring &key) {
    if (!predict90 || !historyOn || recent.empty() || recent.front() == key)
        return;
    auto pair = make_pair(recent.front(), key);
    if (links90.size() < 256 || links90.contains(pair))
        ++links90[pair];
}
wstring next90() const {
    wstring best;
    unsigned n = 1;
    if (historyOn && predict90 && !recent.empty())
        for (auto &[pair, count] : links90)
            if (pair.first == recent.front() && count > n && usable90(pair.second)) {
                best = pair.second;
                n = count;
            }
    return best;
}
void captureClip90() {
    if (!listening90 || test || GetClipboardOwner() == win || !IsClipboardFormatAvailable(CF_UNICODETEXT))
        return;
    for (auto name : {L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory",
                      L"Clipboard Viewer Ignore"})
        if (IsClipboardFormatAvailable(RegisterClipboardFormatW(name)))
            return;
    if (!OpenClipboard(win))
        return;
    wstring text;
    auto h = GetClipboardData(CF_UNICODETEXT);
    if (h && GlobalSize(h) <= 8194) {
        if (auto p = static_cast<const wchar_t *>(GlobalLock(h))) {
            text.assign(p, wcsnlen_s(p, GlobalSize(h) / sizeof(wchar_t)));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    if (!text.empty()) {
        erase(clips90, text);
        clips90.insert(clips90.begin(), text);
        if (clips90.size() > 20)
            clips90.resize(20);
    }
}
size_t stageShelf90(const Keys &paths) {
    size_t old = shelf90.size();
    for (auto &v : paths)
        if (shelf90.size() < 64 && validTarget66(v) &&
            none_of(shelf90.begin(), shelf90.end(), [&](auto &k) { return !_wcsicmp(k.c_str(), v.c_str()); }))
            shelf90.push_back(v);
    if (old != shelf90.size())
        syncShelf();
    return shelf90.size() - old;
}
void addShelf90(const Keys &paths) {
    auto added = stageShelf90(paths);
    notice(L"中转站新增 " + to_wstring(added) + L" 项，共 " + to_wstring(shelf90.size()) +
           L" 项");
}
Keys pick90(bool exe = false) {
    Keys picked;
    if (test)
        return picked;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return picked;
    COMDLG_FILTERSPEC spec = {L"本地程序", L"*.exe"};
    if (exe)
        dialog->SetFileTypes(1, &spec);
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR | FOS_NODEREFERENCELINKS |
                       (exe ? 0 : FOS_ALLOWMULTISELECT));
    menu = true;
    SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    auto hr = dialog->Show(win);
    SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    menu = false;
    t = now();
    ComPtr<IShellItemArray> items;
    DWORD count = 0;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResults(&items)) && SUCCEEDED(items->GetCount(&count)))
        for (DWORD i = 0; i < min(64ul, count); i++) {
            ComPtr<IShellItem> item;
            PWSTR name = nullptr;
            if (SUCCEEDED(items->GetItemAt(i, &item)) &&
                SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                if (!exe || (lower(fs::path(name).extension().wstring()) == L".exe" && !PathIsUNCW(name) &&
                             GetDriveTypeW(fs::path(name).root_path().c_str()) == DRIVE_FIXED))
                    picked.emplace_back(name);
                CoTaskMemFree(name);
            }
        }
    return picked;
}
void dragShelf90() {
    if (test || shelf90.empty() || menu)
        return;
    for (auto &p : shelf90)
        if (!validTarget66(p))
            return;
    auto obj = data66(shelf90);
    if (!obj)
        return;
    menu = true;
    DWORD result = 0;
    SHDoDragDrop(win, obj.Get(), nullptr, DROPEFFECT_COPY, &result);
    menu = false;
}
void finishShelf90() {
    if (!task90.valid() || task90.wait_for(chrono::seconds(0)) != future_status::ready)
        return;
    if (!test) KillTimer(win, 102);
    nextStatus96 = 0;
    try {
        auto result = task90.get();
        if (!shelfZipResult.empty()) {
            auto dest = exchange(shelfZipResult, wstring{});
            bool ok = shelfPercent96 && shelfPercent96->load() == 100;
            bool staged = ok && stageShelf90({dest});
            if (island) {
                island->shelfProgress = -1;
                if (staged && island->shelfOpen)
                    island->shelfSelection = {dest};
                island->hintShelf(staged ? L"已暂存 Lanpad.zip，可直接拖出" :
                                    ok ? L"已保存到首个文件旁" : L"打包失败，请检查同名文件和权限",playing::clock());
            }
        }
        if (island && island->visible && islandOptions[notch::Options::FileJobs]) {
            if (shelfPercent96 && shelfPercent96->load() == 100) {
                if (island->fileWork.icon)
                    island->flash({0xe73e, shelfKind96 == 824 ? L"压缩完成" : L"转换完成", L"100%", 1, 0x74ebb4},
                                  playing::clock());
            } else
                island->flash({0xe7ba, result, L"", -1, 0xffcb74}, playing::clock(),
                              notch::Island::Feedback::Error);
        }
        notice(result);
    } catch (...) {
        shelfZipResult.clear();
        if (island) island->shelfProgress = -1;
        if (island && island->visible && islandOptions[notch::Options::FileJobs])
            island->flash({0xe7ba, L"文件处理失败", L"", -1, 0xffcb74}, playing::clock(),
                          notch::Island::Feedback::Error);
        notice(L"处理失败，请检查文件权限");
    }
}
static wstring batchPath90(const wstring &path, int i) {
    auto f = fs::path(path);
    auto n = to_wstring(i + 1);
    return (f.parent_path() / (L"Lanpad-" + wstring(3 - n.size(), L'0') + n + f.extension().wstring()))
        .wstring();
}
void shelfAction90(int id) {
    if (id == 820) {
        addShelf90(pick90());
        return;
    }
    if (id == 821) {
        shelf90.clear();
        syncShelf();
        managePage = 0;
        return;
    }
    if (id >= 880 && id < 886) {
        size_t i = managePage * 6 + id - 880;
        if (i < shelf90.size())
            shelf90.erase(shelf90.begin() + i);
        syncShelf();
        return;
    }
    if (id == 828 || id == 829) {
        managePage += id == 828 ? -1 : 1;
        return;
    }
    if (shelf90.empty()) {
        notice(L"请先加入文件");
        return;
    }
    bool convert = id >= 824;
    for (auto &p : shelf90)
        if (!validTarget66(p, convert) ||
            (convert && (GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_DIRECTORY))) {
            notice(L"文件不可用，批量处理只支持本地普通文件");
            return;
        }
    if (id == 822) {
        wstring s;
        for (auto &p : shelf90)
            s += (s.empty() ? L"" : L"\r\n") + p;
        launchExtra({s, L"临时文本", L"", 0});
        return;
    }
    if (id == 823) {
        auto obj = data66(shelf90);
        notice(obj && SUCCEEDED(OleSetClipboard(obj.Get())) && SUCCEEDED(OleFlushClipboard()) ? L"已复制文件"
                                                                                              : L"复制失败");
        return;
    }
    if (task90.valid()) {
        notice(L"上一项任务尚未完成");
        return;
    }
    Keys paths = shelf90;
    if (id == 827) {
        wstring msg = L"将修改以下文件的名称，重名时跳过\n";
        if (paths.size() > 16) {
            notice(L"请每次选择至多 16 项重命名");
            return;
        }
        for (int i = 0; i < int(paths.size()); i++)
            msg += L"\n" + paths[i] + L" → " + fs::path(batchPath90(paths[i], i)).filename().wstring();
        if (!confirm90(msg))
            return;
        int done = 0;
        for (int i = 0; i < int(paths.size()); i++) {
            auto dest = batchPath90(paths[i], i);
            if (MoveFileW(paths[i].c_str(), dest.c_str())) {
                shelf90[i] = dest;
                done++;
            }
        }
        if (done) syncShelf();
        notice(L"已重命名 " + to_wstring(done) + L" 项");
        return;
    }
    wstring encoder;
    if (id == 826) {
        if (!confirm90(L"WebP 转换需要本机 FFmpeg。请选择可信的 "
                       L"ffmpeg.exe，它将以当前用户权限读取图片并在原目录输出新文件。"))
            return;
        auto v = pick90(true);
        if (v.empty() || lower(fs::path(v[0]).filename().wstring()) != L"ffmpeg.exe")
            return;
        encoder = v.front();
    }
    beginShelfJob(id, paths, encoder, false);
}
void beginShelfJob(int id,const Keys &paths,const wstring &encoder,bool fromIsland) {
    auto dest=(fs::path(paths.front()).parent_path()/L"Lanpad.zip").wstring();
    shelfZipResult=fromIsland?dest:L"";
    if (fromIsland && island) island->shelfProgress=0;
    shelfPercent96 = make_shared<atomic<int>>(0);
    shelfStarted = playing::clock();
    shelfKind96 = id;
    shelfFileCount = paths.size();
    task90 = async(launch::async, [paths, id, encoder, progress = shelfPercent96]() -> wstring {
        if (id == 824) {
            auto dest = (fs::path(paths.front()).parent_path() / L"Lanpad.zip").wstring();
            bool packed = preview::pack90(paths, dest, progress.get());
            if (packed)
                *progress = 100;
            return packed ? L"已打包到首个文件旁的 Lanpad.zip" : L"打包失败，请检查同名文件或系统压缩支持";
        }
        int ok = 0;
        int checked = 0;
        for (auto &p : paths) {
            if (finder::category(lower(p)) == finder::Picture && preview::convert90(p, encoder))
                ok++;
            *progress = int(99 * ++checked / paths.size());
        }
        if (ok == int(paths.size()))
            *progress = 100;
        return L"已在原目录生成 " + to_wstring(ok) + L" 张图片，跳过 " + to_wstring(paths.size() - ok) +
               L" 项";
    });
    if (!test) SetTimer(win, 102, 120, nullptr);
    notice(L"正在后台处理，保留原文件");
}
