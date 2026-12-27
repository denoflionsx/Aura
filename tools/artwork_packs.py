#!/usr/bin/env python3
"""The enhanced artwork as the game downloads it (docs/artwork.md, port/host/artwork.h).

    python3 tools/artwork_packs.py SOURCES OUT --base BASE.ZIP

SOURCES holds the artists' zips that tools/artwork_packs.json names. OUT gets index.json and the parts:
zips small enough to fetch again when a download breaks off or a few textures change. The same sources
always give the same parts, so an update only costs what changed. --url URL: where the parts will be, when
that isn't beside index.json. --only WORD: only the sources with WORD in their name (testing).

The game lets players with and without the artwork play together, so a pack may only change what's looked
at. BASE.ZIP, the game's data, is what its files are compared with: anything else that differs (a
movement, a hit box) stops the build. The base is only read. Game data and artwork stay out of the repository."""

import argparse
import concurrent.futures
import hashlib
import json
import struct
import sys
import zipfile
import zlib
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLAN = ROOT / "tools/artwork_packs.json"
MOST = 1 << 30  # a part's bytes, at most
LOOKS = {0x0001: "header", 0x0002: "names", 0x0200: "Material", 0x0300: "Texture", 0x0400: "Clut", 0x0800: "Model"}
NAMES = {0x0100: "Object", 0x0500: "Camera", 0x0700: "Anime", 0x0900: "Clump", 0x0A00: "ExtObj", 0x0B00: "Hit", 0x0C00: "Bbox", 0x0E00: "Eff"}
OWN_LOOKS = {"pc", "spc", "equip", "effect", "desktop", "menu", "toppage"}  # each player's own anyway (port/assets/content.cpp)


def unpacked(data):
    return zlib.decompressobj(31).decompress(data) if data[:2] == b"\x1f\x8b" else data


def chunks(d):
    """A CCS file's chunks by kind (as port/assets/ccs.cpp walks them)."""
    u32 = lambda at: struct.unpack_from("<I", d, at)[0]
    pad4 = lambda n: (n + 3) & ~3
    out, at = defaultdict(list), 0
    while at + 8 <= len(d):
        kind, _, words = struct.unpack_from("<HHI", d, at)
        end = at + 8 + words * 4
        if kind == 0x0300:
            end = at + 36 + u32(at + 32) * 4
            for _ in range(d[at + 22]):
                end += 8 + u32(end + 4) * 4
        elif kind == 0x0800:
            shape, parts = struct.unpack_from("<HH", d, at + 16)
            shape, end = shape & 0xFFFE, at + 28
            for _ in range(parts):
                if shape in (0, 0x600):
                    n = u32(end + 8)
                    end += 12 + pad4(n * 6) + n * (12 if shape == 0 else 4)
                elif shape == 8:
                    end += 8 + pad4(u32(end) * 6) + u32(end + 4) * 4
                elif shape == 4:
                    n, skinned = u32(end + 4), u32(end + 8)
                    end += 12 + skinned * 12 + n * 4 if skinned else 16 + pad4(n * 6) + n * 8
                else:
                    raise ValueError(f"unknown model kind {shape:#x}")
        out[kind].append(d[at + 8 : end])
        at = end
    if at != len(d):
        raise ValueError("it ends in the middle of a chunk")
    return out


def only_looks(name, data, base, names):
    """Why the file changes more than looks; None when it doesn't."""
    top, *rest = name.split("/")
    if top == "textures":
        return None
    if top == "DATA" and len(rest) == 2:
        if rest[0].lower() in OWN_LOOKS:
            return None
        if name.upper() not in names:
            return "it isn't a file of the game's"
        new, old = chunks(unpacked(data)), chunks(unpacked(base.read(names[name.upper()])))
        changed = [NAMES.get(k, hex(k)) for k in sorted(set(new) | set(old)) if k not in LOOKS and new.get(k) != old.get(k)]
        return f"it changes {', '.join(changed)}" if changed else None
    if top == "STREAM" and len(rest) == 2 and rest[0] == "setup":
        # (a cutscene's models, laid out before it runs: its movements are in the scene itself)
        return "it has movements" if 0x0700 in chunks(unpacked(data)) else None
    return "the game's rules for online play don't know it"


def bucket(name, split):
    """Which of a source's parts a file goes in: by its texture's hash, so it stays there."""
    stem = name.rsplit("/", 1)[-1][:16]
    if split == 1 or not name.startswith("textures/") or len(stem) < 16 or any(c not in "0123456789abcdef" for c in stem):
        return 0  # (the files that aren't textures, apart: an edited table doesn't cost a big part)
    return 1 + int(stem[0], 16) * split // 16


