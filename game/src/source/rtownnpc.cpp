// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 890 after 91
#pragma name_counter 1013 after 204
#pragma name_counter 1447 after 580
#pragma name_counter 900091 after 594
#pragma name_counter 1461 after 597
#pragma name_counter 1728 after 781
#pragma name_counter 1845 after 839
#pragma name_counter 1872 after 860
#include "source/rtownnpc.h"
#include "libvu0.h"
#include "math.h"
#include "source/calc.h"
#include "source/ccnavi.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/filelib.h"
#include "source/effect.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/message.h"
#include "source/gimmick.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/world_man.h"
#include "string.h"
#include "source/sndlib.h"
#include "system/libccs.h"
#include "system/libccs2.h"

#ifdef __MWERKS__
typedef char check_size_ccRtownPC[sizeof(ccRtownPC) == 0x2f0 ? 1 : -1];
#endif

inline void Chat(char* m, ccChar* c)
{
    ccChat->OpenChat(c, m);
}

inline float VecLength(float* v)
{
    return sqrtf(sceVu0InnerProduct(v, v));
}

static char* rtpcCcsName[49] = {
    "ctwit",    "ctval",    "cth_k",    "ctbu2",    "ctbu4",    "ctbu5",    "cthb2",    "ctla1",    "ctla2",    "cttu2",    "cttu3",    "ctwm1",    "ctwm3",
    "ctwm4",    "ctw1",     "ctw2",     "ctw3",     "cts1",     "cts2",     "cts3",     "cts4",     "cts5",     "cbu2body", "chb2body", "cla1body", "cbu1body",
    "ctu3body", "cwm3body", "cwm1body", "cwm4body", "aur1body", "aur2body", "csig_wm1", "csig_hb1", "csig_bu4", "csig_ha2", "csig_la1", "csig_bu2", "csig_wm3",
    "csig_tu3", "csig_tu2", "cha1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm2body", "cbuz",
};

static char* rtpcWeaponName[98] = {
    "cw1hsw04",   "cw1hst01_1", "cw2hsw00_5", "cw1hst02",   "cwdhkn00_6", "cw1hst04",   "cw2hax00_4", "cwdhsw02_4", "cw2hpw01",   "cw1hsw01",   "cw1hst00",
    "cw2hpw02_1", "cw2hpw03",   "cw1hst02",   "cw2hax01_2", "cw1hst00",   "cw1hsw04",   "cw2hpw00_5", "cw1hsw04",   "cw1hsw00_1", "cw1hst02",   "cw2hkt03",
    "cw1hsw03_3", "cw1hst00",   "cw1hsw01_3", "cw1hsw02",   "cw2hpw02",   "cw1hst04",   "cw2hax04_1", "cw2hkt03_3", "cw1hsw04",   "cwdhkn02_1", "cwdhsw01_2",
    "cw1hst00_5", "cw1hst00_6", "cw2hpw02",   "cw1hsw03",   "cw1hst03_2", "cwdhsw01",   "cw1hst01_6", "cw2hpw01",   "cwdhkn02_1", "cw2hsw02_5", "cw1hst00",
    "cwdhkn03_3", "cw1hst04",   "cwdhkn02_5", "cw1hsw04",   "cw1hsw01",   "cw1hst00",   "cw2hax00",   "cw1hsw03",   "cw2hax03_6", "cw2hpw04",   "cwdhkn01",
    "cw2hpw00",   "cw1hsw00_1", "cw2hpw00",   "cwdhsw03_6", "cw1hst03",   "cw1hst03_6", "cw1hsw00_2", "cw1hst00",   "cw1hst01_1", "cw1hsw01",   "cw1hst02",
    "cw1hsw01_6", "cw2hax04",   "cwdhkn02_1", "cw2hax01",   "cw1hst01_6", "cw1hst02",   "",           "",           "",           "",           "",
    "",           "cwdhkn00",   "cw1hst02",   "cw1hst00_5", "cw2hpw01_1", "cw2hax01",   "cw1hsw02_1", "cw1hsw02",   "cw1hst00_6", "cw2hkt02_2", "cw1hsw03",
    "cwdhsw03_5", "cw2hpw03",   "cw1hsw00",   "cw1hst04",   "cw1hsw01",   "cw2hax00_2", "cwdhkn00",   "cw1hst00_6", "cw2hkt03_3", "cw2hpw04_1",
};

static char* tvpcWeaponName[9] = {
    "cw1hst10", "cw2hsw07", "cw1hsw09", "cw2hax09", "cw2hpw09", "cw1hsw10", "cw1hst11", "cwdhkn08", "cwdhsw00",
};
// Unused; retail's link dropped them
static char* rtpc1AnmTbl[3];
static char* rtpc2AnmTbl[3];
static char* rtpc3AnmTbl[3];

static char* ctwitAnmTbl[3] = {
    "ANM_cwitnut4",
    "ANM_cwitwal0",
    "ANM_cwitrun0",
};

static char* ctvalAnmTbl[3] = {
    "ANM_cvalnut4",
    "ANM_cvalwal0",
    "ANM_cvalrun0",
};

static char* cth_kAnmTbl[3] = {
    "ANM_ch_knut4",
    "ANM_ch_kwal0",
    "ANM_ch_krun0",
};

static char* ctbu2AnmTbl[3] = {
    "ANM_cbu2nut4",
    "ANM_cbu2wal0",
    "ANM_cbu2run0",
};

static char* ctbu4AnmTbl[3] = {
    "ANM_cbu4nut4",
    "ANM_cbu4wal0",
    "ANM_cbu4run0",
};

