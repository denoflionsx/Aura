// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 85
#pragma name_counter 1043 after 136
#pragma name_counter 1089 after 181
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyZ : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyZ(ccEntry* ent);
    void think();
    void action();
    void moveEZ();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyZ[sizeof(ccEnemyZ) == 0x350 ? 1 : -1];
#endif

ccChunkName ezx1AnmTbl[11] = {
    "ANM_ezx1atc0", "", "", "", "", "", "ANM_ezx1nut0", "ANM_ezx1mov0", "ANM_ezx1dmg0", "ANM_ezx1dmg1", "ANM_ezx1dwn0",
};

ccChunkName eza1AnmTbl[11] = {
    "ANM_eza1atc0", "ANM_eza1atc1", "ANM_eza1mag0", "ANM_eza1mag0", "", "", "ANM_eza1nut0", "ANM_eza1mov0", "ANM_eza1dmg0", "ANM_eza1dmg1", "ANM_eza1dwn0",
};

ccChunkName ezb1AnmTbl[11] = {
    "ANM_ezb1atc0", "ANM_ezb1atc1", "ANM_ezb1mag0", "ANM_ezb1mag0", "", "", "ANM_ezb1nut0", "ANM_ezb1mov0", "ANM_ezb1dmg0", "ANM_ezb1dmg1", "ANM_ezb1dwn0",
};

ccChunkName ezc1AnmTbl[11] = {
    "ANM_ezc1atc0", "ANM_ezc1atc1", "ANM_ezc1mag0", "ANM_ezc1mag0", "", "", "ANM_ezc1nut0", "ANM_ezc1mov0", "ANM_ezc1dmg0", "ANM_ezc1dmg1", "ANM_ezc1dwn0",
};

static ccEnemyWpInfo ezx1WpInfo[1] = {
    { "", "OBJ_eza1bm03", 0x1992, 2.0f, 0.0f, 0, 1, 1, { { 0.0f, -200.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eza1WpInfo[5] = {
    { "",
      "OBJ_t0 tail",
      0xD6,
      1.0f,
      0.0f,
      4,
      16,
      4,
      { { 0.0f, 60.0f, 0.0f, 1.0f }, { 80.0f, 10.0f, 0.0f, 1.0f }, { 140.0f, -60.0f, 0.0f, 1.0f }, { 180.0f, -160.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 tail",
      0x156,
      1.0f,
      -1.0f,
      8,
      16,
      4,
      { { 0.0f, 40.0f, 0.0f, 1.0f }, { 65.0f, 40.0f, 0.0f, 1.0f }, { 115.0f, -20.0f, 0.0f, 1.0f }, { 155.0f, -100.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l hand", 0x612, 1.2f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x612, 1.2f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_eza1bub14", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -50.0f, 1.0f } } },
};

static ccEnemyWpInfo ezb1WpInfo[4] = {
    { "",
      "OBJ_t0 l forearm",
      0x19DE,
      1.0f,
      0.0f,
      2,
      28,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 10.0f, 0.0f, 1.0f }, { 140.0f, -10.0f, 0.0f, 1.0f }, { 180.0f, -40.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r forearm",
      0x19DE,
      1.0f,
      0.0f,
      2,
      28,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 10.0f, 0.0f, 1.0f }, { 140.0f, -10.0f, 0.0f, 1.0f }, { 180.0f, -40.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 l hand",
      0x63E,
      1.0f,
      0.0f,
      2,
      28,
      4,
      { { -70.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 70.0f, 0.0f, 0.0f, 1.0f }, { 90.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x63E,
      1.0f,
      0.0f,
      2,
      28,
      4,
      { { -70.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 70.0f, 0.0f, 0.0f, 1.0f }, { 90.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ezc1WpInfo[4] = {
    { "",
      "OBJ_t0 l finger0",
      0x19DE,
      1.2f,
      0.0f,
      2,
      16,
      4,
      { { -20.0f, 0.0f, 10.0f, 1.0f }, { 30.0f, 0.0f, 30.0f, 1.0f }, { 220.0f, 0.0f, 30.0f, 1.0f }, { 310.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r finger0",
      0x19DE,
      1.2f,
      0.0f,
      2,
      16,
      4,
      { { -20.0f, 0.0f, -10.0f, 1.0f }, { 30.0f, 0.0f, -30.0f, 1.0f }, { 220.0f, 0.0f, -30.0f, 1.0f }, { 310.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 l finger0",
      0x63E,
      1.5f,
      -0.5f,
      2,
      16,
      4,
      { { -20.0f, 0.0f, 10.0f, 1.0f }, { 30.0f, 0.0f, 30.0f, 1.0f }, { 220.0f, 0.0f, 30.0f, 1.0f }, { 310.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r finger0",
      0x63E,
      1.5f,
      -0.5f,
      2,
      16,
      4,
      { { -20.0f, 0.0f, -10.0f, 1.0f }, { 30.0f, 0.0f, -30.0f, 1.0f }, { 220.0f, 0.0f, -30.0f, 1.0f }, { 310.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo ezx1DustInfo[1] = {
    { 10, 4, 30, 8, 48, 56, 2.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eza1DustInfo[1] = {
    { 10, 8, 30, 8, 31, 39, 3.0f, 50.0f, { -50.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ezc1DustInfo[3] = {
    { 10, 8, 30, 8, 90, 98, 4.0f, 0.0f, { 0.0f, 100.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 0, 20, 2.0f, 10.0f, { 90.0f, -180.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 20, 40, 2.0f, 10.0f, { -100.0f, -180.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyZ(ccEntryObj* obj);

ccChar* ccEntryEnemyZ(ccEntry* ent)
{
    ccEnemy* ew;

    ew = new ccEnemyZ(ent);
    return ew;
}

static void ccDestEnemyZ(ccEntryObj* obj)
{
    ccEnemyZ* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyZ*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyZ::ccEnemyZ(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 288:
        eneType = 0;
        break;
    case 289:
    case 290:
    case 291:
        eneType = 1;
        break;
    case 292:
    case 293:
    case 294:
    case 295:
    case 296:
        eneType = 2;
        break;
    case 297:
    case 298:
    case 299:
    case 300:
    case 301:
    case 302:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {
    case 0:
        wc = new ccEnemyWeaponCtrl(1, ezx1WpInfo, this);
        break;
    case 1:
        wc = new ccEnemyWeaponCtrl(5, eza1WpInfo, this);
        break;
    case 2:
        wc = new ccEnemyWeaponCtrl(4, ezb1WpInfo, this);
        break;
    case 3:
        wc = new ccEnemyWeaponCtrl(4, ezc1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 0:
        dc = new ccEnemyDustCtrl(1, ezx1DustInfo, this);
        break;
    case 1:
        dc = new ccEnemyDustCtrl(1, eza1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(3, ezc1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyZ;
}

void ccEnemyZ::think()
{

    defaultThink();
}

void ccEnemyZ::action()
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















    moveEZ();






    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyZ::moveEZ()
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
#pragma stale_hascall(0, 0, 1, 1)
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
#pragma stale_hascall(0, 1)

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

void ccEnemyZ::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyZ::note(ccAnmNote* note)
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
