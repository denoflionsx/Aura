#!/usr/bin/env python3
"""Symbolizes the backtraces in an imoq crash or `timeout -s ABRT` log, grouped by thread.

    tools/symbolize_log.py run.log [--exe build/linux-game/imoq] [--depth 8]
"""
import argparse
import re
import subprocess

FRAME = re.compile(r"imoq(?:\.exe)?\(\S*\)\s*\[(0x[0-9a-f]+)\]|\[crash\]\s+(0x[0-9a-f]+)$")
SKIP = ("print_backtrace", "report", "report_thread", "??")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--exe", default="build/linux-game/imoq")
    ap.add_argument("--depth", type=int, default=8)
    args = ap.parse_args()

    groups = [["crashing thread", []]]
    with open(args.log, errors="replace") as f:
        for line in f:
            if "--- thread" in line:
                groups.append([line.strip().strip("[crash] -"), []])
                continue
            m = FRAME.search(line.strip())
            if m:
                groups[-1][1].append(m.group(1) or m.group(2))

    addrs = sorted({a for _, frames in groups for a in frames})
    if not addrs:
        print("no frames found")
        return
    out = subprocess.run(
        ["llvm-symbolizer", f"--obj={args.exe}", "--functions=short", "--demangle", "--inlining=false"],
        input="\n".join(addrs), capture_output=True, text=True, check=True).stdout
    blocks = [b.splitlines() for b in out.strip().split("\n\n")]
    names = {}
    for a, b in zip(addrs, blocks):
        func = b[0] if b else "??"
        loc = b[1].rsplit("/", 1)[-1] if len(b) > 1 else ""
        names[a] = (func, loc)

    for title, frames in groups:
        shown = [names[a] for a in frames if names[a][0] not in SKIP]
        if not shown:
            continue
        print(f"== {title}")
        for func, loc in shown[: args.depth]:
            print(f"   {func}  {loc}")


if __name__ == "__main__":
    main()
