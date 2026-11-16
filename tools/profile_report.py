#!/usr/bin/env python3
"""Summarizes an IMOQ_PROFILE sample file by function.

    tools/profile_report.py samples.txt [--exe build/linux-game/imoq] [--top 40]
"""
import argparse
import collections
import subprocess


def symbolize(exe, addrs):
    out = subprocess.run(["llvm-symbolizer", f"--obj={exe}", "--functions=short", "--demangle", "--inlining=false"],
                         input="\n".join("0x" + a for a in addrs), capture_output=True, text=True, check=True).stdout
    return {a: (b.splitlines()[0] if b else "??") for a, b in zip(addrs, out.strip().split("\n\n"))}


def report_stacks(args):
    stacks = [line.split() for line in open(args.samples) if line.strip()]
    names = symbolize(args.exe, sorted({a for st in stacks for a in st}))
    skip = {"on_wall", "??", "__restore_rt"}
    counts = collections.Counter()
    for st in stacks:
        fs = [names[a] for a in st if names[a] not in skip][:7]
        counts[" < ".join(fs)] += 1
    total = sum(counts.values())
    print(f"{total} samples")
    for k, n in counts.most_common(args.top):
        print(f"{100.0 * n / total:6.2f}%  {k}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("samples")
    ap.add_argument("--exe", default="build/linux-game/imoq")
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--stacks", action="store_true", help="input is IMOQ_PROFILE_WALL stacks")
    args = ap.parse_args()
    if args.stacks:
        report_stacks(args)
        return
    lines = [line.strip() for line in open(args.samples) if line.strip()]
    maps = []  # (start, end, file offset, path) of executable shared-library mappings
    for line in lines:
        if line.startswith("# "):
            f = line[2:].split()
            if len(f) >= 6 and f[5].startswith("/") and ".so" in f[5]:
                lo, hi = (int(x, 16) for x in f[0].split("-"))
                maps.append((lo, hi, int(f[2], 16), f[5]))
    counts = collections.Counter(line for line in lines if not line.startswith("#"))
    total = sum(counts.values())
    # Samples in shared libraries: resolve against the library file.
    lib_names = {}
    for lo, hi, off, path in maps:
        inside = [a for a in counts if lo <= int(a, 16) < hi]
        if not inside:
            continue
        out = subprocess.run(["llvm-symbolizer", f"--obj={path}", "--functions=short", "--demangle", "--inlining=false"],
                             input="\n".join(hex(int(a, 16) - lo + off) for a in inside), capture_output=True, text=True).stdout
        for a, b in zip(inside, out.strip().split("\n\n")):
            name = b.splitlines()[0] if b else "??"
            lib_names[a] = f"{name} [{path.rsplit('/', 1)[-1]}]"
    addrs = [a for a in counts if a not in lib_names]
    out = subprocess.run(["llvm-symbolizer", f"--obj={args.exe}", "--functions=short", "--demangle", "--inlining=false"],
                         input="\n".join("0x" + a for a in addrs), capture_output=True, text=True, check=True).stdout
    blocks = out.strip().split("\n\n")
    by_func = collections.Counter()
    for a, b in zip(addrs, blocks):
        by_func[b.splitlines()[0] if b else "??"] += counts[a]
    for a, name in lib_names.items():
        by_func[name] += counts[a]
    print(f"{total} samples")
    for func, n in by_func.most_common(args.top):
        print(f"{100.0 * n / total:6.2f}%  {n:7d}  {func}")


if __name__ == "__main__":
    main()
