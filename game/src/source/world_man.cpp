// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 986 after 26
#pragma name_counter 1320 after 348
#pragma name_counter 1727 after 724
#pragma name_counter 900026 after 922
#pragma name_counter 1925 after 926
#pragma name_counter 2369 after 1341
#pragma name_counter 2566 after 1486
#pragma name_counter 2679 after 1597
#pragma name_counter 3174 after 2068
#pragma name_counter 3299 after 2136
#pragma name_counter 3512 after 2320
#pragma name_counter 4103 after 2892
#pragma name_counter 4154 after 2939
#pragma name_counter 4396 after 3152
#include "source/world_man.h"

#include "source/eventarea.h"
#include "source/area01.h"
#include "source/area02.h"
#include "source/area03.h"
#include "source/area04.h"
#include "source/area05.h"
#include "source/area06.h"
#include "source/area07.h"
#include "source/areab0.h"
#include "source/areabk0.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/filelib.h"
#include "source/mother.h"
#include "source/roottown.h"
#include "source/town01.h"
#include "source/town02.h"
#include "source/town03.h"
#include "source/town04.h"
#include "source/town05.h"
#include "source/vector.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/shadow.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "cchalt.h"
#include "string.h"

struct EVENTAREACCS {
    int code;
    char* ccsname;
};
struct FIELD_INFO {
    char* ccsname;
    char* backname;
    char bgmax;
};
extern EVENTAREACCS eventAreaCCS[20];
extern FIELD_INFO FIELDINFO[11], FIELDINFO2[11];

