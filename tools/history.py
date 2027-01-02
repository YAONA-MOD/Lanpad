"""Render the website, README and detailed release log from the same measurements."""
from pathlib import Path
from statistics import median
from html import escape
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
REPO = "https://github.com/YAONA-MOD/Lanpad"
releases = json.loads((ROOT / "tools/releases.json").read_bytes())
runs = json.loads((ROOT / "tools/benchmarks.json").read_bytes())
versions = [r["version"] for r in releases]
if len(set(versions)) != len(versions) or versions != sorted(versions, key=lambda v: list(map(int,v.split("."))), reverse=True):
    raise ValueError("List each release once, newest first")


def metric(version, field, group="gpu"):
    samples = runs[version][group]
    if len(samples) != 3:
        raise ValueError("Expected three runs")
    return median(r[field] for r in samples)


def drop(before, after):
    return f"{(1-after/before)*100:.1f}%"


def size(row):
    return f'{row["bytes"]/1048576:.2f} MiB'


def details(v):
    if "pull_gpu" in runs.get(v, {}):
        gpu = metric(v,"p95_ms","pull_gpu")
        cpu = metric(v,"p95_ms","pull_cpu")
        corner = metric(v,"p95_us","corners")
        return (f"下拉与回弹单帧耗时 P95 三轮中位数为 GPU {gpu:.2f} ms、软件渲染 {cpu:.2f} ms，"
                f"含像素读回。启用四角时单次位置检查 P95 为 {corner:.2f} 微秒。"
                "触控板使用模拟触点验证，未测实体触控板延迟。")
    if "shelf_gpu" in runs.get(v, {}):
        gpu = metric(v, "p95_ms", "shelf_gpu")
        cpu = metric(v, "p95_ms", "shelf_cpu")
        return (f"灵动岛暂存 64 项、当前页 4 张预览，展开和收起每轮 240 帧，"
                f"单帧绘制含读回的 P95 三轮中位数为 GPU {gpu:.2f} ms、软件渲染 {cpu:.2f} ms。"
                "收起并静置后模拟 180 次时钟检查，未请求重绘。")
    if "desktop_gpu" in runs.get(v, {}):
        gpu = metric(v, "frame_p95_ms", "desktop_gpu")
        cpu = metric(v, "frame_p95_ms", "desktop_cpu")
        saved = metric(v, "saved_p95_ms", "desktop_gpu")
        idle = runs[v]["idle_3s_frames"]
        return (f"1920 × 1080 桌面网格，三轮帧耗时 P95 的中位数为 GPU {gpu:.2f} ms、软件渲染 {cpu:.2f} ms，"
                f"含像素读回。批量隐藏 151 个应用再撤销，含两次配置保存，P95 为 {saved:.2f} ms。"
                f"桌面窗口静置 3 秒新增 {idle} 帧。")
    if "split_gpu" in runs.get(v, {}):
        gpu = metric(v, "p95_ms", "split_gpu")
        cpu = metric(v, "p95_ms", "split_cpu")
        checks = runs[v].get("desktop_checks", 22)
        scope = "桌面合成、点击穿透和任务栏信号" if "desktop_checks" in runs[v] else "桌面窗口显示与点击穿透"
        return (f"200% 缩放下，每轮绘制 240 帧分裂与融合动画，三轮取中位数。GPU 帧耗时 P95 为 {gpu:.2f} ms，"
                f"CPU 软件渲染为 {cpu:.2f} ms。测试包含离屏绘制和像素读回，不含屏幕刷新等待。"
                f"另通过 {checks} 项{scope}检查。")
    if v not in runs:
        return next((r.get("measured", "") for r in releases if r["version"] == v), "")
    lines = []
    if "search" in runs[v]:
        lines.append(f'500 万条索引搜索中位耗时 {metric(v,"median_ms","search"):.2f} ms，P95 为 {metric(v,"p95_ms","search"):.2f} ms。')
    if v in ("7.7.0","7.7.2"):
        before, after = [metric(k,"median_ms","search") for k in ("6.9.0",v)]
        lines.append(f"相较 6.9.0，搜索中位耗时缩短 {drop(before,after)}。")
    wake = metric(v,"wake_ms")
    lines.append(f'深度休眠唤醒准备 {wake:.2f} ms，休眠私有提交量 {metric(v,"commit_MiB"):.2f} MiB。')
    if v in ("6.9.0","7.7.0","7.7.2"):
        base = "6.6.0" if v == "6.9.0" else "6.9.0"
        lines.append(f'相较 {base}，唤醒准备时间缩短 {drop(metric(base,"wake_ms"),wake)}。')
    if v == "7.7.2":
        lines.append(f'相比 6.9.0，深度休眠私有提交量增加 {metric(v,"commit_MiB")-metric("6.9.0","commit_MiB"):.2f} MiB，继续释放缓存后降至 {metric(v,"long_commit_MiB"):.2f} MiB。')
    if v=="9.0.0":
        lines.append(f"相较 7.7.2，搜索中位耗时缩短 {search_gain}，唤醒准备耗时缩短 {wake_gain}。{trade}")
        lines.append(f'释放缓存后私有提交量从 {metric("7.7.2","long_commit_MiB"):.2f} MiB 变为 {long:.2f} MiB。')
    if v.startswith("7.7.") or v=="9.0.0":
        lines.append(f'单列切换预览的 129 帧测试未发现裁切，帧耗时 P95 为 {metric(v,"preview_p95_ms"):.2f} ms。')
    return "".join(lines)


