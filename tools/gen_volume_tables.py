#!/usr/bin/env python3
"""Put back the Vol. 1-3 copies of tables the Super-ROM keeps only in their Vol. 4 form.

The Super-ROM (IMOQ_Decomp 449dcdf8) builds every volume from Quarantine's tables, so a Vol. 1
game's trades, shops and item boxes held Vol. 4 items. This reads each volume's matched
decompilation from the IMOQ_Decomp submodule's history, and for every table a volume had in
another form writes a copy named volN_TABLE into the same unit (so the asset overlay's text
tables register it: mods edit each volume's copy). Tables a volume shares with Vol. 4 aren't
copied: that volume uses the main one. Lookups (arrays of tables) get per-volume copies that
point at the right ones, and each table the game reads gets TABLEVol(), the current volume's
(volumeNum), declared in game/include/source/voltables.h.

Missing rows come from the next volume. The pinned Super-ROM supplies the updated companion
stock, starter gear and Bane scrolls while the volume-specific tables stay editable by mods.

    python3 tools/gen_volume_tables.py        (then tools/gen_text_registry.py)
"""
import re
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parent.parent
game = root / 'game'
decomp = root / 'IMOQ_Decomp'
# The matched decompilations' final commits: Infection, Mutation, Outbreak, Quarantine.
COMMITS = {1: '53663e4ff', 2: '16ae2f99c', 3: '34ca5148d', 4: '731b1e5cd'}
# unit: tables the game reads through TABLEVol()
UNITS = {
    'tradelst': ['npcDefTradeList', 'spcDefTradeList', 'tpcTradeList', 'spcTradeLimitList'],
    'shoplist': ['itemShopItemList', 'equipShopItemList', 'magicShopItemList'],
    'itemlist': ['ItemBoxList', 'idolItemList', 'idolSubItemList'],
    'fetbl': ['feTbl'],
}
# Asked first: an Archipelago-Infection save's own lists (port/game/infection_ap.cpp), or null.
FIRST = {
    'itemShopItemList': 'PC_InfectionShops(0)',
    'equipShopItemList': 'PC_InfectionShops(1)',
    'magicShopItemList': 'PC_InfectionShops(2)',
    'spcDefTradeList': 'PC_InfectionPartyTrades()',
}
BEGIN = '// ---- Vol. 1-3 tables (tools/gen_volume_tables.py: generated, edit the volN_ tables in mods) ----'
END = '// ---- end of the Vol. 1-3 tables ----'


def git_show(commit, path):
    r = subprocess.run(['git', '-C', str(decomp), 'show', f'{commit}:{path}'], capture_output=True, text=True)
    return r.stdout if r.returncode == 0 else None


