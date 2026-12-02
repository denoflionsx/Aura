#include <iterator>
#include "source/namemsg.h"
#include "source/desktop_media.h"
#include "source/MediaTbl.h"

StrData Stream[] = {
    { "Movie 01", "Opening: Epitaph\0of Twilight", 2 },
    { "Movie 02", "In the Dungeon\0Girl Chased", 3 },
    { "Movie 03", "Girl's Return\0Book Entrusted", 4 },
    { "Movie 04", "Enemy's Return\0Death of Orca", 5 },
    { "Movie 05", "Friend or Foe?\0Woman in White", 6 },
    { "Movie 06", "First Comrade\0BlackRose", 7 },
    { "Movie 07", "In the Sanctum\0Goblin", 8 },
    { "Movie 08", "White Knight\0Data Bug", 9 },
    { "Movie 09", "Power Given\0Data Drain!", 10 },
    { "Movie 10", "In the Sanctum\0Rage", 11 },
    { "Movie 11", "White Knight and\0Mysterious Woman", 12 },
    { "Movie 12", "In Mac Anu\0Mia and Elk", 13 },
    { "Movie 13", "Balmung and\0Virus Core", 16 },
    { "Movie 14", "The Girl and\0Unknown Enemy", 14 },
    { "Movie 15", "Phase 1 Skeith\0Arrival", 17 },
    { "Movie 16", "Phase 1 Skeith\0Epitaph in Stone", 18 },
    { "Movie 17", "Phase 1 Skeith\0Data Drain!", 20 },
    { "Movie 18", "Unknown Monster\0Birth of Cubia", 15 },
    { "Movie 19", "Vol. 1\0Summary", 23 },
    { "Movie 20", "Birth of Cubia\0A Reflection", 24 },
    { "Movie 21", "In the Dungeon\0Their Decision", 25 },
    { "Movie 22", "With BlackRose\0Reunion Balmung", 26 },
    { "Movie 23", "At Flat Stage\0Lios", 27 },
    { "Movie 24", "Phase 2 Innis\0Mirage", 28 },
    { "Movie 25", "Phase 2 Innis\0Return of Mirage", 29 },
    { "Movie 26", "Phase 2 Innis\0Arrival", 36 },
    { "Movie 27", "Phase 2 Innis\0Red Dragon", 39 },
    { "Movie 28", "Phase 2 Innis\0The Giant", 40 },
    { "Movie 29", "Phase 2 Innis\0Guard Dog of Hell", 41 },
    { "Movie 30", "Phase 2 Innis\0Epitaph in Stone", 37 },
    { "Movie 31", "Phase 2 Innis\0Epitaph Destroyed", 38 },
    { "Movie 32", "Reunion with Girl\0Arrival of Cubia", 30 },
    { "Movie 33", "Cubia\0Flame of Ruin", 48 },
    { "Movie 34", "Cubia\0Retreat", 49 },
    { "Movie 35", "Net Slum\0Helba", 31 },
    { "Movie 36", "Net Slum\0Balmung and Lios", 32 },
    { "Movie 37", "Net Slum\0The Change", 33 },
    { "Movie 38", "Phase 3 Magus\0Arrival", 43 },
    { "Movie 39", "Phase 3 Magus\0Epitaph in Stone", 44 },
    { "Movie 40", "Phase 3 Magus\0Epitaph Destroyed", 45 },
    { "Movie 41", "Net Slum\0Destruction", 34 },
    { "Movie 42", "Carmina Gadelica\0Destruction", 35 },
    { "Movie 43", "Vol. 2\0Summary", 52 },
    { "Movie 44", "Carmina Gadelica\0Reflection", 53 },
    { "Movie 45", "Carmina Gadelica\0Mia", 54 },
    { "Movie 46", "Carmina Gadelica\0Lost Sheep", 55 },
    { "Movie 47", "In the Dungeon\0Balmung in Danger", 56 },
    { "Movie 48", "New Comrade\0Balmung", 57 },
    { "Movie 49", "In the Sanctum\0The Decision", 58 },
    { "Movie 50", "Helba's Message\0Fidchell", 59 },
    { "Movie 51", "Phase 4 Fidchell\0Arrival", 66 },
    { "Movie 52", "Phase 4 Fidchell\0Epitaph in Stone", 67 },
    { "Movie 53", "Phase 4 Fidchell\0Prophecy and Ruin", 60 },
    { "Movie 54", "Fort Ouph\0Change in Mia", 61 },
    { "Movie 55", "Reunion with Girl\0Cubia Returns", 62 },
    { "Movie 56", "Cubia 2\0Flame of Ruin", 73 },
    { "Movie 57", "Cubia 2\0Retreat", 74 },
    { "Movie 58", "In Net Slum\0Conditions", 63 },
    { "Movie 59", "Helba's Message\0Gorre", 64 },
    { "Movie 60", "Phase 5 Gorre\0Epitaph in Stone", 69 },
    { "Movie 61", "Phase 5 Gorre\0Destruction", 70 },
    { "Movie 62", "Phase 5 Gorre\0Attack", 71 },
    { "Movie 63", "Lingering Victory\0Real Rules", 65 },
    { "Movie 64", "Vol. 1 thru 3\0Reflections", 78 },
    { "Movie 65", "Fall of Mia\0Transformation", 79 },
    { "Movie 66", "Phase 6 Macha\0Awakening", 80 },
    { "Movie 67", "Phase 6 Macha\0Arrival", 95 },
    { "Movie 68", "Phase 6 Macha\0Epitaph Destroyed", 97 },
    { "Movie 69", "Mia Dissappears\0Elk's Sorrow", 81 },
    { "Movie 70", "Reunion with Girl\0Cubia's Attack", 82 },
    { "Movie 71", "Cubia 3\0Retreat", 109 },
    { "Movie 72", "Phase 7 Tarvos\0Arrival", 99 },
    { "Movie 73", "Phase 7 Tarvos\0Epitaph Destroyed", 101 },
    { "Movie 74", "Phase 7 Tarvos\0Wave of Drop", 102 },
    { "Movie 75", "Phase 7 Tarvos\0Scapegoat", 103 },
    { "Movie 76", "Harald's Musing\0Aura's Words", 83 },
    { "Movie 77", "Fall of Harald\0Arrival of Cubia", 84 },
    { "Movie 78", "Cubia 4\0Roar", 85 },
    { "Movie 79", "Cubia 4\0Light of Ruin", 111 },
    { "Movie 80", "Bracelet Unmade\0Last of Cubia", 86 },
    { "Movie 81", "Phase 8 Corbenik\0Arrival", 105 },
    { "Movie 82", "Phase 8 Corbenik\0Transformation", 106 },
    { "Movie 83", "Phase 8 Corbenik\0Absolute Shield", 94 },
    { "Movie 84", "Corbenik Battle\0Aura and Comrades", 87 },
    { "Movie 85", "Corbenik Battle\0Server Disaster", 88 },
    { "Movie 86", "Corbenik Battle\0Drain Heart", 89 },
    { "Movie 87", "Corbenik Battle\0Fallen Comrades", 90 },
    { "Movie 88", "The Last Battle\0Death of Aura", 91 },
    { "Movie 89", "The Return\0Rebirth", 93 },
    { "Movie 90", "Remembrance\0Tsukasa", 127 },
    { "Movie 91", "Remembrance\0Sora and BT", 128 },
    { "Movie 92", "Remembrance\0Meeting", 129 },
    { "Movie 93", "Remembrance\0Crim and Sora", 130 },
    { "Movie 94", "Sora\0Free", 126 },
    { "Movie 95", "In the Dungeon\0Wandering Elk", 131 },
    { "Movie 96", "In the Dungeon\0Bear", 132 },
    { "Movie 97", "In the Dungeon\0Terajima Ryoko", 133 },
    { "Movie 98", "In the Dungeon\0Ryoko & BlackRose", 134 },
    { "Movie 99", "In the Dungeon\0Arrival of Macha", 135 },
    { "Movie 100", "In the Dungeon\0Invitation", 136 },
    { "Movie 101", "Dawn Wanderer\0Transformation", 137 },
    { "Movie 102", "Temptress Lover\0Rebirth of Mia", 138 },
    { DESKTOP_MEDIA_END, "NULL", -1 },
};

int ccGetMovieCount()
{
    return static_cast<int>(std::size(Stream)) - 1;
}

int ccGetMovieClearVolume(int index)
{
    constexpr int kVolEndIndex[] = { 18, 42, 63 };
    for (int vol = 0; vol < static_cast<int>(std::size(kVolEndIndex)); ++vol) {
        if (index < kVolEndIndex[vol]) {
            return vol + 1;
        }
    }
    return 4;
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/MediaTbl_registry.inc" // (the asset tools' text and tables)
#endif
