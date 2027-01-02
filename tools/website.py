"""Build a self-hosted Lanpad website from the public assets and a verified release."""
from hashlib import sha256
from pathlib import Path
import re
import os
import urllib.request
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

# Legacy clients can only verify the frozen 4.4.4 bridge. All later releases
# must leave both original URLs in place and publish exclusively under v3/.
bridge = version == "4.4.4"
major, minor, patch = map(int, version.split("."))
code = major * 10000 + minor * 100 + patch
if code < 40404:
    raise SystemExit("Refusing to overwrite the legacy update channel")


def read_channel(folder, asset, manifest):
    package = (folder / "Lanpad.lpu").read_bytes()
    feed = (folder / "stable.bin").read_bytes()
    for filename, data in [(asset, package), (manifest, feed)]:
        if filename and not re.search(rf"^{sha256(data).hexdigest()} +\*?{re.escape(filename)}$", sums, re.M | re.I):
            raise SystemExit(f"{filename} does not match SHA256SUMS.txt")
    fields = feed[:-64].decode("utf-8").splitlines()
    header = ["LANFEED1", str(code), str(len(package)), sha256(package).hexdigest()]
    if fields[:4] != header or not 5 <= len(fields) <= 7:
        raise SystemExit("Update feed does not match this release")
    return package, feed


package, feed = read_channel(output, "Lanpad.lpu", "stable.bin")
tracks = [("v3/", package, feed)]
if bridge:
    for folder, prefix in [("v2", "v2/"), ("legacy", "")]:
        older, old_feed = read_channel(output / folder, f"Lanpad-{folder}.lpu", f"stable-{folder}.bin")
        if package[:-64] != older[:-64] or package == older:
            raise SystemExit("Bridge payload mismatch")
        tracks.append((prefix, older, old_feed))

# The signing service checks that the compatibility installer contains the complete
# program. Keep its URL intact. Switch the main links only after verifying both mirrors.
primary = f"Lanpad-Setup.exe?v={version}"
checksum = "SHA256SUMS.txt"
size = len(exe)
remote = "https://github.com/YAONA-MOD/Lanpad/releases/latest/download/"
if any(html.count(remote + name) != 2 for name in ("Lanpad-Light.exe", "Lanpad-Offline.exe")):
    raise SystemExit("Review desktop and offline download links in docs/index.html")
if os.environ.get("LANPAD_LOCAL_VARIANTS") == "1":
    checks = []
    for edition in ("Light", "Offline"):
        name = f"Lanpad-{edition}.exe"
        path = output / f"Lanpad-{edition}-{version}.exe"
        data = path.read_bytes()
        checks.append(f"{sha256(data).hexdigest()}  {name}")
        if checks[-1] not in sums.splitlines():
            raise SystemExit(f"Unexpected variant: {name}")
        if edition == "Light":
            size = len(data)
        else:
            html = re.sub(r'data-offline-size>[^<]*', f'data-offline-size>{len(data)/1048576:.2f} MiB', html)
    checksum = f"v{version}/SHA256SUMS.txt"
    request = urllib.request.Request(f"https://lanpad.yhclai.cn/download/{checksum}",
                                     headers={"Cache-Control": "no-cache", "User-Agent": "Lanpad-release-verifier"})
    with urllib.request.urlopen(request, timeout=30) as response:
        if response.read(1024).decode("ascii").splitlines() != checks:
            raise SystemExit("Staged installer checksums do not match this build")
    primary = f"v{version}/Lanpad-Light.exe"
    html = html.replace(remote + "Lanpad-Offline.exe", f"./download/v{version}/Lanpad-Offline.exe")
html = html.replace("<body>", f'<body data-local-release="{version}">')
html = html.replace(remote + "Lanpad-Light.exe", "./download/" + primary)
html = html.replace('<p class="verify">', f'<p class="verify"><a href="./download/{checksum}">本地 SHA-256</a> · ')
html = html.replace("发布说明与 SHA-256 校验值", "GitHub 发布说明")
html = re.sub(r'data-size>[^<]*', f'data-size>{size/1048576:.2f} MiB', html)

assets = ["style.css", "site.js", "assets/appearance.webp", "assets/demo.mp4", "assets/grid.webp",
          "assets/lan.ico", "assets/lan.png", "assets/lan.svg", "assets/lan.webp", "assets/preview.webp",
          "assets/search.webp", "assets/side.webp"]
bundle = output / "Lanpad-Website.zip"
with ZipFile(bundle, "w", compression=ZIP_DEFLATED, compresslevel=8) as z:
    z.writestr("index.html", html)
    for name in assets:
        z.write(web / name, name)
    for prefix, payload, _ in tracks:
        z.writestr(f"updates/windows-x64/{prefix}Lanpad-{version}.lpu", payload)
    z.writestr("download/Lanpad-Setup.exe", exe)
    z.writestr("download/SHA256SUMS.txt", f"{digest}  Lanpad-Setup.exe\n")
    z.writestr("download/index.html", f"""<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>下载岚 · 启动台 {version}</title><link rel="icon" href="../assets/lan.ico?v=772">
<link rel="stylesheet" href="../style.css"><meta http-equiv="refresh" content="0;url=./{primary}">
</head><body><main class="sky" style="min-height:100vh;padding-top:15vh"><div class="intro">
<img width="80" height="80" src="../assets/lan.png?v=772" alt=""><h2>岚 · 启动台 {version}</h2>
<p>Windows x64 · 下载后打开安装程序并确认安装。</p>
<div class="actions"><a class="pill download" href="./{primary}" download>重新下载</a>
<a class="pill watch" href="../#install">安装指南</a></div><a href="./{checksum}">查看 SHA-256 校验值</a>
</div></main></body></html>""")
    for prefix, _, manifest in tracks:
        z.writestr(f"updates/windows-x64/{prefix}stable.bin", manifest)
print(bundle.name, version, digest)
