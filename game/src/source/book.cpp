// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 992 after 182
#pragma name_counter 1587 after 515
#pragma name_counter 1738 after 597
#pragma name_counter 1831 after 676
#pragma name_counter 1996 after 824
#pragma name_counter 2130 after 925
#pragma name_counter 2514 after 1214
#pragma name_counter 2826 after 1448
#pragma name_counter 2963 after 1566
#pragma name_counter 900182 after 2753
#pragma name_counter 4150 after 2799
#pragma name_counter 900228 after 3114
#pragma name_counter 4465 after 3115
#pragma name_counter 4617 after 3248
#pragma name_counter 5297 after 3838
#pragma name_counter 900229 after 3878
#pragma name_counter 5337 after 3887
#pragma name_counter 5413 after 3947
#include "source/book.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
void PC_RefreshLayerScreens();
#endif
#include "source/desktop_flags.h"
#include "source/enetable.h"
#include "source/entctrl.h"
#include "source/menu.h"
#include "source/menumsg.h"
#include "source/mother.h"
#include "source/sdmng.h"
#include "source/skilltbl.h"
#include "source/sndlib.h"
#include "source/spcchar.h"
#include "source/stream.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "stdio.h"
#include "string.h"

// Window width and left edge, in pixels
#define BOOK_WIN_W(type) ((BookOfs[(type) * 3 + 1] + 2) * 14)
#define BOOK_WIN_X(type) ((512 - BOOK_WIN_W(type)) / 2)

int book01CountLimit[6] = { 50, 150000, 100, 300000, 150, 450000 };
int book02CountLimit[9] = { 400, 10, 15, 800, 20, 35, 1200, 30, 55 };
int book03CountLimit[6] = { 20, 10, 30, 25, 50, 35 };
int book04CountLimit[3] = { 80, 160, 240 };
int book05CountLimit[3] = { 50000, 120000, 200000 };
int book06CountLimit[9] = { 300, 200, 15, 700, 600, 35, 1100, 1000, 55 };
int book07CountLimit[9] = { 10, 10, 30, 25, 25, 70, 40, 40, 100 };
int book08CountLimit[3] = { 50, 110, 170 };
char* bookTitle1 = "Ryu Book I";
char* bookAreaMsg = "Number of areas visited:";
char* bookTimeMsg = "Time:";
char* bookCnt3 = "Played ";
char* bookTitle2 = "Ryu Book II";
char* bookMagicCircleMsg = "Magic portals opened:";
char* bookMagicCircleAllOpenMsg = "All field portals opened:";
char* bookMagicCircleAllOpenMsg2 = "All dungeon portals opened:";
char* bookTitle3 = "Ryu Book III";
char* bookCharList = "Name List:";
char* bookTradeTotal = "Total Number of Trades:";
char* bookCharMsg0 = "Total ";
char* bookCharMsg1 = " are registered.";
char* bookTradeMsg0 = "Total ";
char* bookTradeMsg1 = " trades.";
char* bookTradeMsg2 = "Traded ";
char* bookTradeMsg3 = " times with ";
char* bookOnLine = "Online";
char* bookTradeItem = "Trade Items";
char* bookCharMsg2 = "  button for details.";
char* bookBackMsg = "  button to go back.";
char* bookTitle4 = "Ryu Book IV";
char* bookEnemyList = "Monster List:";
char* bookEnemyListMsg0 = "A total of ";
char* bookEnemyListMsg1 = " monsters are";
char* bookEnemyListMsg2 = "registered in the Monster List.";
char* bookEnemySlainMsg0 = "Defeated ";
char* bookEnemySlainMsg1 = " times.";
char* bookEnemyName = "Name: ";
char* bookEnemyData = "Data";
char* bookEnemyLevel = "Level";
char* bookEnemyHP = "HP    ";
char* bookEnemySP = "SP    ";
char* bookEnemySKILL = "Skill";
char* bookEnemyItem = "Items";
char* bookNothing = "None";
char* bookEnemyWeak0 = "Data Drain: Unexecutable";
char* bookEnemyWeak1 = "Data Drain: Attacks are effective.";
char* bookEnemyWeak2 = "Data Drain: Magics are effective";
char* bookEnemyEncountMsg0 = "Defeated last in:";
char* bookServer[5] = {
    "\203\242", "\203\246", "\203\251", "\203\260", "\203\266",
};
char* bookTitle5 = "Ryu Book V";
char* bookPresentTotal = "Total gift amount";
char* bookPresentTotal2 = "Total gift amount is ";
char* bookPresent2 = "Gift amount is ";
char* bookPlayTime = "Time in party is ";
char* bookTime = ".";
char* bookFriendly = "Affection is ";
char* bookFriendly1 = ".";
char* bookGP = "GP";
char* bookTitle6 = "Ryu Book VI";
char* bookBoxOpen = "Treasure boxes opened:";
char* bookBreakCnt = "Boxes, bones, etc. broken:";
char* bookIdolCnt = "Gott Statue treasure opened:";
char* bookTitle7 = "Ryu Book VII";
char* bookFountain = "Spring of Myst found";
char* bookMush = "Encounters with Monsieur:";
char* bookGranpa = "Encounters with Grandpa:";
char* bookSymbl = "Symbols activated:";
char* bookEncountMsg = "Currently encountered ";
char* bookEncountMsg2 = "";
char* bookTitle8 = "Ryu Book VIII";
char* bookPuchiList = "Grunty List";
char* bookPuchiFoodList = "Grunty Food List";
char* bookPuchiName = "Name";
char* bookPuchiCnt = "Number Raised";
char* puchiFoodTotal = "Total Grunty Food:";
char* bookPuchiNum = "";
char* puchiFoodTotal2 = " total Grunty Food.";
char* bookPuchiFood = " obtained.";
char* bookPuchiFoodNum = " ";
char* bookCnt0 = " times.";
char* bookCnt1 = "Currently ";
char* bookCnt2 = "";
char* countStopMsg[3] = {
    "in Vol. 1.",
    "in Vol. 2.",
    "in Vol. 3.",
};
ccMsgData BookCounterStopHelpMsg = { 0x100, 0, { 0, "#RLimit has been reached.", "Cannot create any more items" } };
char* hiddenName = "??????????????";
char* bookItemAddMsg = " is added to the Desktop.";
char* bookWallPaperAdd = "#GImage ";
char* bookBgmAdd = "#GBGM ";
char* bookMovieAdd = "#GMovie ";
char* bookMovieNotice = "#R(Unlocked after game clear.)";
ccMsgData BookHelp10 = { 0x100, 0, { 0, "Number of areas visited by", "activating the Chaos Gate." } };
ccMsgData BookHelp11 = { 0x100, 0, { 0, "Current play time." } };
ccMsgData BookHelp20 = { 0x100, 0, { 0, "Number of magic portals opened", "on the field and dungeon." } };
ccMsgData BookHelp21 = { 0x100, 0, { 0, "Number of fields cleared of", "all magic portals." } };
ccMsgData BookHelp22 = { 0x100, 0, { 0, "Number of dungeons cleared of", "all magic portals." } };
ccMsgData BookHelp50 = { 0x100, 0 };
ccMsgData BookHelp60 = { 0x100, 0, { 0, "Number of treasure boxes opened in", "the fields and dungeons." } };
ccMsgData BookHelp61 = { 0x100, 0, { 0, "Boxes, casks, jars, and bones", "destroyed in the dungeons." } };
ccMsgData BookHelp62 = { 0x100, 0, { 0, "Number of Gott Statue treasure", "boxes opened." } };
ccMsgData BookHelp70 = { 0x100, 0, { 0, "Number of encounters with Monsieur", "by the Spring of Myst." } };
ccMsgData BookHelp71 = { 0x100, 0, { 0, "Number of encounters with Grandpa", "by the Spring of Myst." } };
ccMsgData BookHelp72 = { 0x100, 0, { 0, "Number of Symbols activated", "in the fields and dungeons." } };
ccMsgData BookHelp80 = { 0x100, 0, { 0, "List of Grunties raised." } };
ccMsgData BookHelp81 = { 0x100, 0, { 0, "List of Grunty Food obtained" } };
ccMsgData BookHelp82 = { 0x100, 0 };
ccMsgData BookItemMsg1 = { 0x100, 0, { 0, "Ryu Book I will create an item.", "" } };
ccMsgData BookItemMsg10 = { 0x100, 0, { 0, "Over ", " areas visited." } };
ccMsgData BookItemMsg11 = { 0x100, 0, { 0, "Over ", " total play time." } };
ccMsgData BookItemMsg2 = { 0x100, 0, { 0, "Ryu Book II will create an item.", "" } };
ccMsgData BookItemMsg20 = { 0x100, 0, { 0, "Over ", " magic portals opened." } };
ccMsgData BookItemMsg21 = { 0x100, 0, { 0, "Over ", " fields cleared of", "all magic portals." } };
ccMsgData BookItemMsg22 = { 0x100, 0, { 0, "Over ", " dungeons cleared of", "all magic portals." } };
ccMsgData BookItemMsg3 = { 0x100, 0, { 0, "Ryu Book III will create an item.", "" } };
ccMsgData BookItemMsg30 = { 0x100, 0, { 0, "Over ", " names registered." } };
ccMsgData BookItemMsg31 = { 0x100, 0, { 0, "Over ", " trades." } };
ccMsgData BookItemMsg30_comp = { 0x100, 0, { 0, "Name List is complete.", "" } };
ccMsgData BookItemMsg31_comp = { 0x100, 0, { 0, "You have traded with all players.", "" } };
ccMsgData BookItemMsg4 = { 0x100, 0, { 0, "Ryu Book IV will create an item.", "" } };
ccMsgData BookItemMsg40 = { 0x100, 0, { 0, "Over ", " monsters on the list." } };
ccMsgData BookItemMsg40_comp = { 0x100, 0, { 0, "Monster List is complete.", "" } };
ccMsgData BookItemMsg5 = { 0x100, 0, { 0, "Ryu Book V will create an item.", "" } };
ccMsgData BookItemMsg50 = { 0x100, 0, { 0, "Over ", "GP in gifts." } };
ccMsgData BookItemMsg6 = { 0x100, 0, { 0, "Ryu Book VI will create an item.", "" } };
ccMsgData BookItemMsg60 = { 0x100, 0, { 0, "Over ", " treasure boxes opened." } };
ccMsgData BookItemMsg61 = { 0x100, 0, { 0, "Over ", " boxes, casks, jars,", "and bones destroyed." } };
ccMsgData BookItemMsg62 = { 0x100, 0, { 0, "Over ", " Gott Statue treasures opened." } };
ccMsgData BookItemMsg7 = { 0x100, 0, { 0, "Ryu Book VII will create an item.", "" } };
ccMsgData BookItemMsg70 = { 0x100, 0, { 0, "Over ", " encounters with Monsieur." } };
ccMsgData BookItemMsg71 = { 0x100, 0, { 0, "Over ", " encounters with Grandpa." } };
ccMsgData BookItemMsg72 = { 0x100, 0, { 0, "Over ", " Symbols activated." } };
ccMsgData BookItemMsg8 = { 0x100, 0, { 0, "Ryu Book VIII will create an item.", "" } };
ccMsgData BookItemMsg80 = { 0x100, 0, { 0, "You have raised all types of", "Grunties." } };
ccMsgData BookItemMsg81 = { 0x100, 0, { 0, "Over ", " Grunty Food obtained." } };
ccMsgData BookItemMsg81_comp = { 0x100, 0, { 0, "You have obtained all Grunty Food", "varieties." } };
// Unused; retail's link dropped them
char* bookCountOverMsg0;
char* bookCountOverMsg1;
char* bookCountOverMsg2;
char* bookCountOverMsg3;
char* bookCountOverMsg4;
char* bookCountOverMsg5;
BOOKITEMDATA bookItemList[189] = {
    { 1, 1 },  { 4, 1 },  { 2, 1 },  { 1, 2 },  { 4, 2 },  { 2, 2 },  { 1, 3 },  { 4, 3 },  { 2, 3 },  { 1, 4 },  { 4, 4 },  { 2, 4 },  { 1, 5 },  { 4, 5 },  { 2, 5 },
    { 1, 6 },  { 4, 6 },  { 2, 6 },  { 1, 7 },  { 4, 7 },  { 2, 7 },  { 1, 8 },  { 4, 8 },  { 2, 8 },  { 1, 9 },  { 4, 9 },  { 2, 9 },  { 1, 10 }, { 4, 10 }, { 2, 10 },
    { 1, 11 }, { 4, 11 }, { 2, 11 }, { 1, 12 }, { 4, 12 }, { 2, 12 }, { 4, 13 }, { 2, 13 }, { 4, 14 }, { 4, 15 }, { 4, 16 }, { 4, 17 }, { 4, 18 }, { 1, 13 }, { 4, 19 },
    { 2, 14 }, { 1, 14 }, { 4, 20 }, { 2, 15 }, { 1, 15 }, { 4, 21 }, { 2, 16 }, { 1, 16 }, { 4, 22 }, { 2, 17 }, { 1, 17 }, { 4, 23 }, { 2, 18 }, { 1, 18 }, { 4, 24 },
    { 2, 19 }, { 1, 19 }, { 4, 25 }, { 2, 20 }, { 1, 20 }, { 4, 26 }, { 2, 21 }, { 1, 21 }, { 4, 27 }, { 2, 22 }, { 1, 22 }, { 4, 28 }, { 2, 23 }, { 1, 23 }, { 4, 29 },
    { 2, 24 }, { 1, 24 }, { 4, 30 }, { 2, 25 }, { 4, 31 }, { 1, 25 }, { 4, 32 }, { 4, 33 }, { 4, 34 }, { 4, 35 }, { 4, 36 }, { 4, 37 }, { 4, 38 }, { 4, 39 }, { 4, 40 },
    { 4, 41 }, { 4, 42 }, { 1, 26 }, { 4, 43 }, { 2, 26 }, { 1, 27 }, { 4, 44 }, { 2, 27 }, { 1, 28 }, { 4, 45 }, { 2, 28 }, { 1, 29 }, { 4, 46 }, { 2, 29 }, { 1, 30 },
    { 4, 47 }, { 2, 30 }, { 1, 31 }, { 4, 48 }, { 2, 31 }, { 1, 32 }, { 4, 49 }, { 2, 32 }, { 1, 33 }, { 4, 50 }, { 2, 33 }, { 1, 34 }, { 4, 51 }, { 2, 34 }, { 1, 35 },
    { 4, 52 }, { 2, 35 }, { 1, 36 }, { 4, 53 }, { 2, 36 }, { 1, 37 }, { 4, 54 }, { 4, 55 }, { 4, 56 }, { 4, 57 }, { 4, 58 }, { 4, 59 }, { 4, 60 }, { 4, 61 }, { 4, 62 },
    { 4, 63 }, { 1, 38 }, { 4, 63 }, { 2, 37 }, { 1, 39 }, { 4, 64 }, { 2, 38 }, { 1, 40 }, { 4, 65 }, { 2, 39 }, { 1, 41 }, { 4, 66 }, { 2, 40 }, { 1, 42 }, { 4, 67 },
    { 2, 41 }, { 1, 43 }, { 4, 68 }, { 2, 42 }, { 1, 44 }, { 4, 69 }, { 2, 43 }, { 1, 45 }, { 4, 70 }, { 2, 44 }, { 1, 46 }, { 4, 71 }, { 2, 45 }, { 1, 47 }, { 4, 72 },
    { 2, 46 }, { 1, 48 }, { 4, 73 }, { 2, 47 }, { 1, 49 }, { 4, 74 }, { 2, 48 }, { 1, 50 }, { 4, 75 }, { 2, 49 }, { 4, 76 }, { 4, 77 }, { 4, 78 }, { 4, 79 }, { 4, 80 },
    { 4, 81 }, { 4, 82 }, { 4, 83 }, { 4, 84 }, { 4, 85 }, { 4, 86 }, { 4, 87 }, { 4, 88 }, { 4, 89 },
};