def write_part(job):
    source, out, files = job
    with zipfile.ZipFile(source) as z, zipfile.ZipFile(out, "w") as o:
        for name in files:
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            packed = name.lower().endswith((".png", ".ccs")) or name.startswith("STREAM/")
            info.compress_type = zipfile.ZIP_STORED if packed else zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            o.writestr(info, z.read(name))
    h = hashlib.sha256()
    with open(out, "rb") as f:
        while block := f.read(1 << 22):
            h.update(block)
    # (the checksum in the name: an update's never replaces one that's still being downloaded)
    size, digest = out.stat().st_size, h.hexdigest()
    out.rename(out.with_name(f"{out.stem}.{digest[:8]}.zip"))
    return out.name, size, digest


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("sources", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--base", type=Path, required=True)
    p.add_argument("--url", default="")
    p.add_argument("--only", default="")
    a = p.parse_args()
    if a.url and not a.url.startswith("https://"):
        sys.exit("--url takes an https address")
    if a.out.exists() and any(a.out.iterdir()):
        sys.exit(f"{a.out} isn't empty")
    a.out.mkdir(parents=True, exist_ok=True)
    plan = json.loads(PLAN.read_text(encoding="utf-8"))["packs"]
    known = {s["zip"] for pack in plan for s in pack["sources"]}
    unknown = sorted(f.name for f in a.sources.glob("*.zip") if f.name not in known)
    if unknown:
        sys.exit(f"{PLAN.name} doesn't say what these are: {', '.join(unknown)}")

    base = zipfile.ZipFile(a.base)
    names = {n.upper(): n for n in base.namelist()}
    bad, jobs, index = [], [], []
    for pack in plan:
        entry = {k: pack[k] for k in ("id", "name", "about")} | {"format": 1, "parts": []}
        layers = defaultdict(list)
        for s in pack["sources"]:
            if a.only not in s["zip"]:
                continue
            path = a.sources / s["zip"]
            if not path.is_file():
                sys.exit(f"{path} is missing")
            groups = defaultdict(list)
            with zipfile.ZipFile(path) as z:
                files = sorted((i for i in z.infolist() if not i.is_dir()), key=lambda i: i.filename)
                for i in files:
                    groups[bucket(i.filename, s.get("split", 1))].append(i.filename)
                    if not i.filename.startswith("textures/"):
                        why = only_looks(i.filename, z.read(i), base, names)
                        if why:
                            bad.append(f"{s['zip']}: {i.filename}: {why}")
                crcs = {i.filename: i.CRC for i in files}
            # Parts with one place in the order can be loaded together: which wins must not matter.
            for other, regions, theirs in layers[s["order"]]:
                discs = [{w for w in r if w.startswith("disc:")} for r in (regions, s.get("for", []))]
                if all(discs) and not discs[0] & discs[1]:
                    continue
                bad += [f"{s['zip']} and {other} differ in {n}" for n in sorted(crcs.keys() & theirs.keys()) if crcs[n] != theirs[n]]
            layers[s["order"]].append((s["zip"], s.get("for", []), crcs))
            stem = path.stem.lower()
            for number, group in sorted(groups.items()):
                name = f"{stem}-{number:02}.zip" if len(groups) > 1 else f"{stem}.zip"
                jobs.append((path, a.out / name, group))
                part = {"file": name, "order": s["order"]}
                if "for" in s:
                    part["for"] = s["for"]
                entry["parts"].append(part)
        if entry["parts"]:
            index.append(entry)
    if bad:
        sys.exit("\n".join(bad[:40] + ([f"... and {len(bad) - 40} more"] if len(bad) > 40 else [])))

    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        made = {name: (size, digest) for name, size, digest in pool.map(write_part, jobs)}
    for entry in index:
        total = 0
        for part in entry["parts"]:
            part["size"], part["sha256"] = made[part["file"]]
            part["url"] = (a.url.rstrip("/") + "/" if a.url else "") + f"{part['file'][:-4]}.{part['sha256'][:8]}.zip"
            total += part["size"]
            if part["size"] > MOST:
                sys.exit(f"{part['file']} is too big ({part['size'] / 1e6:.0f} MB): raise its source's \"split\" in {PLAN.name}")
        print(f"{entry['name']}: {len(entry['parts'])} parts, {total / 1e6:.0f} MB")
    (a.out / "index.json").write_text(json.dumps({"packs": index}, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
