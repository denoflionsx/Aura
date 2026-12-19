#!/usr/bin/env python3
"""Where the European discs' programs hold the game's text: port/assets/language_tables.inc.

Aura reads the French, German, Italian and Spanish text from the player's own European discs
(port/assets/language.cpp). This writes only where each of the game's tables is in them: for every
table with text, the volume whose disc has it, the program it is in, its address per language, and
how its rows line up. No text goes into the file.

The volume is the one whose English text (the same discs hold it) is the game's own, so a table is
never taken from a volume that says something else.

    imoq --unpack-text DIR
    python3 tools/gen_language_tables.py DIR/TEXT PROGRAMS

PROGRAMS/v1 ... v4: each European disc's HACK.0n? files and PRG_PR?/ folders. The addresses come from
the IMOQ_Decomp submodule's origin/<volume>-pal branches.
"""
import difflib
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / 'game' / 'include' / 'source'
BRANCH = {1: 'infection', 2: 'mutation', 3: 'outbreak', 4: 'quarantine'}
LANGUAGES = [('english', 'E', ''), ('french', 'F', 'F'), ('german', 'G', 'G'), ('italian', 'I', 'I'), ('spanish', 'S', 'S')]
PROGRAMS = ['main', 'gcmn', 'desktop', 'toppage', 'demo']
SIZES = {'b': 1, 'B': 1, 'h': 2, 'H': 2, 'i': 4, 'I': 4, 'f': 4, 'q': 8, 'Q': 8, 'd': 8, 's': 4, 'p': 4, 'c': 1}
# File names: the localized pictures, not words
FILE_NAMES = {('ccFileList', 'name'), ('HtmlData', 'ccsName'), ('HtmlData', 'chunk'), ('WallData', 'name'), ('WallData', 'AnmName'),
              ('WaveData', 'title')}  # (the last: the game's own numbers, BGM 01)
LINE_COUNTS = {'line', 'maxLines'}
ALIAS = {('ccEvMsgData', 'emode'): 'mode', ('ccEvMsgData', 'str'): 'lines', ('ccMsgData', 'emode'): 'mode', ('ccMsgData', 'str'): 'lines'}


def decomp():
    # (a worktree's own submodule may be empty: the main checkout's then)
    main = subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
    for p in (ROOT / 'IMOQ_Decomp', Path(main).parent / 'IMOQ_Decomp'):
        if (p / '.git').exists():
            return p
    sys.exit('the IMOQ_Decomp submodule is needed')


def registries():
    types, tables = {}, []
    for f in sorted(GAME.glob('*_registry.inc')):
        s = f.read_text()
        for name, body in re.findall(r'PcTextField pcTextFields_(\w+)\[\] = \{(.*?)\n\};', s, re.S):
            types.setdefault(name, [(n, k, int(c), t) for n, k, c, t in re.findall(r'\{ "(\w+)", offsetof\([^)]*\), \'(.)\', (\d+), (?:0|"(\w+)") \}', body)])
        unit = re.search(r'pcTextTables_(\w+)\[\]', s)
        for name, ty, row in re.findall(r'\{ "(\w+)", \(void\*\)&?\w+, sizeof\(\w+\), "([^"]+)", ([^,]+),', s):
            tables.append((unit.group(1), name, ty))
    return types, tables


def headers(git):
    """The decomp's classes: {name: (size, {field: offset})}, from the offsets its headers carry."""
    out = {}
    names = subprocess.run(['git', '-C', str(git), 'grep', '-l', 'size 0x', 'origin/quarantine-pal', '--', 'include'], capture_output=True, text=True).stdout.split()
    for path in names:
        s = subprocess.run(['git', '-C', str(git), 'show', path], capture_output=True, text=True).stdout
        for name, body, size in re.findall(r'^(?:class|struct) (\w+)[^{;]*\{(.*?)^\};? ?/\* size (0x[0-9A-Fa-f]+)', s, re.S | re.M):
            fields = {}
            for at, decl in re.findall(r'/\* (0x[0-9A-Fa-f]+) \*/\s*([^;{]+);', body):
                m = re.search(r'(\w+)\s*(?:\[[^;]*)?$', decl.strip()) if '(*' not in decl else None
                if m:
                    fields[m.group(1)] = int(at, 16)
            out.setdefault(name, (int(size, 16), fields))
    return out