static inline int IsNpcEntered(ccEntryCtrl* ctrl, int id)
{
    int i;
    ccEntryObj* obj;

    obj = ctrl->npcHead;
    for (i = 0; i < ctrl->npcNum; i++) {
        if (obj->entParam.id == id) {
            return 1;
        }

        obj = obj->next;
    }

    return 0;
}

static void SetEnemyInfo(ENEMYINFO* enemyinfo)
{
    int i;
    ENEMYINFO* info;

    info = enemyinfo;
    for (i = 0; i < 303; i++) {
        strcpy(info->name, enemyTbl[i].param.base.name);
        info->killCnt = saveData->enemyKillCount[i];
        if (!info->killCnt) {
            strcpy(info->name, hiddenName);
        }

        info++;
    }
}

static int IsSpcOnline(int id)
{
    return ccSpcManager.CheckSpc(id);
}

static int IsNpcOnline(int id)
{
    return IsNpcEntered(g_entCtrl, id);
}

static ccItemList* GetTpcTradeList(int i)
{
    return tpcTradeList[i][0];
}

// 17 party characters, 36 NPCs, 14 traders
static void SetCharInfo(CHARINFO* charinfo)
{
    ccSpcParam* spc;
    ccNpcParam* npc;
    ccItemList* list;
    int i;
    int j;


    for (i = 1; i < 18; i++) {
        int iln;
        spc = ccGetCharParam(i);

        strcpy(charinfo->name, spc->base.name);

        charinfo->tradeNum = saveData->CheckTradeCount(4, i);
        if (charinfo->tradeNum == -1) {
            charinfo->tradeNum = 0;
        }

        if (charinfo->tradeNum > 9999) {
            charinfo->tradeNum = 9999;
        }
        charinfo->isOnline = IsSpcOnline(i);

        charinfo->isFriend = saveData->partyMemberFlag & (1 << i);

        if (charinfo->isFriend == 0 || charinfo->isFriend == -1) {

            charinfo->tradeNum = 0;
            charinfo->isFriend = -1;
            strcpy(charinfo->name, hiddenName);
        }


        list = saveData->GetSpcTradeList(i - 1);

        iln = 0;
        for (j = 0; j < 16; j++) {
            charinfo->item[j].id = -1;
            charinfo->item[j].category = -1;
            charinfo->item[j].num = -1;
            if (list[j].category >= 0 && list[j].id >= 0) {
                memcpy(&charinfo->item[iln], &list[j], sizeof(ccItemList));
                iln++;
            }
        }



        charinfo->partyTime = saveData->partyTime[i - 1] / 60;

        charinfo->present = saveData->spcPresent[i - 1];


        charinfo->friendship = spc->friendship;




        charinfo++;
    }

    for (i = 0; i < 36; i++) {
        int iln;
        npc = ccGetNpcParam(i + 30);

        strcpy(charinfo->name, npc->base.name);

        charinfo->tradeNum = saveData->CheckTradeCount(8, i + 30);


        charinfo->isOnline = IsNpcOnline(i + 30);

        charinfo->isFriend = charinfo->tradeNum;
        if (charinfo->isFriend == 0) {
            charinfo->isFriend = 1;
        }
        else if (charinfo->isFriend == -1) {
            charinfo->tradeNum = 0;
            charinfo->isFriend = -1;
            strcpy(charinfo->name, hiddenName);
        }

        if (charinfo->tradeNum > 9999) {
            charinfo->tradeNum = 9999;
        }

        list = saveData->GetNpcTradeList(i);

        iln = 0;
        for (j = 0; j < 16; j++) {
            charinfo->item[j].id = -1;
            charinfo->item[j].category = -1;
            charinfo->item[j].num = -1;
            if (list[j].category >= 0 && list[j].id >= 0) {
                memcpy(&charinfo->item[iln], &list[j], sizeof(ccItemList));
                iln++;
            }
        }


        charinfo->partyTime = 0;

        charinfo->present = 0;

        charinfo->friendship = 0;
        charinfo++;
    }

    for (i = 0; i < 14; i++) {
        int iln;
        npc = ccGetNpcParam(i + 66);

        strcpy(charinfo->name, npc->base.name);

        charinfo->tradeNum = saveData->CheckTradeCount(8, i + 66);


        charinfo->isOnline = IsNpcOnline(i + 66);

        charinfo->isFriend = charinfo->tradeNum;

        list = GetTpcTradeList(i);
        if (charinfo->isFriend == 0) {
            charinfo->isFriend = 1;
        }
        else if (charinfo->isFriend == -1) {
            charinfo->tradeNum = 0;
            charinfo->isFriend = -1;
            strcpy(charinfo->name, hiddenName);
        }

        if (charinfo->tradeNum > 9999) {
            charinfo->tradeNum = 9999;
        }
        for (j = 0; j < 16; j++) {
            charinfo->item[j].id = -1;
            charinfo->item[j].category = -1;
            charinfo->item[j].num = -1;
        }

        iln = 0;
        for (j = 0; j < 3; j++) {
            if (saveData->tpcTradeListSW[i][j]) {
                memcpy(&charinfo->item[iln], &list[j * 4], sizeof(ccItemList));
                iln++;
            }
        }



        charinfo->partyTime = 0;

        charinfo->present = 0;

        charinfo->friendship = 0;
        charinfo++;
    }
}

// Four digits, leading zeros blanked
static void itoa(char* s0, int num)
{
    int flag;
    int i;

    flag = 0;
    i = 0;

    s0[i] = num / 1000 + '0';
    if (s0[i] != '0') {
        flag = 1;
        i++;
    }
    else {
        s0[i] = ' ';
        i++;
    }
    s0[i] = num % 1000 / 100 + '0';
    if (flag == 1) {
        i++;
    }

    else if (s0[i] != '0') {
        flag = 1;
        i++;
    }
    else {
        s0[i] = ' ';
        i++;
    }


    s0[i] = num % 1000 % 100 / 10 + '0';
    if (flag == 1) {
        i++;
    }

    else if (s0[i] != '0') {
        flag = 1;
        i++;
    }
    else {
        s0[i] = ' ';
        i++;
    }


    s0[i] = num % 1000 % 100 % 10 + '0';
    i++;
    s0[i] = 0;
}

// Up to four digits, no leading zeros
static void itoa_ns(char* s0, int num)
{
    int flag;
    int i;

    flag = 0;
    i = 0;

    s0[i] = num / 1000 + '0';
    if (s0[i] != '0') {
        flag = 1;
        i++;
    }
    s0[i] = num % 1000 / 100 + '0';
    if (flag == 1) {
        i++;
    }

    else if (s0[i] != '0') {
        flag = 1;
        i++;
    }

    s0[i] = num % 1000 % 100 / 10 + '0';
    if (flag == 1) {
        i++;
    }

    else if (s0[i] != '0') {
        flag = 1;
        i++;
    }

    s0[i] = num % 1000 % 100 % 10 + '0';
    i++;
    s0[i] = 0;
}

// Always inlined; defined here to place their format literals
void SetTimeStr3(char* s, int hour, int min, int sec)
{
    sprintf(s, "%3d:%.2d:%.2d", hour, min, sec);
}

void SetTimeStr(char* s, int hour, int min, int sec)
{
    sprintf(s, "%d:%.2d:%.2d", hour, min, sec);
}

// Clamps val to the volume's limit; sets countOver
static void RewardFlash(BOOK* b)
{
    ccScFade* fd;
    int j;
    int i;

    fd = ccMenu->menuFade;
    ccSeOn(0x5E);
    for (j = 0; j < 2; j++) {
        fd->EntryFlash(5, 0x80FFFFFF, 0.0f, 0.0f, 512.0f, 448.0f);
        for (i = 0; i < 5; i += PC_IsFixedTick()) {
            b->Draw();
            ccBreathThread(1);
        }
    }
}

static inline void DispBookHelp(BOOK* book, ccMsgData* message)
{
    if (!book->msgDispFlag) {
        ccMsg->DispMsg(message, 0);
    }
}

static void OpenMsg(char* m0, char* m1, char* m2)
{
    ccMsg->OpenInfo(m0, m1, m2, 0, -1, -1);
}

static void WaitMsg(BOOK* b)
{
    ccMsg->SetDispPos(39.0f, 430.0f);
    b->msgDispFlag = 1;
    while (!ccMsg->Check(0)) {
        b->Draw();
        ccBreathThread(1);
    }

    ccMsg->Close();
    b->msgDispFlag = 0;
}

int BOOK::CheckBookLimit(int idx, int val)
{
    int vol;

    countOver = 0;


    if (!(vol = volumeNum)) {
        vol = 1;
    }


    vol--;
    if (vol != 4) {
        switch (type) {
        case 0:
            if (book01CountLimit[vol * 2 + idx] < val) {

                countOver = 1;
                return book01CountLimit[vol * 2 + idx];
            }
            break;
        case 1:
            if (book02CountLimit[vol * 3 + idx] < val) {

                countOver = 1;
                return book02CountLimit[vol * 3 + idx];
            }
            break;
        case 2:
            if (book03CountLimit[vol * 2 + idx] < val) {

                countOver = 1;
                return book03CountLimit[vol * 2 + idx];
            }
            break;
        case 3:
            if (book04CountLimit[vol + idx] < val) {

                countOver = 1;
                return book04CountLimit[vol + idx];
            }
            break;
        case 4:
            if (book05CountLimit[vol + idx] < val) {

                countOver = 1;
                return book05CountLimit[vol + idx];
            }
            break;
        case 5:
            if (book06CountLimit[vol * 3 + idx] < val) {

                countOver = 1;
                return book06CountLimit[vol * 3 + idx];
            }
            break;
        case 6:
            if (book07CountLimit[vol * 3 + idx] < val) {

                countOver = 1;
                return book07CountLimit[vol * 3 + idx];
            }
            break;
        case 7:
            if (book08CountLimit[vol + idx] < val) {

                countOver = 1;
                return book08CountLimit[vol + idx];
            }
            break;
        }
    }
    return val;
}

static inline void InitScroll(SCROLL_INFO* s, int page_count, int all_count)
{
    s->pageIndexNum = page_count;
    s->allIndexNum = all_count;
    s->pageIndex = 0;
    s->allIndex = 0;
    s->pageTop = 0;
}

BOOK::BOOK(int t)
{
    int i;
    type = t;

    exit = 0;

    msgDispFlag = 0;
    sel = 0;
    scrollTop = 0;
    isSubWinOpen = 0;
    wait = 15;

    helpDisp = 1;

    keyWait = 0;

    cancelFlag = 0;

    bg = new ccMask(10, 10);
    bg->SetDrawLayer(ccMenu->menuLayer);
    bg->SetTex("str8800e", "TEX_x800bac1", 1);

    win = new ccMenuWindow();
    win->SetPrim(0x100, 0);
    win->SetDrawLayer(ccMenu->menuLayer);
    win->SetType(1);
#pragma stale_hascall(0, 0, 0, 0, 1, 0, 1, 0, 0, 1)
    buttonLayer = new ccLayer(0xF3, 0);
    buttonLayer->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f);
    button = new ccMenuWindow();
    button->SetPrim(0x100, 0);
    button->SetDrawLayer(buttonLayer);
    button->SetType(1);

    title = ccInitKanji(32, 2);
    title->OnCtrl(0x10);
    title->SetDrawLayer(ccMenu->menuLayer);

    for (i = 0; i < 140; i++) {
        msg[i] = ccInitKanji(16, 0);
        msg[i]->OnCtrl(0x10);
        msg[i]->SetDrawLayer(ccMenu->menuLayer);
    }

    SetCharInfo(charData);
    SetEnemyInfo(enemyData);


    switch (type) {
    case 2:
        selMax = 2;
        InitScroll(&scrollInfo, 7, 67);
        break;
    case 3:
        selMax = 1;
        InitScroll(&scrollInfo, 9, 303);
        break;
    case 4:
        selMax = 1;
        InitScroll(&scrollInfo, 9, 17);
        break;
    }
}

