#!/usr/bin/env python3
"""Put a finished release (tools/release.py) on the website, and see the server take it.

    python3 tools/deploy.py --dry-run dist/release-COMMIT     what it would do
    python3 tools/deploy.py dist/release-COMMIT

The upload goes through a site saved in WinSCP, which keeps its login: none is asked for, read or
kept here. The packages go first and the two manifests (update.json, server-update.json) last, so
nobody is offered a file that isn't there yet. The server takes the version by itself when an admin
has once told it to: /update auto 60, in the game.

Settings, in ~/.config/aura/deploy.ini (or --config FILE), never in the repository:

    [deploy]
    site = NAME                the site's name in WinSCP
    remote = /path/on/it       where the website's files are
    url = https://example.org  the website's address
    log = https://...          the server's log, when it's public (optional)
    winscp = /path/WinSCP.com  (optional)
"""

import argparse
import configparser
import hashlib
import json
import re
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

MANIFESTS = ("update.json", "server-update.json")
WINSCP = "/mnt/c/Program Files (x86)/WinSCP/WinSCP.com"
AGENT = {"User-Agent": "deploy", "Cache-Control": "no-cache"}
LOG_TAIL = 4 << 20


def settings(path):
    ini = configparser.ConfigParser(interpolation=None)
    if not ini.read(path, encoding="utf-8") or "deploy" not in ini:
        raise SystemExit(f"No [deploy] settings in {path}. See the top of tools/deploy.py.")
    s = dict(ini["deploy"])
    missing = [k for k in ("site", "remote", "url") if not s.get(k)]
    if missing:
        raise SystemExit(f"{path} lacks: {', '.join(missing)}")
    for k in ("site", "remote"):
        if any(c in s[k] for c in '"\r\n%'):
            raise SystemExit(f"{path}: {k} can't have quotes, percent signs or line ends")
    s["url"], s["remote"] = s["url"].rstrip("/"), s["remote"].rstrip("/") + "/"
    s.setdefault("winscp", WINSCP)
    return s


def packages(manifest):
    return [v for v in manifest.values() if isinstance(v, dict) and "url" in v]


def check(release, untested):
    """The release's website folder and version, once everything in it is as its manifests say."""
    site = release / "web-site"
    report = release / "RELEASE.txt"
    if not site.is_dir() or not report.is_file():
        raise SystemExit(f"{release} isn't a finished release (no web-site or RELEASE.txt)")
    text = report.read_text(encoding="utf-8")
    if "Passed on" not in text and not untested:
        raise SystemExit("The release's smoke test didn't run. --untested deploys it anyway.")
    commits = set()
    for name in MANIFESTS:
        manifest = json.loads((site / name).read_text(encoding="utf-8"))
        commits.add(manifest["commit"])
        for p in packages(manifest):
            data = (site / p["url"]).read_bytes()
            if len(data) != p["size"] or hashlib.sha256(data).hexdigest() != p["sha256"]:
                raise SystemExit(f"{p['url']} isn't what {name} says")
    if len(commits) != 1 or text.split()[1] != next(iter(commits)):
        raise SystemExit("The game's, the server's and the report's versions differ")
    return site, commits.pop(), text


def fetch(url, tail=None):
    request = urllib.request.Request(url, headers=AGENT | ({"Range": f"bytes=-{tail}"} if tail else {}))
    with urllib.request.urlopen(request, timeout=30) as r:
        return r.read()


def live_version(s, name="update.json"):
    try:
        return json.loads(fetch(f"{s['url']}/{name}"))["commit"]
    except (OSError, ValueError, KeyError):
        return None


def windows_path(path):
    if sys.platform == "win32":
        return str(path)
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()


