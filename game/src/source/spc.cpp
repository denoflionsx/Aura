#include "source/constants.h"
#include "cchalt.h"
#include "libvu0.h"
#include "source/calc.h"
#include "source/fellow.h"
#include "source/filelib.h"
#include "source/gmgate.h"
#include "system/libhit.h"
#include "source/hit.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/syshelper.h"
#include "source/world_man.h"
#include "source/mother.h"
#include "source/message.h"
#include "source/event.h"
#include "source/ccnavi.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/lattice.h"
#include "stdlib.h"
// The port's character creation (port/game/body.cpp): Kite's body file may be another's.
char* PC_BodyName(int spcID, char* name);
const char* PC_BodyExtraFile(int spcID, int k);
void PC_KiteClass(); // ... and his class follows that body
#include "string.h"
#include "source/skillparam.h"
#include "source/player.h"
#include "source/gamectrl.h"
#include "source/ccSaveData.h"
#include "math.h"
#include "source/party.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include "source/common.h"
#include "source/evmng.h"
#include "source/particle.h"
#include "source/skill.h"
#include "source/vector.h"
#include "source/personal.h"
#include "source/menumsg.h"
int PC_RecordCastOf(int id); // port/game/net_members.cpp: the cast member whose record an id has (online, a second of one's body)
#define PC_CAST_OF(id) PC_RecordCastOf(id)
#include <iterator>
#include "imoq/text.h"

inline void StopLattice(ccLattice* l)
{
    l->cFlag = 1;
}

// First five floats: SetCharPosition's in/out record

int ccAISysMsgSendP(int name, short sender, unsigned short receiver, unsigned short priority, unsigned short delayTime, unsigned short time, int p, void* data);

ccSPC ccSpcManager;
STPOS StartPos[5];
unsigned char spcConditionEffectFlag;
int spcMotherFlag;
ccFileList spcTempFileList;
int gateHackingOutID;
short spcOpnCnt = 60;
short spcCheckInBattleOld;
short spcBattleCondition;

// Character ID 0 is the player; the rest come from the fellow definitions.
static ccSpcChar* ccSpcStart(int id, int listNum, int cmd)
{
    return id == 0 ? ccPlayerStart(listNum, cmd) : ccFellowStart(id, listNum, cmd);
}

ccFileList equipFileList[41];
ccFileList GateHackOutFileList = { 18, 0 };

const char* GateHackOutCcsName[27] = {
    "7404cam", "7407cam", "7408cam", "7410cam", "7412cam", "7424cam", "7429cam", "7430cam", "7431cam", "7433cam", "7435cam", "7437cam", "7447cam", "7451cam",
    "7453cam", "7454cam", "7456cam", "7457cam", "7467cam", "7476cam", "7477cam", "7478cam", "7479cam", "7480cam", "7481cam", "7482cam", "7484cam",
};

ccSpcChar::ccSpcChar()
{
    int i;

    pauseSW = 0;
    dispSW = 1;
    restraintSW = 0;
    moveFlag = 0;
    stopFlag = 1;
    runFlag = 0;
    ghostFlag = 0;
    noDeathFlag = 0;

    weaponChangeSW = 0;

    exitFlag = 0;
    trajectorySW = 0;
    recallFlag = 0;
    lostHeadFlag = 0;
    partyFlag = 0;

    armsEffectSW = 0;

    status = 0;
    actNum = 0;
    actNumOld = 0;
    atkAnmCnt = 0;
    anmFlag = 0;
    anmFlagSkill = 0;
    deathCnt = 0;
    actCnt = 0;
    reactCnt = 0;
    stopCnt = 0;
    transferLag = 0;

    speed = 0.0f;
    speedRate = 1.0f;
    nowSpeed = 0.0f;

    cloak = 1.0f;

    cnt = 0;
    id = -1;
    cycle = rand() >> 3;

    consecutiveCnt = 30;
    walkRunCnt = 0;

    attack = 0;

    ai = 0;

    modelWeaponL = 0;
    modelWeaponR = 0;
    weaponEffL = 0;
    weaponEffR = 0;

    for (i = 0; i < std::ssize(weaponPos); i++) {
        weaponPos[i] = 0;
    }
}

ccSpcChar::~ccSpcChar()
{
    if (modelWeaponL != 0) {
        delete modelWeaponL;
    }
    if (modelWeaponR != 0) {
        delete modelWeaponR;
    }
    if (weaponEffL != 0) {
        delete weaponEffL;
    }
    if (weaponEffR != 0) {
        delete weaponEffR;
    }
    if (ai != 0) {
        delete ai;
    }
}

void ccSpcChar::SetActNum(int n)
{
    actNum = n;
}

void ccSpcChar::SetActNumOld(int n)
{
    actNumOld = n;
}

static inline void SetWeaponOf(ccSpcParam* p, short w)
{
    p->equipment.weapon = w;
}

void ccSpcChar::EquipWeapon()
{
    char name[32];

    if (weaponChangeSW == 1) {
        ccsWeapon = ccSpcManager.registry[SpcListNum].weaponNew;
        SetWeaponOf((ccSpcParam*)personality, ccSpcManager.registry[SpcListNum].equip.weapon);
    }
    else {
        ccsWeapon = ccSpcManager.registry[SpcListNum].weapon;
        ccSpcManager.ClearReserveWeapon(SpcListNum);
    }

    switch (((ccSpcParam*)personality)->job) {
    case 1:
    case 2:
        ccMakeModelName(name, ccsWeapon->ccsName, 0);
        if (modelWeaponR != 0) {
            delete modelWeaponR;
        }

        modelWeaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandR->SetModel(modelWeaponR);

        weaponPos[0] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w01", 1);
        weaponPos[1] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w02", 1);

        if (weaponEffR == 0) {
            weaponEffR = new ccLattice(2, 0);
        }

        break;

    case 0:
        ccMakeModelName(name, ccsWeapon->ccsName, 1);
        if (modelWeaponR != 0) {
            delete modelWeaponR;
        }

        modelWeaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandR->SetModel(modelWeaponR);

        ccMakeModelName(name, ccsWeapon->ccsName, 2);
        if (modelWeaponL != 0) {
            delete modelWeaponL;
        }

        modelWeaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandL->SetModel(modelWeaponL);

        weaponPos[0] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w01", 1);
        weaponPos[1] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w02", 1);
        weaponPos[2] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w03", 1);
        weaponPos[3] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w04", 1);

        if (weaponEffL == 0) {
            weaponEffL = new ccLattice(2, 0);
        }
        if (weaponEffR == 0) {
            weaponEffR = new ccLattice(2, 0);
        }

        break;

    case 3:
        ccMakeModelName(name, ccsWeapon->ccsName, 0);
        if (modelWeaponL != 0) {
            delete modelWeaponL;
        }

        modelWeaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandL->SetModel(modelWeaponL);

        weaponPos[0] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w01", 1);
        weaponPos[1] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w02", 1);

        if (weaponEffL == 0) {
            weaponEffL = new ccLattice(2, 0);
        }

        break;

    case 5:
        ccMakeModelName(name, ccsWeapon->ccsName, 0);
        if (modelWeaponR != 0) {
            delete modelWeaponR;
        }

        modelWeaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandR->SetModel(modelWeaponR);

        weaponPos[0] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w01", 1);
        weaponPos[1] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w02", 1);

        if (weaponEffR == 0) {
            weaponEffR = new ccLattice(2, 0);
        }

        break;

    case 4:
        ccMakeModelName(name, ccsWeapon->ccsName, 0);
        if (modelWeaponR != 0) {
            delete modelWeaponR;
        }

        modelWeaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(name, 0), 0, 0);

        objHandR->SetModel(modelWeaponR);

        weaponPos[0] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w02", 1);
        weaponPos[1] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w01", 1);
        weaponPos[2] = (ccDummyPosRotChunk*)ccsWeapon->GetChunkAdrsF("DMY_xdummy_w03", 1);

        if (weaponEffR == 0) {
            weaponEffR = new ccLattice(3, 0);
        }

        break;

    default:
        ccHalt();
        break;
    }
}