static char* ctbu5AnmTbl[3] = {
    "ANM_cbu5nut4",
    "ANM_cbu5wal0",
    "ANM_cbu5run0",
};

static char* cthb2AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2wal0",
    "ANM_chb2run0",
};

static char* ctla1AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1wal0",
    "ANM_cla1run0",
};

static char* ctla2AnmTbl[3] = {
    "ANM_cla2nut4",
    "ANM_cla2wal0",
    "ANM_cla2run0",
};

static char* cttu2AnmTbl[3] = {
    "ANM_ctu2nut4",
    "ANM_ctu2wal0",
    "ANM_ctu2run0",
};

static char* cttu3AnmTbl[3] = {
    "ANM_ctu3nut4",
    "ANM_ctu3wal0",
    "ANM_ctu3run0",
};

static char* ctwm1AnmTbl[3] = {
    "ANM_cwm1nut4",
    "ANM_cwm1wal0",
    "ANM_cwm1run0",
};

static char* ctwm3AnmTbl[3] = {
    "ANM_cwm3nut4",
    "ANM_cwm3wal0",
    "ANM_cwm3run0",
};

static char* ctwm4AnmTbl[3] = {
    "ANM_cwm4nut4",
    "ANM_cwm4wal0",
    "ANM_cwm4run0",
};

static char* ctw1AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2wal0",
    "ANM_chb2run0",
};

static char* ctw2AnmTbl[7] = {
    "ANM_cwm3nut4", "ANM_cwm3wal0", "ANM_cwm3run0", "ANM_cwm3nut0", "ANM_cwm3nut1", "ANM_cwm3nut2", "ANM_cwm3nut3",
};

static char* ctw3AnmTbl[3] = {
    "ANM_cwm1nut4",
    "ANM_cwm1wal0",
    "ANM_cwm1run0",
};

static char* cts1AnmTbl[3] = {
    "ANM_cts1nut0",
    "ANM_cts1nut0",
    "ANM_cts1nut0",
};

static char* cts2AnmTbl[3] = {
    "ANM_cts2nut0",
    "ANM_cts2nut0",
    "ANM_cts2nut0",
};

static char* cts3AnmTbl[3] = {
    "ANM_cts3nut0",
    "ANM_cts3nut0",
    "ANM_cts3nut0",
};

static char* cts4AnmTbl[3] = {
    "ANM_cts4nut0",
    "ANM_cts4nut0",
    "ANM_cts4nut0",
};

static char* cts5AnmTbl[3] = {
    "ANM_cts5nut0",
    "ANM_cts5nut0",
    "ANM_cts5nut0",
};

static char* cbu2AnmTbl[3] = {
    "ANM_cbu2nut2",
    "ANM_cbu2nut2",
    "ANM_cbu2nut2",
};

static char* chb2AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2nut4",
    "ANM_chb2nut4",
};

static char* cla1AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1nut4",
    "ANM_cla1nut4",
};

static char* cbu1AnmTbl[3] = {
    "ANM_cbu1nut2",
    "ANM_cbu1nut2",
    "ANM_cbu1nut2",
};

static char* ctu3AnmTbl[3] = {
    "ANM_ctu3nut2",
    "ANM_ctu3nut2",
    "ANM_ctu3nut2",
};

static char* cwm3AnmTbl[3] = {
    "ANM_cwm3nut2",
    "ANM_cwm3nut2",
    "ANM_cwm3nut2",
};

static char* cwm1AnmTbl[3] = {
    "ANM_cwm1nut2",
    "ANM_cwm1nut2",
    "ANM_cwm1nut2",
};

static char* cwm4AnmTbl[3] = {
    "ANM_cwm4nut2",
    "ANM_cwm4nut2",
    "ANM_cwm4nut2",
};

static char* aur1AnmTbl[3] = {
    "ANM_caurnut1",
    "ANM_caurnut1",
    "ANM_caurnut1",
};

static char* aur2AnmTbl[3] = {
    "ANM_caurnut2",
    "ANM_caurnut2",
    "ANM_caurnut2",
};

static char* sign0AnmTbl[3] = {
    "ANM_cwm1nut0",
    "ANM_cwm1wal0",
    "ANM_cwm1wal0",
};

static char* sign1AnmTbl[3] = {
    "ANM_chb1nut4",
    "ANM_chb1wal0",
    "ANM_chb1run0",
};

static char* sign2AnmTbl[3] = {
    "ANM_cbu4nut4",
    "ANM_cbu4wal0",
    "ANM_cbu4wal0",
};

static char* sign3AnmTbl[3] = {
    "ANM_cha2nut0",
    "ANM_cha2wal0",
    "ANM_cha2wal0",
};

static char* sign4AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1wal0",
    "ANM_cla1run0",
};

static char* sign5AnmTbl[3] = {
    "ANM_cbu2nut0",
    "ANM_cbu2wal0",
    "ANM_cbu2wal0",
};

static char* sign6AnmTbl[3] = {
    "ANM_cwm3nut0",
    "ANM_cwm3wal0",
    "ANM_cwm3wal0",
};

static char* sign7AnmTbl[3] = {
    "ANM_ctu3nut0",
    "ANM_ctu3wal0",
    "ANM_ctu3wal0",
};

static char* sign8AnmTbl[3] = {
    "ANM_ctu2nut4",
    "ANM_ctu2wal0",
    "ANM_ctu2run0",
};

