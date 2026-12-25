#include "string.h"
#include "source/ccSaveData.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysblt.h"
#include "system/sysmem.h"
#include "system/system.h"
#include "system/oakdebug.h"
#include "imoq/text.h"
#include "pc_exec_assets.h"
#include "pc_language.h"
#include "pc_vk_render.h"
#include <algorithm>

ccLayer* fontLayer;
ccFont* font;
ccFont* fontDef;
ccFont* fontSys;
ccSprite* fontTex;
static char fontTempStr[128];

inline void FlipDown(int* f)
{
    if (--*f < 0) {
        *f = 0;
    }
}

inline void FlipUp(int* f)
{
    if (++*f > 126) {
        *f = 126;
    }
}

static void bits2str(int bit, int clm, ulong num, char* str);
static void dec2str(int clm, ulong num, char* str, int f);
static void sdec2str(int clm, slong num, char* str, int f);

static const short maskTbl[5] = { 0, 1, 3, 7, 15 };
static const char hexTbl[17] = "0123456789ABCDEF";

void fontInit()
{
    fontTex = 0;
    fontSys = new ccFont;
    fontSys->SetPrim(0x200, 0);
    fontDef = new ccFont;
    fontDef->SetPrim(0x400, 0);
    fontSys->SetType(0);
    fontDef->SetType(0);
    font = fontDef;

    fontLayer = new ccLayer(0xF0, 0);

    scFadeSys = new ccScFade;
    scFadeDef = new ccScFade;

    vLineSysInit(64);
}

void fontSetup()
{
    fontTex = new ccSprite;
    fontTex->SetPrim(0, 0);
    fontTex->SetTex("xasc00", "TEX_xasc00", 1);

    fontSys->CopyTex(fontTex);
    fontDef->CopyTex(fontTex);
}

void fontSend(ccLayer* sl)
{
    if (fontTex) {
        fontSys->layer = sl;
        fontSys->SendPacket();
        fontDef->SetDrawLayer(fontLayer);
        fontDef->SendPacket();

        scFadeSys->layer = sl;
        scFadeSys->SendPacket();
        scFadeDef->SetDrawLayer(fontLayer);
        scFadeDef->SendPacket();

        vLineSend();
    }
}

void fontOnFlip()
{
    FlipDown(&fontDef->flipFlag);
    FlipDown(&scFadeDef->flipFlag);
}

void fontOffFlip()
{
    FlipUp(&fontDef->flipFlag);
    FlipUp(&scFadeDef->flipFlag);
}

void ccFont::SetType(int t)
{
    static const PcFontRun sheet {};
    Text = &sheet;
    switch (t) {
    case 1:
        SetSize(12, 16);
        SetTexPos(0, 0, 16);
        break;
    case 0:
        SetSize(8, 12);
        SetTexPos(128, 168, 16);
        break;
    case 2:
        SetSize(10, 12);
        SetTexPos(128, 96, 12);
        break;
    case 3:
        SetSize(14, 16);
        SetTexPos(192, 0, 4);
        break;
    }
}

void ccFont::MakeNum(int t, int clm, ulong num)
{
    if (clm > 127) {
        clm = 127;
    }
    if (t) {
        bits2str(t, clm, num, fontTempStr);
    }
    else {
        dec2str(clm, num, fontTempStr, 0);
    }

    MakePacketStr(fontTempStr, 0);
}

void ccFont::MakeSignedNum(int clm, slong num)
{
    if (clm > 126) {
        clm = 126;
    }
    sdec2str(clm, num, fontTempStr, 0);
    MakePacketStr(fontTempStr, 0);
}

static void bits2str(int bit, int clm, ulong num, char* str)
{
    ulong mask;
    int i;

    mask = maskTbl[bit];

    str[clm] = 0;

    for (i = clm - 1; i >= 0; i--) {
        str[i] = hexTbl[num & mask];
        num >>= bit;
    }
}

static void dec2str(int clm, ulong num, char* str, int f)
{
    int i;

    str[clm] = 0;

    for (i = clm - 1; i >= 0; i--) {
        str[i] = (char)(num % 10) + '0';
        num /= 10;
    }

    if (num == 0 && f == 0) {
        for (i = 0; i < clm - 1; i++) {
            if (str[i] != '0') {
                break;
            }
            str[i] = ' ';
        }
    }
}