gpu_versions = ["6.6.0", "6.9.0", "7.7.0", "7.7.1", "7.7.2", "9.0.0"]
def series(field, group="gpu"):
    return [(v, metric(v,field,group)) for v in gpu_versions]


mid, tail, disk = [series(field,"search") for field in ("median_ms","p95_ms","disk_MiB")]
wake, commit = series("wake_ms"), series("commit_MiB")
short, long = commit[-1][1], metric(gpu_versions[-1],"long_commit_MiB")
search_gain = drop(mid[-2][1],mid[-1][1])
wake_gain = drop(wake[-2][1],wake[-1][1])
trade = f"同一批文件名的索引从 {disk[-2][1]:.2f} MiB 降至 {disk[-1][1]:.2f} MiB，节省 {disk[-2][1]-disk[-1][1]:.2f} MiB 磁盘空间。"
panels = [
    ("搜索","搜索中位耗时","ms",mid,search_gain+" ↓","搜索耗时相较 7.7.2 降低",
     "在 500 万条模拟记录中，9.0 缩小字符索引并减少候选结果的重复排序。"+trade),
    ("P95","搜索耗时 P95","ms",tail,drop(tail[-2][1],tail[-1][1])+" ↓","P95 耗时相较 7.7.2 降低",
     "P95 反映较慢的那部分查询。每轮将 60 次查询按耗时排序，取第 57 次，再取三轮中位数。"),
    ("唤醒","深度休眠后的唤醒准备","ms",wake,wake_gain+" ↓","唤醒耗时相较 7.7.2 降低",
     "从深度休眠开始恢复，到图形设备、壁纸、首页图标就绪并提交隐藏窗口首帧。未计入键盘响应、开启动画和显示器刷新。"),
    ("内存","9.0.0 私有提交量","MiB",[("深度休眠",short),("释放缓存后",long)],drop(short,long)+" ↓","长期休眠后私有提交量下降",
     f"7.7.2 和 9.0.0 释放缓存后的私有提交量分别为 {metric("7.7.2","long_commit_MiB"):.2f} 和 {long:.2f} MiB。均衡模式提前 60 秒释放图形缓存。9.0 休眠私有工作集为 {metric("9.0.0","private_ws_MiB"):.2f} MiB，工作集和提交量口径不同。"),
    ("渲染","双栏预览帧耗时 P95","ms",[(v,metric(v,"preview_p95_ms")) for v in gpu_versions[2:]],"129 帧","每轮预览测试均未检出裁切",
     "在 165 Hz 屏幕上用隐藏窗口切换单列和双栏，统计每帧绘制与提交耗时。此项测试不能推算屏幕实际帧率。")
]
methods = [
    "2027 年 1 月 1 日同机复测。Windows 11 x64，Ryzen 7 7840H，系统可见内存约 63 GiB，2560 × 1600，165 Hz。结果受设备、驱动和负载影响。",
    "搜索每版 3 轮。9.0.0 单独复测，旧版保留同机历史样本。6.6.0、6.9.0、7.7.2 为一组，7.7.0、7.7.1 为补测组。每轮在 500 万条模拟记录上预热一次，再用 6 种查询各测 10 次，最多提取 512 项。只计索引匹配和提取，不含建库、窗口绘制或文件解码。中位耗时沿用程序排序后第 31 项，P95 取第 57 项，表中取三轮各指标中位数。",
    "唤醒和内存用 28 个示例应用、隐藏窗口与内置 GPU 测试，每版 3 轮取中位数。程序主动进入深度休眠，400 ms 后采样，再测绘制资源恢复时间。工作集测试包括约 1 MiB 统计缓冲区。长期休眠数据由测试主动释放缓存后采样。私有提交量不含共享页或独立显存。",
    "版本号对应公开发行版。日期为北京时间，安装包大小取 GitHub Release 的 Windows x64 文件，1 MiB 等于 1,048,576 字节。缺少同条件对照的版本只列可核实的指标。"
]


