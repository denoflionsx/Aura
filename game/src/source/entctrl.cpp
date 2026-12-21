#include "source/entctrl.h"

#include "math.h"
#include "string.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <span>
#include <vector>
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
#include "source/stream.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
int PC_NetEnemyBlocked(); // port/game/net_enemies.cpp: a party member's game shows the leader's enemies instead
float PC_NetNearestPlayer(float* pos, float dist); // ... a party leader's world wakes near its members too
void PC_NetDropped(ccEntryParam* ep); // ... a party leader's item left by an enemy or a circle: its members get one too
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "imoq/text.h"

namespace {

struct EntryObjRoutineScratch {
    /* 0x00 */ sceVu0FVECTOR fv;
    /* 0x10 */ float dirc;
};

} // namespace

ccEntryCtrl* g_entCtrl;

class ccDispDrainEnemy {
public:
    ccClump* cmp1 = nullptr;
    ccClump* cmp2 = nullptr;
    ccClump* cmpd = nullptr;
    ccAnm* anm1 = nullptr;
    ccAnm* anm2 = nullptr;
    ccAnm* anmd = nullptr;
};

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

ccEntryList g_entryList = { 0 };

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
    int esize = 0;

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
    for (i = 0; i < std::ssize(ccEntryRaceTbl); i++) {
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
    int raceId = 0;

    ccGetEnemyRace(id, &race, &raceId);
    if (raceId == 0) {
        return 1;
    }
    return 0;
}

int ccGetDrainId(int id)
{
    int drainId;
    int race = 0;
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

    imoq::CopyText(cname, sp);

    cp = cname;
    cp[7] = 'x';

    strcpy(dp, cp);
}

