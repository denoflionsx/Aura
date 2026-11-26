// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 73
#pragma name_counter 1031 after 117
#pragma name_counter 900052 after 170
#pragma name_counter 1084 after 171
#pragma name_counter 1121 after 206
#include "source/enemy_entry.h"
#include "math.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemy4 : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;

    ccEnemy4(ccEntry* ent);
    void think();
    void action();
    void moveE4();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemy4[sizeof(ccEnemy4) == 0x350 ? 1 : -1];
#endif

ccChunkName e4x1AnmTbl[11] = {
    "ANM_e4x1atc0", "ANM_e4x1atc1", "", "", "", "", "ANM_e4x1nut0", "ANM_e4x1mov0", "ANM_e4x1dmg0", "ANM_e4x1dmg0", "ANM_e4x1dwn0",
};

ccChunkName e4m1AnmTbl[11] = {
    "ANM_e4m1atc0", "ANM_e4m1atc1", "ANM_e4m1mag0", "ANM_e4m1mag0", "", "", "ANM_e4m1nut0", "ANM_e4m1mov0", "ANM_e4m1dmg0", "ANM_e4m1dmg1", "ANM_e4m1dwn0",
};

ccChunkName e4w1AnmTbl[11] = {
    "ANM_e4w1atc0", "ANM_e4w1atc1", "ANM_e4w1mag0", "ANM_e4w1mag0", "", "", "ANM_e4w1nut0", "ANM_e4w1mov0", "ANM_e4w1dmg0", "ANM_e4w1dmg1", "ANM_e4w1dwn0",
};

static ccEnemyWpInfo e4x1WpInfo[2] = {
    { "",
      "OBJ_e4x1rod1",
      0xD6,
      0.8f,
      0.0f,
      1,
      16,
      4,
      { { 0.0f, -10.0f, 0.0f, 1.0f }, { 0.0f, -30.0f, 0.0f, 1.0f }, { 0.0f, -50.0f, 0.0f, 1.0f }, { 0.0f, -70.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r foot",
      0x156,
      0.8f,
      0.0f,
      1,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 30.0f, 40.0f, 0.0f, 1.0f }, { 60.0f, 40.0f, 0.0f, 1.0f }, { 90.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e4m1WpInfo[1] = {
    { "", "OBJ_e4m1rod1", 0x1F92, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 60.0f, 1.0f } } },
};

static ccEnemyWpInfo e4w1WpInfo[1] = {
    { "", "OBJ_e4w1rod1", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 20.0f, 0.0f, 150.0f, 1.0f } } },
};

static void ccDestEnemy4(ccEntryObj* obj);

ccChar* ccEntryEnemy4(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemy4(ent);
    return ew;
}

static void ccDestEnemy4(ccEntryObj* obj)
{
    ccEnemy4* gw;
    ccEnemyWeaponCtrl* wc;





    gw = (ccEnemy4*)obj;
    wc = gw->wc;
    ccDeleteEnemyResource(wc);
}

ccEnemy4::ccEnemy4(ccEntry* ent)
{
    ccEnemySkill* lst;
    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 35:
        eneType = 0;
        break;
    case 36:
    case 37:
    case 38:
    case 39:
    case 40:
    case 41:
        eneType = 1;
        break;
    case 42:
    case 43:
    case 44:
    case 45:
    case 46:
    case 47:
        eneType = 2;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(2, e4x1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(1, e4m1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(1, e4w1WpInfo, this);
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





    destFunc = ccDestEnemy4;
}

void ccEnemy4::think()
{

    defaultThink();
}

void ccEnemy4::action()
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







    moveE4();




    if (anmNum == 7) {
        moveFlag = 1;
    }



    else if (anmNum == 2 || anmNum == 3) {
        moveFlag = 2;
    }
    else {
        moveFlag = 0;
    }















    if (moveFlag == 1) {
        float dd;
        dd = fabs(ccPiLimit(mdirc[2] - dirc[2]));

        if (dd > 0.7853982f) {

            dd = 0.1f * (dd / 1.4137167f);

            ccSetDist(&speed, 0.0f, dd);

            ccSetRad(&dirc[2], mdirc[2], dd);
        }
    }
}

void ccEnemy4::moveE4()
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


        if (actCnt == 0) {

            optFlag0 = ccRand() & 1;
        }

        switch (optFlag0) {
        case 0:
            actEscape(0, 0.8f);
            break;
        case 1:
            actEscape(2, 0.8f);
            break;
        }



        break;
    case 4:

#pragma stale_hascall(0, 0, 1, 1)


        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(0, 1, 1, 0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {
#pragma stale_hascall(0, 0, 0, 1)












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

void ccEnemy4::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }
}

void ccEnemy4::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
