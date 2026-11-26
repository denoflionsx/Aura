// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 77
#pragma name_counter 1035 after 120
#pragma name_counter 900051 after 164
#pragma name_counter 1079 after 165
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyS : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyS(ccEntry* ent);
    void think();
    void action();
    void moveES();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyS[sizeof(ccEnemyS) == 0x350 ? 1 : -1];
#endif

ccChunkName esx1AnmTbl[11] = {
    "ANM_esx1atc0", "", "", "", "", "", "ANM_esx1nut0", "ANM_esx1mov0", "ANM_esx1dmg0", "ANM_esx1dmg0", "ANM_esx1dwn0",
};

ccChunkName esf1AnmTbl[11] = {
    "ANM_esf1atc0", "ANM_esf1atc1", "", "", "ANM_esf1ski0", "", "ANM_esf1nut0", "ANM_esf1mov0", "ANM_esf1dmg0", "ANM_esf1dmg1", "ANM_esf1dwn0",
};

ccChunkName ess1AnmTbl[11] = {
    "ANM_ess1atc0", "ANM_ess1atc1", "ANM_ess1mag0", "ANM_ess1mag0", "", "", "ANM_ess1nut0", "ANM_ess1mov0", "ANM_ess1dmg0", "ANM_ess1dmg1", "ANM_ess1dwn0",
};

ccChunkName est1AnmTbl[11] = {
    "ANM_est1atc0", "ANM_est1atc1", "ANM_est1mag0", "ANM_est1mag0", "", "", "ANM_est1nut0", "ANM_est1mov0", "ANM_est1dmg0", "ANM_est1dmg1", "ANM_est1dwn0",
};

static ccEnemyWpInfo esx1WpInfo[1] = {
    { "", "OBJ_t0snake07", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 100.0f, 1.0f } } },
};

static ccEnemyWpInfo esf1WpInfo[3] = {
    { "",
      "OBJ_sword01",
      0x19D6,
      0.8f,
      0.0f,
      2,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { -18.0f, -148.0f, 0.0f, 1.0f }, { -10.0f, -177.0f, 0.0f, 1.0f }, { 43.0f, -199.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 \xCE\xDF\xC6\xB0\xC3\xB0\xD9 23", 0x1992, 0.8f, 0.0f, 0, 1, 1, { { 30.0f, 5.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 \xCE\xDF\xC6\xB0\xC3\xB0\xD9 13", 0x1992, 0.8f, 0.0f, 0, 1, 1, { { 30.0f, 5.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ess1WpInfo[3] = {
    { "", "OBJ_t0 head", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 100.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l hand", 0x612, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x612, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo est1WpInfo[4] = {
    { "", "OBJ_tail12", 0x1992, 0.7f, 0.0f, 0, 1, 1, { { -150.0f, -50.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 tail3", 0x1992, 0.7f, 0.0f, 0, 1, 1, { { 150.0f, 50.0f, 0.0f, 1.0f } } },
    { "", "OBJ_tail07", 0x1992, 0.7f, 0.0f, 0, 1, 1, { { 150.0f, 50.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x612, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo ess1DustInfo[3] = {
    { 10, 8, 30, 8, 48, 56, 4.0f, 0.0f, { 50.0f, 400.0f, 0.0f, 1.0f } },
    { 10, 8, 30, 8, 72, 88, 4.0f, 0.0f, { -150.0f, -150.0f, 0.0f, 1.0f } },
    { 7, 4, 30, 14, 0, 80, 3.0f, 20.0f, { 0.0f, -100.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo est1DustInfo[5] = {
    { 10, 8, 20, 8, 34, 42, 2.0f, 0.0f, { 150.0f, -230.0f, 0.0f, 1.0f } }, { 10, 8, 20, 8, 40, 48, 2.0f, 0.0f, { -200.0f, -220.0f, 0.0f, 1.0f } },
    { 10, 8, 30, 8, 60, 68, 2.0f, 0.0f, { 0.0f, -300.0f, 0.0f, 1.0f } },   { 10, 8, 20, 8, 35, 43, 1.5f, 0.0f, { 0.0f, 180.0f, 0.0f, 1.0f } },
    { 7, 4, 30, 14, 0, 70, 2.5f, 20.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyS(ccEntryObj* obj);

ccChar* ccEntryEnemyS(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyS(ent);
    return ew;
}

static void ccDestEnemyS(ccEntryObj* obj)
{
    ccEnemyS* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyS*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyS::ccEnemyS(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 229:
        eneType = 0;
        break;
    case 230:
    case 231:
    case 232:
        eneType = 1;
        break;
    case 233:
    case 234:
    case 235:
        eneType = 2;
        break;
    case 236:
    case 237:
    case 238:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, esx1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(3, esf1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(3, ess1WpInfo, this);
        break;


    case 3:
        wc = new ccEnemyWeaponCtrl(4, est1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 2:
        dc = new ccEnemyDustCtrl(3, ess1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(5, est1DustInfo, this);
        break;
    }





    destFunc = ccDestEnemyS;
}

void ccEnemyS::think()
{

    defaultThink();
}

void ccEnemyS::action()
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







    moveES();




    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyS::moveES()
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

        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }

#pragma stale_hascall(0, 0, 0, 1, 1)



        switch (eneType) {
        case 0:
        case 1:
            actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.06f, 1.0f);
            break;
        case 3:
            actFollow(targetDirc, 0.03f, 0.5f * maxSpd, 0.03f, 1.2f);
            break;
        case 2:
            actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.02f, 1.5f);
            break;
        }

        break;
    case 3:

        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:



        switch (eneType) {
        case 0:
        case 1:
        case 3:
            actEscape();
            break;
        case 2:
            actEscape(2, 0.3f);
            break;
        }
        break;
    case 4:

#pragma stale_hascall(1, 0, 0, 1)


        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {




            switch (eneId) {
            case 89:
#pragma stale_hascall(0, 0, 0, 1, 1, 1)





                if (atkCnt < 48 && targetDist > 200.0f) {
                    actFollow(targetDirc, 0.08f, 30.0f, 0.3f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default:

                actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                break;
            }
        }

        break;
    case 7:
#pragma stale_hascall(0, 1)

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
#pragma stale_hascall(0, 1)

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

void ccEnemyS::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyS::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
