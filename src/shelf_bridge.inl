notch::ShelfOptions shelfOptions;
wstring shelfZipResult;
bool saveShelfOptions() {
    if (test)
        return true;
    wstring body;
    for (bool enabled : shelfOptions.flags)
        body += enabled ? L'1' : L'0';
    body += L'\n';
    if (shelfOptions[notch::ShelfOptions::Persist])
        for (const auto &file : shelf90)
            body += file + L"\n";
    return atomicWrite(dataDir / L"shelf.tsv", body);
}
void restoreShelf() {
    auto state = lines(dataDir / L"shelf.tsv");
    if (state.empty() || state[0].size() != shelfOptions.flags.size() ||
        state[0].find_first_not_of(L"01") != wstring::npos)
        return;
    for (size_t i = 0; i < shelfOptions.flags.size(); ++i)
        shelfOptions.flags[i] = state[0][i] == L'1';
    if (!shelfOptions[notch::ShelfOptions::Persist])
        return;
    for (size_t i = 1; i < state.size() && i <= 64; ++i) {
        const auto &path = state[i];
        if (path.size() < 3 || path[1] != L':' || path[2] != L'\\')
            continue;
        auto drive = GetDriveTypeW(path.substr(0, 3).c_str());
        if ((drive == DRIVE_FIXED || drive == DRIVE_REMOVABLE) && validTarget66(path) &&
            none_of(shelf90.begin(), shelf90.end(),
                    [&](auto &item) { return !_wcsicmp(item.c_str(), path.c_str()); }))
            shelf90.push_back(path);
    }
}
void syncShelf(bool changed = true) {
    if (changed && shelfOptions[notch::ShelfOptions::Persist] && !saveShelfOptions())
        notice(L"未能保存暂存路径");
    if (!island)
        return;
    island->shelfOptions = shelfOptions;
    island->setShelf(islandOptions[notch::Options::FileJobs] ? shelf90 : Keys{}, playing::clock());
}
void changeShelfOption(int slot) {
    auto &value = shelfOptions.flags[slot];
    if (slot == notch::ShelfOptions::Persist && !value && !test &&
        !confirm90(L"将暂存文件的完整路径保存到本机数据目录，下次启动时恢复。关闭后清除保存的路径。"))
        return;
    value = !value;
    if (!saveShelfOptions()) {
        value = !value;
        notice(L"保存中转站选项失败");
        return;
    }
    syncShelf(false);
}
static bool copyShelfPaths(HWND h, const Keys &items) {
    wstring s;
    for (auto &path : items)
        s += (s.empty() ? L"" : L"\r\n") + path;
    auto bytes = (s.size() + 1) * sizeof(wchar_t);
    auto block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!block)
        return false;
    bool ok = false;
    if (auto p = GlobalLock(block)) {
        memcpy(p, s.c_str(), bytes);
        GlobalUnlock(block);
        if (OpenClipboard(h)) {
            ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, block);
            CloseClipboard();
        }
    }
    if (!ok)
        GlobalFree(block);
    return ok;
}
void shelfDragFinished(const Keys &paths, HRESULT result, DWORD effect) {
    if ((result == DRAGDROP_S_DROP || result == S_OK) && (effect & DROPEFFECT_COPY) &&
        shelfOptions[notch::ShelfOptions::Remove]) {
        erase_if(shelf90, [&](auto &path) { return find(paths.begin(), paths.end(), path) != paths.end(); });
        syncShelf();
    }
}
wstring islandShelfAction(notch::Island::ShelfOp op, const Keys &items) {
    using Op = notch::Island::ShelfOp;
    if (!island || !islandOptions[notch::Options::FileJobs] || items.empty() || menu)
        return {};
    for (auto &p : items) {
        if (find(shelf90.begin(), shelf90.end(), p) == shelf90.end())
            return L"列表已变化，请重试";
        if (op != Op::Remove && op != Op::Clear && !validTarget66(p, op == Op::Pack))
            return L"文件不可用，请检查位置和权限";
        if (op == Op::Pack && (GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
            return L"打包仅支持普通文件";
    }
    if (op == Op::Remove || op == Op::Clear) {
        erase_if(shelf90, [&](auto &file) { return find(items.begin(), items.end(), file) != items.end(); });
        syncShelf();
        return L"已移除 " + to_wstring(items.size()) + L" 项";
    }
    if (op == Op::Pack) {
        if (task90.valid())
            return L"上一项任务还在处理中";
        if (test)
            return {};
        beginShelfJob(824, items, L"", true);
        return L"正在打包 " + to_wstring(items.size()) + L" 项";
    }
    if (test)
        return {};
    if (op == Op::Paths)
        return copyShelfPaths(win, items) ? L"已复制路径" : L"剪贴板不可用";
    if (op == Op::Locate) {
        auto pidl = ILCreateFromPathW(items.front().c_str());
        bool ok = pidl && SUCCEEDED(SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0));
        if (pidl)
            ILFree(pidl);
        return ok ? L"已打开所在位置" : L"无法打开所在位置";
    }
    auto sourceWindow = island->window;
    auto obj = data66(items);
    if (!obj)
        return L"文件不可用";
    if (op == Op::Copy)
        return SUCCEEDED(OleSetClipboard(obj.Get())) && SUCCEEDED(OleFlushClipboard())
                   ? L"已复制 " + to_wstring(items.size()) + L" 项"
                   : L"剪贴板不可用";
    if (op == Op::Drag) {
        DWORD effect = 0;
        menu = true;
        auto result = SHDoDragDrop(sourceWindow, obj.Get(), nullptr, DROPEFFECT_COPY, &effect);
        menu = false;
        shelfDragFinished(items, result, effect);
        if (FAILED(result))
            return L"无法拖出文件";
    }
    return {};
}
