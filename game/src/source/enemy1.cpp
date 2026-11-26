// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 105
#pragma name_counter 1063 after 171
#pragma name_counter 900074 after 258
#pragma name_counter 1150 after 260
#include "source/enemy_entry.h"
#include "math.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemy1 : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemy1(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemy1[sizeof(ccEnemy1) == 0x350 ? 1 : -1];
#endif

#pragma align(8)
ccChunkName e1x1AnmTbl[11] = {
    "ANM_e1x1atc0", "ANM_e1x1atc1", "", "", "", "", "ANM_e1x1nut0", "ANM_e1x1mov0", "ANM_e1x1dmg0", "ANM_e1x1dmg1", "ANM_e1x1dwn0",
};

ccChunkName e1f1AnmTbl[11] = {
    "ANM_e1f1atc0", "ANM_e1f1atc1", "", "", "", "", "ANM_e1f1nut0", "ANM_e1f1mov0", "ANM_e1f1dmg0", "ANM_e1f1dmg1", "ANM_e1f1dwn0",
};

ccChunkName e1faAnmTbl[11] = {
    "ANM_e1faatc0", "ANM_e1faatc1", "", "", "ANM_e1faski0", "", "ANM_e1fanut0", "ANM_e1famov0", "ANM_e1fadmg0", "ANM_e1fadmg1", "ANM_e1fadwn0",
};

ccChunkName e1s1AnmTbl[11] = {
    "ANM_e1s1atc0", "ANM_e1s1atc1", "ANM_e1s1mag0", "ANM_e1s1mag0", "ANM_e1s1ski0", "ANM_e1s1ski1",
    "ANM_e1s1nut0", "ANM_e1s1mov0", "ANM_e1s1dmg0", "ANM_e1s1dmg1", "ANM_e1s1dwn0",
};

ccChunkName e1k1AnmTbl[11] = {
    "ANM_e1k1atc0", "ANM_e1k1atc1", "", "", "ANM_e1k1ski0", "", "ANM_e1k1nut0", "ANM_e1k1mov0", "ANM_e1k1dmg0", "ANM_e1k1dmg1", "ANM_e1k1dwn0",
};

ccChunkName e1kaAnmTbl[11] = {
    "ANM_e1kaatc0", "ANM_e1kaatc1", "ANM_e1kamag0", "ANM_e1kamag0", "ANM_e1kaski1", "", "ANM_e1kanut0", "ANM_e1kamov0", "ANM_e1kadmg0", "ANM_e1kadmg1", "ANM_e1kadwn0",
};

ccChunkName e1z1AnmTbl[11] = {
    "ANM_e1z1atc0", "ANM_e1z1atc1", "ANM_e1z1mag0", "ANM_e1z1mag0", "", "", "ANM_e1z1nut0", "ANM_e1z1mov0", "ANM_e1z1dmg0", "ANM_e1z1dmg1", "ANM_e1z1dwn0",
};

ccChunkName e1h1AnmTbl[11] = {
    "ANM_e1h1atc0", "ANM_e1h1atc1", "", "", "ANM_e1h1ski0", "", "ANM_e1h1nut0", "ANM_e1h1mov0", "ANM_e1h1dmg0", "ANM_e1h1dmg1", "ANM_e1h1dwn0",
};
#pragma align

