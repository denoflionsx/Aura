#!/usr/bin/env python3
"""Build matching Aura game, Studio, server, Android and web packages from a clean checkout."""

import argparse
import concurrent.futures
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_android
from package import ANDROID, TARGETS, git, read_manifest

SMOKE_PORT = 47971


def run(cmd, log, **kw):
    print("+", " ".join(map(str, cmd)), flush=True)
    with open(log, "ab") as f:
        if subprocess.run(cmd, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, **kw).returncode:
            f.flush()
            print("\n".join(Path(log).read_text(errors="replace").splitlines()[-30:]))
            raise SystemExit(f"Build failed. See {log}")


def number(path, pattern):
    m = re.search(pattern, (ROOT / path).read_text())
    if not m:
        raise SystemExit(f"{path}: no online build number")
    return int(m.group(1))


def online_build():
    """The one online build number of the game, the server and the bot."""
    n = {
        "port/net/online_build.h": number("port/net/online_build.h", r"#define IMOQ_ONLINE_BUILD (\d+)"),
        "mmo/server/src/main.rs": number("mmo/server/src/main.rs", r"const ONLINE_BUILD: u32 = (\d+)"),
        "mmo/bot/src/main.rs": number("mmo/bot/src/main.rs", r"const ONLINE_BUILD: u32 = (\d+)"),
    }
    if len(set(n.values())) != 1:
        raise SystemExit("the online build numbers differ: " + ", ".join(f"{k} {v}" for k, v in n.items()))
    return next(iter(n.values()))


def preflight(web, android):
    if git("status", "--porcelain", "--ignore-submodules=untracked"):
        raise SystemExit("Release builds require a clean checkout, including submodules.")
    missing = [tool for tool in ("cmake", "ninja", "clang", "cargo", "slangc", "readelf") if not shutil.which(tool)]
    paths = ["IMOQ_Decomp/LICENSE", "third_party/SDL/CMakeLists.txt", "third_party/lua/lua.h", "third_party/parallel-gs/CMakeLists.txt"]
    for arch, suffix in (("x86_64", ""), ("aarch64", "-arm64")):
        paths.append(f"tools/toolchain/llvm-mingw/bin/{arch}-w64-mingw32-clang")
        paths.append(f"third_party/sysroot-linux{suffix}/usr/include/stdio.h")
        for system in ("linux", "windows"):
            paths.append(f"third_party/ffmpeg-build/{system}{suffix}/lib/libavformat.a")
    if web:
        paths.append("tools/emsdk/upstream/emscripten/emcc")
    if android:
        build_android.check_release_key()
        paths.append("third_party/ffmpeg-build/android/lib/libavformat.a")
        missing += [] if (build_android.TOOLS / "ndk").is_dir() else [str(build_android.TOOLS / "ndk")]
    missing += [path for path in paths if not (ROOT / path).is_file()]
    if missing:
        raise SystemExit("Missing release dependencies (see docs/building.md):\n  " + "\n  ".join(missing))


def web_commands():
    prefix = [] if shutil.which("emcc") else ["bash", "-c", 'source tools/emsdk/emsdk_env.sh && exec "$@"', "emsdk"]
    return [
        [*prefix, "cmake", "--preset", "web-release", f"-DIMOQ_SLANGC={shutil.which('slangc')}", "-DIMOQ_TEST_SWITCHES=OFF"],
        [*prefix, "cmake", "--build", "--preset", "web-release"],
    ]


