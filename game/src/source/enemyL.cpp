// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 967 after 111
#pragma name_counter 900111 after 300
#pragma name_counter 1156 after 429
#pragma name_counter 900240 after 483
#pragma name_counter 1210 after 484
#pragma name_counter 1724 after 920
#include "portability.h"
#include "source/calc.h"
#include "source/common.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"
#include "source/enemy_entry.h"
#include "source/enetable.h"
#include "source/player.h"
#include "source/vector.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sysmem.h"
#include "system/system.h"

#include "math.h"
#include "string.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
#endif

extern const ulong alphaBlendTbl[];

class ccEnemyL : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;
    /* 0x348 */ ccEnemyBreath* br;
    /* 0x34C */ int elgType;
    /* 0x350 */ ccObj* bobj0;
    /* 0x354 */ ccObj* bobj1;
    /* 0x358 */ ccModelDmaST* stBuf0;
    /* 0x35C */ unsigned short surfaceDeg;
    /* 0x35E */ unsigned short attackType;
    /* 0x360 */ unsigned short damageDeg;
    /* 0x362 */ unsigned short damageNum;
    /* 0x364 */ unsigned short damageCnt;
    /* 0x366 */ unsigned short damageBlink;
    /* 0x368 */ float springCnt;
    /* 0x36C */ float springDec;
    /* 0x370 */ float springZoom;
    /* 0x380 */ sceVu0FVECTOR scale;
    /* 0x390 */ signed short scaleDeg[4];
    /* 0x398 */ float scaleOfs;
    /* 0x39C */ unsigned char lgtFlag : 1;
    /* 0x39E */ signed short lgtDeg;
    /* 0x3A0 */ ccOmniLight* lgt[2];

    ccEnemyL(ccEntry* ent);
    void think();
    void action();
    void moveEL();
    void moveEL2();
    void exclusive();
    void exclELW();
    void exclELD();
    void animScale();
    void animColor();
    void animTexture();
    void setLight();
    void delLight();
    void setExtendSkill();
    void initELG();
    void moveELG();
    void dispELG();
    void exclELG();
    void note(ccAnmNote* note);
#ifdef PC_PORT
    unsigned char pcDrawsInExclusive()
    {
        return eneType == 3; // dispELG, from exclusive()
    }