static void sdec2str(int clm, slong num, char* str, int f)
{
    int i;
    char s;

    if (num < 0 || f < 0) {
        s = '-';
        num = -num;
    }
    else {
        s = ' ';
    }

    str[0] = '0';
    str[clm + 1] = 0;

    for (i = clm; i > 0; i--) {
        str[i] = (char)(num % 10) + '0';
        num /= 10;
    }

    if (num == 0) {
        for (i = 0; i < clm; i++) {
            if (str[i] != '0') {
                break;
            }
            str[i] = ' ';
        }
        str[i - 1] = s;
    }
    else {
        str[0] = s;
    }
}

void ccKanji::Init(int l, int m)
{
    int stw;
    int sth;
    SetPrim(m, 0);
    kt = 0;

    CopyTex(fontTex);

    if (l > 3) {
        l = 3;
    }
    tex0.TW = 7;
    tex0.TH = l + 4;
    tex0.TBW = tex0.TBW >> 1;
    stw = 1 << tex0.TW;
    sth = 1 << tex0.TH;

    bltGrp = new ccBltGrp;
    biT = new ccBltData(0, tex0.PSM, stw, sth);

    bltGrp->AddBltInfo(biT);

    bltGrp->SetBuffAdrs(tex0.TBP0);

    texAdrsIndex = 0;
    // Glyph positions retire with the corresponding page, including deferred draws.
    const unsigned int bytes = biT->dataSize * 16;
    const bool atlas = PC_VkFont();
    for (auto& page : texAdrs) {
        page = static_cast<u_long128*>(ccMalloc(bytes + (atlas ? sizeof(PcFontRun) : 0)));
    }
    if (atlas) {
        auto* run = reinterpret_cast<PcFontRun*>(texAdrs[0] + biT->dataSize);
        run->Height = 16;
        run->Count = 0;
        Text = run;
    }
    biT->SetDataAdrs(texAdrs[texAdrsIndex]);

    ctrl |= 0x10;
}

ccKanji::~ccKanji()
{
    ccRetireTexture(texAdrs[1]);
    ccRetireTexture(texAdrs[0]);
    delete bltGrp;
}

static unsigned short ccGetExtendedCode(unsigned short code)
{
    switch (code) {
    case 0x83A2:
        code = 0x2530;
        break;
    case 0x83A9:
        code = 0x2531;
        break;
    case 0x83B0:
        code = 0x2532;
        break;
    case 0x83B6:
        code = 0x2533;
        break;
    case 0x83A6:
        code = 0x2534;
        break;
    case 0x819B:
        code = 0x2535;
        break;
    case 0x81A2:
        code = 0x2536;
        break;
    case 0x81A0:
        code = 0x2537;
        break;
    case 0x817E:
        code = 0x2538;
        break;
    case 0x8165:
        code = 0x2544;
        break;
    }
    return code;
}

