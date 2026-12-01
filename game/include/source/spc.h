#ifndef SPC_H
#define SPC_H

#ifndef COMMON_H
#include "source/common.h"
#endif

ccChar* inviteSpc(int spcID);
void disbandSpc(int spcID);
void ccSpcMessageOpenTrapBox();
void ccSpcSleep(int playerOnly);
void ccSpcWakeup(int playerOnly);
ccChar* ccSpcGetCharPtr(int i);

class STPOS {
public:
    /* 0x00 */ float type;
    /* 0x04 */ float xp;
    /* 0x08 */ float yp;
    /* 0x0C */ float zp;
    /* 0x10 */ float rot_z;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ sceVu0FVECTOR dirc;
}; /* size 0x40 */

class ccLevelUpTbl {
public:
    /* 0x00 */ short maxHP;
    /* 0x02 */ short maxSP;
    /* 0x04 */ ccBattleAbility battleAbility;
    /* 0x14 */ ccAttribute attribute;
    /* 0x20 */ ccTolerance tolerance;
}; /* size 0x24 */

const char* ccGateHackOutCcsName();

extern ccLevelUpTbl LevelUpParamTbl[];
extern STPOS StartPos[];
extern int gateHackingOutID;

void ccSpcConditionEffectOFF();
void ccSpcConditionEffectON();

extern int partyStrategy;
extern short spcBattleCondition;

void ccAddRequestFileListEquip(int spcID);
void ccMakeModelName(char* name, char* file, int cmd);
void ccMakeName(const char* header, char* name, char* file, int cmd);
void ccSpcCheckLevelUp();
unsigned char ccSpcConditionEffectSW();
void ccSpcMessageOpenTreasureBox();
void ccSpcMessagePresentOtherFellow(ccChar* target);
int ccSpcRegistryNum();
void ccSpcSetOperation();
void ccSpcShoutOperationName();
void ccThSpcDelete(void* data);

void ccGetStartPositions(int f1, int f2, int f3);
void ccThSpc(void* data);
void rebootSpcManager();
void ccAddRequestFileListSpc();

#endif
