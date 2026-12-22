"""Embed the font and compressed retail text without relying on the working directory."""
from pathlib import Path
import sys
import zlib


def embed(out, declaration, data):
    out.write(f'{declaration}[] =\n')
    for pos in range(0, len(data), 512):
        out.write('"' + ''.join(f'\\x{byte:02x}' for byte in data[pos:pos + 512]) + '"\n')
    out.write(';\n')


output, *sources = map(Path, sys.argv[1:])
with output.open('w', encoding='ascii', newline='\n') as out:
    if sources and sources[0].suffix == '.otf':
        out.write('#include <cstddef>\n')
        embed(out, 'extern const unsigned char imoq_unifont', sources[0].read_bytes())
        out.write('extern const std::size_t imoq_unifont_size = sizeof(imoq_unifont) - 1;\n')
    else:
        out.write('#include <miniz.h>\n#include <stdexcept>\n#include <string>\n#include <string_view>\nnamespace assets {\n')
        out.write('std::string language_text(std::string_view id, std::string_view table) {\n')
        for source in sources:
            text = source.read_bytes()
            out.write(f'if (id == "{source.parent.name}" && table == "{source.stem}") {{\n')
            out.write(f'std::string text({len(text)}, 0);\n')
            embed(out, 'static const unsigned char compressed', zlib.compress(text, 9))
            out.write('mz_ulong size = text.size();\n')
            out.write('if (mz_uncompress(reinterpret_cast<unsigned char*>(text.data()), &size, '
                      'compressed, sizeof(compressed)-1) != MZ_OK '
                      '|| size != text.size()) throw std::runtime_error("Invalid embedded language");\nreturn text;\n}\n')
        out.write('return {};\n}\n}\n')