static short englishFontOfsL[128] = {
    3, 6, 2, 1, 1, 1, 0, 5, 4, 4, 0, 0, 5, 0, 5, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 6, 6, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 7, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 5, 0, 4, 4, 0, 0, 1, 0, 1, 1, 0, 2, 1, 1, 7, 1, 1, 6, 1, 1, 0, 0, 1, 2, 1, 2, 1,
    0, 0, 1, 2, 3, 5, 7, 5, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static short englishFontOfsS[128] = {
    1, 3, 3, 0, 1, 0, 0, 3, 3, 3, 0, 1, 3, 0, 3, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0,
    0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 3, 0, 3, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 5, 0, 0, 4, 0, 0, 0, 0, 0, 1, 0, 0, 0,
    0, 0, 0, 1, 2, 1, 5, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

#include "pc_text.h"
// A mod's FONT/spacing.json can replace the ASCII widths.
static const PcTextTable pcFontTables[] = {
    { "englishFontOfsS", (void*)englishFontOfsS, sizeof(englishFontOfsS) },
    { "englishFontOfsL", (void*)englishFontOfsL, sizeof(englishFontOfsL) },
};
static PcTextRegistrar pcFontRegistrar("font", pcFontTables, 2);

void PC_KanjiExtracted(ccKanji* k, const char* str); // port/game/ui_state.cpp: the field menu's list text (menu.options)

namespace {

struct TextReader {
    const char* text;
    const char* resume = nullptr;
    const char* start = nullptr;
    unsigned int index = 0;
    unsigned int codepoint = 0;
    char color = 0;

    bool Next()
    {
        color = 0;
        codepoint = 0;
        for (;;) {
            if (!text || !*text) {
                if (!resume) {
                    return false;
                }
                text = resume;
                resume = nullptr;
                continue;
            }
            start = text;
            unsigned int code = static_cast<unsigned char>(*text++);
            unsigned int next = static_cast<unsigned char>(*text);
            if (code == '#' && next) {
                if (!resume && saveData && (next == '0' || next == '1')) {
                    resume = text + 1;
                    text = next == '0' ? PlName() : PlRealName();
                    continue;
                }
                if (next == 'L') {
                    text++;
                    continue;
                }
                if (strchr("WRGBYwrgby", next)) {
                    color = *text++ & ~0x20;
                    return true;
                }
            }
            if ((code == 0x81 || code == 0x83) && next) {
                auto icon = ccGetExtendedCode((code << 8) | next);
                if ((icon >> 8) == '%') {
                    code = '%';
                    next = icon & 255;
                }
            }
            if (code == '%' && ((next >= '0' && next <= '9') || (next >= 'A' && next <= 'E'))) {
                index = next + (next <= '9' ? 0x2F : 0x28);
                text++;
            }
            else if (!resume && code == '%' && next >= 'F' && next <= 'I') {
                static constexpr const char* buttons[] = { "L1", "L2", "R1", "R2" };
                resume = text + 1;
                if (!strncmp(resume, "   ", 3)) {
                    resume += 3; // PAL pads the button graphic.
                    if (*resume == ' ' && (resume[1] == '-' || resume[1] == '#')) {
                        ++resume;
                    }
                }
                text = buttons[next - 'F'];
                continue;
            }
            else if (code == '%' && next == 'J' && text[1] == 'I') {
                text++; // PAL inserts %J before some capital Is.
                continue;
            }
            else if (code == '%' && (next == '%' || next == '#')) {
                index = next - 0x20;
                text++;
            }
            else if (int bytes = PC_Utf8Length(start)) {
                codepoint = PC_Codepoint(start, bytes);
                text = start + bytes;
            }
            else if (code >= 0xA1 && code <= 0xDF) {
                codepoint = 0xFF61 + code - 0xA1; // Shift-JIS halfwidth kana.
            }
            else if (code >= 0x80 && (codepoint = PC_LegacyPair(start))) {
                text++;
            }
            else {
                index = code >= 0x20 && code < 0x7F ? code - 0x20 : '_' - 0x20;
            }
            return true;
        }
    }

    int Cells() const
    {
        return color ? 0 : PC_GlyphCells(codepoint);
    }

    int Trim(int type) const
    {
        if (codepoint) {
            return (type < 2 ? 1 : 2) * Cells();
        }
        const int trim = (type < 2 ? englishFontOfsS : englishFontOfsL)[index];
        return std::clamp(trim, 0, type < 2 ? 7 : 11);
    }

    int Advance(int type) const
    {
        if (color) {
            return 0;
        }
        return (type < 2 ? 8 : 12) * Cells() - ((type & 1) ? 0 : Trim(type));
    }
};

void DrawGlyph(unsigned char* texture, const TextReader& reader, int type, int left, int top, int start, int width)
{
    const bool large = type >= 2;
    const int height = large ? 20 : 16;
    const int stride = large ? 96 : 64;
    const PcFontGlyph* glyph = reader.codepoint ? &PC_FontGlyph(reader.codepoint, large) : nullptr;
    const auto& assets = PC_Executable_Assets();
    const unsigned char* sheet = large ? assets.Font12x20 : assets.Font8x16;
    const unsigned char* cell = sheet + (reader.index >> 4) * stride * height + (reader.index & 15) * (stride / 16);
    for (int row = 0; row < height; row++) {
        unsigned char* destination = texture + 64 * (top - 1 - row);
        for (int column = 0; column < width; column++) {
            int pixel = start + column;
            int x = left + column;
            int shade = glyph ? glyph->pixels[row][pixel] >> 4 : (cell[row * stride + pixel / 2] >> (4 * (pixel % 2))) & 15;
            destination[x / 2] |= shade << (4 * (x % 2));
        }
    }
}

} // namespace

void ccKanji::Extract(const char* str)
{
    PC_KanjiExtracted(this, str);
    texAdrsIndex ^= 1;
    biT->SetDataAdrs(texAdrs[texAdrsIndex]);
    auto* texture = reinterpret_cast<unsigned char*>(texAdrs[texAdrsIndex]);
    const int height = kt < 2 ? 16 : 20;
    const int cells = kt < 2 ? 16 : 10;
    const int rows = (1 << tex0.TH) / height;
    const int bottom = (1 << tex0.TH) % height;
    memset(texture, 0, 64 << tex0.TH);
    PcFontRun* run = nullptr;
    if (Text) {
        run = reinterpret_cast<PcFontRun*>(texAdrs[texAdrsIndex] + biT->dataSize);
        Text = run;
        run->Height = height;
        run->Count = 0;
    }

    TextReader reader{str};
    int left = 0;
    clm = 0;
    while (reader.Next()) {
        if (reader.color) {
            continue;
        }
        int count = reader.Cells();
        if (clm + count > cells * rows) {
            break;
        }
        int advance = reader.Advance(kt) / count;
        int trim = (kt & 1) ? reader.Trim(kt) : 0;
        int indent = reader.codepoint ? trim / 2 : (trim / 4) * 2;
        const int index = run && reader.codepoint ? PC_VkGlyph(reader.codepoint) : static_cast<int>(reader.index);
        if (run && index < 0) {
            run->Count = 0;
            run = nullptr;
        }
        for (int part = 0; part < count; part++) {
            int top = bottom + (rows - clm / cells) * height;
            int start = part * advance - indent;
            int skip = start < 0 ? -start : 0;
            int width = advance - skip - (reader.codepoint && part + 1 == count ? trim - indent : 0);
            DrawGlyph(texture, reader, kt, left + skip, top, start + skip, width);
            if (run) {
                auto& cell = run->Cells[run->Count++];
                cell.Index = index;
                cell.Left = left + skip;
                cell.Top = top;
                cell.Start = start + skip;
                cell.Width = width;
            }
            clm++;
            left = clm % cells ? left + advance : 0;
        }
    }
    PC_VkInvalidateTex(biT);
}

void ccKanji::Disp(const char* str, int c, float scale, float)
{
    if (!c || !str) {
        return;
    }
    Extract(str);
    if (c < 0 || c > clm) {
        c = clm;
    }
    const int height = kt < 2 ? 16 : 20;
    const int cells = kt < 2 ? 16 : 10;
    const ulong original[] = { color[0][0], color[0][1] };
    int column = 0;
    int left = 0;
    int width = 0;
    auto flush = [&]() {
        if (!width) {
            return;
        }
        SetDrawSize(width * scale, height);
        SetTexelSize(width, height);
        SetTexPos(left, height * ((column - 1) / cells), 1);
        MakePacket(0, 1);
        left = column % cells ? left + width : 0;
        width = 0;
    };

    TextReader reader{str};
    while (column < c && reader.Next()) {
        if (reader.color) {
            flush();
            int alpha = (color[0][1] >> 32) & 0xFF;
            switch (reader.color) {
            case 'W':
                color[0][0] = original[0];
                color[0][1] = original[1];
                break;
            case 'R':
                SetColor(18);
                break;
            case 'G':
                SetColor(20);
                break;
            case 'B':
                SetColor(17);
                break;
            case 'Y':
                SetColor(6);
                break;
            }
            SetAlpha(alpha);
            continue;
        }
        int count = reader.Cells();
        if (column + count > c) {
            break;
        }
        for (int part = 0; part < count; part++) {
            width += reader.Advance(kt) / count;
            if (++column % cells == 0) {
                flush();
            }
        }
    }
    flush();
    color[0][0] = original[0];
    color[0][1] = original[1];
    SendPacket();
}

void ccKanji::SetClm(int c, int u, int v, int wi)
{
    int su;
    int sv;

    if (c < 0) {
        c = clm;
    }

    if (kt == 0 || kt == 1) {
        su = 8;
        sv = 16;
    }
    else {
        su = 12;
        sv = 20;
    }

    SetSize(c * su, sv);
    SetTexPos(u * su, v * sv, wi);
}

ccKanji* ccInitKanji(int m, int t)
{
    int ln;
    ccKanji* k;
    if (t == 0) {
        ln = 2;
    }
    else {
        ln = 3;
    }
    k = new ccKanji(ln, m);
    k->kt = t;
    return k;
}

void ccKanjiStrcat(char* destination, unsigned int capacity, const char* source, int cells)
{
    char* end = destination + strnlen(destination, capacity - 1);
    char* limit = destination + capacity - 1;
    TextReader reader{source};
    while (cells > 0 && reader.Next()) {
        if (reader.Cells() > cells) {
            break;
        }
        int bytes = reader.text - reader.start;
        if (bytes > limit - end) {
            break;
        }
        memcpy(end, reader.start, bytes);
        end += bytes;
        cells -= reader.Cells();
    }
    if (cells > limit - end) {
        imoq::ReportTruncation(capacity, source);
        cells = limit - end;
    }
    while (cells-- > 0) {
        *end++ = ' ';
    }
    *end = 0;
}

int ccKanjiStrlen(const char* text)
{
    TextReader reader{text};
    int cells = 0;
    while (reader.Next()) {
        cells += reader.Cells();
    }
    return cells;
}

int ccKanjiStrWidth(const char* text, int type)
{
    TextReader reader{text};
    int width = 0;
    while (reader.Next()) {
        width += reader.Advance(type);
    }
    return width;
}

const char* ccKanjiStrSeparate(const char* text, int line)
{
    while (line-- > 0) {
        text += strlen(text) + 1;
    }
    return text;
}

const char* ccKanjiSkipCells(const char* text, int cells)
{
    TextReader reader{text};
    while (cells > 0 && reader.Next()) {
        cells -= reader.Cells();
    }
    return reader.resume ? reader.resume : reader.text;
}

void PC_KanjiText(char* output, int capacity, const char* text, int cells)
{
    if (capacity <= 0) {
        return;
    }
    constexpr char32_t symbols[] = U"ΔΛΣΩΘ○△□×★\0⊘\0‘®";
    TextReader reader{text};
    int used = 0;
    while (reader.Next()) {
        if (reader.color) {
            continue;
        }
        if (cells >= 0 && (cells -= reader.Cells()) < 0) {
            break;
        }
        unsigned codepoint = reader.codepoint;
        if (!codepoint) {
            if (reader.index < 95) {
                codepoint = reader.index + 0x20;
            }
            else {
                codepoint = symbols[reader.index - 95];
                if (!codepoint) {
                    continue; // Second half of a two-cell icon.
                }
            }
        }
        int bytes = codepoint < 0x80 ? 1 : codepoint < 0x800 ? 2 : codepoint < 0x10000 ? 3 : 4;
        if (used + bytes >= capacity) {
            break;
        }
        for (int index = bytes - 1; index > 0; index--) {
            output[used + index] = static_cast<char>(0x80 | (codepoint & 0x3F));
            codepoint >>= 6;
        }
        constexpr unsigned prefixes[] = { 0, 0, 0xC0, 0xE0, 0xF0 };
        output[used] = static_cast<char>(prefixes[bytes] | codepoint);
        used += bytes;
    }
    output[used] = 0;
}

char* dec2sjis(int num, char* sj, int clm, int ctrl)
{
    char* ret = sj;
    char n[16];
    if (clm > 0) {
        for (int i = 15; i >= 0; i--) {
            n[i] = 0;
            if (num) {
                n[i] = num % 10;
                num /= 10;
            }
        }

        clm = 16 - clm;

        for (int i = clm; i < 16; i++) {
            if (n[i] != 0 || ctrl == 2) {
                *sj++ = (char)n[i] + '0';
                ctrl = 2;
            }
            else if ((ctrl == 0 && i == 15) || (n[i] == 0 && i == 15)) {
                *sj++ = '0';
            }
            else if (ctrl == 1) {
                *sj++ = ' ';
            }
        }
    }
    *sj = 0;
    return ret;
}

int sjis2dec(char* sj)
{
    int num;

    if (sj[0] < '0' || sj[0] > '9') {
        return -1;
    }

    if (sj[1] < '0' || sj[1] > '9') {
        return -1;
    }

    num = (sj[0] - '0') * 10;
    num += sj[1] - '0';
    return num;
}
