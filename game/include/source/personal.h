#ifndef PERSONAL_H
#define PERSONAL_H

#include <iterator>
#include "source/constants.h"
#include "imoq/pool.h"
#include <vector>

#include "libvu0.h"
#include "source/ccnavi.h"

class ccAI;
class ccChar;

class ccAIParam {
public:
    /* 0x00 */ int job;
    /* 0x04 */ float cautionRange;
    /* 0x08 */ float territory;
    /* 0x0C */ float armsRange;
    /* 0x10 */ float attackRange;
    /* 0x14 */ float stopRange;
    /* 0x18 */ float noTurnRange;
    /* 0x1C */ short healRate;
    /* 0x1E */ short mercy;
    /* 0x20 */ short savingSP;
    /* 0x22 */ short dymmyParam3;
}; /* size 0x24 */

class ccAISysMsg {
public:
    /* 0x00 */ int name;
    /* 0x04 */ int param;
    /* 0x08 */ void* pointer;
    /* 0x0C */ short state;
    /* 0x0E */ unsigned short sender;
    /* 0x10 */ unsigned short receiver;
    /* 0x12 */ unsigned short priority;
    /* 0x14 */ unsigned int deliveryTime;
}; /* size 0x18 */

class ccAIEntry {
public:
    /* 0x00 */ short id;
    /* 0x02 */ short msgMax;
    /* 0x04 */ short msgNum;
    /* 0x06 */ short msgTop;
    /* 0x08 */ short msgTail;
    /* 0x0C */ ccAISysMsg msgBuff[10];
}; /* size 0xFC */

class ccAI {
public:
    /* 0x00 bit 0 */ unsigned char manualSW : 1;
    /* 0x00 bit 1 */ unsigned char followSW : 1;
    /* 0x00 bit 2 */ unsigned char talkFlag : 1;
    /* 0x00 bit 3 */ unsigned char runFlag : 1;
    /* 0x00 bit 4 */ unsigned char remoteFlag : 1;
    /* 0x00 bit 5 */ unsigned char goBackFlag : 1;
    /* 0x00 bit 6 */ unsigned char inviteFlag : 1;
    /* 0x00 bit 7 */ unsigned char selfFlag : 1;
    /* 0x00 bit 8 */ int battleFlag : 2;
    /* 0x00 bit 10 */ int targetFlag : 2;
    /* 0x00 bit 12 */ int chatCmdFlag : 3;
    /* 0x01 bit 7 */ unsigned char firstTime : 1;
    /* 0x02 bit 0 */ unsigned char chatRequest : 1;
    /* 0x03 */ unsigned char skillMask;
    /* 0x04 */ short strategyCMD;
    /* 0x06 */ short strategy;
    /* 0x08 */ int mode;
    /* 0x0C */ int modeOld;
    /* 0x10 */ int count;
    /* 0x14 */ ccAIParam* param;
    /* 0x18 */ ccChar* bodyPtr;
    /* 0x1C */ ccChar* targetPtr;
    /* 0x20 */ ccChar* targetPtrCCmd;
    /* 0x24 */ ccChar* targetPtrAtkCmd;
    /* 0x28 */ char chatText[80];
    /* 0x78 */ short remoteCmd;
    /* 0x7A */ short chatCmd;
    /* 0x7C */ short chatCmdNew;
    /* 0x7E */ short chatCmdSkill;
    /* 0x80 */ int chatCmdItem;
    /* 0x84 */ short arrivalChatCnt;
    /* 0x86 */ short chatCmdTime;
    /* 0x88 */ short atkDellay;
    /* 0x8A */ short actType;
    /* 0x8C */ short actTypeOld;
    /* 0x8E */ short actTime;
    /* 0x90 */ short actStep;
    /* 0x92 */ short actCnt;
    /* 0x94 */ char atkMsgCnt;
    /* 0x95 */ char dmgMsgCnt;
    /* 0x96 */ short actDummy;
    /* 0x98 */ short actSkill;
    /* 0x9A */ short maxDamage;
    /* 0x9C */ short maxDamageCmd;
    /* 0x9E */ short lastMarker;
    /* 0xA0 */ short noMoveCnt;
    /* 0xA2 */ unsigned short gDeg;
    /* 0xA4 */ short gRotSp;
    /* 0xA6 */ short gPoint;
    /* 0xA8 */ float distPl;
    /* 0xAC */ float dircPl;
    /* 0xB0 */ float distTg;
    /* 0xB4 */ float dircTg;
    /* 0xB8 */ short attackCycle;
    /* 0xBA */ short atkTargetCnt;
    /* 0xBC */ short detourCnt;
    /* 0xBE */ short levelOld;
    /* 0xC0 */ float territory;
    /* 0xC4 */ float attackRange;
    /* 0xC8 */ float stopRange;
    /* 0xCC */ float noTurnRange;
    /* 0xD0 */ sceVu0FVECTOR posOld;
    /* 0xE0 */ sceVu0FVECTOR gPos;
    /* 0xF0 */ ccNavi navi;
    /* 0x160 */ ccAIEntry sysMsg;