// Three layout values per book type
int BookOfs[24] = {
    80, 18, 4, 80, 21, 5, 40, 19, 12, 40, 19, 13, 40, 19, 13, 80, 23, 5, 80, 18, 7, 80, 12, 4,
};

// FAKEMATCH
static int DroppedCount()
{
    return ccSys->count;
}

void BOOK::Draw()
{
    int i;

    for (i = 0; i < 4; i++) {
        checkValue[i] = 0;
    }


    switch (type) {
    case 0:
        Disp01();
        break;
    case 1:
        Disp02();
        break;
    case 2:
        Disp03();
        break;
    case 3:
        Disp04();
        break;
    case 4:
        Disp05();
        break;
    case 5:
        Disp06();
        break;
    case 6:
        Disp07();
        break;
    case 7:
        Disp08();
        break;
    }


    win->SetAlpha(0x80);

    win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);
    win->DispSquare(BookOfs[type * 3 + 1], BookOfs[type * 3 + 2], 0);



    switch (type) {

    case 0:
        win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);



        win->DispSelectCursol(curX - 14, curY, 16, sel, 0x80, 3);

        break;

    case 1:
        win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);



        win->DispSelectCursol(curX - 14, curY, 19, sel, 0x80, 3);

        break;
    case 2:
        if (!isSubWinOpen) {

            win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);






            win->DispSelectCursol(curX - 14, curY, 16, sel + scrollInfo.allIndex, 0x80, 3);

            win->SetDrawPos(BOOK_WIN_X(type) + 252, BookOfs[type * 3] + 96);
            win->DispScrollBar(0, scrollInfo.pageIndexNum, scrollInfo.pageTop, scrollInfo.allIndexNum);
        }

        break;
    case 3:
        if (!isSubWinOpen) {









            win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);
            win->DispSelectCursol(curX - 14, curY, 16, sel + scrollInfo.allIndex, 0x80, 3);

            win->SetDrawPos(BOOK_WIN_X(type) + 252, BookOfs[type * 3] + 76);
            win->DispScrollBar(0, scrollInfo.pageIndexNum, scrollInfo.pageTop, scrollInfo.allIndexNum);
        }

        break;

    case 4:
        win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);










        win->DispSelectCursol(curX - 14, curY, 16, sel + scrollInfo.allIndex, 0x80, 3);
        win->SetDrawPos(BOOK_WIN_X(type) + 252, BookOfs[type * 3] + 76);
        win->DispScrollBar(0, scrollInfo.pageIndexNum, scrollInfo.pageTop, scrollInfo.allIndexNum);

        break;

    case 5:
        win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);



        win->DispSelectCursol(curX - 14, curY, 21, sel, 0x80, 3);

        break;

    case 6:
        win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);



        win->DispSelectCursol(curX - 14, curY, 16, sel, 0x80, 3);

        break;
    case 7:
        if (!isSubWinOpen) {

            win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);
            win->DispSelectCursol(curX - 14, curY, 10, sel, 0x80, 3);
        }
        if (isSubWinOpen == 2) {

            win->SetDrawPos(BOOK_WIN_X(type), BookOfs[type * 3]);






            win->DispSelectCursol(curX - 14, curY, 14, sel + scrollInfo.allIndex, 0x80, 3);

            win->SetDrawPos(BOOK_WIN_X(type) + 224, BookOfs[type * 3] + 76);
            win->DispScrollBar(0, scrollInfo.pageIndexNum, scrollInfo.pageTop, scrollInfo.allIndexNum);
        }
        break;
    }


    win->SendPacket();
    button->SendPacket();
    menuWin->Trans();

    bg->SetTexPos(0, 0, 1);
    bg->SetTexelSize(256, 256);
    bg->SetDrawSize(512.0f, 512.0f);
    bg->SetPos(0.0f, -16.0f);
    bg->SetAlpha(0x80);
    bg->MakePacket(0, 1);
    bg->SendPacket();
}

void BOOK::CheckItemGet()
{

    switch (type) {
    case 0:
        CheckItemGet01();
        break;
    case 1:
        CheckItemGet02();
        break;
    case 2:
        CheckItemGet03();
        break;
    case 3:
        CheckItemGet04();
        break;
    case 4:
        CheckItemGet05();
        break;
    case 5:
        CheckItemGet06();
        break;
    case 6:
        CheckItemGet07();
        break;
    case 7:
        CheckItemGet08();
        break;
    }
}

void BOOK::PadControl()
{

    switch (type) {
    case 0:
        PadControl01();
        break;
    case 1:
        PadControl02();
        break;
    case 2:
        PadControl03();
        break;
    case 3:
        PadControl04();
        break;
    case 4:
        PadControl05();
        break;
    case 5:
        PadControl06();
        break;
    case 6:
        PadControl07();
        break;
    case 7:
        PadControl08();
        break;
    }

    if (!isSubWinOpen && !cancelFlag && !wait && (ccSys->pad[0].push & saveData->assignPADcancel)) {
        exit = 1;
    }
}

// Unlocks the next desktop reward and announces it
int BOOK::BookAddItem(BOOKITEM* item)
{
    int num;
    int flag;
    char tmp[128];
    char str[128];





    ccSeOn(0x4A);

    memset(str, 0, 128);
    memset(tmp, 0, 128);

    switch (bookItemList[saveData->hyItem].category) {
    case 2:





























        sprintf(tmp, "%s%.2d", bookWallPaperAdd, bookItemList[saveData->hyItem].item);
        strcpy(str, (char*)tmp);

        OpenMsg(str, bookItemAddMsg, 0);
        WaitMsg(this);
        SetWallFlag(saveData, bookItemList[saveData->hyItem].item - 1);
        break;
    case 1:
        sprintf(tmp, "%s%.2d", bookBgmAdd, bookItemList[saveData->hyItem].item);
        strcpy(str, (char*)tmp);

        OpenMsg(str, bookItemAddMsg, 0);
        WaitMsg(this);
        SetBgmFlag(saveData, bookItemList[saveData->hyItem].item - 1);
        break;
    case 4:
        sprintf(tmp, "%s%.2d", bookMovieAdd, bookItemList[saveData->hyItem].item);
        strcpy(str, (char*)tmp);

        OpenMsg(str, bookItemAddMsg, bookMovieNotice);
        WaitMsg(this);
        SetStrFlag(saveData, bookItemList[saveData->hyItem].item - 1);
        break;
    }


    num = saveData->hyItem;

    saveData->hyItem = num + 1;

    flag = 1;
    return flag;
}

void BOOK::GetBook01Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    int hour;
    int min;
    int sec;
    char s0[128];
    char s1[128];


    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {

        case 0:
            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg10.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg10.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;

        case 1:
            hour = itemtbl->cnt / 10000;
            min = itemtbl->cnt % 10000 / 100;
            sec = itemtbl->cnt % 10000 % 100;

            SetTimeStr(s0, hour, min, sec);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg11.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg11.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;
        }


        OpenMsg(BookItemMsg1.str[1], BookItemMsg1.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook02Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {

        case 0:
            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg20.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg20.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;

        case 1:
            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg21.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg21.str[2]);
            OpenMsg(s0, BookItemMsg21.str[3], 0);

            WaitMsg(this);
            break;

        case 2:
            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg22.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg22.str[2]);
            OpenMsg(s0, BookItemMsg22.str[3], 0);

            WaitMsg(this);
            break;
        }


        OpenMsg(BookItemMsg2.str[1], BookItemMsg2.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook03Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {
        case 0:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);







            if (itemtbl->cnt == 999999999) {
                OpenMsg(BookItemMsg31_comp.str[1], "", 0);
            }
            else {
                strcpy(s0, BookItemMsg31.str[1]);
                strcat(s0, s1);
                strcat(s0, BookItemMsg31.str[2]);
                ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);
            }


            WaitMsg(this);

            break;
        case 3:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);






            OpenMsg(BookItemMsg31_comp.str[1], "", 0);

            WaitMsg(this);

            break;
        case 1:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);






            strcpy(s0, BookItemMsg30.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg30.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);

            break;
        case 2:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);






            OpenMsg(BookItemMsg30_comp.str[1], "", 0);

            WaitMsg(this);
            break;
        }



        OpenMsg(BookItemMsg3.str[1], BookItemMsg3.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook04Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {
        case 0:
            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);







            if (itemtbl->cnt == 999999999) {
                OpenMsg(BookItemMsg40_comp.str[1], "", 0);
            }
            else {
                strcpy(s0, BookItemMsg40.str[1]);
                strcat(s0, s1);
                strcat(s0, BookItemMsg40.str[2]);
                ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);
            }

            WaitMsg(this);


            OpenMsg(BookItemMsg4.str[1], BookItemMsg4.str[2], 0);
            WaitMsg(this);
            break;
        case 1:



            OpenMsg(BookItemMsg40_comp.str[1], "", 0);

            WaitMsg(this);


            OpenMsg(BookItemMsg4.str[1], BookItemMsg4.str[2], 0);
            WaitMsg(this);
            break;
        }


        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook05Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char str[128];
    char tmp[128];

    memset(str, 0, 128);
    memset(tmp, 0, 128);
    if (saveData->hyProccess[type][sel] < num) {
        RewardFlash(this);
        sprintf(str, "%s%d%s", BookItemMsg50.str[1], itemtbl->cnt, BookItemMsg50.str[2]);
        ccMsg->OpenInfo(str, "", 0, 0, -1, -1);
        WaitMsg(this);
        OpenMsg(BookItemMsg5.str[1], BookItemMsg5.str[2], 0);
        WaitMsg(this);
        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook06Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {
        case 0:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg60.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg60.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);

            break;
        case 1:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg61.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg61.str[2]);
            OpenMsg(s0, BookItemMsg61.str[3], 0);

            WaitMsg(this);
            break;
        case 2:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg62.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg62.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;
        }


        OpenMsg(BookItemMsg6.str[1], BookItemMsg6.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook07Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {
        case 0:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg70.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg70.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);

            break;
        case 1:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg71.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg71.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;
        case 2:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);





            strcpy(s0, BookItemMsg72.str[1]);
            strcat(s0, s1);
            strcat(s0, BookItemMsg72.str[2]);
            ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);

            WaitMsg(this);
            break;
        }


        OpenMsg(BookItemMsg7.str[1], BookItemMsg7.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

void BOOK::GetBook08Item(BOOKITEM* itemtbl, int value, int type, int sel, int num)
{
    char s0[128];
    char s1[128];




    if (saveData->hyProccess[type][sel] < num) {


        RewardFlash(this);

        switch (sel) {
        case 0:

            OpenMsg(BookItemMsg80.str[1], BookItemMsg80.str[2], BookItemMsg80.str[3]);
            WaitMsg(this);
            break;
        case 1:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);







            if (itemtbl->cnt == 999999999) {
                OpenMsg(BookItemMsg81_comp.str[1], BookItemMsg81_comp.str[2], 0);
            }
            else {
                strcpy(s0, BookItemMsg81.str[1]);
                strcat(s0, s1);
                strcat(s0, BookItemMsg81.str[2]);
                ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);
            }


            WaitMsg(this);

            break;
        case 2:

            itoa_ns(s0, itemtbl->cnt);
            strcpy(s1, (char*)s0);







            if (itemtbl->cnt == 999999999) {
                OpenMsg(BookItemMsg81_comp.str[1], BookItemMsg81_comp.str[2], 0);
            }
            else {
                strcpy(s0, BookItemMsg81.str[1]);
                strcat(s0, s1);
                strcat(s0, BookItemMsg81.str[2]);
                ccMsg->OpenInfo(s0, "", 0, 0, -1, -1);
            }

            WaitMsg(this);
            break;
        }



        OpenMsg(BookItemMsg8.str[1], BookItemMsg8.str[2], 0);
        WaitMsg(this);

        if (BookAddItem(itemtbl) == 1) {
            saveData->hyProccess[type][sel] = num;
        }
    }
}

// Awards every reward step value has reached
void BOOK::GetBookItem(BOOKITEM* itemtbl, int value, int type, int sel)
{
    int n = 1;







    while (itemtbl->cnt != -1) {
        if (value >= itemtbl->cnt) {

            helpDisp = 0;


            switch (type) {

            case 0:
                GetBook01Item(itemtbl, value, type, sel, n);
                break;

            case 1:
                GetBook02Item(itemtbl, value, type, sel, n);
                break;

            case 2:
                GetBook03Item(itemtbl, value, type, sel, n);
                break;

            case 3:
                GetBook04Item(itemtbl, value, type, sel, n);
                break;

            case 4:
                GetBook05Item(itemtbl, value, type, sel, n);
                break;

            case 5:
                GetBook06Item(itemtbl, value, type, sel, n);
                break;

            case 6:
                GetBook07Item(itemtbl, value, type, sel, n);
                break;

            case 7:
                GetBook08Item(itemtbl, value, type, sel, n);
                break;
            }
        }

        helpDisp = 1;

        n++;
        itemtbl++;
    }
}

