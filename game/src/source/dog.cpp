// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 864 after 97
#pragma name_counter 944 after 159
#pragma name_counter 1246 after 343
#include "portability.h"
#include "source/calc.h"
#include "source/effect.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/hit.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/vector.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"

#include "libvu0.h"
#include "math.h"
#include "stdlib.h"

class ccDog : public ccGimmick {
public:
    /* 0x1E0 */ sceVu0FVECTOR nextPos;
    /* 0x1F0 */ sceVu0FVECTOR oldPos;
    /* 0x200 */ int inuID;
    /* 0x204 */ int actNum;
    /* 0x208 */ int actNumOld;
    /* 0x20C */ int actChange;
    /* 0x210 */ int actProcess;
    /* 0x214 */ int actCnt;
    /* 0x218 */ signed short bodyHitFlag;
    /* 0x21A */ signed short bodyHitCnt;
    /* 0x21C */ signed short posCnt;
    /* 0x220 */ float dist;
    /* 0x224 */ float speed;
    /* 0x228 */ char** markPos;
    /* 0x22C */ char** markPosRes;
    /* 0x230 */ char** markPosOld;
    /* 0x234 */ char** anmTbl;

    static int inuNum;

    ccDog(ccEntry* ent);
    unsigned char main();
    void move();
    void effect();

    void ChangeAnm(char* name)
    {
        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0), 0);
    }
}; /* size 0x240 */
#ifndef PC_PORT
typedef char check_size_ccDog[sizeof(ccDog) == 0x240 ? 1 : -1];
#endif

static char* inuAnmTbl[4] = { "ANM_cdg1nut0", "ANM_cdg1nut1", "ANM_cdg1run0", "ANM_cdg1wal0" };

static char* markerTbl1[10] = {
    "DMY_marker46", "DMY_marker45", "DMY_marker44", "DMY_marker09", "DMY_marker46", "DMY_marker67", "DMY_marker10", "DMY_marker49", "DMY_marker67", 0,
};

static char* markerTbl2[9] = {
    "DMY_marker03", "DMY_marker06", "DMY_marker48", "DMY_marker47", "DMY_marker08", "DMY_marker07", "DMY_marker05", "DMY_marker04", 0,
};

static char* markerTbl3[4] = { "DMY_marker18", "DMY_marker19", "DMY_marker20", 0 };

static char* markerTbl4[7] = {
    "DMY_marker26", "DMY_marker27", "DMY_marker28", "DMY_marker29", "DMY_marker28", "DMY_marker27", 0,
};

static char** markPosTbl[4] = { markerTbl1, markerTbl2, markerTbl3, markerTbl4 };

int ccDog::inuNum;
static ccDog* inuPtr;

static void dogAction(ccChar* p);
static void inuCheckNote(ccAnmNote* note);

typedef void (*ccNoteFunc)(ccAnmNote*);

inline ccNoteFunc& NoteFunc(ccAnm* a)
{
    return a->funcNoteProcess;
}

inline ccDummyPosChunk* GetMarker(char* name)
{
    return (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF(name, 0);
}

ccChar* ccEntryDog(ccEntry* ent)
{
    ccDog* inu;

    inu = new ccDog(ent);
    return inu;
}

ccDog::ccDog(ccEntry* ent)
{
    ccEntryParam* lep;
    int npcNum;
    ccDummyPosChunk* dmy;


    inuNum++;



    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);



    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);

    affectFunc = dogAction;



    npcNum = lep->id;



    SetBaseParam(ccGetNpcParam(npcNum));


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 65.0f;
    bodyHit.height = 120.0f;
    bodyHit.type = 2;
    bodyHit.mask2 = 0x40000001;
    bodyHit.HitEnable();


    anmTbl = inuAnmTbl;



    ccsc = ent->ccsc;
    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));





    anm = new ccAnm;

    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
    NoteFunc(anm) = inuCheckNote;

    actNum = actNumOld = 3;
    actChange = -1;
    actProcess = 0;
    bodyHitFlag = 0;
    bodyHitCnt = 0;
    actCnt = 0;


    markPos = markPosTbl[lep->param[0]];
    markPosRes = markPos;
    markPosOld = markPos;
    markPos++;

    dmy = GetMarker(*markPos);
    sceVu0CopyVector(nextPos, dmy->pos);
    dirc[2] = ccGetDirc(pos, nextPos);
}

