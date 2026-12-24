#!/usr/bin/env python3
"""Put a finished release (tools/release.py) on the website, and see the server take it.

    python3 tools/deploy.py --dry-run dist/release-COMMIT     what it would do
    python3 tools/deploy.py dist/release-COMMIT
    python3 tools/deploy.py --github v2026.12.22              a release GitHub built, website and all
    python3 tools/deploy.py --github v2026.12.22 --prerelease only public on GitHub, for testers

The upload goes through a site saved in WinSCP, which keeps its login: none is asked for, read or
kept here. The packages go first and the two manifests (update.json, server-update.json) last, so
nobody is offered a file that isn't there yet. The server takes the version by itself when an admin
has once told it to: /update auto 60, in the game.

--github takes the release .github/workflows/release.yml left as a draft: it downloads it to
dist/VERSION, adds the Android app if it isn't in it (docs/android.md: the release key), runs the play test, asks,
uploads, waits for the server, and makes the GitHub release public and Latest last. What is done
already isn't done again. It needs gh, signed in, and a checkout of the release's commit with what
release builds need: this one, or --checkout DIR.

Settings, in ~/.config/aura/deploy.ini (or --config FILE), never in the repository:

    [deploy]
    site = NAME                the site's name in WinSCP
    remote = /path/on/it       where the website's files are
    url = https://example.org  the website's address
    log = https://...          the server's log, when it's public (optional)
    winscp = /path/WinSCP.com  (optional)
    base = /path/base.zip      for --github's play test (or IMOQ_BASE)
    server-base = /path/...    the server's (or IMOQ_MMO_BASE)
    work = /path               where it plays (optional; for a Windows game, a folder on a Windows drive)
"""

import argparse
import configparser
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ANDROID = "android-arm64"
SUMS = "SHA256SUMS"
MANIFESTS = ("update.json", "server-update.json")
WINSCP = "/mnt/c/Program Files (x86)/WinSCP/WinSCP.com"
AGENT = {"User-Agent": "deploy", "Cache-Control": "no-cache"}
LOG_TAIL = 4 << 20


def settings(path, website=True):
    ini = configparser.ConfigParser(interpolation=None)
    if not ini.read(path, encoding="utf-8") or "deploy" not in ini:
        if not website:
            return {}
        raise SystemExit(f"No [deploy] settings in {path}. See the top of tools/deploy.py.")
    s = dict(ini["deploy"])
    if not website:
        return s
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


def gh(*args, capture=False):
    env = {"GH_REPO": "denoflionsx/Aura"} | os.environ
    r = subprocess.run(["gh", *map(str, args)], env=env, text=True, stdout=subprocess.PIPE if capture else None)
    if r.returncode:
        raise SystemExit(f"gh {args[0]} {args[1]} failed")
    return r.stdout


def github_release(version):
    fields = "isDraft,isPrerelease,targetCommitish,assets,body"
    info = json.loads(gh("release", "view", version, "--json", fields, capture=True))
    info["sizes"] = {a["name"]: a["size"] for a in info["assets"]}
    if not re.fullmatch(r"[0-9a-f]{40}", info["targetCommitish"]):
        raise SystemExit(f"{version} wasn't made by the release workflow (it names no commit)")
    return info


def download(folder, *args):
    """gh's download into a new folder, which is there only once it's whole."""
    if folder.is_dir():
        return
    temp = folder.with_name(folder.name + ".part")
    shutil.rmtree(temp, ignore_errors=True)
    gh(*args, "-D", temp)
    temp.rename(folder)


def tool(checkout, *args, **env):
    if subprocess.run([sys.executable, "-I", *map(str, args)], cwd=checkout, env=os.environ | env).returncode:
        raise SystemExit(f"{args[0]} failed")


def sums(text):
    return {name: digest for digest, name in (line.split() for line in text.splitlines() if line.strip())}


