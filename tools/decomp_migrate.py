#!/usr/bin/env python3
"""Re-apply the port's mechanical IMOQ_Decomp changes after integrating upstream.

Each step is idempotent and keeps the PS2 build's tokens unchanged:

  guard-size-checks  wrap each top-level `typedef char check_size_...` in
                     `#ifndef PC_PORT` (unless upstream already guards it)
  asm-idioms         rewrite recurring EE/VU0 inline-asm statements as the
                     portability.h macros (VU_STORE_VF0, SQ_ZERO, ...)
  add-includes       give every source file that uses those macros a direct
                     `#include "portability.h"` (never adds it to headers,
                     whose wide inclusion can perturb MWCC's literal order)

    python3 tools/decomp_migrate.py all
    python3 tools/decomp_migrate.py guard-size-checks [--decomp PATH]

Hand-written PC_PORT blocks are not covered; replay those from the previous
state (see docs/porting-plan.md, "Integrating upstream").

For the main branch, whose build compiles IMOQ_Decomp. On modern the game is its own tree (game/)
and the decomp only a reference: upstream fixes are ported to game/ by hand (docs/building.md).
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE_SUFFIXES = (".h", ".c", ".cpp", ".CPP", ".inc")
# Headers with their own PC_PORT branches (or none needed) that the asm pass must skip.
ASM_SKIP = ("portability.h", "vector.h", "include_asm.h", "libgcc_div.h", "cchalt.h")
MACROS = r"\b(ARRAY_COPY|VU_STORE_VF0|SQ_ZERO\w*|VU_FTOI\d+|VU_ITOF0)\("


def files(decomp, dirs, suffixes=SOURCE_SUFFIXES):
    for d in dirs:
        for p in sorted((decomp / d).rglob("*")):
            if p.is_file() and p.suffix in suffixes:
                yield p


# ---- guard-size-checks ----

SIZE_CHECK = re.compile(r"^typedef char check_size_\w+\[sizeof\(.+?\) == (0x[0-9A-Fa-f]+|\d+) \? 1 : -1\];$")


def guard_size_checks(decomp):
    count = 0
    touched = 0
    for p in files(decomp, ("include", "src")):
        lines = p.read_text().split("\n")
        out = []
        changed = False
        for line in lines:
            if SIZE_CHECK.match(line):
                prev = out[-1].strip() if out else ""
                if prev not in ("#ifdef __MWERKS__", "#ifndef PC_PORT"):
                    out += ["#ifndef PC_PORT", line, "#endif"]
                    count += 1
                    changed = True
                    continue
            out.append(line)
        if changed:
            p.write_text("\n".join(out))
            touched += 1
    print(f"guard-size-checks: guarded {count} checks in {touched} files")


# ---- asm-idioms ----

OPERAND = r"((?:[^()]|\((?:[^()]|\([^()]*\))*\))+)"
WS = r"\s*"
ASM_RULES = [
    ("VU_STORE_VF0", r'__asm__ volatile\("sqc2 \$vf0, 0x0\(%0\)"' + WS + ":" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + r"\)",
     "VU_STORE_VF0({0})"),
    ("SQ_ZERO_MEMORY", r'__asm__ volatile\("sq \$zero, 0x0\(%0\)"' + WS + ":" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + ":" + WS
     + r'"memory"' + WS + r"\)", "SQ_ZERO_MEMORY({0})"),
    ("SQ_ZERO", r'__asm__ volatile\("sq \$(?:zero|0), 0x0\(%0\)"' + WS + ":" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + r"\)",
     "SQ_ZERO({0})"),
    ("SQ_ZERO_TO", r'__asm__ volatile\("sq \$zero, %0"' + WS + ":" + WS + r'"=m"\(' + OPERAND + r"\)" + WS + r"\)", "SQ_ZERO_TO({0})"),
    ("VU_FTOI12", r'__asm__ volatile\("qmtc2\.ni %1, \$vf1; vftoi12\.x \$vf1, \$vf1; qmfc2\.ni %0, \$vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0"'
     + WS + ":" + WS + r'"=r"\(' + OPERAND + r"\)" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + r"\)", "VU_FTOI12({0}, {1})"),
    ("VU_FTOI0", r'__asm__ volatile\("qmtc2\.ni %1, \$vf1; vftoi0\.x \$vf1, \$vf1; qmfc2\.ni %0, \$vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0"'
     + WS + ":" + WS + r'"=r"\(' + OPERAND + r"\)" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + r"\)", "VU_FTOI0({0}, {1})"),
    ("VU_ITOF0", r'__asm__ volatile\("qmtc2\.ni %1, \$vf1; vitof0\.x \$vf1, \$vf1; qmfc2\.ni %0, \$vf1"' + WS + ":" + WS + r'"=r"\('
     + OPERAND + r"\)" + WS + ":" + WS + r'"r"\(' + OPERAND + r"\)" + WS + r"\)", "VU_ITOF0({0}, {1})"),
]


def asm_idioms(decomp):
    rules = [(name, re.compile(rx), repl) for name, rx, repl in ASM_RULES]
    counts = {name: 0 for name, _, _ in rules}
    for p in files(decomp, ("include", "src/source", "src/system"), (".h", ".c", ".cpp", ".CPP")):
        if p.name in ASM_SKIP:
            continue
        text = p.read_text()
        new = text
        for name, rx, repl in rules:
            def sub(m, repl=repl, name=name):
                counts[name] += 1
                return repl.format(*m.groups())
            new = rx.sub(sub, new)
        if new != text:
            p.write_text(new)
    print(f"asm-idioms: {sum(counts.values())} sites {counts}")


# ---- add-includes ----

def add_includes(decomp):
    added = []
    for p in files(decomp, ("src/source", "src/system"), (".c", ".cpp", ".CPP")):
        text = p.read_text()
        if not re.search(MACROS, text) or '#include "portability.h"' in text:
            continue
        lines = text.split("\n")
        inc = [i for i, l in enumerate(lines) if l.startswith("#include")]
        if not inc:
            print(f"add-includes: {p}: no #include to anchor on; add it by hand", file=sys.stderr)
            continue
        at = next((i for i in inc if lines[i] > '#include "portability.h"' and lines[i] != '#include "include_asm.h"'), inc[-1] + 1)
        lines.insert(at, '#include "portability.h"')
        p.write_text("\n".join(lines))
        added.append(str(p.relative_to(decomp)))
    print(f"add-includes: added to {len(added)} files")
    for a in added:
        print(f"  {a}")


STEPS = {
    "guard-size-checks": guard_size_checks,
    "asm-idioms": asm_idioms,
    "add-includes": add_includes,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("step", choices=[*STEPS, "all"])
    parser.add_argument("--decomp", type=Path, default=ROOT / "IMOQ_Decomp")
    args = parser.parse_args()
    steps = list(STEPS) if args.step == "all" else [args.step]
    for s in steps:
        STEPS[s](args.decomp)


if __name__ == "__main__":
    main()
