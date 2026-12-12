#include "source/rtownnpc.h"
#include "libvu0.h"
#include "math.h"
#include "source/calc.h"
#include "source/ccSaveData.h"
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
#include "source/vector.h"
#include "source/world_man.h"
#include "string.h"
#include "source/sndlib.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include <iterator>
#include <span>
#include "imoq/text.h"

inline void Chat(const char* m, ccChar* c)
{
    ccChat->OpenChat(c, m);
}

inline float VecLength(float* v)
{
    return sqrtf(sceVu0InnerProduct(v, v));
}

static const char* rtpcCcsName[50] = {
    "ctwit",    "ctval",    "cth_k",    "ctbu2",    "ctbu4",    "ctbu5",    "cthb2",    "ctla1",    "ctla2",    "cttu2",    "cttu3",    "ctwm1",    "ctwm3",
    "ctwm4",    "ctw1",     "ctw2",     "ctw3",     "cts1",     "cts2",     "cts3",     "cts4",     "cts5",     "cbu2body", "chb2body", "cla1body", "cbu1body",
    "ctu3body", "cwm3body", "cwm1body", "cwm4body", "aur1body", "aur2body", "csig_wm1", "csig_hb1", "csig_bu4", "csig_ha2", "csig_la1", "csig_bu2", "csig_wm3",
    "csig_tu3", "csig_tu2", "cha1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm2body", "ctbuz",    "ctwmk",
};

static const char* rtpcWeaponName[] = {
    "cw1hsw04",   "cw1hst01_1", "cw2hsw00_5", "cw1hst02",   "cwdhkn00_6", "cw1hst04",   "cw2hax00_4", "cwdhsw02_4", "cw2hpw01",   "cw1hsw01",   "cw1hst00",
    "cw2hpw02_1", "cw2hpw03",   "cw1hst02",   "cw2hax01_2", "cw1hst00",   "cw1hsw04",   "cw2hpw00_5", "cw1hsw04",   "cw1hsw00_1", "cw1hst02",   "cw2hkt03",
    "cw1hsw03_3", "cw1hst00",   "cw1hsw01_3", "cw1hsw02",   "cw2hpw02",   "cw1hst04",   "cw2hax04_1", "cw2hkt03_3", "cw1hsw04",   "cwdhkn02_1", "cwdhsw01_2",
    "cw1hst00_5", "cw1hst00_6", "cw2hpw02",   "cw1hsw03",   "cw1hst03_2", "cwdhsw01",   "cw1hst01_6", "cw2hpw01",   "cwdhkn02_1", "cw2hsw02_5", "cw1hst00",
    "cwdhkn03_3", "cw1hst04",   "cwdhkn02_5", "cw1hsw04",   "cw1hsw01",   "cw1hst00",   "cw2hax00",   "cw1hsw03",   "cw2hax03_6", "cw2hpw04",   "cwdhkn01",
    "cw2hpw00",   "cw1hsw00_1", "cw2hpw00",   "cwdhsw03_6", "cw1hst03",   "cw1hst03_6", "cw1hsw00_2", "cw1hst00",   "cw1hst01_1", "cw1hsw01",   "cw1hst02",
    "cw1hsw01_6", "cw2hax04",   "cwdhkn02_1", "cw2hax01",   "cw1hst01_6", "cw1hst02",   "",           "",           "",           "",           "",
    "",           "cwdhkn00",   "cw1hst02",   "cw1hst00_5", "cw2hpw01_1", "cw2hax01",   "cw1hsw02_1", "cw1hsw02",   "cw2hpw00_2", "cw2hkt02_2", "cw1hsw03",
    "cwdhsw03_5", "cw2hpw03",   "cw1hsw00",   "cw1hst04",   "cw1hsw01",   "cw2hax00_2", "cwdhkn00",   "cw1hst00_6", "cw2hkt03_3", "cw2hpw04_1",
};

static const char* tvpcWeaponName[] = {
    "cw1hst10", "cw2hsw07", "cw1hsw09", "cw2hax0z", "cw2hpw09", "cw1hsw10", "cw1hst11", "cwdhkn0z", "cwdhsw00",
};

// Weapons drawn from by NPCs added in Mutation
static const char* rtpcWeaponNameEx[] = {
    "cw2hsw07",
    "cw1hsw09",
    "cw2hpw09",
    "cwdhsw00",
};

static const char* ctwitAnmTbl[3] = {
    "ANM_cwitnut4",
    "ANM_cwitwal0",
    "ANM_cwitrun0",
};

static const char* ctvalAnmTbl[3] = {
    "ANM_cvalnut4",
    "ANM_cvalwal0",
    "ANM_cvalrun0",
};

