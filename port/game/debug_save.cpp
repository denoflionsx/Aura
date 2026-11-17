// Debug "save anywhere" (F5, port/ps2/libmc.cpp): a copy of the game's live save data and the
// slot summary the save screen would write with it (sdmng.cpp, cases 12/13). Compiled with
// the game's flags so it sees the game's ccSaveData layout.
#include "portability.h" // decomp headers use its macros in inline code
#include "source/ccSaveData.h"
#include "source/sdmng.h"

#include <cstring>

int game_save_snapshot(void* data, int capacity, void* info_out) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_save_snapshot)
{
    if (!saveData || capacity < static_cast<int>(sizeof(ccSaveData))) {
        return -1;
    }
    std::memcpy(data, saveData, sizeof(ccSaveData));
    unsigned short sum = 0;
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(saveData);
    for (int i = 0; i < static_cast<int>(sizeof(ccSaveData)); i++) {
        sum += bytes[i];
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
    return static_cast<int>(sizeof(ccSaveData));
}

int game_save_info_size() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_save_info_size)
{
    return static_cast<int>(sizeof(ccSaveDataInfo));
}