// 0xFF keeps the rolled value; dungeonSize uses 0
WORDPARAM word_a1[] = {
    { "Bursting", 0, 900, 0xFF, 0, 0xFF, 0xFF, 1, 1, 0xFF, 0xFF, 0xFF },
    { "Hidden", 1, 900, 0xFF, 0, 0xFF, 0xFF, 0, 1, 0xFF, 0xFF, 0xFF },
    { "Expansive", 2, 900, 0xFF, 0, 0xFF, 0xFF, 1, 2, 0xFF, 0xFF, 0xFF },
    { "Boundless", 3, 900, 0xFF, 0, 0xFF, 0xFF, 2, 2, 0xFF, 0xFF, 0xFF },
    { "Closed", 4, 900, 0xFF, 0, 0xFF, 0xFF, 1, 3, 0xFF, 0xFF, 0xFF },
    { "Quiet", 5, 900, 0xFF, 0, 0xFF, 0xFF, 0, 3, 0xFF, 0xFF, 0xFF },
    { "Plenteous", 6, 900, 0xFF, 0, 0xFF, 0xFF, 2, 3, 0xFF, 0xFF, 0xFF },
    { "Collapsed", 7, 900, 0xFF, 0, 0xFF, 0xFF, 1, 4, 0xFF, 0xFF, 0xFF },
    { "Cursed", 8, 900, 0xFF, 0, 0xFF, 0xFF, 0, 4, 0xFF, 0xFF, 0xFF },
    { "Buried", 9, 900, 0xFF, 0, 0xFF, 0xFF, 2, 4, 0xFF, 0xFF, 0xFF },
    { "Lonely", 10, 900, 0xFF, 0, 0xFF, 0xFF, 0, 5, 0xFF, 0xFF, 0xFF },
    { "Great", 11, 900, 0xFF, 0, 0xFF, 0xFF, 1, 5, 0xFF, 0xFF, 0xFF },
    { "Chosen", 12, 900, 0xFF, 0, 0xFF, 0xFF, 2, 5, 0xFF, 0xFF, 0xFF },
    { "Discovered", 116, 300, 0xFF, 0, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Indiscreet", 117, 300, 0xFF, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Putrid", 118, 300, 0xFF, 0, 2, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Hideous", 119, 300, 0xFF, 0, 3, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Soft", 120, 300, 0xFF, 0, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Beautiful", 121, 300, 0xFF, 0, 5, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Raging", 122, 300, 0xFF, 0, 6, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Noisy", 123, 300, 0xFF, 0, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Dog Dancing", 124, 300, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Rejecting", 125, 300, 0xFF, 0, 5, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sleepy", 126, 300, 0xFF, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sinking", 127, 300, 0xFF, 0, 1, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Greedy", 128, 300, 0xFF, 0, 2, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Voluptuous", 129, 300, 0xFF, 0, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Detestable", 130, 300, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Chronicling ", 131, 999, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_b1[] = {
    { "Passed Over", 13, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, -10, -10, 0xFF }, { "Forbidden", 14, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, -8, -8, 0xFF },
    { "Haunted", 15, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, -6, -6, 0xFF },       { "Corrupted", 16, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, -4, -4, 0xFF },
    { "Oblivious", 17, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, -2, -2, 0xFF },     { "Eternal", 18, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Smiling", 19, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2, 2, 0xFF },         { "Momentary", 20, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 4, 4, 0xFF },
    { "Despaired", 21, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 6, 6, 0xFF },       { "Pagan", 22, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 7, 7, 0xFF },
    { "Silent", 23, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 8, 8, 0xFF },          { "Distant", 24, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 9, 9, 0xFF },
    { "Hopeless", 25, 850, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 10, 10, 0xFF },      { "Primitive", 132, 250, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Gluttonous", 133, 250, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },     { "Hot-blooded", 134, 250, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Destroyer's", 135, 250, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },    { "Solitary", 136, 250, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Someone's", 137, 250, 5, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },      { "Her", 138, 250, 6, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Law's", 139, 250, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },          { "Talisman", 140, 250, 8, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Orange", 141, 250, 9, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },         { "Organ Market", 142, 250, 10, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Agonizing ", 143, 250, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },     { "Geothermal", 144, 250, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Golden", 145, 250, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },         { "Passionate", 296, 250, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
};

WORDPARAM word_c1[] = {
    { "Aqua Field", 26, 800, 10, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Holy Ground", 27, 800, 5, 0, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sea of Sand", 28, 800, 3, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Fort Walls", 29, 800, 7, 0, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Twin Hills", 30, 800, 10, 0, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "White Devil", 31, 800, 6, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Hypha", 32, 800, 9, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Spiral", 33, 800, 7, 0, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Paradise", 34, 800, 8, 0, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Fiery Sands", 35, 800, 2, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Great Seal", 36, 800, 0, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Fertile Land", 37, 800, 8, 0, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Nothingness", 38, 800, 7, 0, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Melody", 146, 200, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Remnant", 147, 200, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "March", 148, 200, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Giant", 149, 200, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Touchstone", 150, 200, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sunny Demon", 151, 200, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Messenger", 152, 200, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Scent", 153, 200, 0xFF, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "New Truth", 154, 200, 0xFF, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Gate", 155, 200, 0xFF, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Pilgrimage", 156, 200, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Scaffold", 157, 200, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Far Thunder", 158, 200, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Tri Pansy", 159, 200, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Treasure Gem", 160, 200, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_a2[] = {
    { "Soaring Sky", 39, 750, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, -10, 0xFF },   { "Dolorous", 40, 750, 0xFF, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, -4, 0xFF },
    { "Nameless", 41, 750, 0xFF, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, -3, 0xFF },       { "Resurrecting", 42, 750, 0xFF, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, -2, 0xFF },
    { "Merciless", 43, 750, 0xFF, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, -1, 0xFF },      { "Dying", 44, 750, 0xFF, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Dazzling", 45, 750, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2, 0xFF },        { "Blooming", 46, 750, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 4, 0xFF },
    { "Scattering ", 47, 750, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 6, 0xFF },     { "Pulsating", 48, 750, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 8, 0xFF },
    { "Stalking", 161, 300, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Bitter", 162, 300, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Barking", 163, 300, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },     { "Reckless", 164, 300, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Perceived ", 165, 300, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { "Generous", 166, 300, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Obedient", 167, 300, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Outpouring", 168, 300, 0xFF, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Capricious", 169, 300, 0xFF, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },  { "Predatory", 170, 300, 0xFF, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Entwined ", 171, 300, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },   { "Abrasive", 172, 300, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Lightless", 173, 300, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },   { "Shapeless", 174, 300, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Bottomless", 175, 300, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_b2[] = {
    { "Bounded", 49, 700, 0xFF, 0, 3, 0xFF, 0xFF, 0xFF, -10, 0xFF, 0xFF },   { "Evil Eyed", 50, 700, 0xFF, 0, 2, 0xFF, 0xFF, 0xFF, -8, 0xFF, 0xFF },
    { "Seeker's", 51, 700, 0xFF, 0, 1, 0xFF, 0xFF, 0xFF, -6, 0xFF, 0xFF },   { "Confused", 52, 700, 0xFF, 0, 3, 0xFF, 0xFF, 0xFF, -4, 0xFF, 0xFF },
    { "Grieving", 53, 700, 0xFF, 0, 0, 0xFF, 0xFF, 0xFF, -2, 0xFF, 0xFF },   { "Madness", 54, 700, 0xFF, 0, 4, 0xFF, 0xFF, 0xFF, 2, 0xFF, 0xFF },
    { "Sage's", 55, 700, 0xFF, 0, 4, 0xFF, 0xFF, 0xFF, 4, 0xFF, 0xFF },      { "Promised", 56, 700, 0xFF, 0, 7, 0xFF, 0xFF, 0xFF, 6, 0xFF, 0xFF },
    { "Fossil's", 57, 700, 0xFF, 0, 2, 0xFF, 0xFF, 0xFF, 8, 0xFF, 0xFF },    { "Worst", 58, 700, 0xFF, 0, 3, 0xFF, 0xFF, 0xFF, 10, 0xFF, 0xFF },
    { "Guffawing", 176, 250, 0xFF, 0, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },  { "Light Trap", 177, 250, 0xFF, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Soul", 178, 250, 0xFF, 0, 2, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },       { "Dusk", 179, 250, 0xFF, 0, 3, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Bemused", 180, 250, 0xFF, 0, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Astigmatic", 181, 250, 0xFF, 0, 5, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Fatal", 182, 250, 0xFF, 0, 6, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },      { "Unending", 183, 250, 0xFF, 0, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Survivor's", 184, 250, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { "Sacred ", 185, 250, 0xFF, 0, 5, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Miracle", 186, 250, 0xFF, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "His", 187, 250, 0xFF, 0, 1, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Ghostly", 188, 250, 0xFF, 0, 2, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Vengeful", 189, 250, 0xFF, 0, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Fantasy", 190, 250, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_c2[] = {
    { "Abyss", 297, 650, 0xFF, 0, 0xFF, 0xFF, 0xFF, 1, 0xFF, 0xFF, 0xFF },     { "Widow", 59, 650, 5, 0, 0xFF, 0xFF, 0xFF, 1, 0xFF, 0xFF, 0xFF },
    { "Prairie", 60, 650, 10, 0, 0xFF, 0xFF, 0xFF, 2, 0xFF, 0xFF, 0xFF },      { "Judgment", 61, 650, 2, 0, 0xFF, 0xFF, 0xFF, 2, 0xFF, 0xFF, 0xFF },
    { "Furnace", 62, 650, 0, 0, 0xFF, 0xFF, 0xFF, 2, 0xFF, 0xFF, 0xFF },       { "Haunted Land", 63, 650, 4, 0, 0xFF, 0xFF, 0xFF, 3, 0xFF, 0xFF, 0xFF },
    { "Arctic", 64, 650, 5, 0, 0xFF, 0xFF, 0xFF, 3, 0xFF, 0xFF, 0xFF },        { "Walkway", 65, 650, 10, 0, 0xFF, 0xFF, 0xFF, 4, 0xFF, 0xFF, 0xFF },
    { "Milestone", 66, 650, 3, 0, 0xFF, 0xFF, 0xFF, 4, 0xFF, 0xFF, 0xFF },     { "Core", 67, 650, 1, 0, 0xFF, 0xFF, 0xFF, 5, 0xFF, 0xFF, 0xFF },
    { "Dead Lands", 191, 200, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },   { "Limit", 192, 200, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Kaleidoscope", 193, 200, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 }, { "Impulse", 194, 200, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Feeling", 195, 200, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },      { "Corridor", 196, 200, 5, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Drift", 197, 200, 6, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },        { "Cat Market", 198, 200, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Sanctum", 199, 200, 8, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },      { "Footstep", 200, 200, 9, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Remains", 201, 200, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },      { "Cabbage", 202, 200, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Sand Trap", 203, 200, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },    { "Raw Ore ", 204, 200, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Mirror World", 205, 200, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 }, { "Wavemaster", 299, 910, 2, 0, 0xFF, 0xFF, 0xFF, 5, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_a3[] = {
    { "Chatting", 68, 600, 0xFF, 0, 3, 0xFF, 0xFF, 1, 0xFF, 6, 0xFF },      { "Tested", 69, 600, 0xFF, 0, 0, 0xFF, 0xFF, 2, 0xFF, 0xFF, 0xFF },
    { "Turbulent", 70, 600, 0xFF, 0, 4, 0xFF, 0xFF, 2, 0xFF, 6, 0xFF },     { "Rising", 71, 600, 0xFF, 0, 1, 0xFF, 0xFF, 3, 0xFF, 0xFF, 0xFF },
    { "Sorrowful", 72, 600, 0xFF, 0, 0, 0xFF, 0xFF, 3, 0xFF, 6, 0xFF },     { "Fleeting", 73, 600, 0xFF, 0, 7, 0xFF, 0xFF, 4, 0xFF, 2, 0xFF },
    { "Resonating", 74, 600, 0xFF, 0, 1, 0xFF, 0xFF, 5, 0xFF, 4, 0xFF },    { "Attracting", 206, 300, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Spun", 207, 300, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },      { "Lost", 208, 300, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Incessant", 209, 300, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 }, { "Seeding", 210, 300, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Clean", 211, 300, 5, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },     { "Solemn", 212, 300, 6, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Unusual", 213, 300, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },   { "Dripping", 214, 300, 8, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Ancient", 215, 300, 9, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },   { "Billowing", 216, 300, 10, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Jealous", 217, 300, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },   { "Mimic", 218, 300, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Corroded", 219, 300, 2, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 2 },  { "Cracked", 220, 300, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
};

WORDPARAM word_b3[] = {
    { "Snaring", 75, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 1, 0xFF, 1 },
    { "Quicksilver", 76, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 2, 0xFF, 0 },
    { "Distrusting", 77, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 3, 0xFF, 1 },
    { "Implacable", 78, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 4, 0xFF, 2 },
    { "Sweltering", 79, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 5, 0xFF, 1 },
    { "Fallow", 80, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 6, 0xFF, 0 },
    { "False", 81, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 7, 0xFF, 2 },
    { "Fated", 221, 250, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sea of Cloud", 222, 250, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Morphean", 223, 250, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Hard Roe", 224, 250, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Prejudiced", 225, 250, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Loose", 226, 250, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Lifeless", 227, 250, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sun Colored", 228, 250, 0xFF, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Your", 229, 250, 0xFF, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Relativistic", 230, 250, 0xFF, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Half-boiled", 231, 250, 0xFF, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Festive", 232, 250, 0xFF, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Gambler's", 233, 250, 0xFF, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Bloody", 234, 250, 0xFF, 9, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Windmill's", 235, 250, 0xFF, 10, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Truth's", 298, 550, 0xFF, 0, 0xFF, 0xFF, 0xFF, 5, 8, 0xFF, 1 },
    { "Betrayed", 300, 920, 5, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_c3[] = {
    { "Twins", 82, 500, 7, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },       { "Valkyrie", 83, 500, 4, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Ice Wall", 84, 500, 6, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Sipping Bug", 85, 500, 8, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Arena", 86, 500, 0, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },       { "Chaos", 87, 500, 9, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Grasslands", 88, 500, 10, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { "Neigh", 236, 200, 0xFF, 0, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "500 Lohan", 237, 200, 0xFF, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },     { "Trajectory", 238, 200, 0xFF, 0, 2, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Projection", 239, 200, 0xFF, 0, 3, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },    { "Alchemy", 240, 200, 0xFF, 0, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Crossroad", 241, 200, 0xFF, 0, 5, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },     { "Ringing Ears", 242, 200, 0xFF, 0, 6, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Hog's Run", 243, 200, 0xFF, 0, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },     { "Ebb and Flow", 244, 200, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Tragedy", 245, 200, 0xFF, 0, 5, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },       { "Ridgeline", 246, 200, 0xFF, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Clavicle", 247, 200, 0xFF, 0, 1, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },      { "Compass", 248, 200, 0xFF, 0, 2, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Battlefield", 249, 200, 0xFF, 0, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },   { "Whale", 250, 200, 0xFF, 0, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Virgin", 302, 500, 10, 0, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_a4[] = {
    { "Bigoted", 89, 450, 0xFF, 5, 0xFF, 2, 0xFF, 1, 0xFF, 0xFF, 1 },       { "Screaming", 90, 450, 0xFF, 5, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0 },
    { "Cruel", 91, 450, 0xFF, 6, 0xFF, 1, 0xFF, 2, 0xFF, 0xFF, 1 },         { "Splendid", 92, 450, 0xFF, 7, 0xFF, 1, 0xFF, 3, 0xFF, 0xFF, 2 },
    { "Dreaming", 93, 450, 0xFF, 7, 0xFF, 0, 0xFF, 3, 0xFF, 0xFF, 1 },      { "Muted", 94, 450, 0xFF, 7, 0xFF, 2, 0xFF, 3, 0xFF, 0xFF, 0 },
    { "Rotting", 95, 450, 0xFF, 7, 0xFF, 1, 0xFF, 3, 0xFF, 0xFF, 0xFF },    { "Graceful", 96, 450, 0xFF, 8, 0xFF, 2, 0xFF, 4, 0xFF, 0xFF, 1 },
    { "Reincarnated", 97, 450, 0xFF, 10, 0xFF, 0, 0xFF, 5, 0xFF, 0xFF, 2 }, { "Intimidating", 251, 300, 0xFF, 6, 0, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sickened", 252, 300, 0xFF, 7, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },  { "Plundered", 253, 300, 0xFF, 8, 2, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Excessive", 254, 300, 0xFF, 9, 3, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { "Strayed", 0xFF, 300, 0xFF, 10, 4, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Vaguely", 256, 300, 0xFF, 1, 5, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },   { "Secretive", 257, 300, 0xFF, 2, 6, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Sleepless", 258, 300, 0xFF, 3, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { "Mysterious", 259, 300, 0xFF, 4, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Writhing", 260, 300, 0xFF, 5, 5, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },  { "Unspeakable", 261, 300, 0xFF, 6, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Strange", 262, 300, 0xFF, 7, 1, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },   { "Unenduring", 263, 300, 0xFF, 8, 2, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Breezing", 264, 300, 0xFF, 9, 3, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },  { "Unmatched", 265, 300, 0xFF, 10, 4, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_b4[] = {
    { "Snowflake's", 98, 400, 6, 0, 4, 0xFF, 1, 0xFF, 5, 0xFF, 0xFF },
    { "Wind Sand's", 99, 400, 2, 0, 3, 0xFF, 2, 0xFF, 6, 0xFF, 0xFF },
    { "Vengeful", 100, 400, 0, 0, 0, 0xFF, 1, 0xFF, 7, 0xFF, 0xFF },
    { "Emerald", 101, 400, 4, 0, 2, 0xFF, 2, 0xFF, 8, 0xFF, 0xFF },
    { "Moonlit", 102, 400, 7, 0, 2, 0xFF, 0, 0xFF, 8, 0xFF, 0xFF },
    { "Starving", 103, 400, 3, 0, 0, 0xFF, 2, 0xFF, 8, 0xFF, 0xFF },
    { "Countless", 104, 400, 8, 0, 3, 0xFF, 2, 0xFF, 8, 0xFF, 0xFF },
    { "Tempting", 105, 400, 9, 0, 2, 0xFF, 2, 0xFF, 9, 0xFF, 0xFF },
    { "Purgatorial", 106, 400, 1, 0, 0, 0xFF, 1, 0xFF, 10, 0xFF, 0xFF },
    { "Imprisoned", 266, 250, 0xFF, 6, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Disgraced", 267, 250, 0xFF, 7, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Forest Green", 268, 250, 0xFF, 8, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Abyss'", 269, 250, 0xFF, 9, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Desperate", 270, 250, 0xFF, 10, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Farewell", 271, 250, 0xFF, 1, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Mythical", 272, 250, 0xFF, 2, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Satisfying", 273, 250, 0xFF, 3, 7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "My", 274, 250, 0xFF, 4, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Illusionary", 275, 250, 0xFF, 5, 5, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Bird Grammar", 276, 250, 0xFF, 6, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Reborn", 277, 250, 0xFF, 7, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Elusive", 278, 250, 0xFF, 8, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Traveler's", 279, 250, 0xFF, 9, 3, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Pseudo", 280, 250, 0xFF, 10, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Facing Mirrors", 303, 250, 0xFF, 10, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
    { "Beginning", 304, 400, 0xFF, 10, 4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORDPARAM word_c4[] = {
    { "Capsule", 107, 350, 0xFF, 9, 7, 0xFF, 0xFF, 1, 0xFF, 5, 0xFF },         { "Fate Castle", 108, 350, 0xFF, 8, 7, 0xFF, 0xFF, 1, 0xFF, 6, 0xFF },
    { "Scars", 109, 350, 0xFF, 7, 7, 0xFF, 0xFF, 1, 0xFF, 7, 0xFF },           { "Nobleman", 110, 350, 0xFF, 6, 7, 0xFF, 0xFF, 1, 0xFF, 8, 0xFF },
    { "Grave Stone", 111, 350, 0xFF, 5, 7, 0xFF, 0xFF, 1, 0xFF, 8, 0xFF },     { "Dry Sea", 112, 350, 0xFF, 4, 7, 0xFF, 0xFF, 1, 0xFF, 8, 0xFF },
    { "Sacrifice", 113, 350, 0xFF, 3, 7, 0xFF, 0xFF, 1, 0xFF, 8, 0xFF },       { "Fallen Angel", 114, 350, 0xFF, 2, 7, 0xFF, 0xFF, 1, 0xFF, 9, 0xFF },
    { "Altar", 115, 350, 0xFF, 1, 7, 0xFF, 0xFF, 1, 0xFF, 10, 0xFF },          { "Fort", 281, 250, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Stray Bull", 282, 250, 0xFF, 0, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2 },   { "Excavation", 283, 250, 0xFF, 0, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Duel", 284, 250, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 1 },         { "Secret Tower", 285, 250, 0xFF, 0, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Pure Defense", 286, 250, 0xFF, 0, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 }, { "Downy Growth", 287, 250, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Safe Haven", 288, 250, 0xFF, 0, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2 },   { "Lyric Poet", 289, 250, 0xFF, 0, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Code", 290, 250, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 1 },         { "Treasury", 291, 250, 0xFF, 0, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2 },
    { "Night Grass", 292, 250, 0xFF, 0, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 },  { "Crack", 293, 250, 0xFF, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 0xFF, 1 },
    { "Frontline", 294, 250, 0xFF, 0, 0xFF, 0, 0xFF, 0xFF, 0xFF, 0xFF, 2 },    { "Den", 295, 250, 0xFF, 0, 0xFF, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0 },
    { "Knights", 301, 930, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

WORLD_MAN* worldman = new WORLD_MAN;

// Indexed by dungeon size
DUNGEON_INFO dungeonData[] = {
    { 2, 5 }, { 2, 5 }, { 2, 7 }, { 3, 7 }, { 3, 9 }, { 4, 7 }, { 4, 9 }, { 4, 11 }, { 5, 7 }, { 5, 9 }, { 5, 11 },
};

EVENTAREA_INFO eventAreaInfo[] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 1, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 2, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 3, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 4, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 5, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 6, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 7, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 8, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 9, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 10, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 11, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 12, 0, 0, 0, 0, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 14, "Bursting", "Passed Over", "Aqua Field", 0, 0xFF, 0, 0, 0, 2, 10, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 15, "Hidden", "Forbidden", "Holy Ground", 0, 1, 5, 5, 1, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 17, "Expansive", "Haunted", "Sea of Sand", 0, 1, 11, 11, 0, 3, 3, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 18, "Boundless", "Corrupted", "Fort Walls", 0, 1, 43, 43, 0, 3, 7, 2, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 19, "Closed", "Oblivious", "Twin Hills", 0, 1, 56, 56, 0, 3, 10, 2, 1, { 12, 2, 0, 0, 0, 0, 0, 0 } },
    { 20, "Quiet", "Eternal", "White Devil", 1, 1, 0, 0, 0, 3, 5, 2, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 21, "Plenteous", "Smiling", "Hypha", 0, 1, 84, 84, 0, 2, 9, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 22, "Collapsed", "Momentary", "Spiral", 1, 1, 22, 22, 0, 3, 7, 2, 1, { 13, 1, 0, 2, 0, 0, 0, 0 } },
    { 23, "Cursed", "Despaired", "Paradise", 1, 1, 38, 38, 0, 3, 8, 3, 1, { 16, 1, 0, 3, 1, 2, 0, 0 } },
    { 24, "Buried", "Pagan", "Fiery Sands", 0, 1, 116, 116, 0, 2, 3, 1, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 25, "Lonely", "Silent", "Great Seal", 0, 1, 123, 123, 0, 3, 6, 0, 1, { 14, 1, 1, 4, 2, 1, 0, 0 } },
    { 26, "Great", "Distant", "Fertile Land", 1, 1, 72, 72, 0, 2, 8, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 27, "Chosen", "Hopeless", "Nothingness", 1, 1, 104, 104, 0, 3, 7, 2, 1, { 15, 1, 0, 1, 1, 4, 2, 1 } },
    { 16, "Hideous", "Someone's", "Giant", 0, 1, 105, 105, 1, 2, 0xFF, 0xFF, 1, { 19, 1, 0, 0, 0, 0, 0, 0 } },
    { 28, "Detestable", "Golden", "Sunny Demon", 0, 3, 0, 0, 0, 2, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 29, "Discovered", "Primitive", "Touchstone", 0, 1, 0, 0, 0, 2, 2, 1, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 30, "Indiscreet", "Gluttonous", "Pilgrimage", 0, 1, 22, 22, 0, 2, 7, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 31, "Putrid", "Hot-blooded", "Scaffold", 0, 1, 96, 96, 0, 2, 9, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 32, "Hideous", "Destroyer's", "Far Thunder", 0, 1, 66, 66, 0, 2, 1, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 33, "Soft", "Solitary", "Tri Pansy", 1, 1, 6, 6, 0, 2, 4, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 34, "Beautiful", "Someone's", "Treasure Gem", 1, 1, 19, 19, 0, 2, 10, 1, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 35, "Raging", "Passionate", "Melody", 0, 1, 43, 43, 0, 2, 0, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 36, "Voluptuous", "Her", "Remnant", 0, 1, 11, 16, 0, 2, 0, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 37, "Hideous", "Organ Market", "Scaffold", 0, 1, 84, 89, 0, 2, 9, 2, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 38, "Dog Dancing", "Passionate", "Tri Pansy", 1, 1, 22, 27, 0, 2, 7, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 39, "Detestable", "Golden", "Messenger", 0, 3, 23, 0, 0, 2, 3, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 40, "Detestable", "Golden", "Scent", 0, 3, 56, 0, 0, 2, 6, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 41, "Detestable", "Golden", "New Truth", 0, 3, 85, 0, 0, 2, 7, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 42, "Detestable", "Golden", "Gate", 0, 3, 125, 0, 0, 2, 9, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 43, "Soaring Sky", "Bounded", "Abyss", 1, 1, 0, 0, 1, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 44, "Dolorous", "Evil Eyed", "Widow", 2, 1, 0, 0, 0, 3, 5, 2, 1, { 15, 1, 0, 0, 0, 0, 0, 0 } },
    { 45, "Nameless", "Seeker's", "Prairie", 2, 1, 6, 6, 0, 3, 10, 0, 1, { 1, 2, 0, 0, 0, 0, 0, 0 } },
    { 46, "Resurrecting", "Confused", "Judgment", 2, 1, 24, 24, 0, 3, 2, 1, 1, { 12, 2, 3, 1, 4, 1, 0, 0 } },
    { 47, "Merciless", "Grieving", "Furnace", 2, 1, 42, 42, 0, 3, 0, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 48, "Dying", "Madness", "Haunted Land", 2, 1, 60, 60, 0, 3, 4, 0, 1, { 13, 1, 1, 2, 3, 1, 5, 1 } },
    { 49, "Dazzling", "Sage's", "Arctic", 2, 1, 89, 89, 0, 2, 5, 2, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 50, "Blooming", "Promised", "Walkway", 2, 1, 101, 101, 0, 3, 10, 0, 1, { 3, 2, 4, 3, 5, 2, 0, 0 } },
    { 51, "Scattering ", "Fossil's", "Milestone", 2, 1, 107, 107, 0, 3, 3, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 52, "Pulsating", "Worst", "Core", 2, 1, 119, 119, 0, 3, 1, 3, 1, { 14, 1, 16, 1, 4, 3, 5, 3 } },
    { 53, "Detestable", "Vengeful", "Sunny Demon", 2, 3, 0, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 54, "Detestable", "Vengeful", "Messenger", 2, 3, 20, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 55, "Detestable", "Vengeful", "Scent", 2, 3, 42, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 56, "Detestable", "Vengeful", "New Truth", 2, 3, 60, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 57, "Detestable", "Vengeful", "Gate", 2, 3, 89, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 58, "Lightless", "Distant", "Dead Lands", 2, 1, 18, 18, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 59, "Stalking", "Silent", "Footstep", 2, 1, 48, 48, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 60, "Collapsed", "Pagan", "Remains", 2, 1, 12, 12, 0, 2, 7, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 61, "Shapeless", "Haunted", "Holy Ground", 2, 1, 54, 54, 0, 2, 8, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 62, "Quiet", "Oblivious", "Cabbage", 2, 1, 30, 30, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 63, "Bitter", "Hot-blooded", "Sand Trap", 2, 1, 72, 72, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 64, "Bottomless", "Hopeless", "Footstep", 2, 1, 66, 66, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 65, "Bottomless", "Guffawing", "Raw Ore ", 2, 1, 36, 36, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 66, "Bitter", "Fantasy", "Mirror World", 1, 1, 118, 118, 1, 2, 0xFF, 0xFF, 1, { 20, 1, 0, 0, 0, 0, 0, 0 } },
    { 68, "Capricious", "Unending", "Corridor", 2, 1, 57, 57, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 69, "Bottomless", "Soul", "Kaleidoscope", 2, 1, 95, 95, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 70, "Lightless", "Sacred ", "Remains", 2, 1, 113, 113, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 120, "Rejecting", "Oblivious", "Wavemaster", 1, 1, 47, 119, 0, 2, 10, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 13, "Pulsating", "Truth's", "Core", 2, 0, 0, 0, 1, 3, 10, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 67, "Bitter", "Fantasy", "Mirror World", 1, 1, 85, 85, 1, 2, 0xFF, 0xFF, 1, { 20, 1, 0, 0, 0, 0, 0, 0 } },
    { 71, "Chatting", "Snaring", "Twins", 3, 1, 0, 0, 0, 3, 7, 2, 1, { 4, 2, 0, 0, 0, 0, 0, 0 } },
    { 72, "Tested", "Quicksilver", "Valkyrie", 3, 1, 9, 15, 0, 3, 4, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 73, "Turbulent", "Distrusting", "Ice Wall", 3, 1, 18, 35, 0, 3, 6, 0, 1, { 14, 3, 6, 1, 7, 1, 0, 0 } },
    { 74, "Rising", "Implacable", "Sipping Bug", 3, 1, 33, 60, 0, 3, 8, 3, 1, { 15, 1, 7, 2, 8, 2, 0, 0 } },
    { 75, "Sorrowful", "Sweltering", "Arena", 3, 1, 51, 75, 0, 3, 0, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 76, "Fleeting", "Fallow", "Chaos", 3, 1, 63, 85, 0, 3, 9, 0, 1, { 6, 1, 7, 2, 8, 2, 16, 1 } },
    { 77, "Resonating", "False", "Grasslands", 3, 1, 57, 95, 0, 3, 10, 0, 1, { 6, 1, 7, 3, 8, 1, 17, 1 } },
    { 78, "Detestable", "Gambler's", "Sunny Demon", 3, 3, 0, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 79, "Detestable", "Gambler's", "Messenger", 3, 3, 9, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 80, "Detestable", "Gambler's", "Scent", 3, 3, 18, 0, 0, 2, 6, 3, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 81, "Detestable", "Gambler's", "New Truth", 3, 3, 33, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 82, "Detestable", "Gambler's", "Gate", 3, 3, 51, 0, 0, 2, 0xFF, 0xFF, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 83, "Attracting", "Fated", "Ebb and Flow", 3, 1, 3, 15, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 84, "Spun", "Bloody", "Tragedy", 3, 1, 21, 15, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 85, "Expansive", "Corrupted", "Ridgeline", 3, 1, 39, 25, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 86, "Dying", "Windmill's", "Neigh", 3, 1, 42, 25, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 87, "Dolorous", "Promised", "Clavicle", 3, 1, 27, 35, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 88, "Soaring Sky", "Madness", "Compass", 3, 1, 33, 35, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 89, "Dying", "Grieving", "Battlefield", 3, 1, 45, 45, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 90, "Cracked", "Worst", "Milestone", 3, 1, 15, 45, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 91, "Pulsating", "Sea of Cloud", "Whale", 2, 1, 78, 55, 1, 2, 0xFF, 0xFF, 0, { 21, 1, 0, 0, 0, 0, 0, 0 } },
    { 92, "Noisy", "Sacred ", "Ringing Ears", 3, 1, 71, 55, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 93, "Unusual", "Ghostly", "Remnant", 3, 1, 77, 65, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 94, "Howling", "Hot-blooded", "500 Lohan", 3, 1, 83, 65, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 95, "Ancient", "Destroyer's", "Battlefield", 3, 1, 89, 75, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 96, "Greedy", "Gambler's", "Drift", 3, 1, 95, 75, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 97, "Tested", "Morphean", "Alchemy", 3, 1, 101, 85, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 98, "Entwined ", "Prejudiced", "Chaos", 3, 1, 107, 95, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 99, "Abrasive", "False", "Tragedy", 3, 1, 113, 105, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 121, "Stalking", "Betrayed", "Nothingness", 2, 1, 81, 120, 0, 2, 5, 2, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 123, "Generous", "Bemused", "Virgin", 3, 1, 83, 65, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 100, "Bigoted", "Snowflake's", "Capsule", 4, 1, 10, 15, 0, 3, 6, 0, 1, { 2, 3, 4, 3, 7, 2, 8, 2 } },
    { 101, "Screaming", "Wind Sand's", "Fate Castle", 3, 1, 20, 35, 0, 3, 2, 1, 1, { 12, 1, 6, 3, 7, 2, 9, 2 } },
    { 102, "Cruel", "Vengeful", "Scars", 4, 1, 30, 45, 0, 3, 0, 3, 1, { 12, 1, 6, 2, 7, 2, 9, 2 } },
    { 103, "Splendid", "Emerald", "Nobleman", 4, 1, 40, 55, 0, 3, 4, 0, 1, { 0, 3, 4, 3, 8, 3, 10, 3 } },
    { 104, "Dreaming", "Moonlit", "Grave Stone", 4, 1, 50, 65, 0, 3, 7, 2, 1, { 1, 3, 5, 3, 9, 3, 10, 3 } },
    { 105, "Muted", "Starving", "Dry Sea", 4, 1, 60, 75, 0, 3, 3, 0, 1, { 2, 3, 6, 3, 9, 3, 11, 3 } },
    { 106, "Rotting", "Countless", "Sacrifice", 4, 1, 70, 85, 0, 3, 8, 3, 1, { 3, 3, 7, 3, 9, 3, 10, 3 } },
    { 107, "Graceful", "Tempting", "Fallen Angel", 3, 1, 80, 95, 0, 3, 9, 0, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 108, "Reincarnated", "Purgatorial", "Altar", 0, 1, 110, 110, 0, 3, 1, 3, 1, { 22, 1, 23, 1, 24, 1, 25, 1 } },
    { 109, "Detestable", "Elusive", "Sunny Demon", 4, 3, 0, 0, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 110, "Detestable", "Elusive", "Messenger", 4, 3, 0, 0, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 111, "Detestable", "Elusive", "Scent", 4, 3, 0, 0, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 112, "Detestable", "Elusive", "New Truth", 4, 3, 0, 0, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 113, "Detestable", "Elusive", "Gate", 4, 3, 0, 0, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 114, "Breezing", "Sage's", "Walkway", 3, 1, 45, 45, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 115, "Collapsed", "Traveler's", "Fort", 4, 1, 55, 55, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 116, "Nameless", "Pseudo", "Sea of Sand", 3, 1, 65, 65, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 117, "Unmatched", "Worst", "Abyss", 3, 1, 75, 75, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 118, "Sickened", "Imprisoned", "Fallen Angel", 4, 1, 100, 100, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 119, "Reincarnated", "Elusive", "Lyric Poet", 4, 1, 110, 110, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 122, "Obedient", "Someone's", "Knights", 4, 1, 110, 110, 0, 2, 1, 3, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 124, "Raging", "Facing Mirrors", "Virgin", 4, 1, 83, 65, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
    { 125, "Hidden", "Beginning", "Holy Ground", 4, 1, 117, 117, 0, 2, 0xFF, 0xFF, 1, { 0, 0, 0, 0, 0, 0, 0, 0 } },
};

EVENTAREACCS eventAreaCCS[] = {
    { 0, 0 },
    { 1, "se1_5.ccs" },
    { 2, "se2_3.ccs" },
    { 3, "se2_4.ccs" },
    { 4, "se3_2.ccs" },
    { 5, "se3_4.ccs" },
    { 6, "se4_3.ccs" },
    { 7, "se4_5.ccs" },
    { 8, "se4_7.ccs" },
    { 9, "se1_6.ccs" },
    { 10, "se1_6.ccs" },
    { 11, "se1_6.ccs" },
    { 12, "se1_6.ccs" },
    { 15, "se1_2.ccs" },
    { 16, "se1_7_1.ccs" },
    { 43, "se2_1.ccs" },
    { 66, "se2_6.ccs" },
    { 13, "se1_1.ccs" },
    { 67, "se2_6.ccs" },
    { 91, "se3_5_1.ccs" },
};

FIELD_INFO FIELDINFO[] = {
    { "FIELD_A.CCS", "BG_A?.CCS", 4 }, { "FIELD_B.CCS", "BG_B?.CCS", 4 }, { "FIELD_C.CCS", "BG_C?.CCS", 4 }, { "FIELD_D.CCS", "BG_D?.CCS", 4 },
    { "FIELD_P.CCS", "BG_P?.CCS", 8 }, { "FIELD_G.CCS", "BG_G?.CCS", 6 }, { "FIELD_H.CCS", "BG_H?.CCS", 6 }, { "FIELD_I.CCS", "BG_I?.CCS", 8 },
    { "FIELD_K.CCS", "BG_K?.CCS", 8 }, { "FIELD_M.CCS", "BG_M?.CCS", 8 }, { "FIELD_P.CCS", "BG_P?.CCS", 8 },
};

FIELD_INFO FIELDINFO2[] = {
    { "FIELD_A1.CCS", "BG_A1_?", 4 }, { "FIELD_B1.CCS", "BG_B1_?", 4 }, { "FIELD_C1.CCS", "BG_C1_?", 4 }, { "FIELD_D1.CCS", "BG_D1_?", 4 },
    { "FIELD_P1.CCS", "BG_P1_?", 8 }, { "FIELD_G1.CCS", "BG_G1_?", 6 }, { "FIELD_H1.CCS", "BG_H1_?", 6 }, { "FIELD_I1.CCS", "BG_I1_?", 8 },
    { "FIELD_K1.CCS", "BG_K1_?", 8 }, { "FIELD_M1.CCS", "BG_M1_?", 8 }, { "FIELD_P1.CCS", "BG_P1_?", 8 },
};

char* DungeonName[] = {
    "sd1.ccs", "sd1", "sd2.ccs", "sd2", "sd3.ccs", "sd3", "sd5.ccs", "sd5", "sd6.ccs", "sd6",
    "sd7.ccs", "sd7", "sd8.ccs", "sd8", "sda.ccs", "sda", "sd4.ccs", "sd4", "sd9.ccs", "sd9",
};

char* DungeonName2[] = {
    "sd1a.ccs", "sd1a", "sd2a.ccs", "sd2a", "sd3a.ccs", "sd3a", "sd5a.ccs", "sd5a", "sd6a.ccs", "sd6a",
    "sd7a.ccs", "sd7a", "sd8a.ccs", "sd8a", "sdaa.ccs", "sdaa", "sd4a.ccs", "sd4a", "sd4a.ccs", "sd4a",
};

char* TownCCS[] = {
    "town01.ccs", "town02.ccs", "town03.ccs", "town04.ccs", "town05.ccs",
};

char* TownDCCS[] = {
    "town01d.ccs", "town02d.ccs", "town03d.ccs", "town04d.ccs", "town05.ccs",
};

char* tobjName[] = {
    "t1.ccs", "t2.ccs", "se3_5wh1", "t4.ccs", "t5.ccs",
};

unsigned int seed = 13;
int randcnt;

// Drives all field and dungeon generation
unsigned int fieldrand(unsigned int range)
{
    randcnt++;
    seed = (seed * 109 + 1021) % 0xFFFFFFFE;
    return seed % range;
}

// FAKEMATCH
static int DroppedCount()
{
    return ccSys->count;
}

void MoveTexture(MOVETEX* tex, ccStream* ccs)
{
    ccMaterial* mat;
    float dt = PC_ActiveDt();

    tex->u += tex->u_step * dt;
    tex->v += tex->v_step * dt;
    if (tex->u > 1.0f) {
        tex->u = PC_WrapUV(tex->u);
    }
    if (tex->v > 1.0f) {
        tex->v = PC_WrapUV(tex->v);
    }

    mat = (ccMaterial*)ccs->GetSubstAdrsF(tex->matname, 0);

    mat->u = Ftoi12(tex->u) - mat->chunk->cropU;
    mat->v = Ftoi12(tex->v) - mat->chunk->cropV;
}

WORLD_MAN::WORLD_MAN()
{
    int i;

    flag = 0;
    roottown = 0;
    world = 0;
    eventmap = 0;

    for (i = 0; i < 4; entryFlag[i++] = 0) {
    }
    for (i = 0; i < 3; dungeon[i++] = 0) {
    }

    bgnum = 0;
    GateNum = 0;
    fieldtype = 0;

    shadow = 0;
    shadow2 = 0;
#ifdef PC_PORT
    mapLayer = 0;
#endif
    dof = new ccBufferSampling;










    dof->SetShade(0, 896, 0, 8, 7, 3000.0f, 0x48808080);

    dof2 = new ccBufferSampling;

    dof2->SetShade(0, 896, 0, 7, 6, 6000.0f, 0x48808080);






    dungeonType[0] = 0;
    dungeonType[1] = 0;
    dungeonType[2] = 0;

    wordparam = new WORDPARAM;

    memset(wordparam, 0, sizeof(WORDPARAM));

    transMode = 0;
}

void WORLD_MAN::Quit()
{
    int i;



    for (i = 0; i < 10; i++) {
        delete bgLayer[i];
        bgLayer[i] = 0;
    }

    delete objLayer;
    objLayer = 0;
    delete obj2Layer;
    obj2Layer = 0;
    delete floorLayer;
    floorLayer = 0;
    delete effLayer;
    effLayer = 0;
    delete charLayer;
    charLayer = 0;
    delete refLayer;
    refLayer = 0;

    if (shadow) {
        delete shadow;
        shadow = 0;
    }
    if (shadow2) {
        delete shadow2;
        shadow2 = 0;
    }


    switch (game->GetArea()) {
    case 0:

        if (roottown) {
            switch (roottown->townCode) {
            case 0:
                delete (ROOTTOWN01*)roottown;
                break;
            case 1:
                delete (ROOTTOWN02*)roottown;
                break;
            case 2:
                delete (ROOTTOWN03*)roottown;
                break;
            case 3:
                delete (ROOTTOWN04*)roottown;
                break;
            case 4:
                delete (ROOTTOWN05*)roottown;
                break;
            }
        }

        roottown = 0;
        delete world;
        world = 0;
        DeleteEvent();
        eventmap = 0;
        for (i = 0; i < 3; i++) {
            delete dungeon[i];
            dungeon[i] = 0;
        }
        break;
    case 1:
        if (roottown) {
            switch (roottown->townCode) {
            case 0:
                delete (ROOTTOWN01*)roottown;
                break;
            case 1:
                delete (ROOTTOWN02*)roottown;
                break;
            case 2:
                delete (ROOTTOWN03*)roottown;
                break;
            case 3:
                delete (ROOTTOWN04*)roottown;
                break;
            case 4:
                delete (ROOTTOWN05*)roottown;
                break;
            }
        }

        roottown = 0;
        if (eventAreaNumber != 15) {
            DeleteEvent();
            eventmap = 0;
        }
        for (i = 0; i < 3; i++) {
            delete dungeon[i];
            dungeon[i] = 0;
        }
        break;
    case 2:
        if (world) {
            delete world;
        }
        world = 0;
        DeleteEvent();
        eventmap = 0;

        if (roottown) {
            switch (roottown->townCode) {
            case 0:
                delete (ROOTTOWN01*)roottown;
                break;
            case 1:
                delete (ROOTTOWN02*)roottown;
                break;
            case 2:
                delete (ROOTTOWN03*)roottown;
                break;
            case 3:
                delete (ROOTTOWN04*)roottown;
                break;
            case 4:
                delete (ROOTTOWN05*)roottown;
                break;
            }
        }
        roottown = 0;

        if (!game->CompDungeon()) {
            delete dungeon[game->GetDungeonPrev()];
            dungeon[game->GetDungeonPrev()] = 0;
        }

        break;
    default:
        if (roottown) {
            switch (roottown->townCode) {
            case 0:
                delete (ROOTTOWN01*)roottown;
                break;
            case 1:
                delete (ROOTTOWN02*)roottown;
                break;
            case 2:
                delete (ROOTTOWN03*)roottown;
                break;
            case 3:
                delete (ROOTTOWN04*)roottown;
                break;
            case 4:
                delete (ROOTTOWN05*)roottown;
                break;
            }
        }
        roottown = 0;
        delete world;
        world = 0;
        DeleteEvent();
        eventmap = 0;
        for (i = 0; i < 3; i++) {
            delete dungeon[i];
            dungeon[i] = 0;
        }
        break;
    }
}

void WORLD_MAN::Init()
{
    int err;

    mirageFlag = 0;














    warpFlag = 0;

    hackFlag = 2;

    prevFlag = 0;

    eventAreaNumber = 0;

    townMapMode = 0;
    fieldMapMode = 0;
    dungeonMapMode = 0;

    position[0] = 0.0f;
    position[1] = 0.0f;
    position[2] = 0.0f;
    position[3] = 0.0f;

    seed = ccSys->count;
    for (;;) {

        SimGenerateCode(
            word_a1[fieldrand(sizeof(word_a1) / sizeof(WORDPARAM))].ID,
            word_b1[fieldrand(sizeof(word_b1) / sizeof(WORDPARAM))].ID,
            word_c1[fieldrand(sizeof(word_c1) / sizeof(WORDPARAM))].ID
        );
        err = ccCheckEventAreaNum(A, B, C);
        if (err) {
            seed++;
            continue;
        }
        if (fieldtype != 4) {
            break;
        }
    }
    if (game->GetField()) {
        eventAreaNumber = game->GetField();
        SetABC();
    }
    randcnt = 0;

    SetDungeonTypeFromField();
}

static inline EVENTAREA_INFO* FindEventAreaInfo(int field)
{
    for (unsigned int i = 0; i < sizeof(eventAreaInfo) / sizeof(EVENTAREA_INFO); i++) {
        if (field == eventAreaInfo[i].code) {
            return &eventAreaInfo[i];
        }
    }

    return 0;
}

int WORLD_MAN::IsProtectArea()
{
    EVENTAREA_INFO* info;

    info = FindEventAreaInfo(eventAreaNumber);

    if (eventAreaNumber == 0) {
        return 0;
    }
    if (!info) {
        return 0;
    }
    if (info->protect[1] == 0) {
        return 0;
    }

    return 1;
}

void WORLD_MAN::SetDungeonTypeFromField()
{
    EVENTAREA_INFO* info;

    info = FindEventAreaInfo(eventAreaNumber);




    if (eventAreaNumber == 0) {
        switch (fieldtype) {
        case 0:
            dungeonType[0] = 2;
            break;
        case 1:
            dungeonType[0] = 1;
            break;
        case 2:
        case 3:
            dungeonType[0] = 3;
            break;
        case 4:
            dungeonType[0] = 8;
            dungeonType[1] = 2;
            break;
        case 5:
        case 6:
            dungeonType[0] = 1;
            break;
        case 7:
            dungeonType[0] = 0;
            break;
        case 8:
            dungeonType[0] = 3;
            break;
        case 9:
            dungeonType[0] = 2;
            break;
        case 10:
            dungeonType[0] = 0;
            break;
        default:
            dungeonType[0] = 0;
            break;
        }
    }
    else {
        switch (eventAreaNumber) {
        case -1:
            break;
        case 21:
            dungeonType[0] = 6;
            break;
        case 18:
            dungeonType[0] = 4;
            break;
        case 16:
        case 91:
            dungeonType[0] = 7;
            break;
        case 66:
            dungeonType[0] = 5;
            break;
        case 120:
            dungeonType[0] = 3;
            break;
        default:
            switch (fieldtype) {
            case 0:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 6;
                }
                else {
                    dungeonType[0] = 2;
                }
                break;
            case 1:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 5;
                }
                else {
                    dungeonType[0] = 1;
                }
                break;
            case 9:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 6;
                }
                else {
                    dungeonType[0] = 2;
                }
                break;
            case 2:
            case 3:
            case 8:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 7;
                }
                else {
                    dungeonType[0] = 3;
                }
                break;
            case 4:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 9;
                }
                else {
                    dungeonType[0] = 8;
                }
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[1] = 6;
                }
                else {
                    dungeonType[1] = 2;
                }
                break;
            case 5:
            case 6:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 5;
                }
                else {
                    dungeonType[0] = 1;
                }
                break;
            case 7:
            case 10:
                if (info->flag == 3 || saveData->crisis) {
                    dungeonType[0] = 4;
                }
                else {
                    dungeonType[0] = 0;
                }
                break;
            default:
                dungeonType[0] = 4;
                break;
            }
            break;
        }
    }
}

EVENTAREA_INFO* WORLD_MAN::GetEventAreaInfo()
{
    return FindEventAreaInfo(eventAreaNumber);
}

EVENTAREA_INFO* WORLD_MAN::GetEventAreaInfo(int n)
{
    return FindEventAreaInfo(n);
}

static inline EVENTAREACCS* FindEventAreaCCS(int code)
{
    for (unsigned int i = 0; i < sizeof(eventAreaCCS) / sizeof(EVENTAREACCS); i++) {
        if (code == eventAreaCCS[i].code) {
            return &eventAreaCCS[i];
        }
    }

    return 0;
}

void WORLD_MAN::RequestCCS(int f)
{
    EVENTAREA_INFO* info;
    EVENTAREACCS* evarea;



    ccAddFileListName(0, "xallow0.ccs");

    switch (f) {
    case 0:

        if (saveData->crisis) {
            ccAddFileListName(15, TownDCCS[game->GetTown()]);
        }
        else {
            ccAddFileListName(15, TownCCS[game->GetTown()]);
        }




        switch (game->GetTown()) {
        case 0:
            ccAddFileListName(15, "WAT1.CCS");
            break;
        case 1:
        case 4:
            ccAddFileListName(15, "town_z.CCS");
            break;
        case 3:
            ccAddFileListName(15, "town_z.CCS");
            break;
        }

        break;
    case 1:
        eventAreaNumber = game->GetField();
        info = FindEventAreaInfo(eventAreaNumber);

        if (game->GetField()) {

            if (info->model == 0) {
                if (info->flag == 3 || saveData->crisis) {

                    FIELDINFO2[fieldtype].backname[6] = bgnum + '1';

                    ccAddFileListName(16, FIELDINFO2[fieldtype].ccsname);
                    ccAddFileListName(16, FIELDINFO2[fieldtype].backname);
                }
                else {
                    ccAddFileListName(16, FIELDINFO[fieldtype].ccsname);

                    FIELDINFO[fieldtype].backname[4] = bgnum + '1';
                    ccAddFileListName(16, FIELDINFO[fieldtype].backname);
                }

                if (game->GetServer() == 0 || game->GetServer() == 1 || game->GetServer() == 2 || game->GetServer() == 3 || game->GetServer() == 4) {
                    ccAddFileListName(16, tobjName[game->GetServer()]);
                }
                ccAddFileListName(16, "field_eff.CCS");

                if (fieldtype == 0 || fieldtype == 1 || fieldtype == 2 || fieldtype == 3) {
                    ccAddFileListName(16, "sfzair1.CCS");
                }
            }
            else {
                evarea = FindEventAreaCCS(eventAreaNumber);
                ccAddFileListName(18, evarea->ccsname);

                if (eventAreaNumber == 8) {
                    ccAddFileListName(18, "se4_8.CCS");
                }
                if (eventAreaNumber == 12) {
                    ccAddFileListName(18, "se4_9.CCS");
                }
                ccAddFileListName(15, "town_z.CCS");
            }
        }
        else {
            if (worldman->hackFlag != 3) {
                ccAddFileListName(16, FIELDINFO[fieldtype].ccsname);
                FIELDINFO[fieldtype].backname[4] = bgnum + '1';
                ccAddFileListName(16, FIELDINFO[fieldtype].backname);
            }
            else {
                FIELDINFO2[fieldtype].backname[6] = bgnum + '1';
                ccAddFileListName(16, FIELDINFO2[fieldtype].ccsname);
                ccAddFileListName(16, FIELDINFO2[fieldtype].backname);
            }
            if (game->GetServer() == 0 || game->GetServer() == 1 || game->GetServer() == 2 || game->GetServer() == 3 || game->GetServer() == 4) {
                ccAddFileListName(16, tobjName[game->GetServer()]);
            }
            ccAddFileListName(16, "field_eff.CCS");

            if (fieldtype == 0 || fieldtype == 1 || fieldtype == 2 || fieldtype == 3) {
                ccAddFileListName(16, "sfzair1.CCS");
            }
        }
        break;
    case 2:


        SetDungeonTexClut();






        if (texType == 1) {
            ccAddFileListName(17, DungeonName2[dungeonType[game->GetDungeon()] * 2]);
        }
        else {
            ccAddFileListName(17, DungeonName[dungeonType[game->GetDungeon()] * 2]);
        }
        if (dungeonType[game->GetDungeon()] == 8 || dungeonType[game->GetDungeon()] == 9) {
            ccAddFileListName(16, "field_eff.CCS");
        }




        switch (eventAreaNumber) {
        case 16:
            ccAddFileListName(18, "se1_7_2.ccs");
            break;
        case 91:
            ccAddFileListName(18, "se3_5_2.ccs");
            break;
        case 23:
            ccAddFileListName(18, "se1_3.ccs");
            break;
        case 25:
            ccAddFileListName(18, "se1_4.ccs");
            break;
        case 71:
            ccAddFileListName(18, "se3_1.ccs");
            break;
        case 77:
            ccAddFileListName(18, "se3_3.ccs");
            break;
        case 101:
            ccAddFileListName(18, "se4_2.ccs");
            break;
        case 48:



            if (game->GetDungeon() == 1) {
                ccAddFileListName(18, "se2_2.ccs");
            }
            break;
        }
        break;
    }
}

void WORLD_MAN::RoomSelect(int floor, int block)
{
    unsigned int bgcol;

    bgcol = 0;
    ccSys->SetClearColor(bgcol);
    dungeon[game->GetDungeon()]->ClearRoom();
    dungeon[game->GetDungeon()]->SetRoom(floor, block);
    dungeon[game->GetDungeon()]->RoomSelect(position, floor, block);
    game->ChangeScene(-2, -2, -2, -2, floor, block);
}

void WORLD_MAN::Enter(float* pos)
{
    EVENTAREA_INFO* info;
    int n;
    warpFlag = 0;

    switch (flag) {
    case 0:
        break;
    case 1:




        eventAreaNumber = game->GetField();
        info = FindEventAreaInfo(eventAreaNumber);

        if (game->GetField()) {


            if (info->model == 1) {
                switch (eventAreaNumber) {
                case 15:
                    if (game->GetBlock() == 0 || game->GetBlock() == -1) {
                        ((EVENTAREA02*)eventmap)->ChangeBlock(1);
                        game->ChangeScene(-2, -2, -2, -2, -2, 1);
                    }
                    else {
                        ((EVENTAREA02*)eventmap)->ChangeBlock(0);
                        game->ChangeScene(-2, -2, -2, -2, -2, 0);
                    }
                    break;
                case 16:
                case 91:
                    if (game->GetBlock() == 0 || game->GetBlock() == -1) {
                        game->ChangeArea(2, 0);
                    }
                    else {
                        ((EVENTAREA07*)eventmap)->ChangeBlock(0);
                        game->ChangeScene(-2, -2, -2, -2, -2, 0);
                    }
                    break;
                case 66:
                    game->ChangeArea(2, 0);
                    break;
                case 67:
                    break;
                }
            }
            else {
                position[0] = 0.0f;
                position[1] = 0.0f;
                position[2] = 0.0f;
                position[3] = 0.0f;
                game->ChangeArea(2, 0);
            }
        }
        else {
            position[0] = 0.0f;
            position[1] = 0.0f;
            position[2] = 0.0f;
            position[3] = 0.0f;
            game->ChangeArea(2, 0);
        }
        break;
    case 2:



        n = dungeon[game->GetDungeon()]->GotoNextRoom(position, pos);

        if (n == -100) {
            break;
        }
        if (n != 15 && n != -1 && n != -255) {
            game->ChangeScene(-2, -2, -2, -2, -2, n);
        }
        else {
            if (n == 15) {

                if (game->GetFloor() == 0) {
                    if (fieldtype != 4) {
                        if (eventAreaNumber) {
                            game->ChangeArea(1, eventAreaNumber);
                        }
                        else {
                            game->ChangeArea(1, 0);
                        }
                    }
                    else {
                        entryFlag[game->GetDungeon() + 1] = 0;
                        game->ChangeScene(2, -2, -2, 0, 0, GetLastRoom());
                    }
                }
                else {
                    dungeon[game->GetDungeon()]->level--;
                    game->ChangeScene(2, -2, -2, -2, dungeon[game->GetDungeon()]->GetLevel(), dungeon[game->GetDungeon()]->GetDownRoom());
                }
            }
            else if (n == -1) {

                if (fieldtype != 4) {
                    dungeon[game->GetDungeon()]->level++;
                    game->ChangeScene(2, -2, -2, -2, dungeon[game->GetDungeon()]->GetLevel(), 0);
                }
                else {
                    switch (game->GetDungeon()) {
                    case 0:

                        entryFlag[game->GetDungeon() + 1] = 0;
                        lastRoom = game->GetBlock();
                        game->ChangeScene(2, -2, -2, 1, 0, 0);
                        break;
                    case 1:
                        dungeon[game->GetDungeon()]->level++;
                        game->ChangeScene(2, -2, -2, -2, dungeon[game->GetDungeon()]->GetLevel(), 0);
                        break;
                    }
                }
            }
            else if (n == -255) {
                switch (eventAreaNumber) {
                case 27:
                    game->ChangeArea(1, 1);
                    // Fall through
                case 46:
                    game->ChangeArea(1, 2);
                    break;
                case 73:
                    game->ChangeArea(1, 4);
                    break;
                case 47:



                    if (volumeNum == 2) {
                        game->ChangeArea(1, 9);
                    }
                    else {
                        game->ChangeArea(1, 10);
                    }
                    break;
                case 108:
                    game->ChangeArea(1, 9);
                    break;
                case 66:
                    game->ChangeArea(1, 67);
                    break;
                }
            }
        }
        break;
    }
}

void WORLD_MAN::GoField()
{

    switch (flag) {
    case 2:
        if (fieldtype == 4) {
            if (game->GetDungeon() == 1) {

                entryFlag[game->GetDungeon() + 1] = 0;
                game->ChangeScene(2, -2, -2, 0, 0, GetLastRoom());
            }
        }
        else {
            if (eventAreaNumber) {
                game->ChangeArea(1, eventAreaNumber);
            }
            else {
                game->ChangeArea(1, 0);
            }
        }
        break;
    }
}

void WORLD_MAN::GetCenter(float* c)
{
    sceVu0CopyVector(c, centerPos);
}

// 0xFF (dungeonSize: 0) means unset
static void CopyWordParam(WORDPARAM* wp, WORDPARAM* wp2)
{
    if (wp2->fieldType != 0xFF) {
        wp->fieldType = wp2->fieldType;
    }






    if (wp2->dungeonSize) {
        wp->dungeonSize = wp2->dungeonSize;
    }

    if (wp2->weather != 0xFF) {
        wp->weather = wp2->weather;
    }

    if (wp2->ground != 0xFF) {
        wp->ground = wp2->ground;
    }

    if (wp2->object != 0xFF) {
        wp->object = wp2->object;
    }

    if (wp2->areaLevel != 0xFF) {
        wp->areaLevel = wp2->areaLevel;
    }

    if (wp2->enemyOfs != 0xFF) {
        wp->enemyOfs = wp2->enemyOfs;
    }

    if (wp2->itemOfs != 0xFF) {
        wp->itemOfs = wp2->itemOfs;
    }

    if (wp2->circleOfs != 0xFF) {
        wp->circleOfs = wp2->circleOfs;
    }
}

static inline int CheckWeather(int fieldType, int weather)
{
    switch (fieldType) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
        if (weather > 3) {
            weather = 0;
        }
        break;
    case 7:
    case 8:
    case 9:
    case 10:
        if (weather > 7) {
            weather = 0;
        }
        break;
    case 5:
    case 6:
        if (weather == 8) {
            weather = 4;
        }
        else if (weather == 9) {
            weather = 5;
        }
        else if (weather > 3) {
            weather = 0;
        }
        break;
    }

    return weather;
}

// Keywords seed the rolls; keyword parameters, then event areas override
void WORLD_MAN::SimGenerateCode(int w0, int w1, int w2)
{
    int i;
    int j;
    int root;
    WORDPARAM* paramsort[3];
    WORDPARAM* words[3];
    WORDPARAM* tmp;
    WORDPARAM tmpparam[3];
    EVENTAREA_INFO* areaInfo;
    A = w0;
    B = w1;
    C = w2;

    words[0] = GetWordParamPtr(0, 0, w0);
    words[1] = GetWordParamPtr(0, 1, w1);
    words[2] = GetWordParamPtr(0, 2, w2);

    seed = root = w0 * 1000000 + w1 * 1000 + w2;

    fieldSeed = fieldrand(0xFFFFFFFE);
    dungeonSeed[0] = fieldrand(0xFFFFFFFE);
    dungeonSeed[1] = fieldrand(0xFFFFFFFE);
    dungeonSeed[2] = fieldrand(0xFFFFFFFE);


    paramsort[0] = words[0];
    paramsort[1] = words[1];
    paramsort[2] = words[2];



    for (i = 1; i < 3; i++) {
        for (j = i - 1; j >= 0; j--) {
            if (paramsort[j]->pri > paramsort[j + 1]->pri) {
                tmp = paramsort[j];
                paramsort[j] = paramsort[j + 1];
                paramsort[j + 1] = tmp;
            }
            else {
                break;
            }
        }
    }


    wordparam->fieldType = fieldrand(11);
    wordparam->weather = CheckWeather(wordparam->fieldType, fieldrand(10));
    wordparam->dungeonSize = fieldrand(10) + 1;
    wordparam->ground = fieldrand(3);
    wordparam->object = fieldrand(3);
    wordparam->areaLevel = fieldrand(5) + 1;
    wordparam->enemyOfs = fieldrand(20) - 9;
    wordparam->itemOfs = fieldrand(20) - 9;
    wordparam->circleOfs = fieldrand(3);


    for (i = 0; i < 3; i++) {
        memcpy(&tmpparam[i], paramsort[i], sizeof(WORDPARAM));
    }

    CopyWordParam(&tmpparam[0], &tmpparam[1]);
    CopyWordParam(&tmpparam[0], &tmpparam[2]);

    CopyWordParam(wordparam, &tmpparam[0]);



    eventAreaNumber = ccCheckEventAreaNum(w0, w1, w2);



    if (eventAreaNumber) {
        areaInfo = ccGetEventAreaInfo(eventAreaNumber);
        if (areaInfo->circle != 0xFF) {
            wordparam->circleOfs = areaInfo->circle;
        }
        if (areaInfo->enemy != 0xFF) {
            wordparam->enemyOfs = areaInfo->enemy;
        }
        if (areaInfo->item != 0xFF) {
            wordparam->itemOfs = areaInfo->item;
        }

        if (areaInfo->type != 0xFF) {
            wordparam->fieldType = areaInfo->type;
        }
        if (areaInfo->bgnum != 0xFF) {
            wordparam->weather = areaInfo->bgnum;
        }



        if (eventAreaNumber == 71 && (saveData->eventFlag[217] & ((slong)1 << 62))) {
            wordparam->enemyOfs = 119;
            wordparam->itemOfs = 119;
        }
        if (eventAreaNumber == 47 && volumeNum >= 3) {
            wordparam->enemyOfs = 78;
            wordparam->itemOfs = 122;
        }
    }



    wordparam->weather = CheckWeather(wordparam->fieldType, wordparam->weather);
    fieldtype = wordparam->fieldType;
    bgnum = wordparam->weather;
    dungeonType[0] = 0;

    SetDungeonTypeFromField();

    wordparam->ID = root;


    if (A == 131) {
        timeSym = 1;
    }
    else {
        timeSym = 0;
    }



    if (wordparam->dungeonSize > 10) {
        wordparam->dungeonSize = 1;
    }
    dungeonLevelNum = dungeonData[wordparam->dungeonSize].levelMax;
    dungeonRoomNum = dungeonData[wordparam->dungeonSize].roomMax;
}

void WORLD_MAN::SetGenerateCode(int w0, int w1, int w2)
{
    SimGenerateCode(w0, w1, w2);






    if (wordparam->fieldType != 4) {
        game->ChangeArea(1, eventAreaNumber);
    }
    else {
        if (eventAreaNumber == 0) {
            game->ChangeArea(2, 0);
        }
        else {
            game->ChangeScene(2, -2, eventAreaNumber, 0, 0, 0);
        }
    }
}

int WORLD_MAN::GetTime()
{
    if (fieldtype == 4 || fieldtype == 7 || fieldtype == 8 || fieldtype == 9 || fieldtype == 10) {
        switch (bgnum) {
        case 0:
        case 3:
        case 4:
        case 6:
            return 0;

        case 1:
            return 1;

        default:
            return 2;
        }
    }

    else if (fieldtype == 5 || fieldtype == 6) {
        switch (bgnum) {
        case 0:
        case 3:
        case 4:
            return 0;

        case 1:
            return 1;

        default:
            return 2;
        }
    }
    else {
        switch (bgnum) {
        case 0:
        case 3:
            return 0;

        case 1:
            return 1;

        default:
            return 2;
        }
    }
}

int WORLD_MAN::GetBG()
{
    return bgnum;
}

int WORLD_MAN::GetFieldType()
{
    return fieldtype;
}

int WORLD_MAN::CheckLensFlare()
{



    if (hackFlag == 3) {
        return 0;
    }

    if (GetWeather() == 0 || GetWeather() == 1 || GetWeather() == 4) {
        if (GetTime() == 0 || GetTime() == 1) {
            return 1;
        }
    }

    return 0;
}

// Field types by background count (FIELDINFO): 4, 8 and 6 backgrounds
static inline int WeatherOf4BG(int bgnum)
{
    switch (bgnum) {
    case 0:
    case 1:
    case 2:
        return 0;
    case 3:
        return 1;
    default:
        return 0;
    }
}

static inline int WeatherOf8BG(int bgnum)
{
    switch (bgnum) {
    case 0:
    case 1:
    case 2:
        return 0;
    case 3:
        return 1;
    case 4:
    case 5:
        return 2;
    case 6:
    case 7:
        return 3;
    default:
        return 0;
    }
}

static inline int WeatherOf6BG(int bgnum)
{
    switch (bgnum) {
    case 0:
    case 1:
    case 2:
    case 3:
        return 4;
    default:
        return 5;
    }
}

int WORLD_MAN::GetWeather()
{
    switch (fieldtype) {
    case 0:
    case 1:
    case 2:
    case 3:
        return WeatherOf4BG(bgnum);

    case 4:
    case 7:
    case 8:
    case 9:
    case 10:
        return WeatherOf8BG(bgnum);

    default:
        return WeatherOf6BG(bgnum);
    }
}

void WORLD_MAN::DeleteEvent()
{

    switch (eventAreaNumber) {
    case 0:
        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
        delete (EVENTAREAB0*)eventmap;
        break;
    case 9:
    case 10:
    case 11:
    case 12:
        delete (EVENTAREAB8*)eventmap;
        break;
    case 13:
        delete (EVENTAREA01*)eventmap;
        break;
    case 15:
        delete (EVENTAREA02*)eventmap;
        break;
    case 16:
        delete (EVENTAREA07*)eventmap;
        break;
    case 66:
        delete (EVENTAREA04*)eventmap;
        break;
    case 91:
        delete (EVENTAREA06*)eventmap;
        break;
    case 67:
        delete (EVENTAREA05*)eventmap;
        break;
    case 43:
        delete (EVENTAREA03*)eventmap;
        break;
    }
}

void WORLD_MAN::SetDungeonTexClut()
{
    int flag;
    EVENTAREA_INFO* info;

    flag = 2;


    texType = 0;
    clutType = flag;


    if (eventAreaNumber == 120) {
        return;
    }

    if (eventAreaNumber) {
        info = FindEventAreaInfo(eventAreaNumber);
        flag = info->flag;
    }
    else {
        flag = 0;
    }
    switch (game->GetServer()) {
    case 0:
        switch (fieldtype) {
        case 0:
            texType = 1;
            break;
        case 1:
            texType = 1;
            break;
        case 2:
            break;
        case 3:
            break;
        case 4:
            break;
        case 5:
            break;
        case 6:
            break;
        case 7:
            break;
        case 8:
            texType = 1;
            break;
        case 9:
            break;
        case 10:
            texType = 1;
            break;
        }
        break;
    case 1:
        switch (fieldtype) {
        case 0:
            texType = 1;
            break;
        case 1:
            texType = 1;
            clutType = 3;
            break;
        case 2:
            clutType = 3;
            break;
        case 3:
            clutType = 3;
            break;
        case 4:
            clutType = 3;
            break;




        case 7:
            clutType = 3;
            break;
        case 8:
            texType = 1;
            break;
        case 9:
            clutType = 3;
            break;
        case 10:
            texType = 1;
            break;
        }
        break;
    case 2:
        switch (fieldtype) {
        case 0:
            texType = 1;
            clutType = 3;
            break;
        case 1:
            texType = 1;
            clutType = 3;
            break;
        case 2:
            clutType = 3;
            break;
        case 3:
            clutType = 3;
            break;
        case 4:
            clutType = 3;
            break;
        case 5:
            clutType = 3;
            break;
        case 6:
            clutType = 3;
            break;
        case 7:
            clutType = 3;
            break;
        case 8:
            texType = 1;
            clutType = 3;
            break;
        case 9:
            clutType = 3;
            break;
        case 10:
            texType = 1;
            clutType = 3;
            break;
        }
        break;
    case 3:
        switch (fieldtype) {
        case 0:
            texType = 1;
            clutType = 3;
            break;
        case 1:
            texType = 1;
            clutType = 4;
            break;
        case 2:
            clutType = 4;
            break;
        case 3:
            clutType = 4;
            break;
        case 4:
            clutType = 4;
            break;
        case 5:
            clutType = 3;
            break;
        case 6:
            clutType = 3;
            break;
        case 7:
            clutType = 3;
            break;
        case 8:
            texType = 1;
            clutType = 3;
            break;
        case 9:
            clutType = 4;
            break;
        case 10:
            texType = 1;
            clutType = 3;
            break;
        }
        break;
    case 4:
        switch (fieldtype) {
        case 0:
            texType = 1;
            clutType = 4;
            break;
        case 1:
            texType = 1;
            clutType = 4;
            break;
        case 2:
            clutType = 4;
            break;
        case 3:
            clutType = 4;
            break;
        case 4:
            clutType = 4;
            break;
        case 5:
            clutType = 4;
            break;
        case 6:
            clutType = 4;
            break;
        case 7:
            clutType = 4;
            break;
        case 8:
            texType = 1;
            clutType = 4;
            break;
        case 9:
            clutType = 4;
            break;
        case 10:
            texType = 1;
            clutType = 4;
            break;
        }
        break;
    }
}

void WORLD_MAN::GO(int f)
{


    static int fogflag = 0;
    int i;
    EVENTAREA_INFO* info;
    int dseed;






    mapAlpha = 1.0f;

    dof->ox = 0.0f;
    dof2->ox = 0.0f;


    bgLayer[0] = new ccLayer(-100, sysLayer.view);
    bgLayer[0]->SetFrame(0, 0, 512, 384);
    bgLayer[1] = new ccLayer(-90, sysLayer.view);
    bgLayer[1]->SetFrame(0, 0, 512, 384);
    bgLayer[2] = new ccLayer(-80, sysLayer.view);
    bgLayer[2]->SetFrame(0, 0, 512, 384);
    bgLayer[3] = new ccLayer(-70, sysLayer.view);
    bgLayer[3]->SetFrame(0, 0, 512, 384);
    bgLayer[4] = new ccLayer(-60, sysLayer.view);
    bgLayer[4]->SetFrame(0, 0, 512, 384);
    bgLayer[5] = new ccLayer(-50, sysLayer.view);
    bgLayer[5]->SetFrame(0, 0, 512, 384);
    bgLayer[6] = new ccLayer(-45, sysLayer.view);
    bgLayer[6]->SetFrame(0, 0, 512, 384);
    bgLayer[7] = new ccLayer(-40, sysLayer.view);
    bgLayer[7]->SetFrame(0, 0, 512, 384);
    bgLayer[8] = new ccLayer(-35, sysLayer.view);
    bgLayer[8]->SetFrame(0, 0, 512, 384);
    bgLayer[9] = new ccLayer(-30, sysLayer.view);
    bgLayer[9]->SetFrame(0, 0, 512, 384);


    objLayer = new ccLayer(0, sysLayer.view);
    objLayer->SetFrame(0, 0, 512, 384);

    obj2Layer = new ccLayer(-10, sysLayer.view);
    obj2Layer->SetFrame(0, 0, 512, 384);

    floorLayer = new ccLayer(-20, sysLayer.view);
    floorLayer->SetFrame(0, 0, 512, 384);

    charLayer = new ccLayer(10, sysLayer.view);
    charLayer->SetFrame(0, 0, 512, 384);

    effLayer = new ccLayer(20, sysLayer.view);
    effLayer->SetFrame(0, 0, 512, 384);

    refLayer = new ccLayer(30, sysLayer.view);
    refLayer->SetFrame(0, 0, 512, 384);

    if (shadow) {
        delete shadow;
        shadow = 0;
    }
    if (shadow2) {
        delete shadow2;
        shadow2 = 0;
    }

    centerPos[0] = 0.0f;
    centerPos[1] = 0.0f;

    hackFlag = 2;





    if (saveData->crisis != 0) {
        hackFlag = 3;
    }

    flag = f;
    if (f != 2) {
        switch (f) {
        case 0:


            for (i = 0; i < 4; i++) {
                entryFlag[i] = 0;
            }

            position[0] = 0.0f;
            position[1] = 0.0f;
            position[2] = 0.0f;
            position[3] = 0.0f;

            minx = -24000.0f;
            miny = -24000.0f;
            maxx = 24000.0f;
            maxy = 24000.0f;

            if (roottown == 0) {
                switch (game->GetTown()) {
                case 0:
                    roottown = new ROOTTOWN01();
                    break;
                case 1:
                    roottown = new ROOTTOWN02();
                    break;
                case 2:
                    roottown = new ROOTTOWN03();
                    break;
                case 3:
                    roottown = new ROOTTOWN04();
                    break;
                case 4:
                    roottown = new ROOTTOWN05();
                    break;
                }
            }



            GateNum = 0;

            break;
        case 1:

            for (i = 1; i < 4; i++) {
                entryFlag[i] = 0;
            }



            eventAreaNumber = game->GetField();

            info = FindEventAreaInfo(eventAreaNumber);




            switch (fieldtype) {
            case 0:
                defSE = 0x20F0;
                break;
            case 1:
                defSE = 0x20F0;
                break;
            case 2:
                defSE = 0x90B0C0;
                break;
            case 3:
                defSE = 0x90B0C0;
                break;
            case 5:
                defSE = 0xE0E0E0;
                break;
            case 6:
                defSE = 0xD0D0D0;
                break;
            case 7:
                defSE = 0x405060;
                break;
            case 8:
                defSE = 0x6040;
                break;
            case 9:
                defSE = 0x6040;
                break;
            case 10:
                defSE = 0xC000;
                break;
            default:
                defSE = 0xC000;
                break;
            }

            if (game->GetField() == 0) {
                seed = fieldSeed;
                randcnt = 0;

                eventAreaFlag = 0;

                position[0] = 0.0f;
                position[1] = 0.0f;
                position[2] = 0.0f;
                position[3] = 0.0f;

                minx = 0.0f;
                miny = 0.0f;
                maxx = 48000.0f;
                maxy = 48000.0f;

                if (world == 0) {
                    world = new WORLD();
                    world->SetHackFlag(hackFlag);
                    world->Init();
                    world->Generate();
                }
            }

            else if (info->model == 0) {


                seed = fieldSeed;
                randcnt = 0;



                eventAreaFlag = 0;

                position[0] = 0.0f;
                position[1] = 0.0f;
                position[2] = 0.0f;
                position[3] = 0.0f;

                minx = 0.0f;
                miny = 0.0f;
                maxx = 48000.0f;
                maxy = 48000.0f;

                if (world == 0) {
                    world = new WORLD();

                    world->SetHackFlag(info->flag);
                    worldman->hackFlag = info->flag;

                    if (saveData->crisis != 0) {
                        world->SetHackFlag(3);
                        worldman->hackFlag = 3;
                    }

                    world->Init();
                    world->Generate();
                }
            }
            else {
                eventAreaFlag = 1;

                position[0] = 0.0f;
                position[1] = 0.0f;
                position[2] = 0.0f;
                position[3] = 0.0f;

                minx = -48000.0f;
                miny = -48000.0f;
                maxx = 48000.0f;
                maxy = 48000.0f;

                if (eventmap == 0) {
                    switch (eventAreaNumber) {
                    case 1:
                    case 2:
                    case 3:
                    case 4:
                    case 5:
                    case 6:
                    case 7:
                    case 8:
                        eventmap = new EVENTAREAB0();
                        break;
                    case 9:
                    case 10:
                    case 11:
                    case 12:
                        eventmap = new EVENTAREAB8();
                        break;
                    case 0xD:
                        eventmap = new EVENTAREA01();
                        break;
                    case 0xF:
                        eventmap = new EVENTAREA02();
                        break;
                    case 0x10:
                        eventmap = new EVENTAREA07();
                        break;
                    case 0x42:
                        eventmap = new EVENTAREA04();
                        break;
                    case 0x5B:
                        eventmap = new EVENTAREA06();
                        break;
                    case 0x43:
                        eventmap = new EVENTAREA05();
                        break;
                    case 0x2B:
                        eventmap = new EVENTAREA03();
                        break;
                    default:
                        ccHalt();
                        break;
                    }
                }
            }
            break;
        }
    }
    else {



        minx = 0.0f;
        miny = 0.0f;
        maxx = 60000.0f;
        maxy = 60000.0f;

        dungeonback = 0;

        info = FindEventAreaInfo(eventAreaNumber);
        if (eventAreaNumber != 0) {
            if (info != 0) {
                worldman->hackFlag = info->flag;
                if (saveData->crisis != 0) {
                    worldman->hackFlag = 3;
                }
            }
        }


        if (dungeon[game->GetDungeon()] == 0) {
            seed = dungeonSeed[game->GetDungeon()];
            randcnt = 0;
            dungeon[game->GetDungeon()] = new DUNGEON(game->GetDungeon());
            dungeon[game->GetDungeon()]->Generate();
            dungeon[game->GetDungeon()]->GetStartPosition(position);
        }




        else if (worldman->prevFlag != 0) {
            dungeon[game->GetDungeon()]->ClearRoom();
            dungeon[game->GetDungeon()]->SetRoom(worldman->prevFloor, worldman->prevBlock);
            worldman->prevFlag = 0;
        }


        if ((worldman->fieldtype == 4) && (game->GetDungeonPrev() == 1) && (lastRoom == game->GetBlock()) && (game->GetDungeon() == 0)) {
            dseed = seed;
            sceVu0CopyVector(position, dungeon[0]->startpos[1][0]);
            dungeon[game->GetDungeon()]->ClearRoom();
            dungeon[game->GetDungeon()]->SetRoom(0, lastRoom);
            seed = dseed;
            randcnt = 0;
            dungeonback = 1;
        }
    }






    shadow = new ccShadowPacket(objLayer->priority + 2, sysLayer.view);
    shadow->SetBuffer(896, 0, 256, 256);
    shadow->SetZBuffer(48, 960, 0);


    shadow->SetShift(14);

    shadow->SetAlpha(48);

    shadow2 = new ccShadowPacket(objLayer->priority + 2, sysLayer.view);
    shadow2->SetBuffer(896, 0, 128, 128);
    shadow2->SetZBuffer(48, 960, 0);
    shadow2->SetMulti(2);
    shadow2->SetShift(14);
    shadow2->SetAlpha(32);

    ccDrawEnv::active->SetShadowPacket(shadow);
    sceVu0CopyVector(ccDrawEnv::active->shadowVector, lightDirc);
}

void WORLD_MAN::Draw()
{
    switch (flag) {
    case 0:
        roottown->Draw();
        break;
    case 1:
        if (game->field == 0) {
            world->Draw();
        }
        else if (eventAreaFlag == 1) {
            eventmap->Draw();
        }
        else {
            world->Draw();
        }
        break;
    case 2:
        dungeon[game->dungeon]->Draw();
        break;
    }
}

void WORLD_MAN::SetCenter(float x, float y)
{

    centerPos[0] = x;
    centerPos[1] = y;

    switch (flag) {
    case 0:
        roottown->SetCenter(x, y);
        break;
    case 1:
        if (game->field == 0) {
            world->SetCenter(x, y);
        }

        else if (eventAreaFlag == 1) {
            eventmap->SetCenter(x, y);
        }
        else {
            world->SetCenter(x, y);
        }
        break;
    case 2:
        dungeon[game->dungeon]->SetCenter(x, y);
        break;
    }
}

void WORLD_MAN::AddCenter(float x, float y)
{

    centerPos[0] += x;
    centerPos[1] += y;

    switch (flag) {
    case 0:
        roottown->AddCenter(x, y);
        break;
    case 1:
        if (game->field == 0) {
            world->AddCenter(x, y);
        }

        else if (eventAreaFlag == 1) {
            eventmap->AddCenter(x, y);
        }
        else {
            world->AddCenter(x, y);
        }
        break;
    case 2:
        dungeon[game->dungeon]->AddCenter(x, y);
        break;
    }
}

float WORLD_MAN::GetHeight(float x, float y)
{

    switch (flag) {
    case 0:
        return roottown->GetHeight(x, y);

    case 1:
        if (game->field == 0) {
            return world->GetHeight(x, y);
        }

        else if (eventAreaFlag == 0) {
            return world->GetHeight(x, y);
        }
        break;

    case 2:
        return dungeon[game->dungeon]->GetHeight(x, y);
    }

    return 0.0f;
}

void WORLD_MAN::SetCharPosition(float* p, float* f0, float* f1, float* f2)
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR temp = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FMATRIX m;

    switch (flag) {
    case 0:


        switch (game->GetTown()) {
        case 0:
            p[1] = 0.0f;
            p[2] = 5600.0f;
            p[3] = 600.0f;
            p[4] = 0.0f;
            break;
        case 1:
            p[1] = 0.0f;
            p[2] = 3500.0f;
            p[3] = 0.0f;
            p[4] = 0.0f;
            break;
        case 2:
            p[1] = 0.0f;
            p[2] = 600.0f;
            p[3] = 0.0f;
            p[4] = 0.0f;
            break;
        case 3:
            p[1] = 0.0f;
            p[2] = 6000.0f;
            p[3] = 0.0f;
            p[4] = 0.0f;
            break;
        case 4:
            p[1] = 600.0f;
            p[2] = -3900.0f;
            p[3] = 0.0f;
            p[4] = 3.1415927f;
            break;
        }


        if (f0[0] != -1.0f) {
            f0[1] = 200.0f + p[1];
            f0[2] = 100.0f + p[2];
            f0[3] = p[3];
            f0[4] = p[4];
        }
        if (f1[0] != -1.0f) {
            f1[1] = p[1] - 200.0f;
            f1[2] = 100.0f + p[2];
            f1[3] = p[3];
            f1[4] = p[4];
        }
        if (f2[0] != -1.0f) {
            f2[1] = p[1];
            f2[2] = 300.0f + p[2];
            f2[3] = p[3];
            f2[4] = p[4];
        }
        break;
    case 1:
        if (game->GetField() != 0) {

            if (eventAreaFlag == 1) {
                p[1] = eventStartPos[0];
                p[2] = eventStartPos[1];
                p[3] = eventStartPos[2];
                p[4] = eventStartPos[3];

                switch (game->GetField()) {
                case 0x10:
                case 0x42:
                    if (f0[0] != -1.0f) {
                        f0[1] = 200.0f + p[1];
                        f0[2] = p[2] - 150.0f;
                        f0[3] = p[3];
                        f0[4] = p[4];
                    }
                    if (f1[0] != -1.0f) {
                        f1[1] = p[1] - 200.0f;
                        f1[2] = p[2] - 150.0f;
                        f1[3] = p[3];
                        f1[4] = p[4];
                    }
                    if (f2[0] != -1.0f) {
                        f2[1] = p[1];
                        f2[2] = 300.0f + p[2];
                        f2[3] = p[3];
                        f2[4] = p[4];

                        return;
                    }
                    break;
                case 0xC:
                    p[1] = 82.0f;
                    p[2] = -11122.0f;
                    p[3] = 910.0f;
                    p[4] = 3.1415927f;

                    if (f0[0] != -1.0f) {
                        f0[1] = -54.0f;
                        f0[2] = -11525.0f;
                        f0[3] = 910.0f;
                        f0[4] = p[4];
                    }
                    if (f1[0] != -1.0f) {
                        f1[1] = 256.0f;
                        f1[2] = -11519.0f;
                        f1[3] = 910.0f;
                        f1[4] = p[4];
                    }
                    if (f2[0] != -1.0f) {
                        f2[1] = p[1];
                        f2[2] = 300.0f + p[2];
                        f2[3] = p[3];
                        f2[4] = p[4];

                        return;
                    }
                    break;
                default:
                    if (f0[0] != -1.0f) {
                        f0[1] = 300.0f + p[1];
                        f0[2] = 150.0f + p[2];
                        f0[3] = p[3];
                        f0[4] = p[4];
                    }
                    if (f1[0] != -1.0f) {
                        f1[1] = p[1] - 300.0f;
                        f1[2] = 150.0f + p[2];
                        f1[3] = p[3];
                        f1[4] = p[4];
                    }
                    if (f2[0] != -1.0f) {
                        f2[1] = p[1];
                        f2[2] = 300.0f + p[2];
                        f2[3] = p[3];
                        f2[4] = p[4];



                        return;
                    }
                    break;
                }
            }
            else {
                if (game->areaPrev == 2) {
                    switch (fieldtype) {
                    case 10:
                        position[0] = 900.0f + dungeonPos[0][0];
                        position[1] = dungeonPos[0][1];
                        position[2] = 500.0f + dungeonPos[0][2];
                        position[3] = 1.57f;
                        break;
                    case 6:
                        position[0] = dungeonPos[0][0];
                        position[1] = 900.0f + dungeonPos[0][1];
                        position[2] = 500.0f + dungeonPos[0][2];
                        position[3] = 3.1415927f;
                        break;
                    default:
                        position[0] = dungeonPos[0][0];
                        position[1] = dungeonPos[0][1] - 900.0f;
                        position[2] = 500.0f + dungeonPos[0][2];
                        position[3] = 0.0f;
                        break;
                    }
                }
                else {
                    position[0] = fieldStartPos[0];
                    position[1] = fieldStartPos[1];
                    position[2] = fieldStartPos[2];



                    position[3] = 0.0f;
                }




                p[1] = position[0];
                p[2] = position[1];
                p[3] = position[2];
                p[4] = position[3];

                if (f0[0] != -1.0f) {
                    f0[1] = 200.0f + p[1];
                    f0[2] = 100.0f + p[2];
                    f0[3] = p[3];
                    f0[4] = p[4];
                }
                if (f1[0] != -1.0f) {
                    f1[1] = p[1] - 200.0f;
                    f1[2] = 100.0f + p[2];
                    f1[3] = p[3];
                    f1[4] = p[4];
                }
                if (f2[0] != -1.0f) {
                    f2[1] = p[1];
                    f2[2] = 300.0f + p[2];
                    f2[3] = p[3];
                    f2[4] = p[4];



                    return;
                }
            }
        }
        else {
            if (game->areaPrev == 2) {
                switch (fieldtype) {
                case 10:
                    position[0] = 900.0f + dungeonPos[0][0];
                    position[1] = dungeonPos[0][1];
                    position[2] = 500.0f + dungeonPos[0][2];
                    position[3] = 1.57f;
                    break;
                case 6:
                    position[0] = dungeonPos[0][0];
                    position[1] = 900.0f + dungeonPos[0][1];
                    position[2] = 500.0f + dungeonPos[0][2];
                    position[3] = 3.1415927f;
                    break;
                default:
                    position[0] = dungeonPos[0][0];
                    position[1] = dungeonPos[0][1] - 900.0f;
                    position[2] = 500.0f + dungeonPos[0][2];
                    position[3] = 0.0f;
                    break;
                }
            }
            else {
                position[0] = fieldStartPos[0];
                position[1] = fieldStartPos[1];
                position[2] = fieldStartPos[2];
                position[3] = 0.0f;
            }

            p[1] = position[0];
            p[2] = position[1];
            p[3] = position[2];
            p[4] = position[3];

            if (f0[0] != -1.0f) {
                f0[1] = 200.0f + p[1];
                f0[2] = 100.0f + p[2];
                f0[3] = p[3];
                f0[4] = p[4];
            }
            if (f1[0] != -1.0f) {
                f1[1] = p[1] - 200.0f;
                f1[2] = 100.0f + p[2];
                f1[3] = p[3];
                f1[4] = p[4];
            }
            if (f2[0] != -1.0f) {
                f2[1] = p[1];
                f2[2] = 300.0f + p[2];
                f2[3] = p[3];
                f2[4] = p[4];



                return;
            }
        }
        break;
    case 2:
        p[1] = position[0];
        p[2] = position[1];
        p[3] = position[2];
        p[4] = position[3];
        rot[2] = p[4];
        if (f0[0] != -1.0f) {
            temp[0] = 300.0f;
            temp[1] = -150.0f;
            temp[2] = 0.0f;
            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, rot);
            sceVu0ApplyMatrix(pos, m, temp);
            pos[0] += p[1];
            pos[1] += p[2];
            pos[2] += p[3];

            f0[1] = pos[0];
            f0[2] = pos[1];
            f0[3] = pos[2];
            f0[4] = p[4];
        }
        if (f1[0] != -1.0f) {
            temp[0] = -300.0f;
            temp[1] = -150.0f;
            temp[2] = 0.0f;
            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, rot);
            sceVu0ApplyMatrix(pos, m, temp);
            pos[0] += p[1];
            pos[1] += p[2];
            pos[2] += p[3];

            f1[1] = pos[0];
            f1[2] = pos[1];
            f1[3] = pos[2];
            f1[4] = p[4];
        }
        if (f2[0] != -1.0f) {
            temp[0] = 0.0f;
            temp[1] = -300.0f;
            temp[2] = 0.0f;
            sceVu0UnitMatrix(m);
            sceVu0RotMatrix(m, m, rot);
            sceVu0ApplyMatrix(pos, m, temp);
            pos[0] += p[1];
            pos[1] += p[2];
            pos[2] += p[3];

            f2[1] = pos[0];
            f2[2] = pos[1];
            f2[3] = pos[2];
            f2[4] = p[4];
        }
        break;
    }
}

void WORLD_MAN::SetStartPos(float* pos)
{

    switch (flag) {
    case 1:
        if (game->field != 0) {
            if (eventAreaFlag == 1) {
                sceVu0CopyVector(eventStartPos, pos);
            }
            else {
                sceVu0CopyVector(fieldStartPos, pos);
            }
        }
        else {
            sceVu0CopyVector(fieldStartPos, pos);
        }
        break;
    }
}

void WORLD_MAN::EntryGimmick()
{


    switch (flag) {
    case 1:
        if (game->GetField() == 0) {
            if (entryFlag[0] == 0) {
                world->SetFood();
                world->SetMagicCircle();
                world->SetSpecialObj();
            }
        }
        else {
            if (eventAreaFlag == 0) {
                if (entryFlag[0] == 0) {
                    world->SetFood();
                    world->SetMagicCircle();
                    world->SetSpecialObj();
                }
            }
        }

        break;





    case 2:
        if (entryFlag[game->GetDungeon() + 1] == 0) {
            dungeon[game->GetDungeon()]->SetItemBox();


            if (volumeNum != 2 || game->GetField() != 27) {
                dungeon[game->GetDungeon()]->SetMagicCircle();
            }
            dungeon[game->GetDungeon()]->SetIDOL();
            entryFlag[game->GetDungeon() + 1] = 1;
        }

        dungeon[game->GetDungeon()]->EntryBreakObject();
        break;
    }
}

void WORLD_MAN::SetActiveLayer(int layer)
{
    switch (layer) {
    case 0:
        ccLayer::active = &sysLayer;
        break;
    case 1:
        ccLayer::active = objLayer;
        break;
    case 2:
        ccLayer::active = obj2Layer;
        break;
    case 4:
        ccLayer::active = floorLayer;
        break;
    case 3:
        ccLayer::active = effLayer;
        break;
    case 6:
        ccLayer::active = refLayer;
        break;
    case 5:
        ccLayer::active = charLayer;
        break;
    }
    return;
}

int WORLD_MAN::GetTownType()
{
    return game->town;
}

int WORLD_MAN::GetDungeonType()
{
    return dungeonType[game->dungeon];
}

int WORLD_MAN::CheckEventArea()
{
    return eventAreaFlag;
}

int WORLD_MAN::GetEventAreaNumber()
{
    return eventAreaNumber;
}

void WORLD_MAN::SetLightDirection(ccDistantLight* light)
{
    mainLight = light;
    light->GetDirc(lightDirc);
}

void WORLD_MAN::SleepDistantLight()
{
    mainLight->SetIntensity(0.3f);
}

void WORLD_MAN::AwakeDistantLight()
{
    mainLight->SetIntensity(1.0f);
}

// A dungeon map cell spans 300 world units, with its center 150 units from each edge.
void WORLD_MAN::Get2DPos(float* pos3d, float* pos2d)
{
    switch (flag) {
    case 2:
        pos2d[0] = pos3d[0] / 300.0f;
        pos2d[1] = pos3d[1] / 300.0f;
        break;
    }
}

void WORLD_MAN::Get3DPos(float* pos3d, float* pos2d)
{
    switch (flag) {
    case 2:
        pos3d[0] = pos2d[0] * 300.0f + 150.0f;
        pos3d[1] = pos2d[1] * 300.0f + 150.0f;
        pos3d[2] = 0.0f;
        pos3d[3] = 1.0f;
        break;
    }
    return;
}

unsigned char* WORLD_MAN::Get2DMapPtr()
{
    return dungeon[game->dungeon]->smallmap[dungeon[game->dungeon]->level][0];
}

void WORLD_MAN::Get2DMapInfo(int* data)
{
    // The minimap uses the corner and side length of the current room in map cells.
    switch (flag) {
    case 2:
        dungeon[game->dungeon]->GetRoom2DPos(data);
        break;
    }
    return;
}

WORDPARAM* WORLD_MAN::GetWordParamPtr(int, int part, int id)
{
    WORDPARAM* res;
    WORDPARAM* top;
    int i;
    int num;

    switch (part) {
    case 0:
        top = word_a1;
        num = sizeof(word_a1) / sizeof(WORDPARAM);
        break;
    case 1:
        top = word_b1;
        num = sizeof(word_b1) / sizeof(WORDPARAM);
        break;
    case 2:
        top = word_c1;
        num = sizeof(word_c1) / sizeof(WORDPARAM);
        break;
    }
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    switch (part) {
    case 0:
        top = word_a2;
        num = sizeof(word_a2) / sizeof(WORDPARAM);
        break;
    case 1:
        top = word_b2;
        num = sizeof(word_b2) / sizeof(WORDPARAM);
        break;
    case 2:
        top = word_c2;
        num = sizeof(word_c2) / sizeof(WORDPARAM);
        break;
    }
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    switch (part) {
    case 0:
        top = word_a3;
        num = sizeof(word_a3) / sizeof(WORDPARAM);
        break;
    case 1:
        top = word_b3;
        num = sizeof(word_b3) / sizeof(WORDPARAM);
        break;
    case 2:
        top = word_c3;
        num = sizeof(word_c3) / sizeof(WORDPARAM);
        break;
    }
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    switch (part) {
    case 0:
        top = word_a4;
        num = sizeof(word_a4) / sizeof(WORDPARAM);
        break;
    case 1:
        top = word_b4;
        num = sizeof(word_b4) / sizeof(WORDPARAM);
        break;
    case 2:
        top = word_c4;
        num = sizeof(word_c4) / sizeof(WORDPARAM);
        break;
    }
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    return 0;
}

WORDPARAM* WORLD_MAN::GetWordParamPtr(int id)
{
    WORDPARAM* res;
    WORDPARAM* top;
    int i;
    int num;

    top = word_a1;
    num = sizeof(word_a1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_b1;
    num = sizeof(word_b1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_c1;
    num = sizeof(word_c1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    top = word_a2;
    num = sizeof(word_a2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_b2;
    num = sizeof(word_b2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_c2;
    num = sizeof(word_c2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    top = word_a3;
    num = sizeof(word_a3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_b3;
    num = sizeof(word_b3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_c3;
    num = sizeof(word_c3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    top = word_a4;
    num = sizeof(word_a4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_b4;
    num = sizeof(word_b4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }
    top = word_c4;
    num = sizeof(word_c4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return res;
        }
    }

    return 0;
}

WORDPARAM* WORLD_MAN::GetWordParamFromEvCode(int evcode, int part)
{
    WORDPARAM* res;
    WORDPARAM* top;
    int i;
    int num;
    EVENTAREA_INFO* info;
    info = FindEventAreaInfo(evcode);

    switch (part) {
    case 0:
        top = word_a1;
        num = sizeof(word_a1) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordA) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 1:
        top = word_b1;
        num = sizeof(word_b1) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordB) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 2:
        top = word_c1;
        num = sizeof(word_c1) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordC) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    }

    switch (part) {
    case 0:
        top = word_a2;
        num = sizeof(word_a2) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordA) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 1:
        top = word_b2;
        num = sizeof(word_b2) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordB) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 2:
        top = word_c2;
        num = sizeof(word_c2) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordC) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    }

    switch (part) {
    case 0:
        top = word_a3;
        num = sizeof(word_a3) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordA) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 1:
        top = word_b3;
        num = sizeof(word_b3) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordB) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    case 2:
        top = word_c3;
        num = sizeof(word_c3) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordC) == 0) {
                res = &top[i];
                return res;
            }
        }
        break;
    }

    switch (part) {
    case 0:
        top = word_a4;
        num = sizeof(word_a4) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordA) == 0) {
                return &top[i];
            }
        }
        break;
    case 1:
        top = word_b4;
        num = sizeof(word_b4) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordB) == 0) {
                return &top[i];
            }
        }
        break;
    case 2:
        top = word_c4;
        num = sizeof(word_c4) / sizeof(WORDPARAM);
        for (i = 0; i < num; i++) {
            if (strcmp(top[i].word, info->wordC) == 0) {
                return &top[i];
            }
        }
        break;
    }

    return 0;
}

int WORLD_MAN::GetWordParamPart(int id)
{
    WORDPARAM* res; // Unused
    WORDPARAM* top;
    int i;
    int num;

    top = word_a1;
    num = sizeof(word_a1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 0;
        }
    }
    top = word_b1;
    num = sizeof(word_b1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 1;
        }
    }
    top = word_c1;
    num = sizeof(word_c1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 2;
        }
    }

    top = word_a2;
    num = sizeof(word_a2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 0;
        }
    }
    top = word_b2;
    num = sizeof(word_b2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 1;
        }
    }
    top = word_c2;
    num = sizeof(word_c2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 2;
        }
    }

    top = word_a3;
    num = sizeof(word_a3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 0;
        }
    }
    top = word_b3;
    num = sizeof(word_b3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 1;
        }
    }
    top = word_c3;
    num = sizeof(word_c3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 2;
        }
    }

    top = word_a4;
    num = sizeof(word_a4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 0;
        }
    }
    top = word_b4;
    num = sizeof(word_b4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 1;
        }
    }
    top = word_c4;
    num = sizeof(word_c4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        if (id == top[i].ID) {
            res = &top[i];
            return 2;
        }
    }

    return -1;
}

