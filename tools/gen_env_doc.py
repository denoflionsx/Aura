#!/usr/bin/env python3
"""Generate docs/environment.md from IMOQ_* getenv calls and command-line help.

    python3 tools/gen_env_doc.py
"""
import collections
import pathlib
import re

root = pathlib.Path(__file__).resolve().parent.parent
uses = collections.defaultdict(list)
sources = sorted(list((root / 'port').rglob('*.cpp')) + list((root / 'port').rglob('*.h')) + list((root / 'port').rglob('*.inc')) + list((root / 'game' / 'src').rglob('*.cpp')))
for p in sources:
    lines = p.read_text(encoding='utf-8').splitlines()
    for i, line in enumerate(lines):
        for m in re.finditer(r'(?:getenv|env_ll)\("(IMOQ_[A-Z0-9_]+)"', line):
            comment = ''
            c = re.search(r'//\s*(.*)', line)
            if c:
                comment = c.group(1)
            elif i > 0 and lines[i - 1].strip().startswith('//'):
                comment = lines[i - 1].strip()[2:].strip()
            uses[m.group(1)].append((p.relative_to(root).as_posix(), comment))

main = (root / 'port' / 'main.cpp').read_text(encoding='utf-8')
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
    text = d.read_text(encoding='utf-8')
    for k in uses:
        if re.search(r'\b' + k + r'\b', text):
            docs[k].append(d.name)


def has(*parts):
    return lambda k: any(s in k for s in parts)


groups = [
    ('Same as a command-line flag', lambda k: k in flags),
    ('Data, saves and logs', has('ASSETS', 'DATA_TRACE', 'DISC_', 'MEMCARD', 'DEBUG_SAVE', 'LOG_NAME', 'NO_LOG', 'UNPACK', 'AUDIO')),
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
# Notes for the variables whose comment beside the code doesn't say what they do
NOTES = {
    'IMOQ_AMBIENT': 'beside a fixed-shape picture: `1` the ambient backdrop, `0` black bars',
    'IMOQ_CONFIG_PATH': 'set by the game itself to the options file (`--config`)',
    'IMOQ_DETERMINISTIC_DUMP': "logs the threads' states the first time a deterministic run has to force a field",
    'IMOQ_DUMP_EVERY': 'K: with `IMOQ_DUMP_FRAME`, every K frames after it too',
    'IMOQ_DUMP_FRAME': 'N: writes frame N as `frameN.ppm`',
    'IMOQ_DUMP_LIVE': "with `IMOQ_DUMP_FRAME`, frames don't wait for the rasterizer",
    'IMOQ_DYNAMIC_TIMESTEP': '`0`: `--no-dynamic-timestep`',
    'IMOQ_GPU_DISPLAY_CHECK': 'in a deterministic run, compares the frame composed on the GPU with the one read from memory',
    'IMOQ_GS_SYNC_DECODES': 'reference runs: textures are decoded after a drain',
    'IMOQ_INPUT': 'FRAME:WHAT[+WHAT],...: scripted presses',
    'IMOQ_INPUT_LOG': 'logs each press of `IMOQ_INPUT`',
    'IMOQ_INPUT_SWAPS': "`IMOQ_INPUT` counts the game's frames (buffer swaps) instead",
    'IMOQ_NET_RELAY_ALL': "a host relays every player's state at full rate, wherever they are",
    'IMOQ_REPLAY_DUMP': 'N: writes the Nth displayed frame, or with `IMOQ_REPLAY_REF` the first that differs from it',
    'IMOQ_ROOM_CHANGES': "`quick` or `instant`, over `imoq.ini`'s `room-changes`",
    'IMOQ_SETUP_TEST': 'PATH;PATH;...: answers the disc window with these images, with a picture before and after',
    'IMOQ_SLOT': '`--slot`',
    'IMOQ_SMESH_AT': 'X,Y: logs each skinned block drawn over that pixel in a frame between',
    'IMOQ_SYNC_DMA': 'DMA chains run at once, not on their own thread',
    'IMOQ_TEST_AUTO_ATTACK': "`1`: on at each fight's start; `2`: only logs, for the attack button held",
    'IMOQ_TEST_CLOCK': '"YYYY-MM-DD HH:MM:SS": the holidays\' clock starts there',
    'IMOQ_TEST_SCENE': "on a server's field, a scene from frame 300 to 600",
    'IMOQ_TEST_USE': "ID,PLACE[,N]: Kite uses that item's skill on the party's member in that place, N times if given",
    'IMOQ_VU_AOT': '`0`: without the precompiled VU programs',
    'IMOQ_VU_JIT': '`0`: VU programs interpreted',
    'IMOQ_WIN_TUNE': "`0`: without Windows' scheduling hints",
}
out = ['# Environment variables', '',
       'Generated by `tools/gen_env_doc.py`. Set switches to `1` to enable them. The `IMOQ_TEST_*` variables and the',
       'debug options work only in builds with the testing switches, which packages leave out ([building.md](building.md)).', '']
done = set()
for title, match in groups:
    keys = [k for k in sorted(uses) if k not in done and match(k)]
    if not keys:
        continue
    out += [f'## {title}', '', '| Variable | Read in | Notes |', '| --- | --- | --- |']
    for k in keys:
        done.add(k)
        files = sorted(set(u[0] for u in uses[k]))
        if k in NOTES:
            note = NOTES[k]
        elif k in flags:
            note = f'`{flags[k]}`'
        else:
            note = next((c for _, c in uses[k] if c and not c.startswith('Counters')), '').replace('|', '\\|')
        if docs.get(k):
            note += (' ' if note else '') + '(see ' + ', '.join(docs[k]) + ')'
        out.append(f'| `{k}` | {", ".join(f"`{f}`" for f in files)} | {note} |')
    out.append('')
(root / 'docs' / 'environment.md').write_text('\n'.join(out), encoding='utf-8', newline='\n')
print(f'{len(done)} variables in docs/environment.md')
