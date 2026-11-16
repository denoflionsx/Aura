#!/usr/bin/env python3
"""Generate port/ps2/sdk_stubs.generated.cpp from the decomp's SDK headers.

Every C-linkage function the PS2 SDK headers declare gets a stub that logs its
first call and returns zero, unless a hand-written file in port/ps2/ already
defines it. Rerun after implementing a function or when the decomp's headers
change:

    python3 tools/gen_sdk_stubs.py [--check]

The stubs don't include the decomp's headers: those use `unsigned long` for
64-bit values, which is 32-bit on Windows. Instead each signature is rewritten
with host-safe types (struct pointers become void*, EE `long` becomes
`long long`). C linkage makes the symbols match whatever the game was compiled
against. The headers are parsed with clang's JSON AST dump (clang on PATH).
"""

import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DECOMP = ROOT / "IMOQ_Decomp"
PORT_PS2 = ROOT / "port" / "ps2"
OUTPUT = PORT_PS2 / "sdk_stubs.generated.cpp"

HEADERS = [
    "eekernel.h",
    "libvu0.h",
    "libgraph.h",
    "libdma.h",
    "libgifpk.h",
    "libpad.h",
    "libcdvd.h",
    "libmc.h",
    "sifrpc.h",
    "sifdev.h",
    "libsdr.h",
    "libmpeg.h",
    "libipu.h",
    "libdev.h",
    "deci2.h",
    "osd_config.h",
]
# mwUtils_PS2.h is not listed: the decomp implements it as game code (src/source/mwUtils_PS2.c).

BUILTIN_WORDS = {
    "void", "char", "short", "int", "long", "float", "double", "signed",
    "unsigned", "const", "volatile", "__int128", "_Bool", "bool",
}


def dump_ast(clang):
    with tempfile.NamedTemporaryFile("w", suffix=".cpp", delete=False) as f:
        for h in HEADERS:
            f.write(f'#include "{h}"\n')
        tu = f.name
    cmd = [
        clang, "-x", "c++", "-std=gnu++17", "-fsyntax-only", "-w",
        "--target=x86_64-linux-gnu",  # LP64, matching the EE's 64-bit long
        "-Xclang", "-ast-dump=json",
        "-include", str(ROOT / "port/include/pc_prelude.h"),
        "-iquote", str(ROOT / "port/include"),
        "-iquote", str(DECOMP / "include"),
        tu,
    ]
    try:
        out = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    finally:
        Path(tu).unlink()
    return json.loads(out)


def update_file(node, state):
    loc = node.get("loc", {})
    for key in (loc, loc.get("spellingLoc", {}), loc.get("expansionLoc", {})):
        if "file" in key:
            state["file"] = key["file"]


def walk(node, state, results, language):
    """Collect top-level function declarations with their header and linkage.

    clang elides "file" when it matches the previous node, so every node is
    visited in order to keep the current file accurate.
    """
    update_file(node, state)
    kind = node.get("kind")
    if kind == "FunctionDecl":
        results.append((state["file"], language, node))
    if kind == "LinkageSpecDecl":
        language = node.get("language", language)
    for child in node.get("inner", []):
        if kind in ("TranslationUnitDecl", "LinkageSpecDecl"):
            walk(child, state, results, language)
        else:
            walk_locs(child, state)


def walk_locs(node, state):
    update_file(node, state)
    for child in node.get("inner", []):
        walk_locs(child, state)


def hand_written_names():
    names = set()
    definition = re.compile(r"^[A-Za-z_][\w\s\*&:,<>]*?\b([A-Za-z_]\w*)\s*\([^;]*$")
    for path in PORT_PS2.glob("*.cpp"):
        if path == OUTPUT:
            continue
        text = path.read_text()
        for line in text.splitlines():
            m = definition.match(line)
            if m:
                names.add(m.group(1))
            # Functions returning function pointers: 'int (*name(args))(int)'.
            m = re.match(r"^[A-Za-z_][\w\s\*]*\(\*\s*([A-Za-z_]\w*)\s*\(", line)
            if m:
                names.add(m.group(1))
        names.update(re.findall(r"PS2_DEFINES\((\w+)\)", text))
    # The AST sees names after port/include/ps2_renames.h (CreateThread -> ee_CreateThread).
    renames = dict(re.findall(r"#define\s+(\w+)\s+(\w+)", (ROOT / "port/include/ps2_renames.h").read_text()))
    return names | {renames[n] for n in names if n in renames}


