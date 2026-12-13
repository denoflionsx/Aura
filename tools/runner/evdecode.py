#!/usr/bin/env python3
"""Decode the game's event scripts (src/source/evtbl.cpp) into readable steps.

Each event group (Vol N main events are groups 100*(N-1) + 0..49, sub events + 50..99) is a list
of signed shorts:

  header conditions ... 0              conditions for the event to run at all
  { -2 <open tag> <args> }*            "current open" context: scene, town, phase... that applies to
                                       every following step until replaced
  step conditions ... 0                conditions for this step (each step is one event flag bit)
  step actions ... 0                   what the step does once its conditions hold
  ... more steps ...
  -1                                   end of script

Conditions are ccEvent::CheckOpen tags, actions are ccEvent::Execute opcodes (src/source/
evmng.cpp); their argument structs and sizes are read from the source, so this stays in sync
with the code. Dialogue for message opcodes comes from include/source/evmsg_text.inc.

usage:
  tools/evdecode.py --vol 1                 every Vol 1 event
  tools/evdecode.py --group 20              one event group
  tools/evdecode.py --vol 1 --main --json   machine-readable, main events only
"""
import argparse
import json
import re
import sys
from pathlib import Path

# (the port: tools/runner/ beside game/, the decomp's tree)
ROOT = Path(__file__).resolve().parents[2] / 'game'
EVMNG = ROOT / 'src/source/evmng.cpp'
EVENT_H = ROOT / 'include/source/event.h'
EVTBL = ROOT / 'src/source/evtbl.cpp'
EVMSG = ROOT / 'include/source/evmsg_text.inc'
WORLD = ROOT / 'src/source/world_man.cpp'
CHARS = ROOT / 'include/source/chartbl_text.inc'
SERVERS = ['Delta', 'Theta', 'Lambda', 'Sigma', 'Omega']
TOWNS = ['Mac Anu (Delta)', 'Dun Loireag (Theta)', 'Carmina Gadelica (Lambda)', 'Fort Ouph (Sigma)', 'Lia Fail (Omega)']
# Condition tags and opcodes whose `code` is an event area code
AREA_CODE_TAGS = {('cond', 12), ('op', 0x14), ('op', 0x15), ('op', 0x59), ('op', 0x5a), ('op', 0x5b), ('op', 0x5c), ('op', 0x8d)}
# ... and whose `code` is a character ID (with `type` 2, a player character)
CHAR_CODE_TAGS = {('cond', 13), ('cond', 23), ('cond', 24), ('cond', 25), ('cond', 26), ('cond', 27), ('cond', 28), ('cond', 29),
                  ('cond', 36), ('op', 0xb), ('op', 0xd), ('op', 0x10), ('op', 0x11), ('op', 0x4d), ('op', 0x4e), ('op', 0x4f), ('op', 0x50), ('op', 0x51), ('op', 0x53), ('op', 0x56), ('op', 0x57), ('op', 0x6d)}
BANK = 50
BANKS = ['M1', 'S1', 'M2', 'S2', 'M3', 'S3', 'M4', 'S4']

# Condition tags (ccEvent::CheckOpen)
COND_NAMES = {
    1: 'event complete', 2: 'own step done', 3: 'event phase', 4: 'game status', 5: 'at event point',
    6: 'in scene', 7: 'in town', 8: 'in field', 9: 'in dungeon', 40: 'in room', 10: 'event status',
    11: 'event status in range', 12: 'Chaos Gate words entered', 13: 'acted on target',
    14: 'player operation', 15: 'near marker', 16: 'message choice', 17: 'BBS post read',
    18: 'mail read', 19: 'mail status 4', 20: 'mail status 5', 21: 'mail status 6', 22: 'news read',
    23: 'member in party', 24: 'member not in party', 25: 'party is Kite + member',
    26: 'other member in party', 27: 'has member address', 28: 'target present', 29: 'target gone',
    30: 'no active objects', 31: 'no enemies or portals', 32: 'no menu open', 33: 'has item',
    34: 'friendship', 35: 'input', 36: 'target', 37: 'member', 38: 'member', 39: 'number compare',
}
# "Current open" tags (ccEvent::SetCurrentOpen)
OPEN_NAMES = {3: 'phase', 4: 'game status', 6: 'scene', 7: 'town', 8: 'field', 9: 'dungeon',
              2: 'own step done', 5: 'event point', 10: 'event status', 11: 'event status in range'}
