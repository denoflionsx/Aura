#ifndef CHARTBL_H
#define CHARTBL_H

#include "source/constants.h"

class ccSpcParamData;

extern ccSpcParamData charTblVol[imoq::kVolumeCount][imoq::kTotalCharacterCount];

ccSpcParamData* ccGetCharTbl(int vol);
ccSpcParamData* ccGetCurrentCharTbl();

#endif