class Types:
    def __init__(self, types, classes):
        self.types, self.classes, self.cache = types, classes, {}

    def layout(self, name):
        """(size, align, [(json key, kind, count, type, PS2 offset, step)])"""
        if name not in self.cache:
            at, align, fields = 0, 1, []
            size_of, offsets = self.classes.get(name, (0, {}))
            known = size_of and all(n in offsets for n, _, _, _ in self.types[name])
            for n, k, c, t in self.types[name]:
                size, al = self.layout(t)[:2] if k == 't' else (SIZES[k],) * 2
                at = offsets[n] if known else (at + al - 1) // al * al
                fields.append((ALIAS.get((name, n), n), k, c, t, at, size))
                at += size * c
                align = max(align, al)
            self.cache[name] = (size_of if known else (at + align - 1) // align * align, align, fields)
        return self.cache[name]

    def texts(self, name):
        return any(k in 'sc' or k == 't' and self.texts(t) for _, k, _, t, _, _ in self.layout(name)[2])

    def element(self, ty):
        return 4 if ty == 's' else self.layout(ty[2:])[0]

    def slots(self, name, at=0):
        """The offsets language.cpp reads, in the registry's order: strings, char buffers, line counts."""
        out = []
        for n, k, c, t, off, step in self.layout(name)[2]:
            if k == 'c':
                out.append(at + off)
            elif k == 's' or k == 'i' and n in LINE_COUNTS:
                out += [-1 if (name, n) in FILE_NAMES else at + off + i * step for i in range(c)]
            elif k == 't':
                for i in range(c):
                    out += self.slots(t, at + off + i * step)
        return out


class Program:
    def __init__(self, folder, volume, letter, suffix):
        self.images = {}
        d = (folder / f'HACK.0{volume}{letter}').read_bytes()
        off, va, _, size = struct.unpack_from('<4I', d, struct.unpack_from('<I', d, 28)[0] + 4)
        self.images['main'] = (va, d[off:off + size])
        for n in PROGRAMS[1:]:
            d = (folder / f'PRG_PR{suffix}' / f'{n.upper()}.PRG').read_bytes()
            self.images[n] = (struct.unpack_from('<I', d, 8)[0], d)

    def at(self, program, address, size):
        for n in (program, 'main'):
            base, d = self.images[n]
            if base <= address and address + size <= base + len(d):
                return d[address - base:address - base + size]
        return None

    def string(self, program, address):
        if not address:
            return None
        for n in ('main', program):
            base, d = self.images[n]
            if base <= address < base + len(d):
                end = d.find(b'\0', address - base)
                return d[address - base:end].decode('cp1252', 'replace')
        return None

    def strings(self, types, program, ty, raw, out):
        if ty == 's':
            out.append(self.string(program, struct.unpack('<I', raw)[0]))
            return
        for key, k, c, t, at, step in types.layout(ty[2:])[2]:
            if (ty[2:], key) in FILE_NAMES:
                out += [None] * c
                continue
            for i in range(c):
                q = raw[at + i * step:at + (i + 1) * step]
                if k == 's':
                    out.append(self.string(program, struct.unpack('<I', q)[0]))
                elif k == 't':
                    self.strings(types, program, 'T:' + t, q, out)
            if k == 'c':
                out.append(raw[at:at + c].split(b'\0')[0].decode('cp1252', 'replace'))


def first(v):
    return (v[0] if v else '') if isinstance(v, list) else v


def json_strings(types, ty, v, out):
    if ty == 's':
        out.append(first(v))
        return
    for key, k, c, t, _, _ in types.layout(ty[2:])[2]:
        x = v.get(key)
        if k == 'c':
            out.append(x)
        elif k in 'st':
            for one in (x if c > 1 else [x]):
                if k == 's':
                    out.append(first(one))
                else:
                    json_strings(types, 'T:' + t, one, out)


def words(s):
    if s and sum(c > '~' for c in s) * 4 > len(s):
        return ''
    return re.sub(r'[^A-Za-z0-9]+', '', s or '').lower()  # (some rows hold untranslated Japanese: not compared)


def alike(a, b):
    """How much of two rows' text is the same, 0 to 1 (the European English was lightly edited)."""
    n = [(words(x), words(y)) for x, y in zip(a, b) if y is not None and (words(x) or words(y))]
    return sum(x == y or difflib.SequenceMatcher(None, x, y, False).ratio() > .6 for x, y in n) / len(n) if n else 1.0


def line_up(ours, theirs):
    """For each of our rows the disc's row with its text, -1 where there's none."""
    if len(ours) == len(theirs) and sum(alike(a, b) for a, b in zip(ours, theirs)) >= .6 * len(ours):
        return list(range(len(ours)))
    n, m = len(ours), len(theirs)
    if n * m > 60000:
        return [-1] * n
    score = [[alike(a, b) for b in theirs] for a in ours]
    best = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            best[i][j] = max(best[i + 1][j], best[i][j + 1], best[i + 1][j + 1] + (score[i][j] if score[i][j] > .5 else -1))
    rows, i, j = [-1] * n, 0, 0
    while i < n and j < m:
        if score[i][j] > .5 and best[i][j] == best[i + 1][j + 1] + score[i][j]:
            rows[i], i, j = j, i + 1, j + 1
        elif best[i][j] == best[i + 1][j]:
            i += 1
        else:
            j += 1
    return rows


def symbols(git, volume, language):
    path = 'config/symbols.tsv' if language == 'english' else f'config/{language}/symbols.tsv'
    r = subprocess.run(['git', '-C', str(git), 'show', f'origin/{BRANCH[volume]}-pal:{path}'], capture_output=True, text=True, check=True)
    out = {}
    for l in r.stdout.splitlines()[1:]:
        c = l.split('\t')
        if len(c) >= 4 and c[0] in PROGRAMS:
            out.setdefault(c[2], (c[0], int(c[1], 16), int(c[3])))
    return out


def all_lines(ty, disc, program, address, size, strings):
    """Of a table of plain strings, what follows each one's first NUL too: its other lines."""
    if ty != 's':
        return None
    raw = disc.at(program, address, size) or b''
    out = []
    for (at,) in struct.iter_unpack('<I', raw[:len(raw) // 4 * 4]):
        for n in ('main', strings):
            base, d = disc.images[n]
            if at and base <= at < base + len(d):
                out.append(d[at - base:d.find(b'\0\0', at - base)])
                break
    return out


# Units of file and effect names, not words (some carry a language's letter: STR8000F)
NOT_TEXT = {'datatbl', 'strtbl', 'strdemo', 'snddtbl', 'filelib', 'sndlib', 'world', 'effect', 'particle', 'bosseff', 'boss07', 'gameover', 'demo', 'desktop', 'toppage'}


def main():
    text, programs = Path(sys.argv[1]), Path(sys.argv[2])
    git = decomp()
    field_types, tables = registries()
    types = Types(field_types, headers(git))
    discs = {(v, l): Program(programs / f'v{v}', v, letter, suffix) for v in BRANCH for l, letter, suffix in LANGUAGES}
    english = {v: discs[v, 'english'] for v in BRANCH}
    where = {(v, l): symbols(git, v, l) for v in BRANCH for l, _, _ in LANGUAGES}
    units = {}
    entries, missing, partial = [], [], []
    # The disc's text tables by their English, for those whose names differ (strMsg1210)
    by_text, subtitles = {}, []
    for v in BRANCH:
        for name, (program, address, size) in where[v, 'english'].items():
            if name.startswith(('strMsg', 'evMsg')) and size and size % 12 == 0:
                rows = read_rows(types, english[v], program, 'T:ccEvMsgData', address, size)
                if rows and name.startswith('strMsg'):
                    subtitles.append((v, name, [''.join(words(x) for x in r) for r in rows]))
                if rows:
                    by_text.setdefault(''.join(words(x) for r in rows for x in r)[:60], []).append((v, name))
    for unit, name, ty in tables:
        if unit in NOT_TEXT or not (ty == 's' or ty.startswith('T:') and types.texts(ty[2:])):
            continue
        if unit not in units:
            f = text / f'{unit}.json'
            units[unit] = json.loads(f.read_text(encoding='utf-8')) if f.exists() else {}
        value = units[unit].get(name)
        if value is None:
            continue
        flat = [x for r in value for x in r] if value and isinstance(value[0], list) and ty[:2] == 'T:' else value
        if ty == 's' and any(isinstance(x, list) and any(isinstance(y, list) for y in x) for x in value):
            flat = [x for r in value for x in r]
        elif ty == 's' and re.search(r'\{ "%s", [^,]*, [^,]*, "s", (?!0,)' % name, (GAME / f'{unit}_registry.inc').read_text()):
            flat = [x for r in value for x in r]
        ours = []
        try:
            for row in flat:
                out = []
                json_strings(types, ty, row, out)
                ours.append(out)
        except (AttributeError, TypeError):
            continue  # (an item list: labels, no text of its own)
        lines = [y for x in value for y in (x if isinstance(x, list) else [x]) if isinstance(y, str)] if ty == 's' else []
        if not any(words(x) for r in ours for x in r) and not any(words(x) for x in lines):
            continue
        key = ''.join(words(x) for r in ours for x in r)[:60]
        prefix = re.match(r'vol([1-3])_(.*)', name)
        order = [int(prefix.group(1))] if prefix else [4, 3, 2, 1]
        candidates = [(v, prefix.group(2) if prefix else name) for v in order] + by_text.get(key, [])
        best = None
        if unit == 'strmsg' and not any(n in where[v, 'english'] for v, n in candidates):
            whole = [''.join(words(x) for x in r) for r in ours]
            near = []
            for v, n, rows in subtitles:
                if abs(len(rows) - len(whole)) <= 3:
                    near.append((len(set(whole) & set(rows)), v, n))
            candidates = [(v, n) for c, v, n in sorted(near, reverse=True)[:4] if c]
        # (a language that words a sentence its own way can lack a table: the others still have it)
        whole = [(v, n) for v, n in candidates if all(n in where[v, l] for l, _, _ in LANGUAGES)]
        for v, n in whole or [(v, n) for v, n in candidates if sum(n in where[v, l] for l, _, _ in LANGUAGES) > 2]:
            if n not in where[v, 'english']:
                continue
            program, address, size = where[v, 'english'][n]
            for strings in [program] if program != 'main' else ['main', 'gcmn', 'desktop', 'toppage']:
                theirs = read_rows(types, english[v], program, ty, address, size, strings)
                if not theirs or not any(x for r in theirs for x in r):
                    continue
                rows = line_up(ours, theirs)
                good = sum(alike(a, theirs[r]) if r >= 0 else 0 for a, r in zip(ours, rows)) / len(ours)
                full = sum(x is not None for r in theirs for x in r)
                if best is None or (round(good, 6), full) > (round(best[0], 6), best[6]):
                    best = (good, v, n, rows, len(theirs), strings, full)
            if best and best[0] > .999:
                break
        if best is None or best[0] < .3 and not name.startswith('saveSysMsg'):  # (the card's notes: shorter in Europe)
            missing.append((unit, name, round(best[0], 2) if best else None))
            continue
        good, v, n, rows, count, strings, _ = best
        program, address, size = where[v, 'english'][n]
        theirs = read_rows(types, english[v], program, ty, address, size, strings)
        same = all_lines(ty, english[v], program, address, size, strings)
        ok = True
        changed = False
        for l, _, _ in LANGUAGES[1:]:
            if n not in where[v, l]:
                print('  not in', l + ':', unit, name)
                continue
            program, address, size = where[v, l][n]
            other = read_rows(types, discs[v, l], program, ty, address, size, strings)
            if other is None or len(other) != count:
                ok = False
                print('  different shape:', unit, name, v, l, count, other and len(other))
                break
            changed = changed or other != theirs or all_lines(ty, discs[v, l], program, address, size, strings) != same
        if not ok or not changed:
            continue  # (the same words in every language: nothing to read)
        if rows != list(range(len(rows))):
            partial.append((unit, name, v, len(ours), count, sum(r < 0 for r in rows)))
        entries.append((unit, name, v, ty, where[v, 'english'][n][0], strings, [where[v, l].get(n, (0, 0))[1] for l, _, _ in LANGUAGES[1:]], rows, count))
    out = ['// Generated by tools/gen_language_tables.py: where the European discs hold each table (no text).', '']
    maps, kinds = [], {'s': 0}
    out.append('static const LanguageTable kLanguageTables[] = {')
    for unit, name, v, ty, program, strings, at, rows, count in entries:
        m = -1
        if rows != list(range(len(rows))):
            m = len(maps)
            maps += [len(rows)] + rows
        out.append('    {{ "{}", "{}", {}, {}, {}, {}, {{ {} }}, {}, {} }},'.format(unit, name, kinds.setdefault(ty, len(kinds)), v, PROGRAMS.index(program), PROGRAMS.index(strings), ', '.join(hex(a) for a in at), count, m))
    out += ['};', '', '// Rows that don\'t run one to one: a count, then the disc\'s row for each of ours (-1: none)', 'static const short kLanguageRows[] = {']
    for i in range(0, len(maps), 24):
        out.append('    ' + ' '.join(f'{x},' for x in maps[i:i + 24]))
    out += ['    0,', '};', '', '// A row on the disc: its size, and where its strings and line counts are', 'static const LanguageRow kLanguageRowTypes[] = {']
    for ty in kinds:
        slots = [0] if ty == 's' else types.slots(ty[2:])
        out.append('    {{ {}, {}, {{ {} }} }}, // {}'.format(types.element(ty), len(slots), ', '.join(map(str, slots)), 'a string' if ty == 's' else ty[2:]))
    out += ['};', '', '// The letters past ASCII: each volume\'s two sheets and their spacing, per language', 'static const LanguageFont kLanguageFonts[4][4] = {']
    for v in BRANCH:
        out.append('    {{ {} }},'.format(', '.join('{{ {} }}'.format(', '.join(hex(where[v, l][n][1]) for n in ('ef12x20', 'ef8x16', 'englishFontOfsL', 'englishFontOfsS'))) for l, _, _ in LANGUAGES[1:])))
    words_at, lost = place_words(git, discs)
    out += ['};', '', '// The short texts inside the code (PC_Tr, PC_Text): their English or place, the volume, and the', '// program, address and length per language (0: that language has none)', 'static const LanguageWord kLanguageWords[] = {']
    for key, v, at in words_at:
        out.append('    {{ {}, {}, {{ {} }}, {{ {} }}, {{ {} }} }},'.format(json.dumps(key), v, ', '.join(str(at.get(l, (0,))[0]) for l, _, _ in LANGUAGES[1:]), ', '.join(hex(at[l][1]) if l in at else '0' for l, _, _ in LANGUAGES[1:]), ', '.join(str(at[l][2]) if l in at else '0' for l, _, _ in LANGUAGES[1:])))
    files = pictures(git)
    out += ['};', '', '// The translated picture files in the Quarantine disc\'s DATA.BIN: the game\'s path, then each', '// language\'s offset and size', 'static const LanguagePicture kLanguagePictures[] = {']
    out += ['    {{ "{}", {{ {} }}, {{ {} }} }},'.format(n, ', '.join(hex(o) for o, _ in at), ', '.join(str(z) for _, z in at)) for n, at in files]
    out += ['};', '', '// The first scene\'s files (the Epitaph of the Twilight is a picture in them), in its STREAM/STRPAL.BIN', 'static const LanguagePicture kLanguageScene =']
    at = scene(git)
    out += ['    {{ "STREAM/str0001e", {{ {} }}, {{ {} }} }};'.format(', '.join(hex(o) for o, _ in at), ', '.join(str(z) for _, z in at)), '']
    (ROOT / 'port' / 'assets' / 'language_tables.inc').write_text('\n'.join(out))
    print(len(words_at), 'short texts placed; not found:', *lost)
    print(len(entries), 'tables placed;', len(partial), 'with rows of their own:')
    for p in partial:
        print('  ', *p)
    print(len(missing), 'stay English:')
    print('  ', ' '.join(f'{u}/{n}({g})' for u, n, g in missing))


# The bosses' files have a copy per language with the same pictures (their names aren't in them)
SAME_PICTURES = re.compile(r'boss/')
# The dungeons' files: one for all, with every language's UP and DOWN in the map's texture
SHARED_PICTURES = re.compile(r'dungeon/SD[0-9A]A?\.CCS$')


def pictures(git):
    """[(DATA path, [(offset, size) per language])]: a file NAME.CCS with NAMEF, NAMEG, NAMEI and NAMES beside it,
    or one file for all the languages."""
    def source(f):
        return subprocess.run(['git', '-C', str(git), 'show', f'origin/quarantine-pal:include/source/{f}'], capture_output=True, text=True, check=True).stdout
    starts = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', re.sub(r'//[^\n]*', '', source('datatbl_offsets.inc')))]
    out = []
    for start, (folder, body) in zip(starts, re.findall(r'FILEDATA (\w+)CCSTbl\[\d*\] = \{(.*?)\n\};', source('datatbl_files.inc'), re.S)):
        at = {n.upper(): (start + (int(o, 0) + 0x7FF & ~0x7FF), int(z)) for n, o, z in re.findall(r'\{ "([^"]+)", (0x[0-9A-Fa-f]+|\d+), (\d+), \d+ \}', body)}
        for name in sorted(at):
            if SHARED_PICTURES.match(f'{folder}/{name}'):
                out.append((f'DATA/{folder}/{name}', [at[name]] * (len(LANGUAGES) - 1)))
                continue
            stem = name.removesuffix('.CCS')
            each = [stem + c.upper() + '.CCS' for _, _, c in LANGUAGES[1:]]
            if stem != name and all(n in at and at[n][1] for n in each) and not SAME_PICTURES.match(folder + '/'):
                out.append((f'DATA/{folder}/{name}', [at[n] for n in each]))
    return out


def scene(git):
    """[(offset, size) per language] of scene 0001's files: its stream's first part."""
    text = subprocess.run(['git', '-C', str(git), 'show', 'origin/quarantine-pal:include/source/strtbl_files.inc'], capture_output=True, text=True, check=True).stdout
    out = []
    for _, _, c in LANGUAGES[1:]:
        name = 'str0001' + c.lower()
        m = re.search(r'\{ "%s", (0x[0-9a-f]+), 3, 6, 0, 0 \},\s*\{ "%se", (0x[0-9a-f]+), (\d+), 0, 16, \d+ \}' % (name, name), text)
        out.append((int(m.group(1), 16) + int(m.group(2), 16), int(m.group(3))))
    return out


ESCAPE = re.compile(r'\\(x[0-9A-Fa-f]+|[0-7]{1,3}|.)')
LITERAL = r'"((?:[^"\\]|\\.)*)"'


def unescape(s):
    def one(m):
        e = m.group(1)
        if e[0] == 'x':
            return chr(int(e[1:], 16))
        return chr(int(e, 8)) if e[0] in '01234567' else {'n': '\n', 't': '\t', 'r': '\r'}.get(e, e)
    return ESCAPE.sub(one, s)


def code_words(git):
    """The short texts inside the European code, {key: {language: text}}: of a LOCALIZED(...), its
    English; of what only other languages have (#if LANGUAGE == ...), "Function/n"."""
    out = {}
    letters = {l.upper(): l for l, _, _ in LANGUAGES}
    files = subprocess.run(['git', '-C', str(git), 'grep', '-lE', r'LOCALIZED\(|LANGUAGE [!=]= ', 'origin/quarantine-pal', '--', 'src', 'include/source/mapmsg.h'], capture_output=True, text=True).stdout.split()
    for path in files:
        s = subprocess.run(['git', '-C', str(git), 'show', path], capture_output=True).stdout.decode('utf-8', 'replace')
        for m in re.finditer(r'LOCALIZED\(', s):
            at, args = m.end(), ['']
            depth = 0
            while depth >= 0 and at < len(s):
                q = re.compile(LITERAL).match(s, at)
                if q:
                    args[-1] += q.group(1)
                    at = q.end()
                    continue
                c = s[at]
                depth += (c == '(') - (c == ')')
                if c == ',' and not depth:
                    args.append('')
                elif not c.isspace() and depth >= 0:
                    args[-1] += '' if c == '"' else '\0'  # (not a string)
                at += 1
            if len(args) == 5 and not any('\0' in a for a in args) and args[0] and 'cdrom0' not in args[0]:
                out.setdefault(unescape(args[0]), {l: unescape(a) for (l, _, _), a in zip(LANGUAGES[1:], args[1:])})
        function, stack, count = '', [], {}
        every = set(letters.values())
        for line in s.split('\n'):
            if re.match(r'[A-Za-z].*\w\(', line) and not line.rstrip().endswith(';'):
                function, count = re.search(r'(\w+)\(', line).group(1), {}
            d = re.match(r'#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', line)
            if not d:
                inside = set.intersection(every, *[x[0] for x in stack])
                if 'english' not in inside and 'LOCALIZED' not in line:
                    for text in re.findall(LITERAL, line):
                        for l in inside:
                            n = count[l] = count.get(l, -1) + 1
                            if re.search('[A-Za-z]{2}', re.sub('#[A-Z]|%[a-z]', '', text)):
                                out.setdefault(f'{function}/{n}', {})[l] = unescape(text)
                continue
            kind, what = d.groups()
            if kind == 'endif':
                stack.pop()
                continue
            on = {letters[x] for x in re.findall(r'LANGUAGE == LANGUAGE_(\w+)', what)} or every - {letters[x] for x in re.findall(r'LANGUAGE != LANGUAGE_(\w+)', what)}
            if kind.startswith('if'):
                stack.append((on, every - on if on != every else every))
            else:
                left = stack.pop()[1]
                stack.append((left, set()) if kind == 'else' else (on & left, left - on))
    # namemsg.h: a file per language, each constant by its name (of an array: its name/n)
    for l, _, _ in LANGUAGES[1:]:
        s = subprocess.run(['git', '-C', str(git), 'show', f'origin/quarantine-pal:include/{l}/source/namemsg.h'], capture_output=True).stdout.decode('utf-8')
        for name, array, value in re.findall(r'^static char\* (\w+)(\[\d*\])? = (.*?);$', s, re.S | re.M):
            each = re.findall(r'(?:%s\s*)+' % LITERAL.replace('((', '(?:(').replace(')*)', ')*)'), value) if array else [value]
            for i, one in enumerate(each):
                text = unescape(''.join(re.findall(LITERAL, one)))
                if text and '"' in one and (not array or name == 'NameInfoBlock'):
                    out.setdefault(f'{name}/{i}' if array else name, {})[l] = text
    return out


def place_words(git, discs):
    """Where the discs have each of those, Vol. 4's first: [(key, volume, {language: (program, address)})]"""
    out, lost = [], []
    for key, texts in sorted(code_words(git).items()):
        best = None
        for v in (4, 3, 2, 1):
            at = {}
            for l, text in texts.items():
                want = text.encode('cp1252', 'replace') + b'\0'
                for p in PROGRAMS[:4]:
                    base, d = discs[v, l].images[p]
                    i = d.find(b'\0' + want)
                    if i >= 0:
                        at[l] = (PROGRAMS.index(p), base + i + 1, len(want) - 1)
                        break
            if best is None or len(at) > len(best[1]):
                best = (v, at)
        if best[1]:
            out.append((key, *best))
        if len(best[1]) < len(texts):
            lost.append((key, sorted(set(texts) - set(best[1]))))
    return out, lost


def read_rows(types, program, where, ty, address, size, strings=None):
    element = types.element(ty)
    if not element or size % element:
        return None
    raw = program.at(where, address, size)
    if raw is None:
        return None
    rows = []
    for i in range(size // element):
        out = []
        program.strings(types, strings or where, ty, raw[i * element:(i + 1) * element], out)
        rows.append(out)
    return rows


if __name__ == '__main__':
    main()
