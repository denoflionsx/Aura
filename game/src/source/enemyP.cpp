// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 74
#pragma name_counter 1032 after 118
#pragma name_counter 900052 after 190
#pragma name_counter 1104 after 192
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyP : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyP(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyP[sizeof(ccEnemyP) == 0x350 ? 1 : -1];
#endif

ccChunkName epx1AnmTbl[11] = {
    "ANM_epx1atc0", "", "", "", "", "", "ANM_epx1nut0", "ANM_epx1mov0", "ANM_epx1dmg0", "ANM_epx1dmg0", "ANM_epx1dwn0",
};

ccChunkName epg1AnmTbl[11] = {
    "ANM_epg1atc0", "", "ANM_epg1mag0", "ANM_epg1mag0", "", "", "ANM_epg1nut0", "ANM_epg1mov0", "ANM_epg1dmg0", "ANM_epg1dmg0", "ANM_epg1dwn0",
};

ccChunkName epw1AnmTbl[11] = {
    "ANM_epw1atc0", "ANM_epw1atc1", "ANM_epw1mag0", "ANM_epw1mag0", "", "", "ANM_epw1nut0", "ANM_epw1mov0", "ANM_epw1dmg0", "ANM_epw1dmg1", "ANM_epw1dwn0",
};

ccChunkName epm1AnmTbl[11] = {
    "ANM_epm1atc0", "ANM_epm1atc1", "ANM_epm1mag0", "ANM_epm1mag0", "", "", "ANM_epm1nut0", "ANM_epm1mov0", "ANM_epm1dmg0", "ANM_epm1dmg1", "ANM_epm1dwn0",
};

static ccEnemyWpInfo epx1WpInfo[1] = {
    { "", "OBJ_epx1body", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { -60.0f, 0.0f, 150.0f, 1.0f } } },
};

static ccEnemyWpInfo epg1WpInfo[1] = {
    { "", "OBJ_epg1body1", 0x1F92, 0.5f, 0.0f, 0, 1, 1, { { 0.0f, 100.0f, 120.0f, 1.0f } } },
};

static ccEnemyWpInfo epw1WpInfo[2] = {
    { "", "OBJ_t0 l finger0", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 100.0f, -50.0f, -50.0f, 1.0f } } },
    { "", "OBJ_t0 r finger0", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 100.0f, -50.0f, 50.0f, 1.0f } } },
};

static ccEnemyWpInfo epm1WpInfo[2] = {
    { "", "OBJ_t0 l hand", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 120.0f, 20.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 120.0f, 20.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo epw1DustInfo[1] = {
    { 10, 8, 30, 8, 64, 80, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo epm1DustInfo[1] = {
    { 10, 8, 30, 8, 56, 79, 5.0f, 0.0f, { 100.0f, 200.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyP(ccEntryObj* obj);

ccChar* ccEntryEnemyP(ccEntry* ent)
{
    ccEnemy* ew;

    ew = new ccEnemyP(ent);
    return ew;
}

static void ccDestEnemyP(ccEntryObj* obj)
{
    ccEnemyP* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyP*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyP::ccEnemyP(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0xFFFF;



    switch (eneId) {
    case 218:
        eneType = 0;
        break;
    case 219:
    case 220:
    case 221:
        eneType = 1;
        break;
    case 222:
    case 223:
    case 224:
    case 225:
        eneType = 2;
        break;
    case 226:
    case 227:
    case 228:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, epx1WpInfo, this);
        break;



    case 1:
        wc = new ccEnemyWeaponCtrl(1, epg1WpInfo, this);
        break;



    case 2:
        wc = new ccEnemyWeaponCtrl(2, epw1WpInfo, this);
        break;



    case 3:
        wc = new ccEnemyWeaponCtrl(2, epm1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {

    case 2:
        dc = new ccEnemyDustCtrl(1, epw1DustInfo, this);
        break;

    case 3:
        dc = new ccEnemyDustCtrl(1, epm1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyP;
}

void ccEnemyP::think()
{

    defaultThink();
}

void ccEnemyP::action()
{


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

#pragma stale_hascall(0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1)


        switch (eneType) {
        case 0:
        case 1:
        case 3: {
        }
            actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.05f, 1.0f);
            break;
        case 2:
            actFollow(targetDirc, 0.005f, 0.5f * maxSpd, 0.03f, 1.0f);
            break;
        }

        break;
    case 3:
#pragma stale_hascall(0, 0, 0, 1, 1)
        if (actCnt == 0) {
            anmNum = 7;
        }
        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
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
        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(1, 0, 0, 1)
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




            switch (eneId) {
            case 218:
                if (atkCnt < 16) {
#pragma stale_hascall(0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1)
                    actFollow(targetDirc, 0.08f, 40.0f, 0.3f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default: {
            }
                actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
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
#pragma stale_hascall(0, 1)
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

void ccEnemyP::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyP::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
