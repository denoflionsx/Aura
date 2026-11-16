#!/usr/bin/env python3
"""Compile every game translation unit for the PC and report what breaks.

This is the progress meter for the portability work in docs/porting-plan.md:
each unit is compiled exactly as IMOQ_BUILD_GAME=ON would, and its errors are
grouped into categories. Nothing is linked.

    python3 tools/probe.py                    # Linux x64 (clang++)
    python3 tools/probe.py --target windows   # Windows x64 (llvm-mingw)
    python3 tools/probe.py --report build/probe-linux.md
    IMOQ_DECOMP=/path/to/experimental/checkout python3 tools/probe.py
"""

import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DECOMP = Path(os.environ.get("IMOQ_DECOMP", ROOT / "IMOQ_Decomp")).resolve()
sys.path.insert(0, str(ROOT / "tools"))
import units as units_mod  # noqa: E402

CATEGORIES = [
    ("size-check", re.compile(r"'check_size_\w+' declared as an array with a negative size")),
    ("pointer-truncation", re.compile(r"cast from pointer to smaller type|loses information")),
    ("inline-asm", re.compile(r"invalid output constraint|unknown register name|invalid instruction|"
                              r"unrecognized instruction|invalid operand|unknown token in expression|"
                              r"instruction requires|expected relocatable expression|<inline asm>")),
    ("mwcc-dialect", re.compile(r"non-const lvalue reference|cannot initialize a variable of type|"
                                r"no matching (function|constructor)|ambiguous|"
                                r"is a private member|cannot be narrowed|narrowing conversion")),
    ("missing-declaration", re.compile(r"undeclared identifier|unknown type name|no member named|"
                                       r"use of undeclared|incomplete type")),
    ("redefinition", re.compile(r"redefinition|conflicting types|conflicts with")),
]


def compiler_for(target):
    if target == "windows":
        tc = ROOT / "tools/toolchain/llvm-mingw/bin/x86_64-w64-mingw32-clang++"
        if not tc.exists():
            sys.exit("llvm-mingw not found; run tools/fetch_toolchain.sh")
        return str(tc)
    return "clang++"


def flags(unit):
    common = [
        "-c", "-o", os.devnull, "-w", "-ferror-limit=0", "-fno-strict-aliasing",
        "-iquote", str(ROOT / "port/include"),
        "-iquote", str(DECOMP / "include"),
        "-iquote", str(DECOMP / "src"),
        "-include", str(ROOT / "port/include/pc_prelude.h"),
    ]
    if unit.endswith(".c"):
        return ["-x", "c", "-std=gnu99"] + common
    lang = ["-x", "c++", "-std=gnu++98", "-fno-exceptions", "-fno-rtti"]
    if unit == "system/main.cpp":
        lang.append("-Dmain=ps2_game_main")
    return lang + common


def source_path(unit):
    # Port-side game code (port/game/) is listed by its repo path; decomp units by src/ path.
    return ROOT / unit if unit.startswith("port/") else DECOMP / "src" / unit


def probe(cxx, unit):
    cmd = [cxx] + flags(unit) + [str(source_path(unit))]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    errors = [line for line in proc.stderr.splitlines() if ": error: " in line]
    return unit, proc.returncode == 0, errors


def categorize(message):
    for name, rx in CATEGORIES:
        if rx.search(message):
            return name
    return "other"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--target", choices=["linux", "windows"], default="linux")
    parser.add_argument("--report", type=Path, help="write a Markdown report here")
    parser.add_argument("--jobs", type=int, default=os.cpu_count())
    parser.add_argument("units", nargs="*", help="limit to these units (paths under src/)")
    args = parser.parse_args()

    cxx = compiler_for(args.target)
    all_units = [path for _, path in units_mod.units(DECOMP)]
    all_units += sorted(str(p.relative_to(ROOT)) for p in (ROOT / "port" / "game").glob("*.cpp"))
    selected = args.units or all_units

    results = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for r in pool.map(lambda u: probe(cxx, u), selected):
            results.append(r)

    passed = [u for u, ok, _ in results if ok]
    by_category = collections.Counter()
    units_by_category = collections.defaultdict(set)
    messages = collections.Counter()
    for unit, ok, errors in results:
        for e in errors:
            msg = e.split(": error: ", 1)[1]
            cat = categorize(e)
            by_category[cat] += 1
            units_by_category[cat].add(unit)
            messages[re.sub(r"'[^']*'", "'…'", msg)] += 1

    lines = [
        f"# Game compile probe ({args.target})",
        "",
        f"{len(passed)} of {len(results)} translation units compile.",
        "",
        "| Category | Errors | Units affected |",
        "| --- | ---: | ---: |",
    ]
    for cat, _ in CATEGORIES + [("other", None)]:
        if by_category[cat]:
            lines.append(f"| {cat} | {by_category[cat]} | {len(units_by_category[cat])} |")
    lines += ["", "## Most common errors", ""]
    for msg, n in messages.most_common(25):
        lines.append(f"- {n} × `{msg}`")
    lines += ["", "## Units", "", "| Unit | Errors |", "| --- | ---: |"]
    for unit, ok, errors in sorted(results, key=lambda r: (len(r[2]), r[0])):
        lines.append(f"| {unit} | {'ok' if ok else len(errors) or 'fail'} |")
    report = "\n".join(lines) + "\n"

    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(report)
    summary_end = report.index("## Units")
    print(report[:summary_end].rstrip())


if __name__ == "__main__":
    main()