BOOKITEM Book10Item[22] = {
    { 10, 1, 0 },  { 20, 1, 1 },  { 30, 1, 2 },  { 40, 1, 3 },  { 50, 1, 4 },  { 60, 1, 5 },  { 70, 1, 6 },  { 80, 1, 7 },  { 90, 1, 8 },  { 100, 1, 8 }, { 110, 1, 8 },
    { 120, 1, 8 }, { 130, 1, 8 }, { 140, 1, 8 }, { 150, 1, 8 }, { 160, 1, 8 }, { 170, 1, 8 }, { 180, 1, 8 }, { 190, 1, 8 }, { 200, 1, 8 }, { 210, 1, 8 }, { -1, -1, -1 },
};
BOOKITEM Book11Item[12] = {
    { 50000, 1, 0 },  { 100000, 1, 0 }, { 150000, 1, 0 }, { 200000, 1, 0 }, { 250000, 1, 0 }, { 300000, 1, 0 },
    { 350000, 1, 0 }, { 400000, 1, 0 }, { 450000, 1, 0 }, { 500000, 1, 0 }, { 600000, 1, 0 }, { -1, -1, -1 },
};
BOOKITEM Book20Item[21] = {
    { 50, 1, 0 },   { 100, 1, 0 },  { 150, 1, 0 },  { 200, 1, 0 },  { 300, 1, 0 },  { 400, 1, 0 },  { 450, 1, 0 },
    { 500, 1, 0 },  { 550, 1, 0 },  { 600, 1, 0 },  { 700, 1, 0 },  { 800, 1, 0 },  { 900, 1, 0 },  { 1000, 1, 0 },
    { 1100, 1, 0 }, { 1200, 1, 0 }, { 1400, 1, 0 }, { 1500, 1, 0 }, { 1600, 1, 0 }, { 1700, 1, 0 }, { -1, -1, -1 },
};
BOOKITEM Book21Item[9] = {
    { 5, 1, 0 }, { 10, 1, 0 }, { 15, 1, 0 }, { 20, 1, 0 }, { 25, 1, 0 }, { 30, 1, 0 }, { 35, 1, 0 }, { 40, 1, 0 }, { -1, -1, -1 },
};
BOOKITEM Book22Item[9] = {
    { 10, 1, 0 }, { 15, 1, 0 }, { 25, 1, 0 }, { 35, 1, 0 }, { 45, 1, 0 }, { 55, 1, 0 }, { 65, 1, 0 }, { 75, 1, 0 }, { -1, -1, -1 },
};
BOOKITEM Book30Item[7] = {
    { 20, 0, 786433 }, { 30, 0, 786434 }, { 40, 0, 786435 }, { 50, 0, 786436 }, { 60, 0, 786437 }, { 999999999, 0, 786456 }, { -1, -1, -1 },
};
BOOKITEM Book32Item[2] = {
    { 999999999, 0, 786456 },
    { -1, -1, -1 },
};
BOOKITEM Book31Item[12] = {
    { 5, 0, 786444 },  { 10, 0, 786445 }, { 15, 0, 786446 }, { 20, 0, 786447 }, { 25, 0, 786448 },        { 30, 0, 786449 },
    { 35, 0, 786444 }, { 40, 0, 786445 }, { 45, 0, 786446 }, { 50, 0, 786447 }, { 999999999, 0, 786457 }, { -1, -1, -1 },
};
BOOKITEM Book33Item[2] = {
    { 999999999, 0, 786457 },
    { -1, -1, -1 },
};
BOOKITEM Book40Item[8] = {
    { 40, 0, 786438 }, { 80, 0, 786439 }, { 120, 0, 786440 }, { 160, 0, 786441 }, { 200, 0, 786442 }, { 240, 0, 786443 }, { 280, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book41Item[2] = {
    { 999999999, 0, 786461 },
    { -1, -1, -1 },
};
BOOKITEM Book50Item[10] = {
    { 20000, 0, 786438 },  { 50000, 0, 786439 },  { 80000, 0, 786440 },  { 120000, 0, 786441 }, { 150000, 0, 786442 },
    { 200000, 0, 786443 }, { 250000, 0, 786460 }, { 300000, 0, 786460 }, { 350000, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book60Item[16] = {
    { 50, 0, 786438 },  { 150, 0, 786439 },  { 300, 0, 786440 },  { 400, 0, 786441 },  { 500, 0, 786442 },  { 600, 0, 786443 },  { 700, 0, 786460 },  { 800, 0, 786460 },
    { 900, 0, 786460 }, { 1000, 0, 786460 }, { 1100, 0, 786460 }, { 1200, 0, 786460 }, { 1300, 0, 786460 }, { 1400, 0, 786460 }, { 1500, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book61Item[16] = {
    { 50, 0, 786438 },  { 100, 0, 786439 }, { 200, 0, 786440 },  { 300, 0, 786441 },  { 400, 0, 786442 },  { 500, 0, 786443 },  { 600, 0, 786460 },  { 700, 0, 786460 },
    { 800, 0, 786460 }, { 900, 0, 786460 }, { 1000, 0, 786460 }, { 1100, 0, 786460 }, { 1200, 0, 786460 }, { 1300, 0, 786460 }, { 1400, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book62Item[10] = {
    { 5, 0, 786438 },  { 15, 0, 786439 }, { 25, 0, 786440 }, { 35, 0, 786441 }, { 45, 0, 786442 },
    { 55, 0, 786443 }, { 65, 0, 786460 }, { 75, 0, 786460 }, { 85, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book70Item[11] = {
    { 5, 0, 786438 },  { 10, 0, 786439 }, { 15, 0, 786440 }, { 20, 0, 786441 }, { 25, 0, 786442 }, { 30, 0, 786443 },
    { 40, 0, 786460 }, { 45, 0, 786460 }, { 50, 0, 786460 }, { 55, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book71Item[11] = {
    { 5, 0, 786438 },  { 10, 0, 786439 }, { 15, 0, 786440 }, { 20, 0, 786441 }, { 25, 0, 786442 }, { 30, 0, 786443 },
    { 40, 0, 786460 }, { 45, 0, 786460 }, { 50, 0, 786460 }, { 55, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book72Item[16] = {
    { 5, 0, 786438 },  { 10, 0, 786439 }, { 20, 0, 786440 },  { 30, 0, 786441 },  { 40, 0, 786442 },  { 50, 0, 786443 },  { 60, 0, 786460 },  { 70, 0, 786460 },
    { 80, 0, 786460 }, { 90, 0, 786460 }, { 100, 0, 786460 }, { 110, 0, 786460 }, { 120, 0, 786460 }, { 130, 0, 786460 }, { 140, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book80Item[2] = {
    { 999999999, 0, 786456 },
    { -1, -1, -1 },
};
BOOKITEM Book81Item[11] = {
    { 50, 0, 786438 },  { 70, 0, 786439 },  { 90, 0, 786440 },  { 110, 0, 786441 }, { 130, 0, 786442 }, { 150, 0, 786443 },
    { 170, 0, 786460 }, { 190, 0, 786460 }, { 210, 0, 786460 }, { 230, 0, 786460 }, { -1, -1, -1 },
};
BOOKITEM Book82Item[2] = {
    { 999999999, 0, 786438 },
    { -1, -1, -1 },
};

// Ryu Book I: areas visited, play time
void BOOK::Disp01()
{
    int x;
    int y;
    int num;
    int hour;
    int min;
    int sec;
    char s0[128];
    char s1[128];
    char s2[128];
    char s3[128];
    char time[128];
    char help[128];
    char str[128];
    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(s2, 0, 128);
    memset(s3, 0, 128);
    memset(time, 0, 128);
    memset(help, 0, 128);
    memset(str, 0, 128);



    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle1) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle1);


    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;


    num = saveData->GetAreaCount();







    checkValue[0] = CheckBookLimit(0, num);
    msg[1]->SetDrawPos(x, y);
    if (sel == 0) {
        curX = x;
        curY = y;
    }
    if (!countOver) {
        msg[1]->SetColor(7);
    }
    else {
        msg[1]->SetColor(18);
    }
    msg[1]->Disp(bookAreaMsg);






    msg[2]->SetDrawPos(x + ccKanjiStrWidth(bookAreaMsg, 0) + 14, y);

    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[2], 1);

    if (!countOver) {
        msg[2]->SetColor(7);
    }
    else {
        msg[2]->SetColor(18);
    }
    msg[2]->Disp(s1);


    msg[2]->kt = 0;


    if (helpDisp) {
        if (sel == 0) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp10.str[3] = help;
                DispBookHelp(this, &BookHelp10);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }





    if (sel == 1) {
        curX = x;
        curY = y + 20;
    }

    num = saveData->playTime / 60;
    hour = num / 3600;
    min = num % 3600 / 60;
    sec = num % 3600 % 60;
    if (sec == 60) {
        min++;
        sec = 0;
    }
    if (min == 60) {
        hour++;
        min = 0;
    }


    num = hour * 10000 + min * 100 + sec;














    checkValue[1] = CheckBookLimit(1, num);





    msg[3]->SetDrawPos(x, y + 20);
    if (!countOver) {
        msg[3]->SetColor(7);
    }
    else {
        msg[3]->SetColor(18);
    }
    msg[3]->Disp(bookTimeMsg);


    SetTimeStr3(s0, hour, min, sec);
    strcpy(time, (char*)s0);


    SetTimeStr(s0, hour, min, sec);
    strcpy(s1, (char*)s0);




    msg[4]->SetDrawPos(x + ccKanjiStrWidth(bookAreaMsg, 0) - 18, y + 20);
    SetKanjiType(msg[4], 1);

    if (!countOver) {
        msg[4]->SetColor(7);
    }
    else {
        msg[4]->SetColor(18);
    }
    msg[4]->Disp(time);


    msg[4]->kt = 0;


    if (helpDisp) {
        if (sel == 1) {
            if (!countOver) {




                strcpy(help, bookCnt3);
                strcat(help, s1);
                strcat(help, ".");

                BookHelp11.str[2] = help;
                DispBookHelp(this, &BookHelp11);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }
}

void BOOK::CheckItemGet01()
{

    if (wait == 1 || wait == 0) {
        GetBookItem(Book10Item, checkValue[0], type, 0);
        GetBookItem(Book11Item, checkValue[1], type, 1);
    }
}

void BOOK::PadControl01()
{

    if (!wait) {
        if (!msgDispFlag) {

            if (ccSys->pad[0].push & 0x4000) {
                if (!sel) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel++;
                }
            }
            else if (ccSys->pad[0].push & 0x1000) {
                if (sel == 1) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel--;
                }
            }
        }
    }
    else {
        wait -= PC_IsFixedTick();
    }
}

void BOOK::CheckItemGet02()
{
    if (wait == 1) {
        GetBookItem(Book20Item, checkValue[0], type, 0);
        GetBookItem(Book21Item, checkValue[1], type, 1);
        GetBookItem(Book22Item, checkValue[2], type, 2);
    }
}

void BOOK::PadControl02()
{

    if (!wait) {
        if (!msgDispFlag) {






            if (ccSys->pad[0].push & 0x4000) {
                if (sel != 2) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel++;
                }
            }
            else if (ccSys->pad[0].push & 0x1000) {
                if (sel) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel--;
                }
            }
        }
    }
    else {
        wait -= PC_IsFixedTick();
    }
}

void BOOK::CheckItemGet03()
{
    if (!isSubWinOpen) {
        if (wait == 1) {
            GetBookItem(Book30Item, checkValue[0], type, 1);
            GetBookItem(Book32Item, checkValue[2], type, 2);

            GetBookItem(Book31Item, checkValue[1], type, 0);
            GetBookItem(Book33Item, checkValue[3], type, 3);
        }
    }
}

static inline void ScrollTo(SCROLL_INFO* s, int target)
{
    if (s->allIndex == target) {
        return;
    }

    if (s->allIndex > target) {
        for (;;) {
            if (s->pageIndex) {
                s->pageIndex--;
                s->allIndex--;
            }
            else if (s->allIndex) {
                s->allIndex--;
                s->pageTop--;
            }

            if (s->allIndex == target) {
                return;
            }
        }
    }

    if (s->allIndex < target) {
        for (;;) {
            if (s->pageIndex != s->pageIndexNum - 1) {
                s->pageIndex++;
                s->allIndex++;
            }
            else if (s->allIndexNum - 1 != s->allIndex) {
                s->allIndex++;
                s->pageTop++;
            }

            if (s->allIndex == target) {
                return;
            }
        }
    }
}

static inline int NextChar(CHARINFO* data, int n)
{
    int i;

    if (n >= 67) {
        return -1;
    }

    for (i = n; i < 67; i++) {
        if (data[i].isFriend > 0) {
            return i;
        }
    }

    return -1;
}

static inline int PrevChar(CHARINFO* data, int n)
{
    int i;

    if (n < 0) {
        return -1;
    }

    for (i = n; i >= 0; i--) {
        if (data[i].isFriend > 0) {
            return i;
        }
    }

    return -1;
}

void BOOK::PadControl03()
{
    int i;

    if (!isSubWinOpen) {
        if (!wait) {
            if (!msgDispFlag) {

                if (sel != selMax) {






                    if (ccSys->pad[0].push & 0x4000) {
                        if (sel != selMax) {
                            keyWait = 2;
                            ccSeOn(0x11);
                            sel++;
                            if (sel == 2) {
                                i = NextChar(charData, scrollInfo.allIndex);
                                ScrollTo(&scrollInfo, i);
                            }
                        }
                    }
                    else if (ccSys->pad[0].push & 0x1000) {
                        if (sel) {
                            keyWait = 2;
                            ccSeOn(0x11);
                            sel--;
                        }
                    }
                }
                else {





                    if (ccSys->pad[0].push & saveData->assignPADok) {

                        BookOfs[type * 3 + 1] = 19;

                        ccSeOn(0x10);
                        isSubWinOpen = 1;
                        keyWait = 0;
                    }

                    if (ccSys->pad[0].repeat & 0x4000) {
                        i = NextChar(charData, scrollInfo.allIndex + 1);
                        keyWait = 2;
                        ccSeOn(0x11);
                        if (i != -1) {
                            ScrollTo(&scrollInfo, i);
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        i = PrevChar(charData, scrollInfo.allIndex - 1);
                        ccSeOn(0x11);
                        if (i != -1) {
                            ScrollTo(&scrollInfo, i);
                            keyWait = 2;
                            return;
                        }
                        ScrollTo(&scrollInfo, 0);
                        sel--;
                    }
                }
            }
        }
        else {
            wait -= PC_IsFixedTick();
        }
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {




        BookOfs[type * 3 + 1] = 19;

        ccSeOn(0x13);

        cancelFlag = 1;

        isSubWinOpen = 0;
        keyWait = 0;
    }
}

void BOOK::CheckItemGet04()
{
    if (!isSubWinOpen) {
        if (wait == 1) {
            GetBookItem(Book40Item, checkValue[0], type, 0);
            GetBookItem(Book41Item, checkValue[1], type, 1);
        }
    }
}

static inline int NextEnemy(ENEMYINFO* data, int n)
{
    int i;

    if (n >= 304) {
        return -1;
    }

    for (i = n; i < 304; i++) {
        if (data[i].killCnt > 0) {
            return i;
        }
    }

    return -1;
}

static inline int PrevEnemy(ENEMYINFO* data, int n)
{
    int i;

    if (n < 0) {
        return -1;
    }

    for (i = n; i >= 0; i--) {
        if (data[i].killCnt > 0) {
            return i;
        }
    }

    return -1;
}

void BOOK::PadControl04()
{
    int i;


    if (!isSubWinOpen) {
        if (!wait) {
            if (!msgDispFlag) {

                if (sel != selMax) {

                    if (keyWait) {
                        keyWait -= PC_IsFixedTick();
                        return;
                    }

                    if (ccSys->pad[0].direct & 0x4000) {
                        if (sel != selMax) {
                            keyWait = 2;
                            ccSeOn(0x11);
                            sel++;
                            if (sel == 1) {
                                i = NextEnemy(enemyData, scrollInfo.allIndex);
                                if (i == -1) {
                                    sel--;
                                    return;
                                }
                                ScrollTo(&scrollInfo, i);
                            }
                        }
                    }
                    else if (ccSys->pad[0].direct & 0x1000) {
                        if (sel) {
                            keyWait = 2;
                            ccSeOn(0x11);
                            sel--;
                        }
                    }
                }
                else {





                    if (ccSys->pad[0].push & saveData->assignPADok) {

                        ccSeOn(0x10);
                        isSubWinOpen = 1;
                        keyWait = 0;
                    }

                    if (ccSys->pad[0].repeat & 0x4000) {
                        i = NextEnemy(enemyData, scrollInfo.allIndex + 1);
                        keyWait = 2;
                        ccSeOn(0x11);
                        if (i != -1) {
                            ScrollTo(&scrollInfo, i);
                        }
                    }
                    else if (ccSys->pad[0].repeat & 0x1000) {
                        i = PrevEnemy(enemyData, scrollInfo.allIndex - 1);
                        ccSeOn(0x11);
                        if (i != -1) {
                            ScrollTo(&scrollInfo, i);
                            keyWait = 2;
                            return;
                        }
                        ScrollTo(&scrollInfo, 0);
                        sel--;
                    }
                }
            }
        }
        else {
            wait -= PC_IsFixedTick();
        }
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        ccSeOn(0x13);

        cancelFlag = 1;
        isSubWinOpen = 0;
        keyWait = 0;
    }
}

// Party characters only (first 17)
static inline int NextFriend(CHARINFO* data, int n)
{
    int i;

    if (n >= 18) {
        return -1;
    }

    for (i = n; i < 17; i++) {
        if (data[i].isFriend > 0) {
            return i;
        }
    }

    return -1;
}

void BOOK::PadControl05()
{
    int i;

    if (!wait) {
        if (!msgDispFlag) {

            if (sel != selMax) {

                if (keyWait) {
                    keyWait -= PC_IsFixedTick();
                    return;
                }

                if (ccSys->pad[0].direct & 0x4000) {
                    if (sel != selMax) {
                        keyWait = 2;
                        ccSeOn(0x11);
                        sel++;

                        if (sel == 1) {
                            i = NextFriend(charData, scrollInfo.allIndex);
                            if (i == -1) {
                                sel--;
                                return;
                            }
                            ScrollTo(&scrollInfo, i);
                        }
                    }
                }
                else if (ccSys->pad[0].direct & 0x1000) {
                    if (sel) {
                        keyWait = 2;
                        ccSeOn(0x11);
                        sel--;
                    }
                }
            }






            else if (ccSys->pad[0].repeat & 0x4000) {
                i = NextFriend(charData, scrollInfo.allIndex + 1);
                keyWait = 2;
                ccSeOn(0x11);
                if (i != -1) {
                    ScrollTo(&scrollInfo, i);
                }
            }
            else if (ccSys->pad[0].repeat & 0x1000) {
                i = PrevChar(charData, scrollInfo.allIndex - 1);
                ccSeOn(0x11);
                if (i != -1) {
                    ScrollTo(&scrollInfo, i);
                    keyWait = 2;
                    return;
                }
                ScrollTo(&scrollInfo, 0);
                sel--;
            }
        }
    }
    else {
        wait -= PC_IsFixedTick();
    }
}

void BOOK::CheckItemGet05()
{
    if (wait == 1) {
        GetBookItem(Book50Item, checkValue[0], type, 0);
    }
}

void BOOK::CheckItemGet06()
{
    if (wait == 1) {
        GetBookItem(Book60Item, checkValue[0], type, 0);
        GetBookItem(Book61Item, checkValue[1], type, 1);
        GetBookItem(Book62Item, checkValue[2], type, 2);
    }
}

void BOOK::PadControl06()
{

    if (!wait) {
        if (!msgDispFlag) {






            if (ccSys->pad[0].push & 0x4000) {
                if (sel != 2) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel++;
                }
            }
            else if (ccSys->pad[0].push & 0x1000) {
                if (sel) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel--;
                }
            }
        }
    }
    else {
        wait -= PC_IsFixedTick();
    }
}

void BOOK::CheckItemGet07()
{
    if (wait == 1) {
        GetBookItem(Book70Item, checkValue[0], type, 0);
        GetBookItem(Book71Item, checkValue[1], type, 1);
        GetBookItem(Book72Item, checkValue[2], type, 2);
    }
}

void BOOK::CheckItemGet08()
{
    if (wait == 1) {
        if (isSubWinOpen) {
            if (isSubWinOpen == 1) {
                GetBookItem(Book80Item, checkValue[0], type, 0);
            }
            else {




                GetBookItem(Book81Item, checkValue[0], type, 1);

                GetBookItem(Book82Item, checkValue[1], type, 2);
            }
        }
    }
}

void BOOK::PadControl07()
{

    if (!wait) {
        if (!msgDispFlag) {






            if (ccSys->pad[0].push & 0x4000) {
                if (sel != 2) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel++;
                }
            }
            else if (ccSys->pad[0].push & 0x1000) {
                if (sel) {
                    keyWait = 2;
                    ccSeOn(0x11);
                    sel--;
                }
            }
        }
    }
    else {
        wait -= PC_IsFixedTick();
    }
}

static inline int NextFood(int n)
{
    int i;

    if (n >= 16) {
        return -1;
    }

    for (i = n; i < 16; i++) {
        if (saveData->pucciFoodCount[i] > 0) {
            return i;
        }
    }

    return -1;
}

static inline int PrevFood(int n)
{
    int i;

    if (n < 0) {
        return -1;
    }

    for (i = n; i >= 0; i--) {
        if (saveData->pucciFoodCount[i] > 0) {
            return i;
        }
    }

    return -1;
}

void BOOK::PadControl08()
{
    int i;



    switch (isSubWinOpen) {
    case 0:

        if (!wait) {
            if (ccSys->pad[0].push & 0x4000) {
                if (sel != 1) {
                    ccSeOn(0x11);
                    sel++;
                }
            }
            else if (ccSys->pad[0].push & 0x1000) {
                if (sel) {
                    ccSeOn(0x11);
                    sel--;
                }
            }
            if (ccSys->pad[0].push & saveData->assignPADok) {
                if (!sel) {
                    ccSeOn(0x10);
                    BookOfs[type * 3] = 40;
                    BookOfs[type * 3 + 1] = 17;
                    BookOfs[type * 3 + 2] = 13;
                    isSubWinOpen = 1;
                    wait = 15;
                }
                else {
                    sel = 0;
                    win->InitCursol(0);
                    InitScroll(&scrollInfo, 8, 16);

                    ccSeOn(0x10);
                    BookOfs[type * 3] = 40;
                    BookOfs[type * 3 + 1] = 17;
                    BookOfs[type * 3 + 2] = 12;
                    isSubWinOpen = 2;
                    wait = 15;
                }
            }
        }
        else {
            wait -= PC_IsFixedTick();
        }
        break;
    case 1:
        if (!wait) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                sel = 0;
                win->InitCursol(0);
                ccSeOn(0x13);
                BookOfs[type * 3] = 80;
                BookOfs[type * 3 + 1] = 12;
                BookOfs[type * 3 + 2] = 4;
                isSubWinOpen = 0;

                cancelFlag = 1;
                keyWait = 0;
            }
        }
        else {
            wait -= PC_IsFixedTick();
        }
        break;
    case 2:

        if (!wait) {

            if (!sel) {






                if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    sel = 0;
                    win->InitCursol(0);
                    ccSeOn(0x13);
                    BookOfs[type * 3] = 80;
                    BookOfs[type * 3 + 1] = 12;
                    BookOfs[type * 3 + 2] = 4;
                    isSubWinOpen = 0;
                    cancelFlag = 1;
                    keyWait = 0;
                    return;
                }
                if (ccSys->pad[0].repeat & 0x4000) {
                    if (sel != 1) {
                        keyWait = 2;
                        ccSeOn(0x11);
                        sel++;

                        if (sel == 1) {
                            i = NextFood(scrollInfo.allIndex);
                            if (i == -1) {
                                sel--;
                                return;
                            }
                            ScrollTo(&scrollInfo, i);
                        }
                    }
                }
                else if (ccSys->pad[0].direct & 0x1000) {
                    if (sel) {
                        keyWait = 2;
                        ccSeOn(0x11);
                        sel--;
                    }
                }
            }
            else {



                if (ccSys->pad[0].push & saveData->assignPADcancel) {
                    sel = 1;
                    ccSeOn(0x13);
                    BookOfs[type * 3] = 80;
                    BookOfs[type * 3 + 1] = 12;
                    BookOfs[type * 3 + 2] = 4;
                    isSubWinOpen = 0;
                    win->InitCursol(0);

                    cancelFlag = 1;
                    keyWait = 0;
                    return;
                }
                if (ccSys->pad[0].repeat & 0x4000) {
                    i = NextFood(scrollInfo.allIndex + 1);
                    keyWait = 2;
                    ccSeOn(0x11);
                    if (i != -1) {
                        ScrollTo(&scrollInfo, i);
                    }
                }
                else if (ccSys->pad[0].repeat & 0x1000) {
                    i = PrevFood(scrollInfo.allIndex - 1);
                    ccSeOn(0x11);
                    if (i != -1) {
                        ScrollTo(&scrollInfo, i);
                        keyWait = 2;
                        return;
                    }
                    keyWait = 2;
                    ScrollTo(&scrollInfo, 0);
                    sel--;
                }
            }
        }
        else {
            wait -= PC_IsFixedTick();
        }
        break;
    }
}

// Ryu Book II: magic portal counts
void BOOK::Disp02()
{
    int x;
    int y;
    int num;
    char s0[128];
    char s1[128];
    char help[128];
    char str[128];

    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(help, 0, 128);
    memset(str, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle2) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle2);


    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;
    if (sel == 0) {
        curX = x;
        curY = y;
    }

    num = saveData->GetCircleCount();







    checkValue[0] = CheckBookLimit(0, num);

    msg[1]->SetDrawPos(x, y);
    if (countOver) {
        msg[1]->SetColor(18);
    }
    else {
        msg[1]->SetColor(7);
    }
    msg[1]->Disp(bookMagicCircleMsg);




    msg[2]->SetDrawPos(x + ccKanjiStrWidth(bookMagicCircleAllOpenMsg2, 0) + 28, y);

    if (countOver) {
        msg[1]->SetColor(18);
    }
    else {
        msg[1]->SetColor(7);
    }
    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[2], 1);

    if (countOver) {
        msg[2]->SetColor(18);
    }
    msg[2]->Disp(s1);


    msg[2]->kt = 0;


    if (helpDisp) {
        if (sel == 0) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp20.str[3] = help;
                DispBookHelp(this, &BookHelp20);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }





    if (sel == 1) {
        curX = x;
        curY = y + 20;
    }
    num = saveData->circleCompleteFieldCount;







    checkValue[1] = CheckBookLimit(1, num);

    msg[3]->SetDrawPos(x, y + 20);
    if (countOver) {
        msg[3]->SetColor(18);
    }
    else {
        msg[3]->SetColor(7);
    }
    msg[3]->Disp(bookMagicCircleAllOpenMsg);




    msg[4]->SetDrawPos(x + ccKanjiStrWidth(bookMagicCircleAllOpenMsg2, 0) + 28, y + 20);



    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[4], 1);

    if (countOver) {
        msg[4]->SetColor(18);
    }
    else {
        msg[4]->SetColor(7);
    }
    msg[4]->Disp(s1);


    msg[4]->kt = 0;


    if (helpDisp) {
        if (sel == 1) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp21.str[3] = help;
                DispBookHelp(this, &BookHelp21);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }





    if (sel == 2) {
        curX = x;
        curY = y + 40;
    }
    num = saveData->circleCompleteDungeonCount;







    checkValue[2] = CheckBookLimit(2, num);

    msg[5]->SetDrawPos(x, y + 40);
    if (countOver) {
        msg[5]->SetColor(18);
    }
    else {
        msg[5]->SetColor(7);
    }
    msg[5]->Disp(bookMagicCircleAllOpenMsg2);




    msg[6]->SetDrawPos(x + ccKanjiStrWidth(bookMagicCircleAllOpenMsg2, 0) + 28, y + 40);



    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[6], 1);

    if (countOver) {
        msg[6]->SetColor(18);
    }
    else {
        msg[6]->SetColor(7);
    }
    msg[6]->Disp(s1);


    msg[6]->kt = 0;


    if (helpDisp) {
        if (sel == 2) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp22.str[3] = help;
                DispBookHelp(this, &BookHelp22);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }
}

static inline int CountChar(CHARINFO* data)
{
    int i;
    int n;

    n = 0;
    for (i = 0; i < 67; i++) {
        if (data->isFriend != -1) {
            n++;
        }

        data++;
    }

    return n;
}

// 999999999 marks a complete list
static inline int CharComplete(CHARINFO* data)
{
    int i;

    for (i = 0; i < 67; i++) {
        if (data->isFriend == -1) {
            return 0;
        }

        data++;
    }

    return 999999999;
}

static inline int TradeComplete(CHARINFO* data)
{
    int i;

    if (CharComplete(data) != 999999999) {
        return 0;
    }

    for (i = 0; i < 67; i++) {
        if (data->tradeNum <= 0) {
            return 0;
        }

        data++;
    }

    return 999999999;
}

static inline int ListX(int type)
{
    return BOOK_WIN_X(type) + 28;
}

static inline int ListY(int type)
{
    return BookOfs[type * 3] + 50;
}

static inline ccKanji** ListMessages(BOOK* book)
{
    return book->msg;
}

ccMsgData BookHelp30 = { 0x100, 0 };

// Ryu Book III: characters, trade counts; sub-window lists items
void BOOK::Disp03()
{
    int i;
    int x;
    int y;
    int num;
    int tradeNum;
    int charNum;
    char s0[128];
    char s1[128];
    char help[128];

    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(help, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle3) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle3);


    x = ListX(type);

    y = ListY(type);

    if (!isSubWinOpen) {

        y += 60;

        tradeNum = 0;
        for (i = 0; i < 67; i++) {
            tradeNum += charData[i].tradeNum;
        }

        for (i = 0; i < scrollInfo.pageIndexNum; i++) {

            ccKanji*& message = ListMessages(this)[i];
            message->SetDrawPos(x, y); // FAKEMATCH: keeps the slot across draw calls
            message->SetColor(7);
            if (charData[i + scrollInfo.pageTop].isFriend == -1) {
                message->SetColor(16);
            }

            if (sel == 2 && scrollInfo.allIndex == i + scrollInfo.pageTop) {
                curX = x;
                curY = y;
            }

















            sprintf(s0, "     %s", charData[i + scrollInfo.pageTop].name);
            strcpy(s1, (char*)s0);
            message->Disp(s1);


            msg[i + scrollInfo.pageIndexNum]->SetDrawPos(x, y);
            msg[i + scrollInfo.pageIndexNum]->SetColor(7);
            if (charData[i + scrollInfo.pageTop].isFriend == -1) {
                msg[i + scrollInfo.pageIndexNum]->SetColor(16);
            }

            sprintf(s0, "%.2d:                       %2d", i + scrollInfo.pageTop + 1, charData[i + scrollInfo.pageTop].tradeNum);
            strcpy(s1, (char*)s0);
            SetKanjiType(msg[i + scrollInfo.pageIndexNum], 1);
            msg[i + scrollInfo.pageIndexNum]->Disp(s1);
            msg[i + scrollInfo.pageIndexNum]->kt = 0;

            y += 20;
        }

        now = scrollInfo.allIndex;


        charNum = CountChar(charData);







        checkValue[0] = CheckBookLimit(0, charNum);

        y = ListY(type);
        if (sel == 0) {
            curX = x;
            curY = y;
        }
        msg[scrollInfo.pageIndexNum * 2]->SetDrawPos(x, y);
        if (countOver) {
            msg[scrollInfo.pageIndexNum * 2]->SetColor(18);
        }
        else {
            msg[scrollInfo.pageIndexNum * 2]->SetColor(7);
        }
        msg[scrollInfo.pageIndexNum * 2]->Disp(bookCharList);
        num = 0;


        msg[scrollInfo.pageIndexNum * 2 + 1]->SetDrawPos(x + ccKanjiStrWidth(bookTradeTotal, 0) + num, y);

        if (countOver) {
            msg[scrollInfo.pageIndexNum * 2 + 1]->SetColor(18);
        }
        else {
            msg[scrollInfo.pageIndexNum * 2 + 1]->SetColor(7);
        }
        itoa(s0, charNum);



        strcat(s0, "/67");
        SetKanjiType(msg[scrollInfo.pageIndexNum * 2 + 1], 1);

        strcpy(s1, (char*)s0);
        msg[scrollInfo.pageIndexNum * 2 + 1]->Disp(s1);


        msg[scrollInfo.pageIndexNum * 2 + 1]->kt = 0;

        if (helpDisp) {
            if (sel == 0) {
                if (!countOver) {
                    sprintf(s0, "%s%d%s", bookCharMsg0, charNum, bookCharMsg1);
                    strcpy(help, (char*)s0);
                    BookHelp30.str[1] = help;
                    BookHelp30.str[2] = 0;
                    BookHelp30.str[3] = 0;
                    DispBookHelp(this, &BookHelp30);
                }
                else if (!wait) {



                    BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                    DispBookHelp(this, &BookCounterStopHelpMsg);
                }
            }
        }

        if (!countOver) {

            if (volumeNum == 4) {
                if (CharComplete(charData) == 999999999) {
                    checkValue[2] = 999999999;
                }
            }
        }


        if (sel == 1) {
            curX = x;
            curY = y + 20;
        }








        checkValue[1] = CheckBookLimit(1, tradeNum);
        if (!countOver) {

            if (volumeNum == 4) {
                if (TradeComplete(charData) == 999999999) {
                    checkValue[3] = 999999999;
                }
            }
        }


        msg[scrollInfo.pageIndexNum * 2 + 2]->SetDrawPos(x, y + 20);
        if (countOver) {
            msg[scrollInfo.pageIndexNum * 2 + 2]->SetColor(18);
        }
        else {
            msg[scrollInfo.pageIndexNum * 2 + 2]->SetColor(7);
        }
        msg[scrollInfo.pageIndexNum * 2 + 2]->Disp(bookTradeTotal);



        msg[scrollInfo.pageIndexNum * 2 + 3]->SetDrawPos(x + ccKanjiStrWidth(bookTradeTotal, 0) + 24, y + 20);

        if (countOver) {
            msg[scrollInfo.pageIndexNum * 2 + 3]->SetColor(18);
        }
        else {
            msg[scrollInfo.pageIndexNum * 2 + 3]->SetColor(7);
        }
        sprintf(s0, "%4d", tradeNum);



        SetKanjiType(msg[scrollInfo.pageIndexNum * 2 + 3], 1);

        strcpy(s1, (char*)s0);
        msg[scrollInfo.pageIndexNum * 2 + 3]->Disp(s1);


        msg[scrollInfo.pageIndexNum * 2 + 3]->kt = 0;


        if (helpDisp) {
            if (sel == 1) {
                if (!countOver) {
                    sprintf(s0, "%s%d%s", bookTradeMsg0, tradeNum, bookTradeMsg1);
                    strcpy(help, (char*)s0);
                    BookHelp30.str[1] = help;
                    BookHelp30.str[2] = 0;
                    BookHelp30.str[3] = 0;
                    DispBookHelp(this, &BookHelp30);
                }
                else if (!wait) {



                    BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                    DispBookHelp(this, &BookCounterStopHelpMsg);
                }
            }
        }



        charNum = charData[now].tradeNum;
        if (helpDisp) {
            if (sel == 2) {
                itoa_ns(s0, charNum);
                strcpy(s1, (char*)s0);








                strcpy(help, bookTradeMsg2);
                strcat(help, s1);
                strcat(help, bookTradeMsg3);
                strcat(help, charData[now].name);
                strcat(help, ".");
                BookHelp30.str[1] = help;
                BookHelp30.str[2] = bookCharMsg2;
                BookHelp30.str[3] = 0;

                if (!msgDispFlag) {
                    ccMsg->DispMsg(&BookHelp30, 0);




                    button->SetPos(61.0f, 396.0f);
                    button->DispButton(3);
                }
            }
        }






        win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 90);
        win->DispLineH(13);
    }
    else {








        msg[1]->SetDrawPos(x, y);
        msg[1]->SetColor(7);
        msg[1]->Disp(charData[now].name);

        if (charData[now].isOnline > 0) {



            msg[2]->SetDrawPos(x + 196, y);

            msg[2]->SetColor(2);
            msg[2]->Disp(bookOnLine);
        }



        x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTradeItem) / 2 * 14) / 2;
        msg[3]->SetDrawPos(x, y + 20);

        msg[3]->SetColor(17);
        msg[3]->Disp(bookTradeItem);
        y += 40;


        x = BOOK_WIN_X(type) + 28;
        for (i = 0; i < 8; i++) {
            msg[i + 4]->SetDrawPos(x, y);
            msg[i + 4]->SetColor(7);
            if (charData[now].item[i].id != -1) {
                msg[i + 4]->Disp(ccGetItemName(&charData[now].item[i]));
            }

            msg[i + 12]->SetDrawPos(x + 140, y);
            msg[i + 12]->SetColor(7);
            if (charData[now].item[i + 8].id != -1) {
                msg[i + 12]->Disp(ccGetItemName(&charData[now].item[i + 8]));
            }

            y += 20;
        }

        BookHelp30.str[1] = bookBackMsg;
        BookHelp30.str[2] = 0;
        BookHelp30.str[3] = 0;
        ccMsg->DispMsg(&BookHelp30, 0);
        button->SetPos(61.0f, 372.0f);



        button->DispButton(0);
    }
}