def shelf_report(v):
    gpu, cpu = ("shelf_gpu", "shelf_cpu")
    if any(r["failed"] or r["idle_draw_requests"] or r["frames"] != 240 or r["thumbnails"] != 4
           for k in (gpu, cpu) for r in runs[v][k]):
        raise ValueError("Incomplete shelf checks")
    yield '<article class="shelf-result" aria-labelledby="shelf-test">'
    yield f'<div class="shelf-head"><h3 id="shelf-test">灵动岛文件中转</h3><span>v{v} · Windows 11</span></div>'
    yield '<p>暂存 64 项，只为当前页加载 4 张预览。收起后释放图片，文件仍留在原处。</p>'
    yield '<dl>'
    for title, value, unit in [
        ("GPU 帧耗时 P95", f'{metric(v, "p95_ms", gpu):.2f}', "ms"),
        ("软件渲染帧耗时 P95", f'{metric(v, "p95_ms", cpu):.2f}', "ms"),
        ("4 张预览加载", f'{metric(v, "icons_ms", gpu):.1f}', "ms"),
        ("静置重绘请求", "0", "次")]:
        yield f'<div><dt>{title}</dt><dd>{value} <small>{unit}</small></dd></div>'
    yield '</dl>'
    before, after = (metric(v, "wake_ms", g) for g in ("previous_profile", "current_profile"))
    yield f'<p>同机交替测试，启动台深度待机唤醒耗时中位数由 10.3 的 {before:.2f}&nbsp;ms 降至 10.4 的 {after:.2f}&nbsp;ms。</p>'
    yield '<p>灵动岛动画每轮预热 20 帧，展开和收起各采样 120 帧。P95 表示一轮中约 95% 的帧耗时不超过该值。上方显示三轮中位数。</p>'
    yield '<details class="method"><summary>逐轮数据与测试条件</summary>'
    yield '<div class="shelf-table"><table><thead><tr><th>指标（毫秒）</th><th>第 1 轮</th><th>第 2 轮</th><th>第 3 轮</th></tr></thead><tbody>'
    for title, k, field in [
        ("GPU 绘制 P50", gpu, "median_ms"), ("GPU 绘制 P95", gpu, "p95_ms"),
        ("软件绘制 P50", cpu, "median_ms"), ("软件绘制 P95", cpu, "p95_ms"),
        ("4 张预览加载", gpu, "icons_ms"),
        ("10.3 启动台唤醒", "previous_profile", "wake_ms"), ("10.4 启动台唤醒", "current_profile", "wake_ms"),
        ("10.3 启动台帧 P95", "previous_profile", "draw_p95_ms"), ("10.4 启动台帧 P95", "current_profile", "draw_p95_ms")]:
        cells = "".join(f'<td>{r[field]:.2f}</td>' for r in runs[v][k])
        yield f'<tr><th scope="row">{title}</th>{cells}</tr>'
    yield '</tbody></table></div>'
    yield '<p>测试机为 i5-12600KF、RTX 5060 Ti。灵动岛以 200% 缩放离屏绘制，使用 GPU 或 WARP，计入动画更新和像素读回。预览已就绪，不含屏幕同步和其他应用接收文件的时间。收起稳定后，以 60 Hz 模拟 180 次时钟检查。</p>'
    yield '<p>预览单独计时，从发出请求到工作线程完成，使用项目内的 1 张 PNG 和 3 张 WebP，未清理系统缓存。文件大小和缓存状态会影响实际耗时。</p>'
    yield '<p>启动台新旧版本在同一台电脑上交替测试，独立于灵动岛。唤醒从深度待机计时到就绪。隐藏窗口每轮绘制 500 帧，计入提交等待，屏幕为 2560 × 1440、180 Hz。</p>'
    yield f'<p><a href="{REPO}/blob/v{v}/tools/benchmarks.json">原始数据 ↗</a>　<a href="{REPO}/blob/v{v}/src/verify_shelf_benchmark.inl">测试代码 ↗</a></p></details></article>'


