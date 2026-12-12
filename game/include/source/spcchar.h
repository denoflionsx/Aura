#ifndef SPCCHAR_H
#define SPCCHAR_H

#include "source/constants.h"
#include "imoq/pool.h"
#include "libvu0.h"
#include "source/common.h"
#include "source/lattice.h"
#include "source/personal.h"

class ccAnmNote;
class ccDummyPosRotChunk;
class ccModel;
class ccObj;
class ccStream;
class ccTscb;

class ccSpcChar : public ccChar {
public:
    /* 0xE0 bit 0 */ unsigned char pauseSW : 1;
    /* 0xE0 bit 1 */ unsigned char dispSW : 1;
    /* 0xE0 bit 2 */ unsigned char restraintSW : 1;
    /* 0xE0 bit 3 */ unsigned char moveFlag : 1;
    /* 0xE0 bit 4 */ unsigned char stopFlag : 1;
    /* 0xE0 bit 5 */ unsigned char runFlag : 1;
    /* 0xE0 bit 6 */ unsigned char ghostFlag : 1;
    /* 0xE0 bit 7 */ unsigned char noDeathFlag : 1;
    /* 0xE0 bit 8 */ int weaponChangeSW : 2;
    /* 0xE1 bit 2 */ unsigned char exitFlag : 1;
    /* 0xE1 bit 3 */ unsigned char trajectorySW : 1;
    /* 0xE1 bit 4 */ unsigned char recallFlag : 1;
    /* 0xE1 bit 5 */ unsigned char lostHeadFlag : 1;
    /* 0xE0 bit 14 */ int partyFlag : 3;
    /* 0xE4 */ int armsEffectSW;
    /* 0xE8 */ int SpcListNum;
    /* 0xEC */ signed short status;
    /* 0xEE */ signed short actNum;
    /* 0xF0 */ signed short actNumOld;
    /* 0xF2 */ signed short atkAnmCnt;
    /* 0xF4 */ signed short anmFlag;
    /* 0xF6 */ signed short deathCnt;
    /* 0xF8 */ signed short actCnt;
    /* 0xFA */ signed short reactCnt;
    /* 0xFC */ signed short stopCnt;
    /* 0xFE */ signed short attack;
    /* 0x100 */ signed short transferLag;
    /* 0x104 */ float speed;
    /* 0x108 */ float speedRate;
    /* 0x10C */ float nowSpeed;
    /* 0x110 */ float cloak;
    /* 0x114 */ int cnt;
    /* 0x118 */ int id;
    /* 0x11C */ int cycle;
    /* 0x120 */ int consecutiveCnt;
    /* 0x124 */ int walkRunCnt;
    /* 0x128 */ ccAI* ai;
    /* 0x12C */ ccObj* objHandL;
    /* 0x130 */ ccObj* objHandR;
    /* 0x134 */ ccStream* ccsWeapon;
    /* 0x138 */ ccModel* modelWeaponL;
    /* 0x13C */ ccModel* modelWeaponR;
    /* 0x140 */ ccDummyPosRotChunk* weaponPos[4];
    /* 0x150 */ ccLattice* weaponEffL;
    /* 0x154 */ ccLattice* weaponEffR;
    /* 0x160 */ sceVu0FVECTOR weaponEffPos[4];
    /* 0x1A0 */ ccCharHit bodyHit;
    /* 0x1F0 */ ccTscb* tptr;
    signed short anmFlagSkill; // latches 1-render-frame anmFlag for fixed-tick ccThSkill

    ccSpcChar();
    virtual ~ccSpcChar();
    // Keep stick jitter from restarting the walk and run animations.
    void Update_Stick_Gait(float power)
    {
        runFlag = power > (runFlag ? 216.0f : 230.0f);
    }

    void SetActNum(int n);
    void SetActNumOld(int n);
    void EquipWeapon();
    void DeleteWeaponCCS();
    void ArmsEffect();
    void ClearArmsEffect();
    void SetArmsEffectColor(int sid);
    void _SetArmsEffectColor(int c);
    void StartArmsEffect(int sid);
    float DistanceToTarget(ccChar* tt);
    int CheckBootStatus();
    void SetBootStatus(int cmd);
    void RequestChatCmd(int cmd, ccChar* tp, int sid);
    void TransferIn();
    void TransferOut();
    void ManualModeAI(int ev);
    void ConditionAdjustment();
    int HitCheck(float* movePos);
    int CheckSpRegeneSpeed();
    int CheckChangeEquip();
    void ChangeEquipReport(int stat);
    int CheckSysMsgID();
    int CheckControlMode();
    virtual int CheckAction(int actType);
    void Brains();
    void Move();
    void Privately();
    void Main();
    int Attack(ccChar* tp, int);
    void Influence();
    void CheckNote(ccAnmNote* note);
    int UseSkill(int sid, ccChar* tp);
    /* 0x1F4: vtable pointer */
}; /* size 0x200 */

class ccSPCRegistry {
public:
    /* 0x00 */ int id; // Unsigned 16-bit character ID; -1 when unused
    /* 0x04 */ int partyFlag;
    /* 0x08 */ int bootParam;
    /* 0x0C */ signed short reserveWeapon;
    /* 0x0E */ signed short oldWeapon;
    /* 0x10 */ ccEquipment equip;
    /* 0x1C */ ccSpcChar* charPtr;
    /* 0x20 */ ccStream* body;
    /* 0x24 */ ccStream* weapon;
    /* 0x28 */ ccStream* weaponNew;
    ccSpcChar* GetCharPtr()
    {
        return charPtr;
    }
}; /* size 0x2c */

class ccSPC {
public:
    // Loaded characters; slots never move and new blocks are added when all are taken
    imoq::BlockPool<ccSPCRegistry> registry { imoq::kSpcRegistryMax };
    /* 0xDC */ int registryNum;

    // Initialise runs at game start, after the heap is up
    ccSPC() = default;

    ~ccSPC();
    void Initialise();
    int CheckSpc(int spcID);
    int EntrySpc(int spcID);
    int LoadSpc(int spcID);
    void DelSpc(int listNum);
    ccStream* LoadBodyCcs(int spcID);
    void DelBodyCcs(int spcID);
    void DelWeaponCcs(int listNum, int weaponID);
    void ChangeEquip(int category, int listNum, int newEquipID);
    void ChangeHelmet(int listNum, int newHelmetID);
    void ChangeArmor(int listNum, int newArmorID);
    void ChangeGlove(int listNum, int newGloveID);
    void ChangeBoots(int listNum, int newBootsID);
    void ChangeWeapon(int listNum, int newWeaponID);
    void ChangeWeaponOldNewCcs(int listNum);
    void ClearReserveWeapon(int listNum);
    void SetParty();
    void Reboot();
    void DeleteNoPartyMember();
    void Wakeup(int playerOnly);
    void Sleep(int playerOnly);
    ccSpcChar* GetCharPtr(int n)
    {
        return registry[n].charPtr;
    }

    int GetSpcID(int n)
    {
        return registry[n].id;
    }
}; /* size 0xe0 */

extern ccSPC ccSpcManager;

ccSpcParam* ccGetCharParam(int i);
void expulsionSpc(int listNum);

inline void EnableLivingBodyHit(ccSpcChar* character)
{
    if (!character->condition.dead) {
        character->bodyHit.HitEnable();
    }
}

#endif
