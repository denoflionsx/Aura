// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 71
#pragma name_counter 1029 after 113
#pragma name_counter 900050 after 190
#pragma name_counter 1106 after 192
#include "source/enemy_entry.h"
#include "math.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyW : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyW(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyW[sizeof(ccEnemyW) == 0x350 ? 1 : -1];
#endif

ccChunkName ewx1AnmTbl[11] = {
    "ANM_ewx1atc0", "", "", "", "", "", "ANM_ewx1nut0", "ANM_ewx1nut0", "ANM_ewx1dmg0", "ANM_ewx1dmg0", "ANM_ewx1dwn0",
};

ccChunkName eww1AnmTbl[11] = {
    "ANM_eww1atc0", "", "ANM_eww1mag0", "ANM_eww1mag0", "", "", "ANM_eww1nut0", "ANM_eww1nut0", "ANM_eww1dmg0", "ANM_eww1dmg0", "ANM_eww1dwn0",
};

ccChunkName ewp1AnmTbl[11] = {
    "ANM_ewp1atc0", "ANM_ewp1atc1", "ANM_ewp1mag0", "ANM_ewp1mag0", "ANM_ewp1ski0", "", "ANM_ewp1nut0", "ANM_ewp1mov0", "ANM_ewp1dmg0", "ANM_ewp1dmg1", "ANM_ewp1dwn0",
};

ccChunkName ewi1AnmTbl[11] = {
    "ANM_ewi1atc0", "ANM_ewi1atc1", "ANM_ewi1mag0", "ANM_ewi1mag0", "", "", "ANM_ewi1nut0", "ANM_ewi1mov0", "ANM_ewi1dmg0", "ANM_ewi1dmg1", "ANM_ewi1dwn0",
};

static ccEnemyWpInfo ewx1WpInfo[1] = {
    { "",
      "OBJ_ewx1bod1",
      0x1992,
      1.0f,
      0.0f,
      0,
      1,
      1,
      { { -200.0f, 30.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eww1WpInfo[1] = {
    { "", "OBJ_eww1bod01", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -200.0f, 300.0f, 1.0f } } },
};

static ccEnemyWpInfo ewp1WpInfo[2] = {
    { "",
      "OBJ_t0 l hand",
      0x1FDE,
      1.0f,
      -1.0f,
      4,
      12,
      4,
      { { 72.0f, 10.0f, -55.0f, 1.0f }, { 68.0f, 10.0f, -88.0f, 1.0f }, { 65.0f, 10.0f, -180.0f, 1.0f }, { 50.0f, 10.0f, -210.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x1FDE,
      1.0f,
      -1.0f,
      4,
      12,
      4,
      { { 72.0f, 10.0f, 55.0f, 1.0f }, { 68.0f, 10.0f, 88.0f, 1.0f }, { 65.0f, 10.0f, 180.0f, 1.0f }, { 50.0f, 10.0f, 210.0f, 1.0f } } },
};

static ccEnemyWpInfo ewi1WpInfo[2] = {
    { "",
      "OBJ_ewi1swo0",
      0x19D6,
      1.0f,
      -1.0f,
      3,
      12,
      4,
      { { 0.0f, -30.0f, -10.0f, 1.0f }, { 0.0f, -110.0f, -20.0f, 1.0f }, { 0.0f, -200.0f, -65.0f, 1.0f }, { 0.0f, -285.0f, -10.0f, 1.0f } } },
    { "",
      "OBJ_ewi1swo0",
      0x63E,
      1.0f,
      -1.0f,
      8,
      12,
      4,
      { { 0.0f, -285.0f, 100.0f, 1.0f }, { 0.0f, -200.0f, -65.0f, 1.0f }, { 0.0f, -30.0f, -10.0f, 1.0f }, { 0.0f, -110.0f, -20.0f, 1.0f } } },
};

static ccEnemyDustInfo ewp1DustInfo[1] = {
    { 10, 8, 30, 8, 58, 72, 4.0f, 50.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ewi1DustInfo[2] = {
    { 10, 8, 30, 8, 18, 26, 4.0f, 50.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 10, 8, 20, 1, 53, 53, 3.0f, 0.0f, { -185.0f, -185.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyW(ccEntryObj* obj);

ccChar* ccEntryEnemyW(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyW(ent);
    return ew;
}

static void ccDestEnemyW(ccEntryObj* obj)
{
    ccEnemyW* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyW*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyW::ccEnemyW(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 279:
        eneType = 0;
        break;
    case 280:
    case 281:
        eneType = 1;
        break;
    case 282:
    case 283:
    case 284:
        eneType = 2;
        break;
    case 285:
    case 286:
    case 287:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {
    case 0:
        wc = new ccEnemyWeaponCtrl(1, ewx1WpInfo, this);
        break;
    case 1:
        wc = new ccEnemyWeaponCtrl(1, eww1WpInfo, this);
        break;
    case 2:
        wc = new ccEnemyWeaponCtrl(2, ewp1WpInfo, this);
        break;
    case 3:
        wc = new ccEnemyWeaponCtrl(2, ewi1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 2:
        dc = new ccEnemyDustCtrl(1, ewp1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(2, ewi1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyW;
}

void ccEnemyW::think()
{

    defaultThink();
}

void ccEnemyW::action()
{



    switch (actNum) {
    case 0:
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 1)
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
            ccSetRadDisperse(&targetDirc, 3.1415927f);
        }

#pragma stale_hascall(1, 0, 1, 1)


        actFollow(targetDirc, 0.004f, 0.5f * maxSpd, 0.06f, 1.0f);

        break;
    case 3:

        if (actCnt == 0) {
            actCnt++;
            anmNum = 7;
        }

#pragma stale_hascall(0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.02f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:

        if (actCnt == 0) {
            anmNum = 7;

            optFlag0 = ccRand() & 1;
            optFlag1 = ccRand() & 1;
        }



























        actEscape();

        break;
    case 4:



        if (actCnt == 0) {
            anmNum = 7;
        }



        actFollow(baseDirc, 0.06f, 0.8f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:


        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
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




            switch (eneType) {
            case 0:
            case 1:
                if (atkNum == 0) {
#pragma stale_hascall(1, 1, 0, 1, 0, 0, 0, 1)
                    actFollow(targetDirc, 0.08f, 1.2f * maxSpd, 0.2f, 1.0f);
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



        if (actCnt == 0) {
            anmNum = 8;
            actCnt++;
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







    switch (eneType) {
    case 0:
    case 1:
        switch (actNum) {
        case 6:




            if (atkNum == 0) {

                radCnt = DEG2RAD(RAD2DEG(radCnt) + 291);
            }
            break;
        case 8:
        case 9:
#pragma stale_hascall(0, 1)



            ccSetDist(&zoffs, 0.0f, 0.1f);
            break;
        default:



            radCnt = DEG2RAD(RAD2DEG(radCnt) + 584);
            zoffs = 100.0f + 60.0f * sinf(radCnt);
            break;
        }
        break;
    }




    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyW::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyW::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
