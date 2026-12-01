#ifndef IMOQ_CONSTANTS_H
#define IMOQ_CONSTANTS_H

#include "types.h"

namespace imoq {

// PlayStation 2 video timing and play-time limits (60 frames/sec NTSC)
inline constexpr int kFramesPerSecond = 60;
inline constexpr int kFramesPerMinute = kFramesPerSecond * 60; // 3,600
inline constexpr int kFramesPerHour = kFramesPerMinute * 60; // 216,000
inline constexpr int kMaxPlayTimeFrames = 999 * kFramesPerHour + 59 * kFramesPerMinute + 59 * kFramesPerSecond; // 215,999,940

// Volume & progression limits
inline constexpr int kVolumeCount = 4;
inline constexpr int kUnifiedSaveVolume = 4;
inline constexpr int kUnifiedSaveDirIndex = 3; // "/BASLUS-20564DOTHACK"

// Save data & memory card constants
inline constexpr int kSaveSlotCount = 12;
inline constexpr int kMemoryCardPortCount = 2;
// Retail 683 KB, plus one 1 KB cluster and half a directory cluster per slot's extension file
// Per slot: the 1 KB extension file and its directory entry
inline constexpr int kSaveExtensionKb = kSaveSlotCount * 3 / 2;
inline constexpr int kSaveRequiredKb = 683 + kSaveExtensionKb;

// Party & character table counts
inline constexpr int kTotalCharacterCount = 21; // Kite (0) + 20 party members (1..20)
inline constexpr int kPartyMemberCount = 20; // SPC IDs 1..20
inline constexpr int kActivePartyMax = 3;
// Initial character registry slots (player, party, event characters); it grows past this
inline constexpr int kSpcRegistryMax = 5;
inline constexpr int kMaxLevel = 99;
// Character limits (stored in signed shorts)
inline constexpr int kMaxHP = 9999;
inline constexpr int kMaxSP = 999;
inline constexpr int kMaxStat = 999; // battle abilities, attributes and tolerances
inline constexpr int kMaxDamage = 9999; // per hit
inline constexpr int kMaxGold = 9999999; // the seven digits the gold display shows
inline constexpr int kExpPerLevel = 1000; // experience resets each level
inline constexpr int kPlayerInventoryMax = 99;
// Shared item storage slots: the retail save holds 99, the save extension the rest.
inline constexpr int kSharedStorageSlots = 198;
inline constexpr int kSpcInventoryMax = 40;
inline constexpr int kSpcSkillMax = 20;
inline constexpr int kImportantItemMax = 320;
inline constexpr int kDefaultPlayerItemSlots = 24;
inline constexpr int kDefaultSpcItemSlots = 10;

// World / server / town constants
inline constexpr int kServerCount = 5;
inline constexpr int kTownCount = 5;
inline constexpr int kDungeonTypeCount = 11;
inline constexpr int kGruntyGrowthSlots = 5;
// Chaos Gate keyword IDs: one bit each in ccSaveData::wordList
inline constexpr int kKeywordCount = 480;

// Default map grid sizes; FIELD and DUNGEON size their grids from these at runtime.
inline constexpr int kFieldChipGrid = 40; // chips per side of a generated field (FIELD)
inline constexpr int kDungeonLayoutCells = 80; // layout cells per side of a dungeon floor (DUNGEON)
inline constexpr int kDungeonFloors = 10; // minimum floors per dungeon; edit data can add more
inline constexpr int kDungeonRoomsPerFloor = 15; // minimum rooms per floor; edit data can add more

// Event script bank layout
inline constexpr int kEventFlagCount = 512;
inline constexpr int kEventBankStride = 100;
inline constexpr int kEventBankSize = 50;
// Steps per event: bits 0-61 of its save flag word (62 and 63 are the complete/locked bits)
inline constexpr int kEventStepMax = 62;
inline constexpr int kMailBankStart = 400;
inline constexpr int kMailBankEnd = 500;
inline constexpr slong kEventCompleteBit = 1LL << 62; // 0x4000000000000000
inline constexpr slong kEventLockedBit = static_cast<slong>(1ULL << 63); // 0x8000000000000000

// Stream & voice table dimensions

// UI & rendering constants
inline constexpr int kFullAlpha = 0x80;
inline constexpr unsigned int kFadeBlack = 0x80000000u;
inline constexpr unsigned int kFadeWhite = 0x80FFFFFFu;

// Item category IDs
enum ItemCategory : int {
    kCatWeaponBlade = 0,
    kCatWeaponHeavyBlade = 1,
    kCatWeaponTwinBlade = 2,
    kCatWeaponHeavyAxe = 3,
    kCatWeaponLongArm = 4,
    kCatWeaponWavemaster = 5,
    kCatArmorHead = 6,
    kCatArmorBody = 7,
    kCatArmorHands = 8,
    kCatArmorFeet = 9,
    kCatConsumable = 10,
    kCatScroll = 11,
    kCatTreasure = 12,
    kCatTool = 13,
    kCatGruntyFood = 14,
    kCatKeyItem = 15,
};

// Game status codes (ccGame::status)
enum GameStatus : int {
    kGameStatusBoot = 0,
    kGameStatusDemo = 1,
    kGameStatusDesktop = 2,
    kGameStatusToppage = 3,
    kGameStatusNewGame = 4,
    kGameStatusInGame = 5,
};

// Scene change request IDs (ccGame::ChangeRequest)
enum SceneRequest : int {
    kReqRestart = 1,
    kReqDemo = 2,
    kReqDesktop = 3,
    kReqToppage = 4,
    kReqNewGame = 5,
    kReqGameCtrl = 6,
};

// Mathematical constants (single precision for R5900 FPU)
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;
inline constexpr float kHalfPi = 1.57079632679489661923f;

} // namespace imoq

#endif
