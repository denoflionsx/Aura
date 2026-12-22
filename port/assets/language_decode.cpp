#include "assets/language_text.h"

#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace assets {

#include "language_codecs.inc"

std::string Decode_Language_Text(const std::string& raw, const std::string& language)
{
    const bool japanese = language == "jp";
    const bool european = !japanese && language != "kr";
    const auto* codec = japanese ? sJapanese : european ? sEuropean : sKorean;
    std::string text;
    text.reserve(raw.size());
    for (size_t index = 0; index < raw.size(); ++index) {
        const unsigned char byte = raw[index];
        const unsigned char next = raw[index + 1];
        if (japanese && byte == '%' && *sEmotes[next]) {
            text += sEmotes[next];
            ++index;
        }
        else if (!japanese && byte == '\\' && next == '0') {
            text += '\0';
            ++index;
        }
        else if (byte < 0x80) {
            text += byte == '\v' ? '\0' : byte;
        }
        else if (european && ((byte == 0x81 && next == 0x7E) || (byte == 0x83 && std::string_view("\xA2\xA9\xA6\xB0\xB6").find(next) != std::string_view::npos))) {
            char control[9];
            std::snprintf(control, sizeof control, "«%02X%02X»", byte, next);
            text += control;
            ++index;
        }
        else {
            const char* glyph = codec[0][byte];
            if (!*glyph && !european && byte > 0x80) {
                glyph = codec[byte - 0x80][next];
                ++index;
            }
            if (!*glyph) {
                throw std::runtime_error("Invalid character in " + language + " text");
            }
            text += glyph;
        }
    }
    while (!text.empty() && !text.back()) {
        text.pop_back();
    }
    return text;
}

} // namespace assets