    ccAI(int spcID);
    void Imprint(int spcID);
    int Brains();
    int ActInField();
    int ActInDungeon();
    int ActInTown();
    int ManualControl();
    void SetDircZ(unsigned short dd);
    void FollowPlayer();
    void LeavePlayer();
    void FollowTarget(ccChar* target);
    void FollowTargetTown(ccChar* target);
    void FollowBeacon();
    void FollowTargetDirc(ccChar* target);
    int TownNavigator(float* goal, float* start, int dest);
    int TownNavigatorPoint(float* goal, float* start, int n);
    int TownNavigatorPos(float* start, float* goal);
    float MoveP2P(float* p1, float* p2, int runFlag);
    float DistanceToTarget(ccChar* tt);
    float DirectionOfTarget(ccChar* tt);
    void SetTargetPosDirc(float* tp);
    void Greeting(ccChar* target, int n);
    void ManualMode();
    void SetRemoteCmd(int cmd);
    void SetGoalPos(float* v, int t);
    void RequestChatCmd(int cmd, ccChar* tp, int skillID);
    int ChatCommandFulfilCheck();
    void ChatCommand();
    int CureSPC(ccChar* target, int sid);
    int CureOtherSPC(int sid);
    int CureOnlyCharmConfusionOtherSPC(int danger);
    int CureOnlyParalysisSleepOtherSPC(int danger);
    int CurePoisonSPC();
    int CurePoisonCurseSPC(int danger);
    int ChatCommandDeBuffPlz();
    int ChatCommandBuffPlz();
    void ChatMessage(const char* message, const char* temp, const char* arg1, const char* arg2);
    void ChatMessageModify(const char* message, const char* name, const char* arg1, const char* arg2);
    void ChatMessageSender();
    void AffectMessages(int words, ccChar* pp, int sid);
    void AttackTarget(ccChar* target);
    ccChar* SearchTarget(int targetType, int forceFlag);
    ccChar* SearchTargetNear(int targetType, int forceFlag);
    int CountTargetInArea(int targetType, float range);
    int levelCheck();
    ccChar* SearchDebuffUnusedEnemy(int sid);
    ccChar* SearchBuffUnusedFellow(int sid);
    int CheckTarget(ccChar* tp);
    int CheckSkillList(int skillID);
    int CheckSkillList2(int stype, int ttype);
    int CheckBuffSkillListNum();
    int CheckDebuffSkillListNum();
    int CheckHealHpSkill();
    int CheckHealParty(float rate);
    int SearchHealSkill(ccChar* tp);
    int CheckUsableItem(int itemID);
    int CheckItemList(int itemID);
    int CheckItemList2(int itype);
    int ConsumeItemList(int itemID);
    int SearchItemListBySkill(int n);
    int SearchItemListByHeal(int n);
    int SearchItemListByBuff();
    int SearchItemListByDebuff();
    int SearchItemListByMagicAttack();
    int StopNormalAttack();
    int UseSkill(int sid, ccChar* target);
    int UseItem(int iid, ccChar* target);
    void ChangeMode(int n, int f);
    int CheckNeedHealing(ccChar* tp, float rate);
    int CheckConditionMinus(ccChar* p, int n);
    int CheckFrontObstacle(float d);
    int CheckFrontObstacleF(float* goal);
    void SysMsgEntry();
    void SysMsgWithdrawal();
    int ReadSysMsg();
    int ReadSysMsg2();
    int ChatCommandExecute();
    int ChatMessageAttackTarget(ccChar* tp);
    void ChatMessageStandbyAccept();
    int MessageIndex();
    void ChatMessageAccept();
    void ChatMessageUseSkillAccept();
    void ChatMessageNotUseSkillAccept();
    void ChatMessageBuffAccept();
    void ChatMessageDebuffAccept();
    void ChatMessageHealStart();
    void ChatMessageCureStart();
    void ChatMessageResurrectStart();
    void ChatMessageOOM();
    void ChatMessageCanNot();
    void ChatMessageNoBattleModeDeny();
    void ChatMessageGhost();
    void ChatMessageConditionMinus();
    void ChatMessageThanksHeal(ccChar* tp, int hp);
    void ChatMessageThanksResurrect(ccChar* tp);
    void ChatMessageThanksBuff(ccChar* tp);
    void ChatMessageUseOcarina();
    void ChatMessageNoOcarinaDeny();
    void ChatMessageDisableOcarinaDeny();
    void ChatMessageEnteredField();
    void ChatMessageVictory();
    void ChatMessageNeutral();
    void ChatMessageHealPlz();
    void ChatMessageTreatmentPlz();
    void ChatMessageResurrectPlz();
    void ChatMessageReencounter();
    void ChatMessageEnteredTown();
    void ChatMessageChatCmdAccept(int cmd);
    void ChatMessageDamage(int dmg);
    void ChatMessageAttack(ccChar* tp, int dmg, int sid);
    void ChatMessageEquipOK();
    void ChatMessageEquipNOT(int stat);
    void ChatMessageAttributeCritical();
    void ChatMessageAttributeGuard(int atype);
    void ChatMessageAttributeFollow(int atype);
    void ChatMessageHealPlzAccept();
    void ChatMessageSkillAccept();
    void ChatMessageAssignAccept();
    void ChatMessageConditionModify(int sid);
    void ChatMessageWaitPlz();
    void ChatMessageGhostCondition();
    void ChatMessageLevelDown();
    void ChatMessageLevelUp();
    void ChatMessagePresentOtherFellow(ccChar* tp);
    void ChatMessageDeadOtherFellow(const char* tname);
    void ChatMessageOpenTrapBox();
    void ChatMessageQuitPucciguso();
    void ChatMessageConditionModifyEnemy();
    void ChatMessageOpenTreasureBox();
    void ChatMessageALotOfEnemy();
    void ChatMessageBetterWeapon(const char* tname);
    void ChatMessageWorseWeaponMessages(const char* tname);
    void ChatMessageFellowIsHighLevel(const char* tname);
    void ChatMessageGratsLevelUp(ccChar* tp);
    void ChatMessageWalkingTalk();
    void ChatMessagePhysicalTolerance();
    void ChatMessageMagicalTolerance();
    void ChatMessageUseItem(int iid);
    void ChatMessageLastItem(int iid);
    void ChatMessageNoMoreBuff();
    void ChatMessageNoMoreDebuff();
    int Reconnoiter();
    void ChangeStrategyCMD(int n);
    void ChangeStrategy(int n);
    int CheckTargetConditionBySkill(ccChar* tp, int sid);
    int DebuffForUnusedEnemy(int sid, int mode);
    int BuffForUnusedFellow(int sid, int mode);
    int SelectAttackSkill(ccChar* tp);
    int CheckSkillMask();
    ccChar* CheckSkillOtherSPC(int sid);
    ccChar* CheckHealSkillOtherSPC(int hp);
    ccChar* CheckBossEntry(int n);
    int CheckSolution(int n, ccChar* tp);
    int CheckHealingSchedule();
    int CheckSchedule();
    int SysMsgFromMeToMe(int n, ccChar* tp, int t, int p, ccChar* pp);
    int ChatCommandHealPlz();
    int ResurrectSPC(int danger);
    int HealSPC(ccChar* target, float rate, int danger);
    int HealPlzNormalMode();
    int HealPlzBattleMode();
    int CheckGoalBeaconPos(float* p);
    float CheckEyeLineToTarget(ccChar* tp);
    void RecordDamage(int dmg);
    int CheckPartyDanger();
    int DebuffByPriority();
    int BuffByPriority();
    void InterruptTalk();
    void SetLevelOld(int level)
    {
        levelOld = level;
    }