static const char* cth_kAnmTbl[3] = {
    "ANM_ch_knut4",
    "ANM_ch_kwal0",
    "ANM_ch_krun0",
};

static const char* ctbu2AnmTbl[3] = {
    "ANM_cbu2nut4",
    "ANM_cbu2wal0",
    "ANM_cbu2run0",
};

static const char* ctbu4AnmTbl[3] = {
    "ANM_cbu4nut4",
    "ANM_cbu4wal0",
    "ANM_cbu4run0",
};

static const char* ctbu5AnmTbl[3] = {
    "ANM_cbu5nut4",
    "ANM_cbu5wal0",
    "ANM_cbu5run0",
};

static const char* cthb2AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2wal0",
    "ANM_chb2run0",
};

static const char* ctla1AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1wal0",
    "ANM_cla1run0",
};

static const char* ctla2AnmTbl[3] = {
    "ANM_cla2nut4",
    "ANM_cla2wal0",
    "ANM_cla2run0",
};

static const char* cttu2AnmTbl[3] = {
    "ANM_ctu2nut4",
    "ANM_ctu2wal0",
    "ANM_ctu2run0",
};

static const char* cttu3AnmTbl[3] = {
    "ANM_ctu3nut4",
    "ANM_ctu3wal0",
    "ANM_ctu3run0",
};

static const char* ctwm1AnmTbl[3] = {
    "ANM_cwm1nut4",
    "ANM_cwm1wal0",
    "ANM_cwm1run0",
};

static const char* ctwm3AnmTbl[3] = {
    "ANM_cwm3nut4",
    "ANM_cwm3wal0",
    "ANM_cwm3run0",
};

static const char* ctwm4AnmTbl[3] = {
    "ANM_cwm4nut4",
    "ANM_cwm4wal0",
    "ANM_cwm4run0",
};

static const char* ctw1AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2wal0",
    "ANM_chb2run0",
};

static const char* ctw2AnmTbl[7] = {
    "ANM_cwm3nut4", "ANM_cwm3wal0", "ANM_cwm3run0", "ANM_cwm3nut0", "ANM_cwm3nut1", "ANM_cwm3nut2", "ANM_cwm3nut3",
};

static const char* ctw3AnmTbl[3] = {
    "ANM_cwm1nut4",
    "ANM_cwm1wal0",
    "ANM_cwm1run0",
};

static const char* cts1AnmTbl[3] = {
    "ANM_cts1nut0",
    "ANM_cts1nut0",
    "ANM_cts1nut0",
};

static const char* cts2AnmTbl[3] = {
    "ANM_cts2nut0",
    "ANM_cts2nut0",
    "ANM_cts2nut0",
};

static const char* cts3AnmTbl[3] = {
    "ANM_cts3nut0",
    "ANM_cts3nut0",
    "ANM_cts3nut0",
};

static const char* cts4AnmTbl[3] = {
    "ANM_cts4nut0",
    "ANM_cts4nut0",
    "ANM_cts4nut0",
};

static const char* cts5AnmTbl[3] = {
    "ANM_cts5nut0",
    "ANM_cts5nut0",
    "ANM_cts5nut0",
};

static const char* cbu2AnmTbl[3] = {
    "ANM_cbu2nut2",
    "ANM_cbu2nut2",
    "ANM_cbu2nut2",
};

static const char* chb2AnmTbl[3] = {
    "ANM_chb2nut4",
    "ANM_chb2nut4",
    "ANM_chb2nut4",
};

static const char* cla1AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1nut4",
    "ANM_cla1nut4",
};

static const char* cbu1AnmTbl[3] = {
    "ANM_cbu1nut2",
    "ANM_cbu1nut2",
    "ANM_cbu1nut2",
};

static const char* ctu3AnmTbl[3] = {
    "ANM_ctu3nut2",
    "ANM_ctu3nut2",
    "ANM_ctu3nut2",
};

static const char* cwm3AnmTbl[3] = {
    "ANM_cwm3nut2",
    "ANM_cwm3nut2",
    "ANM_cwm3nut2",
};

static const char* cwm1AnmTbl[3] = {
    "ANM_cwm1nut2",
    "ANM_cwm1nut2",
    "ANM_cwm1nut2",
};

static const char* cwm4AnmTbl[3] = {
    "ANM_cwm4nut2",
    "ANM_cwm4nut2",
    "ANM_cwm4nut2",
};

static const char* aur1AnmTbl[3] = {
    "ANM_caurnut1",
    "ANM_caurnut1",
    "ANM_caurnut1",
};

static const char* aur2AnmTbl[3] = {
    "ANM_caurnut2",
    "ANM_caurnut2",
    "ANM_caurnut2",
};