unsigned char ccDog::main()
{


    ccTransPosW2P(posP, pos);

    switch (actNum) {
    case 3:
        switch (actProcess) {
        case 0:
            ChangeAnm(anmTbl[2]);
            actProcess++;
            break;
        }
        move();
        break;
    case 1:
        switch (actProcess) {
        case 0:
            ChangeAnm(anmTbl[1]);
            actProcess++;
            break;
        }

        ccSetDirc(&dirc[2], plDirc, 0x40);
        break;
    case 2:
        switch (actProcess) {
        case 0:
            ChangeAnm(anmTbl[0]);
            actProcess++;
            break;
        }

        ccSetDirc(&dirc[2], plDirc, 0x40);
        break;
    case 4:
        switch (actProcess) {
        case 0:
            ChangeAnm(anmTbl[3]);
            actProcess++;
            break;
        }
        move();
        break;
    case 5:
        switch (actProcess) {
        case 0:
            ChangeAnm(anmTbl[1]);
            actProcess++;
            actCnt = 0;
            break;
        case 1:
            if (actCnt > 100) {
                actProcess++;
            }

            actCnt += PC_IsFixedTick();
            break;
        case 2:
            switch (actChange) {
            case 4:
                actNum = 4;
                actProcess = 0;
                break;
            case 3:
                actNum = 3;
                actProcess = 0;
                break;
            }
            break;
        }
        break;
    }












    if (plDist < 300.0f) {
        bodyHit.mask2 = 0x40000001;
    }
    else {
        bodyHit.mask2 = 1;
    }

    sceVu0CopyVector(bodyHit.pos, pos);
    if (bodyHit.CollisionDetection()) {
        sceVu0AddVector(pos, pos, bodyHit.offset);
        sceVu0AddVector(posP, posP, bodyHit.offset);
        sceVu0CopyVector(bodyHit.pos, pos);
        bodyHitFlag = 1;
        bodyHitCnt += PC_IsFixedTick();
    }
    else {
        bodyHitFlag = 0;
        bodyHitCnt = 0;
    }

    anm->AnimateForward();
    anm->SetMatrix_PosRotZYX(pos, dirc);

    inuPtr = this;
    anm->NoteProcess();
    Draw();

    actNumOld = actNum;

    return 0;
}

