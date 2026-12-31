# <img src="docs/assets/lan.svg" width="48" height="48" align="center" alt=""> 岚 · 启动台 / Lanpad

Windows 原生桌面启动器，使用 C++20、Win32、Direct3D 11、Direct2D 和 DirectComposition 构建。支持拼音搜索、液态玻璃、文件夹和多窗口 Dock。

[官网](https://lanpad.yhclai.cn/) · [GitHub Pages 镜像](https://yaona-mod.github.io/Lanpad/) · [下载 Windows x64 安装包](https://github.com/YAONA-MOD/Lanpad/releases/latest/download/Lanpad-Setup.exe) · [发布记录](https://github.com/YAONA-MOD/Lanpad/releases) · [反馈问题](https://github.com/YAONA-MOD/Lanpad/issues)

![岚启动台的示例应用布局](docs/assets/preview.webp)

## 安装

下载最新正式版中的 **Lanpad-Setup.exe**，运行并确认安装。点「更改位置」可选安装目录。选择 D:\软件 会自动安装到 D:\软件\Lanpad，选中已有的 Lanpad 文件夹不会重复嵌套。默认位置为 `%LOCALAPPDATA%\Programs\Lanpad`，创建开始菜单快捷方式。无需注册。安装器暂无 Authenticode 签名，可用 PowerShell 的 `Get-FileHash .\Lanpad-Setup.exe -Algorithm SHA256` 与发布页校验值比对。

使用安装器升级前先从系统托盘退出程序。安装器保留原安装目录中的 data。便携版的个人数据不会自动复制，建议先在「设置 → 数据」中导出布局。删除程序前请备份 data，退出托盘后可删除安装目录和开始菜单快捷方式。

| 默认快捷键 | 操作 |
| --- | --- |
| Ctrl + Alt + J | 展开或收起启动台 |
| Ctrl + Alt + K | 打开独立搜索框 |
| Ctrl + Alt + O | 预览建议分类，确认后应用 |
| Ctrl + 逗号 | 在启动台中打开设置 |
| F3 | 在搜索结果中预览文件 |
| Esc | 返回或收起 |

## 软件更新

- 4.3.1 及更早版本请先运行一次新版安装器，选用原来的安装目录。支持离线升级的版本也可将对应发布页的 `Lanpad.lpu` 放入程序旁的 Updates 目录，退出并重新启动。
- 4.4.0 至 4.4.2 会先升级到 4.4.3，再从新通道获取后续版本。需要离线升级的 4.3.1 用户请使用 [4.4.3 发布页](https://github.com/YAONA-MOD/Lanpad/releases/tag/v4.4.3) 的 `Lanpad.lpu` 离线升级。
- 从 4.4 起，启动后及运行期间每 6 小时通过 HTTPS 向 lanpad.yhclai.cn 检查更新。可在「设置 → 系统 → 软件更新」关闭自动检查或手动检查。检查不上传本地应用清单、布局或搜索记录。
- 发现新版后，可推迟 24 小时提醒或跳过此版本。确认更新后自动下载、核验并重启。新版启动失败时尝试恢复上个版本。更新沿用原目录和 data。

## 4.4 的日常使用

- **应用和文件夹**　首次启动和运行期间会在后台扫描应用并生成图标。长按约半秒进入整理，拖入文件夹或 Dock，点「完成」退出。失效项目自动隐藏。
- **应用来源与筛选**　4.4.2 起，岚会检查个人和公共开始菜单、桌面快捷方式、Windows 打包应用和注册表 App Paths。相同目标和参数的重复入口合并，同名不同目标保留。安装维护工具、系统诊断工具和帮助网页默认隐藏。到「设置 → 应用管理」可单独恢复自动隐藏的应用，或手动隐藏、恢复其他项目。
- **便携软件**　在「应用来源与筛选 → 自定义应用目录」中选择本地目录，扫描本级和下两级中的程序、快捷方式和游戏入口。移除目录不会删除程序文件。扫描结果保存在 data/discovered.tsv，筛选偏好保存在 data/sources.tsv。新增入口追加到已有布局末尾。
- **外观与动效**　「外观 → 主题与桌面」提供六套预设。导出 .lantheme 可保存本屏的外观、网格、动效、手势、Dock 和桌面联动。应用排列另行导出。「动效」可调弹性、阻尼和速度。
- **图标**　「图标 → 图标包与增强」支持本地 PNG 和 ICO 图标包，也可选择本地 2× 增强。单独指定的图标优先，低分辨率源的细节不能保证完全恢复。
- **动态 Dock**　在「布局」中开启，选择底部或两侧。支持自动隐藏、拖动停靠、悬停预览、窗口切换和最小化。按 Shift 单击可请求再启动应用。每块屏幕单独保存位置，同一时刻显示在一个屏幕上。
- **搜索与工作流**　试试 ps、ae、bl、@图片、@最近、#AI、>截图。右键应用加入工作流，或在「快捷键 → 搜索与指令」中添加本地工程。用 >工作流1 打开一组。最多三组，每组六项。

## 隐私

应用的设置、布局和图标缓存保存在程序旁的 data 目录。历史记录、Windows 文件索引、分时排序和正文搜索可选。正文搜索默认关闭，开启后可在所选本地项目目录中检索 UTF-8 的 TXT 和 Markdown。每个文件最多读取 64 KiB，单次扫描上限 4 MiB，正文索引仅存于内存。请勿在公开的问题报告中附上真实应用清单、工程路径、配置或未处理的测试输出。

## 从源码构建

在 Windows x64 安装 Visual Studio 2022 的 C++ 桌面开发组件及 Windows SDK，确保含 fxc.exe、rc.exe 和 Windows ADO 类型库。在仓库根目录的 PowerShell 执行

```powershell
.\build.cmd
.\Lanpad\Lanpad.exe
```

编译输出到 Lanpad 目录。重编前请先退出正在运行的实例。程序静态链接 C++ 运行库，无需浏览器运行时。自编译的可执行文件可以直接运行，普通构建不需要发布密钥。

- src/main.cpp 负责窗口与交互，src/liquid.hlsl 和 src/render.h 负责材质与绘制。src/find.h、src/project.inl 及 src/flows.inl 负责搜索和工作流。
- src/edge_weights.h 是随源码提供的模型参数。可选的 tools/train_edges.py 使用 Python 和 NumPy 在合成轮廓上训练，不需要用户图片。
- [应用图标](docs/assets/lan.svg) 以山峰、流云和月亮为图案。Windows 的 17 档图标已随源码提供。若要重新生成，在仓库根目录执行 `npm install --no-save --no-package-lock @resvg/resvg-js@2.6.2` 和 `node tools/brand.cjs`。普通编译无需 Node.js。
- --verify、--demo 和窗口压力测试使用开发时的特定布局数据。仓库未附带个人测试数据，请勿在空白配置上运行这些测试。官网演示使用专门构造的示例布局。
- 在 PowerShell 运行 `./scripts/test-discovery.ps1` 可独立验证应用扫描、重名处理、筛选、持久化和多屏布局。测试只在 build 下创建临时样例。

## 更换发布电脑

发布工具适用于 Windows x64 和 PowerShell 7.4 及以上版本。普通编译无需密钥。发布私钥和解锁文件都不能放在仓库、官网或构建产物中。

1. 在新电脑上检出可信源码，分别取回离线保存的加密备份（Lanpad-v2.p8）和解锁文件（Lanpad-v2.key）。请分开保管，拿到两者即可签发更新。
2. 双击 scripts/Import-ReleaseKey.cmd，依次选择上述文件。也可以运行下方命令。导入工具核对 src/release.pub 后将发布凭据保存到当前用户的本地应用数据目录，使用 Windows DPAPI 保护。换机时请重新导入，不能直接复制 DPAPI 缓存。
3. 在仓库根目录执行最后一条命令验证本机密钥。发布工具不会在密钥缺失时生成新密钥。先验证新机能发布，再停用旧机。

~~~powershell
pwsh -NoProfile -File scripts/Import-ReleaseKey.ps1 -Backup X:\Lanpad-v2.p8 -Unlock Y:\Lanpad-v2.key
pwsh -NoProfile -File tools/package.ps1
~~~

## 版本发布

- 更新版本号及 tools/release-notes.txt（1 至 3 行），执行 build.cmd 和 package.cmd。安装包、Lanpad.lpu 和 stable.bin 位于 dist。用 Lanpad/Lanpad.exe --verify-feed 验证本地版本清单和更新包。
- 4.4.3 是一次性过渡版。其两个通道使用不同的签名，载荷为同一程序。旧密钥仅用于签发这一次过渡包。后续发布只用新密钥。
- **保留旧入口**。服务器上的 updates/windows-x64/stable.bin 和 updates/windows-x64/Lanpad-4.4.3.lpu 必须长期指向旧密钥签发的 4.4.3。迁站时可从 4.4.3 发布页取回 stable-legacy.bin 和 Lanpad.lpu，对照 SHA256SUMS.txt 后分别恢复为上述文件。不得用新版清单覆盖这两个文件。
- 从 4.4.3 起，客户端只读取 updates/windows-x64/v2/ 下的更新。4.4.3 发布页的 Lanpad-v2.lpu 和 stable-v2.bin 对应新通道。自 4.4.4 起，常规发布恢复使用 Lanpad.lpu 文件名。

## 官网部署

- `docs` 是静态官网，可用 `python -m http.server 8080 --directory docs` 预览。GitHub Pages 镜像直接链接 GitHub Releases。
- 自托管站点需备齐上述三个 dist 文件和包含安装器（Lanpad-Setup.exe）、更新包（Lanpad.lpu）的 SHA256SUMS.txt。运行 python tools/website.py SHA256SUMS.txt 验证版本及摘要，生成 dist/Lanpad-Website.zip。先上传 updates/windows-x64/v2/ 下带版本号的包和官网文件，保留旧包，最后原子替换 v2/stable.bin。不要使用会清除目标目录额外文件的同步方式。服务器无需运行 Python。
- 官网优先提供同版本的本地安装包。若检测到更新的 GitHub 正式版，首页按钮会切换到该版的下载链接。每次更新自托管安装包，需重新生成并部署压缩包。访问 [本地下载页](https://lanpad.yhclai.cn/download/) 可直接获取服务器上的版本。

## 授权

项目原创代码采用 [MIT](LICENSE) 许可证。第三方数据及演示素材见 [使用说明](THIRD_PARTY.md)。