    void Invite()
    {
        inviteFlag = 1;
        actType = 0x5F;
        arrivalChatCnt = -1;
    }

    bool CheckArmsRange(float d)
    {
        bool hit;

        if (-1.0f == d) {
            hit = distTg <= param->armsRange;
        }
        else {
            hit = d <= param->armsRange;
        }

        return hit;
    }

    ccChar* GetBodyPtr()
    {
        return bodyPtr;
    }

    unsigned char GetFirstTime()
    {
        return firstTime;
    }
#ifdef PC_PORT
    int pcCast = -1; // the cast member it plays (PC_CAST_OF): its kept skill order (personal.cpp)
    void PcKeepOrder(int cmd);
    void PcRestoreOrder();
#endif
}; /* size 0x260 */

class ccAISystem {
public:
    /* 0x00 */ unsigned int time;
    /* 0x04 */ short entryNum;
    /* 0x06 */ short historyTop;
    /* 0x08 */ short nextID;
    imoq::BlockPool<ccAISysMsg> msgBuff { 16 }; // grows in blocks; free messages have state 0
    /* 0x18C */ ccAISysMsg msgHistory[16];
    std::vector<ccAIEntry*> entry; // AI-driven characters; grows as characters are added
    std::vector<ccAI*> entryAI;

    ccAISystem();
    int AddEntry(ccAI* a, ccAIEntry* p);
    int SendMessage(ccAISysMsg* m);
    ccAISysMsg* SearchHistoryMessage(int n, int t);
    ccAISysMsg* SearchHistoryMessageP(int n, int p, int t, void* ptr);
    ccAISysMsg* SearchQueuedBuff(unsigned short r);
    ccAISysMsg* SearchQueuedDebuff(unsigned short r);
    ccAISysMsg* SearchBuffMessage(unsigned short r, int t);
    ccAISysMsg* SearchResurrectMessage(unsigned short s, unsigned short r, int t);
    ccAISysMsg* SearchClassMessageP(unsigned int n, int p, int t);
    int CalcEstimateDamage(ccChar* p, int t);
    int DeleteDelayMessage(int n, unsigned short s, unsigned short r);

