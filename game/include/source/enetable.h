#ifndef ENETABLE_H
#define ENETABLE_H

#include "source/boss.h"
#include "source/enemy.h"
#include "source/entctrl.h"
#include "source/skillparam.h"

class ccEnemyParamData {
public:
    /* 0x00 */ ccCharBaseParam base;
    /* 0x24 */ signed short maxHP;
    /* 0x26 */ signed short maxSP;
    /* 0x28 */ ccCharParamElement elm;
    /* 0x48 */ ccBattleEffect beff;
    /* 0x52 */ signed short maxPP;
    /* 0x54 */ signed short pDefPP;
    /* 0x56 */ signed short mDefPP;
    /* 0x58 */ int item[3];
    /* 0x64 */ signed short Exdefense;
}; /* size 0x68 */
#ifndef PC_PORT
typedef char check_size_ccEnemyParamData[sizeof(ccEnemyParamData) == 0x68 ? 1 : -1];
#endif

class ccEnemyTable {
public:
    /* 0x00 */ ccEnemyParamData param;
    /* 0x68 */ ccEntry entry;
    /* 0xB0 */ ccEnemyThinkParam think;
    /* 0xD8 */ ccEnemySkillParam skill;
}; /* size 0x1c0 */
#ifndef PC_PORT
typedef char check_size_ccEnemyTable[sizeof(ccEnemyTable) == 0x1c0 ? 1 : -1];
#endif

class ccNpcParam {
public:
    /* 0x00 */ ccCharBaseParam base;
}; /* size 0x24 */

class ccGimmickTable {
public:
    /* 0x00 */ ccGimmickParam param;
    /* 0x28 */ ccEntry entry;
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccGimmickTable[sizeof(ccGimmickTable) == 0x70 ? 1 : -1];
#endif

class ccNpcTable {
public:
    /* 0x00 */ ccNpcParam param;
    /* 0x28 */ ccEntry entry;
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccNpcTable[sizeof(ccNpcTable) == 0x70 ? 1 : -1];
#endif

class ccEnemyRace {
public:
    /* 0x00 */ ccChar* (*func)(ccEntry*);
    /* 0x04 */ int raceNum;
    /* 0x08 */ int seCategory;
}; /* size 0xc */

extern ccEnemyTable enemyTbl[];
extern ccGimmickTable gimmickTbl[];
extern ccNpcTable npcTbl[];
extern ccEnemyRace ccEntryRaceTbl[22];

#endif
