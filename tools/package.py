#!/usr/bin/env python3
"""Build and package Aura, Studio or the server for Windows and Linux."""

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
import build_android
import licenses

TARGETS = {
    "windows-x64": "x86_64-pc-windows-gnullvm",
    "windows-arm64": "aarch64-pc-windows-gnullvm",
    "linux-x64": "x86_64-unknown-linux-gnu",
    "linux-arm64": "aarch64-unknown-linux-gnu",
}
ANDROID = "android-arm64"  # (the game alone, as an app: no Studio or server; not in "all")
MAX_ABI = {"GLIBC": (2, 41), "GLIBCXX": (3, 4, 33), "CXXABI": (1, 3, 15)}
README = """Aura {version} ({platform})

Aura is a source port of the four .hack games with optional online play.

1. Extract this folder somewhere you can write to. Start {game}.
2. Choose your own INFECTION, MUTATION, OUTBREAK and QUARANTINE disc images
   from one region (US, PAL, JP or KR). Keep base.zip next to the game.
3. Open Options > Aura Settings to change languages, adjust graphics or manage
   mods. Choose Game > Language discs and restart to import more languages.
4. Open the toolbar with the backtick key or press both sticks (L3 + R3).

Choose The World to play alone, host or join a session. Hosting requires
a US base and uses UDP port 47267. Use matching builds and mods.

Use {studio} to create mods. Put folders or ZIPs in mods/.
See licenses/ for Aura and third-party notices. Disc images are not included.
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
    for key in (*TARGETS, ANDROID):
        if key not in data:
            continue
        item = data[key]
        name = item.get("url", "")
        suffix = ".apk" if key == ANDROID else ".zip" if key.startswith("windows-") else ".tar.gz"
        if not re.fullmatch(r"[A-Za-z0-9_+.-]+", name) or not name.endswith(f"-{key}{suffix}"):
            raise SystemExit(f"Invalid {key} archive name in {path}")
        archive = path.parent / name
        if archive.stat().st_size != item.get("size") or checksum(archive) != item.get("sha256"):
            raise SystemExit(f"{archive} does not match {path}")
    return data


def manifest(out, platform, path, commit, built, server):
    dest = out / ("server-update.json" if server else "update.json")
    data = json.loads(dest.read_text(encoding="utf-8")) if dest.exists() else {}
    if data.get("commit") != commit:
        data = {"commit": commit, "built": built, "notes": ""}
    if os.environ.get("IMOQ_UPDATE_NOTES"):
        data["notes"] = os.environ["IMOQ_UPDATE_NOTES"]
    data[platform] = {"url": path.name, "size": path.stat().st_size, "sha256": checksum(path)}
    temp = dest.with_suffix(".tmp")
    temp.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    temp.replace(dest)


def check_configuration(build):
    """The build has the game, a window and the Vulkan renderer: CMake leaves the renderer out without slangc."""
    cache = {}
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            cache[key.partition(":")[0]] = value
    enabled = ("ON", "TRUE", "1")
    if cache.get("IMOQ_HOST") != "sdl" or cache.get("IMOQ_BUILD_GAME") not in enabled:
        raise SystemExit(f"{build} must be an SDL build with IMOQ_BUILD_GAME=ON")
    slangc = cache.get("IMOQ_SLANGC")
    if cache.get("IMOQ_VULKAN") in enabled and (not slangc or slangc.endswith("NOTFOUND")):
        raise SystemExit(f"{build} has no Vulkan renderer. Configure with -DIMOQ_SLANGC=PATH.")


def game_files(build, executable):
    check_configuration(build)
    names = (build / "package-files.txt").read_text(encoding="utf-8").splitlines()
    if executable not in names or any(Path(name).name != name for name in names):
        raise SystemExit(f"Invalid package file list in {build}")
    return [build / name for name in names]


def package_android(args, version, commit, built):
    out = args.out.resolve()
    build = args.build_dir or ROOT / "build/android-release"
    movies = (ROOT / "third_party/ffmpeg-build/android/lib/libavformat.a").is_file()
    if not movies and not args.without_movies:
        raise SystemExit("No FFmpeg for Android, so no movies: run tools/build_ffmpeg.sh android, or pass --without-movies.")
    build_android.check_release_key()
    if args.bundle:
        build_android.check_upload_key()
    if not args.no_build:
        build_android.compile_library(build.resolve(), release=True)
    check_configuration(build / "native")
    with tempfile.TemporaryDirectory(dir=out) as temp:
        licenses.collect(Path(temp), movies=movies, android=build_android.TOOLS)
        apk = build_android.build_app(build, release=True, compile=False, bundle=args.bundle,
                                      licenses=Path(temp) / "licenses", commit=commit)
        shutil.copytree(Path(temp) / "licenses", out / "licenses", dirs_exist_ok=True)
    name = f"Aura-{version}-{ANDROID}"
    symbols = (args.symbols or out) / (name + "-symbols")
    symbols.mkdir(parents=True, exist_ok=True)
    shutil.copy2(build / "native/libmain.so", symbols)
    dest = out / f"{name}.apk"
    shutil.copy2(apk, dest)
    manifest(out, ANDROID, dest, commit, built, False)
    print(f"{dest} ({dest.stat().st_size // 1024} KiB)")
    if args.bundle:  # (for Google Play, not a download: not in downloads.json)
        bundle = out / f"{name}.aab"
        shutil.copy2(apk.with_suffix(".aab"), bundle)
        print(f"{bundle} ({bundle.stat().st_size // 1024} KiB)")


def package(platform, args, version, commit, built):
    windows = platform.startswith("windows-")
    suffix = ".exe" if windows else ""
    target = TARGETS[platform]
    out = args.out.resolve()
    if args.server:
        if not args.no_build:
            subprocess.run(["sh", "tools/build_mmo.sh", platform], cwd=ROOT, check=True)
        programs = ("imoq_mmo", "imoq_mmo_lobby", "imoq_mmo_bot")
        binaries = [ROOT / "mmo/target" / target / "release" / (name + suffix) for name in programs]
        docs = [ROOT / "docs/mmo-admins.md", ROOT / "mmo/imoq_mmo.ini.example"]
        name = f"Aura-server-{version}-{platform}"
    else:
        preset = platform.removesuffix("-x64") + ("" if windows else "-release")
        build = args.build_dir or ROOT / "build" / (preset + "-game" if windows else preset)
        if not args.no_build:
            # (the testing switches only with --test-switches: the release's smoke test build)
            switches = "ON" if args.test_switches else "OFF"
            command = ["cmake", "--preset", preset, "-B", build, "-DIMOQ_BUILD_GAME=ON", f"-DIMOQ_TEST_SWITCHES={switches}"]
            subprocess.run(command, cwd=ROOT, check=True)
            subprocess.run(["cmake", "--build", build], cwd=ROOT, check=True)
            subprocess.run(["sh", "tools/build_studio.sh", platform], cwd=ROOT, check=True)
            subprocess.run(["sh", "tools/build_mmo.sh", platform], cwd=ROOT, check=True)
        binaries = game_files(build, "imoq" + suffix)
        binaries.append(ROOT / "studio/target" / target / "release" / ("imoq_studio" + suffix))
        # (the server a player's game runs in the background to host: port/host/own_server.h)
        binaries.append(ROOT / "mmo/target" / target / "release" / ("imoq_mmo" + suffix))
        docs = [ROOT / "imoq.ini.example"]
        name = f"Aura-{version}-{platform}"
        if windows and (build / "imoq.debug").is_file():
            symbols = (args.symbols or out) / (name + "-symbols") / "game"
            symbols.mkdir(parents=True, exist_ok=True)
            shutil.copy2(build / "imoq.debug", symbols)

    for binary in binaries:
        check_binary(binary, platform)
    with tempfile.TemporaryDirectory(dir=out) as temp:
        stage = Path(temp) / name
        stage.mkdir()
        for path in [*binaries, *docs]:
            shutil.copy2(path, stage)
        (stage / "version.txt").write_text(commit + "\n", encoding="utf-8")
        (stage / "built.txt").write_text(f"{built}\n", encoding="utf-8")
        if not args.server:
            readme = README.format(version=version, platform=platform, game="imoq" + suffix, studio="imoq_studio" + suffix)
            (stage / "README.txt").write_text(readme, encoding="utf-8", newline="\r\n" if windows else "\n")
        movies = any("imoq_mpeg" in path.name for path in binaries)
        parallel = any("parallel_gs" in path.name for path in binaries)
        licenses.collect(stage, target, server=args.server, movies=movies, parallel=parallel)
        archive = Path(shutil.make_archive(str(stage), "zip" if windows else "gztar", temp, name))
        dest = out / archive.name
        archive.replace(dest)
        shutil.copytree(stage / "licenses", out / "licenses", dirs_exist_ok=True)
    manifest(out, platform, dest, commit, built, args.server)
    print(f"{dest} ({dest.stat().st_size // 1024} KiB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=[*TARGETS, ANDROID, "windows", "linux", "all"], nargs="?", default="windows")
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--server", action="store_true")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    parser.add_argument("--symbols", type=Path)
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--test-switches", action="store_true", help="keep the testing switches (IMOQ_TEST_*, the debug options): not for packages that ship")
    parser.add_argument("--bundle", action="store_true", help="android-arm64: make the .aab for Google Play too")
    parser.add_argument("--without-movies", action="store_true", help="android-arm64: package it though FFmpeg wasn't built")
    args = parser.parse_args()
    if (args.bundle or args.without_movies) and args.platform != ANDROID:
        parser.error(f"--bundle and --without-movies go with {ANDROID}")
    if args.build_dir:
        if args.server or args.platform == "all":
            parser.error("--build-dir expects one game target")
    if args.test_switches and not args.build_dir:
        parser.error("--test-switches needs its own --build-dir (the shipped builds' directories are built without them)")
        args.build_dir = args.build_dir.resolve()
    if args.platform in ("linux", "windows"):
        args.platform += "-x64"
    args.out.mkdir(parents=True, exist_ok=True)
    release = revision()
    if args.platform == ANDROID:
        return package_android(args, *release)
    for platform in TARGETS if args.platform == "all" else [args.platform]:
        package(platform, args, *release)


if __name__ == "__main__":
    main()