static char* cha1AnmTbl[3] = {
    "ANM_cha1nut2",
    "ANM_cha1nut2",
    "ANM_cha1nut2",
};

static char* ctu2AnmTbl[3] = {
    "ANM_ctu2nut2",
    "ANM_ctu2nut2",
    "ANM_ctu2nut2",
};

static char* cbu5AnmTbl[3] = {
    "ANM_cbu5nut2",
    "ANM_cbu5nut2",
    "ANM_cbu5nut2",
};

static char* cla2AnmTbl[3] = {
    "ANM_cla2nut4",
    "ANM_cla2nut4",
    "ANM_cla2nut4",
};

static char* cha2AnmTbl[3] = {
    "ANM_cha2nut2",
    "ANM_cha2nut2",
    "ANM_cha2nut2",
};

static char* chb1AnmTbl[3] = {
    "ANM_chb1nut2",
    "ANM_chb1nut2",
    "ANM_chb1nut2",
};

static char* cwm2AnmTbl[3] = {
    "ANM_cwm2nut2",
    "ANM_cwm2nut2",
    "ANM_cwm2nut2",
};

static char* cbuzAnmTbl[3] = {
    "ANM_ctbznut4",
    "ANM_ctbzwal0",
    "ANM_ctbzrun0",
};

static char** rtpcAnmTbl[49] = {
    ctwitAnmTbl, ctvalAnmTbl, cth_kAnmTbl, ctbu2AnmTbl, ctbu4AnmTbl, ctbu5AnmTbl, cthb2AnmTbl, ctla1AnmTbl, ctla2AnmTbl, cttu2AnmTbl,
    cttu3AnmTbl, ctwm1AnmTbl, ctwm3AnmTbl, ctwm4AnmTbl, ctw1AnmTbl,  ctw2AnmTbl,  ctw3AnmTbl,  cts1AnmTbl,  cts2AnmTbl,  cts3AnmTbl,
    cts4AnmTbl,  cts5AnmTbl,  cbu2AnmTbl,  chb2AnmTbl,  cla1AnmTbl,  cbu1AnmTbl,  ctu3AnmTbl,  cwm3AnmTbl,  cwm1AnmTbl,  cwm4AnmTbl,
    aur1AnmTbl,  aur2AnmTbl,  sign0AnmTbl, sign1AnmTbl, sign2AnmTbl, sign3AnmTbl, sign4AnmTbl, sign5AnmTbl, sign6AnmTbl, sign7AnmTbl,
    sign8AnmTbl, cha1AnmTbl,  ctu2AnmTbl,  cbu5AnmTbl,  cla2AnmTbl,  cha2AnmTbl,  chb1AnmTbl,  cwm2AnmTbl,  cbuzAnmTbl,
};

#include "source/rtownnpc_text.inc"

static char** rtpcChatMesShop[6] = {
    rtpcChatTblWeapon, rtpcChatTblMagic, rtpcChatTblItem, rtpcChatTblElf, rtpcChatTblRecord, rtpcChatTblGate,
};

static int rtpcChatNum;
static int rtpcChatCnt[3];
static char** chatMesRandTbl;
static unsigned char talkFlagChatPC;

static char** rtpcChatMes[4] = {
    rtpc1ChatTbl,
    rtpc2ChatTbl,
    rtpc3ChatTbl,
    rtpc4ChatTbl,
};

static const char markerTbl1[5][4] = { { 38, -1, 0, 0 }, { 65, 69, 70, 71 }, { 44, -1, 0, 0 }, { 90, 10, 98, 100 }, { 24, 26, 29, 28 } };
static const char markerTbl2[5][4] = { { 38, -1, 0, 1 }, { 1, 68, 69, 72 }, { 44, -1, 0, 1 }, { 70, 36, 28, 20 }, { 24, 26, 29, 28 } };
static const char markerTbl3[5][4] = { { 38, -1, 0, 2 }, { 26, 71, 37, 69 }, { 44, -1, 0, 2 }, { 7, 2, 10, 113 }, { 24, 26, 29, 28 } };
static const char markerTbl4[5][4] = { { 43, 48, 43, 49 }, { 18, 70, 68, 69 }, { 52, 51, 16, 11 }, { 60, 114, 28, 36 }, { 24, 26, 29, 28 } };
static const char markerTbl5[5][4] = { { 13, 49, 50, 47 }, { 38, 57, 68, 72 }, { 57, 16, 1, 6 }, { 40, 36, 28, 36 }, { 24, 26, 29, 28 } };
static const char markerTbl6[5][4] = { { 15, 46, 48, 46 }, { 31, 70, 71, 72 }, { 12, 11, 6, 16 }, { 56, 79, 75, 99 }, { 24, 26, 29, 28 } };
static const char markerTbl7[5][4] = { { 37, 49, 48, 49 }, { 15, 25, 40, 13 }, { 61, 6, 11, 51 }, { 25, 119, 10, 114 }, { 24, 26, 29, 28 } };
static const char markerTbl8[5][4] = { { 17, 50, 48, 49 }, { 36, 68, 72, 69 }, { 20, 26, 51, 11 }, { 2, 7, 114, 10 }, { 24, 26, 29, 28 } };
static const char markerTbl9[5][4] = { { 16, 47, 48, 49 }, { 66, 37, 49, 69 }, { 24, 11, 16, 1 }, { 85, 1, 36, 114 }, { 24, 26, 29, 28 } };
static const char markerTbl10[5][4] = { { 11, 49, 48, 49 }, { 22, 69, 72, 71 }, { 56, 1, 51, 53 }, { 14, 1, 10, 1 }, { 24, 26, 29, 28 } };
static const char markerTbl11[5][4] = { { 42, 48, 46, 49 }, { 20, 70, 69, 68 }, { 32, 39, 25, 45 }, { 18, 10, 26, 103 }, { 24, 26, 29, 28 } };
static const char markerTbl12[5][4] = { { 1, 50, 48, 46 }, { 3, 72, 70, 69 }, { 39, 25, 37, 32 }, { 110, 96, 59, 101 }, { 24, 26, 29, 28 } };
static const char markerTbl13[5][4] = { { 2, 47, 48, 50 }, { 47, 69, 70, 68 }, { 36, 6, 51, 11 }, { 117, 88, 13, 116 }, { 24, 26, 29, 28 } };
static const char markerTbl14[5][4] = { { 27, 46, 48, 49 }, { 53, 71, 72, 69 }, { 17, 16, 6, 1 }, { 41, 36, 29, 108 }, { 24, 26, 29, 28 } };
static const char markerTbl15[5][4] = { { 29, 45, 36, 50 }, { 42, 72, 71, 70 }, { 4, 16, 11, 6 }, { 8, 3, 8, 3 }, { 24, 26, 29, 28 } };
static const char markerTbl16[5][4] = { { 45, 38, 46, 49 }, { 16, 69, 72, 71 }, { 21, 1, 51, 16 }, { 55, 73, 97, 110 }, { 24, 26, 29, 28 } };

