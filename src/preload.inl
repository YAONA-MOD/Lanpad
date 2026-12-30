// 仅在后台读取和处理像素。D2D 上传在窗口线程进行，每次最多三张。
using ReadyIcons = vector<pair<wstring, vector<UINT32>>>;
future<ReadyIcons> preparing;
ReadyIcons ready;
unsigned generation = 0, scheduled = 0;
int preparedStyle = 0;
void queueIcons() {
    if (test || !win || !r.dc || !query.empty() || preparing.valid())
        return;
    auto cap = grid(false).capacity();
    int pageNo = visible ? current(false) : 0;
    vector<App> batch;
    auto add = [&](const wstring &k) {
        auto &a = cat.apps.at(k);
        if (!r.icons.contains(a.name) && batch.size() < 52)
            batch.push_back(a);
    };
    for (int z = pageNo * cap; z < min(int(visibleRoot.size()), cap * (pageNo + 2)); z++) {
        auto &k = visibleRoot[z];
        if (cat.groups.contains(k)) {
            auto &v = folderView.at(k);
            for (size_t j = 0; j < min<size_t>(4, v.size()); ++j)
                add(v[j]);
        } else
            add(k);
    }
    for (auto &k : dockItems)
        add(k);
    if (batch.empty())
        return;
    preparedStyle = iconMode;
    scheduled = generation;
    ready.clear();
    preparing = async(launch::async, [batch = move(batch), styleId = iconMode, palette = theme] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        ReadyIcons result;
        for (auto it = batch.rbegin(); it != batch.rend(); ++it)
            result.emplace_back(it->name, Renderer::decode(*it, styleId, palette));
        return result;
    });
    SetTimer(win, 64, 25, nullptr);
}
void uploadIcons() {
    if (preparing.valid()) {
        if (preparing.wait_for(chrono::seconds(0)) != future_status::ready) {
            SetTimer(win, 64, 25, nullptr);
            return;
        }
        try {
            ready = preparing.get();
        } catch (...) {
            return;
        }
    }
    if (!r.dc || generation != scheduled || preparedStyle != iconMode) {
        ready.clear();
        queueIcons();
        return;
    }
    for (int i = 0; i < 3 && !ready.empty(); i++) {
        auto &[name, pixels] = ready.back();
        if (!r.icons.contains(name) && !pixels.empty())
            r.icons[name] = r.upload(pixels);
        if (!visible && !desktopBar) {
            bool tiny = false;
            for (auto &[id, items] : folderView)
                for (size_t j = 0; j < min<size_t>(4, items.size()); ++j)
                    if (cat.apps.at(items[j]).name == name)
                        tiny = true;
            if (tiny || grid(false).size * r.unit <= 116)
                r.cacheMip(name, tiny);
        }
        ready.pop_back();
    }
    if (!ready.empty())
        SetTimer(win, 64, 20, nullptr);
}