def wake_report(v):
    for mode in ("pull_gpu", "pull_cpu"):
        if any(r["failed"] or r["idle_draw_requests"] or r["frames"]!=240 for r in runs[v][mode]):
            raise ValueError("Incomplete pull checks")
    yield '<article class="shelf-result" aria-labelledby="pull-test">'
    yield f'<div class="shelf-head"><h3 id="pull-test">灵动岛下拉与屏幕触发角</h3><span>v{v} · Windows 11</span></div>'
    yield '<p>按住空闲岛下拉，看到勾号后松手即可唤起。推回即可取消。四个触发角按需开启，全部关闭时不启动位置检查定时器。</p>'
    yield '<dl>'
    for title, value, unit in [
        ("GPU 帧耗时 P95", f'{metric(v,"p95_ms","pull_gpu"):.2f}', "ms"),
        ("软件渲染帧耗时 P95", f'{metric(v,"p95_ms","pull_cpu"):.2f}', "ms"),
        ("触发角检查 P95", f'{metric(v,"p95_us","corners"):.2f}', "μs"),
        ("静置重绘请求", "0", "次")]:
        yield f'<div><dt>{title}</dt><dd>{value} <small>{unit}</small></dd></div>'
    yield '</dl>'
    yield '<p>下拉与回弹共测 1,440 帧。每轮约 95% 的帧耗时不超过当轮 P95，以上显示三轮的中位数。1 毫秒等于 1,000 微秒。</p>'
    yield '<p>触控板手势通过模拟触点验证。测试机未连接实体触控板，以上数据不含硬件识别延迟。</p>'
    yield '<details class="method"><summary>逐轮数据与测试条件</summary>'
    yield '<div class="shelf-table"><table><thead><tr><th>指标</th><th>第 1 轮</th><th>第 2 轮</th><th>第 3 轮</th></tr></thead><tbody>'
    for title, k, field in [
        ("GPU 帧 P50 (ms)", "pull_gpu", "median_ms"), ("GPU 帧 P95 (ms)", "pull_gpu", "p95_ms"),
        ("软件帧 P50 (ms)", "pull_cpu", "median_ms"), ("软件帧 P95 (ms)", "pull_cpu", "p95_ms"),
        ("触发角检查 P50 (μs)", "corners", "median_us"), ("触发角检查 P95 (μs)", "corners", "p95_us"),
        ("10.4 唤醒 (ms)", "previous_profile", "wake_ms"), ("10.5 唤醒 (ms)", "current_profile", "wake_ms"),
        ("10.4 启动台帧 P95 (ms)", "previous_profile", "draw_p95_ms"), ("10.5 启动台帧 P95 (ms)", "current_profile", "draw_p95_ms")]:
        cells = "".join(f'<td>{r[field]:.2f}</td>' for r in runs[v][k])
        yield f'<tr><th scope="row">{title}</th>{cells}</tr>'
    yield '</tbody></table></div>'
    yield '<p>i5-12600KF、RTX 5060 Ti。灵动岛用模拟指针轨迹驱动，200% 缩放离屏绘制，每轮预热 20 帧、下拉 120 帧、取消回弹 120 帧。计入动画更新、绘制和像素读回，不含显示同步或启动台打开时间。稳定后模拟 180 次时钟检查。</p>'
    yield '<p>四角均开启，每轮用 Windows 定时器以 100 毫秒间隔采样 30 次。只统计位置检查函数耗时，不含等待、消息分发和后续动作，也不代表 CPU 占用率。</p>'
    yield '<p>启动台另用相同布局、2560 × 1440、180 Hz 显示器交替测试两个版本。唤醒从深度待机计时到就绪，启动台帧耗时每轮测 500 帧，含提交等待。设备及系统负载会影响结果。</p>'
    yield f'<p><a href="{REPO}/blob/v{v}/tools/benchmarks.json">原始数据 ↗</a>　<a href="{REPO}/blob/v{v}/src/verify_pull_benchmark.inl">动画测试 ↗</a>　<a href="{REPO}/blob/v{v}/src/verify_corner_benchmark.inl">触发角测试 ↗</a></p></details></article>'


