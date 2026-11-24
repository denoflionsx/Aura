#!/usr/bin/env python3
"""The verification harness (docs/modernization.md, milestone 0).

Runs a build through a set of scenarios, deterministically (--deterministic: a virtual clock,
fields when the game is ready for them, synchronous DMA and GS parsing, no movies), each writing
the game's state every frame (--trace) and screenshots, then compares two builds' results: the
first frame their state differs, and which screenshots differ.

    tools/verify.py run --exe build/linux-headless-game/imoq --iso game.iso --memcard memcard --out results/base
    tools/verify.py compare results/base results/new
    tools/verify.py selfcheck --exe ... --iso ... --memcard ...   (two runs of one build: must match)

Each scenario starts from a fresh copy of the memory card. Scenarios that load a save use file 1.
"""
import argparse
import concurrent.futures
import os
import shutil
import subprocess
import sys

# name: (arguments, environment, host frames, screenshot every N frames)
SCENARIOS = {
    # The title and its attract loop, no save loaded.
    "title": ([], {}, 6000, 1000),
    # A new game from the title: Start, then the first menu entry (docs/building.md's route).
    "newgame": ([], {"IMOQ_INPUT": "1900:start,2000:up,2060:cross"}, 6000, 1000),
    # The save, into its town.
    "town": (["--quick-start", "1", "--debug-auto-text"], {}, 5000, 1000),
    # The save, through a gate and down a dungeon to its floor 2 room 2.
    "dungeon": (["--quick-start", "1", "--debug-auto-text", "--warp-to", "17:2:2"], {}, 9000, 1000),
    # The story before group 14 done, to area 17's room: its events play, and the Data Bug.
    "event": (["--quick-start", "1", "--debug-auto-text", "--debug-strong", "--story-to", "14", "--warp-to", "17:2:2"], {}, 11000, 1000),
}


def run_one(name, exe, iso, memcard, out, extra_env, opts):
    args, env_add, frames, every = SCENARIOS[name]
    d = os.path.join(out, name)
    if os.path.isdir(d):
        shutil.rmtree(d)
    os.makedirs(d)
    shutil.copytree(memcard, os.path.join(d, "memcard"))
    env = dict(os.environ)
    env.update({
        "IMOQ_MEMCARD": os.path.join(d, "memcard"),
        "IMOQ_NO_LOG_FILE": "1",
        "IMOQ_DUMP_FRAME": str(every),
        "IMOQ_DUMP_EVERY": str(every),
        "IMOQ_GS_THREADS": "2",
    })
    env.update(env_add)
    env.update(extra_env)
    source = ["--base", os.path.abspath(opts["base"])] if opts.get("base") else ["--iso", os.path.abspath(iso), "--from-iso"]
    source += ["--mods", os.path.abspath(opts["mods"])] if opts.get("mods") else ["--no-mods"]
    # (--gpu-scale 1: the GPU renderer at the PS2's resolution, as the reference frames are)
    cmd = [os.path.abspath(exe)] + source + ["--gs-backend", opts["backend"], "--gpu-scale", "1", "--deterministic", "--trace",
           os.path.join(d, "trace.txt"), "--frames", str(frames)] + args
    with open(os.path.join(d, "run.log"), "w") as log:
        code = subprocess.call(cmd, cwd=d, env=env, stdout=log, stderr=subprocess.STDOUT)
    return name, code


def run(args):
    names = args.scenarios or list(SCENARIOS)
    unknown = [n for n in names if n not in SCENARIOS]
    if unknown:
        print(f"unknown scenario(s): {', '.join(unknown)} (some of: {', '.join(SCENARIOS)})", file=sys.stderr)
        return 2
    extra = dict(e.split("=", 1) for e in (args.env or []))
    # (the harness's own options, kept out of the game's environment)
    opts = {"backend": args.backend, "base": getattr(args, "base", None), "mods": getattr(args, "mods", None)}
    os.makedirs(args.out, exist_ok=True)
    ok = True
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for name, code in pool.map(lambda n: run_one(n, args.exe, args.iso, args.memcard, args.out, extra, opts), names):
            print(f"{name}: exit {code}")
            ok = ok and code == 0
    return 0 if ok else 1


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3]


def compare_images(a, b):
    """(differing pixels, the most any channel differs)."""
    wa, ha, pa = read_ppm(a)
    wb, hb, pb = read_ppm(b)
    if (wa, ha) != (wb, hb) or len(pa) != len(pb):
        return -1, -1
    if pa == pb:
        return 0, 0
    n = 0
    worst = 0
    for i in range(0, len(pa), 3):
        if pa[i:i + 3] != pb[i:i + 3]:
            n += 1
            worst = max(worst, abs(pa[i] - pb[i]), abs(pa[i + 1] - pb[i + 1]), abs(pa[i + 2] - pb[i + 2]))
    return n, worst


