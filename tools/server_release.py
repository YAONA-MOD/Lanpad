#!/usr/bin/python3 -I
"""Run over authenticated SSH only. No listener, HTTP endpoint or arbitrary signing API."""
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import sys
import tempfile
from zipfile import ZipFile
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

STATE = Path("/var/lib/lanpad-publisher")
ROOT = Path("/www/wwwroot/lanpad.yhclai.cn")
TRACK = "updates/windows-x64/v3/"
ASSETS = ("style.css", "site.js", "assets/appearance.webp", "assets/demo.mp4", "assets/grid.webp",
          "assets/lan.ico", "assets/lan.png", "assets/lan.svg", "assets/lan.webp", "assets/preview.webp",
          "assets/search.webp", "assets/side.webp")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def receive(limit):
    size, = struct.unpack(">I", sys.stdin.buffer.read(4))
    require(0 < size <= limit, "Invalid request size")
    data = sys.stdin.buffer.read(size)
    require(len(data) == size, "Incomplete upload")
    return data


def send(data):
    sys.stdout.buffer.write(struct.pack(">I", len(data)) + data)
    sys.stdout.buffer.flush()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def sign(key, data):
    der = key.sign(data, ec.ECDSA(hashes.SHA256()))
    return b"".join(x.to_bytes(32, "big") for x in utils.decode_dss_signature(der))


def verify(key, data):
    require(len(data) >= 80, "Short signed file")
    der = utils.encode_dss_signature(int.from_bytes(data[-64:-32], "big"), int.from_bytes(data[-32:], "big"))
    key.verify(der, data[:-64], ec.ECDSA(hashes.SHA256()))


def fields(code, package, notes):
    return "\n".join(["LANFEED1", str(code), str(len(package)), digest(package), *notes]).encode()


def check_version(code):
    for path in (TRACK, "updates/windows-x64/v2/", "updates/windows-x64/"):
        feed = ROOT / path / "stable.bin"
        if feed.exists():
            require(code > int(feed.read_bytes().split(b"\n")[1]), "Release is not newer than live version")
            break


def deploy(files, order, version):
    # Only allow exact, prevalidated paths. Stage files on the same filesystem.
    work = Path(tempfile.mkdtemp(prefix="lanpad-" + version + "-", dir="/www"))
    saved = work / "prior"
    saved.mkdir()
    changed = []
    try:
        for name in order:
            target = ROOT / name
            require(target.resolve() == target, "Unexpected symbolic link")
            target.parent.mkdir(mode=0o755, parents=True, exist_ok=True)
            if target.exists():
                if name.endswith(".lpu"):
                    require(target.read_bytes() == files[name], "Versioned package already exists")
                prior = saved / name
                prior.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(target, prior)
            staged = work / name
            staged.parent.mkdir(parents=True, exist_ok=True)
            staged.write_bytes(files[name])
            staged.chmod(0o644)
        for name in order:
            os.replace(work / name, ROOT / name)
            changed.append(name)
        for name in order:
            require((ROOT / name).read_bytes() == files[name], "Deployment check failed")
    except Exception:
        for name in reversed(changed):
            prior = saved / name
            if prior.exists():
                os.replace(prior, ROOT / name)
            else:
                (ROOT / name).unlink()
        raise


def main():
    metadata = json.loads(receive(4096))
    version, notes = metadata["version"], metadata["notes"]
    require(re.fullmatch(r"[1-9]\d{0,2}\.(?:0|[1-9]\d?)\.(?:0|[1-9]\d?)", version), "Bad version")
    a, b, c = map(int, version.split("."))
    code = a * 10000 + b * 100 + c
    require(code >= 40404 and isinstance(notes, list) and 1 <= len(notes) <= 3, "Bad release")
    require(all(isinstance(n, str) and 1 <= len(n) <= 29 and n.isprintable() for n in notes), "Bad notes")
    check_version(code)
    exe = receive(60 * 1024 * 1024)
    key = serialization.load_pem_private_key((STATE / "signer.pem").read_bytes(), password=None)
    pub = key.public_key()
    blob = b"ECS1\x20\0\0\0" + pub.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)[1:]
    require(exe.startswith(b"MZ") and blob in exe and digest(exe) == metadata["sha256"], "Invalid program or public key")
    body = b"LANPAD01" + struct.pack("<I", code) + exe
    package = body + sign(key, body)
    text = fields(code, package, notes)
    manifest = text + sign(key, text)
    verify(pub, package)
    verify(pub, manifest)
    send(package[-64:])
    send(manifest)

    # The client verifies both signatures with the newly built application before sending the site.
    paths = [TRACK]
    if code == 40404:
        paths.extend(["updates/windows-x64/v2/", "updates/windows-x64/"])
    feeds = [p + "stable.bin" for p in paths]
    packages = [p + "Lanpad-" + version + ".lpu" for p in paths]
    page = ["download/Lanpad-Setup.exe", "download/SHA256SUMS.txt", "download/index.html", "index.html"]
    order = packages + list(ASSETS) + page + feeds
    with ZipFile(io.BytesIO(receive(128 * 1024 * 1024))) as archive:
        require(sorted(archive.namelist()) == sorted(order), "Unexpected website files")
        require(sum(x.file_size for x in archive.infolist()) <= 192 * 1024 * 1024, "Oversized website")
        files = {n: archive.read(n) for n in order}
    require(files[packages[0]] == package and files[feeds[0]] == manifest, "Wrong signed release")
    if code == 40404:
        for i, filename in [(1, "v2.pub"), (2, "legacy.pub")]:
            pinned = (STATE / filename).read_bytes()
            legacy_key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), b"\x04" + pinned[8:])
            old, info = files[packages[i]], files[feeds[i]]
            verify(legacy_key, old)
            verify(legacy_key, info)
            require(old[:-64] == body and info[:-64] == fields(code, old, notes), "Bridge mismatch")
    installer = files[page[0]]
    require(installer.startswith(b"MZ") and exe in installer, "Installer does not contain signed program")
    require(files[page[1]].decode().split() == [digest(installer), "Lanpad-Setup.exe"], "Wrong installer checksum")
    require(('data-local-release="' + version + '"').encode() in files["index.html"], "Wrong site version")
    with (STATE / "publish.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        check_version(code)
        deploy(files, order, version)
    send(json.dumps({"version": version, "package": digest(package), "installer": digest(installer)}).encode())


if __name__ == "__main__":
    main()
