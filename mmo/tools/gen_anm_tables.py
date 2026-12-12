#!/usr/bin/env python3
"""Writes mmo/data/src/anm_tables.json: each enemy race's animation tables (`xxxxAnmTbl`, the
eleven animation chunk names per model in game/src/source/enemy*.cpp), and which table each kind
of the enemy table uses (`entry.anm`, game/include/source/enemytbl_text.inc; an unpacked base
can't name it). Chunk names only: no game data. Run from the repository root."""
import json, pathlib, re

out = {}
for f in sorted(pathlib.Path("game/src/source").glob("enemy*.cpp")):
    text = f.read_text(encoding="utf-8")
    for m in re.finditer(r"ccChunkName\s+(\w+AnmTbl)\s*\[\s*\d+\s*\]\s*=\s*\{(.*?)\};", text, re.S):
        out[m.group(1)] = re.findall(r'"([^"]*)"', m.group(2))
tbl = pathlib.Path("game/include/source/enemytbl_text.inc").read_text(encoding="latin-1")
tbl = tbl[tbl.index("enemyTbl["):]
kinds = [None if m.group(1) in ("0", "") else m.group(1)
         for m in re.finditer(r'\{\s*-?\d+,\s*-?\d+,\s*-?\d+,\s*-?\d+,\s*-?\d+,\s*-?\d+,\s*(\w*|0),\s*"[^"]*",\s*\{', tbl)]
missing = sorted({k for k in kinds if k and k not in out})
assert not missing, missing
path = pathlib.Path("mmo/data/src/anm_tables.json")
path.write_text(json.dumps({"tables": out, "kinds": kinds}, indent=0, sort_keys=True) + "\n", encoding="utf-8")
print(f"{len(out)} tables, {len(kinds)} kinds ({sum(1 for k in kinds if k)} with a table) -> {path}")