def build_parts(out, android, web, log, workers):
    """The game packages (and the Android app, and the web build) at once, each in its own build
    folder and its own part of out (out/.parts/NAME: nothing written twice), with its own log. The
    cores are shared out among them: CMAKE_BUILD_PARALLEL_LEVEL, CARGO_BUILD_JOBS (a build of all
    of them at full width would run out of memory)."""
    parts = out / ".parts"
    symbols = ROOT / "dist/symbols"
    jobs = {t: [[sys.executable, "-I", "tools/package.py", t, "--out", parts / t, "--symbols", symbols]] for t in TARGETS}
    if android:
        jobs[ANDROID] = [[sys.executable, "-I", "tools/package.py", ANDROID, "--out", parts / ANDROID, "--symbols", symbols]]
    if web:
        jobs["web"] = web_commands()
    workers = max(1, min(workers, len(jobs)))
    width = str(max(2, (os.cpu_count() or 4) // workers))
    env = dict(os.environ, CMAKE_BUILD_PARALLEL_LEVEL=width, CARGO_BUILD_JOBS=width)
    logs = {name: log.with_name(f"{log.stem}-{name}.log") for name in jobs}

    def build(name):
        logs[name].write_bytes(b"")
        with open(logs[name], "ab") as f:
            for cmd in jobs[name]:
                f.write(("+ " + " ".join(map(str, cmd)) + "\n").encode())
                f.flush()
                if subprocess.run(cmd, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, env=env).returncode:
                    return False
        return True

    print(f"+ building {', '.join(jobs)}: {workers} at once, {width} jobs each (logs: {log.stem}-NAME.log)", flush=True)
    started = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(workers) as pool:
        done = dict(zip(jobs, pool.map(build, jobs)))
    failed = [name for name, ok in done.items() if not ok]
    for name in failed:
        print(f"--- {logs[name]}")
        print("\n".join(logs[name].read_text(errors="replace").splitlines()[-30:]))
    if failed:
        raise SystemExit(f"Build failed: {', '.join(failed)}. See {', '.join(str(logs[n]) for n in failed)}")
    print(f"  built in {time.monotonic() - started:.0f} s", flush=True)
    join_parts(out, parts, [name for name in jobs if name != "web"], "update.json")
    shutil.rmtree(parts)


def join_parts(out, parts, names, manifest_name):
    """The packages in parts/NAME into out: archives, licenses, one manifest."""
    manifest = None
    for name in names:
        part = parts / name
        data = read_manifest(part / manifest_name)
        if manifest is None:
            manifest = {k: data[k] for k in ("commit", "built", "notes")}
        elif data["commit"] != manifest["commit"]:
            raise SystemExit(f"{name} was built from {data['commit']}, the others from {manifest['commit']}")
        manifest[name] = data[name]
        (part / data[name]["url"]).replace(out / data[name]["url"])
        shutil.copytree(part / "licenses", out / "licenses", dirs_exist_ok=True)
    (out / manifest_name).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


def build_site(out, log):
    run([sys.executable, "-I", "tools/site_build.py", "--out", out / "web-site", "--manifest", out / "update.json"], log)


def unpack(archive, folder):
    folder.mkdir()
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as package:
            package.extractall(folder)
    else:
        with tarfile.open(archive) as package:
            package.extractall(folder, filter="data")
    entries = list(folder.iterdir())
    if len(entries) != 1 or not (entries[0] / "licenses/Aura.txt").is_file():
        raise SystemExit(f"Invalid package layout in {archive}")
    return entries[0]


def smoke(out, game, server, args):
    target = args.smoke_platform
    windows = target.startswith("windows-")
    suffix = ".exe" if windows else ""
    args.work.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="smoke-", dir=args.work.resolve()))
    print(f"Testing {target} in {work}", flush=True)
    # The story runner drives the game through its testing switches (--test-hook, --quick-start's
    # IMOQ_TEST_* aids), which the packages that ship leave out: the client tested is the same
    # commit's package built with them (tools/package.py --test-switches), in its own build folder.
    tested = work / "test-package"
    preset = target.removesuffix("-x64") + ("" if windows else "-release")
    run([sys.executable, "-I", "tools/package.py", target, "--test-switches", "--build-dir", ROOT / "build" / (preset + "-test-game"), "--out", tested], work / "test-package.log")
    client = unpack(tested / read_manifest(tested / "update.json")[target]["url"], work / "game")
    host = unpack(out / server[target]["url"], work / "server")
    shutil.copy2(args.server_base, host / "base.zip")
    runner_dir = work / "runner"
    runner_dir.mkdir()
    (runner_dir / "imoq.ini").write_text("update-check = false\ndiscord = off\n", encoding="utf-8")
    log = work / "server.log"
    env = dict(os.environ, IMOQ_MMO_TEST_MERCY="1", IMOQ_NET_LOCAL="1", IMOQ_STORY_SAVES=str(work / "saves"))
    wsl = windows and os.name != "nt"
    if wsl:
        env["WSLENV"] = env.get("WSLENV", "") + ":IMOQ_MMO_TEST_MERCY/w:IMOQ_NET_LOCAL/w"
    command = [host / ("imoq_mmo" + suffix), "--base", "base.zip", "--data", "data", "--bind", "127.0.0.1", "--no-websocket", "--no-update-check", "--port", str(SMOKE_PORT), "--name", "Smoke"]
    with log.open("wb") as output:
        server = subprocess.Popen(command, cwd=host, stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT, env=env)
    try:
        for _ in range(60):
            if b"listening on port" in log.read_bytes():
                break
            if server.poll() is not None:
                break
            time.sleep(0.5)
        if b"listening on port" not in log.read_bytes():
            raise SystemExit(f"Server failed to start. See {log}")
        runner = [
            sys.executable, ROOT / "tools/runner/port_test.py", "--headless", "--exe", client / ("imoq" + suffix),
            "--base", args.base.resolve(), "--work", runner_dir, "--test", "story", "--from", "1", "--to", "4",
            f"--game-args=--join 127.0.0.1:{SMOKE_PORT} --name Smoke --slot 1 --gs-backend builtin",
        ]
        if wsl:
            runner.append("--windows")
        with (work / "runner.txt").open("wb") as output:
            result = subprocess.run(runner, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT, timeout=1200, env=env)
    finally:
        try:
            server.communicate(b"stop\n", timeout=20)
        except (subprocess.TimeoutExpired, OSError):
            server.kill()
            server.wait()
    played = (work / "runner.txt").read_text(errors="replace")
    said = log.read_text(errors="replace")
    checks = {
        "the story runner passed G1-G4": result.returncode == 0 and bool(re.search(r"^PASS", played, re.M)),
        "the server ran the player's story": "story is now the server's" in said,
        "a tutorial portal opened": bool(re.search(r"field -14: a portal at .* opens", said)),
        "its enemy came and was beaten": bool(re.search(r"field -14: enemy \d+ .*died", said)),
        "nothing panicked": "panic" not in said,
    }
    for name, ok in checks.items():
        print(f"  {'ok  ' if ok else 'FAIL'} {name}")
    if not all(checks.values()):
        raise SystemExit(f"smoke test failed: {work}/runner.txt, server.log")
    return list(checks)