static char* markPosTbl[16] = {
    (char*)markerTbl1, (char*)markerTbl2,  (char*)markerTbl3,  (char*)markerTbl4,  (char*)markerTbl5,  (char*)markerTbl6,  (char*)markerTbl7,  (char*)markerTbl8,
    (char*)markerTbl9, (char*)markerTbl10, (char*)markerTbl11, (char*)markerTbl12, (char*)markerTbl13, (char*)markerTbl14, (char*)markerTbl15, (char*)markerTbl16,
};

static char merchanNum[5][5] = {
    { 48, 49, 46, 47, 50 }, { 70, 68, 72, 71, 69 }, { 11, 1, 6, 16, 51 }, { 27, 36, 1, 10, 114 }, { 48, 49, 46, 47, 50 },
};

static class ccRtownPC* rtpcPtr;

ccChar* ccSetRtownPC(int npcId, int marker)
{
    ccEntryParam ep;
    char markPos2[4];
    char* posptr;
    int i;
    char markNum;
    ccChar* ret;
    ccEntryParamClear(&ep);


    ep.type = 2;
    ep.id = npcId;

    ep.area = game->GetArea();
    switch (game->area) {
    case 0:
        ep.areaNum = game->town;
        break;
    case 1:
        ep.areaNum = game->field;
        break;
    case 2:
        ep.areaNum = game->dungeon;
        break;
    }
    ep.floor = game->floor;
    ep.block = game->block;
    ep.entRoot = -1;

    ep.param[0] = marker;


    if (ep.param[0] >= 0) {



        posptr = markPosTbl[marker];
        posptr += game->town * 4;
        for (i = 0; i < 4; i++, posptr++) {
            markPos2[i] = *posptr;
        }
        markNum = markPos2[0];
        ccNaviGetLandmarkPos(ep.pos, markNum);
    }




    ret = g_entCtrl->entryObject(&ep);


    if (ret) {
        ccDeleteCmnd(ret);
    }
    return ret;
}

ccChar* ccEntryRtownPC(ccEntry* ent)
{
    ccRtownPC* rtpc = new ccRtownPC(ent);
    return rtpc;
}

inline char* RtpcWeapon(int id)
{
    id -= 30;
    return rtpcWeaponName[id];
}

inline char* TvpcWeapon(int id)
{
    id -= 159;
    return tvpcWeaponName[id];
}

inline void SetNoteFunc(ccAnm* a, void (*f)(ccAnmNote*))
{
    a->funcNoteProcess = f;
}

static void changeTEX(ccEntry* ent, ccClump* clump);
static void ccDestRtpc(ccEntryObj* obj);
static void rtpcCheckNote(ccAnmNote* note);
static void rTownNPCInfluence(ccChar* p);