# Execute opcodes worth naming for a walkthrough; the rest print as their argument struct
OP_NAMES = {
    0x1: 'set event flag (grp -1: finished, completes at the next scene change; -2: complete)', 0x4: 'step repeats (sets no flag)', 0x7: 'clear message choice', 0x2: 'set step flag', 0x3: 'clear step flag',
    0x5: 'wait', 0x6: 'message', 0x8: 'message', 0x9: 'message', 0xa: 'play cutscene stream',
    0xb: 'spawn entry', 0xc: 'spawn magic portal', 0xd: 'remove character', 0xe: 'forbid operation',
    0xf: 'allow operation', 0xa5: 'forbid operation', 0xa6: 'allow operation', 0x10: 'add target',
    0x11: 'remove target', 0x12: 'ban menus', 0x13: 'clear menu ban', 0x14: 'register area code',
    0x15: 'unregister area code', 0x25: 'message', 0x26: 'message', 0x27: 'message',
    0x4d: 'add party member', 0x4e: 'remove party member', 0x4f: 'set party member flag',
    0x50: 'give member address', 0x51: 'set member address', 0x53: 'clear member address',
    0x59: 'unlock area keywords', 0x5a: 'unlock area keywords (with notice)', 0x5b: 'set gate mark',
    0x5c: 'clear gate mark', 0x5d: 'give item', 0x5e: 'give item (with notice)', 0x5f: 'take item',
    0x60: 'add gold', 0x64: 'change scene', 0x65: 'change request', 0x66: 'desktop wallpaper',
    0x67: 'desktop music', 0x68: 'unlock BBS post', 0x69: 'clear BBS post', 0x6a: 'unlock BBS post',
    0x6b: 'deliver mail', 0x6c: 'deliver mail (volume)', 0x6d: 'deliver mail (member address)',
    0x6e: 'set mail status', 0x6f: 'news', 0x70: 'news', 0x73: 'set crisis', 0x7c: 'virus / protect',
    0x7d: 'allow town move', 0x7e: 'give bracelet (Data Drain, Gate Hacking)', 0x80: 'ban area',
    0x81: 'clear area ban', 0x8a: 'set event status', 0x8b: 'event status', 0x8c: 'event status',
    0x8d: 'unlock gate (protect)', 0x8e: 'talk count', 0x93: 'pause and run', 0x94: 'volume cleared',
    0x95: 'friendship', 0x96: 'open menu', 0x9c: 'name entry', 0x9e: 'open door', 0x9f: 'close door',
    0xa9: 'ending',
}
OPERATIONS = {9: 'action button', 10: 'chat', 11: 'personal menu', 12: 'options', 13: 'map',
              14: 'Gate Out', 28: 'desktop reset'}
GAME_STATUS = {0: 'boot', 1: 'demo', 2: 'desktop', 3: 'top page', 4: 'new game', 5: 'The World',
               6: 'game control'}


def struct_fields(source):
    """struct name -> [(field, count)] for the event argument structs (all signed shorts)."""
    out = {}
    for m in re.finditer(r'^(?:class|struct) (ccEv\w+)\s*\{(.*?)^\};', source, re.M | re.S):
        fields = []
        for f in re.finditer(r'^\s*(?:/\*[^*]*\*/\s*)?(signed short|short|unsigned short|int|float|sceVu0FVECTOR|ccEv\w+)\s+(\w+)(?:\[(\d+)\])?;',
                             m.group(2), re.M):
            if f.group(1) not in ('signed short', 'short', 'unsigned short'):
                fields = None
                break
            fields.append((f.group(2), int(f.group(3) or 1)))
        if fields is not None:
            out[m.group(1)] = fields
    return out


def function_body(lines, signature):
    start = next(i for i, l in enumerate(lines) if l.startswith(signature))
    end = next(i for i in range(start + 1, len(lines)) if lines[i] == '}')
    return '\n'.join(lines[start:end])


