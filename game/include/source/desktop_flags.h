#ifndef DESKTOP_FLAGS_H
#define DESKTOP_FLAGS_H

#include "source/ccSaveData.h"

static inline void SetWallFlag(ccSaveData* data, int id)
{
    SetDesktopUnlocked(data, data->dtWallpaperList, SaveTable::Wallpaper, id);
}

static inline void SetBgmFlag(ccSaveData* data, int id)
{
    SetDesktopUnlocked(data, data->dtBgmList, SaveTable::Bgm, id);
}

static inline void SetStrFlag(ccSaveData* data, int id)
{
    SetDesktopUnlocked(data, data->dtStrList, SaveTable::Movie, id);
}

#endif
