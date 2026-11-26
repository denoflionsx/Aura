// The common sound-effect bank stores its file offset, header size and sample size in bytes.
unsigned int commseTbl[] = { 0, 25184, 1221984 };

#include "source/sndSYS.h"

// The loader skips a sequence bank when its file offset is -1.
#define NO_SEQUENCE_BANK { -1, -1, -1, -1, -1, -1 }

static SQ_LOAD typeA[10] = {
    { 0x117e800, 2272, 2832, 2848, 0, 594080 },
    { 0x117e800, 2272, 2832, 2848, 0, 594080 },
    { 0x117e800, 2272, 2832, 2848, 0, 594080 },
    { 0x117e800, 2272, 2832, 2848, 0, 594080 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeAplayType[8] = { 0, 0, 0, 0, -1, -1, -1, -1 };

static SQ_LOAD typeC[10] = {
    { 0x1078800, 2496, 3408, 7552, 0, 516832 },
    { 0x1078800, 2496, 3408, 7552, 0, 516832 },
    { 0x10fa800, 2864, 2512, 7568, 432, 526144 },
    { 0x1078800, 2496, 3408, 7552, 0, 516832 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeCplayType[8] = { 0, 0, 1, 0, -1, -1, -1, -1 };

static SQ_LOAD typeE[10] = {
    { 0x146c800, 2400, 4544, 4176, 368, 539520 },
    { 0x146c800, 2400, 4544, 4176, 368, 539520 },
    { 0x14f3800, 1680, 0, 4176, 560, 505696 },
    { 0x146c800, 2400, 4544, 4176, 368, 539520 },
    { 0x1571000, 2224, 4576, 4176, 176, 566128 },
    { 0x1571000, 2224, 4576, 4176, 176, 566128 },
    { 0x15fe800, 1840, 0, 4176, 400, 533088 },
    { 0x15fe800, 1840, 0, 4176, 400, 533088 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeEplayType[8] = { 1, 1, 2, 1, 1, 1, 2, 2 };

static SQ_LOAD typeG[10] = {
    { 0xeea800, 2192, 4976, 5664, 0, 556160 },
    { 0xeea800, 2192, 4976, 5664, 0, 556160 },
    { 0xf76000, 1952, 3680, 5664, 0, 467520 },
    { 0xeea800, 2192, 4976, 5664, 0, 556160 },
    { 0xfeb800, 1488, 10192, 5664, 10032, 547152 },
    { 0xfeb800, 1488, 10192, 5664, 10032, 547152 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeGplayType[8] = { 0, 0, 0, 0, 2, 2, -1, -1 };

static SQ_LOAD typeI[10] = {
    { 0xd5e800, 1984, 6496, 3200, 0, 379888 },
    { 0xd5e800, 1984, 6496, 3200, 0, 379888 },
    { 0xdbe800, 1728, 0, 3248, 432, 379888 },
    { 0xd5e800, 1984, 6496, 3200, 0, 379888 },
    { 0xe0f000, 2160, 4096, 3248, 176, 519920 },
    { 0xe0f000, 2160, 4096, 3248, 176, 519920 },
    { 0xe90800, 1504, 0, 3248, 176, 360848 },
    { 0xe90800, 1504, 0, 3248, 176, 360848 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeIplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeK[10] = {
    { 0xbc7000, 1120, 6064, 832, 0, 483152 },
    { 0xbc7000, 1120, 6064, 832, 0, 483152 },
    { 0xc3f000, 1184, 0, 832, 432, 280976 },
    { 0xbc7000, 1120, 6064, 832, 0, 483152 },
    { 0xc85000, 1440, 6064, 832, 176, 557232 },
    { 0xc85000, 1440, 6064, 832, 176, 557232 },
    { 0xd10000, 960, 0, 832, 176, 319216 },
    { 0xd10000, 960, 0, 832, 176, 319216 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeKplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeM[10] = {
    { 0x98e800, 2016, 11488, 4432, 0, 593568 },
    { 0x98e800, 2016, 11488, 4432, 0, 593568 },
    { 0xa24000, 1776, 0, 4240, 432, 521520 },
    { 0x98e800, 2016, 11488, 4432, 0, 593568 },
    { 0xaa5800, 2256, 7632, 4240, 176, 602752 },
    { 0xaa5800, 2256, 7632, 4240, 176, 602752 },
    { 0xb3c800, 1520, 0, 4240, 176, 559760 },
    { 0xb3c800, 1520, 0, 4240, 176, 559760 },
    NO_SEQUENCE_BANK,
    { 0 },
};

static char typeMplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD typeO[10] = {
    { 0x75f800, 2480, 4144, 11328, 0, 570208 },
    { 0x75f800, 2480, 4144, 11328, 0, 570208 },
    { 0x7ef800, 2832, 3616, 11056, 432, 581536 },
    { 0x75f800, 2480, 4144, 11328, 0, 570208 },
    { 0x882000, 2592, 3616, 11056, 176, 566336 },
    { 0x882000, 2592, 3616, 11056, 176, 566336 },
    { 0x911000, 1744, 448, 11056, 176, 499200 },
    { 0x911000, 1744, 448, 11056, 176, 499200 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
};

static char typeOplayType[8] = { 0, 0, 2, 0, 1, 1, 2, 2 };

static SQ_LOAD piroshi[1] = {
    { 0x1212000, 2512, 6560, 7680, 0, 336464 },
};

static char piroshiPlayType[1] = { 0 };

SQ_LOAD* sqDataField[12] = {
    typeA, typeA, typeC, typeC, typeE, typeG, typeG, typeI, typeK, typeM, typeO, piroshi,
};

char* playTypeTbl[12] = {
    typeAplayType, typeAplayType, typeCplayType, typeCplayType, typeEplayType, typeGplayType,
    typeGplayType, typeIplayType, typeKplayType, typeMplayType, typeOplayType, piroshiPlayType,
};

SQ_LOAD sqDataDungeon[11] = {
    { 0x12f3000, 2704, 8928, 12720, 0, 575520 },   { 0x1825800, 2240, 1712, 1792, 0, 543008 },     { 0x1386000, 2304, 5600, 3264, 0, 449440 },
    { 0x13f7000, 1520, 0, 4896, 448, 472176 },     { 0x1683000, 2880, 7424, 13360, 5936, 566576 }, { 0x18ac000, 2464, 1712, 1792, 5936, 578048 },
    { 0x1715000, 2800, 5936, 3424, 5936, 545104 }, { 0x179f000, 1856, 0, 4896, 6256, 535280 },     { 0x146c800, 2400, 4544, 4176, 368, 539520 },
    { 0x146c800, 2400, 4544, 4176, 368, 539520 },  { 0x193c800, 1664, 0, 1600, 432, 533040 },
};

char dungeonPlayType[11] = { 0, 0, 0, 2, 1, 1, 1, 2, 1, 1, 1 };

SQ_LOAD sqDataTown[10] = {
    { 0x289000, 1440, 20144, 0, 0, 415424 },        { 0x2f4000, 3440, 29360, 2384, 10032, 563328 }, { 0x389800, 2224, 14096, 2384, 0, 420832 },
    { 0x51e000, 2208, 3984, 2384, 10032, 599040 },  { 0x5b5800, 2272, 1616, 2384, 0, 590016 },      { 0x648000, 1648, 20144, 0, 5936, 457136 },
    { 0x6bf000, 3664, 29360, 2384, 15712, 605040 }, { 0x3f5800, 2640, 11376, 2384, 5936, 576704 },  { 0x488000, 2304, 2128, 2384, 15712, 590752 },
    { 0x5b5800, 2272, 1616, 2384, 0, 590016 },
};

SQ_LOAD sqDataTitle[1] = {
    { 0x131000, 1376, 1920, 0, 0, 581424 },
};

SQ_LOAD sqDataDesktop[6] = {
    { 0x1c0000, 1648, 416, 0, 0, 483968 },   { 0x2574000, 2288, 10224, 0, 0, 431136 }, { 0x25e1000, 1280, 5120, 0, 0, 367200 },
    { 0x263d000, 1840, 7808, 0, 0, 586896 }, { 0x26cf000, 1616, 11888, 0, 0, 439840 }, { 0x273e000, 1408, 10976, 0, 0, 551072 },
};

SQ_LOAD sqDataToppage[1] = {
    { 0x237800, 832, 960, 0, 0, 329792 },
};

SQ_LOAD sqDataEvent[123] = {
    NO_SEQUENCE_BANK,
    { 0x1afe000, 1296, 4880, 0, 0, 466096 },
    { 0x1d64800, 1488, 5200, 0, 0, 435520 },
    { 0x1dd1000, 1600, 6992, 0, 0, 593104 },
    { 0x1e64800, 1584, 10160, 0, 0, 521968 },
    { 0x1ee7000, 2096, 6448, 0, 0, 581376 },
    { 0x1f77800, 1744, 4016, 0, 0, 580096 },
    { 0x2007000, 1536, 8624, 0, 0, 571056 },
    { 0x2095000, 2704, 5696, 1568, 0, 595504 },
    { 0x1b72000, 1584, 11824, 0, 0, 557648 },
    { 0x1b72000, 1584, 11824, 0, 0, 557648 },
    { 0x1b72000, 1584, 11824, 0, 0, 557648 },
    { 0x2129000, 1520, 3376, 0, 0, 561808 },
    { 0x19c0000, 2816, 7520, 0, 0, 598192 },
    NO_SEQUENCE_BANK,
    { 0x1a55800, 1344, 800, 800, 0, 124576 },
    { 0x1bfe000, 1232, 800, 0, 10032, 491344 },
    NO_SEQUENCE_BANK,
    { 0xd5e800, 1984, 6496, 3200, 0, 379888 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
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
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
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
    { 0x1c79000, 1216, 1136, 0, 10032, 444336 },
    { 0x1269000, 1440, 1600, 0, 10032, 549744 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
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
    { 0x1ce9000, 1248, 1392, 0, 10032, 490896 },
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    NO_SEQUENCE_BANK,
    { 0x1a75000, 736, 7200, 0, 0, 552544 },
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

char eventPlayType[125] = {
    -1, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 0, 0, 3, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

SQ_LOAD sqDataStream[28] = {
    { 0x230e800, 2160, 10752, 0, 0, 663936 },
    NO_SEQUENCE_BANK,
    { 0x247e800, 912, 1744, 0, 0, 341488 },
    { 0x1afe000, 1296, 4880, 0, 0, 466096 },
    { 0x22b0800, 928, 9424, 10032, 0, 362592 },
    { 0x21b4000, 1312, 5600, 0, 0, 288336 },
    NO_SEQUENCE_BANK,
    { 0x24d3000, 2096, 2656, 8608, 10032, 634224 },
    NO_SEQUENCE_BANK,
    { 0x247e800, 912, 1744, 0, 0, 341488 },
    { 0x23b4800, 896, 10768, 0, 0, 365776 },
    { 0x2411000, 1040, 1280, 0, 0, 442672 },
    { 0x247e800, 912, 1744, 0, 0, 341488 },
    { 0x21fc800, 1712, 2080, 5936, 0, 725104 },
    { 0x23b4800, 896, 10768, 0, 0, 365776 },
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

#ifdef PC_PORT
#include "pc_text.h"
#include "source/snddtbl_registry.inc" // (the asset overlay's text patching)
#endif
