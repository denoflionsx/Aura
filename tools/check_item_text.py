#!/usr/bin/env python3
"""Every item, equipment and skill description has its three lines, and the desktop's music, wallpaper
and movie notes their two: the menus always read that many. One that ends sooner shows the text stored
after it (the next items' names); the PS2's string alignment left blanks there. Run by ctest."""
import re
import sys
from pathlib import Path

GAME = Path(__file__).resolve().parent.parent / 'game'
TABLES = {  # file: lines read of a row's description (the row's last string)
    'include/source/itemtbl_text.inc': 3,
    'include/source/equiptbl_text.inc': 3,
    'include/source/skilltbl_text.inc': 3,
    'src/source/MediaTbl.cpp': 2,
    'src/source/wavetbl.cpp': 2,
    'src/source/walltbl.cpp': 2,
}
ROW = re.compile(r'"((?:[^"\\]|\\.)*)"\s*(?:,\s*-?\w+\s*)?\}')

bad = total = 0
for name, lines in TABLES.items():
    for at, row in enumerate((GAME / name).read_text(encoding='latin-1').split('\n'), 1):
        if not row.startswith('    { "') or not (m := ROW.search(row)):
            continue
        total += 1
        if m[1].count('\\0') + 1 < lines:
            print(f'{name}:{at}: the description needs {lines} lines (end it with \\0 for each empty one): {row.strip()[:90]}')
            bad += 1
print(f'{total} descriptions, {bad} too short')
sys.exit(bad > 0)
