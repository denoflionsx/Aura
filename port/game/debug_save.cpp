// Debug "save anywhere" (F5, port/ps2/libmc.cpp): a copy of the game's live save data and the
// slot summary the save screen would write with it (sdmng.cpp, cases 12/13). Compiled with
// the game's flags so it sees the game's ccSaveData layout.
#include "portability.h" // decomp headers use its macros in inline code
#include "source/ccSaveData.h"
#include "source/sdmng.h"

#include <cstring>

int PC_ServerSave(); // net_saves.cpp

int game_save_snapshot(void* data, int capacity, void* info_out) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_save_snapshot)
{
    if (PC_ServerSave()) { // a server's character: saved there (or not at all), never to the card
        return -2;
    }
    // (saveData is never null on PC: a zeroed save until a game loads; no character, no game)
    if (!saveData || capacity < PC_SAVE_FILE_SIZE || !saveData->spcParam[0].base.name || saveData->spcParam[0].base.level <= 0) {
        return -1;
    }
    PC_SaveDataPack(saveData, static_cast<unsigned char*>(data)); // the file's layout, the PS2's (sdmng.cpp)
    unsigned short sum = PC_SaveDataSum(static_cast<const unsigned char*>(data));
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
    return PC_SAVE_FILE_SIZE;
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
