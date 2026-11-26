// Original header name unknown
#ifndef SNDDTBL_H
#define SNDDTBL_H

#include "source/sndSYS.h"

enum CommonSeBankField {
    CommonSeOffset,
    CommonSeHeaderSize,
    CommonSeBodySize
};

extern unsigned int commseTbl[];
extern SQ_LOAD* sqDataField[];
extern char* playTypeTbl[];
extern SQ_LOAD sqDataDungeon[];
extern char dungeonPlayType[];
extern SQ_LOAD sqDataTown[];
extern SQ_LOAD sqDataTitle[];
extern SQ_LOAD sqDataDesktop[];
extern SQ_LOAD sqDataToppage[];
extern SQ_LOAD sqDataEvent[];
extern char eventPlayType[];
extern SQ_LOAD sqDataStream[];

#endif
