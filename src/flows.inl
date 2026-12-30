array<Keys, 3> flows;
int flowSlot = 0;
wstring candidateApp;
static bool projectType(const fs::path &file) {
    static const set<wstring> types = {L".psd", L".blend", L".c4d", L".aep", L".prproj", L".ai",
                                       L".fig", L".drp",   L".sln", L".glb", L".fbx",    L".sketch"};
    return types.contains(lower(file.extension().wstring()));
}
bool localProject(const wstring &name) const {
    fs::path file(name);
    if (!projectType(file) || !file.is_absolute() || PathIsUNCW(name.c_str()) ||
        GetDriveTypeW(file.root_path().c_str()) != DRIVE_FIXED)
        return false;
    auto attr = GetFileAttributesW(name.c_str());
    return !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE |
                     FILE_ATTRIBUTE_SYSTEM));
}
void loadFlows() {
    flows = {};
    for (auto &row : lines(dataDir / L"workflows.tsv")) {
        auto v = split(row, '\t');
        if (v.size() != 3 || v[0].size() != 1 || v[0][0] < '1' || v[0][0] > '3')
            continue;
        auto &items = flows[v[0][0] - '1'];
        if (items.size() < 6 &&
            ((v[1] == L"A" && cat.apps.contains(v[2])) || (v[1] == L"P" && localProject(v[2]))))
            items.push_back(v[1] + v[2]);
    }
}
void saveFlows() {
    if (test)
        return;
    wstring data;
    for (int i = 0; i < 3; i++)
        for (auto &s : flows[i])
            data += to_wstring(i + 1) + L"\t" + s[0] + L"\t" + s.substr(1) + L"\n";
    if (!atomicWrite(dataDir / L"workflows.tsv", data))
        notice(L"保存工作流失败");
}
void addFlow(wstring entry) {
    auto &v = flows[flowSlot];
    if (v.size() >= 6) {
        notice(L"每组最多六项");
        return;
    }
    if (find(v.begin(), v.end(), entry) == v.end()) {
        v.push_back(entry);
        saveFlows();
    }
}
void chooseFlowFile() {
    if (test)
        return;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return;
    COMDLG_FILTERSPEC spec = {
        L"本地工程", L"*.psd;*.blend;*.c4d;*.aep;*.prproj;*.ai;*.fig;*.drp;*.sln;*.glb;*.fbx;*.sketch"};
    dialog->SetFileTypes(1, &spec);
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR | FOS_NODEREFERENCELINKS);
    menu = true;
    SetWindowPos(win, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    auto hr = dialog->Show(win);
    SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
    menu = false;
    t = now();
    ComPtr<IShellItem> item;
    PWSTR name = nullptr;
    if (SUCCEEDED(hr) && SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
        if (localProject(name))
            addFlow(wstring(L"P") + name);
        else
            notice(L"请选择本地工程文件");
        CoTaskMemFree(name);
    }
}
Keys flowTargets(int slot) const {
    Keys targets;
    if (slot >= 0 && slot < 3)
        for (auto &entry : flows[slot]) {
            auto val = entry.substr(1);
            if (entry[0] == 'P') {
                if (localProject(val))
                    targets.push_back(val);
            } else if (cat.apps.contains(val) && !excluded(val)) {
                auto &a = cat.apps.at(val);
                if (a.packaged || !missing(a.target))
                    targets.push_back(a.shell());
            }
        }
    return targets;
}
void runFlow(int slot) {
    if (test)
        return;
    auto targets = flowTargets(slot);
    if (targets.empty()) {
        notice(L"当前工作流没有可打开的项目");
        return;
    }
    int ok = 0;
    for (auto &target : targets) {
        SHELLEXECUTEINFOW s = {sizeof(s)};
        s.lpFile = target.c_str();
        s.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
        s.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&s))
            ok++;
    }
    if (ok) {
        rememberQuery();
        hide();
    } else
        notice(L"工作流未能启动");
}
