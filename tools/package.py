#!/usr/bin/env python3
"""Build and package Aura and Studio for Windows and Linux."""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import licenses

TARGETS = {
    "windows-x64": "x86_64-pc-windows-gnullvm",
    "windows-arm64": "aarch64-pc-windows-gnullvm",
    "linux-x64": "x86_64-unknown-linux-gnu",
    "linux-arm64": "aarch64-unknown-linux-gnu",
}
MAX_ABI = {"GLIBC": (2, 41), "GLIBCXX": (3, 4, 33), "CXXABI": (1, 3, 15)}
README = """Aura {version} ({platform})

Aura is a source port of the four .hack games for Windows and Linux.

1. Extract this folder somewhere you can write to. Start {game}.
2. Select your own US disc images for INFECTION, MUTATION, OUTBREAK and
   QUARANTINE. Setup creates base.zip (about 6.5 GB). Keep it next to the game.
3. Open Options > PC Settings on the in-game desktop to adjust graphics,
   or manage mods. Settings are saved in imoq.ini.
4. Open the toolbar with the backtick key or press both sticks (L3 + R3).

Use {studio} to create mods. Put folders or ZIPs in mods/.
See licenses/ for Aura and third-party notices. Game data is not included.
"""


SERVER_README = """IMOQ server ({version}, {platform})
==================================

The dedicated server for IMOQ online (.hack//INFECTION's PC port) and its lobby server, without
the game's window or launcher. server-admins.md has everything: options, folders, server-kept
characters and the scripting API.

1. Put your own disc image of the game in this folder as game.iso. No game files come with this
   package. The first start builds base.zip (about 2.6 GB) from it, then the image isn't needed:
       {server} --iso game.iso --server --name "My Server"
2. The server logs into The World with a save: its own built-in one, or the one in memory card
   file 1 if you put a memcard/ folder from the game beside it.
3. Open UDP port 47267 (the server) on your router or firewall; list it on a lobby with
   --lobby ADDR. Players join it as they would a host.

A hub that runs a process per field or dungeon room players are in (recommended):
    {server} --server --instances 4 --instances-min 1 --name "My Server" --server-saves
A lobby server, which lists sessions and introduces players to them:
    {lobby} [--port N]          (UDP 47268)
Scripts (Lua) go in server-content/; what the server writes goes in server-data/: back it up.

Updating: stop the server (its instances and lobby too), then run
    {updater}               (--check only says whether there's an update)
It keeps your imoq.ini, server-content/, server-data/, instances/, base.zip, saves and logs.
"""


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def revision():
    commit = git("rev-parse", "HEAD")
    version = git("describe", "--tags", "--always").replace("/", "-")
    diff = subprocess.check_output(["git", "diff", "--binary", "HEAD", "--ignore-submodules=dirty"], cwd=ROOT)
    suffix = "-dirty-" + hashlib.sha256(diff).hexdigest()[:8] if diff else ""
    return version + suffix, commit + suffix, int(git("log", "-1", "--format=%ct"))


def check_binary(path, platform):
    windows = platform.startswith("windows-")
    arm = platform.endswith("-arm64")
    with path.open("rb") as binary:
        header = binary.read(64)
        if windows:
            if len(header) != 64 or not header.startswith(b"MZ"):
                raise SystemExit(f"{path} is not a Windows binary")
            binary.seek(struct.unpack_from("<I", header, 60)[0])
            valid = binary.read(6) == b"PE\0\0" + struct.pack("<H", 0xAA64 if arm else 0x8664)
        else:
            valid = header.startswith(b"\x7fELF\x02\x01") and header[18:20] == struct.pack("<H", 183 if arm else 62)
    if not valid:
        raise SystemExit(f"{path} is not a {platform} binary")
    if windows:
        reader = shutil.which("llvm-readobj") or ROOT / "tools/toolchain/llvm-mingw/bin/llvm-readobj"
        imports = subprocess.check_output([reader, "--coff-imports", path], text=True)
        for name in re.findall(r"Name: (.+\.dll)", imports, re.I):
            if name.lower() in {"libunwind.dll", "libc++.dll", "libwinpthread-1.dll"}:
                raise SystemExit(f"{path} requires {name}. Rebuild with the static runtime.")
        return
    info = subprocess.check_output(["readelf", "--version-info", "--wide", path], text=True)
    for library, version in re.findall(r"\b(GLIBC|GLIBCXX|CXXABI)_([0-9.]+)", info):
        if tuple(map(int, version.split("."))) > MAX_ABI[library]:
            raise SystemExit(f"{path} needs {library}_{version}. Rebuild with the Debian 13 sysroot.")