static inline int CountEnemy(ENEMYINFO* data)
{
    int i;
    int n;

    n = 0;
    for (i = 0; i < 303; i++) {
        if (data->killCnt) {
            n++;
        }

        data++;
    }

    return n;
}

static inline int EnemyComplete(ENEMYINFO* data)
{
    int i;

    for (i = 0; i < 303; i++) {
        if (!data->killCnt) {
            return 0;
        }

        data++;
    }

    return 999999999;
}

ccMsgData BookHelp40 = { 0x100, 0 };

// Ryu Book IV: monsters, kill counts; sub-window shows one monster
void BOOK::Disp04()
{
    int i;
    int x;
    int y;
    int num;
    int id;
    int category;
    int enemyNum;
    int killNum;
    int hp;
    int sp;
    char s0[128];
    char s1[128];
    char help[128];
    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(help, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle4) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle4);


    x = ListX(type);

    y = ListY(type);


    if (!isSubWinOpen) {


        y += 40;

        for (i = 1; i < scrollInfo.pageIndexNum + 1; i++) {


            ccKanji*& message = ListMessages(this)[i];
            message->SetDrawPos(x, y); // FAKEMATCH: keeps the slot across draw calls
            message->SetColor(7);
            if (!enemyData[i + scrollInfo.pageTop - 1].killCnt) {
                message->SetColor(16);
            }


            if (sel == 1 && scrollInfo.allIndex == i - 1 + scrollInfo.pageTop) {
                curX = x;
                curY = y;
            }



















            sprintf(s0, "      %s", enemyData[i + scrollInfo.pageTop - 1].name);
            message->Disp(s0);


            msg[i + scrollInfo.pageIndexNum]->SetDrawPos(x, y);
            msg[i + scrollInfo.pageIndexNum]->SetColor(7);
            if (!enemyData[i + scrollInfo.pageTop - 1].killCnt) {
                msg[i + scrollInfo.pageIndexNum]->SetColor(16);
            }

            sprintf(s0, "%.3d:                      %2d", i + scrollInfo.pageTop, enemyData[i + scrollInfo.pageTop - 1].killCnt);
            strcpy(s1, (char*)s0);
            SetKanjiType(msg[i + scrollInfo.pageIndexNum], 1);
            msg[i + scrollInfo.pageIndexNum]->Disp(s1);
            msg[i + scrollInfo.pageIndexNum]->kt = 0;

            y += 20;
        }
        now = scrollInfo.allIndex;


        enemyNum = CountEnemy(enemyData);







        checkValue[0] = CheckBookLimit(0, enemyNum);

        y = ListY(type);


        killNum = EnemyComplete(enemyData);
        checkValue[1] = EnemyComplete(enemyData);

        msg[0]->SetDrawPos(x, y);
        if (!countOver) {
            msg[0]->SetColor(7);
        }
        else {
            msg[0]->SetColor(18);
        }





        sprintf(s0, "%s       %4d/%d", bookEnemyList, enemyNum, 303);
        strcpy(s1, (char*)s0);
        SetKanjiType(msg[0], 1);
        msg[0]->Disp(s1);
        msg[0]->kt = 0;

        if (sel == 0) {
            curX = x;
            curY = y;
        }


        if (helpDisp) {
            if (sel == 0) {
                if (!countOver) {






                    sprintf(s0, "%s%d%s", bookEnemyListMsg0, enemyNum, bookEnemyListMsg1);
                    strcpy(help, (char*)s0);
                    BookHelp40.str[1] = help;
                    BookHelp40.str[2] = bookEnemyListMsg2;

                    BookHelp40.str[3] = 0;
                    DispBookHelp(this, &BookHelp40);
                }
                else if (!wait) {



                    BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                    DispBookHelp(this, &BookCounterStopHelpMsg);
                }
            }
        }



        if (helpDisp) {
            if (sel != 0) {
                num = enemyData[now].killCnt;
                itoa_ns(s0, num);
                strcpy(s1, (char*)s0);












                strcpy(help, bookEnemySlainMsg0);
                strcat(help, enemyData[now].name);
                strcat(help, " ");
                strcat(help, s1);
                strcat(help, bookEnemySlainMsg1);
                BookHelp40.str[1] = help;
                BookHelp40.str[2] = bookCharMsg2;
                BookHelp40.str[3] = 0;

                ccMsg->DispMsg(&BookHelp40, 0);
                button->SetPos(61.0f, 396.0f);
                button->DispButton(3);
            }
        }



        win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 70);
        win->DispLineH(13);
    }
    else {







        msg[1]->SetDrawPos(x + 42, y);
        msg[1]->SetColor(7);
        strcpy(s0, bookEnemyName);
        strcat(s0, enemyData[now].name);
        msg[1]->Disp(s0);





        msg[2]->SetDrawPos(x, y + 40);
        msg[2]->SetColor(7);
        msg[2]->Disp(bookEnemyData);


        msg[3]->SetDrawPos(x, y + 60);
        msg[3]->SetColor(7);
        msg[3]->Disp(bookEnemyLevel);
        msg[4]->SetDrawPos(x + 56, y + 60);
        msg[4]->SetColor(7);
        itoa(s0, enemyTbl[now].param.base.level);
        strcpy(s1, (char*)s0);
        msg[4]->Disp(s1);


        msg[5]->SetDrawPos(x, y + 80);
        msg[5]->SetColor(7);
        msg[5]->Disp(bookEnemyHP);
        msg[6]->SetDrawPos(x + 56, y + 80);
        msg[6]->SetColor(7);
        hp = enemyTbl[now].param.maxHP;

        if (hp > 9999) { // Five-digit HP uses substitute glyphs
            memset(s0, 0, 128);
            hp %= 10000;
            s0[0] = cheatHpStr[hp / 1000];
            hp %= 1000;
            s0[1] = cheatHpStr[hp / 100];
            hp %= 100;
            s0[2] = cheatHpStr[hp / 10];
            hp %= 10;
            s0[3] = cheatHpStr[hp];
            s0[4] = 0;

            strcpy(s1, (char*)s0);
        }
        else {
            itoa(s0, hp);
            strcpy(s1, (char*)s0);
        }
        msg[6]->Disp(s1);


        msg[7]->SetDrawPos(x, y + 100);
        msg[7]->SetColor(7);
        msg[7]->Disp(bookEnemySP);
        msg[8]->SetDrawPos(x + 56, y + 100);
        msg[8]->SetColor(7);

        sp = enemyTbl[now].param.maxSP; // Retail: empty five-digit case; value formatted twice
        if (sp > 9999) { // FAKEMATCH
            num = sp;
        }
        itoa(s0, sp);
        itoa(s0, sp);
        strcpy(s1, (char*)s0);
        msg[8]->Disp(s1);




        msg[9]->SetDrawPos(x, y + 140);
        msg[9]->SetColor(7);
        msg[9]->Disp(bookEnemySKILL);


        msg[10]->SetDrawPos(x, y + 160);
        msg[10]->SetColor(7);
        if (enemyTbl[now].skill.mag0) {
            msg[10]->Disp(skillTbl[enemyTbl[now].skill.mag0].name);
        }
        else {
            msg[10]->Disp(bookNothing);
        }

        msg[11]->SetDrawPos(x, y + 180);
        msg[11]->SetColor(7);
        if (enemyTbl[now].skill.mag1) {
            msg[11]->Disp(skillTbl[enemyTbl[now].skill.mag1].name);
        }


        x = ListX(type);

        y = ListY(type);






        msg[12]->SetDrawPos(x + 126, y + 40);
        msg[12]->SetColor(7);
        msg[12]->Disp(bookEnemyItem);
        y += 60;

        for (i = 0; i < 3; i++) {
            msg[i + 13]->SetDrawPos(x + 126, y);
            msg[i + 13]->SetColor(7);
            if (enemyTbl[now].param.item[i]) {
                id = enemyTbl[now].param.item[i] & 0xFFFF;
                category = enemyTbl[now].param.item[i] & 0xFFFF0000;

                msg[i + 13]->Disp(ccGetItemName(category >> 16, id));
            }
            else if (i == 0) {
                msg[i + 13]->Disp(bookNothing);
            }

            y += 20;
        }


        win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 70);
        win->DispLineH(14);

        win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 170);
        win->DispLineH(6);

        win->SetDrawPos(BOOK_WIN_X(type) + 140, BookOfs[type * 3] + 77);
        win->DispLineV(7);


        x = BOOK_WIN_X(type) + 35;
        y = BookOfs[type * 3] + 250;
        msg[16]->SetDrawPos(x, y);
        msg[16]->SetColor(18);
        if (enemyTbl[now].param.maxPP == -1) {
            msg[16]->Disp(bookEnemyWeak0);
        }
        else if (enemyTbl[now].param.pDefPP < enemyTbl[now].param.mDefPP) {
            msg[16]->Disp(bookEnemyWeak1);
        }
        else {
            msg[16]->Disp(bookEnemyWeak2);
        }

        BookHelp40.str[1] = bookEnemyEncountMsg0;
        {
            WORDPARAM* wordparam;


            short* id = saveData->GetEnemyKillArea(now);


            strcpy(s0, "#B");

            strcat(s0, bookServer[id[0]]);
















            strcat(s0, " ");

            wordparam = worldman->GetWordParamPtr(id[1]);
            strcat(s0, wordparam->word);
            strcat(s0, " ");

            wordparam = worldman->GetWordParamPtr(id[2]);
            strcat(s0, wordparam->word);
            strcat(s0, " ");

            wordparam = worldman->GetWordParamPtr(id[3]);
            strcat(s0, wordparam->word);

            strcat(s0, "#W");
        }
        BookHelp40.str[1] = bookEnemyEncountMsg0;
        BookHelp40.str[2] = s0;

        BookHelp40.str[3] = bookBackMsg;
        ccMsg->DispMsg(&BookHelp40, 0);






        button->SetPos(71.0f, 416.0f);
        button->DispButton(0);
    }
}

