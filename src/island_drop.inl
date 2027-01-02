// The launcher owns the existing in-memory shelf. A drop adds references only.
std::function<size_t(const Keys &)> stageFiles;
struct FileTarget final : IDropTarget {
    std::atomic<ULONG> refs{1};
    std::weak_ptr<Island> parent;
    bool offered = false;
    uint64_t hint = 0;
    explicit FileTarget(std::weak_ptr<Island> p) : parent(std::move(p)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_IDropTarget)
            return E_NOINTERFACE;
        *out = static_cast<IDropTarget *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    static bool enabled(const shared_ptr<Island> &s) {
        return s && s->visible && !s->dialog && s->options[Options::FileJobs] && !s->shelfDragging && s->stageFiles;
    }
    static FORMATETC format() {
        return {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject *obj, DWORD keys, POINTL point, DWORD *effect) override {
        auto f = format();
        offered = enabled(parent.lock()) && obj && obj->QueryGetData(&f) == S_OK;
        return DragOver(keys, point, effect);
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD *effect) override {
        if (!effect)
            return E_POINTER;
        auto s = parent.lock();
        bool accept = offered && enabled(s) && (*effect & DROPEFFECT_COPY);
        *effect = accept ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        if (accept && s->shelfOptions[ShelfOptions::Drop] && !s->shelfOpen) {
            auto at = playing::clock();
            if (s->feedback != Feedback::DropHint || s->alertUntil <= at) {
                s->enterAt = 0;
                s->flash({0xe8b7, L"松开暂存到中转站", L"", -1, 0x84d9ff}, at, Feedback::DropHint);
            }
            if (s->feedback == Feedback::DropHint) {
                hint = s->alertSerial;
                s->alertUntil = at + 3;
            }
        } else
            clearHint();
        return S_OK;
    }
    void clearHint() {
        auto s = parent.lock();
        if (hint && s && s->feedback == Feedback::DropHint && s->alertSerial == hint) {
            s->retireAlert(playing::clock());
            s->dirty = true;
        }
        hint = 0;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override {
        offered = false;
        clearHint();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject *obj, DWORD, POINTL, DWORD *effect) override {
        if (!effect)
            return E_POINTER;
        bool copy = offered && (*effect & DROPEFFECT_COPY);
        *effect = DROPEFFECT_NONE;
        DragLeave();
        if (!copy || !obj || !enabled(parent.lock()))
            return S_OK;
        auto f = format();
        STGMEDIUM medium{};
        if (FAILED(obj->GetData(&f, &medium)))
            return S_OK;
        struct ReleaseMedium {
            STGMEDIUM &medium;
            ~ReleaseMedium() {
                ReleaseStgMedium(&medium);
            }
        } guard{medium};
        auto s = parent.lock();
        if (!enabled(s) || medium.tymed != TYMED_HGLOBAL || !medium.hGlobal)
            return S_OK;
        try {
            auto drop = reinterpret_cast<HDROP>(medium.hGlobal);
            UINT count = DragQueryFileW(drop, UINT_MAX, nullptr, 0);
            Keys paths;
            // Reject oversized drops as a unit. Never read file contents or execute a link.
            if (count <= 64)
                for (UINT i = 0; i < count; ++i) {
                    auto n = DragQueryFileW(drop, i, nullptr, 0);
                    if (!n || n >= 32767)
                        continue;
                    wstring path(n + 1, 0);
                    if (DragQueryFileW(drop, i, path.data(), n + 1) != n)
                        continue;
                    path.resize(n);
                    if (n < 3 || path[1] != L':' || path[2] != L'\\' || path.find(L':', 2) != path.npos)
                        continue;
                    auto drive = GetDriveTypeW(path.substr(0, 3).c_str());
                    if (drive == DRIVE_FIXED || drive == DRIVE_REMOVABLE)
                        paths.push_back(move(path));
                }
            auto added = paths.empty() ? 0 : s->stageFiles(paths);
            if (added)
                *effect = DROPEFFECT_COPY;
            wstring label = count > 64 ? L"单次最多暂存 64 项"
                            : !added   ? L"未新增 · 查看中转站"
                            : added == count
                                ? L"已暂存 " + to_wstring(added) + L" 项 · 中转站"
                                : L"已暂存 " + to_wstring(added) + L"/" + to_wstring(count) + L" 项";
            auto at = playing::clock();
            if (s->shelfOpen)
                s->hintShelf(move(label),at);
            else if (s->flash({0xe8b7, move(label), L"", -1, 0x84d9ff}, at, Feedback::Staged))
                s->alertUntil = at + 3.5;
        } catch (...) {
            return E_FAIL;
        }
        return S_OK;
    }
};
bool windowDrop = false, gripDrop = false;
void registerFiles(HWND h) {
    if (!stageFiles || weak_from_this().expired())
        return;
    auto *target = new (std::nothrow) FileTarget(weak_from_this());
    if (!target)
        return;
    if (SUCCEEDED(RegisterDragDrop(h, target)))
        (h == window ? windowDrop : gripDrop) = true;
    target->Release();
}