def tag_structs(body, advance_pattern, indent=8):
    """tag -> struct the tag's arguments are read as (by how far it advances the script).

    (The port: the outer switch's cases are found by brace depth, not by indent, since a
    preprocessor branch can throw the formatting off; only the first branch of an #if/#else
    counts, so a condition written twice opens one block.)"""
    lines = body.split('\n')
    kept, skip = [], []
    for line in lines:
        t = line.strip()
        if t.startswith('#if'):
            skip.append(False)
            continue
        if t.startswith('#else') or t.startswith('#elif'):
            if skip:
                skip[-1] = True
            continue
        if t.startswith('#endif'):
            if skip:
                skip.pop()
            continue
        if any(skip):
            continue
        kept.append(line)
    depth = 0
    outer = None
    cases = []  # (line index in kept, code)
    for i, line in enumerate(kept):
        code_part = re.sub(r'//.*', '', re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '""', line))
        m = re.match(r'\s*case (0x[0-9a-fA-F]+|\d+):', code_part)
        if m:
            if outer is None and len(line) - len(line.lstrip()) == indent:
                outer = depth
            if depth == outer:
                cases.append((i, int(m.group(1), 0)))
        depth += code_part.count('{') - code_part.count('}')
    if outer is None:  # no case at the decomp's indent: the shallowest case
        return tag_structs_by_indent(body, advance_pattern, indent)
    out = {}
    labels = []
    for n, (i, code) in enumerate(cases):
        j = cases[n + 1][0] if n + 1 < len(cases) else len(kept)
        section = '\n'.join(kept[i:j])
        labels.append(code)
        if n + 1 < len(cases) and re.fullmatch(r'\s*case (?:0x[0-9a-fA-F]+|\d+):\s*(?://[^\n]*)?\s*', section):
            continue
        m = re.search(advance_pattern, section)
        for label in labels:
            out[label] = m.group(1) if m else None
        labels.clear()
    return out


def tag_structs_by_indent(body, advance_pattern, indent):
    out = {}
    found = [len(m.group(1)) for m in re.finditer(r'\n( +)case (?:0x[0-9a-fA-F]+|\d+):', body)]
    indent = min(found) if found else indent
    parts = re.split(r'\n' + ' ' * indent + r'case (0x[0-9a-fA-F]+|\d+): \{?', body)
    for i in range(1, len(parts), 2):
        code, b = int(parts[i], 0), parts[i + 1]
        m = re.search(advance_pattern, b)
        out[code] = m.group(1) if m else None
    return out


def load_tables():
    source = EVMNG.read_text() + EVENT_H.read_text()
    fields = struct_fields(source)
    lines = EVMNG.read_text().split('\n')
    exec_body = function_body(lines, 'int ccEvent::Execute(')
    cond_body = function_body(lines, 'int ccEvent::CheckOpen(')
    open_body = function_body(lines, 'signed short* ccEvent::SetCurrentOpen(')
    # Execute advances with eot = (signed short*)(eos + 1) where eos is the cast struct
    read_params = r'(?:\(|reinterpret_cast<)(?:const\s+)?(ccEv\w+)\s*\*\s*(?:\)\s*eot\b|>\(\s*eot\b)'
    ops = tag_structs(exec_body, read_params)
    conds = tag_structs(cond_body, r'eot \+= sizeof\((ccEv\w+)\)')
    opens = tag_structs(open_body, read_params, indent=4)
    return fields, ops, conds, opens


def load_scripts():
    src = EVTBL.read_text()
    arrays = {m.group(1): [int(x) for x in re.findall(r'-?\d+', m.group(2))]
              for m in re.finditer(r'static short (eventTbl\w+)\[\d+\] = \{(.*?)\};', src, re.S)}
    groups = {}
    for bank_index, bank in enumerate(BANKS):
        m = re.search(r'ccEvTbl eventTbl' + bank + r'\[\d+\] = \{(.*?)\n\};', src, re.S)
        if not m:
            continue
        for i, e in enumerate(re.findall(r'\{ (eventTbl\w+|0), (?:"([^"]*)"|0) \}', m.group(1))):
            if e[0] != '0':
                groups[bank_index * BANK + i] = (e[0], e[1], arrays[e[0]])
    return groups