def web():
    yield '<section class="bench" id="performance" aria-labelledby="bench-title"><div class="section">'
    yield '<h2 id="bench-title">性能实测</h2>'
    yield from wake_report("10.5.0")
    yield from shelf_report("10.4.0")
    yield '<div class="history-head"><h3>历史版本对比 · 6.6 至 9.0</h3><div class="switches" hidden role="group" aria-label="选择性能指标">'
    for i,p in enumerate(panels):
        yield f'<button aria-pressed="{str(i==0).lower()}" aria-controls="plot-{i}">{p[0]}</button>'
    yield '</div></div><div aria-live="polite">'
    for i,(_,name,unit,values,big,caption,text) in enumerate(panels):
        yield f'<div class="plot" id="plot-{i}"><div class="gain"><strong>{big}</strong><h3>{caption}</h3><p>{text}</p></div>'
        yield f'<figure><figcaption>{name}<span>{unit} · 越低越好</span></figcaption>'
        top = max(n for _,n in values)
        for title,n in values:
            yield f'<div class="reading"><span>{title}</span><div><i style="width:{100*n/top:.3f}%"></i></div><b>{n:.2f}</b></div>'
        yield '</figure></div>'
    yield '</div><details class="method"><summary>测试方法与设备</summary>'
    for p in methods[:3]:
        yield f'<p>{p}</p>'
    yield f'<a href="{REPO}/blob/main/CHANGELOG.md">完整数据与复测步骤 ↗</a></details></div></section>'
    yield '<section class="section history" id="updates" aria-labelledby="log-title">'
    yield '<div class="history-head"><h2 id="log-title">更新日志</h2><div class="switches" hidden role="group" aria-label="按主版本筛选">'
    for major in ["", *dict.fromkeys(v.split(".")[0] for v in versions)]:
        title = major+".x" if major else f"全部 {len(versions)}"
        yield f'<button data-major="{major}" aria-pressed="{str(not major).lower()}">{title}</button>'
    yield '</div></div><div class="entries">'
    for i,r in enumerate(releases):
        v=r["version"]
        yield f'<details id="v{v}" data-series="{v.split(".")[0]}"{" open" if not i else ""}><summary><b>{v}</b><span>{escape(r["title"])}</span><time>{r["date"]}</time></summary>'
        yield f'<div class="note"><p>{escape(r["note"])}</p>'
        if details(v):
            yield f'<p class="measured"><strong>实测</strong> {escape(details(v))}</p>'
        yield f'<div>Windows x64 · {size(r)} <a href="{REPO}/releases/tag/v{v}">GitHub 发布页 ↗</a></div></div></details>'
    yield '</div><button class="more-versions" hidden>展开全部版本</button></section>'


def table():
    yield "| 版本 | 搜索中位 ms | 搜索 P95 ms | 唤醒准备 ms | 休眠私有提交 MiB |"
    yield "| --- | ---: | ---: | ---: | ---: |"
    for v in gpu_versions:
        cells = [f'{metric(v,f,"search"):.2f}' if "search" in runs[v] else "—" for f in ("median_ms","p95_ms")]
        yield f'| {v} | {" | ".join(cells)} | {metric(v,"wake_ms"):.2f} | {metric(v,"commit_MiB"):.2f} |'


