perf.sample(r);
auto requests = engine60.searches.load();
auto hits = engine60.reused.load();
auto mark77 = [&](int i, const wchar_t *title, wstring value) {
    float x = 266.f + (i % 3) * 174.f;
    // 指标分行轻抬，反向返回时与面板同步收起。
    float v = reduced ? 1.f : out(float((t - hubEnter.start - .048 * (i / 3)) / .24));
    float y = 136.f + 84.f * (i / 3) + (1 - v) * 10;
    r.caption(title, x, y, 145, 14, .68f * a * v, 460, 0xffffff, -1);
    r.caption(value, x, y + 30, 148, 22, a * v, 590, 0xffffff, -1);
};
auto front = centered(509, 194, 528, 178);
r.gradient(front, 21, 0x315482, 0x05162d, .43f * a, .48f * a, true);
r.roundBox(front, 21, 0xb5dbff, .24f * a, .85f);
r.line(268, 194, 748, 194, .8f, .14f * a);
mark77(0, L"CPU 占用", metric(perf.cpu, L"%"));
mark77(1, L"工作集", metric(perf.memory, L" MiB"));
mark77(2, r.software ? L"软件渲染" : L"GPU 本地显存", r.software ? L"WARP" : metric(perf.gpu, L" MiB"));
mark77(3, L"最近动画", metric(perf.fps, L" FPS"));
mark77(4, L"上次唤醒", metric(lastWake77, L" ms"));
mark77(5, L"上次文件搜索", requests ? metric(engine60.elapsedMs.load(), L" ms") : L"—");
group(297, 114);
row(471, 327, L"本机文件索引",
    files60 ? (to_wstring(files60->count.load()) + L" 项" +
               (pausedWalk          ? L"  ·  暂停"
                : files60->building ? L"  ·  建立中"
                                    : L""))
            : L"已关闭",
    false);
row(471, 380, L"搜索缓存复用",
    requests ? metric(100. * hits / requests, L"%") + L"   ·   " + to_wstring(requests) + L" 次查询"
             : L"等待首次文件搜索",
    false);
auto bar = centered(509, 453, 528, 46);
r.roundBox(bar, 15, 0x081126, .4f * a);
r.roundBox(bar, 15, 0xe1efff, .19f * a, .9f);
auto [slot, velocity] = speedChoice.state(t);
float pull = reduced ? 0 : min(14.f, abs(velocity) * .85f);
float cx77 = 337 + 172 * clamp(slot, -.05f, 2.05f);
auto pill = centered(cx77, 453, 168 + pull, 38 - pull * .15f);
r.gradient(pill, 12, accent(), accentDark(), .93f * a, .88f * a, true);
r.roundBox(pill, 12, 0xc4eeff, .43f * a, .95f);
r.line(cx77 - 46, 435, cx77 + 46, 435, .9f, .38f * a);
for (int i = 0; i < 3; i++) {
    float x = 337 + 172.f * i;
    auto b = centered(x, 453, 168, 38);
    bool hot = zone(732 + i, b);
    if (hot && i != fileMode)
        r.roundBox(b, 12, 0xffffff, .11f * a);
    r.caption(i == 0   ? L"节能"
              : i == 1 ? L"均衡"
                       : L"极速",
              x, 453 + downAmount(732 + i), 145, 16, a, i == fileMode ? 610 : 460);
}
caption(fileMode == 0   ? L"单线程查询，优先释放后台内存。"
        : fileMode == 1 ? L"按需读取索引，短时保留绘制资源以便快速唤醒。"
                        : L"最多 8 个查询线程，保留缓存更久，内存占用较高。",
        504);
group(529, 74);
r.caption(L"提前加载常用图标和相邻缩略图", 265, 553, 400, 16, a, 510, 0xffffff, -1);
r.caption(L"仅在本机处理，节能模式或内存紧张时暂停", 265, 581, 414, 13, .73f * a, 430, 0xffffff, -1);
toggleGlass(566, forecastSwitch.value(t), zone(740, centered(509, 566, 512, 65)));
wstring state = previousIdle77 < 0    ? L"尚未唤醒"
                : previousIdle77 == 0 ? L"热启动"
                : previousIdle77 == 1 ? L"短时待机"
                : previousIdle77 == 2 ? L"深度休眠"
                                      : L"重新初始化";
caption(wstring(r.software ? L"CPU · WARP" : L"GPU · Direct3D 11") + L"    /    " +
            (opt[Energy] ? L"后台节能开启" : L"后台节能关闭") + L"    /    " + state,
        634);
