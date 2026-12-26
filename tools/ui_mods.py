#!/usr/bin/env python3
"""The UI mods in examples/ui-mods that have a version (a mod.json): their archives and update files.

Without options: check that each mod's files are the ones its version was released with
(examples/ui-mods/released.json) and that its archive is current.
--release: after raising "version" (and "notes") in a changed mod's mod.json, record its files
under that version and make its archive again.
--out DIR: write DIR/NAME.json, what the game's update check reads, DIR/NAME.zip, and DIR/index.json,
the mods the site and the game's Get mods list (described in examples/ui-mods/listing.json). Refused
while the check fails, so that changed files never go out under an old version.
--digest FOLDER: any mod's files as one SHA-256, for "releases" in its update file."""

import argparse
import hashlib
import io
import json
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODS = ROOT / "examples/ui-mods"
RECORD = MODS / "released.json"
LISTING = MODS / "listing.json"  # each mod's line for the site and Get mods, in the order they're shown
SITE = "https://dothack.online/mods/"


def files(folder):
    return sorted((p for p in folder.rglob("*") if p.is_file() and "__pycache__" not in p.parts), key=lambda p: p.relative_to(folder).as_posix())


def digest(folder):
    h = hashlib.sha256()
    for p in files(folder):
        data = p.read_bytes()
        h.update(f"{p.relative_to(folder).as_posix()}\0{len(data)}\0".encode())
        h.update(data)
    return h.hexdigest()


def archive(folder):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for p in files(folder):
            info = zipfile.ZipInfo(p.relative_to(MODS).as_posix(), (1980, 1, 1, 0, 0, 0))  # (the same files, the same archive)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, p.read_bytes())
    return out.getvalue()


def contents(data):
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        return {n: z.read(n) for n in z.namelist() if not n.endswith("/")}


def numbers(version):
    n = [int(x) for x in version.split(".")]
    while n and n[-1] == 0:
        n.pop()
    return n


def mods():
    out = {}
    for path in sorted(MODS.glob("*/mod.json")):
        info = json.loads(path.read_text(encoding="utf-8"))
        name = path.parent.name
        if not re.fullmatch(r"\d+(\.\d+)*", info.get("version", "")):
            raise SystemExit(f"{name}/mod.json: \"version\" is numbers and dots")
        if info.get("update") != f"{SITE}{name}.json":
            raise SystemExit(f"{name}/mod.json: \"update\" is {SITE}{name}.json for the mods kept here")
        out[name] = info
    return out


def check(all_mods, record):
    wrong = []
    for name, info in all_mods.items():
        was = record.get(name, {})
        if was.get("sha256") != digest(MODS / name):
            wrong.append(f"{name}: not released yet: run tools/ui_mods.py --release" if not was else f"{name}: its files changed since {was['version']}: raise \"version\" in examples/ui-mods/{name}/mod.json, then run tools/ui_mods.py --release")
        elif was["version"] != info["version"]:
            wrong.append(f"{name}: run tools/ui_mods.py --release")
        elif not (MODS / f"{name}.zip").is_file() or contents((MODS / f"{name}.zip").read_bytes()) != contents(archive(MODS / name)):
            wrong.append(f"{name}.zip isn't its folder's: run tools/ui_mods.py --release")
    return wrong


def release(all_mods, record):
    for name, info in all_mods.items():
        was, now = record.get(name), digest(MODS / name)
        if was and was["sha256"] != now and numbers(info["version"]) <= numbers(was["version"]):
            raise SystemExit(f"{name}: its files changed, and {info['version']} isn't newer than {was['version']}: raise \"version\" in its mod.json")
        earlier = dict(was.get("earlier", {})) if was else {}
        if was and was["sha256"] != now:
            earlier[was["version"]] = was["sha256"]
        record[name] = {"version": info["version"], "sha256": now, "earlier": earlier}
        (MODS / f"{name}.zip").write_bytes(archive(MODS / name))
        print(f"{name} {info['version']}")
    RECORD.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")


def publish(out):
    all_mods = mods()
    record = json.loads(RECORD.read_text(encoding="utf-8")) if RECORD.is_file() else {}
    wrong = check(all_mods, record)
    if wrong:
        raise SystemExit("\n".join(wrong))
    listing = json.loads(LISTING.read_text(encoding="utf-8"))
    if set(listing) != set(all_mods):
        raise SystemExit("examples/ui-mods/listing.json describes each mod that has a mod.json, and no others: " + ", ".join(sorted(set(listing) ^ set(all_mods))))
    out.mkdir(parents=True, exist_ok=True)
    listed = {}
    for name, info in all_mods.items():
        data = archive(MODS / name)
        (out / f"{name}.zip").write_bytes(data)
        latest = {"version": info["version"], "notes": info.get("notes", ""), "page": f"{SITE}{name}.zip",
                  "url": f"{name}.zip", "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
                  # what each version's files were: the game asks before it replaces any others
                  "releases": {**record[name].get("earlier", {}), info["version"]: record[name]["sha256"]}}
        if "needs" in info:
            latest["needs"] = info["needs"]
        (out / f"{name}.json").write_text(json.dumps(latest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        listed[name] = {"id": name, "name": info["name"], "about": listing[name], **{k: latest[k] for k in ("version", "url", "size", "sha256", "needs") if k in latest}}
    (out / "index.json").write_text(json.dumps({"mods": [listed[name] for name in listing]}, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return len(all_mods)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--digest", type=Path, metavar="FOLDER")
    args = parser.parse_args()
    if args.digest:
        print(digest(args.digest))
        return
    if args.release:
        release(mods(), json.loads(RECORD.read_text(encoding="utf-8")) if RECORD.is_file() else {})
    if args.out:
        print(f"{publish(args.out)} mods in {args.out}")
    elif not args.release:
        wrong = check(mods(), json.loads(RECORD.read_text(encoding="utf-8")) if RECORD.is_file() else {})
        print("\n".join(wrong) if wrong else "Every mod's files are its released version's.")
        sys.exit(1 if wrong else 0)


if __name__ == "__main__":
    main()