int WORLD_MAN::GetWordParamID(char* str)
{
    WORDPARAM* res;
    WORDPARAM* top;
    int i;
    int num;
    top = word_a1;
    num = sizeof(word_a1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_b1;
    num = sizeof(word_b1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_c1;
    num = sizeof(word_c1) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }

    top = word_a2;
    num = sizeof(word_a2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_b2;
    num = sizeof(word_b2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_c2;
    num = sizeof(word_c2) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }

    top = word_a3;
    num = sizeof(word_a3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_b3;
    num = sizeof(word_b3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_c3;
    num = sizeof(word_c3) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }

    top = word_a4;
    num = sizeof(word_a4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_b4;
    num = sizeof(word_b4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }
    top = word_c4;
    num = sizeof(word_c4) / sizeof(WORDPARAM);
    for (i = 0; i < num; i++) {
        res = &top[i];
        if (strcmp(res->word, str) == 0) {
            return top[i].ID;
        }
    }

    return -1;
}
int WORLD_MAN::GetFieldAttrb()
{
    switch (wordparam->fieldType) {
    case 0:
    case 1:
    case 2:
    case 3:
        return 2;
    case 4:
        if (wordparam->weather > 5) {
            return 4;
        }
        else {
            return 3;
        }
    case 5:
    case 6:
        return 1;
    case 7:
        return 0;
    case 8:
        if (wordparam->weather > 5) {
            return 4;
        }
        else {
            return 5;
        }
    case 9:
        if (wordparam->weather < 4) {
            return 3;
        }
        return wordparam->weather < 6 ? 1 : 4;

    case 10:
        if (wordparam->weather < 4) {
            return 3;
        }
        return wordparam->weather < 6 ? 5 : 4;
    default:



        return 2;
    }
}

int WORLD_MAN::GetFood()
{
    switch (flag) {
    case 1:
        switch (fieldtype) {
        case 0:
            return 0x17;

        case 1:
            return 0x18;

        case 2:
            return 0x19;

        case 3:
            return 0x1A;

        case 5:
            return 0x1B;

        case 6:
            return 0x1C;

        case 7:
            return 0x1D;

        case 8:
            return 0x1E;

        case 9:
            return 0x1F;

        case 10:
            return 0x20;

        case 4:
            return 0x21;
        }
        break;

    case 2:
        switch (GetDungeonType()) {
        case 0:
        case 4:
            return 0x22;

        case 1:
        case 5:
            return 0x23;

        case 2:
        case 6:
            return 0x24;

        case 3:
        case 7:
            return 0x25;

        case 8:
        case 9:
            return 0x21;
        }
        break;
    }



    return 0x17;
}

void WORLD_MAN::SetTransMode(int m)
{
    transMode = m;
}

int WORLD_MAN::GetTransMode()
{
    return transMode;
}

void WORLD_MAN::SetTransCenter(float* p)
{
    sceVu0CopyVector(transCenter, p);
}

void WORLD_MAN::GetTransCenter(float* p)
{
    sceVu0CopyVector(p, transCenter);
}

void WORLD_MAN::SetTransDiff(float* p)
{
    sceVu0CopyVector(transDiff, p);
}

void WORLD_MAN::SetMapAlpha(float a)
{
    mapAlpha = a;
}

float WORLD_MAN::GetMapAlpha()
{
    return mapAlpha;
}

void WORLD_MAN::SetABC()
{
    EVENTAREA_INFO* code;



    if (eventAreaNumber > 12) {
        code = ccGetEventAreaInfo(eventAreaNumber);
        if (code) {
            A = GetWordParamID(code->wordA);
            B = GetWordParamID(code->wordB);
            C = GetWordParamID(code->wordC);
            SimGenerateCode(A, B, C);
        }
    }
}

void WORLD_MAN::SetEventData()
{
    EDITDUNGEON* now;
    ROOMDATA* roomdata;
    sceVu0FVECTOR dmy;
    float dirc;
    int i;

    now = GetEditDungeonPtr(eventAreaNumber);

    if (now) {

        if (game->GetArea() == 2 && now) {

            roomdata = now->roomname;
            for (i = 0; i < now->roomnum; i++) {
                if (roomdata[i].eventFlag) {
                    eventMng->SetEventPoint(roomdata[i].floor, roomdata[i].index, roomdata[i].eventFlag);
                }
            }

            for (i = 0; i < now->gimnum; i++) {
                switch (now->gimname[i].type) {
                case 2:
                    dmy[0] = now->gimname[i].x;
                    dmy[1] = now->gimname[i].y;
                    dmy[2] = 0.0f;
                    switch (now->gimname[i].direc) {
                    case 0:
                        dirc = 0.0f;
                        break;
                    case 1:
                        dirc = 3.14159265358979323846f;
                        break;
                    case 2:
                        dirc = 1.57079632679489661923f;
                        break;
                    case 3:
                        dirc = -1.57079632679489661923f;
                        break;
                    }
                    eventMng->SetEventPos(now->gimname[i].floor, now->gimname[i].index, now->gimname[i].kind, dirc, dmy);
                    break;
                case 3:
                    if (now->gimname[i].kind >= 7 && now->gimname[i].kind < 27) {
                        dmy[0] = now->gimname[i].x;
                        dmy[1] = now->gimname[i].y;
                        dmy[2] = 0.0f;
                        sceVu0CopyVector(warpPoint[now->gimname[i].kind - 7].pos, dmy);
                        warpPoint[now->gimname[i].kind - 7].block = now->gimname[i].index;
                    }
                    break;
                }
            }
        }
    }
}

int WORLD_MAN::ShowMap()
{
    EVENTAREA_INFO* info;

    switch (flag) {
    case 1:
        if (eventAreaNumber) {
            info = FindEventAreaInfo(eventAreaNumber);
            if (info->model == 1) {
                return 1;
            }
        }
        world->ShowMap();
        return 1;
    case 2:

        return dungeon[game->GetDungeon()]->ShowMap();
    default:
        return 1;
    }
}

void WORLD_MAN::ChangeMapMode()
{
    switch (flag) {
    case 0:
        townMapMode++;
        if (townMapMode == 2) {
            townMapMode = 0;
        }
        break;
    case 1:
        fieldMapMode++;
        if (fieldMapMode == 3) {
            fieldMapMode = 0;
        }
        break;
    case 2:
        dungeonMapMode++;
        if (dungeonMapMode == 2) {
            dungeonMapMode = 0;
        }
        break;
    }
}

void WORLD_MAN::SetPrevRoom(float* pos)
{
    prevBlock = game->block;
    prevFloor = game->floor;
    sceVu0CopyVector(prevPos, pos);
}

void WORLD_MAN::GoPrevRoom()
{

    prevFlag = 1;
    eventAreaNumber = ccCheckEventAreaNum(A, B, C);


    sceVu0CopyVector(position, prevPos);






    game->ChangeScene(2, game->GetTown(), game->GetField(), game->GetDungeon(), prevFloor, prevBlock);
}

void WORLD_MAN::SetDungeonMarkerPoint(float* in0, float* in1)
{
    sceVu0CopyVector(inPoint[0], in0);
    sceVu0CopyVector(inPoint[1], in1);
}

void WORLD_MAN::GetDungeonMarkerPoint(float* in0, float* in1)
{
    sceVu0CopyVector(in0, inPoint[0]);
    sceVu0CopyVector(in1, inPoint[1]);
}

void WORLD_MAN::SetLastStage()
{
    switch (flag) {
    case 1:
        if (eventAreaNumber <= 8) {
            ((EVENTAREAB0*)eventmap)->NextStage();
        }
        break;
    }
}

static int eventAreaInfoNum = sizeof(eventAreaInfo) / sizeof(EVENTAREA_INFO);

EVENTAREA_INFO* ccGetEventAreaInfo(int num)
{
    EVENTAREA_INFO* ret;
    int i;

    ret = 0;
    for (i = 0; i < eventAreaInfoNum; i++) {
        if (num == eventAreaInfo[i].code) {
            ret = &eventAreaInfo[i];
            break;
        }
    }
    return ret;
}

int ccCheckEventAreaNum(int A, int B, int C)
{
    WORDPARAM* wA;
    WORDPARAM* wB;
    WORDPARAM* wC;
    int ret;
    int i;
    wA = worldman->GetWordParamPtr(A);
    wB = worldman->GetWordParamPtr(B);
    wC = worldman->GetWordParamPtr(C);


    for (i = 0; i < eventAreaInfoNum; i++) {
        if (eventAreaInfo[i].wordA) {
            if (eventAreaInfo[i].server == game->GetServer() && strcmp(eventAreaInfo[i].wordA, wA->word) == 0 && strcmp(eventAreaInfo[i].wordB, wB->word) == 0
                && strcmp(eventAreaInfo[i].wordC, wC->word) == 0) {
                ret = eventAreaInfo[i].code;
                return ret;
            }
        }
    }
    return 0;
}

void ccThFieldDispDelete(void*)
{
    worldman->Quit();
}

void ccThFieldDisp(void* data)
{
    ccTscb* tsm;
    tsm = (ccTscb*)data;
    tsm->name = "WORLD";





















    SetDeleteFunc(tsm, ccThFieldDispDelete, 0);

    tsm->Breath(1);
    while (1) {
        tsm->Breath(1);
        worldman->Draw();
    }
}

void fieldSel()
{
}

void dungeonSel()
{
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/world_man_registry.inc" // (the asset overlay's text patching)
#endif
