// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 53
#pragma name_counter 1011 after 83
#pragma name_counter 900038 after 153
#pragma name_counter 1081 after 155
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyI : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyI(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyI[sizeof(ccEnemyI) == 0x350 ? 1 : -1];
#endif

ccChunkName eix1AnmTbl[11] = {
    "ANM_eix1atc0", "", "", "", "", "", "ANM_eix1nut0", "ANM_eix1mov0", "ANM_eix1dmg0", "ANM_eix1dmg0", "ANM_eix1dwn0",
};

ccChunkName eii1AnmTbl[11] = {
    "ANM_eii1atc0", "", "ANM_eii1mag0", "ANM_eii1mag0", "", "", "ANM_eii1nut0", "ANM_eii1mov0", "ANM_eii1dmg0", "ANM_eii1dmg1", "ANM_eii1dwn0",
};

static ccEnemyWpInfo eix1WpInfo[1] = {
    { "", "OBJ_eixbody", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 100.0f, 1.0f } } },
};

static ccEnemyWpInfo eii1WpInfo[1] = {
    { "", "OBJ_eii1body", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -150.0f, 100.0f, 1.0f } } },
};

static ccEnemyDustInfo eii1DustInfo[3] = {
    { 10, 8, 30, 8, 32, 40, 4.0f, 0.0f, { 50.0f, -50.0f, 0.0f, 1.0f } },
    { 0, 8, 20, 8, 27, 35, 4.0f, 20.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 6, 10, 0, 0, 60, 3.0f, 20.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyI(ccEntryObj* obj);

ccChar* ccEntryEnemyI(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyI(ent);
    return ew;
}

static void ccDestEnemyI(ccEntryObj* obj)
{
    ccEnemyI* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyI*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyI::ccEnemyI(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0xFFFF;



    switch (eneId) {
    case 178:
        eneType = 0;
        break;
    case 179:
    case 180:
    case 181:
    case 182:
    case 183:
        eneType = 1;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, eix1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(1, eii1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 1:
        dc = new ccEnemyDustCtrl(3, eii1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyI;
}

void ccEnemyI::think()
{

    defaultThink();
}

void ccEnemyI::action()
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
#pragma stale_hascall(0, 0, 0, 0, 0, 1)
        if (actCnt == 0) {
            anmNum = 7;
        }
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:

        if (actCnt == 0) {
            anmNum = 7;
        }
        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.03f, 1.0f);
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
        actFollow(baseDirc, 0.02f, 0.5f * maxSpd, 0.06f, 0.0f);
        break;
    case 5:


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
            case 178:
                if (atkCnt == 0) {
                    dirc[2] = mdirc[2] = targetDirc;
                }

                if (atkCnt < 24 && targetDist > 250.0f) {
#pragma stale_hascall(0, 0, 0, 1, 0, 0, 1, 1)
                    actFollow(targetDirc, 0.16f, 40.0f, 0.1f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.16f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default:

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

void ccEnemyI::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyI::note(ccAnmNote* note)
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