unsigned char ccCheckNameExtObject(const char* name)
{
    ccChunkName cname;
    char* cp;

    imoq::CopyText(cname, name);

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
    const char* cp;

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

constexpr int kEnemyGroupSize = 3;
static std::vector<int> sRegisteredEnemies;

extern "C" void ps2_log(const char* fmt, ...);

int PC_TestRegisteredKind(int index)
{
    return index < 0 || sRegisteredEnemies.empty() ? -1 : sRegisteredEnemies[index % sRegisteredEnemies.size()];
}

void ccInitRegisterEnemy()
{
    const int enemyCount = ccGetEnemyCount();
    for (int i = 0; i < enemyCount; ++i) {
        ccEntry* ent = &enemyTbl[i].entry;
        int lrace = 0;
        int lrid = 0;
        ccGetEnemyRace(i, &lrace, &lrid);
        ent->func = ccEntryRaceTbl[lrace].func;
        ent->exist = 0;
    }

    sRegisteredEnemies.clear();
}

static void Request_Enemy_Files(int id)
{
    enemyTbl[id].entry.exist = 1;
    int middle_boss = ccCheckMiddleBoss(id);
    if (middle_boss >= 0) {
        if (middle_boss >= ccGetEnemyCount()) {
            return;
        }
        enemyTbl[middle_boss].entry.exist = 1;
        id = middle_boss;
    }
    int drained = ccGetDrainId(id);
    if (drained >= 0 && drained < ccGetEnemyCount()) {
        enemyTbl[drained].entry.exist = 1;
    }
}

void ccRegisterEnemyOne(int id)
{
    if (id < 0 || id >= ccGetEnemyCount()) {
        return;
    }

    // Keep duplicates to preserve spawn weights.
    sRegisteredEnemies.push_back(id);
    Request_Enemy_Files(id);
}

static std::span<const int> Enemy_Group(int server, int category, int rank)
{
    if (server < 0 || server >= imoq::kServerCount || category < 0 || category >= ENEMY_LIST_CATEGORY_COUNT) {
        return {};
    }
    const auto& group = Get_Enemy_List(volumeNum, server, category);
    if (!group.list || group.num <= 0) {
        return {};
    }
    int count = std::min(group.num, kEnemyGroupSize);
    int start = std::clamp(rank, 0, group.num - count);
    return { group.list + start, static_cast<usize>(count) };
}

void ccRegisterEnemyList(int server, int category, int rank)
{
    auto group = Enemy_Group(server, category, rank);
    int kinds[kEnemyGroupSize];
    int count = 0;
    for (const char* cursor = std::getenv("IMOQ_TEST_KINDS"); cursor && *cursor && count < kEnemyGroupSize;) {
        char* end;
        long kind = std::strtol(cursor, &end, 10);
        if (cursor != end && kind >= 0 && kind < ccGetEnemyCount()) {
            kinds[count++] = static_cast<int>(kind);
        }
        cursor = std::strchr(end, ',');
        if (cursor) {
            ++cursor;
        }
    }
    if (count) {
        for (int index = count; index < kEnemyGroupSize; ++index) {
            kinds[index] = kinds[index % count];
        }
        ps2_log("[oracle] IMOQ_TEST_KINDS: %d %d %d", kinds[0], kinds[1], kinds[2]);
        group = kinds;
    }

    for (int id : group) {
        ccRegisterEnemyOne(id);
    }
}

int ccAnalyzeEnemyList(int server, int category, int rank)
{
    int level = 0;
    for (int id : Enemy_Group(server, category, rank)) {
        if (id >= 0 && id < ccGetEnemyCount()) {
            level = std::max<int>(level, enemyTbl[id].param.base.level);
        }
    }
    return level;
}

void PC_EnemyGroupIds(int server, int category, int rank, short out[3])
{
    auto group = Enemy_Group(server, category, rank);
    for (int i = 0; i < 3; i++) {
        out[i] = i < (int)group.size() && group[i] >= 0 && group[i] < ccGetEnemyCount() ? (short)group[i] : (short)-1;
    }
}

void ccInitRegisterGimmick()
{
    const int gimmickCount = ccGetGimmickCount();
    for (int i = 0; i < gimmickCount; ++i) {
        gimmickTbl[i].entry.exist = 0;
    }
}

void ccRegisterGimmick(int id)
{
    if (id >= 0 && id < ccGetGimmickCount()) {
        gimmickTbl[id].entry.exist = 1;
    }
}

void ccEntctrlReleaseTables()
{
    std::vector<int>().swap(sRegisteredEnemies);
}

void ccInitRegisterNpc()
{
    for (int index = 0; index < ccGetNpcCount(); ++index) {
        npcTbl[index].entry.exist = 0;
    }
}

int ccRegisterNpc(int id)
{
    if (id < 0 || id >= ccGetNpcCount() || npcTbl[id].entry.exist) {
        return 1;
    }
    npcTbl[id].entry.exist = 1;
    return 0;
}

class ccEntryClutName {
public:
    char name[30];
};

// Middle-boss archives swap the fourth character of the enemy archive for 'X' (EUG1.CCS -> EUGX.CCS).
static inline void ccGetNameBossCCS(const char* sp, char (&dp)[30])
{
    imoq::CopyText(dp, sp);
    dp[3] = 'X';
}

static inline void ccGetNameCCS(const char* sp, char* dp)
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

    // Room changes and cutscenes can keep actors outside the new spawn list.
    for (auto* enemy = g_entCtrl ? g_entCtrl->enHead : g_entryList.enHead; enemy; enemy = enemy->next) {
        Request_Enemy_Files(enemy->entParam.id);
    }
    for (auto* object = g_entCtrl ? g_entCtrl->gimHead : g_entryList.gimHead; object; object = object->next) {
        ccRegisterGimmick(object->entParam.id);
    }
    if (g_entCtrl ? g_entCtrl->mcHead : g_entryList.mcHead) {
        ccRegisterGimmick(15);
    }
    for (auto* npc = g_entCtrl ? g_entCtrl->npcHead : g_entryList.npcHead; npc; npc = npc->next) {
        ccRegisterNpc(npc->entParam.id);
    }

    const int enemyCount = ccGetEnemyCount();
    for (i = 0; i < enemyCount; i++) {
        ent = &enemyTbl[i].entry;
        if (ent->exist) {
            char bossName[30];
            ccFileList bossFileList = { 13, bossName };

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
                ccGetNameBossCCS(ent->fileList.name, bossName);
                ccAddFileListOne(&bossFileList);
            }
        }
    }

    const int gimmickCount = ccGetGimmickCount();
    for (i = 0; i < gimmickCount; i++) {
        ent = &gimmickTbl[i].entry;
        if (ent->exist) {
            ccAddFileListOne(&ent->fileList);
        }
    }

    const int npcCount = ccGetNpcCount();
    for (i = 0; i < npcCount; i++) {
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

}

