#include <vector>
#include "source/testhook.h"
#include "pc_exec_assets.h"
#include "imoq/text.h"

#include "string.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/mcard.h"
#include "system/sysmem.h"
#include "source/mother.h"
#include "source/dtmenu.h"
#include "source/savext.h"
#include "source/sdmng.h"
#include "source/world_man.h"
int PC_WorldEnter(); // port/game/net_saves.cpp: a server's character in place of the card's

volatile imoq::TestHook ccTestHook;
const imoq::TestWorldHooks* ccTestWorld = nullptr;

namespace {

// Memory card port the test commands and boot load use (the driver's choice, slot 1 by default)
int TestPort()
{
    return ccTestHook.cardPort == 1 ? 1 : 0;
}
constexpr int kResultOk = 1;

// Result codes for TestCommand::SaveExtCheck; each names the step that failed.
enum SaveExtCheckError : int {
    kNoSaveDirectory = -1,
    kWriteFailed = -2,
    kNotCleared = -3,
    kReadFailed = -4,
    kKeywordLost = -5,
    kEventBitLost = -6,
    kStorageLost = -7,
    kEnemyRecordLost = -8,
    kEventRecordLost = -9,
    kTableValueLost = -10,
    kKeyItemLost = -11,
    kTradeCountLost = -12,
    kNoTestSlot = -13,
    kEventStepLost = -14,
    kBbsKeysCollide = -15,
    kRoundTripFailed = -16,
    kNewFormatAccepted = -18,
    kOverflowAccepted = -19,
    kMalformedAccepted = -20,
    kUnreadableExtensionLoaded = -22,
    kGameChangedByFailedLoad = -23,
    kNotSavePoint = -24,
};

// Live allocations while the driver tracks them (TestHook::trackAllocs), by address
struct AllocRecord {
    void* adrs; // nullptr: empty; kFreed: a freed entry probing must pass over
    usize size;
    void* caller;
    int cycle;
};
constexpr int kAllocSlots = 16384;
void* const kFreed = reinterpret_cast<void*>(1);
AllocRecord allocRecords[kAllocSlots];

unsigned int AllocSlot(void* adrs)
{
    return ((reinterpret_cast<upointer>(adrs) >> 4) * 2654435761u) % kAllocSlots;
}

void ObserveAlloc(void* adrs, usize size, void* caller)
{
    unsigned int slot = AllocSlot(adrs);
    for (int probe = 0; probe < kAllocSlots; probe++, slot = (slot + 1) % kAllocSlots) {
        AllocRecord& r = allocRecords[slot];
        if (r.adrs == nullptr || r.adrs == kFreed || r.adrs == adrs) {
            r = { adrs, size, caller, ccTestHook.allocCycle };
            return;
        }
    }
    ccTestHook.allocOverflow = 1;
}

void ObserveFree(void* adrs)
{
    unsigned int slot = AllocSlot(adrs);
    for (int probe = 0; probe < kAllocSlots; probe++, slot = (slot + 1) % kAllocSlots) {
        AllocRecord& r = allocRecords[slot];
        if (r.adrs == nullptr) {
            return;
        }
        if (r.adrs == adrs) {
            r.adrs = kFreed;
            return;
        }
    }
}

// Groups live allocations made in tracking cycles first..last by caller and reports the callers
// holding the most bytes
int AllocCensus(int first, int last)
{
    constexpr int kCallers = 64;
    void* callers[kCallers] = {};
    int counts[kCallers] = {};
    usize bytes[kCallers] = {};
    for (const AllocRecord& r : allocRecords) {
        if (r.adrs == nullptr || r.adrs == kFreed || r.cycle < first || r.cycle > last) {
            continue;
        }
        void* caller = r.caller;
        int row = 0;
        while (row < kCallers && callers[row] != caller && callers[row] != 0) {
            row++;
        }
        if (row == kCallers) {
            continue;
        }
        callers[row] = caller;
        counts[row]++;
        bytes[row] += r.size;
    }
    for (int out = 0; out < imoq::kAllocCensusRows; out++) {
        int best = -1;
        for (int row = 0; row < kCallers; row++) {
            if (callers[row] && (best < 0 || bytes[row] > bytes[best])) {
                best = row;
            }
        }
        ccTestHook.censusCaller[out] = best >= 0 ? callers[best] : nullptr;
        ccTestHook.censusCount[out] = best >= 0 ? counts[best] : 0;
        ccTestHook.censusBytes[out] = best >= 0 ? static_cast<int>(bytes[best]) : 0;
        if (best >= 0) {
            callers[best] = 0;
        }
    }
    return kResultOk;
}

// Selects slot on the test port and reads its directory's slot table. With create set, prepares
// the card for saving as the save menu does; otherwise a missing directory just fails.
bool OpenCard(int slot, bool create)
{
    saveSys->port = TestPort();
    saveSys->fileNum = slot;
    if (!create) {
        return saveSys->ReadInfo();
    }
    // As the save menu does: acknowledges a newly inserted card. An unformatted card (a new
    // emulator card) holds no data, so it is formatted, as the menu would offer to.
    if (ccMc->CheckPort(TestPort(), 0) == 2 && ccMc->Format(TestPort(), 0) == 8) {
        return false;
    }
    if (saveSys->ReadInfo()) {
        return true;
    }
    const int made = ccMc->MakeDir(TestPort(), 0);
    return made != 9 && made != 6;
}

// Saving checks use slot 1 of the test-only save directory (ccTestSaveDirActive), never the
// player's; without that directory they refuse to run.
bool OpenTestSlot()
{
    return ccTestSaveDirActive() && OpenCard(0, true);
}

int WriteTestSave()
{
    return saveSys->WriteSlot();
}

int SaveExtCheck()
{
    const int keyword = ccKeywordIdLimit() + 5;
    const int grp = 7;
    const int bit = ccEventStepBit(imoq::kEventStepMax + 3);
    const int storageSlot = std::ssize(saveData->plItemList) + 10;
    const ccItemList stored = { 3, 10, 7 };
    const int enemy = static_cast<int>(sizeof(saveData->enemyKillCount)) + 4; // past the retail table
    const int lateEvent = static_cast<int>(sizeof(saveData->eventFlag) / sizeof(slong)) + 88;
    const int lateStatus = static_cast<int>(sizeof(saveData->eventStatus)) + 10;

    if (!OpenTestSlot()) {
        return kNoTestSlot;
    }
    ccLearnKeyword(keyword);
    ccSetEventBit(grp, bit, true);
    ccSharedStorage()[storageSlot] = stored;
    saveData->AddEnemyKill(enemy);
    saveData->AddEnemyKill(enemy);
    saveData->SetEnemyKillArea(enemy, 1, 2, 3, 4);
    ccSetEventBit(lateEvent, 5, true);
    ccSetEventBit(lateEvent, 62, true); // complete
    ccSetEventStatus(lateStatus, 3);
    const int lateWallpaper = static_cast<int>(sizeof(saveData->dtWallpaperList) * 8) + 7;
    SetDesktopUnlocked(saveData, saveData->dtWallpaperList, SaveTable::Wallpaper, lateWallpaper);
    ccSetBbsState(saveData, 2, static_cast<int>(std::size(saveData->bbsList[0])) + 12, 3);
    const int keyItem = std::ssize(saveData->KeyItems()) - 1; // the last key item, past the retail table when there are more than 320
    saveData->AddItem(0, 15, keyItem, 2);
    saveData->AddTradeCount(4, 25); // party member past the retail slots
    saveData->AddTradeCount(4, 25);
    saveData->SetTradeCount(8, 300, 7); // NPC without a retail slot
    // Counters, quantities and earlier event steps carry over from the loaded slot, so compare
    // against what is being saved
    const int kills = ccEnemyKills(enemy);
    const int keyCount = saveData->GetItemNum(0, 15, keyItem);
    const slong lateEventWord = ccEventWordValue(lateEvent);
    const int memberTrades = saveData->CheckTradeCount(4, 25);

    if (WriteTestSave() != 0x101C) {
        return kWriteFailed;
    }

    saveExt.Clear();
    ccSyncExtensionFromSave();
    if (ccKeywordKnown(keyword) || ccCheckEventBit(grp, bit) || ccSharedStorage()[storageSlot].id >= 0 || ccEnemyKills(enemy) || ccEventWordValue(lateEvent)
        || ccEventStatus(lateStatus) || WallOn(saveData, lateWallpaper)) {
        return kNotCleared;
    }

    // Reload the slot table from the card so the checksum comparison uses what was written
    if (!saveSys->ReadInfo() || saveSys->ReadSlot() != 0x1017) {
        return kReadFailed;
    }
    if (!ccKeywordKnown(keyword)) {
        return kKeywordLost;
    }
    if (!ccCheckEventBit(grp, bit)) {
        return kEventBitLost;
    }
    const ccItemList& back = ccSharedStorage()[storageSlot];
    if (back.id != stored.id || back.category != stored.category || back.num != stored.num) {
        return kStorageLost;
    }
    const short* area = saveData->GetEnemyKillArea(enemy);
    if (ccEnemyKills(enemy) != kills || area[0] != 1 || area[1] != 2 || area[2] != 3 || area[3] != 4) {
        return kEnemyRecordLost;
    }
    if (ccEventWordValue(lateEvent) != lateEventWord || ccEventStatus(lateStatus) != 3) {
        return kEventRecordLost;
    }
    if (saveData->CheckTradeCount(4, 25) != memberTrades || saveData->CheckTradeCount(8, 300) != 7) {
        return kTradeCountLost;
    }
    if (saveData->GetItemNum(0, 15, keyItem) != keyCount) {
        return kKeyItemLost;
    }
    if (!WallOn(saveData, lateWallpaper) || ccBbsState(saveData, 2, static_cast<int>(std::size(saveData->bbsList[0])) + 12) != 3) {
        return kTableValueLost;
    }

    // An extension file from a newer build fails the load and leaves the game as it was; saving
    // again replaces it
    const unsigned int future[] = { 0x58514D49, 99, 0 };
    if (ccMc->SlotWrite(TestPort(), saveSys->fileNum, ccMcard::kSlotExt, future, sizeof(future)) != 0) {
        return kWriteFailed;
    }
    ccSetEventStatus(lateStatus, 9);
    if (saveSys->ReadSlot() == 0x1017) {
        return kUnreadableExtensionLoaded;
    }
    if (ccEventStatus(lateStatus) != 9) {
        return kGameChangedByFailedLoad;
    }
    if (WriteTestSave() != 0x101C || !saveSys->ReadInfo() || saveSys->ReadSlot() != 0x1017 || ccEventStatus(lateStatus) != 9) {
        return kReadFailed;
    }
    return kResultOk;
}

// Encoding checks on the live extension and on a file in another format version
int SaveFormatCheck()
{
    const int grp = 9;
    ccSetEventBit(grp, ccEventStepBit(125), true);
    ccSetEventBit(grp, ccEventStepBit(126), true);
    ccSetEventBit(grp, ccEventStepBit(400), true);
    if (!ccCheckEventBit(grp, ccEventStepBit(125)) || !ccCheckEventBit(grp, ccEventStepBit(126)) || !ccCheckEventBit(grp, ccEventStepBit(400))) {
        return kEventStepLost;
    }

    ccSetBbsState(saveData, 0, 4097, 3);
    ccSetBbsState(saveData, 1, 4097, 7);
    if (ccBbsState(saveData, 0, 4097) != 3 || ccBbsState(saveData, 1, 4097) != 7) {
        return kBbsKeysCollide;
    }

    std::vector<unsigned char> buf(kSaveExtensionMaxBytes);
    const int size = saveExt.Write(buf.data(), buf.size());
    ccSaveExtension copy;
    if (size <= 0 || copy.Read(buf.data(), size) != ccSaveExtension::ReadResult::Ok || copy.tableValues.size() != saveExt.tableValues.size()
        || copy.eventSteps.size() != saveExt.eventSteps.size()) {
        return kRoundTripFailed;
    }

    const u32 legacy[] = { 0x58514D49, 8, 1, 42, 0, 0, 0, 0, 0, 0, 1, 3 };
    if (copy.Read(reinterpret_cast<const u8*>(legacy), sizeof(legacy)) != ccSaveExtension::ReadResult::Ok || !copy.acquisitionOrder.empty()) {
        return kRoundTripFailed;
    }
    copy.Record_Acquisition(10, 5);
    copy.Record_Acquisition(15, 5);
    copy.Record_Acquisition(10, 5);
    u8 updated[sizeof(legacy) + 4 * sizeof(u32)];
    const int written = copy.Write(updated, sizeof(updated));
    if (written != sizeof(updated) || memcmp(updated, legacy, sizeof(legacy)) || copy.Read(updated, written) != ccSaveExtension::ReadResult::Ok
        || copy.keywordBits.size() != 1 || copy.keywordBits.front() != 42 || copy.keyItems.size() != 1 || copy.keyItems.front() != 3
        || copy.Acquisition_Order(10, 5) != 2 || copy.Acquisition_Order(15, 5) != 1 || copy.Acquisition_Order(10, 6) != 0) {
        return kRoundTripFailed;
    }
    if (copy.Read(updated, written - 1) != ccSaveExtension::ReadResult::Malformed || !copy.acquisitionOrder.empty()) {
        return kMalformedAccepted;
    }

    // Short AP01, with ACQ1 appended by a build that preserves the room as opaque data.
    const u32 migrated[] = { 0x58514D49, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0x31305041, 1, 'A', 0, 0, 0, 0, 0x31514341, 1, (10u << 16) | 6 };
    if (copy.Read(reinterpret_cast<const u8*>(migrated), sizeof(migrated)) != ccSaveExtension::ReadResult::Ok || copy.Acquisition_Order(10, 6) != 1
        || copy.archipelago.seed.size() != 1 || copy.archipelago.seed[0] != 'A') {
        return kRoundTripFailed;
    }

    // Preserve every room field, including any beyond those known to this build.
    const u32 room[] = { 0x58514D49, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0x31305041, 1, 'B', 4, 1, 1, 5, 1, 6, 1, 2, 3, 4, 5, 1, 2, 116, 0x12345678 };
    if (copy.Read(reinterpret_cast<const u8*>(room), sizeof(room)) != ccSaveExtension::ReadResult::Ok || !copy.acquisitionOrder.empty()) {
        return kRoundTripFailed;
    }
    copy.Record_Acquisition(10, 6);
    const u32 order[] = { 0x31514341, 1, (10u << 16) | 6 };
    u8 extended[sizeof(room) + sizeof(order)];
    if (copy.Write(extended, sizeof(extended)) != sizeof(extended) || memcmp(extended, room, sizeof(room)) || memcmp(extended + sizeof(room), order, sizeof(order))
        || copy.Read(extended, sizeof(extended)) != ccSaveExtension::ReadResult::Ok || copy.Acquisition_Order(10, 6) != 1) {
        return kRoundTripFailed;
    }

    const unsigned int future[] = { 0x58514D49, 99, 0 };
    if (copy.Read(reinterpret_cast<const unsigned char*>(future), sizeof(future)) != ccSaveExtension::ReadResult::Unsupported) {
        return kNewFormatAccepted;
    }

    if (copy.Read(buf.data(), size - 1) != ccSaveExtension::ReadResult::Malformed || !copy.eventSteps.empty() || !copy.tableValues.empty()) {
        return kMalformedAccepted;
    }
    const u32 bad_count[] = { 0x58514D49, 8, UINT32_MAX };
    if (copy.Read(reinterpret_cast<const u8*>(bad_count), sizeof(bad_count)) != ccSaveExtension::ReadResult::Malformed) {
        return kMalformedAccepted;
    }
    if (saveExt.Write(buf.data(), 16) >= 0) {
        return kOverflowAccepted;
    }
    return kResultOk;
}

int ReadMail(int msg)
{
    // The mail viewer marks an opened mail read unless it already holds a reply choice
    const int state = saveData->GetMailStatus(msg);
    if (game->GetStatus() != 2 || state < 1 || state > 6) {
        return 0;
    }
    if (state != 5 && state != 6) {
        saveData->SetMailStatus(msg, 4);
    }
    return kResultOk;
}

int ReadNews(int news)
{
    // The News app lists delivered items (state 1-2) and marks an opened one read (state 3)
    const int state = saveData->GetWebnewsList(news);
    if (game->GetStatus() != 2 || state < 1 || state > 3) {
        return 0;
    }
    saveData->SetWebnewsState(news, 3);
    return kResultOk;
}

int ReadBbs(int thread, int post)
{
    // The BBS marks a post read (state 3) once it has been opened; locked posts are not listed
    if (game->GetStatus() != 3 || !ccBbsState(saveData, thread, post)) {
        return 0;
    }
    ccSetBbsState(saveData, thread, post, 3);
    return kResultOk;
}
int EventPoint(int num)
{
    for (int i = 0; i < std::ssize(eventMng->evPoint); i++) {
        ccEvPoint* p = eventMng->GetEvPoint(i);
        if (p->evnum == num) {
            return p->floor << 16 | p->block;
        }
    }
    return -1;
}

int RunCommand(imoq::TestCommand command, int arg)
{
    switch (command) {
    case imoq::TestCommand::Save:
        // Where the player can save: the desktop, the top page, or a town (not fields and dungeons)
        if (game->GetStatus() == 5 && game->GetArea() != 0) {
            return kNotSavePoint;
        }
        if (!OpenTestSlot()) {
            return kNoTestSlot;
        }
        return WriteTestSave() == 0x101C ? kResultOk : kWriteFailed;
    case imoq::TestCommand::Load:
        return OpenCard(arg, false) ? saveSys->ReadSlot() : kNoSaveDirectory;
    case imoq::TestCommand::SaveExtCheck:
        return SaveExtCheck();
    case imoq::TestCommand::EnterWorld:
        // As the top page's login (toppage.cpp): a server that keeps characters gets this one, or
        // puts its own in place, first (a new game's first login on the mmo server, gap 3's G1);
        // 2 while its copy is on the way: ask again
        if (PC_WorldEnter()) {
            return 2;
        }
        game->ChangeRequest(5, 8);
        game->ChangeArea(0, saveData->lastTown);
        return kResultOk;
    case imoq::TestCommand::GiveItem:
        saveData->AddItem(0, arg >> 16, arg & 0xFFFF, 1);
        return kResultOk;
    case imoq::TestCommand::ReadMail:
        return ReadMail(arg);
    case imoq::TestCommand::ReadBbs:
        return ReadBbs(arg >> 16, arg & 0xFFFF);
    case imoq::TestCommand::ReadNews:
        return ReadNews(arg);
    case imoq::TestCommand::Operate:
        return eventMng->CheckOperate(arg, 0) ? kResultOk : 0;
    case imoq::TestCommand::EventPoint:
        return EventPoint(arg);
    case imoq::TestCommand::AllocCensus:
        return AllocCensus(arg & 0xFFFF, arg >> 16);
    case imoq::TestCommand::SaveFormatCheck:
        return SaveFormatCheck();
    case imoq::TestCommand::LogOut:
        // Arg 1 is the personal menu's Gate Out, which leaves for the top page
        game->ChangeRequest(arg == 1 ? 4 : 3, 7);
        return kResultOk;
    case imoq::TestCommand::Warp:
        worldman->SetGenerateCode(arg & 0x3FF, (arg >> 10) & 0x3FF, (arg >> 20) & 0x3FF);
        return kResultOk;
    case imoq::TestCommand::EnterDungeon:
    case imoq::TestCommand::GotoRoom:
    case imoq::TestCommand::CheckFloor:
    case imoq::TestCommand::OpenMenu:
    case imoq::TestCommand::TalkTo:
    case imoq::TestCommand::AddMember:
    case imoq::TestCommand::ChaosGate:
    case imoq::TestCommand::Descend:
    case imoq::TestCommand::Attack:
    case imoq::TestCommand::ChangeServer:
    case imoq::TestCommand::FinishTutorialMenu:
    case imoq::TestCommand::RemoveMember:
    case imoq::TestCommand::OpenChest:
    case imoq::TestCommand::FillGateHack:
    case imoq::TestCommand::GotoMarker:
    case imoq::TestCommand::Ascend:
    case imoq::TestCommand::GotoPortal:
    case imoq::TestCommand::GotoSpot:
    case imoq::TestCommand::GotoGlyph:
    case imoq::TestCommand::OpenGimmick:
    case imoq::TestCommand::ActionButton:
    case imoq::TestCommand::MakeRoom:
    case imoq::TestCommand::DataDrain:
        // In-world commands live in the GCMN overlay (testworld.cpp); refused while it is not loaded
        return ccTestWorld ? ccTestWorld->command(command, arg) : 0;
    case imoq::TestCommand::None:
        break;
    }
    return 0;
}

} // namespace

