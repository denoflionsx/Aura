// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1204 after 310
#pragma name_counter 900310 after 319
#pragma name_counter 1213 after 322
#pragma name_counter 900313 after 725
#pragma name_counter 1616 after 732
#pragma name_counter 1781 after 885
#pragma name_counter 2384 after 1404
#pragma name_counter 2644 after 1658
#include "source/entctrl.h"

#include "math.h"
#include "string.h"
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/effect.h"
#include "source/enelist.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/evmng.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/rtownnpc.h"
#include "source/sndlib.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

ccEntryCtrl* g_entCtrl;

class ccDispDrainEnemy {
public:
    /* 0x00 */ int eflag;
    /* 0x04 */ ccClump* cmp1;
    /* 0x08 */ ccClump* cmp2;
    /* 0x0C */ ccClump* cmpd;
    /* 0x10 */ ccAnm* anm1;
    /* 0x14 */ ccAnm* anm2;
    /* 0x18 */ ccAnm* anmd;
}; /* size 0x1C */

class ccEntryList {
public:
    /* 0x00 */ int flag;
    /* 0x04 */ int enNum;
    /* 0x08 */ ccEntryObj* enHead;
    /* 0x0C */ ccEntryObj* enFoot;
    /* 0x10 */ int mcNum;
    /* 0x14 */ ccEntryObj* mcHead;
    /* 0x18 */ ccEntryObj* mcFoot;
    /* 0x1C */ int gimNum;
    /* 0x20 */ ccEntryObj* gimHead;
    /* 0x24 */ ccEntryObj* gimFoot;
    /* 0x28 */ int npcNum;
    /* 0x2C */ ccEntryObj* npcHead;
    /* 0x30 */ ccEntryObj* npcFoot;
}; /* size 0x34 */

int ccCheckActiveEnemy()
{
    ccEntryObj* lobj;
    int active;
    int i;

    active = 0;
    lobj = g_entCtrl->enHead;
    for (i = 0; i < g_entCtrl->enNum; i++) {

        if (lobj->objFlag == 1 && !lobj->freezeFlag) {
            active++;
        }
        lobj = lobj->next;
    }
    return active;
}

unsigned char ccCheckActiveObject()
{
    ccEntryObj* lobj;
    int i;

    lobj = g_entCtrl->enHead;
    for (i = 0; i < g_entCtrl->enNum; i++) {

        if (lobj->objFlag) {
            return 0;
        }
        lobj = lobj->next;
    }


    lobj = g_entCtrl->mcHead;
    for (i = 0; i < g_entCtrl->mcNum; i++) {

        if (lobj->objFlag) {
            return 0;
        }
        lobj = lobj->next;
    }



    return 1;
}

unsigned char ccCheckActiveObject(int floor, int block)
{
    ccEntryObj* lobj;
    int i;

    lobj = g_entCtrl->enHead;
    for (i = 0; i < g_entCtrl->enNum; i++) {
        if (lobj->entParam.floor == floor && lobj->entParam.block == block) {
            return 0;
        }
        lobj = lobj->next;
    }



    lobj = g_entCtrl->mcHead;
    for (i = 0; i < g_entCtrl->mcNum; i++) {
        if (lobj->entParam.floor == floor && lobj->entParam.block == block) {
            return 0;
        }
        lobj = lobj->next;
    }



    return 1;
}

unsigned char ccCheckFountain()
{
    ccEntryObj* lobj;
    int i;

    lobj = g_entCtrl->gimHead;
    for (i = 0; i < g_entCtrl->gimNum; i++) {
        if (lobj->entParam.id == 20) {
            return 1;
        }
        lobj = lobj->next;
    }
    return 0;
}

int ccCheckObjectSize(ccChar* tptr)
{
    ccEntryObj* tobj;
    ccEntryParam* ep;
    ccEntry* entT;
    int esize;

    tobj = (ccEntryObj*)tptr;
    ep = &tobj->entParam;

    switch (ep->type) {
    case 0:
        entT = &enemyTbl[ep->id].entry;
        esize = entT->esize;
        break;
    case 1:
        entT = &gimmickTbl[ep->id].entry;
        esize = entT->esize;
        break;
    case 2:
        entT = &npcTbl[ep->id].entry;
        esize = entT->esize;
        break;
    }
    return esize;
}

void ccEntryParamClear(ccEntryParam* p)
{

    memset(p, -1, sizeof(ccEntryParam));


    p->type = 0;
    p->id = 0;


    sceVu0CopyVector(p->pos, FZeroPosition);
    sceVu0CopyVector(p->dirc, FZeroPosition);
}

void ccEntryParamCopy(ccEntryParam* dst, ccEntryParam* src)
{
    memcpy(dst, src, sizeof(ccEntryParam));
}

// FAKEMATCH
static int DroppedGameArea()
{
    return game->GetArea();
}

int ccCheckMiddleBoss(int lid)
{
    ccCharBaseParam* bp;

    bp = &enemyTbl[lid].param.base;
    if (bp->type == 0x40) {

        return bp->gold;
    }

    return -1;
}

void ccGetEnemyRace(int id, int* race, int* raceId)
{
    int old;
    int total;
    int i;

    total = 0;
    for (i = 0; i < 22; i++) {
        old = total;
        total += ccEntryRaceTbl[i].raceNum;



        if (id < total) {
            *race = i;
            *raceId = id - old;
            return;
        }
    }
}

unsigned char ccCheckDrainEnemy(int id)
{
    int race;
    int raceId;

    ccGetEnemyRace(id, &race, &raceId);
    if (raceId == 0) {
        return 1;
    }
    return 0;
}

int ccGetDrainId(int id)
{
    int drainId;
    int race;
    int raceId;
    int i;

    drainId = ccCheckMiddleBoss(id);


    if (drainId < 0) {

        ccGetEnemyRace(id, &race, &raceId);

        drainId = 0;

        for (i = 0; i < race; i++) {
            drainId += ccEntryRaceTbl[i].raceNum;
        }






        switch (id) {
        case 0xCB:
        case 0xCC:
        case 0xCD:
        case 0xCE:
            drainId = 0xCB;
            break;
        }
    }

    return drainId;
}