def upload_script(s, site):
    """WinSCP's commands: packages, everything else, then the manifests. Nothing there is deleted."""
    local = windows_path(site)
    sync = f'synchronize remote -mirror -criteria=either -transfer=binary -filemask="%s" "{local}" "{s["remote"]}"'
    return "\n".join([
        "option batch abort",
        "option confirm off",
        f'open "{s["site"]}"',
        sync % "Aura-*",
        sync % ("|" + "; ".join(MANIFESTS)),
        *(f'put -transfer=binary "{windows_path(site / m)}" "{s["remote"]}"' for m in MANIFESTS),
        "exit",
        "",
    ])


def upload(s, site):
    with tempfile.TemporaryDirectory(dir=site.parent) as temp:
        script = Path(temp) / "upload.txt"
        script.write_text(upload_script(s, site), encoding="utf-8")
        # (WinSCP asks nothing in batch mode: a changed host key or a missing password ends it)
        if subprocess.run([s["winscp"], f"/script={windows_path(script)}"], cwd=site.parent).returncode:
            raise SystemExit("The upload failed. If the manifests hadn't gone yet, players still get the old version. Run it again to go on.")


def check_site(s, site, commit):
    for name in MANIFESTS:
        if live_version(s, name) != commit:
            raise SystemExit(f"{s['url']}/{name} isn't the new one. Is there a cache in between?")
        for p in packages(json.loads((site / name).read_text(encoding="utf-8"))):
            request = urllib.request.Request(f"{s['url']}/{p['url']}", headers=AGENT, method="HEAD")
            with urllib.request.urlopen(request, timeout=30) as r:
                if r.headers.get("Content-Length") not in (None, str(p["size"])):
                    raise SystemExit(f"{p['url']} on the site has another size")


def running(log):
    """The version the server's log last said it started as."""
    found = re.findall(r"^\[\d+\] version ([0-9a-f]{7,40})\b", log, re.M)
    return found[-1] if found else None


def watch(s, commit, minutes):
    end, said = time.time() + minutes * 60, 0
    while time.time() < end:
        try:
            log = fetch(s["log"], LOG_TAIL).decode("utf-8", "replace")
        except (urllib.error.URLError, OSError) as e:
            log = ""
            print(f"  (the server's log can't be read just now: {e})")
        lines = [l for l in log.splitlines() if "] updates: " in l or re.match(r"\[\d+\] version ", l)]
        v = running(log)
        if v and commit.startswith(v):
            print(f"The server runs {v}.")
            return
        for l in lines[-3:]:
            stamp = int(re.match(r"\[(\d+)\]", l).group(1)) if re.match(r"\[(\d+)\]", l) else 0
            if stamp > max(said, time.time() - 900):
                print("  " + l)
                said = stamp
        time.sleep(15)
    raise SystemExit(f"The site has the new version, but the server hasn't started it in {minutes} minutes.\n"
                     "In the game: /update installs it now; /update auto 60 has it install new versions by itself.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("release", type=Path)
    parser.add_argument("--config", type=Path, default=Path.home() / ".config/aura/deploy.ini")
    parser.add_argument("--dry-run", action="store_true", help="check the release and show the upload's commands; nothing is sent")
    parser.add_argument("--untested", action="store_true", help="deploy a release built with --no-smoke")
    parser.add_argument("--wait", type=int, default=15, metavar="MINUTES", help="how long the server may take (15)")
    args = parser.parse_args()
    s = settings(args.config)
    site, commit, report = check(args.release.resolve(), args.untested)
    print(report.strip())
    print(f"\nOn {s['url']} now: {(live_version(s) or 'unknown')[:8]}. New: {commit[:8]}, to {s['remote']} on \"{s['site']}\".")
    if args.dry_run:
        print("\nWinSCP would be told:\n" + upload_script(s, site) + "\nNothing was sent.")
        return
    if input("Players are offered it as soon as it's up. Deploy? Type yes: ").strip().lower() != "yes":
        raise SystemExit("Nothing was sent.")
    upload(s, site)
    check_site(s, site, commit)
    print("The site has it.")
    if s.get("log"):
        print("Waiting for the server.")
        watch(s, commit, args.wait)


if __name__ == "__main__":
    main()