def checksum(path):
    with path.open("rb") as archive:
        return hashlib.file_digest(archive, "sha256").hexdigest()


def read_manifest(path):
    data = json.loads(path.read_text(encoding="utf-8"))
    if not re.fullmatch(r"[0-9a-f]{7,64}(-dirty-[0-9a-f]+)?", data.get("commit", "")):
        raise SystemExit(f"{path} has no valid commit")
    for key in TARGETS:
        if key not in data:
            continue
        item = data[key]
        name = item.get("url", "")
        suffix = ".zip" if key.startswith("windows-") else ".tar.gz"
        if not re.fullmatch(r"[A-Za-z0-9_+.-]+", name) or not name.endswith(f"-{key}{suffix}"):
            raise SystemExit(f"Invalid {key} archive name in {path}")
        archive = path.parent / name
        if archive.stat().st_size != item.get("size") or checksum(archive) != item.get("sha256"):
            raise SystemExit(f"{archive} does not match {path}")
    return data


def manifest(out, platform, path, commit, built, filename="downloads.json"):
    dest = out / filename
    data = json.loads(dest.read_text(encoding="utf-8")) if dest.exists() else {}
    if data.get("commit") != commit:
        data = {"commit": commit, "built": built}
    if filename != "downloads.json" and os.environ.get("IMOQ_UPDATE_NOTES"):
        data["notes"] = os.environ["IMOQ_UPDATE_NOTES"]
    data[platform] = {"url": path.name, "size": path.stat().st_size, "sha256": checksum(path)}
    temp = dest.with_suffix(".tmp")
    temp.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    temp.replace(dest)


def game_files(build, executable, host="sdl"):
    cache = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            cache[key.partition(":")[0]] = value
    enabled = ("ON", "TRUE", "1")
    if cache.get("IMOQ_HOST") != host or cache.get("IMOQ_BUILD_GAME") not in enabled:
        raise SystemExit(f"{build} must be a {host} build with IMOQ_BUILD_GAME=ON")
    if host == "headless":
        return [build / executable]
    slangc = cache.get("IMOQ_SLANGC")
    if cache.get("IMOQ_VULKAN") in enabled and (not slangc or slangc.endswith("NOTFOUND")):
        raise SystemExit(f"{build} has no Vulkan renderer. Configure with -DIMOQ_SLANGC=PATH.")
    names = (build / "package-files.txt").read_text(encoding="utf-8").splitlines()
    if executable not in names or any(Path(name).name != name for name in names):
        raise SystemExit(f"Invalid package file list in {build}")
    return [build / name for name in names]


