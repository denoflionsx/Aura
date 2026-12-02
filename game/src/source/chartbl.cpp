#include "source/message.h"
#include "source/common.h"
#include "source/chartbl.h"
#include "source/mother.h"

#include "source/chartbl_text.inc"

ccSpcParamData* ccGetCharTbl(int vol)
{
    if (vol < kMinVolume) {
        vol = kMinVolume;
    }
    else if (vol > kMaxVolume) {
        vol = kMaxVolume;
    }
    return charTblVol[vol - 1];
}

ccSpcParamData* ccGetCurrentCharTbl()
{
    return ccGetCharTbl(volumeNum);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/chartbl_registry.inc" // (the asset overlay's text patching)
#endif
