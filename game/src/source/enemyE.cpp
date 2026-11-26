// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 76
#pragma name_counter 1034 after 121
#pragma name_counter 900053 after 204
#pragma name_counter 1117 after 206
#include "source/enemy_entry.h"
#include "libvu0.h"
#include "source/calc.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyE : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyE(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyE[sizeof(ccEnemyE) == 0x350 ? 1 : -1];
#endif

ccChunkName eex1AnmTbl[11] = {
    "ANM_eex1atc0", "", "", "", "", "", "ANM_eex1nut0", "ANM_eex1mov0", "ANM_eex1dmg0", "ANM_eex1dmg1", "ANM_eex1dwn0",
};

ccChunkName eer1AnmTbl[11] = {
    "ANM_eer1atc0", "ANM_eer1atc1", "ANM_eer1mag0", "ANM_eer1mag0", "", "", "ANM_eer1nut0", "ANM_eer1nut0", "ANM_eer1dmg0", "ANM_eer1dmg1", "ANM_eer1dwn0",
};

ccChunkName eee1AnmTbl[11] = {
    "ANM_eee1atc0", "ANM_eee1atc1", "ANM_eee1mag0", "ANM_eee1mag0", "", "", "ANM_eee1nut0", "ANM_eee1mov0", "ANM_eee1dmg0", "ANM_eee1dmg1", "ANM_eee1dwn0",
};

ccChunkName eet1AnmTbl[11] = {
    "ANM_eet1atc0", "ANM_eet1atc1", "ANM_eet1mag0", "ANM_eet1mag0", "", "", "ANM_eet1nut0", "ANM_eet1mov0", "ANM_eet1dmg0", "ANM_eet1dmg1", "ANM_eet1dwn0",
};

static ccEnemyWpInfo eex1WpInfo[1] = {
    { "", "OBJ_eex1body", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { -50.0f, -75.0f, 125.0f, 1.0f } } },
};

static ccEnemyWpInfo eer1WpInfo[5] = {
    { "", "OBJ_eer1roc1", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 100.0f, 1.0f } } },
    { "", "OBJ_eer1roc2", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 100.0f, 1.0f } } },
    { "", "OBJ_eer1body", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -150.0f, 50.0f, 1.0f } } },
    { "", "OBJ_eer1body", 0x612, 0.8f, 0.0f, 0, 1, 1, { { 45.0f, -80.0f, 255.0f, 1.0f } } },
    { "", "OBJ_eer1body", 0x612, 0.8f, 0.0f, 0, 1, 1, { { -45.0f, -80.0f, 255.0f, 1.0f } } },
};