static const char* sign0AnmTbl[3] = {
    "ANM_cwm1nut4",
    "ANM_cwm1wal0",
    "ANM_cwm1run0",
};

static const char* sign1AnmTbl[3] = {
    "ANM_chb1nut4",
    "ANM_chb1wal0",
    "ANM_chb1run0",
};

static const char* sign2AnmTbl[3] = {
    "ANM_cbu4nut4",
    "ANM_cbu4wal0",
    "ANM_cbu4run0",
};

static const char* sign3AnmTbl[3] = {
    "ANM_cha2nut4",
    "ANM_cha2wal0",
    "ANM_cha2run0",
};

static const char* sign4AnmTbl[3] = {
    "ANM_cla1nut4",
    "ANM_cla1wal0",
    "ANM_cla1run0",
};

static const char* sign5AnmTbl[3] = {
    "ANM_cbu2nut4",
    "ANM_cbu2wal0",
    "ANM_cbu2run0",
};

static const char* sign6AnmTbl[3] = {
    "ANM_cwm3nut4",
    "ANM_cwm3wal0",
    "ANM_cwm3run0",
};

static const char* sign7AnmTbl[3] = {
    "ANM_ctu3nut4",
    "ANM_ctu3wal0",
    "ANM_ctu3run0",
};

static const char* sign8AnmTbl[3] = {
    "ANM_ctu2nut4",
    "ANM_ctu2wal0",
    "ANM_ctu2run0",
};

static const char* cha1AnmTbl[3] = {
    "ANM_cha1nut2",
    "ANM_cha1nut2",
    "ANM_cha1nut2",
};

static const char* ctu2AnmTbl[3] = {
    "ANM_ctu2nut2",
    "ANM_ctu2nut2",
    "ANM_ctu2nut2",
};

static const char* cbu5AnmTbl[3] = {
    "ANM_cbu5nut2",
    "ANM_cbu5nut2",
    "ANM_cbu5nut2",
};

static const char* cla2AnmTbl[3] = {
    "ANM_cla2nut4",
    "ANM_cla2nut4",
    "ANM_cla2nut4",
};

static const char* cha2AnmTbl[3] = {
    "ANM_cha2nut4",
    "ANM_cha2nut4",
    "ANM_cha2nut4",
};

static const char* chb1AnmTbl[3] = {
    "ANM_chb1nut2",
    "ANM_chb1nut2",
    "ANM_chb1nut2",
};

static const char* cwm2AnmTbl[3] = {
    "ANM_cwm2nut2",
    "ANM_cwm2nut2",
    "ANM_cwm2nut2",
};

static const char* cbuzAnmTbl[3] = {
    "ANM_ctbznut4",
    "ANM_ctbzwal0",
    "ANM_ctbzrun0",
};

static const char* ctwmkAnmTbl[3] = {
    "ANM_ctwmknut4",
    "ANM_ctwmkwal0",
    "ANM_ctwmkrun0",
};

static const char** rtpcAnmTbl[50] = {
    ctwitAnmTbl, ctvalAnmTbl, cth_kAnmTbl, ctbu2AnmTbl, ctbu4AnmTbl, ctbu5AnmTbl, cthb2AnmTbl, ctla1AnmTbl, ctla2AnmTbl, cttu2AnmTbl,
    cttu3AnmTbl, ctwm1AnmTbl, ctwm3AnmTbl, ctwm4AnmTbl, ctw1AnmTbl,  ctw2AnmTbl,  ctw3AnmTbl,  cts1AnmTbl,  cts2AnmTbl,  cts3AnmTbl,
    cts4AnmTbl,  cts5AnmTbl,  cbu2AnmTbl,  chb2AnmTbl,  cla1AnmTbl,  cbu1AnmTbl,  ctu3AnmTbl,  cwm3AnmTbl,  cwm1AnmTbl,  cwm4AnmTbl,
    aur1AnmTbl,  aur2AnmTbl,  sign0AnmTbl, sign1AnmTbl, sign2AnmTbl, sign3AnmTbl, sign4AnmTbl, sign5AnmTbl, sign6AnmTbl, sign7AnmTbl,
    sign8AnmTbl, cha1AnmTbl,  ctu2AnmTbl,  cbu5AnmTbl,  cla2AnmTbl,  cha2AnmTbl,  chb1AnmTbl,  cwm2AnmTbl,  cbuzAnmTbl,  ctwmkAnmTbl,
};

#include "source/rtownnpc_text.inc"

static const char** rtpcChatMesShop[6] = {
    rtpcChatTblWeapon, rtpcChatTblMagic, rtpcChatTblItem, rtpcChatTblElf, rtpcChatTblRecord, rtpcChatTblGate,
};