ccRtownPC::ccRtownPC(ccEntry* ent)
{
    int i;
    char weaponName[64];
    ccEntryParam* lep;
    char* posptr;
    unsigned short deg;
    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);



    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);
    sceVu0CopyVector(oldPos, pos);



    npcNum = lep->param[0];


    SetBaseParam(ccGetNpcParam(lep->id));


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 35.0f;
    bodyHit.height = 120.0f;
    bodyHit.type = 2;
    bodyHit.mask2 = 0x40000001;


    ccsc = ent->ccsc;

    for (i = 0; i < 49; i++) {
        if (strcmp(ccsc->ccsName, rtpcCcsName[i]) == 0) {
            ccsType = i;
            break;
        }
    }


    anmTbl = rtpcAnmTbl[ccsType];



    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));





    changeTEX(ent, clump);


    anm = new ccAnm;


    anm->ApplyClump(clump, ccsc);
    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[2], 0), 0);
    SetNoteFunc(anm, rtpcCheckNote);

    weaponR = 0;
    weaponL = 0;

    if (ccsType < 32) {
        switch (ccsType) {
        case 2:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(RtpcWeapon(lep->id));
            strcpy(weaponName, "MDL_");
            strcat(weaponName, RtpcWeapon(lep->id));
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            break;
        case 9:
        case 10:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(RtpcWeapon(lep->id));

            strcpy(weaponName, "MDL_");
            strcat(weaponName, RtpcWeapon(lep->id));
            strcat(weaponName, "l");
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            strcpy(weaponName, "MDL_");
            strcat(weaponName, RtpcWeapon(lep->id));
            strcat(weaponName, "r");
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        default:

            if (lep->id >= 128) {
                weaponR = 0;
            }

            else if (strcmp(RtpcWeapon(lep->id), "") == 0) {
                weaponR = 0;
            }
            else {
                objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
                objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
                ccsWeapon = ccStream::GetCCSAdrs(RtpcWeapon(lep->id));
                strcpy(weaponName, "MDL_");
                strcat(weaponName, RtpcWeapon(lep->id));
                weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
                objHandR->SetModel(weaponR);
            }
            break;
        }
    }
    else if (ccsType < 41) {

        switch (ccsType) {
        case 39:
        case 40:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(TvpcWeapon(lep->id));

            strcpy(weaponName, "MDL_");
            strcat(weaponName, TvpcWeapon(lep->id));
            strcat(weaponName, "l");
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            strcpy(weaponName, "MDL_");
            strcat(weaponName, TvpcWeapon(lep->id));
            strcat(weaponName, "r");
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        default:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(TvpcWeapon(lep->id));
            strcpy(weaponName, "MDL_");
            strcat(weaponName, TvpcWeapon(lep->id));
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        }
    }
    else if (ccsType == 48) {

        objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
        objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
        ccsWeapon = ccStream::GetCCSAdrs(RtpcWeapon(lep->id));
        strcpy(weaponName, "MDL_");
        strcat(weaponName, RtpcWeapon(lep->id));
        weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
        objHandR->SetModel(weaponR);
    }
    else {
        weaponR = 0;
        weaponL = 0;
    }


    affectFunc = rTownNPCInfluence;



    actNum = 3;
    actProcess = 0;
    bodyHitFlag = 0;
    bodyHitCnt = 0;
    posCnt = 0;
    changeRouteCnt = 0;
    changeRouteFlag = 0;
    walkSpd = 10.5f;
    chatCnt = 0;
    shopNum = -1;
    transrate = 1.0f;

    evActProcess = 0;

    if (npcNum >= 0) {



        posptr = markPosTbl[npcNum];
        posptr += game->town * 4;
        for (i = 0; i < 4; i++, posptr++) {
            markPos[i] = *posptr;
        }
        targetNum = markPos[1];
        targetNumOld = targetNum;
        targetNumStart = markPos[0];
        if (targetNum != -1) {





            thinkType = 0;
            actNum = 6;
        }
        else {
            actNum = 5;


            deg = npcNum << 14;
            pos[0] += 200.0f * sinf(DEG2RAD(deg));
            pos[1] -= 200.0f * cosf(DEG2RAD(deg));
            ccNaviGetLandmarkPos(nextPos, markPos[0]);
            thinkType = 1;

            chatGp.gpID = markPos[2];
            chatGp.gpNum = markPos[3];
            rtpcChatCnt[chatGp.gpID] = 0;
            if (chatGp.gpNum == 0) {

                chatMesRandTbl = rtpcChatMes[ccRand() & 3];
                talkFlagChatPC = 0;
            }
        }
        thinkMode = 0;
        dirc[2] = ccGetDirc(pos, nextPos);
    }
    else {
        thinkMode = 1;


        evActNum = 2;
    }







    rtpcPtr = this;







    deleteCmnd(1);

    destFunc = ccDestRtpc;

    sceVu0CopyVector(entParam.pos, pos);
}

static inline ccMaterialChunk* TexMaterial(ccStream* s)
{
    return (ccMaterialChunk*)s->GetChunkAdrsF("MAT_tex", 0);
}

static void changeTEX(ccEntry* ent, ccClump* clump)
{
    ccStream* ccsc;
    ccMaterialChunk* mater;
    ccTexChunk* clut;
    char* cp;

    ccsc = ent->ccsc;
    cp = ent->clut;


    if (*cp) {

        mater = TexMaterial(ccsc);

        clut = (ccTexChunk*)GetChunk(ccsc, cp);

        clump->Duplicate(0x2000);

        clump->ChangeTex(clut, mater);
    }
}

static void ccDestRtpc(ccEntryObj* obj)
{


    ccRtownPC* rtpc = (ccRtownPC*)obj;
    delete rtpc->anm;
    delete rtpc->clump;
    rtpc->anm = 0;
    rtpc->clump = 0;



















    if (rtpc->weaponR) {
        delete rtpc->weaponR;
    }
    if (rtpc->weaponL) {
        delete rtpc->weaponL;
    }
}