def package(platform, args, version, commit, built):
    windows = platform.startswith("windows-")
    suffix = ".exe" if windows else ""
    target = TARGETS[platform]
    out = args.out.resolve()
    preset = platform.removesuffix("-x64") + ("" if windows else "-release")
    build = args.build_dir or ROOT / "build" / (preset + "-game" if windows else preset)
    server_build = ROOT / "build" / (preset + "-headless" + ("-game" if windows else ""))
    if not args.no_build:
        switches = "ON" if args.test_switches else "OFF"
        command = ["cmake", "--preset", preset, "-B", build, "-DIMOQ_BUILD_GAME=ON", f"-DIMOQ_TEST_SWITCHES={switches}"]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run(["cmake", "--build", build], cwd=ROOT, check=True)
        subprocess.run(["sh", "tools/build_studio.sh", platform], cwd=ROOT, check=True)
        subprocess.run(["sh", "tools/build_launcher.sh", platform], cwd=ROOT, check=True)
        command = ["cmake", "--preset", preset, "-B", server_build, "-DIMOQ_HOST=headless", "-DIMOQ_BUILD_GAME=ON", f"-DIMOQ_TEST_SWITCHES={switches}"]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run(["cmake", "--build", server_build, "--target", "imoq"], cwd=ROOT, check=True)
    server, = game_files(server_build, "imoq" + suffix, "headless")
    updater = ROOT / "launcher/target" / target / "release" / ("imoq_server_update" + suffix)
    binaries = game_files(build, "imoq" + suffix)
    binaries.append(build / ("imoq_lobby" + suffix))
    if not args.no_launcher:
        binaries.append(ROOT / "launcher/target" / target / "release" / ("altimit" + suffix))
    binaries.append(ROOT / "studio/target" / target / "release" / ("imoq_studio" + suffix))
    name = f"Aura-{version}-{platform}"
    if windows and (build / "imoq.debug").is_file():
        symbols = (args.symbols or out) / (name + "-symbols") / "game"
        symbols.mkdir(parents=True, exist_ok=True)
        shutil.copy2(build / "imoq.debug", symbols)

    if windows and (server_build / "imoq.debug").is_file():
        symbols = (args.symbols or out) / (name + "-symbols") / "server"
        symbols.mkdir(parents=True, exist_ok=True)
        shutil.copy2(server_build / "imoq.debug", symbols)

    for binary in [*binaries, server, updater]:
        check_binary(binary, platform)
    with tempfile.TemporaryDirectory(dir=out) as temp:
        stage = Path(temp) / name
        stage.mkdir()
        shutil.copy2(server, stage / ("imoq_server" + suffix))
        for path in [*binaries, ROOT / "imoq.ini.example", ROOT / "docs/server-admins.md"]:
            shutil.copy2(path, stage)
        (stage / "version.txt").write_text(commit + "\n", encoding="utf-8")
        (stage / "built.txt").write_text(f"{built}\n", encoding="utf-8")
        readme = README.format(version=version, platform=platform, game="imoq" + suffix, studio="imoq_studio" + suffix)
        (stage / "README.txt").write_text(readme, encoding="utf-8", newline="\r\n" if windows else "\n")
        movies = any("imoq_mpeg" in path.name for path in binaries)
        parallel = any("parallel_gs" in path.name for path in binaries)
        licenses.collect(stage, target, movies=movies, parallel=parallel)
        licenses.crates(stage / "licenses", "launcher", target)
        archive = Path(shutil.make_archive(str(stage), "zip" if windows else "gztar", temp, name))
        dest = out / archive.name
        archive.replace(dest)
        shutil.copytree(stage / "licenses", out / "licenses", dirs_exist_ok=True)
        server_name = f"Aura-server-{version}-{platform}"
        server_stage = Path(temp) / server_name
        (server_stage / "server-content").mkdir(parents=True)
        (server_stage / "server-content/README.txt").write_text("Your server scripts (*.lua) go here. See server-admins.md.\n", encoding="utf-8")
        for item in ["imoq_server" + suffix, "imoq_lobby" + suffix, "server-admins.md", "imoq.ini.example", "version.txt", "built.txt"]:
            shutil.copy2(stage / item, server_stage)
        shutil.copy2(updater, server_stage)
        shutil.copytree(stage / "licenses", server_stage / "licenses")
        readme = SERVER_README.format(version=version, platform=platform, server="imoq_server" + suffix, lobby="imoq_lobby" + suffix, updater=updater.name)
        (server_stage / "README.txt").write_text(readme, encoding="utf-8", newline="\r\n" if windows else "\n")
        archive = Path(shutil.make_archive(str(server_stage), "zip" if windows else "gztar", temp, server_name))
        server_dest = out / archive.name
        archive.replace(server_dest)
        manifest(out, platform, server_dest, commit, built, "server-update.json")
        print(f"{server_dest} ({server_dest.stat().st_size // 1024} KiB)")
    manifest(out, platform, dest, commit, built)
    manifest(out, platform, dest, commit, built, "update.json")
    print(f"{dest} ({dest.stat().st_size // 1024} KiB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=[*TARGETS, "windows", "linux", "all"], nargs="?", default="windows")
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--no-launcher", action="store_true")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    parser.add_argument("--symbols", type=Path)
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--test-switches", action="store_true", help="keep the testing switches (IMOQ_TEST_*, the debug options): not for packages that ship")
    args = parser.parse_args()
    if args.build_dir:
        if args.platform == "all":
            parser.error("--build-dir expects one game target")
    if args.test_switches and not args.build_dir:
        parser.error("--test-switches needs its own --build-dir (the shipped builds' directories are built without them)")
        args.build_dir = args.build_dir.resolve()
    if args.platform in ("linux", "windows"):
        args.platform += "-x64"
    args.out.mkdir(parents=True, exist_ok=True)
    release = revision()
    for platform in TARGETS if args.platform == "all" else [args.platform]:
        package(platform, args, *release)


if __name__ == "__main__":
    main()