void PC_NetEntryObjGone(ccEntryObj* obj); // port/game/net_presence.cpp

ccEntryObj::~ccEntryObj()
{
    PC_NetEntryObjGone(this);
    if (ccs2Flag) {
        delete anm2;
        delete clump2;
    }
    delete anm;
    delete clump;
}

void ccEntryObj::routine()
{
    sceVu0FVECTOR grad;
    float trad;
    EntryObjRoutineScratch* s;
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

    s = static_cast<EntryObjRoutineScratch*>(ccSpadAlloc(sizeof(EntryObjRoutineScratch)));

    ccTransPosW2P(s->fv, pos);

    s->fv[0] *= -1.0f;
    s->fv[1] *= -1.0f;
    s->fv[2] = 0.0f;
    s->fv[3] = 1.0f;

    plDist = sqrtf(sceVu0InnerProduct(s->fv, s->fv));
    plDist = PC_NetNearestPlayer(pos, plDist);
    s->dirc = 1.5707964f + atan2f(s->fv[1], s->fv[0]);

    if (s->dirc > 3.1415927f) {
        s->dirc -= 6.2831855f;
    }
    if (s->dirc < -3.1415927f) {
        s->dirc += 6.2831855f;
    }
    plDirc = s->dirc;

    ccSpadFree(s);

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

    const int enemyCount = ccGetEnemyCount();
    for (i = 0; i < enemyCount; i++) {
        ent = &enemyTbl[i].entry;
        if (ent->exist) {
            int ctype;

            ccGetNameCCS(ent->fileList.name, ccsName);

            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
            ctype = enemyTbl[i].param.base.type;
            if (ctype == 0x40) {
                ccChunkName ccsName;
                char bossName[30];

                ccGetNameBossCCS(ent->fileList.name, bossName);
                ccGetNameCCS(bossName, ccsName);

                ent->ccsc2 = ccStream::GetCCSAdrs(ccsName);
            }
        }
    }

    const int gimmickCount = ccGetGimmickCount();
    for (i = 0; i < gimmickCount; i++) {
        ent = &gimmickTbl[i].entry;
        if (ent->exist) {
            ccGetNameCCS(ent->fileList.name, ccsName);

            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
        }
    }

    const int npcCount = ccGetNpcCount();
    for (i = 0; i < npcCount; i++) {
        ent = &npcTbl[i].entry;
        if (ent->exist) {
            ccGetNameCCS(ent->fileList.name, ccsName);

            ent->ccsc = ccStream::GetCCSAdrs(ccsName);
        }
    }
}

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

            ep = obj->entParam;

            sceVu0CopyVector(ep.pos, obj->pos);
            sceVu0CopyVector(ep.dirc, obj->dirc);
            ep.type = 1;
            ep.id = lid;
            ep.entRoot = 1;

            ep.land = -1;

            ep.param[0] = ep.param[1] = ep.param[2] = ep.param[3] = -1;

            entryObject(&ep);
            PC_NetDropped(&ep);

            effRemoveTrap(ep.pos, 0x67, 0x79);

            ccSeOn3D(0xD7, ep.pos);
        }
    }
}

