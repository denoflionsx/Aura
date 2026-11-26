// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 72
#pragma name_counter 1030 after 116
#pragma name_counter 900052 after 165
#pragma name_counter 1079 after 166
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemy3 : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;

    ccEnemy3(ccEntry* ent);
    void think();
    void action();
    void moveE3();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemy3[sizeof(ccEnemy3) == 0x350 ? 1 : -1];
#endif

ccChunkName e3x1AnmTbl[11] = {
    "ANM_e3x1atc0", "", "", "", "", "", "ANM_e3x1nut0", "ANM_e3x1mov0", "ANM_e3x1dmg0", "ANM_e3x1dmg0", "ANM_e3x1dwn0",
};

ccChunkName e3s1AnmTbl[11] = {
    "ANM_e3s1atc0", "ANM_e3s1atc1", "ANM_e3s1mag0", "ANM_e3s1mag0", "", "", "ANM_e3s1nut0", "ANM_e3s1mov0", "ANM_e3s1dmg0", "ANM_e3s1dmg1", "ANM_e3s1dwn0",
};

ccChunkName e3m1AnmTbl[11] = {
    "ANM_e3m1atc0", "ANM_e3m1atc1", "ANM_e3m1mag0", "ANM_e3m1mag0", "", "", "ANM_e3m1nut0", "ANM_e3m1mov0", "ANM_e3m1dmg0", "ANM_e3m1dmg1", "ANM_e3m1dwn0",
};

static ccEnemyWpInfo e3x1WpInfo[2] = {
    { "", "OBJ_t0 l finger0", 0x1F92, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r finger0", 0x1F92, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

// Global: seWavTbl's split data references it
static ccEnemyWpInfo e3s1WpInfo[1] = {
    { "", "OBJ_t0 r finger0", 0x1F92, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 50.0f, 1.0f } } },
};

static ccEnemyWpInfo e3m1WpInfo[2] = {
    { "", "OBJ_t0 r finger0", 0x1F92, 0.8f, 0.0f, 0, 1, 1, { { 85.0f, 25.0f, 60.0f, 1.0f } } },
    { "", "OBJ_t0 l hand", 0x1F92, 0.8f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
};

static void ccDestEnemy3(ccEntryObj* obj);

ccChar* ccEntryEnemy3(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemy3(ent);
    return ew;
}

static void ccDestEnemy3(ccEntryObj* obj)
{
    ccEnemy3* gw;
    ccEnemyWeaponCtrl* wc;





    gw = (ccEnemy3*)obj;
    wc = gw->wc;
    ccDeleteEnemyResource(wc);
}

ccEnemy3::ccEnemy3(ccEntry* ent)
{
    ccEnemySkill* lst;
    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 22:
        eneType = 0;
        break;


    case 23:
    case 24:
    case 25:
    case 26:
    case 27:
    case 28:
        eneType = 1;
        break;


    case 29:
    case 30:
    case 31:
    case 32:
    case 33:
    case 34:
        eneType = 2;
        break;
    }





    wc = 0;
    switch (eneType) {



    case 0:
        wc = new ccEnemyWeaponCtrl(2, e3x1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(1, e3s1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(2, e3m1WpInfo, this);
        break;
    }












    int i;
    switch (eneType) {

    case 1:
    case 2:
        for (i = 0; i < skillNum; i++) {
            lst = &skillList[i];
            switch (i) {
            case 0:
            case 1:
                lst->percentage = 0.1f;
                break;
            case 2:
            case 3:
                lst->percentage = 0.4f;
                break;
            }
        }
        break;
    }





    destFunc = ccDestEnemy3;
}

void ccEnemy3::think()
{

    defaultThink();
}

void ccEnemy3::action()
{


    switch (actNum) {
    case 0:

        if (actCnt == 0) {
            anmNum = 6;
        }
        break;
    case 2:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 3:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 1:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 4:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 6:




        if (actCnt == 0) {
            atkCnt = 0;
        }
        else {
            atkCnt++;
            if (anmFlag) {

                actionFlag = 1;
            }
        }
        break;
    case 7:

        if (actCnt == 0) {

            anmNum = (ccRand() & 1) + 8;
        }
        if (anmFlag) {

            actionFlag = 1;
        }
        break;
    case 8:


        if (actCnt == 0) {
            anmNum = 10;

            speed = 0.0f;
        }
        break;
    case 9:
        break;
    }







    moveE3();




    if (anmNum == 7) {
        moveFlag = 1;
    }



    else if (anmNum == 2 || anmNum == 3) {
        moveFlag = 2;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemy3::moveE3()
{


    switch (actNum) {
    case 0:
#pragma stale_hascall(0, 0, 1, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:
#pragma stale_hascall(0, 0, 0, 0, 1, 1)
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:

        if (targetFlag) {
#pragma stale_hascall(0, 1)
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:


        actEscape();
        break;
    case 4:

#pragma stale_hascall(1, 0, 1, 1)


        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {

            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:


        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:


        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

void ccEnemy3::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }
}

void ccEnemy3::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
