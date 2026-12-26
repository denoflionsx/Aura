#!/usr/bin/env python3
"""Build disc indexes, export a mod template or verify extracted game text."""
import argparse
import csv
import json
import os
import re
import struct
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from IMOQ_Decomp.tools import build_languages as retail, discs

LANGUAGES = retail.LANGUAGES[1:]  # US English is already in game/.
NAMES = {'jp': 'japanese', 'kr': 'korean'}
# Aura retains the original voice-only menu. The Japanese discs had no selector.
VOICE = {
    ('menuElementData', 23): ('.', '4g2931D0', '4g292F20', '4g2930E8', '4g293330', '!音声言語', '4g315538'),
    ('dtMenuElementData', 11): ('.', '4m1BB3C8', '4m1BA468', '4m1BA460', '4m1BA448', '!音声言語', '4m25F080'),
    ('optionMenuHelp', 5): ('.', '4m22F270', '4m22A6A0', '4m229DE0', '4m22AE90', '!音声言語を選択します。', '4m27CD40'),
}
CONTROLS = {ord(char): f'«{char.encode("cp932").hex().upper()}»' for char in 'ΔΛΣΩΘ○△□×'}
SLOT_TOKENS = re.compile(retail.TOKENS.pattern + r'|\b0\b', re.S)

# The Japanese extended font stores a complete emoticon in each %5..%P glyph.
EMOTES = dict(zip('56789ABCDEFGHIJKLMNOP', (
    '(^^)', '(^^;)', '(T.T)', '<m(__)m>', "`s(-'-;)", "`s(・'・;)", '(-_-メ)', '//・・・',
    'm(_ _)m', 'ミ●彡', '(T^T)', 'σ(^◇^;)', '(*^-^*)', 'ヽ(^O^)ノ', '(^3^)', '^_^;',
    ')^o^(', '(^_^;)', '(;_;)/', '~~~', '(T T)',
), strict=True))


def declarations(path, names, chat=False):
    source = path.read_text(encoding='utf-8')
    for match in retail.DECLARATION.finditer(source):
        if match[1] not in names:
            continue
        literals, slots = [], []
        for token in SLOT_TOKENS.finditer(source, match.end()):
            if token[0] == ';':
                break
            if token[0].startswith('"'):
                slots.append(len(slots))
                literals.append(retail.literal(token[0]).rstrip(b'\0'))
            elif chat and token[0] == '0':
                slots.append(None)
        yield match[1], tuple(literals), [s for s in slots if s is not None]


def registry(path, unit):
    registry = ROOT / 'game/include/source' / (unit + '_registry.inc')
    source = registry.read_text(encoding='utf-8')
    names = set(re.findall(r'\{ "(\w+)", \(void\*\)&', source))
    lengths = dict(re.findall(r'pcTextLengths_(\w+)\[\] = \{ (.*?) \};', source))
    for name, literals, slots in declarations(ROOT / 'game' / path, names, unit == 'spcchat'):
        if not literals:
            continue
        if name in lengths:
            sizes = [int(n) for n in lengths[name].split(', ')]
            slots = [i for i, n in enumerate(sizes) if n > 0]
            # These records also initialize character arrays and non-text pointers.
            if name in ('enemyTbl', 'gimmickTbl', 'npcTbl'):
                slots = list(range(len(sizes)))
        elif unit != 'spcchat':
            continue
        yield name, literals, slots