static int ccRandomRegisterEnemy()
{
    if (sRegisteredEnemies.empty()) {
        return -1;
    }
    auto index = ccRand() % std::ssize(sRegisteredEnemies);
    return sRegisteredEnemies[index < 0 ? -index : index];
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
            if (lid < 0) {
                return;
            }
            break;
        }
    }

    ep = obj->entParam;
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
    if (ep.type == 1) { // an item rather than enemies
        PC_NetDropped(&ep);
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

unsigned char ccEntryCtrl::entryObjectCheck(ccEntryParam* ep, ccEntryObj*)
{
    switch (ep->type) {
    case 1:
        switch (ep->id) {
        case 15:
            // The caller still returns 0
            entryMagicCircle(ep);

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
            if (ep->id < 0) {
                return 1;
            }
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
                    if (lid < 0) {
                        break;
                    }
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
    int objNum = 0;

    switch (ep->type) {
    case 0:
        if (ep->id == -1) {
            ep->id = ccRandomRegisterEnemy();
        }
        if (ep->id < 0 || ep->id >= ccGetEnemyCount()) {
            return nullptr;
        }
        entT = &enemyTbl[ep->id].entry;
        objNum = entT->esize;
        if (objNum <= 0) {
            return nullptr;
        }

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

void ccEntryCtrl::routineAllObject()
{
    routineEnemy();
    routineMagicCircle();
    routineGimmick();
    routineNpc();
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

    if (PC_NetEnemyBlocked()) {
        return 0;
    }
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
    ccEntryParam* ep;
    sceVu0FVECTOR lpos;
    // Unused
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
        entc->routineAllObject();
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

    if (gameSta != 5) {
        ccEntctrlReleaseTables();
    }

    delete entc;
    g_entCtrl = nullptr;
}

inline int ccLayerDrawable(ccLayer* layer)
{
    return layer->flipFlag > 0 ? 0 : 1;
}

void ccThDrainEnemy(void* data)
{
    ccTscb* tsm;
    ccEnemy* ene;
    ccEntry* ent1;
    ccEntry* entd;
    ccStream* ccs1;
    ccStream* ccs2 = nullptr;
    ccStream* ccsd;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR dirc;
    int id;
    int did;
    ccDispDrainEnemy* wk;

    ccChunkName cname;
    ccStream* strmccs;

    tsm = static_cast<ccTscb*>(data);
    strmccs = tsm->GetPointer<ccStream>(2);
    ene = tsm->GetPointer<ccEnemy>(0);
    if (!strmccs || ccGetStreamAdrs() != strmccs || !ccCheckTarget(ene)) {
        return;
    }

    wk = new ccDispDrainEnemy;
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
    id = ene->eneId;
    did = ccGetDrainId(id);
    ent1 = &enemyTbl[id].entry;
    ccs1 = ent1->ccsc;
    ccs2 = ene->ccsc2;

    entd = &enemyTbl[did].entry;
    ccsd = entd->ccsc;
    wk->cmp1 = new ccClump((ccClumpChunk*)GetChunk(ccs1, "CMP_trall"));
    ccEntryChangeCLUT(ent1, wk->cmp1);
    wk->anm1 = new ccAnm;
    wk->anm1->ApplyClump(wk->cmp1, ccs1);
    wk->anm1->SetAnm((ccAnmChunk*)GetChunk(ccs1, ent1->anm[6]), 0);
    wk->anm1->AnimateForward();
    wk->anm1->SetShadowSw(0);
    if (ccs2) {
        ccGetNameBossAnm(ene->anmTbl[6], cname);
        wk->cmp2 = new ccClump((ccClumpChunk*)GetChunk(ccs2, "CMP_trall"));
        wk->anm2 = new ccAnm;
        wk->anm2->ApplyClump(wk->cmp2, ccs2);
        wk->anm2->SetAnm((ccAnmChunk*)ccs2->GetChunkAdrsF(cname, 0), 0);
        wk->anm2->AnimateForward();
        wk->anm2->SetShadowSw(0);
    }

    wk->cmpd = new ccClump((ccClumpChunk*)GetChunk(ccsd, "CMP_trall"));
    ccEntryChangeCLUT(entd, wk->cmpd);
    wk->anmd = new ccAnm;
    wk->anmd->ApplyClump(wk->cmpd, ccsd);
    wk->anmd->SetAnm((ccAnmChunk*)GetChunk(ccsd, entd->anm[6]), 0);
    wk->anmd->AnimateForward();
    wk->anmd->SetShadowSw(0);

    for (;;) {
        tsm->Breath(1);
        if (ccGetStreamAdrs() != strmccs || !(strmccs->state & 0x40)) {
            break;
        }

        if (strmccs->defaultLayer) {
            if (!ccLayerDrawable(strmccs->defaultLayer)) {
                continue;
            }

            ccLayer::active = strmccs->defaultLayer;
        }

        switch (tsm->GetParamValue(1)) {
        case 0:
            break;
        case 1:
            ccDrawEnv::active = strmccs->drawEnv;
            if (wk->anm2) {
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

    delete wk->anm2;
    delete wk->cmp2;
    delete wk->anmd;
    delete wk->cmpd;

    delete wk;
}
