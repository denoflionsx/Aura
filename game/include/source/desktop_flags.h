#ifndef DESKTOP_FLAGS_H
#define DESKTOP_FLAGS_H

#include "source/ccSaveData.h"

static inline void SetWallFlag(ccSaveData* data, int id)
{
    data->dtWallpaperList[id / 32] |= 1 << (id % 32);
}

static inline void SetBgmFlag(ccSaveData* data, int id)
{
    data->dtBgmList[id / 32] |= 1 << (id % 32);
}

static inline void SetStrFlag(ccSaveData* data, int id)
{
    data->dtStrList[id / 32] |= 1 << (id % 32);
}

#endif