    unsigned int Time()
    {
        return time;
    }

    ccAISysMsg* NewMessage()
    {
        int i;

        for (i = 0;; i++) { // indexing past the end adds a block
            if (!msgBuff[i].state) {
                msgBuff[i].param = 0;
                msgBuff[i].pointer = 0;
                msgBuff[i].state = 1;
                msgBuff[i].sender = 0xFFFF;
                msgBuff[i].receiver = 0xFFFF;
                msgBuff[i].priority = 0;
                return &msgBuff[i];
            }
        }
    }

    ccAISysMsg* SearchQueued(int n)
    {
        int i;

        for (i = 0; i < std::ssize(msgBuff); i++) {
            if (msgBuff[i].state && msgBuff[i].name == n) {
                return &msgBuff[i];
            }
        }

        return 0;
    }

    ccAISysMsg* SearchQueuedP(int n, int p, void* ptr)
    {
        int i;

        for (i = 0; i < std::ssize(msgBuff); i++) {
            if (msgBuff[i].state && msgBuff[i].name == n && msgBuff[i].param == p) {
                if (!ptr || msgBuff[i].pointer == ptr) {
                    return &msgBuff[i];
                }
            }
        }

        return 0;
    }

    // n is the message class (name's high 16 bits)
    ccAISysMsg* SearchMessage(unsigned int n, unsigned short r)
    {
        int i;

        for (i = 0; i < std::ssize(msgBuff); i++) {
            if (msgBuff[i].state && (msgBuff[i].name & 0xFFFF0000) == n && msgBuff[i].receiver == r) {
                return &msgBuff[i];
            }
        }

        return 0;
    }