void ccClearConditionAllEnemy()
{
    ccEnemy* lene;
    int i;

    lene = (ccEnemy*)g_entCtrl->enHead;
    for (i = 0; i < g_entCtrl->enNum; i++) {

        if (lene->objFlag == 1 && !lene->freezeFlag) {

            lene->clearConditionEnemy();
        }
        lene = (ccEnemy*)lene->next;
    }
}

void ccGetNameBossAnm(char* sp, char* dp)
{
    ccChunkName cname;
    char* cp;


    strcpy(cname, sp);



    cp = cname;
    cp[7] = 'x';


    strcpy(dp, cp);
}

unsigned char ccCheckNameExtObject(const char* name)
{
    ccChunkName cname;
    char* cp;

    strcpy(cname, name);

    cp = strchr(cname, '_');
    if (cp) {
        while (*cp) {
            *cp++ = 0;
        }
    }
    if (strcmp(cname, "EXT") == 0) {
        return 1;
    }
    return 0;
}

static inline ccMaterialChunk* ClutMaterial(ccStream* s)
{
    return (ccMaterialChunk*)s->GetChunkAdrsF("MAT_clut", 0);
}

void ccEntryChangeCLUT(ccEntry* ent, ccClump* clump)
{
    ccStream* ccsc;
    ccMaterialChunk* mater;
    ccClutChunk* clut;
    char* cp;

    ccsc = ent->ccsc;
    cp = ent->clut;


    if (*cp) {

        mater = ClutMaterial(ccsc);

        clut = (ccClutChunk*)GetChunk(ccsc, cp);

        clump->Duplicate(0x2000);

        clump->ChangeClut(clut, mater);
    }
}

void ccInitRegisterAll()
{
    ccInitRegisterEnemy();
    ccInitRegisterGimmick();
    ccInitRegisterNpc();
}

int ccRegisterEnemyRange = -1;
int ccRegisterEnemyTbl[8];
int ccRegisterEnemyNum = -1;
int ccRegisterDrainTbl[16];
int ccRegisterDrainNum = -1;

void ccInitRegisterEnemy()
{
    ccEntry* ent;
    int i;
    int lrace;
    int lrid;

    for (i = 0; i < 0x12F; i++) {
        ent = &enemyTbl[i].entry;
        ccGetEnemyRace(i, &lrace, &lrid);
        ent->func = ccEntryRaceTbl[lrace].func;
    }





    for (i = 0; i < 0x12F; i++) {
        ent = &enemyTbl[i].entry;
        ent->exist = 0;
    }


    for (i = 0; i < 8; i++) {
        ccRegisterEnemyTbl[i] = -1;
    }
    for (i = 0; i < 16; i++) {
        ccRegisterDrainTbl[i] = -1;
    }

    ccRegisterEnemyRange = 3;

    ccRegisterEnemyNum = 0;
    ccRegisterDrainNum = 0;
}

static inline void ccSetEntryExist(int id)
{
    ccEntry* ent;

    ent = &enemyTbl[id].entry;
    ent->exist = 1;
}

inline void ccRegisterDrain(int did)
{
    int i;

    ccSetEntryExist(did);
    for (i = 0; i < ccRegisterDrainNum; i++) {
        if (did == ccRegisterDrainTbl[i]) {
            return;
        }
    }

    ccRegisterDrainTbl[ccRegisterDrainNum++] = did;
}

void ccRegisterEnemyOne(int lid)
{
    int mid;
    int did;

    ccSetEntryExist(lid);
    ccRegisterEnemyTbl[ccRegisterEnemyNum++] = lid;


    mid = ccCheckMiddleBoss(lid);
    if (mid >= 0) {

        mid = ccGetDrainId(lid);
        ccRegisterDrain(mid);


        did = ccGetDrainId(mid);
    }
    else {
        did = ccGetDrainId(lid);
    }


    ccRegisterDrain(did);
}

void ccRegisterEnemyList(int lsv, int ltp, int lrk)
{
    int i;
    int lid;
    int* registerTable;
    ccEnemyList* eneList;
    int* eneListP;
    int eneListEnd;

    eneList = &ccEnemyListInfo[lsv][ltp];


    eneListP = eneList->list;
    registerTable = &eneListP[lrk];



    for (i = 0; i < ccRegisterEnemyRange; i++) {

        lid = *registerTable;

        ccRegisterEnemyOne(lid);

        registerTable++;





        eneListEnd = eneList->num;
        ++lrk;

        if (lrk == eneListEnd) {
            lrk--;

            registerTable--;
        }
    }
}

int ccAnalyzeEnemyList(int lsv, int ltp, int lrk)
{
    int i;
    int lid;
    int* registerTable;
    ccEnemyList* eneList;
    int* eneListP;
    int eneListEnd;
    int eneLevel[3];
    int ret;
    ccCharBaseParam* bParam;


    eneList = &ccEnemyListInfo[lsv][ltp];
    eneListP = eneList->list;
    registerTable = &eneListP[lrk];






    for (i = 0; i < 3; i++) {

        lid = *registerTable;
        bParam = &enemyTbl[lid].param.base;
        eneLevel[i] = bParam->level;

        registerTable++;


        eneListEnd = eneList->num;
        lrk++;
        if (lrk == eneListEnd) {
            lrk--;
            registerTable--;
        }
    }



    for (i = 0, ret = 0; i < 3; i++) {
        if (ret < eneLevel[i]) {
            ret = eneLevel[i];
        }
    }
    return ret;
}

int ccRegisterGimmickTbl[45];
int ccRegisterGimmickNum = -1;

void ccInitRegisterGimmick()
{
    ccEntry* ent;
    int i;

    for (i = 0; i < 45; i++) {
        ent = &gimmickTbl[i].entry;
        ent->exist = 0;
    }

    for (i = 0; i < 45; i++) {
        ccRegisterGimmickTbl[i] = -1;
    }
    ccRegisterGimmickNum = 0;
}

