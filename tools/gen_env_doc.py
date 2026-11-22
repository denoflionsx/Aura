#!/usr/bin/env python3
"""Writes docs/environment.md: every IMOQ_* variable the port reads (getenv in port/ and game/src),
grouped, with the file reading it, its flag when it has one (port/main.cpp's usage text), the
comment beside it and the docs that mention it. Run again after adding or removing one:

    tools/gen_env_doc.py
"""
import collections
import pathlib
import re

root = pathlib.Path(__file__).resolve().parent.parent
uses = collections.defaultdict(list)
sources = sorted(list((root / 'port').rglob('*.cpp')) + list((root / 'port').rglob('*.h')) + list((root / 'game' / 'src').rglob('*.cpp')))
for p in sources:
    lines = p.read_text(errors='replace').splitlines()
    for i, line in enumerate(lines):
        for m in re.finditer(r'getenv\("(IMOQ_[A-Z0-9_]+)"\)', line):
            comment = ''
            c = re.search(r'//\s*(.*)', line)
            if c:
                comment = c.group(1)
            elif i > 0 and lines[i - 1].strip().startswith('//'):
                comment = lines[i - 1].strip()[2:].strip()
            uses[m.group(1)].append((p.relative_to(root).as_posix(), comment))

main = (root / 'port' / 'main.cpp').read_text()
usage = main[main.index('void usage('):main.index('bool parse(')]
flags, flag = {}, None
for line in usage.splitlines():
    m = re.match(r'\s*"  (--[a-z0-9-]+)', line)
    if m:
        flag = m.group(1)
    for e in re.findall(r'\$(IMOQ_[A-Z0-9_]+)', line):
        if flag:
            flags[e] = flag

docs = collections.defaultdict(list)
for d in sorted((root / 'docs').glob('*.md')):
    if d.name == 'environment.md':
        continue
    text = d.read_text()
    for k in uses:
        if re.search(r'\b' + k + r'\b', text):
            docs[k].append(d.name)


def has(*parts):
    return lambda k: any(s in k for s in parts)


groups = [
    ('Same as a command-line flag', lambda k: k in flags),
    ('Data, saves and logs', has('ASSETS', 'DATA_TRACE', 'DISC', 'MEMCARD', 'DEBUG_SAVE', 'LOG_NAME', 'NO_LOG', 'UNPACK', 'AUDIO')),
    ('Automated runs and input', has('INPUT', 'DUMP_FRAME', 'DUMP_EVERY', 'DUMP_LIVE', 'SCREENSHOT', 'BENCH', 'SELFTEST', 'WATCHDOG', 'HASH_SWAPS',
                                     'DETERMINISTIC', 'SYNC_DMA', 'TEST_', 'OVERLAY', 'PERF_LOG', 'MEM_LOG', 'DISPLAY_HZ', 'WIN_TUNE', 'HEAP')),
    ('Profiling', has('PROFILE')),
    ('The GPU renderer', lambda k: k.startswith(('IMOQ_GPU', 'IMOQ_INTERP')) or 'HMESH' in k),
    ('paraLLEl-GS', lambda k: k.startswith(('IMOQ_PGS', 'IMOQ_WS_'))),
    ('The built-in GS and its captures', lambda k: k.startswith(('IMOQ_GS', 'IMOQ_DUMP', 'IMOQ_TEX', 'IMOQ_TRACE_GS')) or
     has('REPLAY', 'VUP', 'DIRECT_DRAW', 'SYNC_WHY', 'TRACE_BIG', 'TRACE_CLUT', 'TRACE_FOGCOL', 'TRACE_FRAME', 'TRACE_PIXEL', 'TRACE_SCANMSK', 'TRACE_TRX')(k)),
    ('VU, VIF and native rendering', has('VU', 'VIF', 'NATIVE', 'SKIN', 'SIDE_STATS', 'LIGHT', 'STROW', 'AOT')),
    ('Other tracing and checks', lambda k: True),
]
out = ['# Environment variables', '',
       'Every `IMOQ_*` variable the port reads, written by `tools/gen_env_doc.py` from the sources (run it again after',
       'adding one). Most are for debugging and measurement; the ones a player might set are the flags\' (first table).',
       'A switch is on at `1`. "Read in" is the file whose code (and its comments) says what it does.', '']
done = set()
for title, match in groups:
    keys = [k for k in sorted(uses) if k not in done and match(k)]
    if not keys:
        continue
    out += [f'## {title}', '', '| Variable | Read in | Notes |', '| --- | --- | --- |']
    for k in keys:
        done.add(k)
        files = sorted(set(u[0] for u in uses[k]))
        if k in flags:
            note = f'`{flags[k]}`'
        else:
            note = next((c for _, c in uses[k] if c and not c.startswith('Counters')), '').replace('|', '\\|')
        if docs.get(k):
            note += (' ' if note else '') + '(see ' + ', '.join(docs[k]) + ')'
        out.append(f'| `{k}` | {", ".join(f"`{f}`" for f in files)} | {note} |')
    out.append('')
(root / 'docs' / 'environment.md').write_text('\n'.join(out))
print(f'{len(done)} variables in docs/environment.md')
