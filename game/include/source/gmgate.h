#ifndef GMGATE_H
#define GMGATE_H

#include "source/gimmick.h"

class ccEntry;

class ccChgate : public ccGimmick {
public:
    /* 0x1E0 */ ccClump* clump1;
    /* 0x1E4 */ ccAnm* anm1;
    /* 0x1E8 */ unsigned char anm1end;
    /* 0x1EC */ int gateSw;
    /* 0x1F0 */ int seCnt;
    /* 0x200 */ sceVu0FVECTOR gatePos;
    /* 0x210 */ sceVu0FVECTOR gateDirc;

    ccChgate(ccEntry* ent);
    unsigned char main();
    void gateAnm();
}; /* size 0x220 */
#ifdef __MWERKS__
typedef char check_size_ccChgate[sizeof(ccChgate) == 0x220 ? 1 : -1];
#endif

void ccSetChaosGate();
ccChar* ccEntryGimGate(ccEntry* ent);
void ccGetChgatePosDirc(float* p, float* d);

#endif