static ccEnemyWpInfo eee1WpInfo[3] = {
    { "", "OBJ_t0 l finger0", 0x1992, 1.5f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 50.0f, 1.0f } } },
    { "", "OBJ_t0 r finger0", 0x1992, 1.5f, 0.0f, 0, 1, 1, { { -100.0f, 0.0f, 50.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 2.0f, 0.0f, 0, 1, 1, { { 15.0f, 100.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eet1WpInfo[4] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 180.0f, 55.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 head",
      0xDE,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 100.0f, 55.0f, 90.0f, 1.0f }, { 180.0f, 55.0f, 40.0f, 1.0f }, { 180.0f, 55.0f, -40.0f, 1.0f }, { 100.0f, 55.0f, -90.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.6f, 0.0f, 0, 1, 1, { { 90.0f, -3.0f, 70.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.6f, 0.0f, 0, 1, 1, { { 90.0f, -3.0f, -70.0f, 1.0f } } },
};

static ccEnemyDustInfo eer1DustInfo[2] = {
    { 10, 8, 30, 8, 24, 32, 4.0f, 0.0f, { 0.0f, 200.0f, 0.0f, 1.0f } },
    { 0, 3, 30, 2, 26, 30, 4.0f, 0.0f, { 0.0f, -250.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eet1DustInfo[12] = {
    { 10, 8, 30, 8, 64, 80, 5.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },       { 0, 8, 20, 8, 32, 84, 4.0f, 150.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 1, 8, 20, 8, 33, 41, 4.0f, 50.0f, { 170.0f, -200.0f, 0.0f, 1.0f } },  { 1, 8, 20, 8, 33, 41, 4.0f, 50.0f, { -170.0f, -200.0f, 0.0f, 1.0f } },
    { 2, 8, 20, 16, 3, 40, 4.0f, 50.0f, { 180.0f, -100.0f, 0.0f, 1.0f } },  { 2, 8, 20, 16, 7, 40, 4.0f, 50.0f, { -180.0f, -100.0f, 0.0f, 1.0f } },
    { 2, 8, 20, 8, 78, 86, 4.0f, 50.0f, { 180.0f, -100.0f, 0.0f, 1.0f } },  { 2, 8, 20, 8, 78, 86, 4.0f, 50.0f, { -180.0f, -100.0f, 0.0f, 1.0f } },
    { 7, 8, 20, 1, 78, 45, 4.0f, 50.0f, { 170.0f, -250.0f, 0.0f, 1.0f } },  { 7, 8, 20, 1, 0, 45, 4.0f, 50.0f, { 170.0f, 150.0f, 0.0f, 1.0f } },
    { 7, 8, 20, 1, 45, 90, 4.0f, 50.0f, { -170.0f, -250.0f, 0.0f, 1.0f } }, { 7, 8, 20, 1, 45, 90, 4.0f, 50.0f, { -170.0f, 150.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyE(ccEntryObj* obj);

ccChar* ccEntryEnemyE(ccEntry* ent)
{
    ccEnemy* ew;

    ew = new ccEnemyE(ent);
    return ew;
}

static void ccDestEnemyE(ccEntryObj* obj)
{
    ccEnemyE* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyE*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyE::ccEnemyE(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0xFFFF;



    switch (eneId) {
    case 104:
        eneType = 0;
        break;
    case 105:
    case 106:
    case 107:
        eneType = 1;
        break;
    case 108:
    case 109:
    case 110:
    case 111:
    case 112:
        eneType = 2;
        break;
    case 113:
    case 114:
    case 115:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {



    case 0:
        wc = new ccEnemyWeaponCtrl(1, eex1WpInfo, this);
        break;



    case 1:
        wc = new ccEnemyWeaponCtrl(5, eer1WpInfo, this);
        break;



    case 2:
        wc = new ccEnemyWeaponCtrl(3, eee1WpInfo, this);
        break;



    case 3:
        wc = new ccEnemyWeaponCtrl(4, eet1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {

    case 1:
        dc = new ccEnemyDustCtrl(2, eer1DustInfo, this);
        break;


    case 3:
        dc = new ccEnemyDustCtrl(8, eet1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyE;
}

void ccEnemyE::think()
{

    defaultThink();
}

void ccEnemyE::action()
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

#pragma stale_hascall(0, 0, 0, 0, 0, 1)









        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        switch (eneType) {
        case 0:
            actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.03f, 1.0f);
            break;
        case 1:
            actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.03f, 1.0f);
            break;
        case 3:
        case 2:

            actFollow(targetDirc, 0.005f, 0.5f * maxSpd, 0.03f, 0.5f);
            break;
        }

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

        switch (eneType) {
        case 0:
        case 1:
        case 3:

            actEscape();
            break;
        case 2:



            if (actCnt == 0) {

                optFlag0 = ccRand() & 1;
            }


            switch (optFlag0) {
            case 0:
                actEscape(1, 0.5f);
                break;
            case 1:
                actEscape(2, 0.5f);
                break;
            }
            break;
        }
        break;
    case 4:

        if (actCnt == 0) {
            anmNum = 7;
        }



        actFollow(baseDirc, 0.01f, 0.6f * maxSpd, 0.06f, 0.0f);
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





            switch (eneType) {
            case 0:

                if (atkCnt < 32 && targetDist > 200.0f) {


                    actFollow(targetDirc, 0.125f, 40.0f, 0.1f, 0.0f);
                }
                else {
#pragma stale_hascall(1, 0, 0, 1)
                    actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
                }
                break;
            case 1:


                actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                break;
            default:
#pragma stale_hascall(0, 0, 1, 1)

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

void ccEnemyE::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

inline ccObj* FindObj(const char* name, ccClump* c)
{
    return (ccObj*)c->GetObjAdrsF(name, 0, 0);
}

static ccChunkName footObjTbl[4] = {
    "OBJ_t0 l finger0",
    "OBJ_t0 l toe0",
    "OBJ_t0 r finger0",
    "OBJ_t0 r toe0",
};

void ccEnemyE::note(ccAnmNote* note)
{
    ccObj* lobj;
    ccEnemyDustInfo* linf;
    sceVu0FVECTOR lpos;
    int i;
    if (wc) {
        wc->note(this, note);
    }












    if (eneType == 3 && anmNum == 7 && (note->event == 1 || note->event == 2)) {












        if (frameNum < 46) {


            for (i = 0; i < 2; i++) {
                linf = &eet1DustInfo[i + 8];
                lobj = FindObj(footObjTbl[i], clump);

                if (lobj) {
                    sceVu0CopyVector(lpos, lobj->lwMatrix[3]);
                    ccEnemyEffDustRing(lpos, linf->scale, linf->radius, linf->div, linf->life, eneSmoke);
                }
            }
        }
        else {

            for (i = 0; i < 2; i++) {
                linf = &eet1DustInfo[i + 10];
                lobj = FindObj(footObjTbl[i + 2], clump);

                if (lobj) {
                    sceVu0CopyVector(lpos, lobj->lwMatrix[3]);
                    ccEnemyEffDustRing(lpos, linf->scale, linf->radius, linf->div, linf->life, eneSmoke);
                }
            }
        }
    }
}
