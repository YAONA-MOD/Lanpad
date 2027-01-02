"""Build with publish.cmd. Only the SSH server has the online signing key."""
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
REMOTE = "/usr/local/sbin/lanpad-release"


def send(stream, data):
    stream.write(struct.pack(">I", len(data)) + data)
    stream.flush()


def receive(stream, limit=8192):
    header = stream.read(4)
    if len(header) != 4:
        raise RuntimeError("No response from publisher. Check SSH and server logs.")
    size, = struct.unpack(">I", header)
    if not 0 < size <= limit:
        raise RuntimeError("Invalid publisher response")
    data = stream.read(size)
    if len(data) != size:
        raise RuntimeError("Incomplete publisher response")
    return data


def sha(data):
    return hashlib.sha256(data).hexdigest()


def publish(writer, reader, confirm=None):
    html = (ROOT / "docs/index.html").read_text(encoding="utf-8-sig")
    versions = set(re.findall(r"data-version>v(\d+\.\d+\.\d+)<", html))
    if len(versions) != 1:
        raise ValueError("Inconsistent version on website")
    version = versions.pop()
    a, b, c = map(int, version.split("."))
    code = a * 10000 + b * 100 + c
    file = ROOT / "build/shipping.exe"
    exe = file.read_bytes()
    setup = DIST / f"Lanpad-Setup-{version}.exe"
    if exe not in setup.read_bytes() or (ROOT / "src/release.pub").read_bytes() not in exe:
        raise ValueError("Wrong installer or verification key")
    notes = (ROOT / "tools/release-notes.txt").read_text(encoding="utf-8-sig").strip().splitlines()
    send(writer, json.dumps(dict(version=version, notes=notes, sha256=sha(exe))).encode())
    send(writer, exe)
    signature = receive(reader, 64)
    feed = receive(reader)
    package = b"LANPAD01" + struct.pack("<I", code) + exe + signature
    (DIST / "Lanpad.lpu").write_bytes(package)
    (DIST / "stable.bin").write_bytes(feed)
    subprocess.run([str(file), "--verify-feed"], cwd=ROOT, check=True)
    assets = {"Lanpad-Setup.exe": setup, "Lanpad.lpu": DIST / "Lanpad.lpu", "stable.bin": DIST / "stable.bin"}
    for edition in ("Light", "Offline"):
        variant = DIST / f"Lanpad-{edition}-{version}.exe"
        if variant.is_file():
            assets[f"Lanpad-{edition}.exe"] = variant
    if code == 40404:
        for folder in ("v2", "legacy"):
            assets[f"Lanpad-{folder}.lpu"] = DIST / folder / "Lanpad.lpu"
            assets[f"stable-{folder}.bin"] = DIST / folder / "stable.bin"
    sums = DIST / "SHA256SUMS.txt"
    sums.write_text("".join(f"{sha(path.read_bytes())}  {name}\n" for name, path in assets.items()), encoding="ascii")
    subprocess.run([sys.executable, str(ROOT / "tools/website.py"), str(sums)], cwd=ROOT, check=True)
    if confirm is not None:
        confirm()
    send(writer, (DIST / "Lanpad-Website.zip").read_bytes())
    result = json.loads(receive(reader))
    if result != {"version": version, "package": sha(package), "installer": sha(setup.read_bytes())}:
        raise RuntimeError("Server did not confirm the expected deployment")
    print("Published", version, result["installer"])


if __name__ == "__main__":
    if len(sys.argv) != 2 or not re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9_@.-]*", sys.argv[1]):
        sys.exit("Usage: python tools/publish.py user@server")
    # OpenSSH handles authentication, known_hosts and SSH config aliases.
    with subprocess.Popen(["ssh", "-T", "-o", "StrictHostKeyChecking=yes", sys.argv[1], REMOTE],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        publish(process.stdin, process.stdout)
        process.stdin.close()
        if process.wait():
            sys.exit("SSH publisher failed")
