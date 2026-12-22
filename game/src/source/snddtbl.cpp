#include <iterator>
// The common sound-effect bank stores its file offset, header size and sample size in bytes.
unsigned int commseTbl[] = { 0, 25328, 1255712 };

#include "source/sndSYS.h"
#include "source/seWavTbl.h"
#include "source/constants.h"

// The loader skips a sequence bank when its file offset is -1.
#define NO_SEQUENCE_BANK { -1, -1, -1, -1, -1, -1 }

static SQ_LOAD typeA[10] = {
    { 0x1187000, 2272, 2832, 2848, 0, 594080 },
    { 0x1187000, 2272, 2832, 2848, 0, 594080 },
    { 0x1187000, 2272, 2832, 2848, 0, 594080 },
    { 0x1187000, 2272, 2832, 2848, 0, 594080 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeAplayType[8] = { 0, 0, 0, 0, -1, -1, -1, -1 };

static SQ_LOAD typeC[10] = {
    { 0x1081000, 2496, 3408, 7552, 0, 516832 },
    { 0x1081000, 2496, 3408, 7552, 0, 516832 },
    { 0x1103000, 2864, 2512, 7568, 432, 526144 },
    { 0x1081000, 2496, 3408, 7552, 0, 516832 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeCplayType[8] = { 0, 0, 1, 0, -1, -1, -1, -1 };

static SQ_LOAD typeE[10] = {
    { 0x1475000, 2400, 4544, 4176, 368, 539520 },
    { 0x1475000, 2400, 4544, 4176, 368, 539520 },
    { 0x14fc000, 1680, 0, 4176, 560, 505696 },
    { 0x1475000, 2400, 4544, 4176, 368, 539520 },
    { 0x1579800, 2224, 4576, 4176, 176, 566128 },
    { 0x1579800, 2224, 4576, 4176, 176, 566128 },
    { 0x1607000, 1840, 0, 4176, 400, 533088 },
    { 0x1607000, 1840, 0, 4176, 400, 533088 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeEplayType[8] = { 1, 1, 2, 1, 1, 1, 2, 2 };

static SQ_LOAD typeG[10] = {
    { 0xef3000, 2192, 4976, 5664, 0, 556160 },
    { 0xef3000, 2192, 4976, 5664, 0, 556160 },
    { 0xf7e800, 1952, 3680, 5664, 0, 467520 },
    { 0xef3000, 2192, 4976, 5664, 0, 556160 },
    { 0xff4000, 1488, 10192, 5664, 10032, 547152 },
    { 0xff4000, 1488, 10192, 5664, 10032, 547152 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeGplayType[8] = { 0, 0, 0, 0, 2, 2, -1, -1 };

static SQ_LOAD typeI[10] = {
    { 0xd67000, 1984, 6496, 3200, 0, 379888 },
    { 0xd67000, 1984, 6496, 3200, 0, 379888 },
    { 0xdc7000, 1728, 0, 3248, 432, 379888 },
    { 0xd67000, 1984, 6496, 3200, 0, 379888 },
    { 0xe17800, 2160, 4096, 3248, 176, 519920 },
    { 0xe17800, 2160, 4096, 3248, 176, 519920 },
    { 0xe99000, 1504, 0, 3248, 176, 360848 },
    { 0xe99000, 1504, 0, 3248, 176, 360848 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeIplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeK[10] = {
    { 0xbcf800, 1120, 6064, 832, 0, 483152 },
    { 0xbcf800, 1120, 6064, 832, 0, 483152 },
    { 0xc47800, 1184, 0, 832, 432, 280976 },
    { 0xbcf800, 1120, 6064, 832, 0, 483152 },
    { 0xc8d800, 1440, 6064, 832, 176, 557232 },
    { 0xc8d800, 1440, 6064, 832, 176, 557232 },
    { 0xd18800, 960, 0, 832, 176, 319216 },
    { 0xd18800, 960, 0, 832, 176, 319216 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeKplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeM[10] = {
    { 0x997000, 2016, 11488, 4432, 0, 593568 },
    { 0x997000, 2016, 11488, 4432, 0, 593568 },
    { 0xa2c800, 1776, 0, 4240, 432, 521520 },
    { 0x997000, 2016, 11488, 4432, 0, 593568 },
    { 0xaae000, 2256, 7632, 4240, 176, 602752 },
    { 0xaae000, 2256, 7632, 4240, 176, 602752 },
    { 0xb45000, 1520, 0, 4240, 176, 559760 },
    { 0xb45000, 1520, 0, 4240, 176, 559760 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeMplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeO[10] = {
    { 0x768000, 2480, 4144, 11328, 0, 570208 },
    { 0x768000, 2480, 4144, 11328, 0, 570208 },
    { 0x7f8000, 2832, 3616, 11056, 432, 581536 },
    { 0x768000, 2480, 4144, 11328, 0, 570208 },
    { 0x88a800, 2592, 3616, 11056, 176, 566336 },
    { 0x88a800, 2592, 3616, 11056, 176, 566336 },
    { 0x919800, 1744, 448, 11056, 176, 499200 },
    { 0x919800, 1744, 448, 11056, 176, 499200 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeOplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD piroshi[1] = {
    { 0x121a800, 2512, 6560, 7680, 0, 336464 },
};

static char piroshiPlayType[1] = { 0 };

SQ_LOAD* sqDataField[12] = {
    typeA, typeA, typeC, typeC, typeE, typeG, typeG, typeI, typeK, typeM, typeO, piroshi,
};

const char* playTypeTbl[12] = {
    typeAplayType, typeAplayType, typeCplayType, typeCplayType, typeEplayType, typeGplayType,
    typeGplayType, typeIplayType, typeKplayType, typeMplayType, typeOplayType, piroshiPlayType,
};

SQ_LOAD sqDataDungeon[] = {
    { 0x12fb800, 2704, 8928, 12720, 0, 575520 },   { 0x182e000, 2240, 1712, 1792, 0, 543008 },     { 0x138e800, 2304, 5600, 3264, 0, 449440 },
    { 0x13ff800, 1520, 0, 4896, 448, 472176 },     { 0x168b800, 2880, 7424, 13360, 5936, 566576 }, { 0x18b4800, 2464, 1712, 1792, 5936, 578048 },
    { 0x171d800, 2800, 5936, 3424, 5936, 545104 }, { 0x17a7800, 1856, 0, 4896, 6256, 535280 },     { 0x1475000, 2400, 4544, 4176, 368, 539520 },
    { 0x1475000, 2400, 4544, 4176, 368, 539520 },  { 0x1945000, 1664, 0, 1600, 432, 533040 },
};
static_assert(std::size(sqDataDungeon) == imoq::kDungeonTypeCount);

char dungeonPlayType[] = { 0, 0, 0, 2, 1, 1, 1, 2, 1, 1, 1 };
static_assert(std::size(dungeonPlayType) == imoq::kDungeonTypeCount);

SQ_LOAD sqDataTown[12] = {
    { 0x291800, 1440, 20144, 0, 0, 415424 },       { 0x2fc800, 3440, 29360, 2384, 10032, 563328 }, { 0x392000, 2224, 14096, 2384, 0, 420832 },
    { 0x526800, 2208, 3984, 2384, 10032, 599040 }, { 0x5be000, 2272, 1616, 2384, 0, 590016 },      NO_SEQUENCE_BANK,
    { 0x650800, 1648, 20144, 0, 5936, 457136 },    { 0x6c7800, 3664, 29360, 2384, 15712, 605040 }, { 0x3fe000, 2640, 11376, 2384, 5936, 576704 },
    { 0x490800, 2304, 2128, 2384, 15712, 590752 }, { 0x5be000, 2272, 1616, 2384, 0, 590016 },      NO_SEQUENCE_BANK,
};

SQ_LOAD sqDataTitle[1] = {
    { 0x139800, 1376, 1920, 0, 0, 581424 },
};

SQ_LOAD sqDataDesktop[6] = {
    { 0x1c8800, 1648, 416, 0, 0, 483968 },   { 0x257c800, 2288, 10224, 0, 0, 431136 }, { 0x25e9800, 1280, 5120, 0, 0, 367200 },
    { 0x2645800, 1840, 7808, 0, 0, 586896 }, { 0x26d7800, 1616, 11888, 0, 0, 439840 }, { 0x2746800, 1408, 10976, 0, 0, 551072 },
};

SQ_LOAD sqDataToppage[1] = {
    { 0x240000, 832, 960, 0, 0, 329792 },
};

SQ_LOAD sqDataEvent[127] = {
    NO_SEQUENCE_BANK,
    { 0x1b06800, 1296, 4880, 0, 0, 466096 },
    { 0x1d6d000, 1488, 5200, 0, 0, 435520 },
    { 0x1dd9800, 1600, 6992, 0, 0, 593104 },
    { 0x1e6d000, 1584, 10160, 0, 0, 521968 },
    { 0x1eef800, 2096, 6448, 0, 0, 581376 },
    { 0x1f80000, 1744, 4016, 0, 0, 580096 },
    { 0x200f800, 1536, 8624, 0, 0, 571056 },
    { 0x209d800, 2704, 5696, 1568, 0, 595504 },
    { 0x1b7a800, 1584, 11824, 0, 0, 557648 },
    { 0x1b7a800, 1584, 11824, 0, 0, 557648 },
    { 0x1b7a800, 1584, 11824, 0, 0, 557648 },
    { 0x2131800, 1520, 3376, 0, 0, 561808 },
    { 0x19c8800, 2816, 7520, 0, 0, 598192 },
    NO_SEQUENCE_BANK,
    { 0x1a5e000, 1344, 800, 800, 0, 124576 },
    { 0x1c06800, 1232, 800, 0, 10032, 491344 },
    NO_SEQUENCE_BANK,
    { 0xd67000, 1984, 6496, 3200, 0, 379888 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1c81800, 1216, 1136, 0, 10032, 444336 },
    { 0x1271800, 1440, 1600, 0, 10032, 549744 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1cf1800, 1248, 1392, 0, 10032, 490896 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a7d800, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

char eventPlayType[128] = {
    -1, 4, 4, 4, 4, 4, 4, 4, 0, 4, 4, 4, 4, 0, 0, 3, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,  0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0,
};

static SQ_LOAD sqDataStream[] = {
    { 0x2317000, 2160, 10752, 0, 0, 663936 },
    NO_SEQUENCE_BANK,
    { 0x2487000, 912, 1744, 0, 0, 341488 },
    { 0x1b06800, 1296, 4880, 0, 0, 466096 },
    { 0x22b9000, 928, 9424, 10032, 0, 362592 },
    { 0x21bc800, 1312, 5600, 0, 0, 288336 },
    NO_SEQUENCE_BANK,
    { 0x24db800, 2096, 2656, 8608, 10032, 634224 },
    NO_SEQUENCE_BANK,
    { 0x2487000, 912, 1744, 0, 0, 341488 },
    { 0x23bd000, 896, 10768, 0, 0, 365776 },
    { 0x2419800, 1040, 1280, 0, 0, 442672 },
    { 0x2487000, 912, 1744, 0, 0, 341488 },
    { 0x2205000, 1712, 2080, 5936, 0, 725104 },
    { 0x23bd000, 896, 10768, 0, 0, 365776 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

// The BGM wave bank directory moved here from seWavTbl
VOICE_DATA bgmWavTbl[] = {
    { 0x0, 16941056 },      { 0x1028000, 46073124 }, { 0x3C18800, 36812964 },
    { 0x5F34800, 856064 },  { 0x6005800, 1118208 },  { 0x6116800, 7022592 },
    { 0x67C9000, 1207296 }, { 0x68F0000, 17889280 }, { 0x0, 0 },
};

// The common sample bank and last BGM track are longer on the Japanese disc.
extern "C" void PC_SetJapaneseAudio()
{
    commseTbl[2] = 1257424;
    bgmWavTbl[7].siz = 20386816;
}

SQ_LOAD* ccGetStreamSequence(int code)
{
    return code >= 0 && code < std::ssize(sqDataStream) ? &sqDataStream[code] : nullptr;
}

#include "pc_text.h"
#include "source/snddtbl_registry.inc" // (the asset overlay's text patching)

// port/assets/sound.cpp (sound.unpack, for a stripped executable such as Quarantine's): every table
// above by name, as the decomp's tools read them from Infection's symbols. pointers: a table of
// pointers to others (the PS2's 32-bit addresses; here native, named by PC_SndTableName).
struct PcSndTable {
    const char* name;
    const void* address;
    size_t bytes; // (sound.cpp's is size_t: unsigned long is 4 bytes on Windows, and its reads went astray)
    int pointers;
};

extern "C" int PC_SndTables(const PcSndTable** out)
{
    static const PcSndTable tables[] = {
        { "commseTbl", commseTbl, sizeof(commseTbl), 0 },
        { "typeA", typeA, sizeof(typeA), 0 },
        { "typeAplayType", typeAplayType, sizeof(typeAplayType), 0 },
        { "typeC", typeC, sizeof(typeC), 0 },
        { "typeCplayType", typeCplayType, sizeof(typeCplayType), 0 },
        { "typeE", typeE, sizeof(typeE), 0 },
        { "typeEplayType", typeEplayType, sizeof(typeEplayType), 0 },
        { "typeG", typeG, sizeof(typeG), 0 },
        { "typeGplayType", typeGplayType, sizeof(typeGplayType), 0 },
        { "typeI", typeI, sizeof(typeI), 0 },
        { "typeIplayType", typeIplayType, sizeof(typeIplayType), 0 },
        { "typeK", typeK, sizeof(typeK), 0 },
        { "typeKplayType", typeKplayType, sizeof(typeKplayType), 0 },
        { "typeM", typeM, sizeof(typeM), 0 },
        { "typeMplayType", typeMplayType, sizeof(typeMplayType), 0 },
        { "typeO", typeO, sizeof(typeO), 0 },
        { "typeOplayType", typeOplayType, sizeof(typeOplayType), 0 },
        { "piroshi", piroshi, sizeof(piroshi), 0 },
        { "piroshiPlayType", piroshiPlayType, sizeof(piroshiPlayType), 0 },
        { "sqDataField", sqDataField, sizeof(sqDataField), 1 },
        { "playTypeTbl", playTypeTbl, sizeof(playTypeTbl), 1 },
        { "sqDataDungeon", sqDataDungeon, sizeof(sqDataDungeon), 0 },
        { "dungeonPlayType", dungeonPlayType, sizeof(dungeonPlayType), 0 },
        { "sqDataTown", sqDataTown, sizeof(sqDataTown), 0 },
        { "sqDataTitle", sqDataTitle, sizeof(sqDataTitle), 0 },
        { "sqDataDesktop", sqDataDesktop, sizeof(sqDataDesktop), 0 },
        { "sqDataToppage", sqDataToppage, sizeof(sqDataToppage), 0 },
        { "sqDataEvent", sqDataEvent, sizeof(sqDataEvent), 0 },
        { "eventPlayType", eventPlayType, sizeof(eventPlayType), 0 },
        { "sqDataStream", sqDataStream, sizeof(sqDataStream), 0 },
    };
    *out = tables;
    return (int)(sizeof(tables) / sizeof(tables[0]));
}