void ccSpcChar::DeleteWeaponCCS()
{
    ccSpcManager.ChangeWeaponOldNewCcs(SpcListNum);
}

void ccSpcChar::ArmsEffect()
{
    int asw;

    if (weaponPos[0] == 0 && weaponPos[1] == 0 && weaponPos[2] == 0 && weaponPos[3] == 0) {
        return;
    }

    switch (((ccSpcParam*)personality)->job) {
    case 0:
        sceVu0ApplyMatrix(weaponEffPos[0], objHandR->lwMatrix, weaponPos[0]->pos);
        sceVu0ApplyMatrix(weaponEffPos[1], objHandL->lwMatrix, weaponPos[1]->pos);
        sceVu0ApplyMatrix(weaponEffPos[2], objHandR->lwMatrix, weaponPos[2]->pos);
        sceVu0ApplyMatrix(weaponEffPos[3], objHandL->lwMatrix, weaponPos[3]->pos);

        weaponEffPos[0][3] = 1.0f;
        weaponEffPos[1][3] = 1.0f;
        weaponEffPos[2][3] = 1.0f;
        weaponEffPos[3][3] = 1.0f;

        weaponEffR->ClearCnt();
        weaponEffL->ClearCnt();
        asw = ccGetEquipParam(0, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;

        if (trajectorySW || asw != -1) {
            weaponEffR->NextVertex();
            weaponEffR->SetPos(weaponEffPos[0], 0);
            weaponEffR->SetPos(weaponEffPos[2], 1);

            weaponEffL->NextVertex();
            weaponEffL->SetPos(weaponEffPos[1], 0);
            weaponEffL->SetPos(weaponEffPos[3], 1);

            if (!trajectorySW || (trajectorySW == true && asw != -1 && skillID == 1)) {
                _SetArmsEffectColor(asw);
            }
        }

        weaponEffR->Disp();
        weaponEffL->Disp();

        break;

    case 4:
        sceVu0ApplyMatrix(weaponEffPos[0], objHandR->lwMatrix, weaponPos[0]->pos);
        sceVu0ApplyMatrix(weaponEffPos[1], objHandR->lwMatrix, weaponPos[1]->pos);
        sceVu0ApplyMatrix(weaponEffPos[2], objHandR->lwMatrix, weaponPos[2]->pos);
        weaponEffPos[0][3] = 1.0f;
        weaponEffPos[1][3] = 1.0f;
        weaponEffPos[3][3] = 1.0f;

        weaponEffR->ClearCnt();
        asw = ccGetEquipParam(4, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;

        if (trajectorySW || asw != -1) {
            weaponEffR->NextVertex();
            weaponEffR->SetPos(weaponEffPos[1], 0);
            weaponEffR->SetPos(weaponEffPos[0], 1);
            weaponEffR->SetPos(weaponEffPos[2], 2);

            if (!trajectorySW || (trajectorySW == true && asw != -1 && skillID == 1)) {
                _SetArmsEffectColor(asw);
            }
        }

        weaponEffR->Disp();

        break;

    case 1:
        asw = ccGetEquipParam(1, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;
        goto oneHand;

    case 2:
        asw = ccGetEquipParam(2, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;
        goto oneHand;

    case 5:
        asw = ccGetEquipParam(5, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;

    oneHand:
        sceVu0ApplyMatrix(weaponEffPos[0], objHandR->lwMatrix, weaponPos[0]->pos);
        sceVu0ApplyMatrix(weaponEffPos[1], objHandR->lwMatrix, weaponPos[1]->pos);
        weaponEffPos[0][3] = 1.0f;
        weaponEffPos[1][3] = 1.0f;

        weaponEffR->ClearCnt();
        if (trajectorySW || asw != -1) {
            weaponEffR->NextVertex();
            weaponEffR->SetPos(weaponEffPos[1], 0);
            weaponEffR->SetPos(weaponEffPos[0], 1);

            if (!trajectorySW || (trajectorySW == true && asw != -1 && skillID == 1)) {
                _SetArmsEffectColor(asw);
            }
        }

        weaponEffR->Disp();

        break;

    case 3:
        sceVu0ApplyMatrix(weaponEffPos[0], objHandL->lwMatrix, weaponPos[0]->pos);
        sceVu0ApplyMatrix(weaponEffPos[1], objHandL->lwMatrix, weaponPos[1]->pos);
        weaponEffPos[0][3] = 1.0f;
        weaponEffPos[1][3] = 1.0f;

        weaponEffL->ClearCnt();
        asw = ccGetEquipParam(3, ((ccSpcParam*)personality)->equipment.weapon)->auraSW;

        if (trajectorySW || asw != -1) {
            weaponEffL->NextVertex();
            weaponEffL->SetPos(weaponEffPos[1], 0);
            weaponEffL->SetPos(weaponEffPos[0], 1);

            if (!trajectorySW || (trajectorySW == true && asw != -1 && skillID == 1)) {
                _SetArmsEffectColor(asw);
            }
        }

        weaponEffL->Disp();

        break;

    default:
        ccHalt();
        break;
    }
}

void ccSpcChar::ClearArmsEffect()
{
    if (weaponPos[0] || weaponPos[1] || weaponPos[2] || weaponPos[3]) {
        switch (((ccSpcParam*)personality)->job) {
        case 0:
            StopLattice(weaponEffR);
            StopLattice(weaponEffL);
            break;

        case 1:
        case 2:
        case 4:
        case 5:
            StopLattice(weaponEffR);
            break;

        case 3:
            StopLattice(weaponEffL);
            break;
        }
    }
}

void ccSpcChar::SetArmsEffectColor(int sid)
{
    int c;

    c = ccSkillCheckTypeAttribute(ccGetSkillParam(sid)->type);

    _SetArmsEffectColor(c);
}

void ccSpcChar::_SetArmsEffectColor(int c)
{
    switch (((ccSpcParam*)personality)->job) {
    case 0:
        weaponEffL->color = c;
        weaponEffR->color = c;
        break;
    case 1:
    case 2:
    case 4:
    case 5:

        weaponEffR->color = c;
        break;
    case 3:

        weaponEffL->color = c;
        break;
    default:

        ccHalt();
        break;
    }
}

void ccSpcChar::StartArmsEffect(int sid)
{
    int n;

    if (ccSkillCheckType(sid) == 0) {
        n = ccGetArmsEffectAttribute(ccSkillCheckTypeAttribute(ccGetSkillParam(sid)->type));

        if (n) {
            if (!armsEffectSW) {
                armsEffectSW = 1;

                switch (((ccSpcParam*)personality)->job) {
                case 0:
                    startParticleEffect2(&weaponEffPos[0], &weaponEffPos[2], n, &armsEffectSW);
                    startParticleEffect2(&weaponEffPos[1], &weaponEffPos[3], n, &armsEffectSW);
                    break;

                case 1:
                case 2:
                case 3:
                case 4:
                case 5:
                    startParticleEffect2(&weaponEffPos[0], &weaponEffPos[1], n, &armsEffectSW);
                    break;

                default:
                    ccHalt();
                    break;
                }
            }
        }
        else {
            armsEffectSW = 0;
        }
    }
}

int ccSpcChar::CheckAction(int actType)
{
    switch (actType) {
    case 0:

        if (skillID <= 1 || !skillStatus) {
            if (actNum < 7) {
                return 1;
            }
        }
        break;
    case 3:

        if (skillID < 2) {
            if (actNum == 15 || actNum == 16) {
                return 1;
            }
            if (!skillStatus) {
                if (actNum < 7) {
                    return 1;
                }
            }
        }
        break;
    case 6:
    case 7:
        if (skillID < 2) {
            if (actNum == 15 || actNum == 16) {
                return 1;
            }

            if (!skillStatus) {
                if (actNum < 9) {
                    return 1;
                }
            }
        }
        break;
    case 1:
        if (skillID < 2) {
            if (!skillStatus) {
                if (actNum < 5) {
                    return 1;
                }
            }
        }
        break;
    case 2:
        if (actNum != 15 && actNum != 16 && actNum != 7 && actNum != 8 && actNum != 9) {
            return 1;
        }
        break;
    case 4:

        if (skillID < 2) {
            if (!skillStatus) {
                if (actNum == 6 || actNum == 5) {
                    return 1;
                }
            }
        }
        break;
    case 5:
        if (actNum == 0) {
            return 1;
        }
        break;
    }

    return 0;
}

float ccSpcChar::DistanceToTarget(ccChar* tt)
{
    sceVu0FVECTOR ap, tp;
    float result = 100000.0f;

    if (ccCheckTarget(tt)) {
        sceVu0CopyVector(tp, tt->posP);
        sceVu0SubVector(ap, tp, posP);
        ap[2] = 0.0f;
        ap[3] = 1.0f;

        result = sqrtf(sceVu0InnerProduct(ap, ap)) - (tt->GetBaseParam()->width + GetBaseParam()->width);
    }

    return result;
}

int ccSpcChar::CheckBootStatus()
{
    return ccSpcManager.registry[SpcListNum].bootParam;
}

void ccSpcChar::SetBootStatus(int cmd)
{
    if (cmd & 4) {
        if (ai) {
            ai->ManualMode();
        }
    }

    if (cmd & 1) {
        actNum = 2;

        if (!condition.dead) {
            bodyHit.HitEnable();
        }
    }

    if (cmd & 2) {
        actNum = 14;
        transferLag = 0;
        transparency = 0.0f;
        cloak = 0.0f;

        bodyHit.HitDisable();
    }

    if (cmd & 8) {
        actNum = 13;
        transferLag = 1;
        transparency = 0.0f;
        cloak = 0.0f;

        bodyHit.HitDisable();
    }
}

void ccSpcChar::RequestChatCmd(int cmd, ccChar* tp, int sid)
{
    if (ai) {
        ai->RequestChatCmd(cmd, tp, sid);
    }
}

void ccSpcChar::TransferIn()
{
    actNum = 13;
    actNumOld = 13;
    actCnt = 0;
}

void ccSpcChar::TransferOut()
{
    if (dispSW && cloak != 0.0f) {
        ConditionAdjustment();

        if (condition.dead == 4 || (actNum != 2 && actNum != 4)) {
            actNum = 12;
            actNumOld = -1;
        }
        else {
            actNum = 12;
            actNumOld = 12;
        }
        anmFlag = 0;
        actCnt = 0;
        moveFlag = 0;

        bodyHit.HitDisable();
    }

    if (ai) {
        if (!ai->manualSW) {
            ccDeleteCmnd(this);
        }
    }
    else {
        ccDeleteCmnd(this);
    }
}

void ccSpcChar::ManualModeAI(int ev)
{
    if (ev == 1 && checkPartyAnnihilation() == 0) {
        if (condition.dead) {
            condition.dead = 0;
            cloak = 1.0f;
            ghostFlag = 0;
            bodyHit.HitEnable();
        }

        if (actNum == 9 || actNum == 10 || actNum == 11) {
            actNum = 2;
            actNumOld = -1;
        }
    }

    if (ai) {
        ai->ManualMode();
    }
}

void ccSpcChar::ConditionAdjustment()
{
    switch (condition.dead) {
    case 5:
        HP = maxHP;

        SP = 0;

        bodyHit.HitEnable();

        condition.dead = 0;
        ghostFlag = 0;
        cloak = 1.0f;
        restraintSW = 0;
        cnt = 0;

        if (actNum != 2) {
            actNum = 2;
            actNumOld = -1;
        }
        break;

    case 2:
    case 3:
    case 4:
        HP = 0;
        SP = 0;
        bodyHit.HitDisable();

        ClearCondition((ccSpcParam*)personality);

        ClearConditionEffect();

        condition.dead = 4;
        ghostFlag = 1;
        cloak = 0.5f;
        restraintSW = 0;
        moveFlag = 0;
        trajectorySW = 0;
        cnt = 0;

        if (actNum == 9 || actNum == 10) {
            actNum = 2;
            actNumOld = -1;
        }
        break;
    }
}

inline float PlaneLength(float* p)
{
    float v[4];

    sceVu0CopyVector(v, p);
    v[2] = 0.0f;
    v[3] = 1.0f;
    return sqrtf(sceVu0InnerProduct(v, v));
}

int ccSpcChar::HitCheck(float* movePos)
{
    int result;
    int msk = 0;
    float dd;
    float spd;
    sceVu0FVECTOR ap;
    sceVu0FVECTOR bp;
    sceVu0FVECTOR hp1;
    sceVu0FVECTOR hp2;
    result = 0;

    sceVu0CopyVector(hp1, movePos);
    hp1[0] += pos[0];
    hp1[1] += pos[1];
    hp1[2] += pos[2];
    hp1[3] = 1.0f;
    hp1[2] = ccLandHitCheck(hp1, 0x20000001);

    sceVu0CopyVector(bodyHit.pos, hp1);
    bodyHit.radius = base->width + nowSpeed * PC_DtScale();
    if (!(base->type & 1) && game->area == 1 && !worldman->CheckEventArea()) {
        if (PlaneLength(posP) > 7000.0f) {
            return result;
        }
    }

    if (actNum == 14 || condition.dead == 4) {
        bodyHit.HitDisable();
    }

    if (CheckControlMode()) {
        msk = bodyHit.GetMask();
        bodyHit.mask = -8;
    }

    if (bodyHit.CollisionDetection()) {
        if (hitResultCharType & 2) {
            result |= 1;
        }

        sceVu0AddVector(hp1, movePos, bodyHit.offset);
        hp1[0] += pos[0];
        hp1[1] += pos[1];
        hp1[2] += pos[2];
        hp1[3] = 1.0f;
        hp1[2] = ccLandHitCheck(hp1, 0x20000001);

        sceVu0CopyVector(bodyHit.pos, hp1);

        if (bodyHit.CollisionDetection()) {
            if (hitResultCharType & 2) {
                result |= 1;
            }

            sceVu0AddVector(hp2, hp1, bodyHit.offset);
            hp2[2] = ccLandHitCheck(hp2, 0x20000001);
            hp2[3] = 1.0f;

            sceVu0AddVector(hp1, hp1, hp2);
            sceVu0ScaleVector(hp1, hp1, 0.5f);
            hp1[3] = 1.0f;
            hp1[2] = ccLandHitCheck(hp1, 0x20000001);
        }

        sceVu0CopyVector(ap, pos);
        sceVu0CopyVector(bp, hp1);
        ap[2] += bodyHit.height;
        bp[2] += bodyHit.height;
        dd = ccHitCheckLM2(ap, bp, 0x40000001);

        if (dd != -1.0f) {
            ZERO_VECTOR(movePos);
        }
        else {
            sceVu0SubVector(movePos, hp1, pos);

            sceVu0SubVector(ap, hp1, pos);
            ap[2] = 0.0f;
            ap[3] = sqrtf(sceVu0InnerProduct(ap, ap));
        }

        sceVu0CopyVector(ap, pos);
        sceVu0AddVector(bp, pos, movePos);
        ap[2] += bodyHit.height;
        bp[2] += bodyHit.height;
        bp[3] = 1.0f;
        dd = ccHitCheckLM2(ap, bp, 0x40000001);

        if (dd != -1.0f) {
            ZERO_VECTOR(movePos);
        }

        if (runFlag) {
            spd = 8.0f;
        }
        else {
            spd = 1.0f;
        }
        spd *= PC_DtScale();

        if (movePos[0] < spd && movePos[0] > -spd && movePos[1] < spd && movePos[1] > -spd) {
            result |= 2;
        }
    }
    else {
        sceVu0CopyVector(ap, pos);
        sceVu0CopyVector(bp, hp1);
        ap[2] += bodyHit.height;
        bp[2] += bodyHit.height;
        dd = ccHitCheckLM2(ap, bp, 0x40000001);

        if (dd != -1.0f) {
            ZERO_VECTOR(movePos);
        }
    }

    if (CheckControlMode()) {
        bodyHit.mask = msk;
    }

    return result;
}

int ccSpcChar::CheckSpRegeneSpeed()
{
    if (moveFlag || skillID) {
        return 0;
    }

    return 1;
}

int ccSpcChar::CheckChangeEquip()
{
    if (condition.hold) {
        return 1;
    }

    if (condition.sleep) {
        return 2;
    }

    if (condition.paralysis) {
        return 3;
    }

    if (condition.charm) {
        return 4;
    }

    if (condition.confusion) {
        return 5;
    }

    if (skillID > 1) {
        return 7;
    }

    if (actNum == 12 || actNum == 13) {
        return 8;
    }
    if (actNum == 14) {
        return 9;
    }

    return 0;
}

void ccSpcChar::ChangeEquipReport(int stat)
{
    if (base->id) {
        switch (stat) {
        case 0:
            ai->ChatMessageEquipOK();
            break;

        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
        case 8:
        case 9:
        case 10:
            ai->ChatMessageEquipNOT(0);
            break;

        case 7:
            ai->ChatMessageEquipNOT(1);
            break;
        }
    }
}

int ccSpcChar::CheckSysMsgID()
{
    int result = -1;

    if (ai) {
        result = ai->sysMsg.id;
    }

    return result;
}

int ccSpcChar::CheckControlMode()
{
    int result = 0;

    if (ai) {
        result = ai->manualSW;
    }

    return result;
}

ccSPC::~ccSPC()
{
    int i;

    for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
        ccPartyManager.memberChar[i] = 0;
    }
}

// An unused registry slot
static void ResetSlot(ccSPCRegistry* rp)
{
    rp->id = -1;
    rp->partyFlag = 0;
    rp->bootParam = 0;
    rp->reserveWeapon = -1;
    rp->oldWeapon = -1;
    rp->equip.head = rp->equip.body = rp->equip.arm = rp->equip.leg = rp->equip.weapon = -1;

    rp->charPtr = 0;
    rp->body = 0;
    rp->weapon = 0;
    rp->weaponNew = 0;
}

void ccSPC::Initialise()
{
    int i;
    ccSPCRegistry* rp;

    registry.Reserve(imoq::kSpcRegistryMax);
    for (i = 0; i < std::ssize(registry); i++) {
        ResetSlot(&registry[i]);
    }

    // Slot 0 is the player
    registryNum = 1;
    spcConditionEffectFlag = 1;
    rp = &registry[0];
    rp->id = (unsigned short)ccGetCharParam(0)->base.id;
    rp->partyFlag = 1;
}

int ccSPC::CheckSpc(int spcID)
{
    int i;

    for (i = 0; i < std::ssize(registry); i++) {
        if ((unsigned short)spcID == registry[i].id) {
            return i;
        }
    }

    return -1;
}

inline int FreeSlot(ccSPC* spc)
{
    int i;

    for (i = 0; i < std::ssize(spc->registry); i++) {
        if (spc->registry[i].id == -1) {
            return i;
        }
    }

    return -1;
}

int ccSPC::EntrySpc(int spcID)
{
    int n;
    ccSPCRegistry* rp;

    n = CheckSpc(spcID);
    if (n != -1) {
        return n;
    }

    n = FreeSlot(this);
    if (n == -1) {
        // Every slot is taken: add a block of free ones
        n = std::ssize(registry);
        registry.Grow();
        for (int i = n; i < std::ssize(registry); i++) {
            ResetSlot(&registry[i]);
        }
    }
    registryNum++;
    rp = &registry[n];

    rp->id = (unsigned short)spcID;
    return n;
}

// inviteSpc's entry and equipment load, formerly inline there.
int ccSPC::LoadSpc(int spcID)
{
    int listNum;
    ccSPCRegistry* rp;

    if ((listNum = EntrySpc(spcID)) != -1) {
        rp = &registry[listNum];
        rp->body = LoadBodyCcs(spcID);
        ChangeHelmet(listNum, ccGetCharParam(rp->id)->equipment.head);
        ChangeArmor(listNum, ccGetCharParam(rp->id)->equipment.body);
        ChangeGlove(listNum, ccGetCharParam(rp->id)->equipment.arm);
        ChangeBoots(listNum, ccGetCharParam(rp->id)->equipment.leg);
        ChangeWeapon(listNum, ccGetCharParam(rp->id)->equipment.weapon);
    }

    return listNum;
}

void ccSPC::DelSpc(int listNum)
{
    ccSPCRegistry* rp = &registry[listNum];

    DelWeaponCcs(listNum, rp->equip.weapon);
    rp->equip.weapon = -1;
    rp->weapon = 0;

    DelBodyCcs(rp->id);
    rp->body = 0;

    rp->id = -1;
    rp->partyFlag = 0;

    rp->bootParam = 0;

    rp->reserveWeapon = -1;
    rp->oldWeapon = -1;

    rp->equip.head = rp->equip.body = rp->equip.arm = rp->equip.leg = rp->equip.weapon = -1;

    rp->charPtr = 0;
    rp->body = 0;
    rp->weapon = 0;
    rp->weaponNew = 0;

    registryNum--;
}

ccStream* ccSPC::LoadBodyCcs(int spcID)
{
    if (spcID < 0) {
        return 0;
    }

    ccFileList list; // (its own: another member's may load meanwhile)
    list.category = 9;
    for (int k = 0; const char* extra = PC_BodyExtraFile(spcID, k); k++) { // (its class's moves: issue #16; a mod body's base)
        list.name = const_cast<char*>(extra);
        ccLoadFLAddOne(&list);
    }
    list.name = PC_BodyName((unsigned short)spcID, const_cast<char*>(ccGetCharParam((unsigned short)spcID)->base.ccsname));
    ccLoadFLAddOne(&list);
    return ccStream::GetCCSAdrs(list.name);
}

void ccSPC::DelBodyCcs(int spcID)
{
    if (spcID >= 0) {
        spcTempFileList.category = 9;
        for (int k = 0; const char* extra = PC_BodyExtraFile(spcID, k); k++) {
            spcTempFileList.name = const_cast<char*>(extra);
            ccFileListDeleteOne(&spcTempFileList);
        }
        spcTempFileList.name = PC_BodyName((unsigned short)spcID, const_cast<char*>(ccGetCharParam((unsigned short)spcID)->base.ccsname));
        ccFileListDeleteOne(&spcTempFileList);
    }
}

void ccSPC::DelWeaponCcs(int listNum, int weaponID)
{
    if (weaponID >= 0) {
        ccSPCRegistry* rp = &registry[listNum];
        ccEquipmentParam* ep;

        spcTempFileList.category = 7;

        ep = ccGetJobWeaponParam(ccGetCharParam(rp->id)->job, weaponID);
        spcTempFileList.name = ep->ccsname;
        ccFileListDeleteOne(&spcTempFileList);
    }
}

void ccSPC::ChangeEquip(int category, int listNum, int newEquipID)
{
    switch (category) {
    case 6:
        ChangeHelmet(listNum, newEquipID);

        break;

    case 7:
        ChangeArmor(listNum, newEquipID);

        break;

    case 8:
        ChangeGlove(listNum, newEquipID);

        break;

    case 9:
        ChangeBoots(listNum, newEquipID);

        break;

    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        ChangeWeapon(listNum, newEquipID);
        break;
    }
}

void ccSPC::ChangeHelmet(int listNum, int newHelmetID)
{
    int oldHelmet;
    ccSPCRegistry* rp = &registry[listNum];
    oldHelmet = rp->equip.head;

    if (oldHelmet != newHelmetID) {
        rp->equip.head = newHelmetID;
    }
}

void ccSPC::ChangeArmor(int listNum, int newArmorID)
{
    int oldArmor;
    ccSPCRegistry* rp = &registry[listNum];
    oldArmor = rp->equip.body;

    if (oldArmor != newArmorID) {
        rp->equip.body = newArmorID;
    }
}

void ccSPC::ChangeGlove(int listNum, int newGloveID)
{
    int oldGlove;
    ccSPCRegistry* rp = &registry[listNum];
    oldGlove = rp->equip.arm;

    if (oldGlove != newGloveID) {
        rp->equip.arm = newGloveID;
    }
}

void ccSPC::ChangeBoots(int listNum, int newBootsID)
{
    int oldBoots;
    ccSPCRegistry* rp = &registry[listNum];
    oldBoots = rp->equip.leg;

    if (oldBoots != newBootsID) {
        rp->equip.leg = newBootsID;
    }
}

inline ccStream* LoadWeaponCcs(ccSPCRegistry* rp, int weaponID)
{
    ccEquipmentParam* ep;

    if (weaponID < 0) {
        return 0;
    }

    spcTempFileList.category = 7;
    ep = ccGetJobWeaponParam(ccGetCharParam(rp->id)->job, weaponID);
    spcTempFileList.name = ep->ccsname;
    ccLoadFLAddOne(&spcTempFileList);
    return ccStream::GetCCSAdrs(ep->ccsname);
}

void ccSPC::ChangeWeapon(int listNum, int newWeaponID)
{
    int oldWeapon;
    int reserveWeapon;
    ccSPCRegistry* rp;

    rp = &registry[listNum];
    oldWeapon = rp->equip.weapon;
    reserveWeapon = rp->reserveWeapon;

    if (reserveWeapon == -1) {
        if (oldWeapon == newWeaponID) {
            return;
        }
    }

    else if (oldWeapon == newWeaponID) {
        DelWeaponCcs(listNum, reserveWeapon);
        rp->equip.weapon = rp->oldWeapon;
        rp->reserveWeapon = -1;
        rp->oldWeapon = -1;
        rp->weaponNew = 0;
        rp->charPtr->weaponChangeSW = 0;
        return;
    }
    else {
        if (reserveWeapon == newWeaponID) {
            return;
        }

        DelWeaponCcs(listNum, reserveWeapon);
    }

    rp->reserveWeapon = newWeaponID;
    if (rp->oldWeapon == -1) {
        rp->oldWeapon = rp->equip.weapon;
    }
    rp->equip.weapon = newWeaponID;

    if (rp->charPtr != 0) {
        rp->weaponNew = LoadWeaponCcs(rp, newWeaponID);
        rp->charPtr->weaponChangeSW = 1;
    }
    else {
        rp->weapon = LoadWeaponCcs(rp, newWeaponID);
    }
}

void ccSPC::ChangeWeaponOldNewCcs(int listNum)
{
    ccSPCRegistry* rp = &registry[listNum];
    DelWeaponCcs(listNum, rp->oldWeapon);
    rp->reserveWeapon = -1;
    rp->oldWeapon = -1;
    rp->weapon = rp->weaponNew;
    rp->weaponNew = 0;
}

void ccSPC::ClearReserveWeapon(int listNum)
{
    ccSPCRegistry* rp = &registry[listNum];
    rp->reserveWeapon = -1;
    rp->oldWeapon = -1;
    rp->weaponNew = 0;
}

inline void SetPartyMemberChar(int index, ccChar* character)
{
    ccPartyManager.memberChar[index] = character;
}

void ccSPC::SetParty()
{
    int i;
    int j;
    int n;

    for (i = 0; i < std::ssize(ccPartyManager.memberID); i++) {
        n = ccPartyManager.memberID[i];
        if (n == -1) {
            continue;
        }

        for (j = 0; j < std::ssize(registry); j++) {
            if (ccPartyManager.memberID[i] == registry[j].id) {
                goto found;
            }
        }

        ccHalt();

    found:
        SetPartyMemberChar(i, registry[j].charPtr);
    }
}
void ccGetStartPositions(int f1, int f2, int f3)
{
    STPOS* sp = StartPos;
    int i;
    int n;
    int spcID;
    sp[0].type = 0.0f;
    sp[1].type = f1;
    sp[2].type = f2;
    sp[3].type = f3;

    worldman->SetCharPosition(reinterpret_cast<float*>(&sp[0]), reinterpret_cast<float*>(&sp[1]), reinterpret_cast<float*>(&sp[2]), reinterpret_cast<float*>(&sp[3]));

    sp[0].pos[0] = sp[0].xp;
    sp[0].pos[1] = sp[0].yp;
    sp[0].pos[2] = sp[0].zp;
    sp[0].pos[3] = 1.0f;
    ZeroVector(sp[0].dirc);
    sp[0].dirc[2] = sp[0].rot_z;

    for (i = 1; i < std::ssize(ccSpcManager.registry); i++) {
        spcID = ccSpcManager.registry[i].id;
        if (spcID == -1) {
            continue;
        }
        n = ccPartyManager.CheckMemberID(spcID);
        if (n == -1) {
            ZERO_VECTOR(sp[i].pos);
            ZeroVector(sp[i].dirc);
            continue;
        }
        sp[i].pos[0] = sp[n].xp;
        sp[i].pos[1] = sp[n].yp;
        sp[i].pos[2] = sp[n].zp;
        sp[i].pos[3] = 1.0f;
        ZeroVector(sp[i].dirc);
        sp[i].dirc[2] = sp[n].rot_z;
    }
}

inline void LoadRegistry(ccSPC* manager, int listNum)
{
    ccSPCRegistry* rp;

    rp = &manager->registry[listNum];
    rp->body = ccStream::GetCCSAdrs(PC_BodyName(rp->id, const_cast<char*>(ccGetCharParam(rp->id)->base.ccsname)));
    rp->equip = ccGetCharParam(rp->id)->equipment;
    rp->weapon = ccStream::GetCCSAdrs(ccGetJobWeaponParam(ccGetCharParam(rp->id)->job, rp->equip.weapon)->ccsname);
}

inline int RegistryIDOf(ccSPC* manager, int listNum)
{
    return manager->registry[listNum].id;
}

inline void AttachAI(ccSpcChar* sp, ccAI* ap)
{
    sp->ai = ap;
    sp->ai->bodyPtr = sp;
    sp->ai->SetLevelOld(sp->base->level);
    sp->ai->ChangeMode(1, 1);
    if (ccSpcManager.registry[sp->SpcListNum].bootParam & 4) {
        sp->ai->ManualMode();
    }
}

void ccSPC::Reboot()
{
    int i;
    int spcID;
    ccSpcChar* sp;
    ccAI* ap;

    for (i = 0; i < std::ssize(registry); i++) {
        spcID = RegistryIDOf(this, i);
        if (spcID != -1) {
            registry[i].charPtr = 0;
            registry[i].body = 0;
            registry[i].weapon = 0;

            LoadRegistry(this, i);

            sp = ccSpcStart(PC_CAST_OF(spcID & 0xFFFF), i, 0);

            registry[i].charPtr = sp;

            ap = new ccAI(PC_CAST_OF(spcID & 0xFFFF));

            AttachAI(sp, ap);
        }
    }

    SetParty();
}

void ccSPC::DeleteNoPartyMember()
{
}

inline int AIMsgIdOf(ccSpcChar* c)
{
    int id;

    id = -1;
    if (c->ai != 0) {
        id = c->ai->sysMsg.id;
    }

    return id;
}

inline void ResetLattice(ccLattice* l)
{
    l->iNum = 0;
    l->iFlag = 0;
}

inline void ResetArmsEffect(ccSpcChar* sp)
{
    if (sp->weaponPos[0] != 0 || sp->weaponPos[1] != 0 || sp->weaponPos[2] != 0 || sp->weaponPos[3] != 0) {
        switch (((ccSpcParam*)sp->personality)->job) {
        case 0:
            ResetLattice(sp->weaponEffR);
            ResetLattice(sp->weaponEffL);
            break;
        case 1:
        case 2:
        case 4:
        case 5:
            ResetLattice(sp->weaponEffR);
            break;
        case 3:
            ResetLattice(sp->weaponEffL);
            break;
        }
    }
}

void ccSPC::Sleep(int playerOnly)
{
    int i;
    int num;
    int spcID;
    ccSpcChar* pc;

    if (playerOnly == 0) {
        num = 5;
    }
    else {
        num = 1;
    }

    for (i = 0; i < num; i++) {
        spcID = GetSpcID(i);
        if (spcID != -1) {
            pc = registry[i].charPtr;
            if (pc->partyFlag == 1) {
                pc->moveFlag = 0;
                pc->stopFlag = 1;
                pc->runFlag = 0;
                ccDeleteCmnd(pc);
                ccSleepThread(pc->tptr);
            }
        }
    }
}

void ccSPC::Wakeup(int playerOnly)
{
    int i;
    int num;
    int spcID;
    ccSpcChar* sp;

    if (playerOnly == 0) {
        num = 5;
    }
    else {
        num = 1;
    }

    for (i = 0; i < num; i++) {
        spcID = GetSpcID(i);
        if (spcID == -1) {
            continue;
        }

        sp = registry[i].charPtr;
        if (sp->partyFlag == 1) {
            sp->skillID = 0;
            sp->skillStatus = 0;

            if (game->area == 0) {
                sp->actNum = 2;
            }
            else {
                sp->actNum = 0;
            }
            sp->actNumOld = -1;
            sp->armsEffectSW = 0;
            sp->restraintSW = 0;
            sp->trajectorySW = 0;
            sp->pauseSW = 0;

            sp->moveFlag = 0;
            sp->stopFlag = 1;
            sp->runFlag = 0;

            sp->ConditionAdjustment();

            ResetArmsEffect(sp);

            ccEntryCmnd(sp);

            ccWakeThread(sp->tptr);
        }
    }

    if (!playerOnly) {
        ccAISysMsgSend(0x1000E, -1, AIMsgIdOf(registry[0].charPtr), 0xFFFF, 0, 15);
    }
}

inline int InBattle()
{
    return game->inBattle;
}

void ccThSpc(void* data)
{
    ccTscb* tsm = (ccTscb*)data;
    tsm->name = "SPC";
    SetDeleteFunc(tsm, ccThSpcDelete, 0);

    tsm->mask |= CC_TH_FIXED;
    spcMotherFlag = 0;

    ccSpcConditionEffectON();

    ccSpcSetOperation();

    ccStartThread(ccThAISystem, 0x30, 0x800);

    SetPathFindingMap();

    spcCheckInBattleOld = InBattle();
    for (;;) {
        ccSpcCheckLevelUp();

        ccSpcSetOperation();

        ccSpcShoutOperationName();

        switch (game->inBattle) {
        case 0:
            if (spcCheckInBattleOld == 2) {
                spcBattleCondition = 5;
            }
            else if (spcCheckInBattleOld == 0) {
                spcBattleCondition = 0;
            }
            else {
                spcBattleCondition = 0;
            }
            break;

        case 1:
            if (spcCheckInBattleOld == 0) {
                spcBattleCondition = 1;
            }
            else if (spcCheckInBattleOld == 1) {
                spcBattleCondition = 2;
            }
            else {
                spcBattleCondition = 2;
            }
            break;

        case 2:
            if (spcCheckInBattleOld == 1) {
                spcBattleCondition = 3;
            }
            else if (spcCheckInBattleOld == 2) {
                spcBattleCondition = 4;
            }
            else {
                spcBattleCondition = 4;
            }
            break;
        }

        spcCheckInBattleOld = InBattle();

        tsm->Breath(1);
    }
}

void ccThSpcDelete(void* data)
{
    int i;

    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
        ccSpcManager.registry[i].bootParam = 0;
    }
}

void rebootSpcManager()
{
    spcMotherFlag = 1;
    ccSpcManager.Reboot();
    spcMotherFlag = 0;
}

void ccSpcSleep(int playerOnly)
{
    ccSpcManager.Sleep(playerOnly);
}

void ccSpcWakeup(int playerOnly)
{
    ccSpcManager.Wakeup(playerOnly);
}

void ccSpcConditionEffectON()
{
    spcConditionEffectFlag = 1;
}

void ccSpcConditionEffectOFF()
{
    spcConditionEffectFlag = 0;
}

unsigned char ccSpcConditionEffectSW()
{
    return spcConditionEffectFlag;
}

ccChar* ccSpcGetCharPtr(int n)
{
    return ccSpcManager.registry[n].charPtr;
}

unsigned short inviteOffsetTbl[5] = { 0x0000, 0x2000, 0xE000, 0x4000, 0xA000 };

ccChar* inviteSpc(int spcID)
{
    int listNum;
    int angle;
    ccSpcChar* sw;
    ccAI* ap;

    listNum = ccSpcManager.CheckSpc(spcID);

    if (listNum == -1) {
        listNum = ccSpcManager.LoadSpc(spcID);

        if (listNum == -1) {
            return 0;
        }

        ccChar* kite = ccPartyManager.GetMemberChar(0);
        if (game->area != 0 && kite) { // (a player joining in a field: no Chaos Gate there, town's is gone)
            sceVu0CopyVector(StartPos[listNum].pos, kite->pos);
            sceVu0CopyVector(StartPos[listNum].dirc, kite->dirc);
        }
        else {
            ccGetChgatePosDirc(StartPos[listNum].pos, StartPos[listNum].dirc);
        }
        angle = DEG2RAD(RAD2DEG(StartPos[listNum].dirc[2]) + inviteOffsetTbl[listNum]);
        StartPos[listNum].pos[0] += 150.0f * sinf(angle);
        StartPos[listNum].pos[1] -= 150.0f * cosf(angle);
        StartPos[listNum].pos[3] = 1.0f;
        StartPos[listNum].dirc[2] = DEG2RAD(RAD2DEG(StartPos[listNum].dirc[2]) + 0x8000);

        ccSpcManager.registry[listNum].partyFlag = 1;

        sw = ccSpcStart(PC_CAST_OF(spcID & 0xFFFF), listNum, 0);

        ccSpcManager.registry[listNum].charPtr = sw;

        if ((spcID & 0xFFFF) != 0) {
            ap = new ccAI(PC_CAST_OF(spcID & 0xFFFF));

            AttachAI(sw, ap);
            ap->Invite();
        }
    }
    else {
        ccSpcManager.registry[listNum].partyFlag = 1;

        sw = static_cast<ccSpcChar*>(ccSpcGetCharPtr(listNum));
        if (sw != 0) {
            if (sw->partyFlag == -2) {
                sw->recallFlag = 1;
            }
            else if (sw->partyFlag == -1) {
                sw->recallFlag = 0;
                sw->partyFlag = 1;
            }
            else if (sw->partyFlag == 0) {
                sw->partyFlag = 1;
            }
        }
    }

    return sw;
}

void disbandSpc(int spcID)
{
    int listNum = ccSpcManager.CheckSpc(spcID);
    if (listNum < 0) {
        return;
    }
    ccSpcManager.registry[listNum].partyFlag = 0;

    if (auto* sw = ccSpcManager.GetCharPtr(listNum)) {
        if (sw->recallFlag) {
            sw->partyFlag = -2;
            sw->recallFlag = 0;
        }
        else {
            sw->partyFlag = -1;
        }
    }
}

void expulsionSpc(int listNum)
{
    int partyCheck = ccPartyManager.CheckMemberID(ccSpcManager.GetSpcID(listNum));
    if (partyCheck != -1) {
        ccPartyManager.DelMember(partyCheck);
    }
}

void ccAddRequestFileListSpc()
{
    int i;
    int spcID;
    int evn;
    char tempName[20];

    // (every slot: a party's players and an event's characters can be more than the PS2's 5, G218.2)
    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
        spcID = ccSpcManager.GetSpcID(i);
        if (spcID != -1) {
            spcTempFileList.category = 9;

            if (spcID == 0) {
                PC_KiteClass(); // before his weapon's files are named (ccAddRequestFileListEquip)
            }
            for (int k = 0; const char* extra = PC_BodyExtraFile(spcID, k); k++) { // (its class's moves: issue #16; a mod body's base)
                spcTempFileList.name = const_cast<char*>(extra);
                ccAddFileListOne(&spcTempFileList);
            }
            spcTempFileList.name = PC_BodyName((unsigned short)spcID, const_cast<char*>(ccGetCharParam((unsigned short)spcID)->base.ccsname));
            ccAddFileListOne(&spcTempFileList);

            ccAddRequestFileListEquip(spcID);
        }
    }

    if ((game->GetArea() == 1 || (worldman->GetFieldType() == 4 && game->dungeon == 0)) && game->areaPrev == 0) {
        if (ccCheckGtHack()) {
            evn = game->field;
            switch (evn) {
            case 0x13:
                gateHackingOutID = 0;
                break;
            case 0x16:

                gateHackingOutID = 1;
                break;
            case 0x17:

                gateHackingOutID = 2;
                break;
            case 0x19:

                gateHackingOutID = 3;
                break;
            case 0x1B:

                gateHackingOutID = 4;
                break;
            case 0x10:

                gateHackingOutID = 5;
                break;
            case 0x2C:

                gateHackingOutID = 6;
                break;
            case 0x2D:

                gateHackingOutID = 7;
                break;
            case 0x2E:

                gateHackingOutID = 8;
                break;
            case 0x30:

                gateHackingOutID = 9;
                break;
            case 0x32:

                gateHackingOutID = 10;
                break;
            case 0x34:

                gateHackingOutID = 11;
                break;
            case 0x42:

                gateHackingOutID = 12;
                break;
            case 0x47:

                gateHackingOutID = 13;
                break;
            case 0x49:

                gateHackingOutID = 14;
                break;
            case 0x4A:

                gateHackingOutID = 15;
                break;
            case 0x4C:

                gateHackingOutID = 16;
                break;
            case 0x4D:

                gateHackingOutID = 17;
                break;
            case 0x5B:

                gateHackingOutID = 18;
                break;
            case 0x64:
                gateHackingOutID = 19;
                break;
            case 0x65:
                gateHackingOutID = 20;
                break;
            case 0x66:
                gateHackingOutID = 21;
                break;
            case 0x67:
                gateHackingOutID = 22;
                break;
            case 0x68:
                gateHackingOutID = 23;
                break;
            case 0x69:
                gateHackingOutID = 24;
                break;
            case 0x6A:
                gateHackingOutID = 25;
                break;
            case 0x6C:
                gateHackingOutID = 26;
                break;
            default:

                gateHackingOutID = -1;
                break;
            }

            if (gateHackingOutID != -1) {
                imoq::CopyText(tempName, "x");
                imoq::AppendText(tempName, GateHackOutCcsName[gateHackingOutID]);
                imoq::AppendText(tempName, ".ccs");
                GateHackOutFileList.name = tempName;
                ccAddFileListOne(&GateHackOutFileList);
            }
        }
    }
}

const char* ccGateHackOutCcsName()
{
    return GateHackOutCcsName[gateHackingOutID];
}

void ccAddRequestFileListEquip(int spcID)
{
    ccEquipment* param = &ccGetCharParam(spcID)->equipment;

    int id = param->weapon;
    ccEquipmentParam* ep = ccGetJobWeaponParam(ccGetCharParam(spcID)->job, id);

    spcTempFileList.category = 7;
    if ((spcTempFileList.name = ep->ccsname) != 0) {
        ccAddFileListOne(&spcTempFileList);
    }
}

void ccMakeModelName(char* name, char* file, int cmd)
{
    ccMakeName("MDL_", name, file, cmd);
}

void ccMakeName(const char* header, char* name, char* file, int cmd)
{
    strcpy(name, header);
    strcat(name, file);
    switch (cmd) {
    case 1:
        strcat(name, "r");
        break;
    case 2:
        strcat(name, "l");
        break;
    }
}

int ccSpcRegistryNum()
{
    return ccSpcManager.registryNum;
}

void ccSpcCheckLevelUp()
{
    int n;
    ccSpcParam* p;
    ccLevelUpTbl* tbl;
    ccCharParamElement* elm;
    if (game->area == 0) {
        return;
    }
    for (n = 1; n < 21; n++) {
        if (saveData->IsPartyMember(n)) {
            if (CheckPartyMemberExp(saveData, n)) {
                if (checkPartyMenberNum(n) == -1) {
                    p = saveData->GetSpcParam(n);
                    tbl = &LevelUpParamTbl[p->base.id];
                    elm = &p->elm;

                    while (p->base.exp >= imoq::kExpPerLevel) {
                        p->base.exp -= imoq::kExpPerLevel;
                        p->base.level++;

                        ccAddBattleAbility(&elm->battleAbility, &tbl->battleAbility, imoq::kMaxStat, 0);
                        ccAddAttribute(&elm->attribute, &tbl->attribute, imoq::kMaxStat, 0);
                        ccAddTolerance(&elm->tolerance, &tbl->tolerance, imoq::kMaxStat, 0);

                        p->maxHP += tbl->maxHP;
                        p->maxSP += tbl->maxSP;

                        if (p->base.level >= imoq::kMaxLevel) {
                            p->base.level = imoq::kMaxLevel;
                            p->base.exp = 0;
                            break;
                        }
                    }
                }
            }
        }
    }
}

void ccSpcShoutOperationName()
{
    char chatText[40];

    if (game->area && getPartyMenberNum() > 1) {
        switch (game->inBattle) {
        case 0:
        case 2:
            spcOpnCnt = 60;
            break;

        case 1:
            if (!eventMng->puppetShow) {
                if (spcOpnCnt == 20) {
                    imoq::CopyText(chatText, ccKanjiStrSeparate(chatActionStr, 5));
                    imoq::AppendText(chatText, ccKanjiStrSeparate(chatMenuStr, saveData->GetTactics() + 1));
                    imoq::AppendText(chatText, ccKanjiStrSeparate(chatActionStr, 6));

                    ccChat->OpenChat(getPartyMenberChar(0), chatText);
                }

                if (spcOpnCnt > 0) {
                    spcOpnCnt--;
                }
            }
            break;
        }
    }
    else {
        spcOpnCnt = 60;
    }
}

void ccSpcSetOperation()
{
    switch (saveData->tactics) {
    case 10:
        partyStrategy = 3;
        break;
    case 9:

        partyStrategy = 2;
        break;
    case 8:

        partyStrategy = 1;
        break;
    case 7:
    default:

        partyStrategy = 0;
        break;
    }
}

static inline int MsgIDOf(ccSpcChar* pc)
{
    int id = -1;

    if (pc->ai) {
        id = pc->ai->sysMsg.id;
    }

    return id;
}

static inline int PlayerMsgID()
{
    int id;
    ccSpcChar* pc = (ccSpcChar*)plw.pw;

    id = -1;
    if (pc->ai) {
        id = pc->ai->sysMsg.id;
    }

    return id;
}

void ccSpcMessageOpenTrapBox()
{
    ccAISysMsgSend(0x1000F, -1, PlayerMsgID(), 0xFFFF, 0, 30);
}

void ccSpcMessageOpenTreasureBox()
{
    ccAISysMsgSend(0x10010, -1, PlayerMsgID(), 0xFFFF, 0, 30);
}

void ccSpcMessagePresentOtherFellow(ccChar* target)
{
    ccSpcChar* tp;
    int i;
    int n;
    int m;

    if (getPartyMenberNum() < 3) {
        return;
    }
    n = checkPartyMenberNum(target->base->id);
    if (n == -1) {
        return;
    }
    for (i = 0; i < 3; i++) {
        if (i != 0 && i != n) {
            tp = (ccSpcChar*)getPartyMenberChar(i);
            m = MsgIDOf(tp);

            ccAISysMsgSendP(0x10011, -1, m, m, 0, 30, -1, target);
        }
    }
}

#include "pc_text.h"
#include "source/spc_registry.inc"
