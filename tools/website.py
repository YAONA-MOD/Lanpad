"""Build a self-hosted Lanpad website from the public assets and a verified release."""
from hashlib import sha256
from pathlib import Path
import re
import sys
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
web = root / "docs"
output = root / "dist"
html = (web / "index.html").read_text(encoding="utf-8-sig")
versions = set(re.findall(r'data-version>v(\d+\.\d+\.\d+)<', html))
if len(versions) != 1 or len(sys.argv) != 2:
    raise SystemExit("Usage: python tools/website.py path/to/SHA256SUMS.txt")
version = versions.pop()
exe = (output / f"Lanpad-Setup-{version}.exe").read_bytes()
digest = sha256(exe).hexdigest()
sums = Path(sys.argv[1]).read_text(encoding="utf-8-sig")
if not re.search(rf"^{digest} +\*?Lanpad-Setup\.exe$", sums, re.M | re.I):
    raise SystemExit("Installer does not match the published SHA256SUMS.txt")

package = (output / "Lanpad.lpu").read_bytes()
feed = (output / "stable.bin").read_bytes()
package_digest = sha256(package).hexdigest()
if not re.search(rf"^{package_digest} +\*?Lanpad\.lpu$", sums, re.M | re.I):
    raise SystemExit("Update package does not match SHA256SUMS.txt")
major, minor, patch = map(int, version.split("."))
code = major * 10000 + minor * 100 + patch
fields = feed[:-64].decode("utf-8").splitlines()
if fields[:4] != ["LANFEED1", str(code), str(len(package)), package_digest] or not 5 <= len(fields) <= 7:
    raise SystemExit("Update feed does not match this release")

local = "./download/Lanpad-Setup.exe"
remote = "https://github.com/YAONA-MOD/Lanpad/releases/latest/download/Lanpad-Setup.exe"
if html.count(remote) != 2:
    raise SystemExit("Review both download links in docs/index.html")
html = html.replace("<body>", f'<body data-local-release="{version}">')
html = html.replace(remote, local + "?v=" + version)
html = html.replace('<p class="verify">', '<p class="verify"><a href="./download/SHA256SUMS.txt">本地 SHA-256</a> · ')
html = html.replace("发布说明与 SHA-256 校验值", "GitHub 发布说明")
html = re.sub(r'data-size>[^<]*', f'data-size>{len(exe)/1048576:.2f} MiB', html)

assets = ["style.css", "site.js", "assets/appearance.webp", "assets/demo.mp4", "assets/grid.webp",
          "assets/lan.ico", "assets/lan.svg", "assets/lan.webp", "assets/preview.webp",
          "assets/search.webp", "assets/side.webp"]
bundle = output / "Lanpad-Website.zip"
with ZipFile(bundle, "w", compression=ZIP_DEFLATED, compresslevel=8) as z:
    z.writestr("index.html", html)
    for name in assets:
        z.write(web / name, name)
    z.writestr(f"updates/windows-x64/Lanpad-{version}.lpu", package)
    z.writestr("download/Lanpad-Setup.exe", exe)
    z.writestr("download/SHA256SUMS.txt", f"{digest}  Lanpad-Setup.exe\n")
    z.writestr("download/index.html", f"""<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>下载岚 · 启动台 {version}</title><link rel="icon" href="../assets/lan.ico">
<link rel="stylesheet" href="../style.css"><meta http-equiv="refresh" content="0;url=./Lanpad-Setup.exe?v={version}">
</head><body><main class="sky" style="min-height:100vh;padding-top:15vh"><div class="intro">
<img width="80" height="80" src="../assets/lan.svg" alt=""><h2>岚 · 启动台 {version}</h2>
<p>Windows x64 · 下载后打开安装程序并确认安装。</p>
<div class="actions"><a class="pill download" href="./Lanpad-Setup.exe?v={version}" download>重新下载</a>
<a class="pill watch" href="../#install">安装指南</a></div><a href="./SHA256SUMS.txt">查看 SHA-256 校验值</a>
</div></main></body></html>""")
    z.writestr("updates/windows-x64/stable.bin", feed)
print(bundle.name, version, digest)
