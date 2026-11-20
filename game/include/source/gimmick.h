#ifndef GIMMICK_H
#define GIMMICK_H

#include "source/entctrl.h"

class ccGimmick : public ccEntryObj {
public:
    /* 0x1D0 */ int gimId;
    /* 0x1D4 */ int actNum;
    /* 0x1D8 */ int actCnt;
    /* 0x1DC */ int anmFlag;

    ccGimmick();
    ~ccGimmick();
}; /* size 0x1e0 */

void ccGimmickAffect(ccChar* p);

class ccRtpcGroup {
public:
    /* 0x00 */ short gpID;
    /* 0x02 */ short gpNum;
}; /* size 0x4 */

#endif