#endif
}; /* size 0x3b0 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyL[sizeof(ccEnemyL) == 0x3b0 ? 1 : -1];
#endif

ccChunkName elx1AnmTbl[11] = {
    "ANM_elx1atc0", "", "", "", "", "", "ANM_elx1nut0", "ANM_elx1mov0", "ANM_elx1dmg0", "ANM_elx1dmg1", "ANM_elx1dwn0",
};

ccChunkName ell1AnmTbl[11] = {
    "ANM_ell1atc0", "ANM_ell1atc1", "", "", "ANM_ell1ski0", "", "ANM_ell1nut0", "ANM_ell1mov0", "ANM_ell1dmg0", "ANM_ell1dmg1", "ANM_ell1dwn0",
};

ccChunkName elw1AnmTbl[11] = {
    "ANM_elw1atc0", "ANM_elw1atc1", "ANM_elw1mag0", "ANM_elw1mag0", "ANM_elw1ski0", "", "ANM_elw1nut0", "ANM_elw1mov0", "ANM_elw1dmg0", "ANM_elw1dmg1", "ANM_elw1dwn0",
};

ccChunkName elwaAnmTbl[11] = {
    "ANM_elwaatc0", "ANM_elwaatc1", "ANM_elwamag0", "ANM_elwamag0", "ANM_elwaski0", "", "ANM_elwanut0", "ANM_elwamov0", "ANM_elwadmg0", "ANM_elwadmg1", "ANM_elwadwn0",
};

ccChunkName eldfAnmTbl[11] = {
    "ANM_eldfatc0", "", "ANM_eldfmag0", "ANM_eldfmag0", "ANM_eldfski0", "ANM_eldfski1", "ANM_eldfnut0", "ANM_eldfmov0", "ANM_eldfdmg0", "ANM_eldfdmg1", "ANM_eldfdwn0",
};

ccChunkName eldaAnmTbl[11] = {
    "ANM_eldaatc0", "", "ANM_eldamag0", "ANM_eldamag0", "ANM_eldaski0", "ANM_eldaski1", "ANM_eldanut0", "ANM_eldamov0", "ANM_eldadmg0", "ANM_eldadmg1", "ANM_eldadwn0",
};

ccChunkName eldwAnmTbl[11] = {
    "ANM_eldwatc0", "", "ANM_eldwmag0", "ANM_eldwmag0", "ANM_eldwski0", "ANM_eldwski1", "ANM_eldwnut0", "ANM_eldwmov0", "ANM_eldwdmg0", "ANM_eldwdmg1", "ANM_eldwdwn0",
};

ccChunkName eldeAnmTbl[11] = {
    "ANM_eldeatc0", "", "ANM_eldemag0", "ANM_eldemag0", "ANM_eldeski0", "ANM_eldeski1", "ANM_eldenut0", "ANM_eldemov0", "ANM_eldedmg0", "ANM_eldedmg1", "ANM_eldedwn0",
};

ccChunkName eldlAnmTbl[11] = {
    "ANM_eldlatc0", "", "ANM_eldlmag0", "ANM_eldlmag0", "ANM_eldlski0", "ANM_eldlski1", "ANM_eldlnut0", "ANM_eldlmov0", "ANM_eldldmg0", "ANM_eldldmg1", "ANM_eldldwn0",
};

ccChunkName elddAnmTbl[11] = {
    "ANM_elddatc0", "", "ANM_elddmag0", "ANM_elddmag0", "ANM_elddski0", "ANM_elddski1", "ANM_elddnut0", "ANM_elddmov0", "ANM_eldddmg0", "ANM_eldddmg1", "ANM_eldddwn0",
};

ccChunkName eldzAnmTbl[11] = {
    "ANM_eldzatc0", "", "ANM_eldzmag0", "ANM_eldzmag0", "ANM_eldzski0", "ANM_eldzski1", "ANM_eldznut0", "ANM_eldzmov0", "ANM_eldzdmg0", "ANM_eldzdmg1", "ANM_eldzdwn0",
};

ccChunkName elgxAnmTbl[11] = {
    "ANM_elgxatc0", "", "ANM_elgxmag0", "ANM_elgxmag0", "", "", "ANM_elgxnut0", "ANM_elgxnut0", "ANM_elgxdmg0", "ANM_elgxdmg1", "ANM_elgxdwn0",
};

ccChunkName elg1AnmTbl[11] = {
    "ANM_elg1atc0", "", "ANM_elg1mag0", "ANM_elg1mag0", "", "", "ANM_elg1nut0", "ANM_elg1nut0", "ANM_elg1dmg0", "ANM_elg1dmg0", "ANM_elg1dwn0",
};

ccChunkName elgaAnmTbl[11] = {
    "ANM_elgaatc0", "", "ANM_elgamag0", "ANM_elgamag0", "", "", "ANM_elganut0", "ANM_elganut0", "ANM_elgadmg0", "ANM_elgadmg0", "ANM_elgadwn0",
};

static ccEnemyWpInfo elx1WpInfo[1] = {
    { "", "OBJ_t0 head", 0x1992, 0.5f, 0.0f, 0, 1, 1, { { 25.0f, 75.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ell1WpInfo[4] = {
    { "", "OBJ_t0 l hand", 0x1992, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x1992, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x1992, 0.6f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_sword",
      0x1B6,
      0.6f,
      -1.0f,
      2,
      12,
      4,
      { { 0.0f, -20.0f, 0.0f, 1.0f }, { 0.0f, -50.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -165.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo elw1WpInfo[5] = {
    { "", "OBJ_t0 head", 0x92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 80.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 tail2",
      0x65E,
      1.0f,
      -1.0f,
      1,
      12,
      4,
      { { -100.0f, -50.0f, 0.0f, 1.0f }, { -30.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 0.0f, 0.0f, 1.0f }, { 200.0f, -30.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 tail2",
      0x15E,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { -100.0f, -50.0f, 0.0f, 1.0f }, { -30.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 0.0f, 0.0f, 1.0f }, { 200.0f, -40.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.7f, 0.0f, 0, 1, 1, { { 10.0f, 13.0f, 20.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.7f, 0.0f, 0, 1, 1, { { 10.0f, 13.0f, -20.0f, 1.0f } } },
};

static ccEnemyWpInfo eldfWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 110.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 40.0f, 30.0f, 20.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 40.0f, 30.0f, -20.0f, 1.0f } } },
};

static ccEnemyWpInfo eldaWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 110.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 55.0f, 55.0f, 110.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 55.0f, 55.0f, -110.0f, 1.0f } } },
};

static ccEnemyWpInfo eldwWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 110.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 38.0f, 50.0f, 20.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 38.0f, 50.0f, -20.0f, 1.0f } } },
};

static ccEnemyWpInfo eldeWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 0.7f, 0.0f, 0, 1, 1, { { 30.0f, 100.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 50.0f, 42.0f, 30.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 50.0f, 42.0f, -30.0f, 1.0f } } },
};

static ccEnemyWpInfo eldlWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 110.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 52.0f, 30.0f, 20.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 52.0f, 30.0f, -20.0f, 1.0f } } },
};

static ccEnemyWpInfo elddWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 50.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 40.0f, 25.0f, 25.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 40.0f, 25.0f, -25.0f, 1.0f } } },
};

static ccEnemyWpInfo eldzWpInfo[3] = {
    { "", "OBJ_t0 head", 0x192, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 60.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 15.0f, 25.0f, 30.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1E12, 0.7f, 0.0f, 0, 1, 1, { { 15.0f, 25.0f, -30.0f, 1.0f } } },
};

static ccEnemyWpInfo elgxWpInfo[1] = {
    { "", "OBJ_elgxbody", 0x1F92, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo elg1WpInfo[2] = {
    { "", "OBJ_elg1ndl1", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -300.0f, -50.0f, 1.0f } } },
    { "", "OBJ_elg1lng1", 0x612, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo elgaWpInfo[4] = {
    { "",
      "OBJ_elgacan1b",
      0x1FDE,
      2.0f,
      -1.0f,
      3,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -180.0f, 0.0f, 1.0f }, { 0.0f, -200.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_elgacan2b",
      0x1FDE,
      2.0f,
      -1.0f,
      3,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -180.0f, 0.0f, 1.0f }, { 0.0f, -200.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_elgacan3b",
      0x1FDE,
      2.0f,
      -1.0f,
      3,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -180.0f, 0.0f, 1.0f }, { 0.0f, -200.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_elgacan4b",
      0x1FDE,
      2.0f,
      -1.0f,
      3,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f }, { 0.0f, -180.0f, 0.0f, 1.0f }, { 0.0f, -200.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo elw1DustInfo[3] = {
    { 10, 8, 20, 4, 20, 29, 6.0f, 150.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 6, 8, 30, 0, 0, 30, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 8, 30, 0, 0, 30, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eld1DustInfo[7] = {
    { 10, 8, 30, 8, 45, 60, 6.0f, 150.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },     { 4, 3, 20, 2, 206, 210, 3.0f, 0.0f, { -100.0f, -200.0f, 0.0f, 1.0f } },
    { 4, 3, 20, 2, 206, 210, 3.0f, 0.0f, { 100.0f, -200.0f, 0.0f, 1.0f } }, { 7, 3, 20, 0, 0, 60, 3.0f, 0.0f, { -100.0f, -400.0f, 0.0f, 1.0f } },
    { 7, 3, 20, 0, 0, 60, 3.0f, 0.0f, { 180.0f, -50.0f, 0.0f, 1.0f } },     { 7, 3, 20, 0, 60, 120, 3.0f, 0.0f, { 100.0f, -400.0f, 0.0f, 1.0f } },
    { 7, 3, 20, 0, 60, 120, 3.0f, 0.0f, { -180.0f, -50.0f, 0.0f, 1.0f } },
};

static ccEnemyBrParam elBrParam[3] = {
    { 48, 122, 168, 1, { 40.0f, 0.0f, 0.0f, 1.2f }, { -0.02f, 0.0f, 0.0f, 0.14f }, { -0.15f, 0.0f, 0.0f, 0.1f } },
    { 48, 60, 96, 1, { 30.0f, 0.0f, 0.0f, 1.2f }, { -0.04f, 0.0f, 0.0f, 0.14f }, { -0.04f, 0.0f, 0.0f, 0.02f } },
    { 48, 29, 59, 1, { 30.0f, 0.0f, 0.0f, 1.2f }, { -0.01f, 0.0f, 0.0f, 0.14f }, { -0.25f, 0.0f, 0.0f, 0.1f } },
};

static ccEnemyBrInfo elBrInfo[17] = {
    { 0, 207, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elw1fire" },
    { 0, 209, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elw1firec1" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elwafire" },
    { 0, 205, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elwafirec1" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elwafire" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "CLT_elwafire" },
    { 0, 44, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 205, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 207, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 209, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 206, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 208, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
    { 0, 204, 0, 0, "OBJ_t0 head", "EFF_plane01", "" },
};

static void ccDestEnemyL(ccEntryObj* obj);

ccChar* ccEntryEnemyL(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyL(ent);
    return ew;
}

static void ccDestEnemyL(ccEntryObj* obj)
{
    ccEnemyL* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyL*)obj;






    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);







    ccEnemyBreath* br = gw->br;
    ccDeleteEnemyResource(br);






    if (gw->stBuf0) {
        delete gw->stBuf0;
    }





    gw->delLight();
    int i;
    for (i = 0; i < 2; i++) {
        ccDeleteEnemyResource(gw->lgt[i]);
    }
}

ccEnemyL::ccEnemyL(ccEntry* ent)
{
    ccEnemyBrInfo* bi;
    int lid;
    int i;
    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 193:
        eneType = 0;
        break;
    case 194:
    case 195:
    case 196:
        eneType = 1;
        break;
    case 197:
    case 198:
    case 199:
    case 200:
    case 201:
    case 202:
        eneType = 2;
        break;
    case 203:
    case 204:
    case 205:
    case 206:


        eneType = 3;

        switch (eneId) {
        case 203:
            elgType = 0;
            break;
        case 204:
            elgType = 1;
            break;
        case 205:
            elgType = 2;
            break;
        case 206:
            elgType = 3;
            break;
        }



        break;
    case 207:
    case 208:
    case 209:
    case 210:
    case 211:
    case 212:
    case 213:
    case 214:
    case 215:
    case 216:
    case 217:
        eneType = 4;
        break;
    }




    wc = 0;
    switch (eneType) {
    case 0:


        wc = new ccEnemyWeaponCtrl(1, elx1WpInfo, this);
        break;
    case 1:



        wc = new ccEnemyWeaponCtrl(4, ell1WpInfo, this);
        break;
    case 2:



        wc = new ccEnemyWeaponCtrl(5, elw1WpInfo, this);
        break;
    case 3:



        switch (elgType) {
        case 0:
            wc = new ccEnemyWeaponCtrl(1, elgxWpInfo, this);
            break;
        case 1:
        case 2:
            wc = new ccEnemyWeaponCtrl(2, elg1WpInfo, this);
            break;
        case 3:
            wc = new ccEnemyWeaponCtrl(4, elgaWpInfo, this);
            break;
        }
        break;
    case 4:









        switch (eneId) {
        case 207:
        case 213:
        case 215:
        case 216:
        case 217:

            wc = new ccEnemyWeaponCtrl(3, eldfWpInfo, this);
            break;
        case 208:

            wc = new ccEnemyWeaponCtrl(3, eldaWpInfo, this);
            break;
        case 209:

            wc = new ccEnemyWeaponCtrl(3, eldwWpInfo, this);
            break;
        case 210:

            wc = new ccEnemyWeaponCtrl(3, eldeWpInfo, this);
            break;
        case 211:

            wc = new ccEnemyWeaponCtrl(3, eldlWpInfo, this);
            break;
        case 212:

            wc = new ccEnemyWeaponCtrl(3, elddWpInfo, this);
            break;
        case 214:

            wc = new ccEnemyWeaponCtrl(3, eldzWpInfo, this);
            break;
        }
        break;
    }






    dc = 0;
    switch (eneType) {
    case 2:
        dc = new ccEnemyDustCtrl(3, elw1DustInfo, this);
        break;
    case 4:
        dc = new ccEnemyDustCtrl(7, eld1DustInfo, this);
        break;
    }










    br = 0;

    switch (eneType) {
    case 2:
    case 4:



        br = new ccEnemyBreath;
        if (br) {


            switch (eneType) {
            case 2:
                lid = eneId - 197;
                break;
            case 4:

                lid = eneId - 201;
                break;
            }



            bi = &elBrInfo[lid];



            bi->objp = (ccObj*)clump->GetObjAdrsF(bi->objName, 0, 0);
            bi->ccsc = ccsc;



            br->initBreath(bi);
        }
        break;
    }






    bobj0 = bobj1 = 0;
    stBuf0 = 0;

    surfaceDeg = 0;
    attackType = 0;

    damageDeg = damageNum = damageCnt = damageBlink = 0;




    springCnt = springDec = springZoom = 0.0f;



    scale[0] = scale[1] = scale[2] = scale[3] = 1.0f;

    scaleDeg[0] = ccRandS();
    scaleDeg[1] = ccRandS();
    scaleDeg[2] = ccRandS();
    scaleDeg[3] = ccRandS();
    scaleOfs = 0.0f;




    for (i = 0; i < 2; i++) {
        lgt[i] = 0;
    }
    lgtFlag = 0;
    lgtDeg = 0;



    if (eneType == 3) {
        initELG();
    }



    destFunc = ccDestEnemyL;
}

void ccEnemyL::think()
{

    defaultThink();
}

void ccEnemyL::action()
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








    switch (eneType) {
    case 4:
    case 2:
        moveEL2();
        break;
    case 0:
    case 1:
    default:
        moveEL();
        break;
    case 3:

        moveELG();
        break;
    }






    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }





    if (eneType == 3) {

        dispSW = 0;
    }
}

void ccEnemyL::moveEL()
{
#pragma stale_hascall(0, 0, 0, 1, 1)

    switch (actNum) {
    case 0:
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

#pragma stale_hascall(0, 1, 0, 1)


        actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.03f, 1.0f);

        ccSetRad(&dirc[2], mdirc[2], 0.05f);

        break;
    case 3:
        if (targetFlag) {

            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:


















        actEscape();

        break;
    case 4:
#pragma stale_hascall(0, 0, 0, 1)


        actFollow(baseDirc, 0.03f, 0.6f * maxSpd, 0.3f, 1.0f);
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


        if (targetFlag) {
#pragma stale_hascall(1, 0, 0, 1)
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:
#pragma stale_hascall(0, 1)
        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
        break;
    case 9:
        break;
    }
}

void ccEnemyL::moveEL2()
{
#pragma stale_hascall(0, 0, 0, 1, 1)

    switch (actNum) {
    case 0:
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:
        if (!(actCnt & 0xF)) {
#pragma stale_hascall(0, 0, 1, 0, 1, 0, 0, 1)
            ccSetRadDisperse(&targetDirc, 0.7853982f);
        }
        actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:
        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:


        actEscape(1, 0.3f);
        break;
    case 4:

#pragma stale_hascall(0, 0, 1)

        actFollow(baseDirc, 0.01f, 0.5f * maxSpd, 0.06f, 0.0f);
        break;
    case 5:
#pragma stale_hascall(0, 0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:
        switch (atkNum) {
        case 4:













            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
            break;
        case 5:
        default:
#pragma stale_hascall(0, 0, 1)
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
            break;
        }
        break;
    case 7:

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
        break;
    case 9:
        break;
    }
}

void ccEnemyL::exclusive()
{



    if (eneType == 3) {
        dispELG();
    }




    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }


    switch (eneType) {
    case 2:
        exclELW();
        break;
    case 4:
        exclELD();
        break;

    case 3:
        exclELG();
        break;
    }
}

void ccEnemyL::exclELW()
{
    ccEnemyBrParam* bp;
    if (dispSW) {







        if (br) {

            br->ctrlBreath();


            if (targetFlag && actNum == 6 && atkNum == 4) {




                bp = &elBrParam[2];
                br->setBreath(bp, this);
            }
        }
    }
}

void ccEnemyL::exclELD()
{
    ccEnemyBrParam* bp;
    if (dispSW) {














































































        if (actNum == 6 && atkNum == 4) {
            if (actCnt < 190) {

#pragma stale_hascall(0, 1)
                ccSetDist(&yoffs, 300.0f, 0.04f);
            }
            else {
#pragma stale_hascall(0, 1)
                ccSetDist(&yoffs, 0.0f, 0.1f);
            }
        }
        else {
            ccSetDist(&yoffs, 0.0f, 0.1f);
        }



        if (br) {

            br->ctrlBreath();


            if (targetFlag && actNum == 6 && (atkNum == 4 || atkNum == 5)) {




                switch (atkNum) {

                case 4:
                    bp = &elBrParam[0];
                    break;

                case 5:
                    bp = &elBrParam[1];
                    break;
                }






                br->setBreath(bp, this);
            }
        }
    }
}

void ccEnemyL::animScale()
{
    sceVu0FVECTOR scale0;
    sceVu0FVECTOR scale1;
    float lcv;
    float lzm;
    scale0[0] = scale0[1] = scale0[2] = scale0[3] = 1.0f;
    sceVu0CopyVector(scale1, scale0);
    lcv = 0.12f;









    scaleDeg[0] += 1092;
    lzm = (float)(lcv * ((1.0 + cos(DEG2RAD(scaleDeg[0]))) / 2.0));
    scale0[0] = 1.0f + lzm;




    scaleDeg[1] += 1092;
    lzm = (float)(lcv * ((1.0 + sin(DEG2RAD(scaleDeg[1]))) / 2.0));
    scale0[1] = 1.0f + lzm;




    scaleDeg[2] += 728;
    lzm = (float)(lcv * ((1.0 - sin(DEG2RAD(scaleDeg[2]))) / 2.0));
    scale0[2] = 1.0f + lzm;



    scaleOfs = lzm;





    switch (actNum) {
    case 6:


        switch (atkNum) {
        case 0:
        case 1:

            if (actCnt == 0) {
                springCnt = 6.0f;
                springZoom = 0.1f / springCnt;
                springDec = springCnt / 30.0f;
            }
            break;
        case 2:
        case 3:

            if (actCnt == 0) {
                springCnt = 12.0f;
                springZoom = 0.15f / springCnt;
                springDec = springCnt / 120.0f;
            }
            break;
        }


        break;
    case 7:


        if (actCnt == 0) {












            springCnt = 12.0f;

            springZoom = 0.1f / springCnt;

            springDec = springCnt / 40.0f;
        }
        break;
    }


    if (springCnt < 0.01f) {
        springCnt = 0.0f;
    }
    if (springCnt) {

        springCnt -= springDec;





        scale1[0] = 1.0f + springZoom * springCnt * sinf(1.5707964f + 6.2831855f * springCnt);
        scale1[1] = 1.0f + springZoom * springCnt * cosf(1.5707964f + 6.2831855f * springCnt);
        scale1[2] = 1.0f + springZoom * springCnt * sinf(6.2831855f * springCnt);
    }



    scale[0] = scale0[0] * scale1[0];
    scale[1] = scale0[1] * scale1[1];
    scale[2] = scale0[2] * scale1[2];
}

// Unused; retail's link dropped it
static ccChunkName dummyObjTbl[4];

inline void SetModelBlendType(ccModel* model, int type)
{
    if (model) {
        *(ulong*)&model->alpha = alphaBlendTbl[type];
        model->SetRenderState(CCRS_ZWRITEENABLE, 0);
        model->flag |= 0x20;
    }
}

inline int IsBlinkOn(int cnt, int blink)
{
    return cnt % blink < blink / 2;
}

void ccEnemyL::animColor()
{
    ccModel* lmod;
    float lf;
    unsigned int* lip;
    ulong* llp;
    int lfix;





















    lmod = bobj0->model;

    // llp: the 64-bit GS ALPHA value after dupFlag









    lip = (unsigned int*)&lmod->dupFlag;
    lip++;
    llp = (ulong*)lip;

    switch (actNum) {
    default:








        SetModelBlendType(((ccObj*)bobj0)->model, 3);

        SetModelBlendType(((ccObj*)bobj1)->model, 3);
        break;
    case 8:
    case 9:



        SetModelBlendType(((ccObj*)bobj0)->model, 1);
        SetModelBlendType(((ccObj*)bobj1)->model, 1);
        break;
    case 6:




        if (actCnt == 0) {
            attackType = ccRand() & 3;
        }

        switch (attackType) {
        case 0:

            SetModelBlendType(((ccObj*)bobj1)->model, 1);
            break;
        case 1:

            SetModelBlendType(((ccObj*)bobj1)->model, 3);
            break;
        case 2:

            SetModelBlendType(((ccObj*)bobj1)->model, 2);
            break;
        case 3:




            *llp = ((ulong)0x40 << 32) | 0x61;
            break;
        }










        break;
    case 7:




        if (actCnt == 0) {
            damageDeg = 0;
            damageNum = 0;
            damageCnt = 0;
        }
        else {
            damageDeg += 1092;
            damageCnt++;

            switch (damageNum) {
            case 0:
                if (damageDeg > 0x3FFF) {
                    damageNum++;
                    damageCnt = 0;
                }
                break;
            case 1:
                if (damageDeg > 0x7FFF) {
                    damageNum++;
                    damageCnt = 0;
                }
                break;
            case 2:
                if (damageDeg > 0xBFFF) {
                    damageNum++;
                    damageCnt = 0;
                }
                break;
            case 3:
                break;
            }
        }





        switch (damageNum) {
        case 0:
            if (damageCnt == 0) {
                damageBlink = ccRand() % 3 + 6;
            }
            if (IsBlinkOn(damageCnt, damageBlink)) {


                lf = 96.0f + 32.0f * sinf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x69;
            }
            else {

                lf = 128.0f * (1.0f + cosf(DEG2RAD(damageDeg)));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x61;
            }
            break;
        case 1:


            if (damageCnt == 0) {
                damageBlink = ccRand() % 3 + 6;
            }
            if (IsBlinkOn(damageCnt, damageBlink)) {


                lf = 64.0f + 64.0f * cosf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x69;
            }
            else {








                lf = 128.0f * (1.0f + cosf(DEG2RAD(damageDeg)));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x61;
            }
            break;
        case 2:


            if (damageCnt == 0) {
                damageBlink = ccRand() % 3 + 6;
            }
            if (IsBlinkOn(damageCnt, damageBlink)) {


                lf = 48.0f + 16.0f * sinf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x68;
            }
            else {


                lf = 96.0f + 48.0f * sinf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x61;
            }
            break;
        case 3:


            if (damageCnt == 0) {
                damageBlink = ccRand() % 3 + 6;
            }
            if (IsBlinkOn(damageCnt, damageBlink)) {



                lf = 96.0f + 64.0f * sinf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x68;
            }
            else {


                lf = 96.0f + 48.0f * sinf(DEG2RAD(damageDeg));
                lfix = (int)lf;
                *llp = ((ulong)lfix << 32) | 0x61;
            }
            break;
        }
        break;
    }
}

void ccEnemyL::animTexture()
{
    ccModel* lmod;
    ccMmat* lmat;
    ccMaterial* lm;
    int lvnum;
    ccModelDmaST* stData;
    float lf;
    unsigned short ls;
    int i;
    short lt;
    float lfs;
    float lft;
    lmod = bobj0->model;
    lmat = lmod->mmat;
    lm = lmat->GetMaterial();




    surfaceDeg += 512;









    lf = lm->u;
    lf += 16.0f + 16.0f * (1.0f + sinf(DEG2RAD(surfaceDeg)));
    lm->u = lf;
    lm->u &= 0xFFF;












    lvnum = lmat->vertexNum;
    stData = lmat->stData;


    for (i = 0; i < lvnum; i++) {




































































        ls = stBuf0[i].s;
        lt = stBuf0[i].t;


        lfs = 6.2831855f * ((256.0f - ls) / 128.0f);
        lfs = sinf(lfs);


        lft = 3.1415927f * ((256.0f - lt) / 128.0f);
        lft = sinf(lft);


        lf = 8.0f * lfs * lft * (1.2f * sinf(DEG2RAD(surfaceDeg)));



        lf *= ls;

        if (lf >= 255.0f) {
            lf -= 255.0f;
        }
        if (lf < 0.0f) {
            lf += 255.0f;
        }

#ifdef PC_PORT
        // Still negative for large swings: the PS2's conversion makes it 0 (pc_fptoui).
        stData[i].s = pc_fptoui(lf);
#else
        stData[i].s = lf;
#endif
    }
#ifdef PC_PORT
    PC_VkMarkDynamicMmat(lmat);
#endif











    switch (actNum) {
    case 6:


        lmod = bobj1->model;
        lmat = lmod->mmat;
        lvnum = lmat->vertexNum;
        stData = lmat->stData;


        for (i = 0; i < lvnum; i++) {

            ls = stData[i].s;
            lf = 1.3f * ls;
            if (lf > 255.0f) {
                lf -= 128.0f;
            }
            stData[i].s = lf;
        }
#ifdef PC_PORT
        PC_VkMarkDynamicMmat(lmat);
#endif
        break;
    }
}

inline void SetLightRange(ccOmniLight* light, float range)
{
    light->farDownEnd = range;
    light->farDownEnd2 = range * range;
}

inline void AddSceneLight(ccOmniLight* light)
{
    cc3d->lightGrp.AddGrp(light);
}

void ccEnemyL::setLight()
{
    sceVu0FVECTOR lvec;
    sceVu0FVECTOR lpos;
    sceVu0FMATRIX lmat;
    int i;

    lgtDeg += (ccRandS() & 0x7F) + 1110;

    for (i = 0; i < 2; i++) {




        sceVu0CopyVector(lvec, dirc);
        sceVu0UnitMatrix(lmat);
        sceVu0RotMatrix(lmat, lmat, lvec);

        ZERO_VECTOR(lvec);
        switch (i) {
        case 0:

            lvec[0] = 180.0f;
            break;
        case 1:

            lvec[0] = -180.0f;
            break;
        }
        sceVu0ApplyMatrix(lvec, lmat, lvec);



        sceVu0CopyVector(lpos, bobj0->lwMatrix[3]);
#pragma stale_hascall(0, 0, 1)


        lpos[0] += ccRandF(30.0f, 10.0f);
        lpos[1] += ccRandF(30.0f, 10.0f);
        lpos[2] += ccRandF(10.0f, 5.0f);

        ccTransPosFW2LW(lpos, lpos);
        sceVu0AddVector(lpos, lpos, lvec);
        lpos[3] = 1.0f;


        lgt[i]->SetTransMatrix(lpos);



        lgt[i]->intensity = 0.5f * (1.0f + sinf(DEG2RAD(lgtDeg)));










        SetLightRange(lgt[i], 1000.0f + 1000.0f * (1.0f + sinf(DEG2RAD(lgtDeg))));






        AddSceneLight(lgt[i]);
    }
    lgtFlag = 1;
}

void ccEnemyL::delLight()
{

    int i;

    if (lgtFlag) {
        for (i = 0; i < 2; i++) {
            if (lgt[i]) {
                cc3d->lightGrp.DelGrp(lgt[i]);
            }
        }
        lgtFlag = 0;
    }
}

// Indexed by elgType (1-3)
static const int elgSkillTbl[3][8] = {
    { 0xC4, 0xC8, 0xCC, 0xD0, 0x104, 0x108, 0x10C, 0x110 },
    { 0xF4, 0xF8, 0xFC, 0x100, 0xD4, 0xD8, 0xDC, 0xE0 },
    { 0xE4, 0xE8, 0xEC, 0xF0, 0x114, 0x118, 0x11C, 0x120 },
};

void ccEnemyL::setExtendSkill()
{
    ccEnemySkill* lst;
    ccSkillParam* lspp;
    int lsid;
    int i;




























    if (actNum == 6) {
        return;
    }

    for (i = 0; i < skillNum; i++) {
        lst = &skillList[i];
        switch (lst->atkId) {
        case 2:
        case 3:
            switch (elgType) {




            case 0:
                lsid = ccRand() % 304;
                if (lsid < 0) {
                    lsid = -lsid;
                }





                if (lsid < 150) {
                    lsid += 150;
                }




                if (lsid > 294) {
                    lsid -= 9;
                }


                if (lsid == 152 || lsid == 155 || (lsid >= 163 && lsid <= 192 && lsid != 177)) {















                    lsid = ccRand() % 102;
                    if (lsid < 0) {
                        lsid = -lsid;
                    }
                    lsid += 193;
                }


                lspp = ccGetSkillParam(lsid);


                if (lsid >= 193) {
                    if (lspp->level == 1) {
                        lsid++;
                    }
                }









                break;



            case 1:
            case 2:
            case 3:
                lsid = ccRand() % 8;
                if (lsid < 0) {
                    lsid = -lsid;
                }

                lsid = elgSkillTbl[elgType - 1][lsid];

                lspp = ccGetSkillParam(lsid);
                break;
            }


            lst->skiId = lsid;
            lst->skiParam = lspp;


            setSkillRate();
            break;
        }
    }


    SP = 999;
}

inline void* DupMem(void* src, int n, int es)
{
    int size = n * es;
    void* p = ccMalloc(size);

    if (p) {
        memcpy(p, src, size);
    }

    return p;
}

inline void SetFarDown(ccOmniLight* l, float end = 1500.0f)
{
    l->farDownEnd = end;
    l->farDownEnd2 = end * end;
}

static inline void InitELGLights(ccEnemyL* e)
{
    int color;
    int i;

    switch (e->elgType) {
    case 1:
    default:
        color = 0x80E0FF;
        break;
    case 2:
        color = 0xFF4040;
        break;
    }

    for (i = 0; i < 2; i++) {
        e->lgt[i]->farDownStart = 0.0f;
        SetFarDown(e->lgt[i]);
        e->lgt[i]->SetColor(color, 1.0f);
    }
}

void ccEnemyL::initELG()
{
    ccMaterialChunk* mater;
    ccClutChunk* clut;
    int i;
    int m0;
    int m1;
    switch (elgType) {
    case 0:
        break;
    case 1:
    case 2:

        bobj0 = (ccObj*)anm->GetSubstAdrsF("OBJ_elg1body", 0);
        bobj1 = (ccObj*)anm->GetSubstAdrsF("OBJ_elg1body2", 0);


        clump->Duplicate(0x2008);

        stBuf0 = (ccModelDmaST*)DupMem(bobj0->model->mmat->stData, bobj0->model->mmat->vertexNum, sizeof(ccModelDmaST));


        if (elgType == 2) {




            mater = (ccMaterialChunk*)GetChunk(ccsc, "MAT_clut2");
            clut = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_elg1bodyc1", 0);

            clump->ChangeClut(clut, mater);
        }
        break;
    case 3:
        break;
    }





    switch (elgType) {
    case 1:
    case 2:



        if (eneType == 3) {
            for (i = 0; i < 2; i++) {
                lgt[i] = new ccOmniLight;
            }
            InitELGLights(this);
        }
        break;
    }










    m0 = sParam->mag0;
    m1 = sParam->mag1;


    sParam->mag0 = 1;
    sParam->mag1 = 1;




    initSkillList();


    sParam->mag0 = m0;
    sParam->mag1 = m1;


    maxSP = 999;
}
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 1)

void ccEnemyL::moveELG()
{
    switch (actNum) {
    case 0:
        if (targetFlag) {
            actFollow(targetDirc, 0.02f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:
        if (!(actCnt & 0xF)) {
#pragma stale_hascall(0, 0, 1, 0, 1)
            ccSetRadDisperse(&targetDirc, 0.7853982f);
        }
        actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:
        if (targetFlag) {
            actFollow(targetDirc, 0.02f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:
#pragma stale_hascall(0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1)
        actEscape(1, 0.3f);
        break;
    case 4:
        actFollow(baseDirc, 0.02f, 0.5f * maxSpd, 0.06f, 0.0f);
        break;
    case 5:
        if (targetFlag) {
            actFollow(targetDirc, 0.02f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:
        actFollow(targetDirc, 0.04f, 0.0f, 0.3f, 0.0f);
        break;
    case 7:
        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
        break;
    case 9:
        break;
    }
}

static inline void DrawScaledELG(ccEnemyL* e)
{
    sceVu0FVECTOR drawPos;

    sceVu0CopyVector(drawPos, e->pos);
    drawPos[2] += e->scaleOfs;
    e->anm->SetMatrix_PosRotZYXScale(drawPos, e->dirc, e->scale);
    e->Draw();
}

void ccEnemyL::dispELG()
{

    if (plDist > 7000.0f) {
        dispSW = 0;

        return;
    }
    dispSW = 1;

    switch (elgType) {
    case 0:
        anm->SetMatrix_PosRotZYX(pos, dirc);
        Draw();
        break;
    case 1:
    case 2:
        DrawScaledELG(this);
        break;
    case 3:
        anm->SetMatrix_PosRotZYX(pos, dirc);
        Draw();
        break;
    }
}

void ccEnemyL::exclELG()
{
    if (PC_IsFixedTick() && dispSW) {
        PcFixedDtScope fixed;
        setExtendSkill();


        switch (elgType) {
        case 0:
            break;
        case 1:
        case 2:
            setLight();
            animScale();
            animColor();
            animTexture();
            break;
        case 3:
            break;
        }
    }
}

void ccEnemyL::note(ccAnmNote* note)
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