void ccRegisterGimmick(int lid)
{
    ccEntry* ent;
    int i;

    ent = &gimmickTbl[lid].entry;
    ent->exist = 1;






    for (i = 0; i < ccRegisterGimmickNum; i++) {
        if (lid == ccRegisterGimmickTbl[i]) {
            return;
        }
    }

    ccRegisterGimmickTbl[ccRegisterGimmickNum] = lid;
    ccRegisterGimmickNum++;
}

#ifdef PC_PORT
// Retail bug: ccRegisterNpc has no bounds check and the root town registers more than 16
// NPC types, writing past the table (into rtpcChatCnt and buf in retail's layout). PC
// ports make room for every NPC type (npcTbl) instead of overwriting their neighbours.
int ccRegisterNpcTbl[175];
#else
int ccRegisterNpcTbl[16];
#endif
int ccRegisterNpcNum = -1;

void ccInitRegisterNpc()
{
    ccEntry* ent;
    int i;

    for (i = 0; i < 175; i++) {
        ent = &npcTbl[i].entry;
        ent->exist = 0;
    }

    for (i = 0; i < 16; i++) {
        ccRegisterNpcTbl[i] = -1;
    }
    ccRegisterNpcNum = 0;
}

void ccRegisterNpc(int lid)
{
    ccEntry* ent;
    int i;

    ent = &npcTbl[lid].entry;
    ent->exist = 1;





    for (i = 0; i < ccRegisterNpcNum; i++) {
        if (lid == ccRegisterNpcTbl[i]) {
            return;
        }
    }

    ccRegisterNpcTbl[ccRegisterNpcNum] = lid;
    ccRegisterNpcNum++;
}

class ccEntryClutName {
public:
    char name[30];
};

static inline void ccGetNameBossCCS(char*& sp, char*& dp)
{
    char* np;
    char* cp;
    char cname[30];

    np = cname;
    strcpy(np, sp);
    cp = cname;
    cp[3] = 'X';
    strcpy(dp, cp);
}

static inline void ccGetNameCCS(char*& sp, char* dp)
{
    char* cp;
    char* np;
    char cname[30];

    np = cname;
    strcpy(np, sp);
    cp = strchr(cname, '.');
    if (cp) {
        while (*cp) {
            *cp++ = 0;
        }
    }

    strlwr(cname);
    strcpy(dp, cname);
}

void ccAddRequestFileListEntry()
{
    ccEntry* ent;
    int i;
    int bid;
    ccEntry* entB;








    for (i = 0; i < 0x12F; i++) {
        ent = &enemyTbl[i].entry;
        if (ent->exist) {
#ifdef PC_PORT
            // The boss's file name is written over the literal (ccGetNameBossCCS: strcpy), which
            // retail's literals allow; a host compiler may take the literal as it was (writing to
            // one is undefined) and ask for EUGX. Its own buffer instead.
            char bossName[32] = "EUGX.CCS";
            ccFileList bossFileList = { 13, bossName };
#else
            ccFileList bossFileList = { 13, "EUGX.CCS" };
#endif


            bid = ccCheckMiddleBoss(i);

            if (bid >= 0) {

                entB = &enemyTbl[bid].entry;


                ent->anm = entB->anm;
                *(ccEntryClutName*)ent->clut = *(ccEntryClutName*)entB->clut;
                ent->fileList = entB->fileList;
            }



            ccAddFileListOne(&ent->fileList);

            if (bid >= 0) {




                bossFileList.category = ent->fileList.category;
                ccGetNameBossCCS(ent->fileList.name, bossFileList.name);
                bossFileList.category = ent->fileList.category;
                ccAddFileListOne(&bossFileList);
            }
        }
    }


    for (i = 0; i < 0x2D; i++) {
        ent = &gimmickTbl[i].entry;
        if (ent->exist) {
            ccAddFileListOne(&ent->fileList);
        }
    }


    for (i = 0; i < 0xAF; i++) {
        ent = &npcTbl[i].entry;
        if (ent->exist) {
            ccAddFileListOne(&ent->fileList);
            ccAddRtpcWeapon(i);
        }
    }
}

ccEntryObj::ccEntryObj()
{

    objFlag = 0;
    initFlag = 0;
    freezeFlag = 0;
    affectFlag = 0;
    dispSW = 1;
    destFlag = 0;
    cmndFlag = 0;
    ccs2Flag = 0;


    alpha = 0x80;

    fadeFlag = 0;
    fadeCnt = 0;

    grotDeg = 0;
    grotSpd = 0;





    anmTbl = 0;
    ccsc2 = 0;
    clump2 = 0;
    anm2 = 0;


    destFunc = 0;
}

ccEntryObj::~ccEntryObj()
{


    if (destFunc != 0) {
        destFunc(this);
    }



    if (ccs2Flag) {
        if (anm2 != 0) {
            delete anm2;
        }
        if (clump2 != 0) {
            delete clump2;
        }
    }












    if (anm != 0) {
        delete anm;
    }
    if (clump != 0) {
        delete clump;
    }
}