def android(version, commit, info, folder, checkout):
    """The app and its entry for update.json: the release's own, or built and signed here."""
    name = f"Aura-{version}-{ANDROID}.apk"
    if name in info["sizes"]:
        download(folder / "android", "release", "download", version, "-p", name)
        app = folder / "android" / name
    else:
        built = folder / "android-build"
        if not (built / "update.json").is_file():
            print("Building the Android app.", flush=True)
            tool(checkout, "tools/package.py", ANDROID, "--out", built, "--symbols", checkout / "dist/symbols")
        manifest = json.loads((built / "update.json").read_text(encoding="utf-8"))
        if manifest["commit"] != commit:
            raise SystemExit(f"The Android app in {built} is from {manifest['commit']}. Move that folder away.")
        app = built / manifest[ANDROID]["url"]
    data = app.read_bytes()
    return app, {"url": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def prepare(version, info, folder, checkout, s, args):
    """folder/final: the release GitHub built, with the Android app, its website, and tested."""
    if args.no_android and f"Aura-{version}-{ANDROID}.apk" in info["sizes"]:
        raise SystemExit(f"{version} has the Android app: deploy it without --no-android.")
    commit = info["targetCommitish"]
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=checkout, text=True).strip()
    changed = subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=untracked"], cwd=checkout, text=True)
    if head != commit or changed:
        raise SystemExit(f"{checkout} must be at {version}'s commit, without changes: check out {commit} there, or give --checkout DIR.")
    final = folder / "final"
    if (final / f"Aura-{version}-{ANDROID}.apk").is_file() == args.no_android:
        shutil.rmtree(final, ignore_errors=True) # (made with the other choice)
    report = final / "RELEASE.txt"
    passed = report.is_file() and "Passed on" in report.read_text(encoding="utf-8")
    bases = [s.get(k) or os.environ.get(e) for k, e in (("base", "IMOQ_BASE"), ("server-base", "IMOQ_MMO_BASE"))]
    if not passed and not args.untested:
        if not all(b and Path(b).is_file() for b in bases):
            raise SystemExit("The play test needs base and server-base (see the top of tools/deploy.py). --untested goes without it.")
        missing = [t for t in ("slangc", "cargo") if not shutil.which(t)]
        if missing:
            raise SystemExit(f"The play test's build needs {', '.join(missing)} on the PATH (docs/building.md)")
    folder.mkdir(parents=True, exist_ok=True)
    if not all((folder / name).is_dir() for name in ("release", "web")):
        runs = json.loads(gh("run", "list", "--workflow", "release.yml", "--commit", commit, "--event", "workflow_dispatch",
                             "--status", "success", "--json", "databaseId", capture=True))
        if not runs:
            raise SystemExit(f"GitHub has no finished release run of {commit}")
        print(f"Downloading {version} to {folder}", flush=True)
        for name in ("release", "web"):
            download(folder / name, "run", "download", runs[0]["databaseId"], "-n", name)
    if not (final / "web-site").is_dir():
        whole = ANDROID in json.loads((folder / "release/update.json").read_text(encoding="utf-8"))
        shutil.rmtree(final, ignore_errors=True)
        shutil.copytree(folder / "release", final, ignore=lambda d, names: ["web-site"] if Path(d) == folder / "release" else [])
        if whole: # (its website too; last, as final is taken for whole once it has one)
            shutil.copytree(folder / "release/web-site", final / "web-site.part")
            (final / "web-site.part").rename(final / "web-site")
    if not (final / "web-site").is_dir():
        if not args.no_android:
            app, entry = android(version, commit, info, folder, checkout)
            shutil.copy2(app, final / entry["url"])
            manifest = json.loads((final / "update.json").read_text(encoding="utf-8"))
            manifest[ANDROID] = entry
            (final / "update.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        files = sorted(p for p in final.iterdir() if p.name.endswith((".apk", ".zip", ".tar.gz")))
        (final / SUMS).write_text("".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in files), encoding="utf-8")
        tool(checkout, "tools/site_build.py", "--web", folder / "web", "--out", final / "web-site", "--manifest", final / "update.json", EMSDK=str(folder / "web/emsdk"))
    ours = sums((final / SUMS).read_text(encoding="utf-8"))
    theirs = sums(gh("release", "download", version, "-p", SUMS, "-O", "-", capture=True))
    for name in theirs.keys() | info["sizes"].keys() - {SUMS}:
        if name not in ours or theirs.get(name) != ours[name] or info["sizes"].get(name) != (final / name).stat().st_size:
            raise SystemExit(f"{name} on GitHub isn't the one in {final}")
    if not passed and not args.untested:
        print("The play test.", flush=True)
        work = ["--work", s["work"]] if s.get("work") else []
        tool(checkout, "tools/release.py", "--smoke-only", "--out", final, "--base", bases[0], "--server-base", bases[1], *work)
    return final