def compare_traces(a, b):
    """Lines in common (the last of each left out: a run's end can cut it short), the first
    pair that differs or None, and each trace's length."""
    with open(a) as f:
        la = f.read().splitlines()[:-1]
    with open(b) as f:
        lb = f.read().splitlines()[:-1]
    n = min(len(la), len(lb))
    for i in range(n):
        if la[i] != lb[i]:
            return n, (la[i], lb[i]), (len(la), len(lb))
    return n, None, (len(la), len(lb))


def describe(line_a, line_b):
    fa = line_a.split(" | ")
    fb = line_b.split(" | ")
    out = []
    for x, y in zip(fa, fb):
        if x != y and not x.startswith("H "):
            out.append(f"    {x}\n    {y}")
    return "\n".join(out)


def compare(args):
    names = sorted(n for n in os.listdir(args.a) if os.path.isdir(os.path.join(args.a, n)))
    same = True
    for name in sorted(n for n in os.listdir(args.b) if os.path.isdir(os.path.join(args.b, n)) and n not in names):
        print(f"{name}: missing in {args.a}")
        same = False
    for name in names:
        da, db = os.path.join(args.a, name), os.path.join(args.b, name)
        if not os.path.isdir(db):
            print(f"{name}: missing in {args.b}")
            same = False
            continue
        ta, tb = os.path.join(da, "trace.txt"), os.path.join(db, "trace.txt")
        missing = [t for t in (ta, tb) if not os.path.exists(t)]
        if missing:
            print(f"{name}: no trace in {', '.join(os.path.dirname(t) for t in missing)} (the run failed? see its run.log)")
            same = False
            continue
        n, first, (len_a, len_b) = compare_traces(ta, tb)
        frames = sorted(f for f in os.listdir(da) if f.endswith(".ppm"))
        image_diffs = [f"{f} only in {args.b}" for f in sorted(set(f for f in os.listdir(db) if f.endswith(".ppm")) - set(frames))]
        # (a run that stopped early matches the other's start: a trace a few frames shorter is a
        # run's end cut short, more is one that ended before its frames)
        if first is None and abs(len_a - len_b) > 2:
            image_diffs.insert(0, f"one trace stops early: {len_a} frames against {len_b}")
        for f in frames:
            if not os.path.exists(os.path.join(db, f)):
                image_diffs.append(f"{f} missing")
                continue
            px, worst = compare_images(os.path.join(da, f), os.path.join(db, f))
            if px:
                image_diffs.append(f"{f}: {px} pixels differ (by up to {worst})" if px > 0 else f"{f}: sizes differ")
        if first is None and not image_diffs:
            print(f"{name}: same ({n} frames of state, {len(frames)} screenshots)")
            continue
        same = False
        if first:
            frame = first[0].split(" ", 1)[0]
            print(f"{name}: the state differs first at frame {frame}:\n{describe(*first)}")
        else:
            print(f"{name}: the state is the same ({n} frames)")
        for d in image_diffs:
            print(f"  {d}")
    return 0 if same else 1


def selfcheck(args):
    base = args.out
    a = argparse.Namespace(**vars(args))
    a.out = os.path.join(base, "a")
    code = run(a)
    a.out = os.path.join(base, "b")
    code = run(a) or code
    return compare(argparse.Namespace(a=os.path.join(base, "a"), b=os.path.join(base, "b"))) or code


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("run", "selfcheck"):
        s = sub.add_parser(name)
        s.add_argument("--exe", required=True)
        s.add_argument("--iso", help="the disc image (or --base)")
        s.add_argument("--memcard", required=True, help="a memory card folder (file 1: a save in The World)")
        s.add_argument("--out", required=True)
        s.add_argument("--jobs", type=int, default=2)
        s.add_argument("--env", action="append", help="NAME=value for every run")
        s.add_argument("--backend", default="builtin", help="the GS backend (--gs-backend): builtin (the reference), gpu, parallel")
        s.add_argument("--base", help="run from this base archive (--base) instead of the disc image (--from-iso)")
        s.add_argument("--mods", help="with this mods folder (--mods; default --no-mods)")
        s.add_argument("scenarios", nargs="*", help=f"some of: {', '.join(SCENARIOS)} (default all)")
    c = sub.add_parser("compare")
    c.add_argument("a")
    c.add_argument("b")
    args = p.parse_args()
    if args.cmd != "compare":
        if not args.iso and not args.base:
            p.error("--iso or --base is needed")
        bad = [e for e in (args.env or []) if "=" not in e or e.startswith("=")]
        if bad:
            p.error(f"--env takes NAME=value: {', '.join(bad)}")
    if args.cmd == "run":
        return run(args)
    if args.cmd == "compare":
        return compare(args)
    return selfcheck(args)


if __name__ == "__main__":
    sys.exit(main())
