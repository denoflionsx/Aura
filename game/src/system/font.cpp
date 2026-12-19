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

namespace {

struct KanjiExtractScratch {
    /* 0x00 */ ulong code;
    /* 0x08 */ ulong hi;
    /* 0x10 */ ulong lo;
    /* 0x18 */ unsigned char* im;
    /* 0x1C */ unsigned char* tx;
    /* 0x20 */ int tw;
    /* 0x24 */ int th;
    /* 0x28 */ int clm;
    /* 0x2C */ int c;
    /* 0x30 */ int line;
    /* 0x34 */ int l;
    /* 0x38 */ unsigned char col;
    /* 0x39 */ unsigned char s0;
    /* 0x3A */ unsigned char s1;
    /* 0x3B */ unsigned char s2;
    /* 0x3C */ int afi;
    /* 0x40 */ int afo;
    /* 0x44 */ int aflp;
};

} // namespace

ccLayer* fontLayer;
ccFont* font;
ccFont* fontDef;
ccFont* fontSys;
ccSprite* fontTex;
void* edFontData;
void* edFontAlphaData;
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
    texAdrs[0] = (u_long128*)ccMalloc(biT->dataSize * 16);
    texAdrs[1] = (u_long128*)ccMalloc(biT->dataSize * 16);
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

// The spacing of a letter past ASCII of the language in use (pc_language.h)
static inline int PC_AccentOfs(const char* m, int kt)
{
    const ExecutableAssets& a = PC_Executable_Assets();
    return (kt == 0 || kt == 1 ? a.AccentsOfsS : a.AccentsOfsL)[(unsigned char)*m - 0x80];
}

constexpr int kAccentCode = 0x100; // (Extract's codes from here on are Accents12x20/8x16 cells)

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

// The letters' spacing, large (12x20) and small (8x16), for a language's accented ones (port/main.cpp)
const short* PC_FontSpacing(int small)
{
    return small ? englishFontOfsS : englishFontOfsL;
}

#include "pc_text.h"
// The English fonts' spacing, for a mod's FONT/spacing.json (port/assets/fonts.cpp).
static const PcTextTable pcFontTables[] = {
    { "englishFontOfsS", (void*)englishFontOfsS, sizeof(englishFontOfsS) },
    { "englishFontOfsL", (void*)englishFontOfsL, sizeof(englishFontOfsL) },
};
static PcTextRegistrar pcFontRegistrar("font", pcFontTables, 2);

void PC_KanjiExtracted(ccKanji* k, const char* str); // port/game/ui_state.cpp: the field menu's list text (menu.options)