void ccEntryObj::routine()
{
    class S {
    public:
        /* 0x00 */ sceVu0FVECTOR fv;
        /* 0x10 */ float dirc;
    };
    sceVu0FVECTOR grad;
    float trad;
    S* s;
    float ltr;
    if (grotSpd != 0) {
        sceVu0CopyVector(grad, dirc);
        trad = DEG2RAD(grotDeg);
        ccSetDirc(&grad[2], trad, grotSpd);
        sceVu0CopyVector(dirc, grad);
        float gd = grad[2] - trad;

        if (PC_DynamicTimestepActive()) {
            gd = ccPiLimit(gd); // compared across the pi seam
        }

        if (fabs(gd) < 0.003f) {
            grotSpd = 0;
        }
    }













    s = (S*)ccSpadAlloc(sizeof(S));


    ccTransPosW2P(s->fv, pos);


    s->fv[0] *= -1.0f;
    s->fv[1] *= -1.0f;
    s->fv[2] = 0.0f;
    s->fv[3] = 1.0f;


    plDist = sqrtf(sceVu0InnerProduct(s->fv, s->fv));


    s->dirc = 1.5707964f + atan2f(s->fv[1], s->fv[0]);

    if (s->dirc > 3.1415927f) {
        s->dirc -= 6.2831855f;
    }
    if (s->dirc < -3.1415927f) {
        s->dirc += 6.2831855f;
    }
    plDirc = s->dirc;


    ccSys->spadAdrs = (upointer)s;





    if (plDist > 7000.0f) {
        dispSW = 0;
    }
    else {
        dispSW = 1;
    }








    if (plDist > 10000.0f) {

        freezeFlag = 1;


        if (entParam.entRoot != -1 && entParam.entRoot != 0) {



            deleteCmnd(1);
        }
        else {

            deleteCmnd(0);
        }
    }
    else {


        freezeFlag = 0;



        if (!cmndFlag) {
            ccEntryCmnd(this);
        }
    }







    switch (fadeFlag) {
    case 0:
        break;
    case 1:

        ltr = GetSetTransparency();
        ltr += PC_DtScale() / fadeCnt;
        if (ltr > 1.0f) {
            ltr = 1.0f;
            fadeFlag = 0;
        }
        SetTransparencyOf(this, ltr);
        break;
    case 2:
        ltr = GetSetTransparency();
        ltr -= PC_DtScale() / fadeCnt;
        if (ltr < 0.0f) {
            ltr = 0.0f;
            fadeFlag = 0;
        }
        SetTransparencyOf(this, ltr);
        break;
    }
}

void ccEntryObj::deleteCmnd(int flg)
{

    if (!cmndFlag) {







        ccDeleteCmnd(this);

        cmndFlag = flg != 0;
    }
}

void ccEntryCtrl::initEntryCCS()
{
    ccEntry* ent;
    int i;

    ccChunkName ccsName;



    for (i = 0; i < 0x12F; i++) {
        ent = &enemyTbl[i].entry;
        if (ent->exist) {
            int ctype;



            ccGetNameCCS(ent->fileList.name, ccsName);


            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
#ifdef PC_PORT
            // The boss's file name is written over the literal (ccGetNameBossCCS: strcpy), which
            // retail's literals allow; a host compiler may take the literal as it was (writing to
            // one is undefined) and ask for EUGX. Its own buffer instead.
            char bossName[32] = "EUGX.CCS";
            ccFileList bossFileList = { 13, bossName };
#else
            ccFileList bossFileList = { 13, "EUGX.CCS" };
#endif
            ctype = enemyTbl[i].param.base.type;
            if (ctype == 0x40) {
                ccChunkName ccsName;



                bossFileList.category = ent->fileList.category;
                ccGetNameBossCCS(ent->fileList.name, bossFileList.name);
                bossFileList.category = ent->fileList.category;


                ccGetNameCCS(bossFileList.name, ccsName);

                ent->ccsc2 = ccStream::GetCCSAdrs(ccsName);
            }
        }
    }


    for (i = 0; i < 0x2D; i++) {
        ent = &gimmickTbl[i].entry;
        if (ent->exist) {

            ccGetNameCCS(ent->fileList.name, ccsName);


            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
        }
    }


    for (i = 0; i < 0xAF; i++) {
        ent = &npcTbl[i].entry;
        if (ent->exist) {

            ccGetNameCCS(ent->fileList.name, ccsName);


            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
        }
    }
}

ccEntryList g_entryList = { 0 };

void ccEntryCtrl::deleteEventEntry(ccEntryParam* ep)
{


    switch (ep->entRoot) {

    case 0:
        if (ep->param[0] != -1) {

            saveData->ClearEventEntry(ep->param[0]);
        }
        break;
    }
}

void ccEntryCtrl::entryEnemyObject(ccEntryObj* obj)
{
    int lid;
    ccEntryParam ep;


    if (obj->entParam.param[2] != 0) {




        if ((ccRand() & 3) == 0) {



            switch (ccRand() & 1) {
            case 0:
                lid = 0;
                break;
            case 1:
                lid = 1;
                break;
            }





            ccEntryParamCopy(&ep, &obj->entParam);


            sceVu0CopyVector(ep.pos, obj->pos);
            sceVu0CopyVector(ep.dirc, obj->dirc);
            ep.type = 1;
            ep.id = lid;
            ep.entRoot = 1;


            ep.land = -1;



            ep.param[0] = ep.param[1] = ep.param[2] = ep.param[3] = -1;





            entryObject(&ep);


            effRemoveTrap(ep.pos, 0x67, 0x79);


            ccSeOn3D(0xD7, ep.pos);
        }
    }
}

inline int ccRandomRegisterEnemy()
{
    int r;

    r = ccRand() % ccRegisterEnemyNum;
    if (r < 0) {
        r = -r;
    }

    return ccRegisterEnemyTbl[r];
}

void ccEntryCtrl::entryCircleObject(ccEntryObj* obj)
{
    ccEntryParam ep;
    int ltype;
    int lid;
    int lnum;

    ltype = obj->entParam.param[1];
    if (ltype == -1) {




        if ((ccRand() & 7) == 3) {

            ltype = 1;
        }
        else {
            ltype = 0;
        }
    }



    lid = obj->entParam.param[2];
    if (lid == -1) {


        switch (ltype) {







        case 1:
            switch (ccRand() & 1) {
            case 0:
                lid = 0;
                break;
            case 1:
            default:
                lid = 1;
                break;
            }
            break;


        case 0:
            lid = ccRandomRegisterEnemy();
            break;
        }
    }





















    ccEntryParamCopy(&ep, &obj->entParam);
    ep.type = ltype;
    ep.id = lid;
    ep.entRoot = 2;


    ep.land = -1;





    ClearVector(ep.dirc);
    ep.dirc[2] = obj->plDirc;


    ep.param[0] = ep.param[1] = ep.param[2] = ep.param[3] = -1;






    if (obj->entParam.entRoot == 0 && ep.type == 0) {





        ep.param[2] = 0;





        ep.entRoot = 0;
    }










    lnum = obj->entParam.param[3];
    if (lnum == -1) {

        entryObject(&ep);
    }
    else {
        entryObject(&ep, lnum);
    }
}

