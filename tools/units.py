#!/usr/bin/env python3
"""List the decomp's game translation units from its Splat layouts.

The PC build compiles the game's own C/C++ units and replaces everything the
PS2 build linked from Sony's SDK, newlib, and the Metrowerks runtime
(src/sdk, src/mw, src/msl) with the host C/C++ runtime and port/ps2.

Output: one `<image> <path relative to the decomp's src/>` pair per line.
"""

import argparse
import re
import sys
from pathlib import Path

IMAGES = {
    "main": "config/main.yaml",
    "gcmn": "config/gcmn/gcmn.yaml",
    "demo": "config/demo/demo.yaml",
    "desktop": "config/desktop/desktop.yaml",
    "toppage": "config/toppage/toppage.yaml",
}
# Libraries the host runtime or port/ps2 replaces.
REPLACED_PREFIXES = ("sdk/", "mw/", "msl/")
SEGMENT = re.compile(r"^\s*-\s*\[\s*(?:0x[0-9a-fA-F]+|auto)\s*,\s*(c|cpp)\s*,\s*([^,\]\s]+)")
# Mapping form: - {start: 0x3c0, type: cpp, name: source/DataControl, ...}
SEGMENT_MAP = re.compile(r"^\s*-\s*\{(?=.*\btype:\s*(c|cpp)\s*[,}])(?=.*\bname:\s*([^,}\s]+))")
# Data sections linked from a C/C++ object, including data-only units with no code segment:
# - {start: auto, type: o, name: src/source/spcchat.cpp, section: .data, ...}
SEGMENT_OBJ = re.compile(r"^\s*-\s*\{(?=.*\btype:\s*o\s*[,}])(?=.*\bname:\s*src/([^,}\s]+?)\.(c|cpp|CPP)\s*[,}])")


def units(decomp: Path):
    seen = set()
    for image, layout in IMAGES.items():
        for line in (decomp / layout).read_text().splitlines():
            m = SEGMENT.match(line) or SEGMENT_MAP.match(line)
            if m:
                kind, name = m.groups()
            else:
                m = SEGMENT_OBJ.match(line)
                if not m:
                    continue
                name, ext = m.groups()
                kind = "c" if ext == "c" else "cpp"
            if name.startswith(REPLACED_PREFIXES):
                continue
            ext = ".c" if kind == "c" else ".cpp"
            path = name + ext
            if not (decomp / "src" / path).exists():
                upper = name + ext.upper()
                if (decomp / "src" / upper).exists():
                    path = upper
                else:
                    print(f"warning: {image}: missing src/{path}", file=sys.stderr)
                    continue
            if path in seen:
                continue
            seen.add(path)
            yield image, path


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("decomp", type=Path, help="path to the IMOQ_Decomp checkout")
    parser.add_argument("--paths-only", action="store_true", help="print only the paths")
    args = parser.parse_args()
    for image, path in units(args.decomp):
        print(path if args.paths_only else f"{image} {path}")


if __name__ == "__main__":
    main()