    void Deliver()
    {
        int i;

        for (i = 0; i < std::ssize(msgBuff); i++) {
            if (msgBuff[i].state && SendMessage(&msgBuff[i]) == 1) {
                msgBuff[i].name = -1;
                msgBuff[i].state = 0;
            }
        }
    }

    ccAI* EntryAI(int n)
    {
        int i;

        for (i = 0; i < std::ssize(entry); i++) {
            if (entry[i] && entry[i]->id == n) {
                return entryAI[i];
            }
        }

        return 0;
    }

    int EntryIndex(int n)
    {
        int i;

        for (i = 0; i < std::ssize(entry); i++) {
            if (entry[i] && entry[i]->id == n) {
                return i;
            }
        }

        return -1;
    }

    ccChar* CheckEntryChar(int n)
    {
        int i;

        for (i = 0; i < std::ssize(entry); i++) {
            if (entry[i] && entry[i]->id == n) {
                return entryAI[i]->bodyPtr;
            }
        }

        return 0;
    }

    void Withdrawal(int id)
    {
        int i;

        for (i = 0; i < std::ssize(entry); i++) {
            if (entry[i] && entry[i]->id == id) {
                entry[i]->id = -1;
                entry[i] = 0;
                entryAI[i] = 0;
                entryNum--;
                break;
            }
        }
    }
}; /* size 0x334 */

extern ccAISystem* ccAISys;

extern int SelectAttackSkillResult;

int ccAISysMsgSend(int name, short, unsigned short sender, unsigned short receiver, unsigned short priority, unsigned short delayTime);
int ccAISysMsgSendP(int name, short, unsigned short sender, unsigned short receiver, unsigned short priority, unsigned short delayTime, int param, void* ptr);
int ccSkillDamageValue(ccChar* ch, ccChar* tg, int sid);

ccChar* ccAISysMsgCheckEntryChar(int n);
ccAISysMsg* ccAISysMsgSearchQueuedBuff(unsigned short r);
ccAISysMsg* ccAISysMsgSearchQueuedDebuff(unsigned short r);
ccAISysMsg* ccAISysMsgSearchBuff(unsigned short r, int t);
int ccAISysMsgEntry(ccAI* a, ccAIEntry* p);
int ccAISysMsgReceiveTail(ccAIEntry* receiver, ccAISysMsg* message);
int ccAISysMsgReceiveTop(ccAIEntry* receiver, ccAISysMsg* message);
void ccAISysMsgWithdrawal(int id);
void ccThAISystem(void* data);
void ccThAISystemDelete(void*);
int itemHealPoint(int iid);
const char* getAttributeStr(int atype, int sw);
int getExdefense(ccChar* tp, int sid);

int ccAISysMsgDeleteDelay(unsigned int name, unsigned short receiver, unsigned short priority);

#endif