bool ccTestSaveDirActive()
{
    return ccTestArmed() && ccTestHook.testSaveDir;
}

bool ccTestArmed()
{
    return ccTestHook.magic == imoq::kTestHookMagic;
}

bool ccTestBootActive()
{
    return ccTestArmed() && ccTestHook.boot != imoq::TestBoot::Normal;
}

unsigned int ccTestTakePadTap()
{
    if (!ccTestArmed() || !ccTestHook.padTap) {
        return 0;
    }
    const unsigned int tap = ccTestHook.padTap;
    ccTestHook.padTap = 0;
    return tap;
}

bool ccTestSkipStreams()
{
    return ccTestBootActive() && !ccTestHook.playStreams;
}

void ccTestApplyBootOptions()
{
    if (ccTestArmed() && ccTestHook.bootVoice && !PC_Executable_Assets().JapaneseOnly) {
        saveData->voice = ccTestHook.bootVoice - 1;
    }
}

bool ccTestBootNewGame()
{
    return ccTestArmed() && ccTestHook.boot == imoq::TestBoot::NewGame;
}

// TestBoot::LoadSlot: the demo thread requests the load and the save system's thread performs it
// (ccTestRunBootLoad), since that thread is still using the card for its boot check and card
// commands must not interleave.
enum class BootLoad {
    Idle,
    Requested,
    Done,
};
static BootLoad bootLoad = BootLoad::Idle;
static bool bootLoadOk = false;

