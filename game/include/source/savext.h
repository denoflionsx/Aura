#ifndef SAVEXT_H
#define SAVEXT_H

#include <vector>
#include "types.h"
#include "source/constants.h"
#include "source/inventory.h"

#include <span>

class ccSaveData;

// Save data that does not fit the retail ccSaveData layout. It lives in a separate memory card file
// per slot (dhextNN), so retail-layout saves load with an empty extension and older builds simply
// ignore the file.
class ccSaveExtension {
public:
    // Bit n is keyword ID imoq::kKeywordCount + n.
    std::vector<unsigned int> keywordBits;

    // Event flag bits past the retail 64-bit word, per event: bit n of `bits` is flag 64 + n.
    struct EventSteps {
        int grp;
        std::vector<unsigned int> bits;
    };
    std::vector<EventSteps> eventSteps;

    // Shared item storage past the retail ccSaveData::plItemList slots.
    std::vector<ccItemList> storage;

    // Enemies past the retail ccSaveData::enemyKillCount entries: entry n is enemy ID
    // kRetailEnemies + n.
    struct EnemyRecord {
        int kills;
        short area[4]; // server and area words where it was last defeated
    };
    std::vector<EnemyRecord> enemies;

    // Whole flag words for event IDs past the retail ccSaveData::eventFlag table.
    struct EventWord {
        int grp;
        slong word;
    };
    std::vector<EventWord> eventWords;

    // Key item quantities past the retail ccSaveData::impItemList entries.
    std::vector<signed char> keyItems;

    // Values for IDs past the other fixed retail tables (see SaveTable), sparse
    struct TableValue {
        int table;
        int id; // index past the retail table (BBS: thread)
        int sub; // second coordinate (BBS: post), otherwise 0
        int value;
    };
    std::vector<TableValue> tableValues;

    // Event status values past the retail ccSaveData::eventStatus table: entry n is status
    // kRetailEventStatus + n.
    std::vector<signed char> eventStatus;

    // Current stacks and skills, oldest first. Bag groups use the item category.
    static constexpr int Storage = 16;
    static constexpr int Skills = 32; // + character ID
    std::vector<u32> acquisitionOrder;
    void Record_Acquisition(int group, int id, bool present = true);
    int Acquisition_Order(int group, int id) const;

    // The randomizer seed this save is bound to, empty for none (port/game/randomizer.cpp reads it).
    std::vector<u32> randomizer;
    // An Archipelago multiworld's state, when this save plays one (port/game/archipelago.cpp): the
    // room's seed (a save belongs to one room), how many of the items the room sent are in it,
    // the locations found and all of the slot's, and whether the goal was told. A section after the others, so
    // older builds read the rest and leave it.
    struct Archipelago {
        std::vector<char> seed; // (empty: not a multiworld save)
        unsigned int applied = 0;
        bool goal = false;
        std::vector<unsigned int> checked;
        std::vector<unsigned int> locations; // the slot's (gifts are caught while the room is away)
        // The save's counts when it joined the room, which the milestones count from: chests and
        // statues opened, Data Drains, magic portals sealed, areas gated to (itemBoxCount,
        // itemIdolCount, drainCount, circleCount, areaCount). kUnset until the game sets them.
        static constexpr unsigned int kUnset = 0xFFFFFFFFu;
        static constexpr int kBases = 5;
        unsigned int bases[kBases] = { kUnset, kUnset, kUnset, kUnset, kUnset };
        // The room shuffles Data Drain (G11's bracelet then gives no skill: the item does), and
        // the Progressive Sprint items received (0-2). Kept so they hold while not connected.
        unsigned int drainShuffled = 0;
        unsigned int sprint = 0;
        // The goal: the event group of the ending the room asks for (31, Vol. 1's; 116, Vol. 2's).
        // Kept so another volume's ending isn't taken for it while not connected. 0: not known.
        unsigned int ending = 0;
    };
    Archipelago archipelago;

    enum class ReadResult {
        Ok,
        Malformed, // truncated, bad magic or bad section counts
        Unsupported, // another format version
    };

    void Clear();
    // Serialized form, written to the slot's extension file. Returns the byte count written, or -1
    // when `capacity` is too small.
    int Write(unsigned char* out, usize capacity) const;
    // Clears the extension unless the result is Ok.
    ReadResult Read(const unsigned char* in, usize size);

private:
    std::vector<u32> extraSections; // Optional data from other builds.
};

// Leave room for acquisition order even on saves with a full 16 KiB extension.
inline constexpr int kSaveExtensionMaxBytes = 0x8000;

extern ccSaveExtension saveExt;

// Keyword (Chaos Gate word) flags for any ID; IDs past the retail bits use the extension.
bool ccKeywordKnown(int id);
void ccLearnKeyword(int id);

// Event flags by bit index. Bits 0-63 are the retail flag word (62 and 63 are the
// complete/locked status bits); bits from 64 up, any number of them, are stored in the extension.
bool ccCheckEventBit(int grp, int bit);
void ccSetEventBit(int grp, int bit, bool on);

// The flag word for any event ID (bits 0-63, including the complete/locked status bits).
// ccEventWord creates an extension entry on demand; ccEventWordValue only reads.
slong& ccEventWord(int grp);
slong ccEventWordValue(int grp);

// Fixed retail tables whose overflow IDs are kept in the extension.
enum class SaveTable : int {
    Wallpaper = 1, // desktop wallpaper unlock bits (ccSaveData::dtWallpaperList)
    Bgm = 2, // desktop music unlock bits (dtBgmList)
    Movie = 3, // movie unlock bits (dtStrList)
    Mail = 4, // mail status (mailList)
    WebNews = 5, // web news status (webnewsList)
    Bbs = 6, // BBS post read state (bbsList[thread][post])
    Trade = 7, // trade counts without a retail slot (ccSaveData::TradeCountSlot), plus one
    MailOrder = 8, // received mail order past ccSaveData::mailOrderList: mail ID plus one
};

// Value of an overflow ID (0 when never set). Callers handle the retail range themselves.
int ccSaveTableValue(SaveTable table, int id, int sub = 0);
void ccSetSaveTableValue(SaveTable table, int id, int value, int sub = 0);

// Event status counters for any ID.
int ccEventStatus(int id);
void ccSetEventStatus(int id, int value);

// Flag bit for an event step: steps skip the two status bits once past the retail 62.
constexpr int ccEventStepBit(int step)
{
    return step < imoq::kEventStepMax ? step : step + 2;
}

// Enemy kill records for any enemy ID; IDs past the retail table use the extension.
int ccEnemyKills(int id);
void ccAddEnemyKill(int id);
short* ccEnemyKillArea(int id);

// Shared item storage and key item quantities: the retail entries followed by the extension
// entries, kept contiguous at runtime. Call ccSyncExtensionFromSave after the save data is
// loaded or rebuilt, and ccSyncExtensionToSave before it is written or copied.
std::span<ccItemList> ccSharedStorage();
std::span<char> ccKeyItems(); // one quantity per key item (category 15) in the item tables
// Called after the GCMN overlay loads: the item tables live there, so main-program code can only
// learn the key item count then. Until the first call ccKeyItems covers the retail table and any
// saved extension entries.
void ccSetKeyItemCatalogSize(int count);
void ccSyncExtensionFromSave();
void ccSyncExtensionToSave();

#endif