// Ryu Book V: gifts given to each party member
void BOOK::Disp05()
{
    int i;
    int x;
    int y;
    int num;
    int hour;
    int min;
    int sec;
    int money;
    char s0[128];
    char s1[128];
    char s2[128];
    char s3[128];
    char s4[128];
    char time[128];
    money = 0;







    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(s2, 0, 128);
    memset(s3, 0, 128);
    memset(s4, 0, 128);
    memset(time, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle5) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle5);

    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;


    y += 40;
    for (i = 1; i < scrollInfo.pageIndexNum + 1; i++) {
        x = BOOK_WIN_X(type) + 28;

        if (sel == 1 && scrollInfo.allIndex == i - 1 + scrollInfo.pageTop) {
            now = scrollInfo.allIndex;
            curX = x;
            curY = y;
        }



















        msg[i + 1]->SetDrawPos(x, y);

        msg[i + 1]->SetColor(7);
        if (charData[i + scrollInfo.pageTop - 1].isFriend == -1) {
            msg[i + 1]->SetColor(0);
        }

        msg[i + 1]->Disp(charData[i + scrollInfo.pageTop - 1].name);




        msg[i + scrollInfo.pageIndexNum + 1]->SetDrawPos(x + 154, y);
        sprintf(s0, "%7d", charData[i + scrollInfo.pageTop - 1].present);
        strcpy(s1, (char*)s0);
        strcat(s1, bookGP);
        msg[i + scrollInfo.pageIndexNum + 1]->SetColor(7);
        if (charData[i + scrollInfo.pageTop - 1].isFriend == -1) {
            msg[i + scrollInfo.pageIndexNum + 1]->SetColor(0);
        }

        SetKanjiType(msg[i + scrollInfo.pageIndexNum + 1], 1);
        msg[i + scrollInfo.pageIndexNum + 1]->Disp(s1);
        msg[i + scrollInfo.pageIndexNum + 1]->kt = 0;


        y += 20;
    }


    for (i = 0; i < 17; i++) {
        money += charData[i].present;
    }

    x = BOOK_WIN_X(type) + 28;
    y = BookOfs[type * 3] + 50;
    if (sel == 0) {
        curX = x;
        curY = y;
    }








    checkValue[0] = CheckBookLimit(0, money);

    msg[0]->SetDrawPos(x, y);








    if (!countOver) {
        msg[0]->SetColor(7);
        msg[1]->SetColor(7);
    }
    else {
        msg[0]->SetColor(18);
        msg[1]->SetColor(18);
    }
    msg[0]->Disp(bookPresentTotal);
    sprintf(s0, "%9d%s", money, bookGP);
    msg[1]->SetDrawPos(x + 138, y);
    SetKanjiType(msg[1], 1);
    msg[1]->Disp(s0);
    msg[1]->kt = 0;


    if (helpDisp) {
        if (sel == 0) {
            if (!countOver) {






                sprintf(s0, "%s%d%s%s", bookPresentTotal2, money, bookGP, ".");
                strcpy(s1, (char*)s0);
                BookHelp50.str[1] = s1;
                BookHelp50.str[2] = 0;

                BookHelp50.str[3] = 0;
                DispBookHelp(this, &BookHelp50);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }



    if (helpDisp) {
        if (sel != 0) {
            num = charData[now].partyTime;
            hour = num / 3600;
            min = num % 3600 / 60;
            sec = num % 3600 % 60;
            if (sec == 60) {
                min++;
                sec = 0;
            }
            if (min == 60) {
                hour++;
                min = 0;
            }

            memset(s0, 0, 128);
            memset(s1, 0, 128);
            memset(s2, 0, 128);
            memset(s3, 0, 128);
            memset(time, 0, 128);




            sprintf(s0, "%s%d%s%s", bookPresent2, charData[now].present, bookGP, ".");

            strcpy(s1, (char*)s0);

            SetTimeStr(time, hour, min, sec);
            sprintf(s0, "%s%s%s", bookPlayTime, time, bookTime);
            strcpy(s2, (char*)s0);


            sprintf(s0, "%s%d%s", bookFriendly, charData[now].friendship, bookFriendly1);
            strcpy(s3, (char*)s0);

            BookHelp50.str[1] = s1;
            BookHelp50.str[2] = s2;
            BookHelp50.str[3] = s3;


            DispBookHelp(this, &BookHelp50);
        }
    }






    win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 70);
    win->DispLineH(13);
}