def load_messages():
    src = EVMSG.read_text()
    tables = {}
    for m in re.finditer(r'static ccEvMsgData (evMsg\w+)\[\d+\] = \{(.*?)\n\};', src, re.S):
        rows = re.findall(r'\{ *(0x[0-9a-fA-F]+|\d+), *("(?:[^"\\]|\\.)*"|0), *((?:"(?:[^"\\]|\\.)*"\s*)+)\}', m.group(2))
        tables[m.group(1)] = [(name.strip('"') if name != '0' else '', re.sub(r'"\s*"', '', text).strip().strip('"')) for _, name, text in rows]
    banks = {}
    for bank_index, bank in enumerate(BANKS):
        m = re.search(r'ccEvMsgData\* evMsgTbl' + bank + r'\[\d+\] = \{(.*?)\};', src, re.S)
        if m:
            for i, name in enumerate(x.strip() for x in m.group(1).split(',') if x.strip()):
                if name != '0':
                    banks[bank_index * BANK + i] = tables.get(name, [])
    return banks


def load_names():
    """Event area code -> (server, words, word IDs); character ID -> name."""
    src = WORLD.read_text()
    word_ids = {}
    for m in re.finditer(r'^WORDPARAM word_\w+\[\] = \{(.*?)^\};', src, re.M | re.S):
        for w in re.finditer(r'\{ "([^"]+)", (\d+),', m.group(1)):
            word_ids.setdefault(w.group(1), int(w.group(2)))
    areas = {}
    m = re.search(r'EVENTAREA_INFO eventAreaInfo\[\] = \{(.*?)\n\};', src, re.S)
    for row in re.finditer(r'\{ (\d+), "([^"]+)", "([^"]+)", "([^"]+)", (\d+),', m.group(1)):
        words = row.group(2, 3, 4)
        areas[int(row.group(1))] = {'server': SERVERS[int(row.group(5))] if int(row.group(5)) < len(SERVERS) else row.group(5),
                                   'words': ' '.join(words), 'word_ids': [word_ids.get(w) for w in words]}
    chars = {}
    for c in re.finditer(r'\{ \{ "([^"]+)", "[^"]*", -?\d+, (\d+),', CHARS.read_text()):
        chars.setdefault(int(c.group(2)), c.group(1))
    return areas, chars


def clean_text(t):
    t = t.replace('\\0', ' / ').replace('#B', '').replace('#W', '').replace('#Y', '').replace('#G', '')
    t = re.sub(r'\\x83\\xA[0-9A-F]', '', t)
    return re.sub(r'( / )+$', '', re.sub(r'\s+', ' ', t)).strip(' /')


