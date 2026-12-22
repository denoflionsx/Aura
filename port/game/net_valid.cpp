// Bounds for what other players' games send: indices into this game's tables (items, equipment,
// enemies, entities, bodies, classes). Players in a session share their game data (the content
// fingerprint, docs/online.md: mods), so the tables are the same on both sides; these guard against
// a game that sends something else (a bug, a tampered copy), which would otherwise write past an
// array (a key item's count is impItemList[id]) or read a table out of its bounds.
//
// The sizes are the tables' own (game/include/source/*_text.inc); a mod's TEXT patch can't change
// them (a table whose size differs is left as it is: port/assets/text.cpp). Its weapons.json adds past them.
#include "portability.h"

bool PC_AddedWeaponKnown(int category, int id); // weapons.cpp: a mod's weapon (weapons.json), its mod loaded

namespace {

// Equipment categories 0-5 (a class's weapons) and 6-9 (head, body, arm, leg): ccGetEquipParam.
const int kEquipCount[10] = { 82, 77, 97, 75, 74, 76, 69, 68, 67, 68 };
// Item categories 10-15 (itemTblR, D, U, X, T, E): ccGetItemParam. 15 is the key items, whose count
// is ccSaveData::impItemList[320].
const int kItemCount[6] = { 24, 72, 34, 3, 22, 291 };
const int kEnemies = 303;  // enemyTbl
const int kGimmicks = 45;  // gimmickTbl
const int kNpcs = 175;     // npcTbl
const int kBodies = 18;    // port/game/body.cpp kBodies
const int kClasses = 6;

} // namespace

// An item or a piece of equipment by category and id (a trade's, a drop's, a loot roll's).
extern "C" int PC_NetItemValid(int category, int id)
{
    if (id < 0) {
        return 0;
    }
    if (category >= 0 && category < 10) {
        return id < kEquipCount[category] || PC_AddedWeaponKnown(category, id);
    }
    if (category >= 10 && category < 16) {
        return id < kItemCount[category - 10];
    }
    return 0;
}

// An entity the leader's game made (ccEntryCtrl::entryObject: type 0 enemy, 1 gimmick, 2 NPC).
extern "C" int PC_NetEntryValid(int type, int id)
{
    switch (type) {
    case 0:
        return id >= 0 && id < kEnemies;
    case 1:
        return id >= 0 && id < kGimmicks;
    case 2:
        return id >= 0 && id < kNpcs;
    default:
        return 0;
    }
}

extern "C" int PC_NetBodyValid(int body)
{
    return body >= 0 && body < kBodies;
}

extern "C" int PC_NetClassValid(int job)
{
    return job >= 0 && job < kClasses;
}

// A class's weapon (-1: none).
extern "C" int PC_NetWeaponValid(int job, int weapon)
{
    return weapon == -1 || (PC_NetClassValid(job) && PC_NetItemValid(job, weapon));
}

// A piece of armour by slot (0 head, 1 body, 2 arm, 3 leg; -1: none).
extern "C" int PC_NetArmourValid(int slot, int id)
{
    return id == -1 || (slot >= 0 && slot < 4 && id >= 0 && id < kEquipCount[6 + slot]);
}
