#!/usr/bin/env python3
"""Bundles the port into a package to hand out.

    tools/package.py [windows|linux|all] [--no-build] [--build-dir DIR] [--out DIR]

Builds the game and Studio. Writes the two x64 archives and update.json for the site.
Players supply their own disc images.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

PLATFORMS = {
    "windows": dict(
        build="build/windows-game",
        arg="windows",
        studio="studio/target/x86_64-pc-windows-gnullvm/release/imoq_studio.exe",
        files=["imoq.exe"],
        optional=["parallel_gs.dll", "imoq_mpeg.dll"],
        archive="zip",
    ),
    "linux": dict(
        build="build/linux-release",
        preset="linux-release",
        arg="linux",
        studio="studio/target/release/imoq_studio",
        files=["imoq"],
        optional=["libparallel_gs.so", "libimoq_mpeg.so"],
        archive="tar.gz",
    ),
}

README = """IMOQ ({version}, {platform})

1. Start {game} and choose the US disc images of the four volumes. The first
   start builds base.zip (about 6.5 GB). Keep the folder writable.
2. For display and game settings, open Options, then PC Settings.
3. To edit game data, use {studio}. Put mods in mods/ and manage them
   under PC Settings, Data, Mods.
"""


def run(cmd, **kw):
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, cwd=ROOT, **kw)


def dirty_tag(git):
    """Identify an uncommitted build by its changes."""
    if not git("status", "--porcelain", "--untracked-files=no", "--ignore-submodules=all"):
        return ""
    diff = subprocess.run(["git", "diff", "HEAD", "--ignore-submodules=all"], cwd=ROOT, capture_output=True, check=True).stdout
    return "-dirty-" + hashlib.sha256(diff).hexdigest()[:8]


def version():
    """git describe, with -dirty-<hash> for uncommitted changes to tracked files (dirty_tag). The
    decomp submodule doesn't count: its working tree always holds the port's patches
    (tools/patches/decomp, which is tracked here and counts)."""
    try:
        git = lambda *a: subprocess.run(["git", *a], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
        return git("describe", "--tags", "--always") + dirty_tag(git)
    except (OSError, subprocess.CalledProcessError):
        return "dev"


def commit():
    """The commit, with -dirty-<hash> as version()."""
    try:
        git = lambda *a: subprocess.run(["git", *a], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
        return git("rev-parse", "HEAD") + dirty_tag(git)
    except (OSError, subprocess.CalledProcessError):
        return "dev"


def built():
    """Commit time in seconds since 1970."""
    return int(subprocess.check_output(["git", "-C", ROOT, "log", "-1", "--format=%ct"], text=True).strip())


def add_to_update_file(out_dir, platform, path, commit, file_name="update.json"):
    """dist/update.json (the players' packages): this commit's packages, by platform (another commit's are dropped)."""
    upath = os.path.join(out_dir, file_name)
    try:
        with open(upath) as f:
            data = json.load(f)
    except (OSError, ValueError):
        data = {}
    if data.get("commit") != commit:
        data = {"commit": commit, "notes": os.environ.get("IMOQ_UPDATE_NOTES", "")}
    elif os.environ.get("IMOQ_UPDATE_NOTES"):
        data["notes"] = os.environ["IMOQ_UPDATE_NOTES"]
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    data["built"] = built()
    data[platform + "-x64"] = {"url": os.path.basename(path), "size": os.path.getsize(path), "sha256": h.hexdigest()}
    with open(upath, "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")
    print(f"{upath}: {commit[:7]} ({', '.join(k for k in data if k.endswith('-x64'))})")


# The newest symbol versions a Linux binary may need: Debian 13's glibc 2.41 and GCC 14's
# libstdc++ (players on Debian can't start one built against a newer distribution's glibc).
MAX_GLIBC = {"GLIBC": (2, 41), "GLIBCXX": (3, 4, 33), "CXXABI": (1, 3, 15)}


def check_glibc(stage):
    """Refuses a Linux package with a binary needing newer glibc/libstdc++ symbols than MAX_GLIBC."""
    bad = []
    for f in sorted(os.listdir(stage)):
        path = os.path.join(stage, f)
        if not os.path.isfile(path):
            continue
        with open(path, "rb") as fh:
            if fh.read(4) != b"\x7fELF":
                continue
        out = subprocess.run(["objdump", "-T", path], capture_output=True, text=True, check=True).stdout
        need = {}
        for lib, ver in re.findall(r"\b(GLIBC|GLIBCXX|CXXABI)_([0-9.]+)", out):
            v = tuple(int(x) for x in ver.split("."))
            need[lib] = max(need.get(lib, v), v)
        for lib, v in need.items():
            if v > MAX_GLIBC[lib]:
                bad.append(f"{f} needs {lib}_{'.'.join(map(str, v))}")
        print(f"{f}: " + ", ".join(f"{lib}_{'.'.join(map(str, v))}" for lib, v in sorted(need.items())))
    if bad:
        raise SystemExit("too new for Debian 13 (build with the linux-release preset, after tools/fetch_linux_sysroot.sh): " + "; ".join(bad))


def cache_value(build, key):
    try:
        for line in open(os.path.join(ROOT, build, "CMakeCache.txt")):
            if line.startswith(key + ":"):
                return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return None


def keep_symbols(build, dest):
    """Windows: the exe's debug information (imoq.debug, split out by the build: CMakeLists.txt),
    kept beside the package rather than in it, to resolve its players' crash logs: put it beside
    the package's exe (the name the exe links) and run tools/symbolize_log.py --exe on that."""
    src = os.path.join(build, "imoq.debug")
    if os.path.exists(src):
        os.makedirs(dest, exist_ok=True)
        shutil.copy2(src, dest)


def package(platform, build_dir, out_dir, build):
    p = PLATFORMS[platform]
    bdir = build_dir or p["build"]
    if build:
        env = dict(os.environ)
        env["PATH"] = os.path.join(ROOT, ".venv", "bin") + os.pathsep + env.get("PATH", "")
        if not os.path.exists(os.path.join(ROOT, bdir, "CMakeCache.txt")):
            preset = p.get("preset", platform)
            config = ["cmake", "--preset", preset, "-B", bdir, "-DIMOQ_BUILD_GAME=ON"]
            if platform == "windows" and os.environ.get("IMOQ_ICON_ISO"):
                config.append("-DIMOQ_ICON_ISO=" + os.environ["IMOQ_ICON_ISO"]) # the icon from the game's art (tools/make_icon.py)
            run(config, env=env)
        run(["cmake", "--build", bdir], env=env)
        run(["sh", "tools/build_studio.sh", p["arg"]])
    host = cache_value(bdir, "IMOQ_HOST")
    if host != "sdl":
        raise SystemExit(f"{bdir} is a {host or 'missing'} build: a package needs the SDL one (the {p.get('preset', platform)} preset)")
    if cache_value(bdir, "IMOQ_BUILD_GAME") not in ("ON", "TRUE", "1"):
        raise SystemExit(f"{bdir} doesn't build the game (IMOQ_BUILD_GAME is off)")
    # Without slangc CMake leaves the Vulkan renderer out though the cache still says IMOQ_VULKAN=ON,
    # and the game draws without it: the graphics options do nothing (a package went out so).
    slangc = cache_value(bdir, "IMOQ_SLANGC")
    if cache_value(bdir, "IMOQ_VULKAN") in ("ON", "TRUE", "1") and (not slangc or slangc.endswith("NOTFOUND")):
        raise SystemExit(f"{bdir} has no slangc, so no Vulkan renderer: configure it with -DIMOQ_SLANGC=PATH (or put slangc on PATH)")
    ver = version()
    name = f"IMOQ-{ver}-{platform}-x64"
    stage = os.path.join(out_dir, name)
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    for f in p["files"]:
        src = os.path.join(ROOT, bdir, f)
        if not os.path.exists(src):
            raise SystemExit(f"missing {src}")
        shutil.copy2(src, stage)
    for f in p["optional"]:
        src = os.path.join(ROOT, bdir, f)
        if os.path.exists(src):
            shutil.copy2(src, stage)
        else:
            print(f"note: no {f} in {bdir} (built without it)")
    studio = os.path.join(ROOT, p["studio"])
    if not os.path.exists(studio):
        raise SystemExit(f"missing {studio} (tools/build_studio.sh {p['arg']})")
    shutil.copy2(studio, stage)
    shutil.copy2(os.path.join(ROOT, "imoq.ini.example"), stage)
    with open(os.path.join(stage, "version.txt"), "w") as f:
        f.write(commit() + "\n")
    with open(os.path.join(stage, "built.txt"), "w") as f:
        f.write(f"{built()}\n")
    if platform == "linux":
        check_glibc(stage)
    exe = ".exe" if platform == "windows" else ""
    with open(os.path.join(stage, "README.txt"), "w", newline="\r\n" if platform == "windows" else "\n") as f:
        f.write(README.format(version=ver, platform=platform, game="imoq" + exe, studio="imoq_studio" + exe))
    if platform == "windows":
        path = stage + ".zip"
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for f in sorted(os.listdir(stage)):
                z.write(os.path.join(stage, f), f"{name}/{f}")
    else:
        path = stage + ".tar.gz"
        with tarfile.open(path, "w:gz") as t:
            t.add(stage, arcname=name)
    shutil.rmtree(stage)
    keep_symbols(os.path.join(ROOT, bdir), os.path.join(out_dir, name + "-symbols", "game"))
    print(f"{platform}: {path} ({os.path.getsize(path) // 1024} KiB)")
    add_to_update_file(out_dir, platform, path, commit())
    if platform == "windows" and cache_value(bdir, "IMOQ_ICON_ISO"):
        print("note: imoq.exe carries the icon made from the game's art (IMOQ_ICON_ISO); clear it to hand out the package without it")


def main():
    args = sys.argv[1:]
    def opt(name):
        if name in args:
            i = args.index(name)
            v = args[i + 1]
            del args[i : i + 2]
            return v
        return None
    build_dir = opt("--build-dir")
    out_dir = opt("--out") or os.path.join(ROOT, "dist")
    build = "--no-build" not in args
    args = [a for a in args if a != "--no-build"]
    what = args[0] if args else "windows"
    platforms = list(PLATFORMS) if what == "all" else [what]
    if any(p not in PLATFORMS for p in platforms):
        raise SystemExit(__doc__)
    os.makedirs(out_dir, exist_ok=True)
    for p in platforms:
        package(p, build_dir if len(platforms) == 1 else None, out_dir, build)


if __name__ == "__main__":
    main()