static ccEnemyWpInfo e1x1WpInfo[1] = {
    { "", "OBJ_halberd01", 0x1D6, 0.7f, -1.0f, 2, 12, 3, { { -3.0f, -45.0f, 0.0f, 1.0f }, { -8.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -120.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1f1WpInfo[1] = {
    { "", "OBJ_e1f1swor", 0x1D6, 0.7f, -1.0f, 2, 12, 3, { { -8.0f, 20.0f, 0.0f, 1.0f }, { -6.0f, 84.0f, 0.0f, 1.0f }, { 0.0f, 98.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1faWpInfo[2] = {
    { "", "OBJ_cwdhsw00l", 0x19DE, 0.5f, -1.0f, 2, 12, 3, { { 13.0f, 2.0f, 14.0f, 1.0f }, { 11.0f, 2.0f, 48.0f, 1.0f }, { 7.0f, 2.0f, 55.0f, 1.0f } } },
    { "", "OBJ_cwdhsw00r", 0x19DE, 0.5f, -1.0f, 2, 12, 3, { { 13.0f, 2.0f, -14.0f, 1.0f }, { 11.0f, 2.0f, -48.0f, 1.0f }, { 7.0f, 2.0f, -55.0f, 1.0f } } },
};

static ccEnemyWpInfo e1s1WpInfo[2] = {
    { "",
      "OBJ_e1s1kata",
      0x19D6,
      0.8f,
      -1.0f,
      3,
      12,
      4,
      { { -4.0f, -11.0f, 0.0f, 1.0f }, { -20.0f, -60.0f, 0.0f, 1.0f }, { -13.0f, -110.0f, 0.0f, 1.0f }, { 8.0f, -165.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l hand", 0x612, 0.5f, 0.0f, 0, 1, 1, { { 30.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1k1WpInfo[1] = {
    { "",
      "OBJ_axe01",
      0x19D6,
      0.8f,
      -1.0f,
      2,
      12,
      4,
      { { -120.0f, -50.0f, 0.0f, 1.0f }, { -160.0f, -70.0f, 0.0f, 1.0f }, { -200.0f, -60.0f, 0.0f, 1.0f }, { -240.0f, -40.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1kaWpInfo[2] = {
    { "",
      "OBJ_axe01",
      0x19D6,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { -130.0f, -10.0f, 0.0f, 1.0f }, { -165.0f, -45.0f, 0.0f, 1.0f }, { -195.0f, -45.0f, 0.0f, 1.0f }, { -225.0f, -10.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r finger0", 0x612, 0.5f, 0.0f, 0, 1, 1, { { 20.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1z1WpInfo[2] = {
    { "",
      "OBJ_t0 r finger0",
      0x19D6,
      0.8f,
      -1.0f,
      3,
      12,
      4,
      { { -2.0f, 5.0f, 22.0f, 1.0f }, { 5.0f, 25.0f, 100.0f, 1.0f }, { 0.0f, 50.0f, 160.0f, 1.0f }, { -48.0f, 95.0f, 185.0f, 1.0f } } },
    { "", "OBJ_t0 l finger0", 0x612, 0.5f, 0.0f, 0, 1, 1, { { 10.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e1h1WpInfo[2] = {
    { "",
      "OBJ_t0 l hand",
      0x1956,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f }, { 150.0f, 0.0f, 0.0f, 1.0f }, { 200.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x18D6,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f }, { 150.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo e1k1DustInfo[1] = {
    { 10, 8, 30, 8, 28, 35, 2.0f, 10.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo e1z1DustInfo[1] = {
    { 10, 8, 30, 8, 20, 28, 2.0f, 10.0f, { 0.0f, -75.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo e1h1DustInfo[5] = {
    { 10, 8, 25, 8, 74, 90, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },     { 0, 8, 20, 8, 38, 46, 3.5f, 15.0f, { 50.0f, -300.0f, 0.0f, 1.0f } },
    { 4, 8, 20, 8, 112, 120, 3.5f, 15.0f, { 50.0f, -300.0f, 0.0f, 1.0f } }, { 7, 6, 30, 0, 0, 20, 2.0f, 5.0f, { 100.0f, -100.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 20, 40, 2.0f, 5.0f, { -100.0f, -100.0f, 0.0f, 1.0f } },
};

static void ccDestEnemy1(ccEntryObj* obj);

ccChar* ccEntryEnemy1(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemy1(ent);
    return ew;
}

static void ccDestEnemy1(ccEntryObj* obj)
{
    ccEnemy1* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemy1*)obj;






    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemy1::ccEnemy1(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;



    switch (eneId) {
    case 0:
        eneType = 0;
        break;
    case 1:
    case 2:
        eneType = 1;
        break;
    case 3:
    case 4:
        eneType = 2;
        break;
    case 5:
    case 6:
        eneType = 3;
        break;
    case 7:
    case 8:
    case 9:
        eneType = 4;
        break;
    case 10:
    case 11:
    case 12:
        eneType = 5;
        break;
    }





    wc = 0;
    switch (eneId) {

    case 0:
        wc = new ccEnemyWeaponCtrl(1, e1x1WpInfo, this);
        break;

    case 1:
        wc = new ccEnemyWeaponCtrl(1, e1f1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(2, e1faWpInfo, this);
        break;


    case 3:
    case 4:
        wc = new ccEnemyWeaponCtrl(2, e1s1WpInfo, this);
        break;

    case 5:
        wc = new ccEnemyWeaponCtrl(1, e1k1WpInfo, this);
        break;


    case 6:
        wc = new ccEnemyWeaponCtrl(2, e1kaWpInfo, this);
        break;


    case 7:
    case 8:
    case 9:
        wc = new ccEnemyWeaponCtrl(2, e1z1WpInfo, this);
        break;


    case 10:
    case 11:
    case 12:
        wc = new ccEnemyWeaponCtrl(2, e1h1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 3:
        dc = new ccEnemyDustCtrl(1, e1k1DustInfo, this);
        break;
    case 4:
        dc = new ccEnemyDustCtrl(1, e1z1DustInfo, this);
        break;
    case 5:
        dc = new ccEnemyDustCtrl(5, e1h1DustInfo, this);
        break;
    }





    destFunc = ccDestEnemy1;
}

void ccEnemy1::think()
{

    defaultThink();
}

void ccEnemy1::action()
{
    int* ldircP;
    int ldirc;
    int lrnd;
    float ls;
    float dd;
    if (anmNum == 7 && eneType != 0) {
        ldircP = (int*)&targetDirc;










        ldirc = *ldircP;
        ldirc &= 0xFFC00000;







        *ldircP = ldirc;
    }

















    switch (actNum) {
    case 0:



        if (actCnt == 0) {
            anmNum = 6;
        }

        if (targetFlag) {

            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:



        if (actCnt == 0) {
            anmNum = 7;
        }

        if (!(actCnt & 0xF)) {


            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }

#pragma stale_hascall(0, 1, 0, 1)
        actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:



        if (actCnt == 0) {
            anmNum = 7;
        }


        if (targetFlag) {

            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:



        if (actCnt == 0) {
            anmNum = 7;
        }






        if (actCnt == 0) {

            lrnd = ccRand();
            optFlag0 = lrnd & 1;
        }
        switch (eneType) {
        case 0:
        case 1:
        case 2:

            ls = 0.8f;
            break;
        case 3:
        case 4:
        case 5:

            ls = 0.5f;
            break;
        }

        switch (optFlag0) {
        case 0:
            actEscape(0, ls);
            break;
        case 1:
            actEscape(2, ls);
            break;
        }





        break;
    case 4:



        if (actCnt == 0) {
            anmNum = 7;
        }




        actFollow(baseDirc, 0.06f, 0.6f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:



        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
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

        if (targetFlag) {
#pragma stale_hascall(0, 0, 1)
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:



        if (actCnt == 0) {

            anmNum = (ccRand() & 1) + 8;
        }

        if (anmFlag) {

            actionFlag = 1;
        }

        ccSetDist(&speed, 0.0f, 0.5f);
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







    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {



        moveFlag = 0;
        if (eneType == 2 || eneType == 3) {
            if (anmNum == 2 || anmNum == 3) {
                moveFlag = 2;
            }
        }
    }












    if (moveFlag == 1) {
        dd = fabs(ccPiLimit(mdirc[2] - dirc[2]));

        if (dd > 0.7853982f) {

            dd = 0.1f * (dd / 1.4137167f);

            ccSetDist(&speed, 0.0f, dd);

            ccSetRad(&dirc[2], mdirc[2], dd);
        }
    }
}

void ccEnemy1::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemy1::note(ccAnmNote* note)
{




    if (wc) {
        wc->note(this, note);
    }





    switch (note->event) {











    case 1:
    case 2:
        if (dc) {
            dc->ctrl(this, 1);
        }
        break;
    }
}