void ccRtownPC::move()
{
    float ds;
    float deg;
    float pcdist;
    unsigned short deg0;
    unsigned short deg1;
    char* words;
    sceVu0FVECTOR tp;
    ds = ccGetDist3D(pos, nextPos);
    deg = ccGetDirc(pos, nextPos);



    deg0 = RAD2DEG(dirc[2]);
    deg1 = RAD2DEG(deg);
    deg0 += ccGetDircChg(deg0, deg1, 0x40);
    dirc[2] = DEG2RAD(deg0);
    if ((unsigned short)(deg1 - deg0 + 0x1000) < 0x2000) {
        float dt = PC_DtScale();
        if (ds > 100.0f && posCnt < 61) {

            if (bodyHitFlag && !changeRouteFlag) {
                if (bodyHitCnt < 40) {
                    deg -= 0.5f;
                }
                else if (bodyHitCnt < 100 && bodyHitCnt >= 60) {
                    deg += 0.5f;
                }
                else if (bodyHitCnt >= 120) {
                    bodyHitCnt = 0;
                }
            }

            pos[0] += walkSpd * dt * sinf(deg);
            pos[1] -= walkSpd * dt * cosf(deg);
            if (PC_IsFixedTick()) {
                if (chatCnt == 0) {
                    if (plDist < 100.0f) {
                        words = rtpcChatTbl[ccRand() & 3];
                        if (!eventMng->puppetShow) {
                            ccChat->OpenChat(this, words);
                        }

                        chatCnt = 1;
                    }
                }
                else {
                    chatCnt++;
                    if (chatCnt > 60) {
                        chatCnt = 0;
                    }
                }
            }
        }




        else if (posCnt > 60) {














            changeRoute(0);
            posCnt = 0;
        }
        else {
            navi.landmark++;

            if (navi.step <= navi.landmark) {

                actNum = 4;
                actProcess = 0;
                posCnt = 0;
                if (targetNum == 44 && game->town == 0) {
                    actNum = 7;
                }
            }
            else {
                navi.GetDestination(nextPos);
                posCnt = 0;
                pos[0] += walkSpd * dt * sinf(deg);
                pos[1] -= walkSpd * dt * cosf(deg);
            }
        }
    }






    ccTransPosW2M(tp, pos);
    pos[2] = ccLandHitCheck(tp, 0x20000002);
    hitAttribute = checkHitResultAttlibute();
    if (PC_IsFixedTick()) {
        if (posCnt == 60) {
            pcdist = ccGetDist3D(pos, oldPos);
            if (pcdist > 100.0f) {
                posCnt = 0;
                changeRouteCnt = 0;
                changeRouteFlag = 0;
            }
            else {
                returnRoute();
                posCnt = 0;
                changeRouteFlag = 1;
            }
        }

        if (posCnt == 0) {
            sceVu0CopyVector(oldPos, pos);
        }

        posCnt++;
    }
    navi.DispNaviRoute(1);
}

unsigned char ccRtownPC::main()
{







    ccTransPosW2P(posP, pos);

    if (!thinkMode) {
















        if (normalMode()) {
            return 0;
        }
    }
    else if (eventMode()) {
        return 0;
    }



    if (plDist < 300.0f) {
        bodyHit.mask2 = 0x40000001;
    }
    else {
        bodyHit.mask2 = 1;
    }


    sceVu0CopyVector(bodyHit.pos, pos);
    if (bodyHit.CollisionDetection()) {

        if (!thinkMode) {
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
        }
        bodyHitFlag = 1;
        if (PC_IsFixedTick()) {
            bodyHitCnt++;
        }
    }
    else {
        bodyHitFlag = 0;
        bodyHitCnt = 0;
    }

    if (ccCheckCameraDeg(pos, 0x3000)) {
        anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);
        rtpcPtr = this;
        anm->NoteProcess();



        setTransparency = transparency = transrate;
        Draw();
    }
















    return 0;
}