def host_type(t):
    """Rewrite a clang type spelling for the host, or return None if it can't be."""
    spelling = t.get("desugaredQualType", t["qualType"])
    words = set(re.findall(r"[A-Za-z_]\w*", spelling))
    if not words <= BUILTIN_WORDS:
        # Struct/class involved: only pointers can be passed through opaquely.
        if spelling.rstrip().endswith("*") and "(" not in spelling:
            return "void*"
        return None
    # EE long is 64-bit; spell it so it stays 64-bit on LLP64 hosts too.
    return re.sub(r"(?<!long )\blong\b(?! long| double)", "long long", spelling)


def declarator(type_str, name):
    # Function pointers and pointers to arrays: 'int (*)(int)', 'void (**)()', 'float (*)[4]'.
    m = re.search(r"\((\*+)\)", type_str)
    if m:
        return type_str[: m.start()] + f"({m.group(1)}{name})" + type_str[m.end():]
    return f"{type_str} {name}"


def return_type(fn_type):
    """'int (int, void *)' -> 'int'."""
    depth = 0
    for i in range(len(fn_type) - 1, -1, -1):
        c = fn_type[i]
        if c == ")":
            depth += 1
        elif c == "(":
            depth -= 1
            if depth == 0:
                return fn_type[:i].strip()
    raise ValueError(fn_type)


def render(node):
    name = node["name"]
    fn_type = node["type"].get("desugaredQualType", node["type"]["qualType"])
    ret_spelling = return_type(fn_type)
    if "(*" in ret_spelling:
        return None, "returns a function pointer"
    ret = host_type({"qualType": ret_spelling})
    if ret is None:
        return None, f"return type {ret_spelling!r}"
    params = [p for p in node.get("inner", []) if p.get("kind") == "ParmVarDecl"]
    args = []
    uses = []
    for i, p in enumerate(params):
        pname = p.get("name") or f"arg{i}"
        ptype = host_type(p["type"])
        if ptype is None:
            return None, f"parameter {pname}: {p['type']['qualType']!r}"
        args.append(declarator(ptype, pname))
        uses.append(pname)
    if node.get("variadic") or fn_type.rstrip().endswith("...)"):
        args.append("...")
    body = "".join(f"    (void){u};\n" for u in uses)
    body += f'    PS2_UNIMPLEMENTED("{name}");\n'
    if ret != "void":
        body += "    return {};\n"
    return f"{ret} {name}({', '.join(args) or 'void'})\n{{\n{body}}}\n", None


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--clang", default="clang++")
    parser.add_argument("--check", action="store_true", help="fail if the output is out of date")
    args = parser.parse_args()

    decls = []
    walk(dump_ast(args.clang), {"file": ""}, decls, "C++")
    defined = hand_written_names()
    include_dir = (DECOMP / "include").resolve()

    per_header = {}
    skipped = []
    seen = set()
    count = 0
    for file, language, node in decls:
        path = Path(file)
        if not file or path.parent.resolve() != include_dir or path.name not in HEADERS:
            continue
        name = node.get("name", "")
        if not name or name in seen:
            continue
        seen.add(name)
        if name in defined:
            continue
        if any(c.get("kind") == "CompoundStmt" for c in node.get("inner", [])):
            continue  # inline in the header
        if language != "C":
            skipped.append(f"{name} ({path.name}): C++ linkage")
            continue
        text, why = render(node)
        if text is None:
            skipped.append(f"{name} ({path.name}): {why}")
            continue
        per_header.setdefault(path.name, []).append(text)
        count += 1

    out = [
        "// Generated by tools/gen_sdk_stubs.py. Do not edit by hand: implement a",
        "// function in another port/ps2/ file, then rerun the generator.",
        "// clang-format off",
        '#include "ps2/ps2_log.h"',
        "",
        'extern "C" {',
        "",
    ]
    for header in HEADERS:
        items = per_header.get(header)
        if not items:
            continue
        out.append(f"// ---- {header} ----")
        out.append("")
        out.extend(items)
    out.append('} // extern "C"')
    if skipped:
        out.append("")
        out.append("// Not generated (write these by hand):")
        out.extend(f"//   {s}" for s in skipped)
    result = "\n".join(out).rstrip() + "\n"

    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text() != result:
            sys.exit(f"{OUTPUT.relative_to(ROOT)} is out of date; run tools/gen_sdk_stubs.py")
        return
    OUTPUT.write_text(result)
    print(f"wrote {count} stubs to {OUTPUT.relative_to(ROOT)}"
          + (f"; {len(skipped)} skipped (listed at the end of the file)" if skipped else ""))


if __name__ == "__main__":
    main()
