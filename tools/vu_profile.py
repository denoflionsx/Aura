#!/usr/bin/env python3
"""Charges vu_bench CPU samples to VU instructions and pipeline stages.

    VU_BENCH_PROFILE=samples.txt VU_JIT_MAP=map.txt build/linux-game/vu_bench capture.bin
    tools/vu_profile.py samples.txt map.txt [--exe build/linux-game/vu_bench] [--top 30]

Samples inside JIT code are charged to the (pc, stage) whose code they fall in (stages:
0 interlocks, 1 retire, 2 upper, 3 lower, 4 writeback, 5 flags, 6 cycle/kick); the rest are
symbolized as C++ functions (helpers the generated code calls, the AOT programs, the
interpreter).
"""
import argparse
import bisect
import collections
import subprocess

STAGES = ["interlocks", "retire", "upper", "lower", "writeback", "flags", "cycle/kick"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("samples")
    ap.add_argument("map")
    ap.add_argument("--exe", default="build/linux-game/vu_bench")
    ap.add_argument("--top", type=int, default=30)
    args = ap.parse_args()

    marks = []
    for line in open(args.map):
        a, pc, st = line.split()
        marks.append((int(a, 16), int(pc, 16), int(st)))
    marks.sort()
    starts = [m[0] for m in marks]
    jit_lo = starts[0] if starts else 0
    jit_hi = starts[-1] + 4096 if starts else 0

    samples = collections.Counter()
    for line in open(args.samples):
        parts = line.split()
        if parts and not parts[0].startswith("#"):
            samples[int(parts[0], 16)] += int(parts[1]) if len(parts) > 1 else 1
    total = sum(samples.values())

    by_stage = collections.Counter()
    by_pc = collections.Counter()
    by_pc_stage = collections.Counter()
    other = collections.Counter()
    for addr, n in samples.items():
        if jit_lo <= addr < jit_hi:
            i = bisect.bisect_right(starts, addr) - 1
            if i >= 0:
                _, pc, st = marks[i]
                by_stage[st] += n
                by_pc[pc] += n
                by_pc_stage[(pc, st)] += n
                continue
        other[addr] += n

    names = {}
    if other:
        addrs = sorted(other)
        out = subprocess.run(["llvm-symbolizer", f"--obj={args.exe}", "--functions=short", "--demangle", "--inlining=false"],
                             input="\n".join(hex(a) for a in addrs), capture_output=True, text=True).stdout
        for a, b in zip(addrs, out.strip().split("\n\n")):
            names[a] = b.splitlines()[0] if b else "??"
    funcs = collections.Counter()
    for a, n in other.items():
        funcs[names.get(a, "??")] += n

    jit = sum(by_stage.values())
    print(f"{total} samples: {100.0 * jit / total:.1f}% in JIT code, {100.0 * (total - jit) / total:.1f}% elsewhere")
    print("JIT code by stage:")
    for st, n in by_stage.most_common():
        print(f"  {100.0 * n / total:6.2f}%  {STAGES[st]}")
    print("Elsewhere by function:")
    for f, n in funcs.most_common(args.top):
        print(f"  {100.0 * n / total:6.2f}%  {f}")
    print("Hottest pairs (pc: stages):")
    for pc, n in by_pc.most_common(args.top):
        detail = ", ".join(f"{STAGES[st]} {100.0 * by_pc_stage[(pc, st)] / total:.2f}" for st in range(7) if by_pc_stage[(pc, st)])
        print(f"  {100.0 * n / total:6.2f}%  {pc:05x}: {detail}")


if __name__ == "__main__":
    main()