int ccRtownPC::normalMode()
{
    float farDist = 4400.0f;
    float ds;
    sceVu0FVECTOR pos2;
    char** chatTbl;
    switch (actNum) {
    case 0:
        if (eventMng->entryNpcNum < 10) {
            float ds;
            dist = ds = VecLength(posP);
            if (ds < farDist) {
                actNum = 1;

                ccNaviGetLandmarkPos(pos, markPos[0]);
                changeRoute(0);
            }
        }
        return 1;
    case 1:
        if (eventMng->entryNpcNum < 10) {
            ds = VecLength(posP);
            if (ds < farDist && ds > 4200.0f) {
                if (dist >= ds) {
                    actNum = 3;
                    actProcess = 0;
                    bodyHit.HitEnable();
                    eventMng->entryNpcNum++;
                    ccEntryCmnd(this);
                    transrate = 1.0f;
                    break;
                }
                dist = ds;
                return 1;
            }
        }


        actNum = 0;
        return 1;
    case 6:


        ccNaviGetLandmarkPos(pos2, targetNum);
        navi.RouteSearchByMap(pos, pos2);
        navi.landmark++;
        navi.GetDestination(nextPos);
        actNum = 3;
        ccEntryCmnd(this);
        bodyHit.HitEnable();
        eventMng->entryNpcNum++;
        break;
    case 3:
        switch (actProcess) {
        case 0:

            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[2], 0), 0);
            actProcess++;
            break;
        case 1: {
            dist = ds = VecLength(posP);
            if (ds > farDist) {
                actNum = 0;
                actProcess = 0;
                bodyHit.HitDisable();
                eventMng->entryNpcNum--;
                ccDeleteCmnd(this);
                return 1;
            }
            break;
        }
        }
        move();
        break;
    case 2:
        if (actProcess == 0) {

            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            actProcess++;
        }

        ccSetDirc(&dirc[2], plDirc, 0x40);
        break;
    case 4:

        switch (actProcess) {
        case 0:
            if (!whatShop()) {

                actProcess = 1;
                actNum = 3;
                actCnt = 0;











                changeRoute(1);
            }
            else {

                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
                actProcess++;
                actCnt = 0;
            }


            break;
        case 1:

            ccSetDirc(&dirc[2], merchanDeg, 0x40);
            if (PC_IsFixedTick() && actCnt++ > 60) {
                actCnt = 0;














                changeRoute(1);

                actProcess++;
            }
            break;
        case 2:
            if (PC_IsFixedTick() && actCnt++ > 30) {
                actProcess = 0;
                actNum = 3;

                chatTbl = rtpcChatMesShop[shopNum];
                Chat(chatTbl[ccRand() & 3], this);
            }
            break;
        }

        break;
    case 5:

        if (!talkFlagChatPC) {

            switch (actProcess) {
            case 0:
                bodyHit.HitEnable();
                eventMng->entryNpcNum++;
                ccEntryCmnd(this);

                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
                actProcess++;
                actCnt = 0;
                rtpcChatNum = 0;
                break;
            case 1:

                if (plDist < farDist) {
                    ccSetDirc(&dirc[2], ccGetDirc0(pos, nextPos), 0x40);
                    if (PC_IsFixedTick() && chatGp.gpNum == 0) {
                        rtpcChatCnt[chatGp.gpID]++;

                        if (rtpcChatCnt[chatGp.gpID] > 240) {
                            rtpcChatCnt[chatGp.gpID] = 0;
                            actCnt = 0;
                        }
                        else if (rtpcChatCnt[chatGp.gpID] == 120) {
                            rtpcChatNum++;
                            if (rtpcChatNum > 12) {
                                rtpcChatNum = 0;
                            }
                            else {
                                rtpcChatCnt[chatGp.gpID] = 0;
                            }
                        }
                    }
                    if (rtpcChatNum % 3 == chatGp.gpNum) {


                        if (actCnt == 0) {

                            Chat(chatMesRandTbl[rtpcChatNum], this);
                            actCnt = 1;
                        }
                    }
                    else {
                        actCnt = 0;
                    }
                }






















                break;
            case 2:
                if (eventMng->entryNpcNum < 10) {
                    ds = VecLength(posP);
                    if (ds < farDist && ds > 4200.0f) {
                        if (dist >= ds) {
                            actProcess = 0;
                            break;
                        }
                        dist = ds;
                        return 1;
                    }
                }
                break;
            }
        }
        break;
    case 7:


        switch (actProcess) {
        case 0:

            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            actProcess++;
            break;
        case 1:
            bodyHit.HitDisable();
            eventMng->entryNpcNum--;
            ccDeleteCmnd(this);
            effTransfer(this);
            actProcess++;

            break;
        case 2:
            transrate -= 0.02f * PC_DtScale();
            if (transrate < 0.0f) {
                transrate = 0.0f;
                actProcess++;
                actCnt = 0;
                changeRoute(1);
            }
            break;
        case 3:
            if (PC_IsFixedTick() && actCnt++ > 90) {
                actProcess++;
                effTransfer(this);
            }

            ccSetDirc(&dirc[2], ccGetDirc0(pos, nextPos), 0x40);
            break;
        case 4:
            transrate += 0.02f * PC_DtScale();
            if (transrate > 1.0f) {
                transrate = 1.0f;
                actProcess++;
                actCnt = 0;
            }
            break;
        case 5:
            actNum = 3;
            actProcess = 0;
            ccEntryCmnd(this);
            bodyHit.HitEnable();
            eventMng->entryNpcNum++;
            break;
        }
        break;
    }


    return 0;
}

int ccRtownPC::eventMode()
{
    // Unused
    float farDist = 4400.0f;
    float ds;
    float deg;
    unsigned short deg0;
    unsigned short deg1;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR tp;
    deg0 = RAD2DEG(dirc[2]);


    switch (evActNum) {
    default:







        switch (evActProcess) {
        case 0:
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            evActProcess = 1;
            bodyHit.HitEnable();
            eventMng->entryNpcNum++;
            ccEntryCmnd(this);
            break;
        case 1:
            break;
        }
        break;
    case -2:
    case -1:







        switch (evActProcess) {
        case 0:

            if (evActNum == -2) {




                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[1], 0), 0);
                evActProcess = 1;
                walkSpd = 3.5f;
            }
            else {
                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[2], 0), 0);
                walkSpd = 10.5f;
                evActProcess = 1;
            }
            break;
        case 1:
            ds = ccGetDist3D(pos, evNextPos);
            deg = ccGetDirc(pos, evNextPos);
            deg1 = RAD2DEG(deg);
            deg0 += ccGetDircChg(deg0, deg1, 0x40);
            dirc[2] = DEG2RAD(deg0);
            pos[0] += walkSpd * PC_DtScale() * sinf(deg);
            pos[1] -= walkSpd * PC_DtScale() * cosf(deg);
            if (ds <= 80.0f) {


                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
                evActProcess = 2;
            }
            break;
        case 2:
            break;
        }
        break;
    case 4:
    case 5:


        switch (evActProcess) {
        case 0:


            transrate = 1.0f;

            bodyHit.HitDisable();
            eventMng->entryNpcNum--;
            ccDeleteCmnd(this);


            effTransfer(this);

            evActProcess++;
            actCnt = 0;
            break;
        case 1:
            transrate -= 0.02f * PC_DtScale();
            if (transrate < 0.0f) {
                transrate = 0.0f;
            }

            if (PC_IsFixedTick() && actCnt++ > 140) {
                if (evActNum == 5) {
                    return 1;
                }
                evActProcess++;
            }
            break;
        }
        break;
    case 3:
































        switch (evActProcess) {
        case 0:
            transrate = 0.0f;
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            evActProcess++;
            break;
        case 1:
            transrate += 0.02f * PC_DtScale();
            if (transrate > 1.0f) {
                transrate = 1.0f;
                evActProcess++;
                actCnt = 0;
            }
            break;
        case 2:
            ccEntryCmnd(this);
            bodyHit.HitEnable();
            eventMng->entryNpcNum++;
            break;
        }
        break;
    case 6:



























        if (evActProcess == 0) {
            bodyHit.HitDisable();
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            transrate = 0.0f;
        }

        break;
    case 7:
        transrate = 1.0f;



        evActNum = 2;
        bodyHit.HitEnable();
        break;
    case -3:


        switch (entParam.id) {
        case 139:






            switch (evActProcess) {
            case 0:
                transrate = 1.0f;


                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[5], 0), 0);
                evActProcess++;
                break;
            case 1:

                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[6], 0), 0);
                evActProcess++;
            case 2:

                ccSeOn(79);

                effAfterDrain(this, 0);






                ccSeOn(60);

                sceVu0CopyVector(lpos, pos);
                effVirusCrystal(lpos);

                effRemoveTrap(lpos, 103, 121);







                evActProcess++;

                break;
            case 3:
                transrate -= 0.02f * PC_DtScale();
                if (transrate < 0.0f) {
                    transrate = 0.0f;
                    evActProcess++;
                    actCnt = 0;
                }
                break;
            }
            break;
        }
        break;
    }







    ccTransPosW2M(tp, pos);
    pos[2] = ccLandHitCheck(tp, 0x20000002);
    hitAttribute = checkHitResultAttlibute();

    return 0;
}