def bindings(path, manifest):
    unit = manifest.stem
    tables = retail.declarations(manifest)
    native = {} if unit in ('namemsg', 'bbs', 'strdemo') else {
        name: (literals, slots) for name, literals, slots in registry(path, unit)
    }
    for name, literals, _ in declarations(path, tables):
        count, entries = tables.pop(name)
        if len(literals) != count:
            raise ValueError(f'{name}: expected {count} literals in {path}')
        if name in ('saveSysMsgMissing', 'saveSysMsgCreate'):
            continue  # Aura's shared-save prompts live in game.json.
        if unit in ('namemsg', 'bbs', 'strdemo') or name in ('serverLabel', 'languageMenu'):
            yield name, 'words', literals, entries, entries
            continue

        # Many tables gained their original names upstream. Match the whole English
        # initializer before falling back to names for the few port-specific changes.
        matches = [key for key, (base, slots) in native.items() if base == literals]
        key = name if name in matches or not matches else matches[0]
        if name == 'strMsg1420':
            key = 'out_strMsg_31D760'  # Aura appends the closing poem to this table.
        base, slots = native.pop(key)
        if name in ('enemyTbl', 'gimmickTbl', 'npcTbl'):
            if len(base) != len(literals) or len(slots) % len(entries):
                raise ValueError(f'{name}: invalid row count')
            slots = slots[::len(slots) // len(entries)]
            mapped = slots
        else:
            if len(slots) != len(base) or len(literals) > len(base):
                raise ValueError(f'{name}: registry no longer matches {path}')
            mapped = [slots[index] for index in entries]
        yield name, f'{unit}.{key}', base, entries, mapped
    if tables:
        raise ValueError(f'{path}: missing {list(tables)}')


def decode(text, language):
    if language == 'us':
        return text.decode('cp932').translate(CONTROLS)
    if language == 'jp':
        # The Japanese font uses an unassigned Shift-JIS code for the dot in .hack.
        decoded = text.replace(b'\x81\xad', '．'.encode('cp932')).decode('cp932')
        decoded = re.sub(r'%([5-9A-P])', lambda match: EMOTES[match[1]], decoded)
    elif language == 'kr':
        decoded = text.decode('cp949')
    else:
        text = re.sub(rb'\x83[\xa2\xa9\xa6\xb0\xb6]|\x81\x7e', lambda m: f'«{m[0].hex().upper()}»'.encode('cp1252'), text)
        decoded = text.decode('cp1252')
    if language != 'jp':
        decoded = decoded.replace(r'\0', '\0')
    return decoded.replace('\v', '\0').rstrip('\0')


def translate(name, base, raw, language):
    if language in retail.CODECS:
        if name in retail.FIXED_MENUS or name == 'dialogPgRace':
            if name == 'dialogPgRace' and language == 'kr':
                raw = raw[:18].replace(b' ', b'').ljust(18) + raw[18:]
            raw = retail.menu_cells(name, raw, base, language)
        elif name == 'tradeMenuStr':
            return base[:24].decode('ascii') + decode(raw[18:34], language)
        elif name == 'statusBeffStr':
            description, label = raw.rsplit(b'\0', 1)
            raw = description + b'\0\0' + label
        elif name == 'pcMsg25_26' and language == 'jp':
            raw = raw.replace(b'0', b'\0')
    elif name == 'dialogPgRace' and language == 'italian':
        raw = raw[:8].ljust(16) + raw[8:].ljust(16)
    value = decode(raw, language)
    if name.startswith('saveSysMsg'):
        value = value.replace('683', '701').replace('６８３', '７０１')
    return value


def menu_formats(language, tables):
    words = tables['words']
    items = tables.get('menumsg.getItemMenuStr', {})
    if 0 not in items:
        return
    parts = items[0].split('\0')
    if language not in retail.CODECS:
        words['Execute/1'] = '#Y' + parts[6] + '%s' + ('!' if language == 'spanish' else '')
        return

    # Japanese and Korean put the item or character name first.
    words['Execute/0'] = '#Y%s' + parts[6]
    words['Execute/1'] = parts[0]
    parts[9:] = [parts[0], parts[9], parts[5], parts[10]]
    items[0] = '\0'.join(parts)
    for key, index in [('GetItemMenu/0', 4), ('GetItemMenu/2', 0), ('GetItemMenu/3', 1)]:
        words[key] = '#G%s' + parts[index]
    for index, part in enumerate((11, 12, 5, 9, 10, 4)):
        words[f'ReplaceItemMenu/{index}'] = '#G%s' + parts[part]
    words['PartyInMenu/0'] = words['PartyInMenuT/0'] = '%s' + tables['menumsg.partyInMenuInfo'][0]
    words['PartyOutMenu/0'] = '%s' + tables['menumsg.partyOutMenuInfo'][0]
    words['SymbolMenu/0'] = '#Y%s' + tables['menumsg.getSkillMenuStr'][0]
    help_text = tables['menumsg.registMenuHelp']
    for index in (1, 2):
        before, after, last = help_text[index].split('\0')
        words[f'RegistMenu/{2 * index - 2}'] = before + '%i' + after
        words[f'RegistMenu/{2 * index - 1}'] = last
    first, second, last = help_text[3].split('\0')
    words['RegistMenu/4'] = first + '%i'
    words['RegistMenu/5'] = second + '%i'
    words['RegistMenu/6'] = last



def credits(images):
    with Path('config/language_credits.tsv').open(encoding='utf-8') as file:
        for row in csv.DictReader(file, delimiter='\t'):
            lang = row['language']
            if lang not in images:
                continue
            data = images[lang][row['bank']]
            base = int(row['base'], 16)
            start = int(row['offset'], 16)

            def string(pointer):
                begin = pointer - base
                return data[begin:data.index(0, begin)]

            def text(pointer, width):
                raw = string(pointer).replace(b'\x81@', b'  ').rstrip(b' ') or b' '
                while len(raw) > width:
                    gap = max(re.findall(b' +', raw), key=len, default=b'')
                    if not gap or len(gap) == 1 and not raw.startswith(b' '):
                        raise ValueError(f'{lang}: overlong credit at {pointer:#x}')
                    raw = raw.replace(gap, gap[1:], 1)
                return decode(raw, lang)

            if row['ending']:
                for key, offset in [('4', start), ('end', int(row['ending'], 16))]:
                    lines = []
                    for position in range(offset, len(data), 12):
                        x, _, pointer = struct.unpack_from('<ffI', data, position)
                        if not pointer:
                            break
                        lines.append([x, text(pointer, 50)])
                    yield lang, key, lines
            else:
                pages = []
                for position in range(start, len(data), 12):
                    pointer, count, background = struct.unpack_from('<III', data, position)
                    if not background:
                        break
                    lines = []
                    if pointer:
                        for index in range(count):
                            x, y, address = struct.unpack_from('<iiI', data, pointer - base + 12 * index)
                            lines.append([x, y, text(address, 41)])
                    pages.append([string(background).decode('ascii'), lines])
                yield lang, row['bank'][0], pages


def english_credits():
    pages = (ROOT / 'game/include/source/srdata_text.inc').read_text(encoding='utf-8')
    rows = {'0': []}
    for name, block in re.findall(r'ccSRData (\w+)\[\] = \{(.*?)\n\};', pages, re.S):
        rows[name] = [[int(x), int(y), decode(retail.literal(text), 'us')]
                      for x, y, text in re.findall(r'\{ (-?\d+), (-?\d+), (".*") \}', block)]
    result = {}
    for volume, block in enumerate(re.findall(r'ccSRDataGrp \w+\[\d+\] = \{(.*?)\n\};', pages, re.S), 1):
        result[str(volume)] = [[background, rows[name]] for name, background in re.findall(r'\{ (\w+), .+?, "(\w+)" \}', block)]
    scroll = (ROOT / 'game/src/source/srdata4.cpp').read_text(encoding='utf-8')
    for key, block in zip(('4', 'end'), re.findall(r'StfRoll4Text \w+\[\d+\] = \{(.*?)\n\};', scroll, re.S), strict=True):
        result[key] = [[float(x), decode(retail.literal(text), 'us')] for x, text in re.findall(r'\{ ([\d.]+)f, [\d.]+f, (".*") \}', block)]
    return result


def reference(name, base, lang, ref):
    if ref.startswith('!') or ref == '-':
        # Port-specific translations without a disc offset.
        return '!' + translate(name, base, retail.extract({}, lang, ref), lang)
    if lang in retail.CODECS and name in retail.FIXED_MENUS | {'dialogPgRace', 'tradeMenuStr'}:
        return [ref, name, base.decode('ascii')]
    return ref


def catalogs(images=None, *, offsets=False):
    languages = LANGUAGES if offsets else images or ['us']
    result = {lang: {'words': {}} for lang in languages}
    for source, manifest in retail.sources().items():
        if not manifest:
            continue
        for name, key, literals, entries, slots in bindings(source, manifest):
            for (index, refs), slot in zip(entries.items(), slots, strict=True):
                if (name, index) in VOICE:
                    refs = dict(zip(LANGUAGES, VOICE[name, index], strict=True))
                for lang in result:
                    if lang != 'us' and refs[lang] == '.':
                        continue
                    words = result[lang]['words']
                    base = literals[index]
                    if offsets:
                        value = reference(name, base, lang, refs[lang])
                    else:
                        value = translate(name, base, retail.extract(images, lang, refs[lang]), lang) if images else decode(base, 'us')
                    if key != 'words':
                        result[lang].setdefault(key, {})[slot] = value
                    elif name.startswith('STR_'):
                        words[name] = value
                    elif name == 'NameInfoBlock':
                        words[f'{name}/{index}'] = value
                    elif name == 'nameActions':
                        words[('Default       ', 'One Back       ', 'Enter')[index]] = value
                    elif name == 'serverLabel':
                        words['server'] = value
                    elif name.endswith('Label') or name.startswith('str0710mes'):
                        words[base.decode('ascii')] = value

    with (ROOT / 'tools/language_words.tsv').open(encoding='utf-8') as stream:
        for row in csv.DictReader(stream, delimiter='\t'):
            for lang in result:
                if lang == 'us':
                    if '/' not in row['word'] and not row['word'].startswith('STR_'):
                        result[lang]['words'][row['word']] = row['word']
                elif row[lang] != '.':
                    result[lang]['words'][row['word']] = row[lang] if offsets else decode(retail.extract(images, lang, row[lang]), lang)
    for tables in result.values():
        # Two Outbreak scenes also have their own copies in the port.
        if 'strmsg.strMsg1040' in tables:
            tables['strmsg.strMsg_31D010'] = tables['strmsg.strMsg1040']
        for slot, text in tables.get('strmsg.strMsg_211240', {}).items():
            tables.setdefault('strmsg.out_strMsg_31D760', {})[8 + slot] = text
    if offsets:
        with Path('config/language_credits.tsv').open(encoding='utf-8') as file:
            for row in csv.DictReader(file, delimiter='\t'):
                result[row['language']].setdefault('credits', {})[row['bank']] = [
                    int(row[key] or '0', 16) for key in ('offset', 'base', 'ending')]
        for row in discs.DISCS:
            if row['language'] in result:
                result[row['language']].setdefault('files', {})[row['volume'] + row['bank']] = [row['path'], row['sha1']]
        return result
    if not images:
        result['us']['credits'] = english_credits()
        return result
    for lang in result:
        menu_formats(lang, result[lang])
    for lang, key, rows in credits(images):
        result[lang].setdefault('credits', {})[key] = rows
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', nargs='?', type=Path, help='folder with complete regional disc sets')
    parser.add_argument('--index', type=Path, help='write build-time extraction indexes')
    parser.add_argument('--template', type=Path, help='write a US retail.json template from game/ without ISOs')
    parser.add_argument('--check', type=Path, help='compare extracted catalogs in a base.zip or artwork.zip with the discs')
    args = parser.parse_args()
    if sum(map(bool, (args.template, args.index, args.directory))) != 1 or bool(args.directory) != bool(args.check):
        parser.error('Specify --index DIR, --template FILE or the ISO directory and --check ZIP')
    template = args.template and args.template.resolve()
    index = args.index and args.index.resolve()
    archive = args.check and args.check.resolve()
    directory = args.directory and args.directory.resolve()
    os.chdir(ROOT / 'IMOQ_Decomp')
    if directory:
        with zipfile.ZipFile(archive) as source:
            paths = {path.lower(): path for path in source.namelist() if path.lower().endswith('/retail.json')}
            regions = {region for region, name in NAMES.items() if f'lang/{name}/retail.json' in paths}
            if any(f'lang/{lang}/retail.json' in paths for lang in LANGUAGES[:5]):
                regions.add('pal')
            if not regions:
                raise SystemExit('No regional catalogs in archive')
            sets = discs.discover(directory, regions)
            images, _ = retail.read_images({region: [directory / name for name in names] for region, names in sets.items()})
            for lang, data in catalogs(images).items():
                key = f'lang/{NAMES.get(lang, lang)}/retail.json'
                if key not in paths or json.loads(source.read(paths[key])) != json.loads(json.dumps(data)):
                    raise SystemExit(f'{key} missing or differs from the discs')
                print(paths[key], len(data), 'tables')
        return
    for lang, data in catalogs(offsets=bool(index)).items():
        path = template or index / lang / 'index.json'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(data, ensure_ascii=False, indent=2 if template else None) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