inline int ccCheckEntryEvent(ccEntryParam* ep)
{
    unsigned char ret;

    ret = 1;
    switch (ep->entRoot) {
    case 0:
        if (ep->param[0] != -1 && !saveData->CheckEventEntry(ep->param[0])) {
            ret = 0;
        }
        break;
    }

    return ret;
}

unsigned char ccEntryCtrl::entryObjectCheck(ccEntryParam* ep, ccEntryObj* ret)
{
    switch (ep->type) {

    case 1:
        switch (ep->id) {
        case 15:
            // ret is a copy; the caller still returns 0



            ret = entryMagicCircle(ep);

            return 1;





        case 20:
            if (saveData->CheckFountain(worldman->wordparam->ID)) {

                return 1;
            }
            break;





        case 0x26:
        case 0x27:
        case 0x28:
        case 0x29:
        case 0x2A:
        case 0x2B:
        case 0x2C:
            if (!ccCheckEntryEvent(ep)) {

                ep->param[2] = 0;
            }
            break;





        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            if (!ccCheckEntryEvent(ep)) {

                ep->param[1] = -1;
            }
            break;





        case 6:
            if (!ccCheckEntryEvent(ep)) {

                return 1;
            }
            break;
        }
        break;







    case 0:
        if (ep->id == -1) {
            ep->id = ccRandomRegisterEnemy();
        }
        break;
    case 2:
        break;
    }

    return 0;
}

ccEntryObj* ccEntryCtrl::entryObject(ccEntryParam* ep, int objNum)
{
    ccEntryObj* ret;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR ldirc;
    int i;
    float czd;
    float ezd;
    float rzd;
    sceVu0FVECTOR epos;
    sceVu0FMATRIX lmat;
    ccEntry* entT;
    int lid;
    ret = 0;






    if (entryObjectCheck(ep, ret)) {


        return ret;
    }





    if (objNum == 1) {



        if (ep->land == -1) {

            sceVu0CopyVector(lpos, ep->pos);




            lpos[2] = ccLandHitCheck(lpos, 0x20000002);

            sceVu0CopyVector(ep->pos, lpos);
        }



        switch (ep->type) {
        case 0:
            ep->param[3] = 0;
            ret = entryEnemy(ep);
            break;
        case 1:

            ret = entryGimmick(ep);
            break;
        case 2:
            ret = entryNpc(ep);
            break;
        }
    }
    else {




        sceVu0CopyVector(epos, ep->pos);
        ezd = ep->dirc[2];


        czd = DEG2RAD(RAD2DEG(6.2831855f / objNum));

        ezd = DEG2RAD(RAD2DEG(ezd) - 0x4000);

        for (i = 0; i < objNum; i++) {

            sceVu0UnitMatrix(lmat);


            rzd = ezd + czd * i + czd / 2.0f;
            if (rzd > 3.1415927f) {
                rzd -= 6.2831855f;
            }
            if (rzd < -3.1415927f) {
                rzd += 6.2831855f;
            }

            sceVu0RotMatrixZ(lmat, lmat, rzd);


            ClearVector(lpos);
            lpos[0] = 300.0f;
            sceVu0ApplyMatrix(lpos, lmat, lpos);

            sceVu0AddVector(lpos, lpos, epos);



            if (ep->land == -1) {





                lpos[2] = ccLandHitCheck(lpos, 0x20000002);
            }

            ClearVector(ldirc);
            ldirc[2] = DEG2RAD(RAD2DEG(rzd) + 0x4000);



            sceVu0CopyVector(ep->pos, lpos);
            sceVu0CopyVector(ep->dirc, ldirc);

            switch (ep->type) {
            case 0:
                ep->param[3] = i;
                ret = entryEnemy(ep);











                if (ep->entRoot != 0 && ep->entRoot != 3) {




                    lid = ccRandomRegisterEnemy();

                    entT = &enemyTbl[lid].entry;
                    switch (entT->esize) {
                    case 4:
                    case 3:

                        ep->id = lid;
                        break;
                    case 1:
                        break;
                    }
                }



                break;
            case 1:

                ret = entryGimmick(ep);
                break;
            case 2:
                ret = entryNpc(ep);
                break;
            }
        }
    }



    return ret;
}

ccEntryObj* ccEntryCtrl::entryObject(ccEntryParam* ep)
{
    ccEntry* entT;
    int objNum;

    switch (ep->type) {

    case 0:
        if (ep->id == -1) {
            ep->id = ccRandomRegisterEnemy();
        }
        entT = &enemyTbl[ep->id].entry;
        objNum = entT->esize;


        objNum = ccRand() % objNum;
        if (objNum < 0) {
            objNum = -objNum;
        }
        objNum++;



        switch (entT->esize) {

        case 4:
            if (objNum == 1) {
                objNum++;
            }
            break;

        case 3:
            if (objNum == 1 && (ccRand() >> 2) & 1) {
                objNum++;
            }
            break;
        case 1:
            break;
        }


        break;
    case 1:
        entT = &gimmickTbl[ep->id].entry;
        objNum = entT->esize;
        break;
    case 2:
        entT = &npcTbl[ep->id].entry;
        objNum = entT->esize;
        break;
    }

    return entryObject(ep, objNum);
}

void ccEntryCtrl::deleteAllObject()
{

    deleteAllEnemy();
    deleteAllMagicCircle();
    deleteAllGimmick();
    deleteAllNpc();
}

void ccEntryCtrl::initObject(ccEntryObj* lobj)
{
    ccEntryParam* ep;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR lposp;
    if (lobj->entParam.area == area && lobj->entParam.areaNum == areaNum && lobj->entParam.floor == floor && lobj->entParam.block == block) {






        lobj->objFlag = 1;

        lobj->initFlag = 1;

        lobj->bodyHit.SetHitSW(1);











        ep = &lobj->entParam;
        if (ep->land == -1) {



            sceVu0CopyVector(lpos, lobj->pos);




            lpos[2] = ccLandHitCheck(lpos, 0x20000002);


            if (ep->type == 1 && ep->id == 15) {

                lpos[2] += 250.0f;
            }


            sceVu0CopyVector(ep->pos, lpos);



            sceVu0CopyVector(lobj->pos, ep->pos);
            ccTransPosW2P(lposp, ep->pos);
            sceVu0CopyVector(lobj->posP, lposp);
        }
    }
    else {
        lobj->objFlag = 0;

        lobj->initFlag = 0;

        lobj->bodyHit.SetHitSW(0);
    }
}

