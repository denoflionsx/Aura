// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 109
#pragma name_counter 1067 after 168
#pragma name_counter 900067 after 241
#pragma name_counter 1140 after 243
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyV : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyV(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyV[sizeof(ccEnemyV) == 0x350 ? 1 : -1];
#endif

ccChunkName evx1AnmTbl[11] = {
    "ANM_evx1atc0", "", "", "", "", "", "ANM_evx1nut0", "ANM_evx1mov0", "ANM_evx1dmg0", "ANM_evx1dmg0", "ANM_evx1dwn0",
};

ccChunkName evm1AnmTbl[11] = {
    "ANM_evm1atc0", "", "ANM_evm1mag0", "ANM_evm1mag0", "", "", "ANM_evm1nut0", "ANM_evm1mov0", "ANM_evm1dmg0", "ANM_evm1dmg1", "ANM_evm1dwn0",
};

ccChunkName evb1AnmTbl[11] = {
    "ANM_evb1atc0", "", "ANM_evb1mag0", "ANM_evb1mag0", "", "", "ANM_evb1nut0", "ANM_evb1nut0", "ANM_evb1dmg0", "ANM_evb1dmg0", "ANM_evb1dwn0",
};

ccChunkName evbaAnmTbl[11] = {
    "ANM_evbaatc0", "", "ANM_evbamag0", "ANM_evbamag0", "", "", "ANM_evbanut0", "ANM_evbanut0", "ANM_evbadmg0", "ANM_evbadmg0", "ANM_evbadwn0",
};

ccChunkName evbbAnmTbl[11] = {
    "ANM_evbbatc0", "", "ANM_evbbmag0", "ANM_evbbmag0", "", "", "ANM_evbbnut0", "ANM_evbbnut0", "ANM_evbbdmg0", "ANM_evbbdmg0", "ANM_evbbdwn0",
};

ccChunkName evr1AnmTbl[11] = {
    "ANM_evr1atc0", "ANM_evr1atc1", "ANM_evr1mag0", "ANM_evr1mag0", "", "", "ANM_evr1nut0", "ANM_evr1mov0", "ANM_evr1dmg0", "ANM_evr1dmg1", "ANM_evr1dwn0",
};

ccChunkName evg1AnmTbl[11] = {
    "ANM_evg1atc0", "ANM_evg1atc1", "ANM_evg1mag0", "ANM_evg1mag0", "", "", "ANM_evg1nut0", "ANM_evg1mov0", "ANM_evg1dmg0", "ANM_evg1dmg1", "ANM_evg1dwn0",
};

static ccEnemyWpInfo evx1WpInfo[1] = {
    { "", "OBJ_evx1body", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -200.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo evm1WpInfo[3] = {
    { "", "OBJ_evm1mou1", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { -300.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_evm1head", 0x612, 0.7f, 0.0f, 0, 1, 1, { { 32.0f, -23.0f, 45.0f, 1.0f } } },
    { "", "OBJ_evm1head", 0x612, 0.7f, 0.0f, 0, 1, 1, { { -32.0f, -23.0f, 45.0f, 1.0f } } },
};

static ccEnemyWpInfo evb1WpInfo[4] = {
    { "", "EXT_evb1body01", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evb1body02", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evb1body03", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evb1body", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo evbaWpInfo[4] = {
    { "", "EXT_evbabody03", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbabody01", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbabody07", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbabody02", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo evbbWpInfo[4] = {
    { "", "EXT_evbbbody06", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbbbody01", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbbbody15", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "EXT_evbbbody08", 0x1F92, 0.7f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo evr1WpInfo[3] = {
    { "", "OBJ_evr1body", 0x92, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 500.0f, 100.0f, 1.0f } } },
    { "", "OBJ_evr1body", 0x112, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, -600.0f, 150.0f, 1.0f } } },
    { "", "OBJ_evr1body", 0x612, 1.5f, 0.0f, 0, 1, 1, { { 0.0f, -300.0f, 450.0f, 1.0f } } },
};

static ccEnemyWpInfo evg1WpInfo[5] = {
    { "", "OBJ_t0 head", 0x92, 1.0f, 0.0f, 0, 1, 1, { { 130.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 tail",
      0x15E,
      1.0f,
      -1.0f,
      2,
      24,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 60.0f, -10.0f, 0.0f, 1.0f }, { 120.0f, -30.0f, 0.0f, 1.0f }, { 150.0f, -80.0f, 0.0f, 1.0f } } },
    { "", "OBJ_dummy22", 0x652, 1.5f, 0.0f, 0, 24, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_dummy01",
      0x63E,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { -80.0f, 0.0f, 0.0f, 1.0f }, { -40.0f, 0.0f, 0.0f, 1.0f }, { -10.0f, 0.0f, 0.0f, 1.0f }, { 10.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_dummy06",
      0x63E,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { -80.0f, 0.0f, 0.0f, 1.0f }, { -40.0f, 0.0f, 0.0f, 1.0f }, { -10.0f, 0.0f, 0.0f, 1.0f }, { 10.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo evm1DustInfo[5] = {
    { 10, 8, 30, 8, 20, 28, 3.0f, 0.0f, { 100.0f, 100.0f, 0.0f, 1.0f } }, { 7, 4, 10, 9, 0, 90, 2.8f, 30.0f, { 0.0f, -50.0f, 0.0f, 1.0f } },
    { 6, 3, 10, 9, 0, 90, 2.8f, 30.0f, { 0.0f, -30.0f, 0.0f, 1.0f } },    { 0, 3, 10, 9, 0, 60, 2.8f, 30.0f, { 0.0f, -30.0f, 0.0f, 1.0f } },
    { 2, 3, 10, 9, 0, 90, 2.8f, 30.0f, { 0.0f, -30.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo evr1DustInfo[4] = {
    { 10, 8, 30, 8, 24, 40, 4.0f, 50.0f, { -300.0f, 100.0f, 0.0f, 1.0f } },
    { 0, 8, 20, 4, 12, 44, 4.0f, 200.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 1, 8, 30, 8, 59, 67, 4.0f, 0.0f, { 0.0f, -400.0f, 0.0f, 1.0f } },
    { 7, 4, 20, 12, 0, 90, 3.0f, 60.0f, { 0.0f, -250.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo evg1DustInfo[3] = {
    { 10, 8, 30, 8, 34, 42, 3.0f, 0.0f, { -60.0f, 60.0f, 0.0f, 1.0f } },
    { 6, 3, 10, 12, 0, 85, 2.5f, 30.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 4, 10, 12, 0, 180, 2.5f, 30.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyV(ccEntryObj* obj);

ccChar* ccEntryEnemyV(ccEntry* ent)
{
    ccEnemy* ew;

    ew = new ccEnemyV(ent);
    return ew;
}

static void ccDestEnemyV(ccEntryObj* obj)
{
    ccEnemyV* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyV*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyV::ccEnemyV(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0xFFFF;



    switch (eneId) {
    case 267:
        eneType = 0;
        break;
    case 268:
    case 269:
    case 270:
        eneType = 1;
        break;
    case 271:
    case 272:
    case 273:
        eneType = 2;
        break;
    case 274:
    case 275:
        eneType = 3;
        break;
    case 276:
    case 277:
    case 278:
        eneType = 4;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, evx1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(3, evm1WpInfo, this);
        break;


    case 2:
        switch (eneId) {
        case 271:
            wc = new ccEnemyWeaponCtrl(4, evb1WpInfo, this);
            break;
        case 272:
            wc = new ccEnemyWeaponCtrl(4, evbaWpInfo, this);
            break;
        case 273:
            wc = new ccEnemyWeaponCtrl(4, evbbWpInfo, this);
            break;
        }
        break;


    case 3:
        wc = new ccEnemyWeaponCtrl(3, evr1WpInfo, this);
        break;


    case 4:
        wc = new ccEnemyWeaponCtrl(5, evg1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 1:
        dc = new ccEnemyDustCtrl(5, evm1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(4, evr1DustInfo, this);
        break;
    case 4:
        dc = new ccEnemyDustCtrl(3, evg1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyV;
}

void ccEnemyV::think()
{

    defaultThink();
}

void ccEnemyV::action()
{
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 1)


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

#pragma stale_hascall(0, 0, 0, 1)



        switch (eneType) {
        case 0:
            actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.06f, 1.0f);
            break;
        case 2:
#pragma stale_hascall(0, 0, 0, 1, 0, 0, 1, 0, 1, 1)
            actFollow(targetDirc, 0.005f, 0.5f * maxSpd, 0.06f, 2.0f);
            break;
        case 1:
        case 4:
            actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.06f, 1.5f);
            break;
        case 3:
            actFollow(targetDirc, 0.005f, 0.5f * maxSpd, 0.03f, 0.8f);

            break;
        }
        break;
    case 3:



        if (actCnt == 0) {
            anmNum = 7;
        }

        if (targetFlag) {
#pragma stale_hascall(1, 0, 1)
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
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



        actFollow(baseDirc, 0.01f, 0.6f * maxSpd, 0.06f, 0.0f);
        break;
    case 5:
#pragma stale_hascall(1, 0, 0, 1)

        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.2f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.2f);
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





            switch (eneId) {
            case 267:

                if (atkCnt < 32 && targetDist > 200.0f) {

                    actFollow(targetDirc, 0.125f, 40.0f, 0.1f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default:
#pragma stale_hascall(1, 0, 0, 1)

                actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                break;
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
    }
}

void ccEnemyV::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyV::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
