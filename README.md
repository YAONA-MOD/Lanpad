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

- 4.4.0 至 4.4.3 用户可在「设置 → 系统 → 软件更新」先升级到 4.4.4，重启后再检查更新即可升级到 4.4.6。4.3.1 及更早版本建议使用官网安装器原位升级。
- 离线升级时，4.3.1 至 4.4.2 选择 4.4.4 发布页的 Lanpad-legacy.lpu，4.4.3 选择 Lanpad-v2.lpu。将文件改名为 Lanpad.lpu，放进原安装目录的 Updates 文件夹，完全退出后再启动。4.4.4 和后续版本使用新发布页的 Lanpad.lpu。
- 从 4.4 起，启动后及运行期间每 6 小时通过 HTTPS 向 lanpad.yhclai.cn 检查更新。可在「设置 → 系统 → 软件更新」关闭自动检查或手动检查。检查不上传本地应用清单、布局或搜索记录。
- 发现新版后，可推迟 24 小时提醒或跳过此版本。确认更新后自动下载、核验并重启。新版启动失败时尝试恢复上个版本。更新沿用原目录和 data。

## 4.4 的日常使用

- **应用和文件夹**　首次启动和运行期间会在后台扫描应用并生成图标。长按约半秒进入整理，拖入文件夹或 Dock，点「完成」退出。失效项目自动隐藏。
- **应用来源与筛选**　4.4.2 起，岚会检查个人和公共开始菜单、桌面快捷方式、Windows 打包应用和注册表 App Paths。相同目标和参数的重复入口合并，同名不同目标保留。安装维护工具、系统诊断工具和帮助网页默认隐藏。到「设置 → 应用管理」可单独恢复自动隐藏的应用，或手动隐藏、恢复其他项目。
- **重复入口**　4.4.6 会在后台核对快捷方式目标、启动参数、Windows 安装器转发目标和部分应用版本。仅表示启动来源的已知参数可忽略，独立配置和不同功能会保留。同名不同版本的快捷方式在能读取版本时标注版本号。全盘扫描发现与快捷方式目标同文件名的程序时，会检查文件身份，小于等于 8 MiB 的候选还可在本地逐字节比对。重复项只从显示列表中折叠，优先保留已整理的入口。可到「设置 → 应用管理 → 自动隐藏的应用」点击「重复入口 · 恢复」单独恢复。
- **全盘自动发现**　4.4.5 起，启动时先检查快捷方式等常规来源，随后在后台轮流扫描有盘符的本地固定盘和可移动盘。运行期间约每 6 小时重扫，插拔磁盘也会触发检查。新入口分批追加到原有布局末尾，拖动和翻页期间暂缓刷新。到「设置 → 应用管理 → 应用来源与筛选」查看进度或关闭「扫描全部本地磁盘」，点「检查应用与修复路径」可手动检查。
- **扫描范围**　全盘任务查找带图形界面的 EXE，读取程序头和版本信息，不运行发现的程序，不上传扫描结果。跳过网络盘、系统及缓存目录、目录链接、离线文件和无权限访问的路径。安装包和更新器等会被过滤，疑似辅助程序和同名副本可到「自动隐藏的应用」里查看。识别可能有遗漏，仍可指定目录。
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
- 在 PowerShell 运行 `./scripts/test-discovery.ps1` 可独立验证应用扫描、深层目录、队列取消、重名处理、筛选、持久化和多屏布局。测试只在 build 下创建临时样例。

## 在新电脑上发布

发布电脑需要上面的 Windows 构建环境、Python 3 和 OpenSSH 客户端。先核实服务器 SSH 主机指纹并完成一次正常登录。新电脑无需导入应用签名私钥。SSH 账户须有执行服务器发布程序的权限。

1. 更新程序与安装器的版本号、官网版本和 tools/release-notes.txt（1 至 3 行）。
2. 在项目根目录运行下列命令。可以把 lanpad-server 换成已验证的 SSH 配置别名或 用户名@服务器。双击 publish.cmd 也能输入 SSH 目标。
3. 确认最后的公网检查成功。GitHub 发布独立进行，可使用 dist 下的安装器（上传名 Lanpad-Setup.exe）、Lanpad.lpu、stable.bin 和 SHA256SUMS.txt。

~~~powershell
.\publish.cmd lanpad-server
~~~

publish.cmd 编译程序和安装器，通过一次 SSH 连接向服务器请求签名。程序校验签名后，工具再上传网站和安装包，服务器最后替换版本清单。服务器拒绝重复发布和降级。只生成安装器可执行 build.cmd 和 package.cmd，不会连接服务器。

## 维护更新服务

- 服务器上的 /usr/local/sbin/lanpad-release 对应 tools/server_release.py，仅供获授权的 SSH 账户执行。依赖 Python 3 和 cryptography。私钥仅保存在服务器的 /var/lib/lanpad-publisher/signer.pem，部署前应安排该目录的受保护灾备。迁移服务器时须保留原密钥和公钥。不要将私钥放进网站或仓库。Windows 安装器的 Authenticode 签名与应用内校验相互独立。
- 4.4.4 起使用 updates/windows-x64/v3/。保留 updates/windows-x64/ 和其 v2/ 子目录中的 stable.bin 及 Lanpad-4.4.4.lpu，供旧版升级。若需恢复旧入口，分别使用 4.4.4 发布页的 legacy、v2 清单和对应更新包，恢复成上述文件名。不要清空旧目录。服务端发布程序只在 4.4.4 这一过渡版接受三条通道的文件。
- 静态官网位于 docs，可用 python -m http.server 8080 --directory docs 预览。tools/website.py 为自托管官网生成本地下载链接，GitHub Pages 镜像使用 GitHub Releases。

## 授权

项目原创代码采用 [MIT](LICENSE) 许可证。第三方数据及演示素材见 [使用说明](THIRD_PARTY.md)。