void ccDog::move()
{
    float ds;
    float deg;
    unsigned short deg0;
    unsigned short deg1;
    ds = ccGetDist3D(pos, nextPos);
    deg = ccGetDirc(pos, nextPos);


    deg0 = RAD2DEG(dirc[2]);
    deg1 = RAD2DEG(deg);

    deg0 += (unsigned short)ccGetDircChg(deg0, deg1, 0x100);
    dirc[2] = DEG2RAD(deg0);
    if ((unsigned short)(deg1 - deg0 + 0x1000) < 0x2000) {
        if (ds > 80.0f && posCnt < 121) {

            if (bodyHitFlag) {
                if (bodyHitCnt < 40) {
                    deg -= 0.5f;
                }
                else if (bodyHitCnt < 100 && bodyHitCnt >= 60) {
                    deg += 0.5f;
                }
                else if (bodyHitCnt >= 120) {
                    bodyHitCnt = 0;
                }
            }

            float dt = PC_DtScale();
            if (actNum == 4) {
                pos[0] += 1.5f * dt * sinf(deg);
                pos[1] -= 1.5f * dt * cosf(deg);
            }
            else {
                pos[0] += 12.0f * dt * sinf(deg);
                pos[1] -= 12.0f * dt * cosf(deg);
            }
        }
        else {
            if (ds < 80.0f) {

                if (rand() & 1) {

                    if (actNum != 4) {
                        actNum = 5;
                        actChange = 4;
                        actProcess = 0;
                    }
                }
                else {
                    if (actNum != 3) {
                        actNum = 5;
                        actChange = 3;
                        actProcess = 0;
                    }
                }


                markPosOld = markPos;
                markPos++;
                if (*markPos == 0) {
                    markPos = markPosRes;
                }
                ccDummyPosChunk* dmy = GetMarker(*markPos);
                sceVu0CopyVector(nextPos, dmy->pos);
            }
            else {
                char** markPosOld2;

                markPosOld2 = markPos;
                markPos = markPosOld;
                markPosOld = markPosOld2;
                ccDummyPosChunk* dmy = GetMarker(*markPos);
                sceVu0CopyVector(nextPos, dmy->pos);
            }
            posCnt = 0;
        }
    }
    sceVu0FVECTOR tp;

    ccTransPosW2M(tp, pos);
    pos[2] = ccLandHitCheck(tp, 0x20000002);
    hitAttribute = checkHitResultAttlibute();
    if (!PC_IsFixedTick()) {
        return;
    }

    if (posCnt == 120) {
        ds = pos[0] - oldPos[0];
        if (ds > 50.0f || ds < -50.0f) {
            posCnt = 0;
        }
        ds = pos[1] - oldPos[1];
        if (ds > 50.0f || ds < -50.0f) {
            posCnt = 0;
        }
        ds = pos[2] - oldPos[2];
        if (ds > 50.0f || ds < -50.0f) {
            posCnt = 0;
        }
    }
    if (posCnt == 0) {
        sceVu0CopyVector(oldPos, pos);
    }
    posCnt++;
}

inline void EntryDog(int id)
{
    ccEntryParam ep;

    ccEntryParamClear(&ep);
    ep.type = 2;
    ep.id = id;
    ep.area = 0;
    ep.areaNum = game->town;
    ep.floor = game->floor;
    ep.block = game->block;
    ep.entRoot = -1;
    ep.param[0] = ccDog::inuNum;
    sceVu0CopyVector(ep.pos, GetMarker(markPosTbl[ccDog::inuNum][0])->pos);
    g_entCtrl->entryObject(&ep);
}

void ccSetDog()
{

    if (game->area == 0) {
        switch (game->town) {
        case 1:
            ccDog::inuNum = 0;
            EntryDog(0x8D);
            EntryDog(0x8E);
            EntryDog(0x8F);
            EntryDog(0x90);
            break;
        }
    }
}

static void dogAction(ccChar* p)
{
    ccDog* inu;

    inu = (ccDog*)p;
    switch (inu->affectType) {
    case 15:
        inu->actNum = 2;
        inu->actProcess = 0;

        break;
    case 14:
        inu->actNum = 1;
        inu->actProcess = 0;

        break;
    case 0:
        inu->actNum = 4;
        inu->actProcess = 0;
        break;
    }
}

static void inuCheckNote(ccAnmNote* note)
{
    switch (note->event) {
    case 1:
    case 2:
        if (note->param) {
            ccSeSetParamInu(note->param, inuPtr);
        }

        if (note->param == 1) {
            inuPtr->effect();
        }

        break;
    }
}

void ccDog::effect()
{
    int c;
    ccObj* op;
    sceVu0FVECTOR p;
    sceVu0FVECTOR s;
    sceVu0FMATRIX m;

    if (!(transparency > 0.05f)) {
        return;
    }
    if (actNum != 3) {
        return;
    }

    c = 1;
    speed = 10.0f;

    sceVu0UnitMatrix(m);
    sceVu0RotMatrixZ(m, m, dirc[2]);

    op = (ccObj*)clump->GetObjAdrsF("OBJ_t0 fl leg2", 0, 0);

    sceVu0CopyVector(p, pos);
    p[3] = 1.0f;
    ZERO_VECTOR(s);
    s[1] = 0.1f * (0.075f * (-1.0f * speed) * (10 - rand() % 5));
    sceVu0ApplyMatrix(s, m, s);
    effSmoke(p, s, 3.0f, 10, c, 0x200, 0x20);
}