bool ccTestBootLoadSlot()
{
    if (!ccTestArmed() || ccTestHook.boot != imoq::TestBoot::LoadSlot) {
        return false;
    }
    if (bootLoad == BootLoad::Idle) {
        bootLoad = BootLoad::Requested;
    }
    if (bootLoad != BootLoad::Done) {
        return false;
    }
    if (!bootLoadOk) {
        ccTestHook.boot = imoq::TestBoot::Normal; // try once; the driver reports the failure
    }
    return bootLoadOk;
}

bool ccTestRunBootLoad()
{
    if (bootLoad != BootLoad::Requested) {
        return false;
    }
    const int vol = ccTestHook.bootVolume;
    const int slot = ccTestHook.bootSlot;
    bootLoadOk = vol >= 1 && vol <= imoq::kUnifiedSaveVolume && slot >= 0 && slot < imoq::kSaveSlotCount;
    if (bootLoadOk) {
        saveSys->port = TestPort();
        saveSys->fileNum = slot;
        bootLoadOk = saveSys->ReadInfo(vol) && saveSys->ReadSlot(vol) == 0x1017;
    }
    ccTestHook.result = bootLoadOk ? kResultOk : kReadFailed;
    bootLoad = BootLoad::Done;
    return true;
}

void ccTestTick()
{
    ccTestHook.frames = ccTestHook.frames + 1;
    if (ccTestArmed() && ccTestHook.trackAllocs && !ccAllocObserver) {
        ccAllocObserver = ObserveAlloc;
        ccFreeObserver = ObserveFree;
    }
    ccTestHook.heapUsed = static_cast<u32>(ccHeap::useSize);
    if (saveData) {
        ccTestHook.padOk = saveData->assignPADok;
        ccTestHook.padCancel = saveData->assignPADcancel;
        ccTestHook.erosion = saveData->GetErosion();
    }
    ccTestHook.dtMenuId = dtMenu ? dtMenu->CheckMenuType() : -1;
    ccTestHook.volume = volumeNum;
}

void ccTestOnFrame()
{
    if (ccTestWorld) {
        ccTestWorld->frame();
    }
    if (!ccTestArmed() || ccTestHook.command == imoq::TestCommand::None) {
        return;
    }
    ccTestHook.result = RunCommand(ccTestHook.command, ccTestHook.arg);
    ccTestHook.seq = ccTestHook.seq + 1;
    ccTestHook.command = imoq::TestCommand::None;
}

void ccTestOnScene(int scene)
{
    ccTestHook.scene = scene;
    ccTestHook.playerReady = 0;
    ccTestHook.toppageMode = 0;
    ccTestHook.bbsReady = 0;
    ccTestHook.sceneSerial = ccTestHook.sceneSerial + 1;
}