def with_android(body, name):
    """The release's text with the app in its table of downloads."""
    if name in body:
        return body
    lines = body.splitlines()
    rows = [i for i, line in enumerate(lines) if line.startswith("| ") and "`Aura-" in line]
    if rows:
        lines.insert(rows[-1] + 1, f"| Android | `{name}` |  |")
    return "\n".join(lines) + "\n"


def publish(version, final, prerelease):
    """The GitHub release: the app added if it isn't there, then public."""
    info = github_release(version) # (as it is now: its text may have been edited meanwhile)
    app = final / f"Aura-{version}-{ANDROID}.apk"
    if app.is_file() and app.name not in info["sizes"]:
        gh("release", "upload", version, app)
        gh("release", "upload", version, final / SUMS, "--clobber")
        notes = final.parent / "notes.md"
        notes.write_text(with_android(info["body"], app.name), encoding="utf-8")
        gh("release", "edit", version, "--notes-file", notes)
    gh("release", "edit", version, "--draft=false", *(["--prerelease"] if prerelease else ["--prerelease=false", "--latest"]))
    print(f"{version} is public on GitHub, as {'a pre-release' if prerelease else 'Latest'}.")


def confirm(question):
    if input(question + " Type yes: ").strip().lower() != "yes":
        raise SystemExit("Nothing was sent.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("release", type=Path, nargs="?", help="a finished release; with --github, where to put it (dist/VERSION)")
    parser.add_argument("--github", metavar="VERSION", help="a release built by GitHub, such as v2026.12.22")
    parser.add_argument("--prerelease", action="store_true", help="with --github: make it public there as a pre-release, and leave the website alone")
    parser.add_argument("--no-android", action="store_true", help="with --github: without the Android app")
    parser.add_argument("--checkout", type=Path, default=ROOT, help="with --github: a checkout of the release's commit (this one)")
    parser.add_argument("--config", type=Path, default=Path.home() / ".config/aura/deploy.ini")
    parser.add_argument("--dry-run", action="store_true", help="check the release (with --github: also download, finish and test it) and show the upload's commands; nothing is sent")
    parser.add_argument("--untested", action="store_true", help="deploy without the play test")
    parser.add_argument("--wait", type=int, default=15, metavar="MINUTES", help="how long the server may take (15)")
    args = parser.parse_args()
    if not args.github and (not args.release or args.prerelease or args.no_android):
        parser.error("Give a release folder, or --github VERSION")
    s = settings(args.config, website=not args.prerelease)
    release = args.release
    if args.github:
        if not re.fullmatch(r"v[0-9]+(\.[0-9]+){2,3}", args.github):
            parser.error("A version looks like v2026.12.22 or v2026.12.22.2")
        info = github_release(args.github)
        if args.prerelease and not info["isDraft"]:
            raise SystemExit(f"{args.github} is public already" + (", as a pre-release." if info["isPrerelease"] else "."))
        folder = (release or ROOT / "dist" / args.github).resolve()
        release = prepare(args.github, info, folder, args.checkout.resolve(), s, args)
    site, commit, report = check(release.resolve(), args.untested)
    print(report.strip())
    if args.prerelease:
        if args.dry_run:
            print(f"\n{release} is ready. Nothing was sent.")
            return
        confirm(f"\n{args.github} becomes public on GitHub, as a pre-release. Publish?")
        publish(args.github, release, True)
        return
    print(f"\nOn {s['url']} now: {(live_version(s) or 'unknown')[:8]}. New: {commit[:8]}, to {s['remote']} on \"{s['site']}\".")
    if args.dry_run:
        print("\nWinSCP would be told:\n" + upload_script(s, site) + "\nNothing was sent.")
        return
    after = f" {args.github} on GitHub becomes public and Latest after that." if args.github else ""
    confirm(f"Players are offered it as soon as it's up.{after} Deploy?")
    upload(s, site)
    check_site(s, site, commit)
    print("The site has it.")
    if s.get("log"):
        print("Waiting for the server.")
        try:
            watch(s, commit, args.wait)
        except SystemExit as e:
            if args.github:
                raise SystemExit(f"{e}\nThe GitHub release was left as it is. Run this again once the server has the version.")
            raise
    if args.github:
        publish(args.github, release, False)


if __name__ == "__main__":
    main()
