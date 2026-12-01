#include <iterator>
#include "source/namemsg.h"
#include "source/desktop_media.h"
#include "source/wavetbl.h"

WaveData Wave[] = {
    { "BGM 01", 3, 10, 0, "Field\0Grassland Noon", 0 },
    { "BGM 02", 4, -1, 0, "Dungeon\0Stone Wall", 1 },
    { "BGM 03", 2, -1, 0, "\x83\xA2 Server\0Mac Anu", 2 },
    { "BGM 04", 3, 5, 0, "Field\0Snow Field Noon", 3 },
    { "BGM 05", 3, 4, 0, "Field\0Forest Noon", 4 },
    { "BGM 06", 3, 11, 0, "Piros' Theme\0", 5 },
    { "BGM 07", 3, 7, 0, "Field\0Wasteland Noon", 6 },
    { "BGM 08", 5, -1, 15, "Sanctum\0Girl's Statue", 7 },
    { "BGM 09", 4, -1, 1, "Dungeon\0Castle", 8 },
    { "BGM 10", 3, 4, 4, "Field\0Forest Variation", 9 },
    { "BGM 11", 5, -1, 1, "Eight Phases\0Phase 1 Skeith", 10 },
    { "BGM 12", 1, -1, 1, "Bonus Track\0Mr. Panta", 11 },
    { "BGM 13", 5, -1, 16, "Aerial Fleet\0", 12 },
    { "BGM 14", 3, 10, 4, "Field\0Grassland Rain", 13 },
    { "BGM 15", 5, -1, 23, "Dungeon\0Harald's Theme", 14 },
    { "BGM 16", 3, 9, 0, "Field\0Humus Noon", 15 },
    { "BGM 17", 4, -1, 2, "Dungeon\0Cave", 16 },
    { "BGM 18", 3, 3, 0, "Field\0Desert Noon", 17 },
    { "BGM 19", 2, -1, 1, "\x83\xA6 Server\0Dun Loireag", 18 },
    { "BGM 20", 3, 4, 2, "Field\0Forest Battle", 19 },
    { "BGM 21", 2, -1, 2, "\x83\xA9 Server\0Carmina Gadelica", 20 },
    { "BGM 22", 5, -1, 13, "Net Slum\0", 21 },
    { "BGM 23", 5, -1, 2, "Eight Phases\0Phase 2 Innis", 22 },
    { "BGM 24", 5, -1, 3, "Eight Phases\0Phase 3 Magus", 23 },
    { "BGM 25", 1, -1, 2, "Bonus Track\0Tempest", 24 },
    { "BGM 26", 5, -1, 66, "Reversed Capital\0", 25 },
    { "BGM 27", 2, -1, 8, "\x83\xA9 Server Breach\0Carmina Gadelica", 26 },
    { "BGM 28", 2, -1, 1, "Grunty Ranch\0", 27 },
    { "BGM 29", 5, -1, 9, "Boss\0Cubia First Form", 28 },
    { "BGM 30", 6, 10, 5, "Movie\0BlackRose", 29 },
    { "BGM 31", 2, -1, 3, "\x83\xB0 Server\0Fort Ouph", 30 },
    { "BGM 32", 3, 8, 0, "Field\0Earth Noon", 31 },
    { "BGM 33", 3, 7, 4, "Field\0Wasteland Rain", 32 },
    { "BGM 34", 5, -1, 4, "Eight Phases\0Phase 4 Fidchell", 33 },
    { "BGM 35", 2, -1, 9, "\x83\xB0 Server Breach\0Fort Ouph", 34 },
    { "BGM 36", 5, -1, 5, "Eight Phases\0Phase 5 Gorre", 35 },
    { "BGM 37", 1, -1, 3, "Bonus Track\0Cyan", 36 },
    { "BGM 38", 5, -1, 91, "Mysterious Beast\0", 37 },
    { "BGM 39", 3, 3, 2, "Field\0Desert Night", 38 },
    { "BGM 40", 3, 0, 0, "Field\0Red Heat Noon", 39 },
    { "BGM 41", 3, 5, 2, "Field\0Snow Field Night", 40 },
    { "BGM 42", 3, 9, 4, "Field\0Humus Rain", 41 },
    { "BGM 43", 2, -1, 4, "\x83\xB6 Server\0Lia Fail", 42 },
    { "BGM 44", 5, -1, 12, "Boss\0Cubia Final Form", 43 },
    { "BGM 45", 5, -1, 6, "Eight Phases\0Phase 6 Macha", 44 },
    { "BGM 46", 5, -1, 7, "Eight Phases\0Phase 7 Tarvos", 45 },
    { "BGM 47", 5, -1, 8, "Eight Phases\0Phase 8 Corbenik1", 46 },
    { "BGM 48", 5, -1, 8, "Eight Phases\0Phase 8 Corbenik2", 47 },
    { "BGM 49", 1, -1, 4, "Bonus Track\0Cat Tank", 48 },
    { "BGM 50", 1, -1, 5, "Bonus Track\0.hack", 49 },
    { "Original 01", 1, -1, 0, "Desktop\0ALTIMIT Default", 50 },
    { "BGM 51", -1, -1, -1, "Yasashii Yoake\0by See-Saw", 51 },
    { DESKTOP_MEDIA_END, -1, -1, -1, "\0", 0 },
};

int MAX_WAVE_LIST_NUM = static_cast<int>(std::size(Wave)) - 1;

#ifdef PC_PORT
#include "pc_text.h"
#include "source/wavetbl_registry.inc" // (the asset tools' text and tables)
#endif