static int rtpcChatNum;
static int rtpcChatCnt[3];
static const char** chatMesRandTbl;
static unsigned char talkFlagChatPC;

static const char** rtpcChatMes[4] = {
    rtpc1ChatTbl,
    rtpc2ChatTbl,
    rtpc3ChatTbl,
    rtpc4ChatTbl,
};

static const char markerTbl1[5][4] = { { 38, -1, 0, 0 }, { 65, 69, 70, 71 }, { 46, 11, 6, 16 }, { 90, 10, 98, 100 }, { 11, 12, 14, 19 } };
static const char markerTbl2[5][4] = { { 38, -1, 0, 1 }, { 1, 68, 69, 72 }, { 10, 1, 11, 51 }, { 70, 36, 28, 20 }, { 20, 38, 40, 27 } };
static const char markerTbl3[5][4] = { { 38, -1, 0, 2 }, { 26, 71, 37, 69 }, { 12, 6, 51, 11 }, { 7, 2, 10, 113 }, { 41, 45, 38, 23 } };
static const char markerTbl4[5][4] = { { 43, 48, 43, 49 }, { 18, 70, 68, 69 }, { 52, 51, 16, 11 }, { 60, 114, 28, 36 }, { 24, 9, 11, 20 } };
static const char markerTbl5[5][4] = { { 13, 49, 50, 47 }, { 38, 57, 68, 72 }, { 57, 16, 1, 6 }, { 40, 36, 28, 36 }, { 37, 24, 12, 14 } };
static const char markerTbl6[5][4] = { { 15, 46, 48, 46 }, { 31, 70, 71, 72 }, { 12, 11, 6, 16 }, { 56, 79, 75, 99 }, { 28, 42, 19, 14 } };
static const char markerTbl7[5][4] = { { 37, 49, 48, 49 }, { 15, 25, 40, 13 }, { 61, 6, 11, 51 }, { 25, 119, 10, 114 }, { 16, 19, 22, 34 } };
static const char markerTbl8[5][4] = { { 17, 50, 48, 49 }, { 36, 68, 72, 69 }, { 20, 26, 51, 11 }, { 2, 7, 114, 10 }, { 45, 12, 22, 20 } };
static const char markerTbl9[5][4] = { { 16, 47, 48, 49 }, { 66, 37, 49, 69 }, { 24, 11, 16, 1 }, { 85, 1, 36, 114 }, { 23, 4, 23, 4 } };
static const char markerTbl10[5][4] = { { 11, 49, 48, 49 }, { 22, 69, 72, 71 }, { 56, 1, 51, 53 }, { 14, 1, 10, 1 }, { 17, 40, 17, 40 } };
static const char markerTbl11[5][4] = { { 42, 48, 46, 49 }, { 20, 70, 69, 68 }, { 32, 39, 25, 45 }, { 18, 10, 26, 103 }, { 29, 26, 29, 26 } };
static const char markerTbl12[5][4] = { { 1, 50, 48, 46 }, { 3, 72, 70, 69 }, { 39, 25, 37, 32 }, { 110, 96, 59, 101 }, { 31, 22, 12, 14 } };
static const char markerTbl13[5][4] = { { 2, 47, 48, 50 }, { 47, 69, 70, 68 }, { 36, 6, 51, 11 }, { 117, 88, 13, 116 }, { 39, 19, 22, 12 } };
static const char markerTbl14[5][4] = { { 27, 46, 48, 49 }, { 53, 71, 72, 69 }, { 17, 16, 6, 1 }, { 41, 36, 29, 108 }, { 41, 14, 17, 20 } };
static const char markerTbl15[5][4] = { { 29, 45, 36, 50 }, { 42, 72, 71, 70 }, { 4, 16, 11, 6 }, { 8, 3, 8, 3 }, { 36, 27, 39, 17 } };
static const char markerTbl16[5][4] = { { 45, 38, 46, 49 }, { 16, 69, 72, 71 }, { 21, 1, 51, 16 }, { 55, 73, 97, 110 }, { 32, 14, 12, 21 } };

static const char* markPosTbl[16] = {
    (char*)markerTbl1, (char*)markerTbl2,  (char*)markerTbl3,  (char*)markerTbl4,  (char*)markerTbl5,  (char*)markerTbl6,  (char*)markerTbl7,  (char*)markerTbl8,
    (char*)markerTbl9, (char*)markerTbl10, (char*)markerTbl11, (char*)markerTbl12, (char*)markerTbl13, (char*)markerTbl14, (char*)markerTbl15, (char*)markerTbl16,
};

static char merchanNum[5][5] = {
    { 48, 49, 46, 47, 50 }, { 70, 68, 72, 71, 69 }, { 11, 1, 6, 16, 51 }, { 27, 36, 1, 10, 114 }, { 19, 14, 12, 22, 34 },
};