def main():
    system = "windows" if os.name == "nt" or "WSL_INTEROP" in os.environ else "linux"
    arch = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x64"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--no-web", action="store_true")
    parser.add_argument("--no-android", action="store_true", help="without the Android app (it needs the release key: docs/android.md)")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--no-smoke", action="store_true")
    mode.add_argument("--smoke-only", action="store_true")
    parser.add_argument("--join", type=Path, metavar="DIR", help="build nothing: join the packages in DIR/PLATFORM (.github/workflows/release.yml builds each on its own machine), with --no-smoke")
    parser.add_argument("--smoke-platform", choices=TARGETS, default=f"{system}-{arch}")
    parser.add_argument("--base", type=Path, default=os.environ.get("IMOQ_BASE"))
    parser.add_argument("--server-base", type=Path, default=os.environ.get("IMOQ_MMO_BASE"))
    parser.add_argument("--work", type=Path, default=ROOT / "build", help="parent directory for a new smoke test folder")
    parser.add_argument("--parallel", type=int, default=max(1, (os.cpu_count() or 4) // 4), help="package builds at once (default: a quarter of the cores), each with its share of the cores")
    args = parser.parse_args()
    commit = git("describe", "--tags", "--always").replace("/", "-")
    out = (args.out or ROOT / "dist" / f"release-{commit}").resolve()
    if not args.no_smoke:
        for path, option in ((args.base, "--base"), (args.server_base, "--server-base")):
            if not path or not path.is_file():
                parser.error(f"Provide {option} for the smoke test, or use --no-smoke.")
    if args.join and not args.no_smoke:
        parser.error("--join needs --no-smoke. Test the joined release with --smoke-only.")
    build = online_build()
    if not args.smoke_only:
        if not args.join:
            preflight(not args.no_web, not args.no_android)
        if out.exists() and any(out.iterdir()):
            parser.error(f"{out} is not empty. Choose another --out.")
        out.mkdir(parents=True, exist_ok=True)
        log = ROOT / "build" / f"release-{commit}.log"
        log.parent.mkdir(exist_ok=True)
        log.write_bytes(b"")
        if args.join:
            android = [] if args.no_android else [ANDROID]
            join_parts(out, args.join, [*TARGETS, *android], "update.json")
            join_parts(out, args.join, TARGETS, "server-update.json")
        else:
            build_parts(out, not args.no_android, not args.no_web, log, args.parallel)
            # (the servers' programs were built with the games: build_mmo.sh)
            run([sys.executable, "-I", "tools/package.py", "all", "--out", out, "--server"], log)
        shutil.copytree(ROOT / "examples/ui-mods/obsidian", out / "obsidian")
    game = read_manifest(out / "update.json")
    server = read_manifest(out / "server-update.json")
    if game["commit"] != server["commit"] or not args.smoke_only and game["commit"] != git("rev-parse", "HEAD"):
        raise SystemExit("Game and server packages must come from the same release commit.")
    for target in TARGETS:
        if target not in game or target not in server:
            raise SystemExit(f"Missing {target} release package")
    if ANDROID not in game and not args.no_android and not args.smoke_only:
        raise SystemExit(f"Missing {ANDROID} release package")
    if not args.no_web and not args.smoke_only:
        build_site(out, log)
    lines = [f"Aura {game['commit']}", f"Online build {build}", ""]
    if args.no_smoke:
        lines.append("Smoke test skipped.")
    else:
        checks = smoke(out, game, server, args)
        lines.append(f"Passed on {args.smoke_platform}")
        lines.extend(f"- {check}" for check in checks)
    (out / "RELEASE.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{out}: " + ", ".join(sorted(p.name for p in out.iterdir())))


if __name__ == "__main__":
    main()