void ccKanji::Extract(const char* str)
{
    PC_KanjiExtracted(this, str);
    KanjiExtractScratch* s;
    unsigned char* img = nullptr;
    texAdrsIndex++;
    texAdrsIndex &= 1;
    biT->SetDataAdrs(texAdrs[texAdrsIndex]);

    s = static_cast<KanjiExtractScratch*>(ccSpadAlloc(sizeof(KanjiExtractScratch)));

    s->tw = 1 << tex0.TW;
    s->th = 1 << tex0.TH;
    s->c = 0;
    s->l = 0;
    s->col = 0;
    s->afi = 0;
    s->afo = 0;
    s->aflp = 0;

    clm = 0;

    if (kt == 0 || kt == 1) {
        s->clm = s->tw / 8;
        s->line = s->th / 16;
    }
    else {
        s->clm = s->tw / 12;
        s->line = s->th / 20;
    }
    s->tw /= 2;
    for (;;) {
        if (*str == 0) {
            break;
        }
        s->hi = str[0] & 0xFF;
        s->lo = str[1] & 0xFF;
        const bool accent = PC_IsAccent(str);

        s->hi = ccGetExtendedCode((s->hi << 8) | s->lo);
        s->lo = (unsigned char)s->hi;
        s->hi >>= 8;

        if (s->hi == '#') {
            str += 2;
            continue;
        }

        if (s->hi == '%') {
            str += 2;
            if (s->lo >= '0' && s->lo <= '9') {
                s->code = s->lo + 0x2F;
            }
            else if (s->lo >= 'A' && s->lo <= 'Z') {
                s->code = s->lo + 0x28;
            }
            else if (s->lo == '%') {
                s->code = 5;
            }
            else if (s->lo == '#') {
                s->code = 3;
            }
            else {
                continue;
            }
        }
        else if (s->hi >= 0x20 && s->hi < 0x80) {
            s->code = s->hi - 0x20;
            str++;
        }
        else if (accent) {
            s->code = kAccentCode + s->hi - 0x80;
            str++;
        }
        else {
            s->code = 0x3F;
            str++;
        }
        if (kt == 0 || kt == 1) {
            img = PC_Executable_Assets().Font8x16;

            if (accent) {
                int cell = (int)s->code - kAccentCode;
                s->im = PC_Executable_Assets().Accents8x16 + ((cell >> 4) << 10) + ((cell & 0xF) << 2);
                s->afi = PC_Executable_Assets().AccentsOfsS[cell];
            }
            else {
                s->im = img + ((s->code >> 4) << 10) + ((s->code & 0xF) << 2);
                s->afi = englishFontOfsS[s->code];
            }

            if (kt == 0) {
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 4 - s->aflp / 2) + s->tw * ((s->line - s->l) * 16) - s->tw;

                s->afo = (9 - s->afi) / 2;
                if (!(s->aflp & 1)) {
                    for (int i = 0; i < 16; i++) {
                        for (int j = 0; j < s->afo; j++) {
                            s->tx[j] = s->im[j];
                        }
                        s->tx -= s->tw;
                        s->im += 0x40;
                    }
                }
                else {
                    for (int i = 0; i < 16; i++) {
                        for (int j = 0; j < s->afo; j++) {
                            s->tx[j - 1] = (s->tx[j - 1] & 0xF) | ((s->im[j] << 4) & 0xF0);
                            s->tx[j] = (s->im[j] >> 4) & 0xF;
                        }
                        s->tx -= s->tw;
                        s->im += 0x40;
                    }
                }
                s->aflp += s->afi;
            }
            else {
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + s->c * 4 + s->tw * ((s->line - s->l) * 16) - s->tw;

                for (int i = 0; i < 16; i++) {
                    s->afo = s->afi / 4;
                    for (int j = 0; j < s->afo; j++) {
                        s->tx[j] = 0;
                    }
                    for (int j = s->afo; j < 4; j++) {
                        s->tx[j] = s->im[j - s->afo];
                    }
                    s->tx -= s->tw;
                    s->im += 0x40;
                }
            }
        }
        else {
            img = PC_Executable_Assets().Font12x20;

            if (accent) {
                int cell = (int)s->code - kAccentCode;
                s->im = PC_Executable_Assets().Accents12x20 + (cell >> 4) * 0x780 + (cell & 0xF) * 6;
                s->afi = PC_Executable_Assets().AccentsOfsL[cell];
            }
            else {
                s->im = img + (s->code >> 4) * 0x780 + (s->code & 0xF) * 6;
                s->afi = englishFontOfsL[s->code];
            }

            if (kt == 2) {
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 6 - s->aflp / 2) + s->tw * 8 + s->tw * ((s->line - s->l) * 20) - s->tw;

                s->afo = (13 - s->afi) / 2;
                if (!(s->aflp & 1)) {
                    for (int i = 0; i < 20; i++) {
                        for (int j = 0; j < s->afo; j++) {
                            s->tx[j] = s->im[j];
                        }
                        s->tx -= s->tw;
                        s->im += 0x60;
                    }
                }
                else {
                    for (int i = 0; i < 20; i++) {
                        for (int j = 0; j < s->afo; j++) {
                            s->tx[j - 1] = (s->tx[j - 1] & 0xF) | ((s->im[j] << 4) & 0xF0);
                            s->tx[j] = (s->im[j] >> 4) & 0xF;
                        }
                        s->tx -= s->tw;
                        s->im += 0x60;
                    }
                }
                s->aflp += s->afi;
            }
            else {
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + s->c * 6 + s->tw * 8 + s->tw * ((s->line - s->l) * 20) - s->tw;

                for (int i = 0; i < 20; i++) {
                    s->afo = s->afi / 4;
                    for (int j = 0; j < s->afo; j++) {
                        s->tx[j] = 0;
                    }
                    for (int j = s->afo; j < 6; j++) {
                        s->tx[j] = s->im[j - s->afo];
                    }
                    s->tx -= s->tw;
                    s->im += 0x60;
                }
            }
        }

        clm++;
        s->c++;
        if (s->c >= s->clm) {
            if (kt == 2) {
                s->im = img;
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 6 - s->aflp / 2) + s->tw * 8 + s->tw * ((s->line - s->l) * 20) - s->tw;
                s->afo = s->aflp / 2 + (0x40 - s->c * 6);
                for (int i = 0; i < 20; i++) {
                    for (int j = 0; j < s->afo; j++) {
                        s->tx[j] = *s->im;
                    }
                    s->tx -= s->tw;
                    s->im += 0x60;
                }
            }
            else if (kt == 0) {
                s->im = img;
                s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 4 - s->aflp / 2) + s->tw * ((s->line - s->l) * 16) - s->tw;
                s->afo = s->aflp / 2 + (0x40 - s->c * 4);
                for (int i = 0; i < 16; i++) {
                    for (int j = 0; j < s->afo; j++) {
                        s->tx[j] = *s->im;
                    }
                    s->tx -= s->tw;
                    s->im += 0x40;
                }
            }
            s->aflp = 0;

            s->c = 0;
            s->l++;
            if (s->l < s->line) {
                continue;
            }
            break;
        }
    }

    if (s->c) {
        if (kt == 2) {
            s->im = img;
            s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 6 - s->aflp / 2) + s->tw * 8 + s->tw * ((s->line - s->l) * 20) - s->tw;
            s->afo = s->aflp / 2 + (0x40 - s->c * 6);
            for (int i = 0; i < 20; i++) {
                for (int j = 0; j < s->afo; j++) {
                    s->tx[j] = *s->im;
                }
                s->tx -= s->tw;
                s->im += 0x60;
            }
        }
        else if (kt == 0) {
            s->im = img;
            s->tx = (unsigned char*)texAdrs[texAdrsIndex] + (s->c * 4 - s->aflp / 2) + s->tw * ((s->line - s->l) * 16) - s->tw;
            s->afo = s->aflp / 2 + (0x40 - s->c * 4);
            for (int i = 0; i < 16; i++) {
                for (int j = 0; j < s->afo; j++) {
                    s->tx[j] = *s->im;
                }
                s->tx -= s->tw;
                s->im += 0x40;
            }
        }
    }

    ccSpadFree(s);
    PC_VkInvalidateTex(biT);
}