// Landmarks of NPCs 159 to 167, one row per event status; from status 5 on
// the first entry indexes tvpcDummyName instead.
static const char tvpcMarkerTbl1[6][4] = { { 33, 28, 33, 28 }, { 27, 29, 27, 29 }, { 45, 34, 45, 34 }, { 20, 25, 20, 25 }, { 16, 12, 16, 12 }, { 1, 1, 1, 1 } };
static const char tvpcMarkerTbl2[6][4] = { { 33, 28, 33, 28 }, { 25, 26, 25, 26 }, { 61, 21, 61, 21 }, { 22, 23, 22, 23 }, { 13, 16, 13, 16 }, { 0, 0, 0, 0 } };
static const char tvpcMarkerTbl3[6][4] = { { 18, 20, 18, 20 }, { 34, 35, 34, 35 }, { 13, 14, 13, 14 }, { 95, 98, 95, 98 }, { 54, 27, 54, 27 }, { 1, 1, 1, 1 } };
static const char tvpcMarkerTbl4[6][4] = { { 18, 19, 18, 19 }, { 29, 23, 29, 23 }, { 20, 19, 20, 19 }, { 3, 56, 102, 94 }, { 9, 58, 57, 60 }, { 4, -1, -1, -1 } };
static const char tvpcMarkerTbl5[6][4] = { { 18, 19, 18, 19 }, { 75, 72, 75, 72 }, { 12, 13, 12, 13 }, { 26, 62, 26, 62 }, { 53, 54, 53, 4 }, { 1, 1, 1, 1 } };
static const char tvpcMarkerTbl6[6][4] = { { 17, 36, 17, 36 }, { 35, 34, 35, 34 }, { 2, 3, 2, 3 }, { 93, 90, 93, 90 }, { 20, 19, 20, 19 }, { 3, -1, -1, -1 } };
static const char tvpcMarkerTbl7[6][4] = { { 9, 8, 9, 8 }, { 30, 34, 30, 34 }, { 2, 73, 2, 73 }, { 8, 59, 8, 59 }, { 3, 7, 3, 7 }, { 0, 0, 0, 0 } };
static const char tvpcMarkerTbl8[6][4] = { { 85, 87, 85, 87 }, { 60, 3, 60, 3 }, { 36, 38, 36, 38 }, { 82, 84, 82, 84 }, { 57, 60, 57, 60 }, { 0, 0, 0, 0 } };
static const char tvpcMarkerTbl9[6][4] = { { 25, 26, 25, 26 }, { 35, 28, 35, 28 }, { 104, 107, 104, 107 }, { 39, 26, 39, 26 }, { 2, 9, 2, 9 }, { 2, 2, 2, 2 } };

static const char* tvpcMarkPosTbl[9] = {
    (char*)tvpcMarkerTbl1, (char*)tvpcMarkerTbl2, (char*)tvpcMarkerTbl3, (char*)tvpcMarkerTbl4, (char*)tvpcMarkerTbl5,
    (char*)tvpcMarkerTbl6, (char*)tvpcMarkerTbl7, (char*)tvpcMarkerTbl8, (char*)tvpcMarkerTbl9,
};

static const char* tvpcDummyName[5] = {
    "DMY_marker_ev20", "DMY_marker_ev21", "DMY_marker_ev22", "DMY_marker23", "DMY_marker29",
};

static class ccRtownPC* rtpcPtr;

