# Third-party notices

- The phonetic lookup data in src/phonetics.bin was generated using [pypinyin](https://github.com/mozillazg/python-pinyin). Its [MIT notice](third_party/pypinyin-LICENSE.txt) is included in the installer.
- Product names, trademarks and icons depicted in the website's illustrative launcher grid, screenshots and video belong to their respective owners. They illustrate application recognition and are not a downloadable icon pack or part of the MIT grant. No affiliation or endorsement is implied. The Windows launcher loads application artwork locally.
- The mountain landscape in docs/assets/lan.webp was generated for this website using OpenAI image generation. The demo uses a curated sample layout and does not ship any user profile.

## AirPods integration

- LanpadAir is a separate GPLv3 executable adapted from [WPods v0.4.5](https://github.com/FPNDev/wpods/tree/06671c10a2beb8c8179cb21a697dad31a618c5e8). The modified service has a distinct name and local pipe, a restricted message set and a separate installer. The desktop app, updater and virtual microphone are excluded. The installer provides LanpadAir-source.zip with its corresponding source, build instructions, GPLv3 license and runtime notices. The same archive is embedded in the update executable and available via `Lanpad.exe --air-source`.
- The unmodified [usbip-win2 v0.9.8.1 installer](https://github.com/vadimgrn/usbip-win2/releases/tag/v.0.9.8.1) is included in the offline installer and downloaded on demand by the lightweight edition under the [BSD 2-Clause license](third_party/USBIP-LICENSE.txt), copyright 2021–2026 Vadym Hrynchyshyn. The archive includes this notice.
- The launcher interoperates with the local [NTPods IPC](https://github.com/arctumn/ntpods/blob/main/windows/ipc/src/lib.rs) and [WPods pipe](https://github.com/FPNDev/wpods/blob/v0.4.5/src/WPods.Service/Protocol.cs) interfaces. No NTPods driver or executable is bundled.
