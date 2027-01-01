"""Incremental counters for the self-hosted site. Only publish aggregates."""
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile

LOG = Path("/www/wwwlogs/lanpad.yhclai.cn.log")
WEB = Path("/www/wwwroot/lanpad.yhclai.cn")
STATE = Path("/var/lib/lanpad-stats")
LINE = re.compile(rb'^[^"]*\[([^]]+)\] "GET ([^ ]+) HTTP/[\d.]+" (200|304) (\d+) "[^"]*" "([^"]*)"')
AUTO = re.compile(rb'bot|spider|crawler|curl/|wget/|python|headless|lighthouse|powershell|monitor|scanner|go-http-client|httpx|node-fetch|axios|lanpad-qa|^-$', re.I)


def consume(state, stream, sizes):
    info = os.fstat(stream.fileno())
    pos = state.get("offset", 0)
    def fingerprint(end):
        stream.seek(max(0, end-96))
        return hashlib.sha256(stream.read(min(end, 96))).hexdigest()
    if (info.st_ino != state.get("inode") or info.st_size < pos
            or fingerprint(pos) != state.get("tail")):
        pos = 0
    stream.seek(pos)
    while pos < info.st_size:
        line = stream.readline()
        if not line.endswith(b"\n"):
            break
        pos = stream.tell()
        match = LINE.match(line)
        if not match:
            continue
        stamp, target, status, length, agent = match.groups()
        if not agent or AUTO.search(agent):
            continue
        path = target.split(b"?", 1)[0]
        if path in (b"/", b"/index.html"):
            field = "views"
        elif path == b"/download/Lanpad-Setup.exe" and status == b"200" and int(length) in sizes:
            field = "downloads"
        else:
            continue
        day = dt.datetime.strptime(stamp.decode("ascii"), "%d/%b/%Y:%H:%M:%S %z").date().isoformat()
        counts = state["days"].setdefault(day, {"views": 0, "downloads": 0})
        counts[field] += 1
    state.update(offset=pos, inode=info.st_ino, tail=fingerprint(pos))


def save(path, data, mode):
    with tempfile.NamedTemporaryFile(mode="w", dir=path.parent, delete=False) as f:
        json.dump(data, f, separators=(",", ":"))
        f.flush()
        os.fsync(f.fileno())
        os.fchmod(f.fileno(), mode)
    os.replace(f.name, path)


def main():
    import fcntl
    db = STATE / "counts.json"
    with (STATE / "lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        state = json.loads(db.read_bytes()) if db.exists() else {"days": {}, "sizes": []}
        sizes = set(state["sizes"])
        sizes.update(r["bytes"] for r in json.loads((STATE / "releases.json").read_bytes()))
        sizes.add((WEB / "download/Lanpad-Setup.exe").stat().st_size)
        state["sizes"] = sorted(sizes)
        with LOG.open("rb") as log:
            if state.get("inode") and os.fstat(log.fileno()).st_ino != state["inode"]:
                for old in LOG.parent.glob("lanpad.yhclai.cn*"):
                    if old.is_file() and old.stat().st_ino == state["inode"]:
                        with old.open("rb") as rotated:
                            consume(state, rotated, sizes)
                        break
            consume(state, log, sizes)
        save(db, state, 0o600)
        days = state["days"]
        if days:
            now = dt.datetime.now(dt.timezone(dt.timedelta(hours=8)))
            totals = {key: sum(day[key] for day in days.values()) for key in ("views","downloads")}
            trend = []
            for offset in range(6,-1,-1):
                day = (now.date()-dt.timedelta(days=offset)).isoformat()
                if day >= min(days):
                    point = days.get(day, {})
                    trend.append(dict(date=day, views=point.get("views",0), downloads=point.get("downloads",0)))
            save(WEB / "stats.json", dict(totals, trend=trend, since=min(days), updated=now.isoformat(timespec="minutes")), 0o644)


if __name__ == "__main__":
    main()
