#include "source/fetbl.h"

// Equipment IDs in fountain rank order

short feTblH[59] = {
#include "source/fountain_armor_ranks.inc"
};

short feTblA[59] = {
#include "source/fountain_armor_ranks.inc"
};

short feTblG[59] = {
#include "source/fountain_armor_ranks.inc"
};

short feTblB[59] = {
#include "source/fountain_armor_ranks.inc"
};

short feTbl1[59] = {
#include "source/fountain_sequential_ranks.inc"
};

short feTbl2[59] = {
#include "source/fountain_sequential_ranks.inc"
};

short feTbl3[79] = {
#include "source/fountain_sequential_ranks.inc"
    59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78,
};

short feTbl4[59] = {
#include "source/fountain_sequential_ranks.inc"
};

short feTbl5[59] = {
#include "source/fountain_sequential_ranks.inc"
};

short feTbl6[59] = {
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 57, 51, 52, 53, 54, 55, 56, 58,
};

enum {
    FountainWeaponClasses = 6,
    FountainArmorSlots = 4,
};

short* feTbl[FountainWeaponClasses + FountainArmorSlots] = {
    feTbl1, feTbl2, feTbl3, feTbl4, feTbl5, feTbl6, feTblH, feTblA, feTblG, feTblB,
};

// ---- Vol. 1-3 tables (tools/gen_volume_tables.py: generated, edit the volN_ tables in mods) ----
extern int volumeNum;

short vol1_feTbl4[59] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
    24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
    36, 37, 38, 39, 40, 41, 42, 43, 45, 44, 46, 47,
    48, 49, 50, 51, 52, 55, 56, 57, 58, 53, 54,
};

short vol1_feTbl6[59] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
    24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
    36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
    48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58,
};

short* vol1_feTbl[FountainWeaponClasses + FountainArmorSlots] = {
    feTbl1, feTbl2, feTbl3, vol1_feTbl4, feTbl5, vol1_feTbl6, feTblH, feTblA, feTblG, feTblB,
};

// feTbl for the current volume (volumeNum): its own if it had one in retail, else the next one's.
decltype(&feTbl[0]) feTblVol()
{
    switch (volumeNum) {
    case 1:
        return vol1_feTbl;
    }
    return feTbl;
}

// ---- end of the Vol. 1-3 tables ----

#include "pc_text.h"
#include "source/fetbl_registry.inc" // (the asset overlay's text patching)
