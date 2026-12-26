"""Index localized CCS chunks from the four regional sets. No image data is embedded."""
import csv
import gzip
import hashlib
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'IMOQ_Decomp'))
from tools import discs, language_art
from tools.build_iso import parse_iso9660_files

# Whole streams shared with the US release are absent from the translation catalog.
SHARED = {
    'jp': {'xdhhack': 9245, 'over': 320},
    'kr': {'xdhhack': 11462, 'over': 318, 'x11': 28300, 'x21': 28379, 'x31': 28567},
}


def object_names(data):
    files, count = struct.unpack_from('<II', data, 68)
    start = 76 + 32 * files
    return [data[pos:pos + 30].split(b'\0')[0] for pos in range(start, start + 32 * count, 32)]


def native_chunks(chunks, data, reference, entries):
    # The Japanese catalog omits US-identical objects, even when their slots moved.
    present = {int(chunk.split(':')[0].split('=')[0]) for chunk in chunks}
    if len(entries) == len(present):
        return
    names, slots = object_names(reference), object_names(data)
    for entry in entries:
        key, *parts = entry.split(':')
        index = int(key)
        if index in present:
            continue
        slot = slots.index(names[abs(index)])
        header = 12 if len(parts) > 2 else 28 if index < 0 else 36
        start = int(parts[0], 16) - header
        signature = reference[start:start + 8] + struct.pack('<I', slot)
        assert data.count(signature) == 1
        delta = data.index(signature) - start
        for part in range(0, len(parts), 2):
            offset, size = int(parts[part], 16), int(parts[part + 1], 16)
            assert data[offset + delta:offset + delta + size] == reference[offset:offset + size]
            parts[part] = f'{offset + delta:X}'
        chunks.append(':'.join([key, *parts]))


def generate(folder):
    sets = discs.discover(folder, discs.REGIONS)
    files = {key: [parse_iso9660_files(folder / path) for path in paths] for key, paths in sets.items()}
    pieces, streams = [], []
    fingerprints = {}
    original = None
    shared = []
    with (ROOT / 'IMOQ_Decomp/config/language_art.tsv').open(encoding='utf-8') as source:
        for row in csv.DictReader(source, delimiter='\t'):
            name = row['stream']
            language = row['language']
            region = language if language in files else 'pal'
            data = language_art.read_stream(row, files[region])
            first = len(pieces)
            spans = []
            chunks = row['chunks'].split(',')
            if language == 'us':
                original = name, data, chunks
            elif language == 'jp':
                assert original and original[0] == name
                native_chunks(chunks, data, original[1], original[2])
            for chunk in chunks:
                key, *parts = chunk.split(':')
                full = key == 'full'
                key, _, native = key.partition('=')
                index = 0 if full else int(key)
                slot = int(native) if native else abs(index)
                if full:
                    parts = ['0', f'{len(data):x}']
                if parts == ['clear']:
                    parts = ['0', '0']
                offsets = [(int(a, 16), int(b, 16)) for a, b in zip(parts[::2], parts[1::2], strict=True)]
                spans.extend(offsets)
                raw = b''.join(data[start:start + size] for start, size in offsets)
                assert len(raw) == sum(size for _, size in offsets)
                digest = hashlib.sha256(raw).hexdigest()
                assert fingerprints.setdefault(digest[:16], digest) == digest
                offset = offsets[0][0]
                if index and language == region:
                    # Translation keys follow the US layout. Other discs reorder the objects.
                    header, expected = (12, 0x800) if len(offsets) > 1 else (28, 0x400) if index < 0 else (36, 0x300)
                    kind, _, slot = struct.unpack_from('<III', data, offset - header)
                    assert kind & 0xffff == expected and slot
                vertex = uv = 0
                scale = 0.0
                if len(offsets) > 1:
                    assert [size for _, size in offsets] == [4, 24, 16]
                    vertex, uv = offsets[1][0], offsets[2][0]
                    scale = struct.unpack_from('<f', raw)[0]
                pieces.append(f'    {{ {index}, {slot}, "{digest[:16]}", {offset}, {len(raw)}, {vertex}, {uv}, {scale} }},')
            path, _, start = row['start'].rpartition('@')
            volume, _, path = path.rpartition('#')
            assert int(start, 16) % 2048 == 0
            language = {'us': 'english', 'jp': 'japanese', 'kr': 'korean'}.get(language, language)
            streams.append(f'    {{ "{name}", "{language}", "{path or "DATA/DATA.BIN"}", {volume or 4}, '
                           f'{int(start, 16) // 2048}, {row["packed"]}, {row["height"]}, {first}, {len(pieces) - first} }},')
            if language == 'english':
                for region, sectors in SHARED.items():
                    if name not in sectors:
                        continue
                    sector = sectors[name]
                    target = 'japanese' if region == 'jp' else 'korean'
                    native = gzip.decompress(files[region][-1]['DATA/DATA.BIN'].read(sector * 2048, int(row['packed'])))
                    assert all(native[a:a + b] == data[a:a + b] for a, b in spans)
                    shared.append(f'    {{ "{name}", "{target}", "DATA/DATA.BIN", 4, {sector}, {row["packed"]}, 0, {first}, {len(chunks)} }},')
    return '\n'.join(['// Generated by tools/gen_language_art.py', 'constexpr Piece kPieces[] = {', *pieces,
                      '};', 'constexpr Source kSources[] = {', *streams, *shared, '};', ''])


if __name__ == '__main__':
    (ROOT / 'port/assets/language_art.inc').write_text(generate(Path(sys.argv[1])), encoding='utf-8', newline='\n')