ccChar* ccSetRtownPC(int npcId, int marker)
{
    ccEntryParam ep;
    char markPos2[4];
    const char* posptr;
    int i;
    char markNum;
    ccChar* ret;
    ep = {};

    ep.type = 2;
    ep.id = npcId;

    ep.area = game->GetArea();
    switch (game->GetArea()) {
    case 0:
        ep.areaNum = game->GetTown();
        break;
    case 1:
        ep.areaNum = game->GetField();
        break;
    case 2:
        ep.areaNum = game->GetDungeon();
        break;
    }
    ep.floor = game->GetFloor();
    ep.block = game->GetBlock();
    ep.entRoot = -1;

    ep.param[0] = marker;
    ep.param[1] = 0;
    ep.param[2] = 0;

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

// Index of NPCs 159 to 167 in the tvpc tables
static inline unsigned int TvpcNo(int id)
{
    return id - 159;
}

// Places one of NPCs 159 to 167 by its event status: at a town landmark, or
// from status 5 on at a dummy of the town stream, whose rotation dummies 0 to 2 also set.
ccChar* ccSetEventRtownPC(int npcId)
{
    ccEntryParam ep;
    char markPos2[4];
    const char* posptr;
    int status;
    int i;
    ccChar* ret;
    const char* name;
    ccDummyPosRotChunk* dmy;
    ep = {};

    ep.type = 2;
    ep.id = npcId;
    ep.area = game->GetArea();
    ep.areaNum = game->GetTown();
    ep.floor = game->GetFloor();
    ep.block = game->GetBlock();
    ep.entRoot = -1;
    ep.param[0] = -1;

    posptr = tvpcMarkPosTbl[TvpcNo(npcId)];
    status = EventStatus(saveData, npcId - 117);
    ep.param[1] = 1;
    ep.param[2] = status;
    posptr += status * 4;
    for (i = 0; i < 4; i++, posptr++) {
        markPos2[i] = *posptr;
    }

    if (status < 5) {
        ccNaviGetLandmarkPos(ep.pos, markPos2[0]);
    }
    else {
        name = tvpcDummyName[static_cast<unsigned char>(markPos2[0])];
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF(name, 0);
        sceVu0CopyVector(ep.pos, dmy->pos);
        if (markPos2[0] < 3) {
            sceVu0CopyVector(ep.dirc, dmy->rot);
        }
        else {
            ClearVector(ep.dirc);
        }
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

// Weapon CCS names by item ID; IDs outside these ranges have no town NPC weapon.
struct WeaponRange {
    int first;
    std::span<const char*> names;
};

static const WeaponRange weaponRanges[] = {
    { 30, rtpcWeaponName },
    { 159, tvpcWeaponName },
    { 180, rtpcWeaponNameEx },
};

static const char* WeaponFile(int id)
{
    for (const WeaponRange& range : weaponRanges) {
        if (id >= range.first && id - range.first < std::ssize(range.names)) {
            return range.names[id - range.first];
        }
    }
    return "";
}

inline void SetNoteFunc(ccAnm* a, void (*f)(ccAnmNote*))
{
    a->funcNoteProcess = f;
}

int PC_NetAvatarSetup(ccRtownPC* pc); // port/game/net_presence.cpp
int PC_NetAvatarMain(ccRtownPC* pc);
static void changeTEX(ccEntry* ent, ccClump* clump);
static void rtpcCheckNote(ccAnmNote* note);
static void rTownNPCInfluence(ccChar* p);

ccRtownPC::ccRtownPC(ccEntry* ent)
{
    int i;
    char weaponName[64];
    char weaponFile[64];
    ccEntryParam* lep;
    const char* posptr;
    unsigned short deg;
    int j;
    lep = ent->ep;
    entParam = *lep;

    sceVu0CopyVector(pos, lep->pos);
    sceVu0CopyVector(dirc, lep->dirc);
    sceVu0CopyVector(oldPos, pos);

    npcNum = lep->param[0];
    eventNpcFlag = lep->param[1] != 0;
    eventStatus = lep->param[2];

    SetBaseParam(ccGetNpcParam(lep->id));

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 35.0f;
    bodyHit.height = 120.0f;
    bodyHit.type = 8;
    bodyHit.mask2 = 0x40000001;

    ccsc = ent->ccsc;

    for (i = 0; i < std::ssize(rtpcCcsName); i++) {
        if (strcmp(ccsc->ccsName, rtpcCcsName[i]) == 0) {
            ccsType = i;
            break;
        }
    }

    if (!PC_NetAvatarSetup(this)) // port/game/net_presence.cpp: another player's avatar
        anmTbl = rtpcAnmTbl[ccsType];

    clump = new ccClump((ccClumpChunk*)GetChunk(ccsc, "CMP_trall"));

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
            ccsWeapon = ccStream::GetCCSAdrs(WeaponFile(lep->id));
            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, WeaponFile(lep->id));
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            break;
        case 9:
        case 10:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(WeaponFile(lep->id));

            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, WeaponFile(lep->id));
            imoq::AppendText(weaponName, "l");
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, WeaponFile(lep->id));
            imoq::AppendText(weaponName, "r");
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        default:

            if (lep->id >= 128) {
                weaponR = 0;
            }

            else if (strcmp(WeaponFile(lep->id), "") == 0) {
                weaponR = 0;
            }
            else {
                objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
                objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
                ccsWeapon = ccStream::GetCCSAdrs(WeaponFile(lep->id));
                imoq::CopyText(weaponName, "MDL_");
                imoq::AppendText(weaponName, WeaponFile(lep->id));
                weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
                objHandR->SetModel(weaponR);
            }
            break;
        }
    }
    else if (ccsType < 41) {
        imoq::CopyText(weaponFile, WeaponFile(lep->id));

        switch (ccsType) {
        case 35:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(weaponFile);
            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, weaponFile);
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);
            break;
        case 39:
        case 40:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(weaponFile);

            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, weaponFile);
            imoq::AppendText(weaponName, "l");
            weaponL = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandL->SetModel(weaponL);

            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, weaponFile);
            imoq::AppendText(weaponName, "r");
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        default:
            objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
            objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
            ccsWeapon = ccStream::GetCCSAdrs(weaponFile);
            imoq::CopyText(weaponName, "MDL_");
            imoq::AppendText(weaponName, weaponFile);
            weaponR = new ccModel((ccModelChunk*)ccsWeapon->GetChunkAdrsF(weaponName, 0));
            objHandR->SetModel(weaponR);
            break;
        }
    }
    else if (ccsType == 48 || ccsType == 49) {
        objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
        objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
        ccsWeapon = ccStream::GetCCSAdrs(WeaponFile(lep->id));
        imoq::CopyText(weaponName, "MDL_");
        imoq::AppendText(weaponName, WeaponFile(lep->id));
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
    chatCnt = 0;
    shopNum = -1;
    storyFadePhase = 0;
    // NPCs placed by their event status walk slowly and start faint.
    if (ccsType >= 32 && ccsType < 41) {
        if (eventNpcFlag) {
            transrate = 0.3f;
            walkSpd = 3.5f;
        }
        else {
            walkSpd = 10.5f;
            transrate = 1.0f;
        }
    }
    else {
        walkSpd = 10.5f;
        transrate = 1.0f;
    }

    evActProcess = 0;

    if (npcNum >= 0) {
        const char* ptr;

        ptr = markPosTbl[npcNum];
        ptr += game->town * 4;
        for (i = 0; i < 4; i++, ptr++) {
            markPos[i] = *ptr;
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
        // The even-numbered NPCs from marker 4 on leave while the PG music plays.
        pgBgmLeaveFlag = 0;
        if (npcNum > 2 && npcNum % 2 == 0) {
            pgBgmLeaveFlag = 1;
        }
    }
    else if (!eventNpcFlag) {
        thinkMode = 1;

        evActNum = 2;
    }
    else {
        if (EventStatus(saveData, lep->id - 117) < 5) {
            posptr = tvpcMarkPosTbl[TvpcNo(lep->id)];
            posptr += eventStatus * 4;
            for (j = 0; j < 4; j++, posptr++) {
                markPos[j] = *posptr;
            }
            targetNum = markPos[1];
            targetNumOld = targetNum;
            targetNumStart = markPos[0];
            thinkMode = 0;
            actNum = 6;
            thinkType = 0;
            evActNum = -1;
        }
        else {
            thinkMode = 0;
            actNum = 8;
            thinkType = 0;
            evActNum = -1;
        }
        bodyHit.SetHitSW(0);
        bodyHit.HitDisable();
    }

    rtpcPtr = this;

    deleteCmnd(1);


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
    const char* cp;

    ccsc = ent->ccsc;
    cp = ent->clut;

    if (*cp) {
        mater = TexMaterial(ccsc);

        clut = (ccTexChunk*)GetChunk(ccsc, cp);

        clump->Duplicate(0x2000);

        clump->ChangeTex(clut, mater);
    }
}

ccRtownPC::~ccRtownPC()
{
    delete anm;
    delete clump;
    anm = nullptr;
    clump = nullptr;
    delete weaponR;
    delete weaponL;
}

void ccRtownPC::move()
{
    float ds;
    float deg;
    float pcdist;
    unsigned short deg0;
    unsigned short deg1;
    const char* words;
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
                    if (plDist < 100.0f && !eventNpcFlag) {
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
    if (PC_NetAvatarMain(this)) { // another player's avatar: placed from the network, no AI or collision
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
    if (!thinkMode) {
        // NPCs placed by their event status keep to their own mode.
        if (eventNpcFlag) {
            if (storyMode()) {
                return 0;
            }
        }
        else if (normalMode()) {
            return 0;
        }
    }
    else if (eventMode()) {
        return 0;
    }

    if (!eventNpcFlag) {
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
    }

    if (ccCheckCameraDeg(pos, 0x3000)) {
        anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);
        rtpcPtr = this;
        anm->NoteProcess();

        if (!eventNpcFlag) {
            setTransparency = transparency = transrate;
            Draw();
        }
        else {
            if (evActNum != 5) {
                setTransparency = transparency = transrate;
            }
            Draw();
        }
    }

    return 0;
}

int ccRtownPC::normalMode()
{
    float farDist = 4400.0f;
    float ds;
    sceVu0FVECTOR pos2;
    const char** chatTbl;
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
        // Some NPCs leave while the PG music plays (case 9).
        if (ccSnd->pgBgmFlag && pgBgmLeaveFlag) {
            actNum = 9;
            actProcess = 0;
        }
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
    case 9:
        switch (actProcess) {
        case 0:
            bodyHit.HitDisable();
            eventMng->entryNpcNum--;
            ccDeleteCmnd(this);
            actProcess++;
            break;
        case 1:
            if (!ccSnd->pgBgmFlag) {
                actNum = 3;
                actProcess = 0;
                ccEntryCmnd(this);
                bodyHit.HitEnable();
                eventMng->entryNpcNum++;
            }
            return 1;
        }
        break;
    }

    return 0;
}

// The mode of NPCs placed by their event status. They pulse faintly, keep
// their hit off, and leave through a box effect when their event ends (evActNum 5).
int ccRtownPC::storyMode()
{
    float farDist = 4400.0f;
    float ds;
    sceVu0FVECTOR pos2;
    const char** chatTbl;

    if (evActNum != 5 && actNum != 2) {
        transrate = 0.3f * sinf(DEG2RAD(storyFadePhase));
        if (transrate < 0.1f) {
            transrate = 0.1f;
        }
        if (PC_IsFixedTick()) {
            storyFadePhase += 0x100;
            storyFadePhase &= 0x7FFF;
        }
    }

    switch (evActNum) {
    case 2:
        actNum = 2;
        actProcess = 0;
        evActNum = -1;
        break;
    case 5:
        switch (evActProcess) {
        case 0:
            transrate = 0.0f;
            bodyHit.HitDisable();
            eventMng->entryNpcNum--;
            ccDeleteCmnd(this);
            evActProcess++;
            actCnt = 0;
            actNum = -1;
            fadeFlag = 2;
            fadeCnt = 30;
            effOpenBox(pos);
            if (EventStatus(saveData, base->id - 117) == 5) {
                effVirusCrystal(pos);
                ccSeOn3DNote(167, pos, 40);
            }
            break;
        case 1:
            if (PC_IsFixedTick() && actCnt++ > 5) {
                evActProcess++;
            }
            break;
        case 2:
            if (PC_IsFixedTick() && actCnt++ > 25) {
                evActProcess++;
            }
            break;
        case 3:
            return 1;
        }
        break;
    case 6:
        transrate = 0.0f;
        return 1;
    }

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
                    eventMng->entryNpcNum++;
                    ccEntryCmnd(this);
                    transrate = 0.3f;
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
        bodyHit.HitDisable();
        eventMng->entryNpcNum++;
        break;
    case 3:
        switch (actProcess) {
        case 0:

            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[1], 0), 0);
            actProcess++;
            break;
        case 1:
            break;
        }
        move();
        break;
    case 2:
        switch (actProcess) {
        case 0:
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            actProcess++;
            break;
        }

        transrate += 0.02f * PC_DtScale();
        if (transrate > 0.8f) {
            transrate = 0.8f;
        }
        ccSetDirc(&dirc[2], plDirc, 0x40);
        break;
    case 8:
        switch (actProcess) {
        case 0:
            ccEntryCmnd(this);
            bodyHit.HitDisable();
            eventMng->entryNpcNum++;
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmTbl[0], 0), 0);
            actProcess++;
            break;
        case 1:
            break;
        }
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
            // The NPC appears with a transfer effect.
            effTransfer(this);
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
                [[fallthrough]];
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
    for (i = 0; i < std::ssize(merchanNum[0]); i++) {
        if (merchanNum[worldman->GetTownType()][i] == targetNum) {
            break;
        }
    }
    shopNum = -1;
    switch (i) {
    case 0:
        imoq::CopyText(posnum, "DMY_merchant1");
        break;
    case 1:
        imoq::CopyText(posnum, "DMY_merchant2");
        break;
    case 2:
        imoq::CopyText(posnum, "DMY_merchant3");
        break;
    case 3:
        imoq::CopyText(posnum, "DMY_merchant4");
        break;
    case 4:
        imoq::CopyText(posnum, "DMY_merchant5");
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

    navi.finishFlag = 1;

    ccNaviGetLandmarkPos(pos2, targetNumStart); // Previous-waypoint lookup is unused
    step = navi.landmark;
    if (step < 2) {
        step = 2;
    }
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
    switch (note->event) {
    case 1:
    case 2:

        if (!rtpcPtr->eventNpcFlag) {
            ccSeSetParamPC(note->param, rtpcPtr, rtpcPtr->ccsType);

            ccEffPawSmoke(rtpcPtr, rtpcPtr->walkSpd);
        }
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
    const char* ccs = WeaponFile(id);
    if (*ccs) {
        ccAddFileListName(7, ccs);
    }
}

#include "pc_text.h"
#include "source/rtownnpc_registry.inc" // (the asset overlay's text patching)