void ccEntryCtrl::restoreEntry()
{
    ccEntryList* el;
    ccEntryObj* lobj;
    int i;


    el = &g_entryList;
    enNum = el->enNum;
    enHead = el->enHead;
    enFoot = el->enFoot;

    mcNum = el->mcNum;
    mcHead = el->mcHead;
    mcFoot = el->mcFoot;

    gimNum = el->gimNum;
    gimHead = el->gimHead;
    gimFoot = el->gimFoot;

    npcNum = el->npcNum;
    npcHead = el->npcHead;
    npcFoot = el->npcFoot;



    for (i = 0, lobj = enHead; i < enNum; i++) {
        initObject(lobj);
        lobj = lobj->next;
    }
    for (i = 0, lobj = mcHead; i < mcNum; i++) {
        initObject(lobj);
        lobj = lobj->next;
    }
    for (i = 0, lobj = gimHead; i < gimNum; i++) {
        initObject(lobj);
        lobj = lobj->next;
    }
    for (i = 0, lobj = npcHead; i < npcNum; i++) {
        initObject(lobj);
        lobj = lobj->next;
    }
}

ccEntryObj* ccEntryCtrl::entryEnemy(ccEntryParam* param)
{
    ccEntryObj* lenPre;
    ccEntryObj* lenNow;
    ccEntry* entT;
    int eneId;


    eneId = param->id;

    entT = &enemyTbl[eneId].entry;


    entT->ep = param;

    lenNow = (ccEntryObj*)entT->func(entT);

    initObject(lenNow);



    lenPre = enFoot;
    if (lenPre == 0) {

        enHead = lenNow;
    }
    else {
        lenPre->next = lenNow;
    }

    lenNow->pre = lenPre;
    lenNow->next = 0;

    enFoot = lenNow;


    enNum++;
    return lenNow;
}

void ccEntryCtrl::deleteEnemy(ccEntryObj* en)
{
    ccEntryObj* lenPre;
    ccEntryObj* lenNext;


    lenPre = en->pre;
    lenNext = en->next;



    if (lenPre == 0) {

        if (lenNext != 0) {
            lenNext->pre = 0;
        }
        enHead = lenNext;
    }
    else {
        lenPre->next = lenNext;
    }



    if (lenNext == 0) {

        if (lenPre != 0) {
            lenPre->next = 0;
        }
        enFoot = lenPre;
    }
    else {
        lenNext->pre = lenPre;
    }


    enNum--;

    delete en;
}

void ccEntryCtrl::routineEnemy()
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = enHead;
    num = enNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if (obj->objFlag) {
            obj->routine();
            if (obj->main()) {
                deleteEnemy(obj);
            }
        }

        obj = next;
    }
}

void ccEntryCtrl::deleteAllEnemy()
{
    ccEntryObj* len;
    ccEntryObj* lenNext;
    int i;
    int j;
    len = enHead;
    j = enNum;
    for (i = 0; i < j; i++) {
        lenNext = len->next;

        deleteEnemy(len);

        len = lenNext;
    }
}

ccEntryObj* ccEntryCtrl::entryMagicCircle(ccEntryParam* param)
{
    ccEntryObj* lmcPre;
    ccEntryObj* lmcNow;
    ccEntry* entT;
    int gimId;
    ccEntryParam* ep;
    sceVu0FVECTOR lpos;
    // Unused
    gimId = param->id;
    ep = param;
    entT = &gimmickTbl[15].entry;
















    sceVu0CopyVector(lpos, param->pos);





    lpos[2] = ccLandHitCheck(lpos, 0x20000002);

    lpos[2] += 250.0f;

    sceVu0CopyVector(param->pos, lpos);




    entT->ep = ep;

    lmcNow = (ccEntryObj*)entT->func(entT);

    initObject(lmcNow);



    lmcPre = mcFoot;
    if (lmcPre == 0) {

        mcHead = lmcNow;
    }
    else {
        lmcPre->next = lmcNow;
    }
    lmcNow->pre = lmcPre;
    lmcNow->next = 0;

    mcFoot = lmcNow;


    mcNum++;
    return lmcNow;
}

void ccEntryCtrl::deleteMagicCircle(ccEntryObj* mc)
{
    ccEntryObj* lmcPre;
    ccEntryObj* lmcNext;

    lmcPre = mc->pre;
    lmcNext = mc->next;


    if (lmcPre == 0) {

        if (lmcNext != 0) {
            lmcNext->pre = 0;
        }
        mcHead = lmcNext;
    }
    else {
        lmcPre->next = lmcNext;
    }



    if (lmcNext == 0) {

        if (lmcPre != 0) {
            lmcPre->next = 0;
        }
        mcFoot = lmcPre;
    }
    else {
        lmcNext->pre = lmcPre;
    }


    mcNum--;

    delete mc;
}

void ccEntryCtrl::routineMagicCircle()
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = mcHead;
    num = mcNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if (obj->objFlag) {
            obj->routine();
            if (obj->main()) {
                deleteMagicCircle(obj);
            }
        }

        obj = next;
    }
}

void ccEntryCtrl::deleteAllMagicCircle()
{
    ccEntryObj* lmc;
    ccEntryObj* lmcNext;
    int i;

    int j;

    lmc = mcHead;
    j = mcNum;
    for (i = 0; i < j; i++) {
        lmcNext = lmc->next;
        deleteMagicCircle(lmc);
        lmc = lmcNext;
    }
}

ccEntryObj* ccEntryCtrl::entryGimmick(ccEntryParam* param)
{
    ccEntryObj* lgimPre;
    ccEntryObj* lgimNow;
    ccEntry* entT;
    int gimId;


    gimId = param->id;

    entT = &gimmickTbl[gimId].entry;


    entT->ep = param;

    lgimNow = (ccEntryObj*)entT->func(entT);

    initObject(lgimNow);



    lgimPre = gimFoot;

    if (lgimPre == 0) {

        gimHead = lgimNow;
    }
    else {
        lgimPre->next = lgimNow;
    }

    lgimNow->pre = lgimPre;
    lgimNow->next = 0;

    gimFoot = lgimNow;


    gimNum++;
    return lgimNow;
}

