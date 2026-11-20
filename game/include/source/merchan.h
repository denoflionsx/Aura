#ifndef MERCHAN_H
#define MERCHAN_H

#include "source/gimmick.h"
#include "system/libccs.h"
#include "system/libccs2.h"

class ccMerchan : public ccGimmick {
public:
    /* 0x1E0 */ sceVu0FVECTOR defaultDirc;
    /* 0x1F0 */ int npcID;
    /* 0x1F4 */ int actNum;
    /* 0x1F8 */ int actProcess;
    /* 0x1FC */ int anmOld;
    /* 0x200 */ signed short bodyHitFlag;
    /* 0x202 */ signed short bodyHitCnt;
    /* 0x204 */ char** anmTbl;
    /* 0x208 */ float transrate;

    ccMerchan(ccEntry* ent);
    unsigned char main();
    void breederAct();
    int sysopeAct();

    void ChangeAnm(char* name)
    {
        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0), 0);
    }
}; /* size 0x210 */
#ifndef PC_PORT
typedef char check_size_ccMerchan[sizeof(ccMerchan) == 0x210 ? 1 : -1];
#endif

extern sceVu0FVECTOR breederCamPos[];
extern sceVu0FVECTOR breederCamView[];

void ccRegisterMerchant();
ccEntryObj* ccSetMerchant(int flag);

#endif