// Ryu Book VI: treasure, object and idol counts
void BOOK::Disp06()
{
    int x;
    int y;
    int num;
    char s0[128];
    char s1[128];
    char help[128];

    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(help, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle6) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle6);


    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;

    msg[1]->SetDrawPos(x, y);
    if (sel == 0) {
        curX = x;
        curY = y;
    }
    num = saveData->GetItemBoxCount();







    checkValue[0] = CheckBookLimit(0, num);

    if (countOver) {
        msg[1]->SetColor(18);
    }
    else {
        msg[1]->SetColor(7);
    }
    msg[1]->Disp(bookBoxOpen);

    msg[2]->SetDrawPos(x + 250, y);
    if (sel == 0) {
        msg[2]->SetColor(6);
    }
    else {
        msg[2]->SetColor(7);
    }
    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[2], 1);

    if (countOver) {
        msg[2]->SetColor(18);
    }
    else {
        msg[2]->SetColor(7);
    }
    msg[2]->Disp(s1);


    msg[2]->kt = 0;


    if (helpDisp) {
        if (sel == 0) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp60.str[3] = help;
                DispBookHelp(this, &BookHelp60);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }




    if (sel == 1) {
        curX = x;
        curY = y + 20;
    }

    num = saveData->itemObjCount;







    checkValue[1] = CheckBookLimit(1, num);
    msg[3]->SetDrawPos(x, y + 20);
    if (countOver) {
        msg[3]->SetColor(18);
    }
    else {
        msg[3]->SetColor(7);
    }
    msg[3]->Disp(bookBreakCnt);


    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[4], 1);

    msg[4]->SetDrawPos(x + 250, y + 20);
    msg[4]->SetColor(7);
    if (countOver) {
        msg[4]->SetColor(18);
    }
    else {
        msg[4]->SetColor(7);
    }
    msg[4]->Disp(s1);


    msg[4]->kt = 0;


    if (helpDisp) {
        if (sel == 1) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp61.str[3] = help;
                DispBookHelp(this, &BookHelp61);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }




    if (sel == 2) {
        curX = x;
        curY = y + 40;
    }


    num = saveData->itemIdolCount;







    checkValue[2] = CheckBookLimit(2, num);
    msg[5]->SetDrawPos(x, y + 40);
    if (countOver) {
        msg[5]->SetColor(18);
    }
    else {
        msg[5]->SetColor(7);
    }
    msg[5]->Disp(bookIdolCnt);


    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    SetKanjiType(msg[6], 1);

    msg[6]->SetDrawPos(x + 250, y + 40);
    if (countOver) {
        msg[6]->SetColor(18);
    }
    else {
        msg[6]->SetColor(7);
    }
    msg[6]->Disp(s1);


    msg[6]->kt = 0;


    if (helpDisp) {
        if (sel == 2) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp62.str[3] = help;
                DispBookHelp(this, &BookHelp62);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }
}

