"""Generate UTF-8 lookup tables for the regional disc encodings."""
import sys
from pathlib import Path

from gen_language_tables import EMOTES


def literal(text):
    return '"' + ''.join(f'\\x{byte:02x}' for byte in text.encode('utf-8')) + '"'


def row(codec, prefix):
    for byte in range(256):
        raw = prefix + bytes([byte])
        if codec == 'cp932' and raw == b'\x81\xad':
            yield literal('．')  # Japanese font's custom dot.
            continue
        text = raw.decode(codec, errors='replace')
        yield literal(text) if len(text) == 1 and text != '\ufffd' else '""'


with Path(sys.argv[1]).open('w', encoding='ascii', newline='\n') as output:
    for name, codec in [('Japanese', 'cp932'), ('Korean', 'cp949'), ('European', 'cp1252')]:
        print(f'static constexpr char s{name}[][256][4] = {{', file=output)
        prefixes = [b'']
        if codec != 'cp1252':
            prefixes.extend(bytes([lead]) for lead in range(0x81, 0x100))
        for prefix in prefixes:
            print('    {' + ','.join(row(codec, prefix)) + '},', file=output)
        print('};', file=output)
    print('static constexpr const char* sEmotes[] = {', file=output)
    for byte in range(256):
        print('    ' + literal(EMOTES.get(chr(byte), '')) + ',', file=output)
    print('};', file=output)
