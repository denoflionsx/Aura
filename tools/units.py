#!/usr/bin/env python3
"""List upstream game translation units from the Super-ROM layout.

Use this to compare sources with game/units.txt. Each row contains the image
name and a path relative to the upstream src/ directory.
"""

import argparse
import tomllib
from pathlib import Path


def units(decomp: Path, walkthrough=False):
    targets = tomllib.loads((decomp / "config/layout.toml").read_text(encoding="utf-8"))["targets"]
    if walkthrough:
        targets["main"].append("source/testhook")
        targets["gcmn"].append("source/testworld")

    source = decomp / "src"
    seen = set()
    for image, names in targets.items():
        for name in names:
            if name in seen or name.startswith(("sdk/", "mw/", "msl/", "vu/")):
                continue
            seen.add(name)
            path = next((p for p in source.glob(name + ".*") if p.suffix.lower() in (".c", ".cpp", ".s", ".dsm")), None)
            if path is None:
                raise FileNotFoundError(f"{image}: missing src/{name}")
            if path.suffix.lower() in (".c", ".cpp"):
                yield image, path.relative_to(source).as_posix()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("decomp", type=Path, help="path to the IMOQ_Decomp checkout")
    parser.add_argument("--paths-only", action="store_true", help="print only the paths")
    parser.add_argument("--walkthrough", action="store_true", help="include the optional PCSX2 test hooks")
    args = parser.parse_args()
    for image, path in units(args.decomp, args.walkthrough):
        print(path if args.paths_only else f"{image} {path}")


if __name__ == "__main__":
    main()
