// Debug "save anywhere" (F5, port/ps2/libmc.cpp): a copy of the game's live save data and the
// slot summary the save screen would write with it (sdmng.cpp, cases 12/13). Compiled with
// the game's flags so it sees the game's ccSaveData layout.
#include "portability.h" // decomp headers use its macros in inline code
#include "source/ccSaveData.h"
#include "source/savext.h"
#include "source/sdmng.h"

#include <cstring>

int PC_ServerSave(int card); // net_saves.cpp
void PC_SaveOwnStory(int on); // net_story.cpp: online, a borrowed story stays out of the save

static_assert(PC_SAVE_SLOT_FILE_SIZE == 0x8530 + 0x854, "the runtime splits the snapshot there (ps2::kSaveSlotFileSize)");

int game_save_snapshot(void* data, int capacity, void* info_out) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_save_snapshot)
{
    if (PC_ServerSave(-1)) { // a server's character: saved there alone (this key overwrites its file without asking)
        return -2;
    }
    // (saveData is never null on PC: a zeroed save until a game loads; no character, no game)
    if (!saveData || !saveDataEx || capacity < PC_SAVE_SLOT_FILE_SIZE || !saveData->spcParam[0].base.name || saveData->spcParam[0].base.level <= 0) {
        return -1;
    }
    // As the save screen writes a slot (sdmng.cpp, WriteSlot): ccSaveData and ccSaveDataEx in the
    // PS2's layout, their checksum over both, then the save extension (dhextNN) after them.
    struct OwnStory {
        OwnStory() { PC_SaveOwnStory(1); }
        ~OwnStory() { PC_SaveOwnStory(0); }
    } ownStory;
    unsigned char* file = static_cast<unsigned char*>(data);
    ccSyncExtensionToSave();
    const int ext = saveExt.Write(file + PC_SAVE_SLOT_FILE_SIZE, capacity - PC_SAVE_SLOT_FILE_SIZE);
    if (ext < 0) {
        return -1;
    }
    PC_SaveDataPack(saveData, file);
    PC_SaveDataExPack(saveDataEx, file + PC_SAVE_FILE_SIZE);
    unsigned short sum = 0;
    for (int i = 0; i < PC_SAVE_SLOT_FILE_SIZE; i++) {
        sum = static_cast<unsigned short>(sum + file[i]);
    }
    ccSaveDataInfo info;
    std::memset(&info, 0, sizeof(info));
    info.status = 1;
    info.level = saveData->spcParam[0].base.level;
    if (saveData->spcParam[0].base.name) {
        std::strncpy(info.name, saveData->spcParam[0].base.name, sizeof(info.name) - 1);
    }
    info.playtime = saveData->playTime;
    info.clearFlag = saveData->clearFlag;
    info.parodyFlag = saveData->parodyFlag;
    info.sum = sum;
    std::memcpy(info_out, &info, sizeof(info));
    return PC_SAVE_SLOT_FILE_SIZE + ext;
}

int game_save_info_size() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_save_info_size)
{
    return static_cast<int>(sizeof(ccSaveDataInfo));
}

// A save file in this build's ccSaveData layout (modern builds wrote those before saves kept the
// PS2's: wider, the characters' name pointers native) in the file's layout. libmc.cpp converts any
// on the card the first time the game looks at it, and puts the checksum right.
int game_save_migrate(const void* in, int in_size, void* out, int out_capacity) // the game's hook
{
    if (in_size != static_cast<int>(sizeof(ccSaveData)) || in_size == PC_SAVE_FILE_SIZE || out_capacity < PC_SAVE_FILE_SIZE) {
        return 0;
    }
    static char native[sizeof(ccSaveData)] __attribute__((aligned(16)));
    std::memcpy(native, in, sizeof(ccSaveData));
    PC_SaveDataPack(reinterpret_cast<ccSaveData*>(native), static_cast<unsigned char*>(out));
    return PC_SAVE_FILE_SIZE;
}