def summary():
    yield "## 性能实测与版本记录\n"
    yield f"从 7.7.2 到 9.0.0，500 万条模拟记录的搜索中位耗时缩短 **{search_gain}**。另用 28 个示例应用测试，深度休眠后的唤醒准备时间缩短 **{wake_gain}**。{trade}\n"
    yield from table()
    yield f"\n三轮取中位数。搜索只计匹配和结果提取，唤醒计入隐藏窗口资源准备与首帧提交。长期休眠释放缓存后，私有提交量从 7.7.2 的 {metric('7.7.2','long_commit_MiB'):.2f} MiB 变为 9.0.0 的 {long:.2f} MiB。7.7.1 和 7.7.2 沿用 7.7.0 的搜索核心，补丁版本间的波动不代表搜索算法变化。\n"
    yield f"[全部 {len(versions)} 个版本与测试方法](CHANGELOG.md) · [交互图表](https://lanpad.yhclai.cn/#performance) · [分轮数据](tools/benchmarks.json)"


def changelog():
    yield "# 岚 · 版本记录与性能实测\n"
    yield from list(summary())[1:-1]
    yield "### 绘制与内存\n"
    yield "| 版本 | 休眠私有工作集 MiB | 释放缓存后私有提交 MiB | 500 帧绘制 P95 ms | 129 帧预览 P95 ms |"
    yield "| --- | ---: | ---: | ---: | ---: |"
    for v in gpu_versions:
        vals = [f"{metric(v,f):.2f}" if f in runs[v]["gpu"][0] else "—" for f in ("private_ws_MiB","long_commit_MiB","draw_p95_ms","preview_p95_ms")]
        yield f'| {v} | {" | ".join(vals)} |'
    yield "\n### 如何复测\n"
    for paragraph in methods:
        yield paragraph+"\n"
    yield "在对应版本源码目录编译后，运行 `scripts\\test-finder.ps1 -Count 5000000` 和 `Lanpad\\Lanpad.exe --profile-gpu`。查询为 `PhotoArchive123`、`xnhb`、`新年`、`@视频`、`notfound`、`ext:jpg size:>600KB`。GPU 报告保存在 `checks/profile.txt`。绘制包含 Present 等待。横线表示该版没有对应的测试项目。\n"
    yield "10.0.0 使用 155 个示例应用，分别用 --verify-desktop 和 --verify-desktop-cpu 测试 1920 × 1080 桌面网格。每轮预热 12 帧后绘制并读回 90 帧。另测 20 次隐藏再撤销，包含两次配置保存，不含绘制。各测三轮，取各轮 P95 的中位数。--verify-desktop-window 使用实际 Windows 工作区与独立文件夹检查层级、空闲绘制和文件变化。\n"
    yield "9.7.0 和 9.8.0 的灵动岛单独测试。运行 `build.cmd --verify-island` 后，执行 `build\\test92.exe --benchmark-split` 和 `build\\test92.exe --benchmark-split --cpu`。每轮预热 20 帧，分裂与融合各测 120 帧，画布为 988 × 540，包含像素读回。此项与上表的整窗绘制口径不同。\n"
    yield "[分轮数据](tools/benchmarks.json) · [官网图表](https://lanpad.yhclai.cn/#performance)\n"
    for r in releases:
        v = r["version"]
        yield f'## [{v} · {r["title"]}]({REPO}/releases/tag/v{v})\n'
        yield f'{r["date"]} · Windows x64 · {size(r)}\n\n{r["note"]}\n'
        if details(v):
            yield "**实测** "+details(v)+"\n"


def output(name, lines, marked=True):
    file = ROOT/name
    content = "\n".join(lines).rstrip()+"\n"
    old = file.read_text(encoding="utf8") if file.exists() else ""
    if marked:
        start, end = "<!-- history:start -->", "<!-- history:end -->"
        before, rest = old.split(start)
        _, after = rest.split(end)
        content = before+start+"\n"+content+end+after
    if old!=content:
        if "--check" in sys.argv:
            raise SystemExit("Refresh "+name+" with python tools/history.py")
        file.write_bytes(content.encode())


if __name__=="__main__":
    output("docs/index.html",web())
    output("README.md",summary())
    output("CHANGELOG.md",changelog(),False)