void ccEntryCtrl::deleteGimmick(ccEntryObj* gim)
{
    ccEntryObj* lgimPre;
    ccEntryObj* lgimNext;
    lgimPre = gim->pre;
    lgimNext = gim->next;


    if (lgimPre == 0) {

        if (lgimNext != 0) {
            lgimNext->pre = 0;
        }
        gimHead = lgimNext;
    }
    else {
        lgimPre->next = lgimNext;
    }



    if (lgimNext == 0) {

        if (lgimPre != 0) {
            lgimPre->next = 0;
        }
        gimFoot = lgimPre;
    }
    else {
        lgimNext->pre = lgimPre;
    }


    gimNum--;

    delete gim;
}

void ccEntryCtrl::routineGimmick()
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = gimHead;
    num = gimNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if (obj->objFlag) {
            obj->routine();
            if (obj->main()) {
                deleteGimmick(obj);
            }
        }

        obj = next;
    }
}

void ccEntryCtrl::deleteAllGimmick()
{
    ccEntryObj* lgim;
    ccEntryObj* lgimNext;
    int i, j;
    lgim = gimHead;
    j = gimNum;
    for (i = 0; i < j; i++) {
        lgimNext = lgim->next;
        deleteGimmick(lgim);
        lgim = lgimNext;
    }
}

ccEntryObj* ccEntryCtrl::entryNpc(ccEntryParam* param)
{
    ccEntryObj* lnpcPre;
    ccEntryObj* lnpcNow;
    ccEntry* entT;
    int npcId;


    npcId = param->id;

    entT = &npcTbl[npcId].entry;


    entT->ep = param;

    lnpcNow = (ccEntryObj*)entT->func(entT);

    initObject(lnpcNow);



    lnpcPre = npcFoot;

    if (lnpcPre == 0) {

        npcHead = lnpcNow;
    }
    else {
        lnpcPre->next = lnpcNow;
    }

    lnpcNow->pre = lnpcPre;
    lnpcNow->next = 0;

    npcFoot = lnpcNow;


    npcNum++;
    return lnpcNow;
}

void ccEntryCtrl::deleteNpc(ccEntryObj* npc)
{
    ccEntryObj* lnpcPre;
    ccEntryObj* lnpcNext;
    lnpcPre = npc->pre;
    lnpcNext = npc->next;


    if (lnpcPre == 0) {

        if (lnpcNext != 0) {
            lnpcNext->pre = 0;
        }
        npcHead = lnpcNext;
    }
    else {
        lnpcPre->next = lnpcNext;
    }



    if (lnpcNext == 0) {

        if (lnpcPre != 0) {
            lnpcPre->next = 0;
        }
        npcFoot = lnpcPre;
    }
    else {
        lnpcNext->pre = lnpcPre;
    }


    npcNum--;

    delete npc;
}

void ccEntryCtrl::routineNpc()
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = npcHead;
    num = npcNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if (obj->objFlag) {
            obj->routine();
            if (obj->main()) {
                deleteNpc(obj);
            }
        }

        obj = next;
    }
}

void ccEntryCtrl::deleteAllNpc()
{
    ccEntryObj* lnpc;
    ccEntryObj* lnpcNext;
    int i, j;
    lnpc = npcHead;
    j = npcNum;
    for (i = 0; i < j; i++) {
        lnpcNext = lnpc->next;
        deleteNpc(lnpc);
        lnpc = lnpcNext;
    }
}

void ccThEntryCtrl(void* data)
{
    ccTscb* tsm;
    ccEntryCtrl* entc;



    tsm = (ccTscb*)data;
    tsm->name = "ENTRY";

    tsm->mask |= 0x10;









    entc = new ccEntryCtrl;

    g_entCtrl = entc;








    SetDeleteFunc(tsm, ccThEntryCtrlDelete, entc);



    entc->area = game->area;
    switch (entc->area) {
    case 0:
        entc->areaNum = game->town;
        break;
    case 1:
        entc->areaNum = game->field;
        break;
    case 2:
        entc->areaNum = game->dungeon;
        break;
    }
    entc->floor = game->floor;
    entc->block = game->block;



    if (g_entryList.flag) {

        entc->restoreEntry();
    }
    else {

        g_entryList.flag = 1;
    }



    entc->initEntryCCS();

















































    switch (entc->area) {
    case 0:
        break;
    case 1:
    case 2:




        worldman->EntryGimmick();
        break;
    }


    ccEntryEventMng();
    while (1) {



        tsm->Breath(1);
        entc->routineEnemy();
        entc->routineMagicCircle();
        entc->routineGimmick();
        entc->routineNpc();
    }
}

// Keeps event-placed enemies
inline void ccDeleteFieldEnemy(ccEntryCtrl* entc)
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = entc->enHead;
    num = entc->enNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if (obj->entParam.entRoot != -1 && obj->entParam.entRoot != 0) {
            entc->deleteEnemy(obj);
        }

        obj = next;
    }
}

// Also drops gimmicks that are fading out
inline void ccDeleteFieldGimmick(ccEntryCtrl* entc)
{
    ccEntryObj* obj;
    ccEntryObj* next;
    int i;
    int num;

    obj = entc->gimHead;
    num = entc->gimNum;
    for (i = 0; i < num; i++) {
        next = obj->next;
        if ((obj->entParam.entRoot != -1 && obj->entParam.entRoot != 0) || obj->fadeFlag == 2) {
            entc->deleteGimmick(obj);
        }

        obj = next;
    }
}