inline int WORLD_MAN::GetTownType()
{
    return game->town;
}

int ccRtownPC::whatShop()
{
    int i;
    char posnum[64];
    ccDummyPosChunk* dmy;
    sceVu0FVECTOR p;
    for (i = 0; i < 5; i++) {
        if (merchanNum[worldman->GetTownType()][i] == targetNum) {
            break;
        }
    }
    shopNum = -1;
    switch (i) {
    case 0:
        strcpy(posnum, "DMY_merchant1");
        break;
    case 1:
        strcpy(posnum, "DMY_merchant2");
        break;
    case 2:
        strcpy(posnum, "DMY_merchant3");
        break;
    case 3:
        strcpy(posnum, "DMY_merchant4");
        break;
    case 4:
        strcpy(posnum, "DMY_merchant5");
        break;
    default:
        return 0;
    }
    dmy = (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF(posnum, 0);
    sceVu0CopyVector(p, dmy->pos);

    merchanDeg = ccGetDirc0(pos, p);
    shopNum = i;
    return 1;
}

void ccRtownPC::changeRoute(int changetype)
{
    sceVu0FVECTOR pos2;
    unsigned int randomize;

    navi.finishFlag = 1;
    do {
        randomize = ccRand();
        randomize %= 4;
        targetNum = markPos[randomize];

    } while (targetNum == targetNumOld);
    targetNumStart = targetNumOld;
    targetNumOld = targetNum;
    ccNaviGetLandmarkPos(pos2, targetNum);
    navi.RouteSearchByMap(pos, pos2);
    if (changetype) {
        navi.landmark++;
    }
    navi.GetDestination(nextPos);
}

void ccRtownPC::returnRoute()
{
    sceVu0FVECTOR pos2;
    int step;
    int markNum;

    navi.finishFlag = 1;

    ccNaviGetLandmarkPos(pos2, targetNumStart); // Previous-waypoint lookup is unused
    step = navi.landmark;
    if (step < 2) {
        step = 2;
    }
    markNum = navi.route[step - 2];
    targetNum = targetNumStart;
    targetNumStart = targetNumOld;
    targetNumOld = targetNum;
    pos[3] = 1.0f;
    navi.RouteSearchByMap(pos, pos2);

    navi.landmark++;

    navi.GetDestination(nextPos);
}

static void rtpcCheckNote(ccAnmNote* note)
{
    ccCharBaseParam* bp;
    switch (note->event) {
    case 1:
    case 2:

        bp = rtpcPtr->GetBaseParam(); // FAKEMATCH: unused; keeps bp and the rtpcPtr load row

        ccSeSetParamPC(note->param, rtpcPtr, rtpcPtr->ccsType);

        ccEffPawSmoke(rtpcPtr, rtpcPtr->walkSpd);
        break;
    }
}

static void rTownNPCInfluence(ccChar* p)
{
    ccRtownPC* rt = (ccRtownPC*)p;

    switch (rt->affectType) {
    case 15:
        rt->actNum = 2;
        rt->actProcess = 0;
        break;
    case 14:
        rt->actNum = 2;
        rt->actProcess = 0;
        if (rt->thinkType) {
            talkFlagChatPC = 1;
        }
        break;
    case 0:
        if (!rt->thinkType) {
            rt->actNum = 3;
            rt->actProcess = 0;
        }
        else {
            rt->actNum = 5;
            rt->actProcess = 1;

            talkFlagChatPC = 0;
        }
        break;
    }
}

void ccAddRtpcWeapon(int id)
{

    if (id >= 30) {
        if (id <= 137 || id >= 159) {
            char* ccs;


            if (id < 128) {
                id -= 30;
                ccs = rtpcWeaponName[id];
            }
            else if (id <= 137) {
                return;
            }
            else if (id >= 159 && id < 168) {
                id -= 159;
                ccs = tvpcWeaponName[id];
            }
            else {
                return;
            }
            if (*ccs) {
                ccAddFileListName(7, ccs);
            }
        }
    }
}

// FAKEMATCH
static void DroppedDebugDisp()
{
    font->SetColor(7);
    font->SetType(0);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/rtownnpc_registry.inc" // (the asset overlay's text patching)
#endif