def strip(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    s = re.sub(r'//[^\n]*', '', s)
    return re.sub(r'^#line[^\n]*\n', '', s, flags=re.M)


def expand(s, include):
    """#include "x.inc" (from `include`) and object-like #defines, expanded."""
    s = s.replace('\\\n', ' ')

    def inc(m):
        text = include(m.group(1))
        return strip(text) if text is not None else m.group(0)

    s = re.sub(r'^\s*#include\s+"([^"]+\.inc)"[^\n]*$', inc, s, flags=re.M)
    defines = {}
    for m in re.finditer(r'^\s*#define\s+(\w+)\s+([^\n]*)$', s, flags=re.M):
        defines[m.group(1)] = m.group(2).strip()
    s = re.sub(r'^\s*#define[^\n]*$', '', s, flags=re.M)
    for _ in range(4):
        for k, v in defines.items():
            s = re.sub(rf'\b{k}\b', v, s)
    return s


class Table:
    def __init__(self, static, type_, name, dims, body):
        self.static, self.type, self.name, self.dims, self.body = static, type_, name, dims, body

    def rows(self):
        """The initializer's top-level elements, as text."""
        out, depth, start = [], 0, None
        inner = self.body[1:-1]
        for i, c in enumerate(inner):
            if c == '{':
                if depth == 0:
                    start = i
                depth += 1
            elif c == '}':
                depth -= 1
                if depth == 0:
                    out.append(inner[start:i + 1])
        if not out:  # flat: numbers or names
            out = [x.strip() for x in inner.split(',') if x.strip()]
        return out

    def numbers(self):
        n = re.findall(r'-?\b(?:0x[0-9A-Fa-f]+|\d+)\b', self.body)
        while n and n[-1] == '-1' and '{' not in self.body[1:]:  # (a flat list's trailing empty slots: padding)
            n.pop()
        return n

    def names(self):
        return [w for w in re.findall(r'\b[A-Za-z_]\w*\b', self.body)]


def tables(text):
    out = {}
    for m in re.finditer(r'^(static\s+)?(?:const\s+)?([A-Za-z_][\w:]*\*?)\s+(\w+)\s*((?:\[[^\]]*\])+)\s*=\s*\{', text, flags=re.M):
        i = m.end() - 1
        depth = 0
        for j in range(i, len(text)):
            depth += text[j] == '{'
            depth -= text[j] == '}'
            if depth == 0:
                break
        out[m.group(3)] = Table(bool(m.group(1)), m.group(2), m.group(3), m.group(4), text[i:j + 1])
    return out


def volume_tables(unit, vol):
    src = git_show(COMMITS[vol], f'src/source/{unit}.cpp')
    include = lambda p: git_show(COMMITS[vol], f'include/{p}') or git_show(COMMITS[vol], f'src/include/{p}')
    return tables(expand(strip(src), include))


def generate(unit):
    path = game / 'src' / 'source' / f'{unit}.cpp'
    text = path.read_text(encoding='utf-8')
    if BEGIN in text:
        text = text[:text.index(BEGIN)].rstrip() + '\n\n' + text[text.index(END) + len(END):].lstrip('\n')
    include = lambda p: (game / 'include' / p).read_text(encoding='utf-8') if (game / 'include' / p).exists() else None
    marker = '#include "pc_text.h"'
    current = tables(expand(strip(text.partition(marker)[0]), include))
    vols = {v: volume_tables(unit, v) for v in COMMITS}
    if unit in ('shoplist', 'tradelst'):
        source = git_show('HEAD', f'src/source/{unit}.cpp')
        imoq = tables(expand(strip(source), lambda _: None))
    lookups = {n for n, t in current.items() if any(w in current for w in t.names())}
    copies = {1: {}, 2: {}, 3: {}}  # vol -> name -> Table (the copy, as written)
    lines = [BEGIN, 'extern int volumeNum;', '']
    for vol in (3, 2, 1):  # (later first: an earlier volume borrows its missing rows from them)
        for name, cur in current.items():
            if name in lookups:
                continue
            mine = vols[vol].get(name)
            if mine is not None and vols[4][name].numbers()[:len(mine.numbers())] == mine.numbers():
                continue  # as Vol. 4's (or its first rows, a party or NPC count ago): the main table
            if mine is None:
                continue  # (TABLEVol() takes the next volume's)
            if name == 'spcDefTradeList':
                mine.body = imoq[name].rows()[vol - 1]
            elif name == 'equipShopItemList_01':
                mine = imoq[name]
            elif name == 'magicShopItemList_03':
                mine = imoq['magicShopItemList_03BeforeOutbreak']
            rows = mine.rows()
            want = len(cur.rows())
            if len(rows) < want and '{' in cur.body[1:]:  # fewer rows: the next volume's
                for later in range(vol + 1, 5):
                    src = copies.get(later, {}).get(name) or vols[later].get(name)
                    if src is not None and len(src.rows()) >= want:
                        rows = rows + src.rows()[len(rows):want]
                        break
            dims = cur.dims
            if dims.startswith('[]'):
                dims = f'[{len(cur.rows())}]' + dims[2:]
            if not any(r.startswith('{') for r in rows):
                while len(rows) > len(cur.rows()) and rows[-1] == '-1':
                    rows = rows[:-1]  # (empty slots past the main table's: its size holds the rest)
            if any(r.startswith('{') for r in rows):
                body = '{\n    ' + ',\n    '.join(re.sub(r'\s+', ' ', r) for r in rows) + ',\n}'
            else:  # a flat list: 12 to a line
                body = '{\n' + ''.join('    ' + ', '.join(rows[i:i + 12]) + ',\n' for i in range(0, len(rows), 12)) + '}'
            copies[vol][name] = Table(cur.static, cur.type, f'vol{vol}_{name}', dims, body)
    for vol in (1, 2, 3):
        for name in current:
            if name in copies[vol]:
                t = copies[vol][name]
                lines.append(f'{"static " if t.static else ""}{t.type} {t.name}{t.dims} = {t.body};')
                lines.append('')
    # The lookups: per volume, when one of their tables is that volume's own.
    for vol in (1, 2, 3):
        for name in sorted(lookups):
            cur = current[name]
            refs = cur.names()
            if not any(r in copies[vol] for r in refs):
                continue
            body = cur.body
            for r in sorted(set(refs), key=len, reverse=True):
                if r in copies[vol]:
                    body = re.sub(rf'\b{r}\b', f'vol{vol}_{r}', body)
            copies[vol][name] = Table(cur.static, cur.type, f'vol{vol}_{name}', cur.dims, body)
            lines.append(f'{"static " if cur.static else ""}{cur.type} vol{vol}_{name}{cur.dims} = {body};')
            lines.append('')
    decls = []
    for name in UNITS[unit]:
        ret = f'decltype(&{name}[0])'
        lines.append(f'// {name} for the current volume (volumeNum): its own if it had one in retail, else the next one\'s.')
        lines.append(f'{ret} {name}Vol()')
        lines.append('{')
        if name in FIRST:
            lines.append(f'    if (auto infection = {FIRST[name]}) {{')
            lines.append('        return infection;')
            lines.append('    }')
        lines.append('    switch (volumeNum) {')
        for vol in (1, 2, 3):
            pick = next((v for v in range(vol, 4) if name in copies[v]), None)
            if pick is not None:
                lines.append(f'    case {vol}:')
                lines.append(f'        return vol{pick}_{name};')
        lines.append('    }')
        lines.append(f'    return {name};')
        lines.append('}')
        lines.append('')
        decls.append(f'{ret} {name}Vol();')
    lines.append(END)
    block = '\n'.join(lines) + '\n\n'
    at = text.index(marker) if marker in text else len(text)
    text = text[:at] + block + text[at:]
    path.write_text(text, encoding='utf-8')
    # Tables the text registry knows by name (numbers, lookups): their copies too.
    extra = root / 'tools' / 'text_tables_extra.txt'
    have = extra.read_text(encoding='utf-8').splitlines()
    names = {l.strip() for l in have}
    add = [f'vol{v}_{k}' for v in (1, 2, 3) for k in copies[v] if k in names and f'vol{v}_{k}' not in names]
    if add:
        extra.write_text('\n'.join(have + add) + '\n', encoding='utf-8')
    n = sum(len(c) for c in copies.values())
    print(f'{unit}: {n} volume copies ({", ".join(f"Vol. {v}: {len(copies[v])}" for v in (1, 2, 3))})')
    return decls


header = ['// Generated by tools/gen_volume_tables.py: each table for the current volume (volumeNum).', '#pragma once', '',
          '#include "source/ccSaveData.h"', '#include "source/fetbl.h"', '#include "source/itemlist.h"', '#include "source/shoplist.h"', '']
for unit in UNITS:
    header += generate(unit)
(game / 'include' / 'source' / 'voltables.h').write_text('\n'.join(header) + '\n', encoding='utf-8')