class Decoder:
    def __init__(self):
        self.fields, self.ops, self.conds, self.opens = load_tables()
        self.messages = load_messages()
        self.areas, self.chars = load_names()

    def annotate(self, kind, tag, args):
        """Names for the IDs a runner has to act on: areas (with Chaos Gate word IDs), towns, characters."""
        notes = []
        if (kind, tag) in AREA_CODE_TAGS and args.get('code') in self.areas:
            a = self.areas[args['code']]
            notes.append(f"{a['server']} {a['words']} (words {a['word_ids']})")
        if 'field' in args and args['field'] in self.areas:
            a = self.areas[args['field']]
            notes.append(f"field {a['server']} {a['words']}")
        if 'town' in args and isinstance(args['town'], int) and 0 <= args['town'] < len(TOWNS):
            notes.append(f"town {TOWNS[args['town']]}")
        if (kind, tag) in CHAR_CODE_TAGS and args.get('type', 2) == 2 and args.get('code') in self.chars:
            notes.append(self.chars[args['code']])
        return '; '.join(notes)

    def read(self, struct, words, pos):
        layout = self.fields.get(struct)
        if layout is None:
            raise ValueError(f'no layout for {struct}')
        out = {}
        for name, count in layout:
            vals = words[pos:pos + count]
            pos += count
            out[name] = vals[0] if count == 1 else vals
        return out, pos

    def describe(self, kind, tag, args, grp):
        if kind == 'cond':
            name = COND_NAMES.get(tag, f'condition {tag}')
            if tag == 14 and 'num' in args:
                name += f" ({OPERATIONS.get(args['num'], args['num'])})"
            if tag == 4:
                name += f" ({GAME_STATUS.get(args.get('status'), args.get('status'))})"
        elif kind == 'open':
            name = 'context: ' + OPEN_NAMES.get(tag, str(tag))
        else:
            name = OP_NAMES.get(tag, f'op {tag:#x} {self.ops.get(tag) or ""}'.strip())
        text = ''
        if kind == 'op' and tag in (0x6, 0x8, 0x9, 0x25, 0x26, 0x27, 0x89) and isinstance(args.get('msg'), int):
            msgs = self.messages.get(grp, [])
            if 0 <= args['msg'] < len(msgs):
                speaker, t = msgs[args['msg']]
                text = f'{speaker + ": " if speaker else ""}{clean_text(t)}'
        return {'kind': kind, 'tag': tag, 'name': name, 'args': args, 'text': text, 'note': self.annotate(kind, tag, args)}

    def decode(self, grp, words):
        pos = 0
        header = []
        while words[pos] != 0:
            tag = words[pos]
            args, pos = self.read(self.conds[tag], words, pos + 1) if self.conds.get(tag) else ({}, pos + 1)
            header.append(self.describe('cond', tag, args, grp))
        pos += 1
        steps = []
        context = []
        while pos < len(words) and words[pos] != -1:
            while words[pos] == -2:
                tag = words[pos + 1]
                args, pos = self.read(self.opens[tag], words, pos + 2) if self.opens.get(tag) else ({}, pos + 2)
                context = [c for c in context if c['tag'] != tag] + [self.describe('open', tag, args, grp)]
            conds = []
            while words[pos] != 0:
                tag = words[pos]
                args, pos = self.read(self.conds[tag], words, pos + 1) if self.conds.get(tag) else ({}, pos + 1)
                conds.append(self.describe('cond', tag, args, grp))
            pos += 1
            actions = []
            while words[pos] != 0:
                tag = words[pos]
                if tag not in self.ops:
                    raise ValueError(f'group {grp}: unknown opcode {tag:#x} at {pos}')
                args, pos = self.read(self.ops[tag], words, pos + 1) if self.ops[tag] else ({}, pos + 1)
                actions.append(self.describe('op', tag, args, grp))
            pos += 1
            steps.append({'step': len(steps), 'context': list(context), 'conditions': conds, 'actions': actions})
        return {'group': grp, 'header': header, 'steps': steps}


def fmt_args(args, note=''):
    out = ', '.join(f'{k}={v}' for k, v in args.items())
    return f'{out} = {note}' if note else out


def print_event(ev, name, table):
    bank = BANKS[ev['group'] // BANK]
    print(f"=== group {ev['group']} ({bank} #{ev['group'] % BANK}, {table}, \"{name}\")")
    print('  runs when: ' + ('; '.join(f"{c['name']} [{fmt_args(c['args'], c['note'])}]" for c in ev['header']) or 'always'))
    for s in ev['steps']:
        ctx = '; '.join(f"{c['name'][9:]} [{fmt_args(c['args'], c['note'])}]" for c in s['context'])
        conds = '; '.join(f"{c['name']} [{fmt_args(c['args'], c['note'])}]" for c in s['conditions'])
        print(f"  step {s['step']}: context {ctx or '-'} | when {conds or 'immediately'}")
        for a in s['actions']:
            line = f"      {a['name']}"
            if a['args']:
                line += f" [{fmt_args(a['args'], a['note'])}]"
            if a['text']:
                line += f"  \"{a['text'][:110]}\""
            print(line)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--vol', type=int, choices=(1, 2, 3, 4))
    ap.add_argument('--group', type=int)
    ap.add_argument('--main', action='store_true', help='main story events only')
    ap.add_argument('--json', action='store_true')
    args = ap.parse_args()
    dec = Decoder()
    groups = load_scripts()
    selected = []
    for grp, (table, name, words) in sorted(groups.items()):
        if args.group is not None and grp != args.group:
            continue
        if args.vol and grp // (2 * BANK) != args.vol - 1:
            continue
        if args.main and (grp // BANK) % 2:
            continue
        selected.append((grp, table, name, dec.decode(grp, words)))
    if args.json:
        json.dump([dict(ev, table=table, name=name) for _, table, name, ev in selected], sys.stdout, indent=1)
    else:
        for _, table, name, ev in selected:
            print_event(ev, name, table)


if __name__ == '__main__':
    main()