// Ryu Book VII: fountain visits and symbols
void BOOK::Disp07()
{
    int x;
    int y;
    int num;
    char s0[128];
    char s1[128];
    char help[128];

    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(help, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle7) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle7);


    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;

    msg[7]->SetDrawPos(x, y);
    msg[7]->SetColor(7);
    msg[7]->Disp(bookFountain);


    if (sel == 0) {
        curX = x;
        curY = y + 20;
    }

    num = saveData->GetFountainCount(0);







    checkValue[0] = CheckBookLimit(0, num);
    msg[1]->SetDrawPos(x, y + 20);
    if (countOver) {
        msg[1]->SetColor(18);
    }
    else {
        msg[1]->SetColor(7);
    }
    msg[1]->Disp(bookMush);

    msg[2]->SetDrawPos(x + 168, y + 20);
    if (countOver) {
        msg[2]->SetColor(18);
    }
    else {
        msg[2]->SetColor(7);
    }
    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);



    msg[2]->SetDrawPos(x + 182, y + 20);
    SetKanjiType(msg[2], 1);

    msg[2]->Disp(s1);


    msg[2]->kt = 0;


    if (helpDisp) {
        if (sel == 0) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookEncountMsg);
                strcat(help, s1);
                strcat(help, bookEncountMsg2);



                BookHelp70.str[3] = help;

                DispBookHelp(this, &BookHelp70);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }





    if (sel == 1) {
        curX = x;
        curY = y + 40;
    }

    num = saveData->GetFountainCount(1);







    checkValue[1] = CheckBookLimit(1, num);
    msg[3]->SetDrawPos(x, y + 40);
    if (countOver) {
        msg[3]->SetColor(18);
    }
    else {
        msg[3]->SetColor(7);
    }
    msg[3]->Disp(bookGranpa);


    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);




    msg[4]->SetDrawPos(x + 182, y + 40);
    SetKanjiType(msg[4], 1);

    if (countOver) {
        msg[4]->SetColor(18);
    }
    else {
        msg[4]->SetColor(7);
    }
    msg[4]->Disp(s1);


    msg[4]->kt = 0;


    if (helpDisp) {
        if (sel == 1) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookEncountMsg);
                strcat(help, s1);
                strcat(help, bookEncountMsg2);



                BookHelp71.str[3] = help;

                DispBookHelp(this, &BookHelp71);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }





    if (sel == 2) {
        curX = x;
        curY = y + 80;
    }

    num = saveData->symbolCount;







    checkValue[2] = CheckBookLimit(2, num);

    msg[5]->SetDrawPos(x, y + 80);
    if (countOver) {
        msg[5]->SetColor(18);
    }
    else {
        msg[5]->SetColor(7);
    }
    msg[5]->Disp(bookSymbl);


    sprintf(s0, "%5d", num);
    strcpy(s1, (char*)s0);




    msg[6]->SetDrawPos(x + 182, y + 80);
    SetKanjiType(msg[6], 1);

    if (countOver) {
        msg[6]->SetColor(18);
    }
    else {
        msg[6]->SetColor(7);
    }
    msg[6]->Disp(s1);


    msg[6]->kt = 0;


    if (helpDisp) {
        if (sel == 2) {
            if (!countOver) {

                sprintf(s0, "%d", num);
                strcpy(s1, (char*)s0);
                strcat(s1, bookCnt0);
                strcpy(help, bookCnt1);
                strcat(help, s1);
                strcat(help, bookCnt2);
                BookHelp72.str[3] = help;
                DispBookHelp(this, &BookHelp72);
            }
            else if (!wait) {



                BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                DispBookHelp(this, &BookCounterStopHelpMsg);
            }
        }
    }
}

// Grunty food gimmick IDs start at 26
static inline int FoodCount(ccSaveData* s, int id)
{
    id -= 26;
    return s->pucciFoodCount[id];
}

static inline int InuComplete()
{
    int i;

    for (i = 0; i < 9; i++) {
        if (!saveData->GetInuCount(i)) {
            return 0;
        }
    }

    return 999999999;
}

static inline int FoodComplete()
{
    int i;

    for (i = 0; i < 16; i++) {
        if (!saveData->GetPucciFoodCount(i)) {
            return 0;
        }
    }

    return 999999999;
}

// Ryu Book VIII: Grunty and Grunty food lists
void BOOK::Disp08()
{
    int i;
    int x;
    int y;
    int num;
    int foodTotal;
    char s0[128];
    char s1[128];
    char s2[128];
    ccNpcParam* inu;

    memset(s0, 0, 128);
    memset(s1, 0, 128);
    memset(s2, 0, 128);


    x = BOOK_WIN_X(type) + (BOOK_WIN_W(type) - strlen(bookTitle8) / 2 * 20) / 2;
    y = BookOfs[type * 3] + 10;
    title->SetDrawPos(x, y);
    title->SetColor(7);
    title->Disp(bookTitle8);


    x = BOOK_WIN_X(type) + 28;

    y = BookOfs[type * 3] + 50;

    switch (isSubWinOpen) {
    case 0:


        msg[0]->SetDrawPos(x, y);
        msg[0]->SetColor(7);
        msg[0]->Disp(bookPuchiList);
        if (sel == 0) {
            curX = x;
            curY = y;

            BookHelp80.str[2] = bookCharMsg2;
            button->SetPos(61.0f, 394.0f);



            button->DispButton(3);

            ccMsg->DispMsg(&BookHelp80, 0);
        }



        msg[1]->SetDrawPos(x, y + 20);
        msg[1]->SetColor(7);
        msg[1]->Disp(bookPuchiFoodList);

        if (sel == 1) {
            curX = x;
            curY = y + 20;
            BookHelp81.str[2] = bookCharMsg2;
            button->SetPos(61.0f, 394.0f);



            button->DispButton(3);


            ccMsg->DispMsg(&BookHelp81, 0);
        }

        break;
    case 1:

















        msg[20]->SetDrawPos(x, y);
        msg[20]->SetColor(7);
        msg[20]->Disp(bookPuchiList);

        msg[21]->SetDrawPos(x, y + 20);
        msg[21]->SetColor(7);
        msg[21]->Disp(bookPuchiName);

        msg[22]->SetDrawPos(x + 126, y + 20);
        msg[22]->SetColor(7);
        msg[22]->Disp(bookPuchiCnt);
        y += 40;



        for (i = 0; i < 9; i++) {
            inu = ccGetNpcParam(i + 145);
            num = saveData->inuCount[i];

            msg[i]->SetDrawPos(x, y);
            msg[i]->SetColor(7);
            if (num) {
                msg[i]->Disp(inu->base.name);
            }
            else {
                msg[i]->SetColor(16);
                msg[i]->Disp(hiddenName);
            }



            sprintf(s0, "%5d", num);
            strcpy(s1, (char*)s0);
            msg[i + 10]->SetColor(7);
            if (!num) {
                msg[i + 10]->SetColor(16);
            }





            msg[i + 10]->SetDrawPos(x + 182, y);
            SetKanjiType(msg[i + 10], 1);
            msg[i + 10]->Disp(s1);
            msg[i + 10]->kt = 0;

            y += 20;
        }

        num = InuComplete();
        checkValue[0] = num;

        BookHelp82.str[1] = bookBackMsg;
        BookHelp82.str[2] = 0;
        BookHelp82.str[3] = 0;
        ccMsg->DispMsg(&BookHelp82, 0);
        button->SetPos(61.0f, 372.0f);



        button->DispButton(0);

        break;
    case 2:




        foodTotal = 0;
        for (i = 0; i < 16; i++) {
            foodTotal += saveData->pucciFoodCount[i];
        }

        y += 40;
        for (i = 0; i < scrollInfo.pageIndexNum; i++) {
            if (sel != 0 && scrollInfo.allIndex == i + scrollInfo.pageTop) {
                curX = x;
                curY = y;
                now = scrollInfo.allIndex;
            }


            num = FoodCount(saveData, i + 26 + scrollInfo.pageTop);

            msg[i]->SetDrawPos(x, y);
            msg[i]->SetColor(7);
            if (!num) {
                msg[i]->SetColor(16);
            }
            if (!num) {
                msg[i]->Disp(hiddenName);
            }
            else {
                msg[i]->Disp(gimmickTbl[i + 22 + scrollInfo.pageTop].param.base.name);
            }

            sprintf(s0, "%5d", num);
            strcpy(s1, (char*)s0);
            msg[i + scrollInfo.pageIndexNum]->SetColor(7);
            if (!num) {
                msg[i + scrollInfo.pageIndexNum]->SetColor(16);
            }





            strcat(s1, bookPuchiNum);
            msg[i + scrollInfo.pageIndexNum]->SetDrawPos(x + 154, y);
            SetKanjiType(msg[i + scrollInfo.pageIndexNum], 1);
            msg[i + scrollInfo.pageIndexNum]->Disp(s1);
            msg[i + scrollInfo.pageIndexNum]->kt = 0;

            y += 20;
        }


        y = BookOfs[type * 3] + 50;

        checkValue[0] = CheckBookLimit(0, foodTotal);








        msg[33]->SetDrawPos(x, y);
        if (!countOver) {
            msg[33]->SetColor(7);
        }
        else {
            msg[33]->SetColor(18);
        }
        msg[33]->Disp(puchiFoodTotal);

        sprintf(s0, "%6d", foodTotal);
        strcpy(s1, (char*)s0);
        msg[34]->SetDrawPos(x + 146, y);
        if (!countOver) {
            msg[34]->SetColor(7);
        }
        else {
            msg[34]->SetColor(18);
        }
        msg[34]->Disp(s1);

        if (sel == 0) {
            curX = x;
            curY = y;
        }
        if (helpDisp) {
            if (sel == 0) {
                if (!countOver) {
                    sprintf(s0, "%d%s%s", foodTotal, bookPuchiNum, bookCnt2);
                    strcpy(s1, (char*)s0);





                    strcpy(s0, s1);
                    strcat(s0, puchiFoodTotal2);
                    BookHelp82.str[1] = s0;
                    BookHelp82.str[2] = bookBackMsg;
                    BookHelp82.str[3] = 0;





                    button->SetPos(61.0f, 396.0f);
                    button->DispButton(0);

                    DispBookHelp(this, &BookHelp82);
                }
                else if (!wait) {



                    BookCounterStopHelpMsg.str[3] = countStopMsg[volumeNum - 1];

                    DispBookHelp(this, &BookCounterStopHelpMsg);
                }
            }
            else {










                sprintf(s0, "%d%s", saveData->GetPucciFoodCount(now), bookPuchiFoodNum);
                strcpy(s0, gimmickTbl[now + 22].param.base.name);
                strcat(s0, bookPuchiFood);
                BookHelp82.str[1] = s0;
                BookHelp82.str[2] = bookBackMsg;
                BookHelp82.str[3] = 0;
                button->SetPos(61.0f, 396.0f);
                button->DispButton(0);

                DispBookHelp(this, &BookHelp82);
            }
        }

        checkValue[1] = FoodComplete();





        win->SetDrawPos(BOOK_WIN_X(type) + 34, BookOfs[type * 3] + 70);
        win->DispLineH(11);
        break;
    }
}

BOOK* book;

void ccThBookDelete(void*)
{
#ifdef PC_PORT
    PC_SetBookFixedAspect(0);
    PC_RefreshLayerScreens();
#endif
    delete book;
    book = 0;
}

static inline void BookMain(BOOK* b)
{
    b->Draw();
    b->CheckItemGet();
    if (!b->cancelFlag) {
        b->PadControl();
    }
    else if (ccSys->pad[0].push & saveData->assignPADcancel) {
        b->cancelFlag = 1;
    }
    else {
        b->cancelFlag = 0;
    }
}

// param[0]: book number; param[1]: progress for the item menu
void ccThBook(void* data)
{
    ccTscb* tsm;
    int streamNum;
    ccScFade* fd;
    int fn;
    int bgcol;
    ccTscb* tsmStrm;
    ccStream* ccs;
    tsm = (ccTscb*)data;
    tsm->name = "BOOK";


    SetDeleteFunc(tsm, ccThBookDelete, 0);

    tsm->Breath(1);


    streamNum = tsm->param[0] + 112;
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 1)

    fd = ccMenu->GetMenuFade();
    fn = fd->EntryFade(12, 0, 0x80000000, 0.0f, 0.0f, 512.0f, 448.0f);
    while (fd->CheckFade(fn)) {
        ccBreathThread(1);
    }


    ccMenu->StillOff();


    tsm->param[1] = 2;


    bgcol = ccSys->bgColor;
    ccSys->SetClearColor(0);

    ccBreathThread(2);


    fd->DeleteFade(fn);


    tsmStrm = ccStartThread(ccThExecuteStream, 0x41, 0x800);
    tsmStrm->param[0] = streamNum;

    ccBreathThread(2);



    while ((ccs = ccGetStreamAdrs()) == 0) {
        ccBreathThread(1);
    }

    while (!(ccs->state & 8)) {
        ccBreathThread(1);
    }





    if (tsm->param[0] > 0) {
        // Later books recolour the shared cover texture
        char* clutname[8] = {
            "CLT_x800bac1", "CLT_x800bac1c1", "CLT_x800bac1c2", "CLT_x800bac1c3", "CLT_x800bac1c4", "CLT_x800bac1c8", "CLT_x800bac1c6", "CLT_x800bac1c7",
        };
        ccClutChunk* clut;

        ccStream* ccsc = ccStream::GetCCSAdrs("str8800e");


        clut = (ccClutChunk*)GetChunk(ccsc, clutname[tsm->param[0]]);
        ccMaterial* mat = (ccMaterial*)ccsc->GetSubstAdrsF("MAT_clut", 0);
        mat->tex.clutChunk = clut;
    }

    for (;;) {




        if (tsmStrm->param[0] == -1) {
            break;
        }
        ccBreathThread(1);
    }


    fd->EntryFlash(12, 0x80608080, 0.0f, 0.0f, 512.0f, 448.0f);


    ccDeleteThread(tsmStrm);


    ccSys->SetClearColor(bgcol & 0xFFFFFF);


    tsm->param[1] = 1;


    ccMenu->StillOn();
#ifdef PC_PORT
    PC_SetBookFixedAspect(1);
    PC_RefreshLayerScreens();
#endif
    book = new BOOK(tsm->GetParamValue(0));
    ccSeOn(0x62);



















































































































    while (!book->exit) {
        tsm->Breath(1);
        BookMain(book);
    }
#ifdef PC_PORT
    PC_SetBookFixedAspect(0);
    PC_RefreshLayerScreens();
#endif

    ccSeOn(0x13);
    tsm->param[1] = 0;
    for (;;) {
        tsm->Breath(1);
    }
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/book_registry.inc" // (the asset overlay's text patching)
#endif
