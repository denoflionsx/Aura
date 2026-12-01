#!/usr/bin/env python3
"""Writes the DATA.BIN catalog (game/include/source/datatbl_files.inc, datatbl_offsets.inc) for the
retail Quarantine DATA.BIN.

The Super-ROM tree (IMOQ_Decomp's IMOQ branch) ships the catalog of its own repacked, LZ4-HC
DATA.BIN. The port reads the retail disc's DATA.BIN (its gzip members, kept in base.zip as they
are), so the catalog has to give the retail offsets and sizes: the decomp keeps them in
config/retail_tables.json (data_bin), which this turns back into the two include files.

    tools/superrom_catalog.py [retail_tables.json]

Without an argument, the file is read from IMOQ_Decomp's origin/IMOQ (git show).
"""
import json
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
if len(sys.argv) > 1:
    tables = json.loads(Path(sys.argv[1]).read_text())
else:
    text = subprocess.run(['git', '-C', str(root / 'IMOQ_Decomp'), 'show', 'origin/IMOQ:config/retail_tables.json'],
                          check=True, capture_output=True, text=True).stdout
    tables = json.loads(text)
data = tables['data_bin']
inc = root / 'game' / 'include' / 'source'

lines = ['// DATA.BIN files per category: name, offset, packed (gzip) and unpacked size, as on the retail',
         '// Quarantine disc (tools/superrom_catalog.py, from the decomp\'s config/retail_tables.json)', '']
for cat in data['categories']:
    rows = cat['rows']
    lines.append(f"FILEDATA {cat['name']}[{len(rows)}] = {{")
    for name, ofs, packed, unpacked in rows:
        lines.append(f'    {{ "{name}", 0x{ofs:X}, {packed}, {unpacked} }},')
    lines.append('};')
    lines.append('')
(inc / 'datatbl_files.inc').write_text('\n'.join(lines))

offsets = data['category_offsets']
body = ', '.join(f'0x{o:08X}' for o in offsets)
(inc / 'datatbl_offsets.inc').write_text('// DATA.BIN category offsets (the retail Quarantine disc: tools/superrom_catalog.py)\n' + body + ',\n')
print(f"{sum(len(c['rows']) for c in data['categories'])} rows in {len(data['categories'])} categories; {len(offsets)} offsets")
