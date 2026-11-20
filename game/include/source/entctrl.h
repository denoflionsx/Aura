#ifndef ENTCTRL_H
#define ENTCTRL_H

#include "types.h"
#include "source/common.h"
#include "source/filelib.h"

class ccChar;

class ccAnm;
class ccClump;
class ccStream;

class ccEntryParam {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ sceVu0FVECTOR dirc;
    /* 0x20 */ int type;
    /* 0x24 */ int id;
    /* 0x28 */ int area;
    /* 0x2C */ int areaNum;
    /* 0x30 */ int floor;
    /* 0x34 */ int block;
    /* 0x38 */ int x;
    /* 0x3C */ int y;
    /* 0x40 */ int entRoot;
    /* 0x44 */ int land;
    /* 0x48 */ spointer param[4];
}; /* size 0x60 */

class ccEntryObj : public ccChar {
public:
    /* 0xE0 */ unsigned char objFlag : 1;
    /* 0xE0 */ unsigned char initFlag : 1;
    /* 0xE0 */ unsigned char freezeFlag : 1;
    /* 0xE0 */ unsigned char affectFlag : 1;
    /* 0xE0 */ unsigned char dispSW : 1;
    /* 0xE0 */ unsigned char destFlag : 1;
    /* 0xE0 */ unsigned char cmndFlag : 1;
    /* 0xE0 */ unsigned char ccs2Flag : 1;
    /* 0xE4 */ float plDist;
    /* 0xE8 */ float plDirc;
    /* 0xEC */ int alpha;
    /* 0xF0 */ signed short fadeFlag;
    /* 0xF2 */ signed short fadeCnt;
    /* 0xF4 */ signed short grotDeg;
    /* 0xF6 */ signed short grotSpd;
    /* 0x100 */ ccEntryParam entParam;
    /* 0x160 */ ccCharHit bodyHit;
    /* 0x1B0 */ ccChunkName* anmTbl;
    /* 0x1B4 */ ccStream* ccsc2;
    /* 0x1B8 */ ccClump* clump2;
    /* 0x1BC */ ccAnm* anm2;
    /* 0x1C0 */ ccEntryObj* pre;
    /* 0x1C4 */ ccEntryObj* next;
    /* 0x1C8 */ void (*destFunc)(ccEntryObj*);
    /* 0x1CC: vtable pointer */

    ccEntryObj();
    ~ccEntryObj();
    virtual unsigned char main()
    {
        return 0;
    }

    void routine();
    void deleteCmnd(int flg);
}; /* size 0x1d0 */

class ccEntry {
public:
    /* 0x00 */ int exist;
    /* 0x04 */ ccChar* (*func)(ccEntry*);
    /* 0x08 */ int esize;
    /* 0x0C */ ccEntryParam* ep;
    /* 0x10 */ ccStream* ccsc;
    /* 0x14 */ ccStream* ccsc2;
    /* 0x18 */ ccChunkName* anm;
    /* 0x20 */ ccChunkName clut CHUNKNAME_ALIGN;
    /* 0x40 */ ccFileList fileList;
}; /* size 0x48 */
#ifndef PC_PORT
typedef char check_size_ccEntry[sizeof(ccEntry) == 0x48 ? 1 : -1];
#endif

class ccEntryCtrl {
public:
    /* 0x00 */ int area;
    /* 0x04 */ int areaNum;
    /* 0x08 */ int floor;
    /* 0x0C */ int block;
    /* 0x10 */ int enNum;
    /* 0x14 */ ccEntryObj* enHead;
    /* 0x18 */ ccEntryObj* enFoot;
    /* 0x1C */ int mcNum;
    /* 0x20 */ ccEntryObj* mcHead;
    /* 0x24 */ ccEntryObj* mcFoot;
    /* 0x28 */ int gimNum;
    /* 0x2C */ ccEntryObj* gimHead;
    /* 0x30 */ ccEntryObj* gimFoot;
    /* 0x34 */ int npcNum;
    /* 0x38 */ ccEntryObj* npcHead;
    /* 0x3C */ ccEntryObj* npcFoot;

    ccEntryCtrl()
    {
        enNum = 0;
        enHead = enFoot = 0;
        mcNum = 0;
        mcHead = mcFoot = 0;
        gimNum = 0;
        gimHead = gimFoot = 0;
        npcNum = 0;
        npcHead = npcFoot = 0;
    }

    ccEntryObj* entryObject(ccEntryParam* ep, int objNum);
    ccEntryObj* entryObject(ccEntryParam* ep);
    void deleteEventEntry(ccEntryParam* ep);
    void entryCircleObject(ccEntryObj* obj);
    void entryEnemyObject(ccEntryObj* obj);
    unsigned char entryObjectCheck(ccEntryParam* ep, ccEntryObj* ret);
    void initEntryCCS();
    void initObject(ccEntryObj* obj);
    ccEntryObj* entryEnemy(ccEntryParam* ep);
    ccEntryObj* entryGimmick(ccEntryParam* ep);
    ccEntryObj* entryNpc(ccEntryParam* ep);
    void restoreEntry();
    ccEntryObj* entryMagicCircle(ccEntryParam* param);
    void deleteAllObject();
    void deleteEnemy(ccEntryObj* obj);
    void routineEnemy();
    void deleteAllEnemy();
    void deleteMagicCircle(ccEntryObj* obj);
    void routineMagicCircle();
    void deleteAllMagicCircle();
    void deleteGimmick(ccEntryObj* obj);
    void routineGimmick();
    void deleteAllGimmick();
    void deleteNpc(ccEntryObj* obj);
    void routineNpc();
    void deleteAllNpc();
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccEntryCtrl[sizeof(ccEntryCtrl) == 0x40 ? 1 : -1];
#endif

extern ccEntryCtrl* g_entCtrl;

void ccEntryParamCopy(ccEntryParam* dst, ccEntryParam* src);
void ccEntryParamClear(ccEntryParam* p);
void ccRegisterNpc(int lid);
void ccEntryChangeCLUT(ccEntry* ent, ccClump* clump);

class ccEnemyList {
public:
    /* 0x00 */ int* list;
    /* 0x04 */ int num;
}; /* size 0x8 */

int ccCheckActiveEnemy();
unsigned char ccCheckFountain();
int ccCheckObjectSize(ccChar* tptr);
int ccCheckMiddleBoss(int lid);
void ccGetEnemyRace(int id, int* race, int* raceId);
unsigned char ccCheckDrainEnemy(int id);
int ccGetDrainId(int id);
void ccClearConditionAllEnemy();
void ccGetNameBossAnm(char* sp, char* dp);
void ccInitRegisterAll();
void ccRegisterEnemyOne(int lid);
void ccRegisterEnemyList(int lsv, int ltp, int lrk);
int ccAnalyzeEnemyList(int lsv, int ltp, int lrk);
void ccRegisterGimmick(int lid);
void ccThDrainEnemy(void* data);

void ccInitRegisterEnemy();
void ccInitRegisterGimmick();
void ccInitRegisterNpc();
void ccThDrainEnemyDelete(void* t);
void ccThEntryCtrlDelete(void* t);

unsigned char ccCheckActiveObject();
unsigned char ccCheckActiveObject(int floor, int block);
void ccAddRequestFileListEntry();
void ccThEntryCtrl(void* data);

unsigned char ccCheckNameExtObject(const char* name);

#endif