void ccThEntryCtrlDelete(void* t)
{
    ccEntryCtrl* entc;
    int gameSta;
    entc = (ccEntryCtrl*)t;





    gameSta = game->GetStatus();


    if (game->CheckSceneReplace() || gameSta != 5) {








        entc->deleteAllObject();
    }
    else {





        ccDeleteFieldEnemy(entc);
        ccDeleteFieldGimmick(entc);
        entc->deleteAllNpc();
    }




    g_entryList.enNum = entc->enNum;
    g_entryList.enHead = entc->enHead;
    g_entryList.enFoot = entc->enFoot;
    g_entryList.mcNum = entc->mcNum;
    g_entryList.mcHead = entc->mcHead;
    g_entryList.mcFoot = entc->mcFoot;
    g_entryList.gimNum = entc->gimNum;
    g_entryList.gimHead = entc->gimHead;
    g_entryList.gimFoot = entc->gimFoot;
    g_entryList.npcNum = entc->npcNum;
    g_entryList.npcHead = entc->npcHead;
    g_entryList.npcFoot = entc->npcFoot;

































    if (entc) {
        delete entc;
    }
}

inline int ccLayerDrawable(ccLayer* layer)
{
    return layer->flipFlag > 0 ? 0 : 1;
}

static inline spointer ThreadParam(void* data, int i)
{
    return ((ccTscb*)data)->param[i];
}

// Data-drain cutscene display thread
void ccThDrainEnemy(void* data)
{
    ccTscb* tsm;
    ccEnemy* ene;
    ccEntry* ent1;
    ccEntry* entd;
    ccStream* ccs1;
    ccStream* ccs2;
    ccStream* ccsd;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR dirc;
    int id;
    int did;
    ccDispDrainEnemy* wk;

    ccChunkName cname;
    ccStream* strmccs;

    tsm = (ccTscb*)data;
    wk = new ccDispDrainEnemy;
    wk->eflag = 0;
    tsm->mask |= 2;
    tsm->name = "DISP ENEMY";
    SetDeleteFunc(tsm, ccThDrainEnemyDelete, wk);
    pos[0] = 0.0f;
    pos[1] = -900.0f;
    pos[2] = 130.0f;
    pos[3] = 1.0f;
    dirc[0] = 0.0f;
    dirc[1] = 0.0f;
    dirc[2] = 3.1415927f;
    dirc[3] = 1.0f;
#ifdef PC_PORT
    // The menu passes cmndTarget, a ccChar*. ccEnemy has a vtable and ccChar none, so on PC the
    // ccChar part sits after the vtable pointer (MWCC put it at the start): convert through
    // ccChar* to apply that offset, rather than reinterpreting the address.
    ene = (ccEnemy*)(ccChar*)ThreadParam(data, 0);
#else
    ene = (ccEnemy*)ThreadParam(data, 0);
#endif
    id = ene->eneId;
    did = ccGetDrainId(id);
    ent1 = &enemyTbl[id].entry;
    ccs1 = ent1->ccsc;
    if (ene->ccsc2) {
        ccs2 = ene->ccsc2;
        wk->eflag = 1;
    }

    entd = &enemyTbl[did].entry;
    ccsd = entd->ccsc;
    wk->cmp1 = new ccClump((ccClumpChunk*)ccs1->GetChunkAdrsF("CMP_trall", 0));
    ccEntryChangeCLUT(ent1, wk->cmp1);
    wk->anm1 = new ccAnm;
    wk->anm1->ApplyClump(wk->cmp1, ccs1);
    wk->anm1->SetAnm((ccAnmChunk*)GetChunk(ccs1, ent1->anm[6]), 0);
    wk->anm1->AnimateForward();
    wk->anm1->SetShadowSw(0);
    if (wk->eflag) {
        ccGetNameBossAnm(ene->anmTbl[6], cname);
        wk->cmp2 = new ccClump((ccClumpChunk*)ccs2->GetChunkAdrsF("CMP_trall", 0));
        wk->anm2 = new ccAnm;
        wk->anm2->ApplyClump(wk->cmp2, ccs2);
        wk->anm2->SetAnm((ccAnmChunk*)ccs2->GetChunkAdrsF(cname, 0), 0);
        wk->anm2->AnimateForward();
        wk->anm2->SetShadowSw(0);
    }

    wk->cmpd = new ccClump((ccClumpChunk*)ccsd->GetChunkAdrsF("CMP_trall", 0));
    ccEntryChangeCLUT(entd, wk->cmpd);
    wk->anmd = new ccAnm;
    wk->anmd->ApplyClump(wk->cmpd, ccsd);
    wk->anmd->SetAnm((ccAnmChunk*)GetChunk(ccsd, entd->anm[6]), 0);
    wk->anmd->AnimateForward();
    wk->anmd->SetShadowSw(0);
    strmccs = (ccStream*)ThreadParam(data, 2);
    while (!(strmccs->state & 8)) {
        tsm->Breath(1);
    }

    while (1) {
        tsm->Breath(1);
        if (!ccStream::GetCCSAdrs(strmccs) || !(strmccs->state & 0x40)) {
            break;
        }

        if (strmccs->defaultLayer) {
            if (!ccLayerDrawable(strmccs->defaultLayer)) {
                continue;
            }

            ccLayer::active = strmccs->defaultLayer;
        }

        switch (ThreadParam(data, 1)) {
        case 0:
            break;
        case 1:
            ccDrawEnv::active = strmccs->drawEnv;
            if (wk->eflag) {
                wk->anm2->AnimateForward();
                wk->anm2->SetMatrix_PosRotZYX(pos, dirc);
                wk->anm2->Draw();
            }

            wk->anm1->AnimateForward();
            wk->anm1->SetMatrix_PosRotZYX(pos, dirc);
            wk->anm1->Draw();
            break;
        case 2:
            ccDrawEnv::active = strmccs->drawEnv;
            wk->anmd->AnimateForward();
            wk->anmd->SetMatrix_PosRotZYX(pos, dirc);
            wk->anmd->Draw();
            break;
        case 3:
            goto end;
        }
    }
end:
    while (1) {
        tsm->Breath(1);
    }
}

void ccThDrainEnemyDelete(void* t)
{
    ccDispDrainEnemy* wk;

    wk = (ccDispDrainEnemy*)t;

    delete wk->anm1;
    delete wk->cmp1;

    if (wk->eflag) {
        delete wk->anm2;
        delete wk->cmp2;
    }
    delete wk->anmd;
    delete wk->cmpd;

    delete wk;
}