static inline int LimitGlyphColumns(int columns, const short& maximum)
{
    if (columns < 0 || maximum < columns) {
        columns = maximum;
    }

    return columns;
}

void ccKanji::Disp(const char* str, int c, float, float)
{
    char strn[82];
    int ix;
    int ixn;
    if (c) {
        ix = 0;
        ixn = 0;
        while (str[ix] && ixn + 2 < (int)sizeof strn) { // (a translated line may be longer than the English)
            if (str[ix] == '#' && str[ix + 1] == '0') {
                const char* name;
                name = PlName();
                while (*name && ixn + 2 < (int)sizeof strn) {
                    strn[ixn] = *name++;
                    ixn++;
                }
                ix += 2;
            }
            else if (str[ix] == '#' && str[ix + 1] == '1') {
                const char* name;
                name = PlRealName();
                while (*name && ixn + 2 < (int)sizeof strn) {
                    strn[ixn] = *name++;
                    ixn++;
                }
                ix += 2;
            }
            else if (str[ix] == '#' || str[ix] == '%') {
                strn[ixn] = str[ix];
                strn[ixn + 1] = str[ix + 1];
                ix += 2;
                ixn += 2;
            }
            else if (str[ix] >= 0x20 || PC_IsAccent(str + ix)) {
                strn[ixn] = str[ix];
                ix++;
                ixn++;
            }
            else {
                unsigned int code;
                code = ccGetExtendedCode(((unsigned char)str[ix] << 8) | (unsigned char)str[ix + 1]);
                if ((unsigned char)(code >> 8) == '%') {
                    strn[ixn] = code >> 8;
                    strn[ixn + 1] = code;
                    ix += 2;
                    ixn += 2;
                }
                else {
                    strn[ixn] = '_';
                    ix++;
                    ixn++;
                }
            }
        }
        strn[ixn] = 0;
        str = strn;

        Extract(str);

        c = LimitGlyphColumns(c, clm);
        int u;
        int v;
        int x;
        int cn;
        int cm;
        int cs;
        int f;
        int aflp;
        int afi;
        char ch;
        int alpha;
        // Preserve the packed color across text color commands
        ulong col[2];
        if (kt == 0 || kt == 1) {
            u = 8;
            v = 16;
            x = 16;
        }
        else {
            u = 12;
            v = 20;
            x = 10;
        }

        cn = 0;
        cm = 0;
        cs = 0;
        f = 0;
        aflp = 0;
        afi = 0;

        col[0] = color[0][0];
        col[1] = color[0][1];
        ch = 0;
        for (;;) {
            if (*str == 0 || cn >= c) {
                f |= 2;
                if (cm) {
                    f |= 1;
                }
            }
            else if (*str == '#') {
                ch = str[1];
                if (cm) {
                    f |= 1;
                }
                str += 2;
            }
            else if (*str == '%') {
                if (str[1] >= '0' && str[1] <= '9') {
                    afi += u;
                    if (kt == 2) {
                        afi -= englishFontOfsL[str[1] - '0' + 0x5F];
                    }
                    else if (kt == 0) {
                        afi -= englishFontOfsS[str[1] - '0' + 0x5F];
                    }
                }
                else if (str[1] >= 'A' && str[1] <= 'Z') {
                    afi += u;
                    if (kt == 2) {
                        afi -= englishFontOfsL[str[1] - 'A' + 0x69];
                    }
                    else if (kt == 0) {
                        afi -= englishFontOfsS[str[1] - 'A' + 0x69];
                    }
                }
                else if (str[1] == '%') {
                    afi += u;
                    if (kt == 2) {
                        afi -= englishFontOfsL[str[1] - 0x20];
                    }
                    else if (kt == 0) {
                        afi -= englishFontOfsS[str[1] - 0x20];
                    }
                }
                else if (str[1] == '#') {
                    afi += u;
                    if (kt == 2) {
                        afi -= englishFontOfsL[str[1] - 0x20];
                    }
                    else if (kt == 0) {
                        afi -= englishFontOfsS[str[1] - 0x20];
                    }
                }
                else {
                    str += 2;
                    continue;
                }
                str += 2;
                cn++;
                cm++;
                if (cs + cm >= x) {
                    f |= 1;
                }
            }
            else if (*str >= 0x20 || PC_IsAccent(str)) {
                const bool accent = *str < 0x20;
                cn++;
                cm++;
                if (cs + cm >= x) {
                    f |= 1;
                }
                afi += u;
                if (kt == 2) {
                    afi -= accent ? PC_AccentOfs(str, kt) : englishFontOfsL[*str - 0x20];
                }
                else if (kt == 0) {
                    afi -= accent ? PC_AccentOfs(str, kt) : englishFontOfsS[*str - 0x20];
                }
                str++;
            }
            else {
                cn++;
                cm++;
                if (cs + cm >= x) {
                    f |= 1;
                }
                afi += u;
                if (kt == 2) {
                    afi -= englishFontOfsL['_' - 0x20];
                }
                else if (kt == 0) {
                    afi -= englishFontOfsS['_' - 0x20];
                }
                str++;
            }

            if (f & 1) {
                if (kt == 2) {
                    SetDrawSize(afi, v);
                    SetTexelSize(afi - 1, v);
                    SetTexPos(aflp, v * ((cn - 1) / x), 1);
                    aflp += afi;
                    afi = 0;
                }
                else if (kt == 0) {
                    SetDrawSize(afi - 1, v);
                    SetTexelSize(afi, v);
                    SetTexPos(aflp, v * ((cn - 1) / x), 1);
                    aflp += afi;
                    afi = 0;
                }
                else {
                    SetSize(afi, v);
                    SetTexPos(aflp, v * ((cn - 1) / x), 1);
                    aflp += afi;
                    afi = 0;
                }

                MakePacket(0, 1);
                if (kt == 0) {
                    SetPos(dx + 1.0f, dy);
                }

                f &= ~1;
                cs += cm;
                if (cs >= x) {
                    cs = 0;
                    aflp = 0;
                }
                cm = 0;
            }

            if (f & 2) {
                break;
            }
            if (ch) {
                alpha = (color[0][1] >> 32) & 0xFF;
                switch (ch) {
                case 'W':
                    color[0][0] = col[0];
                    color[0][1] = col[1];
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
                ch = 0;
            }
        }

        color[0][0] = col[0];
        color[0][1] = col[1];

        SendPacket();
    }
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

void ccKanjiStrcat(const char* s0, const char* s1, int m)
{
    char str[51];
    char* s2;
    int i;
    s2 = str;
    i = 0;
    for (;;) {
        if (i >= m) {
            break;
        }

        if (s1 == 0) {
            *s2 = ' ';
            s2++;
            i++;
        }
        else if (s1[0] == '#' && s1[1] == '0') {
            char* name = saveData->plName;
            while (i < m && *name) {
                *s2 = *name;
                name++;
                s2++;
                i++;
            }
            s1 += 2;
        }
        else if (s1[0] == '#' && s1[1] == '1') {
            char* name = saveData->plRealName;
            while (i < m && *name) {
                *s2 = *name;
                name++;
                s2++;
                i++;
            }
            s1 += 2;
        }
        else if (s1[0] == 0) {
            *s2 = ' ';
            s2++;
            i++;
        }
        else if (s1[0] == '#') {
            s2[0] = s1[0];
            s2[1] = s1[1];
            s2 += 2;
            s1 += 2;
        }
        else if (s1[0] == '%') {
            s2[0] = s1[0];
            s2[1] = s1[1];
            s2 += 2;
            s1 += 2;
            i++;
        }
        else if (s1[0] >= 0x20 || PC_IsAccent(s1)) {
            *s2 = *s1;
            s2++;
            s1++;
            i++;
        }
        else {
            unsigned int code;
            code = ccGetExtendedCode(((unsigned char)s1[0] << 8) | (unsigned char)s1[1]);
            if ((unsigned char)(code >> 8) == 0x25) {
                s2[0] = code >> 8;
                s2[1] = code;
                s2 += 2;
                s1 += 2;
                i++;
            }
            else {
                *s2 = '_';
                s2++;
                s1++;
                i++;
            }
        }
    }
    *s2 = 0;
    strcat(const_cast<char*>(s0), str); // (s0 is the caller's buffer)
}

int ccKanjiStrlen(const char* m)
{
    int i;
    i = 0;
    for (;;) {
        if (*m == 0) {
            break;
        }
        else if (*m == '#') {
            if (m[1] == '0') {
                char* name = PlName();
                i += ccKanjiStrlen(name);
            }
            else if (m[1] == '1') {
                char* name = PlRealName();
                i += ccKanjiStrlen(name);
            }

            m += 2;
        }
        else if (*m == '%') {
            if (m[1] == '%') {
                m += 2;
                i++;
            }
            else if (m[1] == '#') {
                m += 2;
                i++;
            }
            else {
                m += 2;
                i++;
            }
        }
        else if (((unsigned char)*m >= 0x20 && (unsigned char)*m < 0x80) || PC_IsAccent(m)) {
            m++;
            i++;
        }
        else {
            unsigned int code = ccGetExtendedCode(((unsigned char)m[0] << 8) | (unsigned char)m[1]);
            if ((unsigned char)(code >> 8) == 0x25) {
                m += 2;
                i++;
            }
            else {
                m++;
                i++;
            }
        }
    }
    return i;
}

int ccKanjiStrWidth(const char* m, int kt)
{
    int i;
    i = 0;
    for (;;) {
        if (*m == 0) {
            break;
        }
        else if (*m == '#') {
            if (m[1] == '0') {
                char* name = PlName();
                i += ccKanjiStrWidth(name, kt);
            }
            else if (m[1] == '1') {
                char* name = PlRealName();
                i += ccKanjiStrWidth(name, kt);
            }

            m += 2;
        }
        else if (*m == '%') {
            if (kt == 1) {
                i += 8;
            }
            else if (kt == 0) {
                if (m[1] >= '0' && m[1] <= '9') {
                    i += 8 - englishFontOfsS[m[1] + 0x2F];
                }
                else if (m[1] >= 'A' && m[1] <= 'Z') {
                    i += 8 - englishFontOfsS[m[1] + 0x28];
                }
                else if (m[1] == '%') {
                    i += 8 - englishFontOfsS[m[1] - 0x20];
                }
                else if (m[1] == '#') {
                    i += 8 - englishFontOfsS[m[1] - 0x20];
                }
            }
            else if (kt == 3) {
                i += 12;
            }
            else {
                if (m[1] >= '0' && m[1] <= '9') {
                    i += 12 - englishFontOfsL[m[1] + 0x2F];
                }
                else if (m[1] >= 'A' && m[1] <= 'Z') {
                    i += 12 - englishFontOfsL[m[1] + 0x28];
                }
                else if (m[1] == '%') {
                    i += 12 - englishFontOfsL[m[1] - 0x20];
                }
                else if (m[1] == '#') {
                    i += 12 - englishFontOfsL[m[1] - 0x20];
                }
            }
            m += 2;
        }
        else if (PC_IsAccent(m)) {
            i += (kt == 0 || kt == 1 ? 8 : 12) - (kt == 0 || kt == 2 ? PC_AccentOfs(m, kt) : 0);
            m++;
        }
        else if ((unsigned char)*m >= 0x20 && (unsigned char)*m < 0x80) {
            if (kt == 1) {
                i += 8;
            }
            else if (kt == 0) {
                i += 8 - englishFontOfsS[*m - 0x20];
            }
            else if (kt == 3) {
                i += 12;
            }
            else {
                i += 12 - englishFontOfsL[*m - 0x20];
            }
            m++;
        }
        else {
            unsigned int code = ccGetExtendedCode(((unsigned char)m[0] << 8) | (unsigned char)m[1]);
            if ((unsigned char)(code >> 8) == 0x25) {
                if (kt == 1) {
                    i += 8;
                }
                else if (kt == 0) {
                    if ((code & 0xFF) >= '0' && (code & 0xFF) <= '9') {
                        i += 8 - englishFontOfsS[(code & 0xFF) + 0x2F];
                    }
                    else if (m[1] >= 'A' && m[1] <= 'Z') {
                        i += 8 - englishFontOfsS[(unsigned char)code + 0x28];
                    }
                }
                else if (kt == 3) {
                    i += 12;
                }
                else {
                    if ((code & 0xFF) >= '0' && (code & 0xFF) <= '9') {
                        i += 12 - englishFontOfsL[(code & 0xFF) + 0x2F];
                    }
                    else if (m[1] >= 'A' && m[1] <= 'Z') {
                        i += 12 - englishFontOfsL[(unsigned char)code + 0x28];
                    }
                }
                m += 2;
            }
            else {
                if (kt == 1) {
                    i += 8;
                }
                else if (kt == 0) {
                    i += 8 - englishFontOfsS['_' - 0x20];
                }
                else if (kt == 3) {
                    i += 12;
                }
                else {
                    i += 12 - englishFontOfsL['_' - 0x20];
                }
                m++;
            }
        }
    }
    return i;
}

const char* ccKanjiStrSeparate(const char* m, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        for (;;) {
            if (*m == 0) {
                m++;
                break;
            }
            else if (*m >= 0x20 || PC_IsAccent(m)) {
                m++;
            }
            else {
                m += 2;
            }
        }
    }
    return m;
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
