#include "portability.h"
#ifdef PC_PORT
#include "pc_hud.h"
#endif
#include "source/calc.h"
#include "source/entctrl.h"
#include "source/field.h"
#include "source/fieldmesh.h"
#include "source/fractal.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/snow.h"
#include "source/tobj.h"
#include "source/water.h"
#include "source/world.h"
#include "source/world_man.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "source/camera.h"
#include "source/effect.h"
#include "source/sndlib.h"
#include "system/libhit.h"
#include "math.h"
#include "system/system.h"
#include "system/sysblt.h"
#include "source/vector.h"
#include "source/ccSaveData.h"
#include <iterator>
#include "source/constants.h"
#include "imoq/text.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
extern "C" float PC_Widescreen2DScale(void); // port/ps2/display_opts.cpp: 2D compression (1: none)
#endif

class FIELDMAPICON {
public:
    /* 0x00 */ int x;
    /* 0x04 */ int y;
    /* 0x08 */ int w;
    /* 0x0C */ int h;
    /* 0x10 */ int ofsx;
    /* 0x14 */ int ofsy;
}; /* size 0x18 */

class NAME_TABLE {
public:
    /* 0x00 */ const char** p;
    /* 0x04 */ int num;
}; /* size 0x8 */

class BG_INFO_TABLE {
public:
    /* 0x00 */ const char* p;
    /* 0x04 */ const char* clumpname0;
    /* 0x08 */ const char* clumpname1;
    /* 0x0C */ const char* clumpname2;
    /* 0x10 */ const char* clumpname3;
    /* 0x14 */ const char* lgname;
    /* 0x18 */ const char* anmname;
    /* 0x1C */ float fr;
    /* 0x20 */ float fg;
    /* 0x24 */ float fb;
    /* 0x28 */ float near;
    /* 0x2C */ float far;
    /* 0x30 */ float per;
}; /* size 0x34 */

class BG_TABLE {
public:
    /* 0x00 */ BG_INFO_TABLE* p;
    /* 0x04 */ int num;
}; /* size 0x8 */

FOBJECT_INFO_TABLE EnterObjTBL_A[1] = { { "ANM_sfa1mag1", "CMP_sfa1sto1", 3, 3, 3, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_A[2] = { { "ANM_sfa2heb1a", "CMP_sfa2heb1", 0, 2, 2, 1, 2 }, { "ANM_sfa2heb2a", "CMP_sfa2heb2", 0, 2, 2, 1, 2 } };
FOBJECT_INFO_TABLE SubObjTBL_A[7] = {
    { "ANM_sfa3tow1a", "CMP_sfa3tow1", 1, 1, 1, 2, 2 },
    { "ANM_sfa3tow2a", "CMP_sfa3tow2", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfa3peg1", 1, 1, 1, 2, 2 },
    { "ANM_sfa3peg2a", "CMP_sfa3peg2", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfa3peg3", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfa3smo1", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfa3smo2", 1, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE BaseObjTBL_A[3] = {
    { "ANM_sfa4roc1a", "CMP_sfa4roc1", 2, 1, 1, 0, 2 },
    { "ANM_sfa4roc2a", "CMP_sfa4roc2", 2, 1, 1, 0, 2 },
    { "ANM_sfa4roc3a", "CMP_sfa4roc3", 2, 2, 2, 0, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_A[3] = {
    { "ANM_sfa4tre1a", "CMP_sfa4tre1", 2, 1, 1, 0, 2 },
    { "ANM_sfa4tre2a", "CMP_sfa4tre2", 2, 1, 1, 0, 2 },
    { "ANM_sfa4tre3a", "CMP_sfa4tre3", 2, 1, 1, 0, 2 },
};
BG_INFO_TABLE BG_TBL_A[4] = {
    { 0, "CMP_sfa7bac1", "CMP_sfa7clo1_1", "CMP_sfa7clo1_2", "CMP_sfa7mou1", "LGT_sfa7lig_1", "ANM_sfa7bac1a", 0.0f, 0.0f, 0.0f, 3500.0f, 7500.0f, 100.0f },
    { 0, "CMP_sfa7bac2", "CMP_sfa7clo2_1", "CMP_sfa7clo2_2", "CMP_sfa7mou2", "LGT_sfa7lig_2", "ANM_sfa7bac2a", 10.0f, 15.0f, 5.0f, 500.0f, 6500.0f, 90.0f },
    { 0, "CMP_sfa7bac3", "CMP_sfa7clo3_1", "CMP_sfa7clo3_2", "CMP_sfa7mou3", "LGT_sfa7lig_3", "ANM_sfa7bac3a", 0.0f, 15.0f, 10.0f, 3000.0f, 6000.0f, 90.0f },
    { 0, "CMP_sfa7bac4", "CMP_sfa7clo4_1", "CMP_sfa7clo4_2", "CMP_sfa7mou4", "LGT_sfa7lig_4", "ANM_sfa7bac4a", 0.0f, 10.0f, 20.0f, 2000.0f, 6000.0f, 90.0f },
};
BG_INFO_TABLE BG_TBL_A2[4] = {
    { "CMP_sfa9bac1",
      "CMP_sfa9dat1_1",
      "CMP_sfa9dat1_2",
      "CMP_sfa9dat1_3",
      "CMP_sfa9mou1",
      "LGT_sfa9lig_1",
      "ANM_sfa9bac1a",
      0.0f,
      10.0f,
      15.0f,
      3500.0f,
      6500.0f,
      85.0f },
    { "CMP_sfa9bac2",
      "CMP_sfa9dat2_1",
      "CMP_sfa9dat2_2",
      "CMP_sfa9dat2_3",
      "CMP_sfa9mou2",
      "LGT_sfa9lig_2",
      "ANM_sfa9bac2a",
      10.0f,
      18.0f,
      18.0f,
      500.0f,
      5500.0f,
      90.0f },
    { "CMP_sfa9bac3",
      "CMP_sfa9dat3_1",
      "CMP_sfa9dat3_2",
      "CMP_sfa9dat3_3",
      "CMP_sfa9mou3",
      "LGT_sfa9lig_3",
      "ANM_sfa9bac3a",
      0.0f,
      17.0f,
      17.0f,
      3000.0f,
      6000.0f,
      90.0f },
    { "CMP_sfa9bac4",
      "CMP_sfa9dat4_1",
      "CMP_sfa9dat4_2",
      "CMP_sfa9dat4_3",
      "CMP_sfa9mou4",
      "LGT_sfa9lig_4",
      "ANM_sfa9bac4a",
      0.0f,
      10.0f,
      20.0f,
      2000.0f,
      6000.0f,
      90.0f },
};
BG_INFO_TABLE BG_TBL_A3[4] = {
    { 0, "CMP_sfa7bac1", "CMP_sfa7clo1_1", "CMP_sfa7clo1_2", "CMP_sfa7mou1", "LGT_sfa7lig_1", "ANM_sfa7bac1a", 0.0f, 0.0f, 0.0f, 3500.0f, 7500.0f, 100.0f },
    { 0, "CMP_sfa7bac2", "CMP_sfa7clo2_1", "CMP_sfa7clo2_2", "CMP_sfa7mou2", "LGT_sfa7lig_2", "ANM_sfa7bac2a", 10.0f, 15.0f, 5.0f, 500.0f, 6500.0f, 90.0f },
    { 0, "CMP_sfa7bac3", "CMP_sfa7clo3_1", "CMP_sfa7clo3_2", "CMP_sfa7mou3", "LGT_sfa7lig_3", "ANM_sfa7bac3a", 0.0f, 15.0f, 10.0f, 3000.0f, 6000.0f, 90.0f },
    { 0, "CMP_sfa7bac4", "CMP_sfa7clo4_1", "CMP_sfa7clo4_2", "CMP_sfa7mou4", "LGT_sfa7lig_4", "ANM_sfa7bac4a", 0.0f, 10.0f, 20.0f, 2000.0f, 6000.0f, 90.0f },
};
const char* BaseMesh_A[1] = { "MDL_sfa5tur1" };
const char* SmallCoverMesh_A[7] = { "MDL_sfa5tur2", "MDL_sfa5tur3", "MDL_sfa5tur4", "MDL_sfa5tur5", "MDL_sfa5tur6", "MDL_sfa5tur7", "MDL_sfa5tur8" };
const char* BgMatName_A[4] = { "MAT_sfa7bac1", "MAT_sfa7bac2", "MAT_sfa7bac3", "MAT_sfa7bac4" };
const char* BgMatName_A2[4] = { "MAT_sfa9dat1_3", "MAT_sfa9dat2_3", "MAT_sfa9dat3_3", "MAT_sfa9dat4_3" };
FOBJECT_INFO_TABLE EnterObjTBL_B[1] = { { 0, "CMP_sfb1tow1", 3, 2, 2, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_B[2] = { { "ANM_sfb2swo1a", "CMP_sfb2swo1", 0, 2, 1, 2, 2 }, { "ANM_sfb2swo2a", "CMP_sfb2swo2", 0, 2, 1, 2, 2 } };
FOBJECT_INFO_TABLE SubObjTBL_B[7] = {
    { "ANM_sfb3ham1a", "CMP_sfb3ham1", 1, 1, 1, 2, 2 }, { "ANM_sfb3ham2a", "CMP_sfb3ham2", 1, 1, 1, 2, 2 }, { "ANM_sfb3wep1a", "CMP_sfb3wep1", 1, 1, 1, 0, 8 },
    { "ANM_sfb3wep2a", "CMP_sfb3wep2", 1, 1, 1, 0, 8 }, { "ANM_sfb3swo1a", "CMP_sfb3swo1", 1, 1, 1, 2, 8 }, { "ANM_sfb3swo2a", "CMP_sfb3swo2", 1, 1, 1, 2, 8 },
    { "ANM_sfb3swo3a", "CMP_sfb3swo3", 1, 1, 1, 2, 8 },
};
FOBJECT_INFO_TABLE BaseObjTBL_B[3] = {
    { "ANM_sfb4roc1a", "CMP_sfb4roc1", 2, 1, 1, 0, 8 },
    { "ANM_sfb4roc2a", "CMP_sfb4roc2", 2, 1, 1, 0, 8 },
    { "ANM_sfb4roc3a", "CMP_sfb4roc3", 2, 1, 1, 0, 8 },
};
FOBJECT_INFO_TABLE TreeObjTBL_B[5] = {
    { 0, "CMP_sfb4wal1", 2, 1, 1, 2, 2 }, { 0, "CMP_sfb4wal2", 2, 1, 1, 2, 2 }, { 0, "CMP_sfb4wac1", 2, 1, 1, 2, 2 },
    { 0, "CMP_sfb4wac2", 2, 1, 1, 2, 2 }, { 0, "CMP_sfb4war1", 2, 1, 1, 2, 2 },
};
BG_INFO_TABLE BG_TBL_B[4] = {
    { 0, "CMP_sfb7bac1", "CMP_sfb7clo1_1", "CMP_sfb7clo1_2", "CMP_sfb7mou1", "LGT_sfb7lig_1", "ANM_sfb7bac1a", 35.0f, 20.0f, 5.0f, 0.0f, 7500.0f, 100.0f },
    { 0, "CMP_sfb7bac2", "CMP_sfb7clo2_1", "CMP_sfb7clo2_2", "CMP_sfb7mou2", "LGT_sfb7lig_2", "ANM_sfb7bac2a", 50.0f, 18.0f, 20.0f, 4700.0f, 8500.0f, 100.0f },
    { 0, "CMP_sfb7bac3", "CMP_sfb7clo3_1", "CMP_sfb7clo3_2", "CMP_sfb7mou3", "LGT_sfb7lig_3", "ANM_sfb7bac3a", 15.0f, 7.0f, 9.0f, 3000.0f, 6000.0f, 100.0f },
    { 0, "CMP_sfb7bac4", "CMP_sfb7clo4_1", "CMP_sfb7clo4_2", "CMP_sfb7mou4", "LGT_sfb7lig_4", "ANM_sfb7bac4a", 45.0f, 10.0f, 20.0f, 1000.0f, 6500.0f, 90.0f },
};
BG_INFO_TABLE BG_TBL_B2[4] = {
    { "CMP_sfb9bac1",
      "CMP_sfb9dat1_1",
      "CMP_sfb9dat1_2",
      "CMP_sfb9dat1_3",
      "CMP_sfb9mou1",
      "LGT_sfb7lig_1",
      "ANM_sfb9bac1a",
      35.0f,
      25.0f,
      15.0f,
      1000.0f,
      6500.0f,
      100.0f },
    { "CMP_sfb9bac2",
      "CMP_sfb9dat2_1",
      "CMP_sfb9dat2_2",
      "CMP_sfb9dat2_3",
      "CMP_sfb9mou2",
      "LGT_sfb7lig_2",
      "ANM_sfb9bac2a",
      45.0f,
      20.0f,
      25.0f,
      500.0f,
      5500.0f,
      90.0f },
    { "CMP_sfb9bac3",
      "CMP_sfb9dat3_1",
      "CMP_sfb9dat3_2",
      "CMP_sfb9dat3_3",
      "CMP_sfb9mou3",
      "LGT_sfb7lig_3",
      "ANM_sfb9bac3a",
      30.0f,
      15.0f,
      10.0f,
      2500.0f,
      6000.0f,
      100.0f },
    { "CMP_sfb9bac4",
      "CMP_sfb9dat4_1",
      "CMP_sfb9dat4_2",
      "CMP_sfb9dat4_3",
      "CMP_sfb9mou4",
      "LGT_sfb7lig_4",
      "ANM_sfb9bac4a",
      40.0f,
      10.0f,
      10.0f,
      300.0f,
      5500.0f,
      100.0f },
};
BG_INFO_TABLE BG_TBL_B3[4] = {
    { 0, "CMP_sfb7bac1", "CMP_sfb7clo1_1", "CMP_sfb7clo1_2", "CMP_sfb7mou1", "LGT_sfb7lig_1", "ANM_sfb7bac1a", 35.0f, 20.0f, 5.0f, 0.0f, 7500.0f, 100.0f },
    { 0, "CMP_sfb7bac2", "CMP_sfb7clo2_1", "CMP_sfb7clo2_2", "CMP_sfb7mou2", "LGT_sfb7lig_2", "ANM_sfb7bac2a", 50.0f, 18.0f, 20.0f, 4700.0f, 8500.0f, 100.0f },
    { 0, "CMP_sfb7bac3", "CMP_sfb7clo3_1", "CMP_sfb7clo3_2", "CMP_sfb7mou3", "LGT_sfb7lig_3", "ANM_sfb7bac3a", 15.0f, 7.0f, 9.0f, 3000.0f, 6000.0f, 100.0f },
    { 0, "CMP_sfb7bac4", "CMP_sfb7clo4_1", "CMP_sfb7clo4_2", "CMP_sfb7mou4", "LGT_sfb7lig_4", "ANM_sfb7bac4a", 45.0f, 10.0f, 20.0f, 1000.0f, 6500.0f, 90.0f },
};
const char* BaseMesh_B[1] = { "MDL_sfb5tur1" };
const char* SmallCoverMesh_B[7] = { "MDL_sfb5tur2", "MDL_sfb5tur3", "MDL_sfb5tur4", "MDL_sfb5tur5", "MDL_sfb5tur6", "MDL_sfb5tur7", "MDL_sfb5tur8" };
char* LargeCoverMesh_B[2];
const char* BgMatName_B[4] = { "MAT_sfb7bac1", "MAT_sfb7bac2", "MAT_sfb7bac3", "MAT_sfb7bac4" };
const char* BgMatName_B2[4] = { "MAT_sfb9dat1_3", "MAT_sfb9dat2_3", "MAT_sfb9dat3_3", "MAT_sfb9dat4_3" };
FOBJECT_INFO_TABLE EnterObjTBL_C[1] = { { 0, "CMP_sfc1tow1", 3, 2, 3, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_C[2] = { { 0, "CMP_sfc2lev1", 0, 2, 1, 1, 8 }, { 0, "CMP_sfc2lev2", 0, 2, 1, 1, 8 } };
FOBJECT_INFO_TABLE SubObjTBL_C[7] = {
    { "ANM_sfc3heb1a", "CMP_sfc3heb1", 1, 2, 2, 0, 8 },
    { "ANM_sfc3heb2a", "CMP_sfc3heb2", 1, 2, 2, 0, 8 },
    { 0, "CMP_sfc3pyr1", 1, 2, 2, 0, 8 },
    { 0, "CMP_sfc3pyr2", 1, 2, 2, 0, 8 },
    { "ANM_sfc3bon1a", "CMP_sfc3bon1", 1, 2, 2, 2, 2 },
    { "ANM_sfc3bon2a", "CMP_sfc3bon2", 1, 2, 2, 2, 2 },
    { "ANM_sfc3bon3a", "CMP_sfc3bon3", 1, 2, 2, 2, 2 },
};
FOBJECT_INFO_TABLE LakeObjTBL_C[1] = { { 0, "CMP_sfc4lak1", 1, 1, 1, 2, 4 } };
FOBJECT_INFO_TABLE BaseObjTBL_C[3] = {
    { "ANM_sfc4roc1a", "CMP_sfc4roc1", 2, 1, 1, 2, 2 },
    { "ANM_sfc4roc2a", "CMP_sfc4roc2", 2, 1, 1, 2, 2 },
    { "ANM_sfc4roc3a", "CMP_sfc4roc3", 2, 2, 1, 2, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_C[3] = { { 0, "CMP_sfc4cac1", 2, 1, 1, 2, 2 }, { "ANM_sfc4cac2a", "CMP_sfc4cac2", 2, 1, 1, 2, 2 }, { 0, "CMP_sfc4cac3", 2, 2, 1, 2, 2 } };
BG_INFO_TABLE BG_TBL_C[4] = {
    { 0, "CMP_sfc7bac1", "CMP_sfc7clo1_1", "CMP_sfc7clo1_2", "CMP_sfc7mou1", "LGT_sfc7lig_1", "ANM_sfc7bac1a", 155.0f, 160.0f, 140.0f, 1050.0f, 3000.0f, 80.0f },
    { 0, "CMP_sfc7bac2", "CMP_sfc7clo2_1", "CMP_sfc7clo2_2", "CMP_sfc7mou2", "LGT_sfc7lig_2", "ANM_sfc7bac2a", 70.0f, 20.0f, 20.0f, 250.0f, 5000.0f, 80.0f },
    { 0, "CMP_sfc7bac3", "CMP_sfc7clo3_1", "CMP_sfc7clo3_2", "CMP_sfc7mou3", "LGT_sfc7lig_3", "ANM_sfc7bac3a", 30.0f, 22.0f, 8.0f, 650.0f, 6000.0f, 80.0f },
    { 0, "CMP_sfc7bac4", "CMP_sfc7clo4_1", "CMP_sfc7clo4_2", "CMP_sfc7mou4", "LGT_sfc7lig_4", "ANM_sfc7bac4a", 0.0f, 10.0f, 8.0f, 1200.0f, 5500.0f, 90.0f },
};
BG_INFO_TABLE BG_TBL_C2[4] = {
    { "CMP_sfc9bac1",
      "CMP_sfc9dat1_1",
      "CMP_sfc9dat1_2",
      "CMP_sfc9dat1_3",
      "CMP_sfc9mou1",
      "LGT_sfc9lig_1",
      "ANM_sfc9bac1a",
      50.0f,
      70.0f,
      75.0f,
      1000.0f,
      5500.0f,
      85.0f },
    { "CMP_sfc9bac2",
      "CMP_sfc9dat2_1",
      "CMP_sfc9dat2_2",
      "CMP_sfc9dat2_3",
      "CMP_sfc9mou2",
      "LGT_sfc9lig_2",
      "ANM_sfc9bac2a",
      60.0f,
      15.0f,
      20.0f,
      1250.0f,
      6000.0f,
      90.0f },
    { "CMP_sfc9bac3",
      "CMP_sfc9dat3_1",
      "CMP_sfc9dat3_2",
      "CMP_sfc9dat3_3",
      "CMP_sfc9mou3",
      "LGT_sfc9lig_3",
      "ANM_sfc9bac3a",
      5.0f,
      0.0f,
      25.0f,
      1050.0f,
      6500.0f,
      90.0f },
    { "CMP_sfc9bac4",
      "CMP_sfc9dat4_1",
      "CMP_sfc9dat4_2",
      "CMP_sfc9dat4_3",
      "CMP_sfc9mou4",
      "LGT_sfc9lig_4",
      "ANM_sfc9bac4a",
      26.0f,
      33.0f,
      39.0f,
      1500.0f,
      7000.0f,
      80.0f },
};
BG_INFO_TABLE BG_TBL_C3[4] = {
    { 0, "CMP_sfc7bac1", "CMP_sfc7clo1_1", "CMP_sfc7clo1_2", "CMP_sfc7mou1", "LGT_sfc7lig_1", "ANM_sfc7bac1a", 45.0f, 75.0f, 80.0f, 1050.0f, 6000.0f, 80.0f },
    { 0, "CMP_sfc7bac2", "CMP_sfc7clo2_1", "CMP_sfc7clo2_2", "CMP_sfc7mou2", "LGT_sfc7lig_2", "ANM_sfc7bac2a", 40.0f, 5.0f, 10.0f, 250.0f, 5000.0f, 80.0f },
    { 0, "CMP_sfc7bac3", "CMP_sfc7clo3_1", "CMP_sfc7clo3_2", "CMP_sfc7mou3", "LGT_sfc7lig_3", "ANM_sfc7bac3a", 10.0f, 10.0f, 30.0f, 2050.0f, 6000.0f, 80.0f },
    { 0, "CMP_sfc7bac4", "CMP_sfc7clo4_1", "CMP_sfc7clo4_2", "CMP_sfc7mou4", "LGT_sfc7lig_4", "ANM_sfc7bac4a", 16.0f, 31.0f, 43.0f, 1200.0f, 4500.0f, 80.0f },
};
const char* BaseMesh_C[1] = { "MDL_sfc5tur1" };
const char* SmallCoverMesh_C[7] = { "MDL_sfc5tur2", "MDL_sfc5tur3", "MDL_sfc5tur4", "MDL_sfc5tur5", "MDL_sfc5tur6", "MDL_sfc5tur7", "MDL_sfc5tur8" };
char* LargeCoverMesh_C[2];
const char* BgMatName_C[4] = { "MAT_sfc7bac1", "MAT_sfc7bac2", "MAT_sfc7bac3", "MAT_sfc7bac4" };
const char* BgMatName_C2[4] = { "MAT_sfc9dat1_3", "MAT_sfc9dat2_3", "MAT_sfc9dat3_3", "MAT_sfc9dat4_3" };
FOBJECT_INFO_TABLE EnterObjTBL_D[1] = { { 0, "CMP_sfd1sto1", 3, 2, 3, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_D[2] = { { "ANM_sfd2cas1a", "CMP_sfd2cas1", 0, 2, 2, 1, 2 }, { "ANM_sfd2cas2a", "CMP_sfd2cas2", 0, 2, 2, 1, 2 } };
FOBJECT_INFO_TABLE SubObjTBL_D[7] = {
    { 0, "CMP_sfd3cor1", 1, 1, 1, 0, 8 },
    { 0, "CMP_sfd3cor2", 1, 1, 1, 0, 8 },
    { 0, "CMP_sfd3she1", 1, 1, 1, 0, 2 },
    { 0, "CMP_sfd3she2", 1, 1, 1, 0, 2 },
    { "ANM_sfd3blo1a", "CMP_sfd3blo1", 1, 1, 1, 0, 2 },
    { "ANM_sfd3blo2a", "CMP_sfd3blo2", 1, 1, 1, 0, 2 },
    { "ANM_sfd3blo3a", "CMP_sfd3blo3", 1, 1, 1, 0, 2 },
};
FOBJECT_INFO_TABLE LakeObjTBL_D[1] = { { "ANM_sfd4lak1a", "CMP_sfd4lak1", 1, 1, 1, 0, 4 } };
FOBJECT_INFO_TABLE BaseObjTBL_D[3] = {
    { "ANM_sfd4roc1a", "CMP_sfd4roc1", 2, 1, 1, 0, 2 },
    { 0, "CMP_sfd4roc2", 2, 1, 1, 0, 2 },
    { "ANM_sfd4roc3a", "CMP_sfd4roc3", 2, 1, 1, 0, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_D[3] = {
    { "ANM_sfd4tre1a", "CMP_sfd4tre1", 2, 1, 1, 0, 8 },
    { "ANM_sfd4tre2a", "CMP_sfd4tre2", 2, 1, 1, 0, 8 },
    { "ANM_sfd4tre3a", "CMP_sfd4tre3", 2, 1, 1, 0, 2 },
};
BG_INFO_TABLE BG_TBL_D[4] = {
    { 0, "CMP_sfd7bac1", "CMP_sfd7clo1_1", "CMP_sfd7clo1_2", "CMP_sfd7mou1", "LGT_sfd7lig_1", "ANM_sfd7bac1a", 135.0f, 95.0f, 65.0f, 2050.0f, 4000.0f, 50.0f },
    { 0, "CMP_sfd7bac2", "CMP_sfd7clo2_1", "CMP_sfd7clo2_2", "CMP_sfd7mou2", "LGT_sfd7lig_2", "ANM_sfd7bac2a", 80.0f, 63.0f, 139.0f, 250.0f, 5800.0f, 60.0f },
    { 0, "CMP_sfd7bac3", "CMP_sfd7clo3_1", "CMP_sfd7clo3_2", "CMP_sfd7mou3", "LGT_sfd7lig_3", "ANM_sfd7bac3a", 82.0f, 75.0f, 90.0f, 3250.0f, 7000.0f, 90.0f },
    { 0, "CMP_sfd7bac4", "CMP_sfd7clo4_1", "CMP_sfd7clo4_2", "CMP_sfd7mou4", "LGT_sfd7lig_4", "ANM_sfd7bac4a", 136.0f, 158.0f, 166.0f, 200.0f, 7500.0f, 70.0f },
};
BG_INFO_TABLE BG_TBL_D2[4] = {
    { "CMP_sfd9bac1",
      "CMP_sfd9dat1_1",
      "CMP_sfd9dat1_2",
      "CMP_sfd9dat1_3",
      "CMP_sfd9mou1",
      "LGT_sfd9lig_1",
      "ANM_sfd9bac1a",
      0.0f,
      50.0f,
      40.0f,
      1050.0f,
      4000.0f,
      50.0f },
    { "CMP_sfd9bac2",
      "CMP_sfd9dat2_1",
      "CMP_sfd9dat2_2",
      "CMP_sfd9dat2_3",
      "CMP_sfd9mou2",
      "LGT_sfd9lig_2",
      "ANM_sfd9bac2a",
      100.0f,
      60.0f,
      100.0f,
      500.0f,
      4000.0f,
      75.0f },
    { "CMP_sfd9bac3",
      "CMP_sfd9dat3_1",
      "CMP_sfd9dat3_2",
      "CMP_sfd9dat3_3",
      "CMP_sfd9mou3",
      "LGT_sfd9lig_3",
      "ANM_sfd9bac3a",
      24.0f,
      17.0f,
      25.0f,
      750.0f,
      6500.0f,
      83.0f },
    { "CMP_sfd9bac4",
      "CMP_sfd9dat4_1",
      "CMP_sfd9dat4_2",
      "CMP_sfd9dat4_3",
      "CMP_sfd9mou4",
      "LGT_sfd9lig_4",
      "ANM_sfd9bac4a",
      45.0f,
      55.0f,
      55.0f,
      200.0f,
      5500.0f,
      80.0f },
};
BG_INFO_TABLE BG_TBL_D3[4] = {
    { 0, "CMP_sfd7bac1", "CMP_sfd7clo1_1", "CMP_sfd7clo1_2", "CMP_sfd7mou1", "LGT_sfd7lig_1", "ANM_sfd7bac1a", 25.0f, 115.0f, 135.0f, 2050.0f, 4000.0f, 50.0f },
    { 0, "CMP_sfd7bac2", "CMP_sfd7clo2_1", "CMP_sfd7clo2_2", "CMP_sfd7mou2", "LGT_sfd7lig_2", "ANM_sfd7bac2a", 80.0f, 63.0f, 139.0f, 250.0f, 5800.0f, 60.0f },
    { 0, "CMP_sfd7bac3", "CMP_sfd7clo3_1", "CMP_sfd7clo3_2", "CMP_sfd7mou3", "LGT_sfd7lig_3", "ANM_sfd7bac3a", 3.0f, 5.0f, 15.0f, 1250.0f, 6500.0f, 80.0f },
    { 0, "CMP_sfd7bac4", "CMP_sfd7clo4_1", "CMP_sfd7clo4_2", "CMP_sfd7mou4", "LGT_sfd7lig_4", "ANM_sfd7bac4a", 46.0f, 68.0f, 76.0f, 200.0f, 7500.0f, 70.0f },
};
const char* BaseMesh_D[1] = { "MDL_sfd5tur1" };
const char* SmallCoverMesh_D[7] = { "MDL_sfd5tur2", "MDL_sfd5tur3", "MDL_sfd5tur4", "MDL_sfd5tur5", "MDL_sfd5tur6", "MDL_sfd5tur7", "MDL_sfd5tur8" };
char* LargeCoverMesh_D[2];
const char* BgMatName_D[4] = { "MAT_sfd7bac1", "MAT_sfd7bac2", "MAT_sfd7bac3", "MAT_sfd7bac4" };
const char* BgMatName_D2[4] = { "MAT_sfd9dat1_3", "MAT_sfd9dat2_3", "MAT_sfd9dat3_3", "MAT_sfd9dat4_3" };
FOBJECT_INFO_TABLE EnterObjTBL_G[1] = { { 0, "CMP_sfg1tow1", 3, 3, 4, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_G[2] = { { 0, "CMP_sfg2heb1", 0, 1, 1, 1, 2 }, { 0, "CMP_sfg2heb2", 0, 1, 1, 1, 2 } };
FOBJECT_INFO_TABLE SubObjTBL_G[7] = {
    { 0, "CMP_sfg3roc1", 1, 1, 1, 0, 2 }, { 0, "CMP_sfg3roc2", 1, 1, 1, 0, 2 }, { 0, "CMP_sfg3hou1", 1, 2, 2, 0, 2 }, { 0, "CMP_sfg3hou2", 1, 2, 2, 0, 2 },
    { 0, "CMP_sfg3dha1", 1, 1, 1, 0, 2 }, { 0, "CMP_sfg3dha2", 1, 1, 1, 0, 2 }, { 0, "CMP_sfg3dha3", 1, 1, 1, 0, 2 },
};
FOBJECT_INFO_TABLE BaseObjTBL_G[3] = {
    { "ANM_sfg4jiz1a", "CMP_sfg4jiz1", 2, 1, 1, 0, 2 },
    { "ANM_sfg4jiz2a", "CMP_sfg4jiz2", 2, 1, 1, 0, 2 },
    { "ANM_sfg4jiz3a", "CMP_sfg4jiz3", 2, 1, 1, 0, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_G[3] = { { 0, "CMP_sfg4tre1", 2, 1, 1, 0, 2 }, { 0, "CMP_sfg4tre2", 2, 1, 1, 0, 2 }, { 0, "CMP_sfg4tre3", 2, 1, 1, 0, 2 } };
const char* BaseMesh_G[1] = { "MDL_sfg5tur1" };
const char* SmallCoverMesh_G[7] = { "MDL_sfg5tur2", "MDL_sfg5tur3", "MDL_sfg5tur4", "MDL_sfg5tur5", "MDL_sfg5tur6", "MDL_sfg5tur7", "MDL_sfg5tur8" };
char* LargeCoverMesh_G[2];
const char* BgMatName_G[8] = { "MAT_sfg7bac1", "MAT_sfg7bac2", "MAT_sfg7bac3", "MAT_sfg7bac4", "MAT_sfg7bac5", "MAT_sfg7bac6", "MAT_sfg7bac7", "MAT_sfg7bac8" };
const char* BgMatName_G2[8] = {
    "MAT_sfg9dat1_3", "MAT_sfg9dat2_3", "MAT_sfg9dat3_3", "MAT_sfg9dat4_3", "MAT_sfg9dat5_3", "MAT_sfg9dat6_3", "MAT_sfg9dat7_3", "MAT_sfg9dat8_3",
};
BG_INFO_TABLE BG_TBL_G[6] = {
    { "sfg7bac1", "CMP_sfg7bac1", "CMP_sfg7clo1_1", "CMP_sfg7clo1_2", "CMP_sfg7mou1", "LGT_sfg7lig_1", "ANM_sfg7bac1a", 255.0f, 255.0f, 245.0f, 2200.0f, 7800.0f, 70.0f },
    { "sfg7bac2", "CMP_sfg7bac2", "CMP_sfg7clo2_1", "CMP_sfg7clo2_2", "CMP_sfg7mou2", "LGT_sfg7lig_2", "ANM_sfg7bac2a", 80.0f, 40.0f, 70.0f, 200.0f, 3800.0f, 70.0f },
    { "sfg7bac3", "CMP_sfg7bac3", "CMP_sfg7clo3_1", "CMP_sfg7clo3_2", "CMP_sfg7mou3", "LGT_sfg7lig_3", "ANM_sfg7bac3a", 25.0f, 20.0f, 35.0f, 200.0f, 5800.0f, 90.0f },
    { "sfg7bac4", "CMP_sfg7bac4", "CMP_sfg7clo4_1", "CMP_sfg7clo4_2", "CMP_sfg7mou4", "LGT_sfg7lig_4", "ANM_sfg7bac4a", 85.0f, 90.0f, 90.0f, 200.0f, 5800.0f, 70.0f },
    { "sfg7bac5", "CMP_sfg7bac5", "CMP_sfg7clo5_1", "CMP_sfg7clo5_2", "CMP_sfg7mou5", "LGT_sfg7lig_5", "ANM_sfg7bac5a", 52.0f, 56.0f, 55.0f, 400.0f, 7000.0f, 90.0f },
    { "sfg7bac6", "CMP_sfg7bac6", "CMP_sfg7clo6_1", "CMP_sfg7clo6_2", "CMP_sfg7mou6", "LGT_sfg7lig_6", "ANM_sfg7bac6a", 25.0f, 39.0f, 37.0f, 1000.0f, 7000.0f, 90.0f },
};
BG_INFO_TABLE BG_TBL_G2[6] = {
    { "CMP_sfg9bac1",
      "CMP_sfg9dat1_1",
      "CMP_sfg9dat1_2",
      "CMP_sfg9dat1_3",
      "CMP_sfg9mou1",
      "LGT_sfg9lig_1",
      "ANM_sfg9bac1a",
      125.0f,
      200.0f,
      225.0f,
      2200.0f,
      7800.0f,
      90.0f },
    { "CMP_sfg9bac2",
      "CMP_sfg9dat2_1",
      "CMP_sfg9dat2_2",
      "CMP_sfg9dat2_3",
      "CMP_sfg9mou2",
      "LGT_sfg9lig_2",
      "ANM_sfg9bac2a",
      90.0f,
      55.0f,
      75.0f,
      1000.0f,
      8000.0f,
      85.0f },
    { "CMP_sfg9bac3",
      "CMP_sfg9dat3_1",
      "CMP_sfg9dat3_2",
      "CMP_sfg9dat3_3",
      "CMP_sfg9mou3",
      "LGT_sfg9lig_3",
      "ANM_sfg9bac3a",
      30.0f,
      25.0f,
      40.0f,
      200.0f,
      5800.0f,
      90.0f },
    { "CMP_sfg9bac4",
      "CMP_sfg9dat4_1",
      "CMP_sfg9dat4_2",
      "CMP_sfg9dat4_3",
      "CMP_sfg9mou4",
      "LGT_sfg9lig_4",
      "ANM_sfg9bac4a",
      105.0f,
      100.0f,
      90.0f,
      200.0f,
      5800.0f,
      70.0f },
    { "CMP_sfg9bac5",
      "CMP_sfg9dat5_1",
      "CMP_sfg9dat5_2",
      "CMP_sfg9dat5_3",
      "CMP_sfg9mou5",
      "LGT_sfg9lig_5",
      "ANM_sfg9bac5a",
      50.0f,
      53.0f,
      50.0f,
      300.0f,
      6000.0f,
      90.0f },
    { "CMP_sfg9bac6",
      "CMP_sfg9dat6_1",
      "CMP_sfg9dat6_2",
      "CMP_sfg9dat6_3",
      "CMP_sfg9mou6",
      "LGT_sfg9lig_6",
      "ANM_sfg9bac6a",
      20.0f,
      40.0f,
      35.0f,
      1000.0f,
      7000.0f,
      90.0f },
};
BG_INFO_TABLE BG_TBL_G3[6] = {
    { "sfg7bac1", "CMP_sfg7bac1", "CMP_sfg7clo1_1", "CMP_sfg7clo1_2", "CMP_sfg7mou1", "LGT_sfg7lig_1", "ANM_sfg7bac1a", 85.0f, 170.0f, 185.0f, 2200.0f, 7800.0f, 70.0f },
    { "sfg7bac2", "CMP_sfg7bac2", "CMP_sfg7clo2_1", "CMP_sfg7clo2_2", "CMP_sfg7mou2", "LGT_sfg7lig_2", "ANM_sfg7bac2a", 80.0f, 40.0f, 70.0f, 200.0f, 3800.0f, 70.0f },
    { "sfg7bac3", "CMP_sfg7bac3", "CMP_sfg7clo3_1", "CMP_sfg7clo3_2", "CMP_sfg7mou3", "LGT_sfg7lig_3", "ANM_sfg7bac3a", 25.0f, 20.0f, 35.0f, 200.0f, 5800.0f, 90.0f },
    { "sfg7bac4", "CMP_sfg7bac4", "CMP_sfg7clo4_1", "CMP_sfg7clo4_2", "CMP_sfg7mou4", "LGT_sfg7lig_4", "ANM_sfg7bac4a", 85.0f, 90.0f, 90.0f, 200.0f, 5800.0f, 70.0f },
    { "sfg7bac5", "CMP_sfg7bac5", "CMP_sfg7clo5_1", "CMP_sfg7clo5_2", "CMP_sfg7mou5", "LGT_sfg7lig_5", "ANM_sfg7bac5a", 52.0f, 56.0f, 55.0f, 400.0f, 7000.0f, 90.0f },
    { "sfg7bac6", "CMP_sfg7bac6", "CMP_sfg7clo6_1", "CMP_sfg7clo6_2", "CMP_sfg7mou6", "LGT_sfg7lig_6", "ANM_sfg7bac6a", 25.0f, 39.0f, 37.0f, 1000.0f, 7000.0f, 90.0f },
};
FOBJECT_INFO_TABLE EnterObjTBL_H[1] = { { 0, "CMP_sfh1tow1", 3, 3, 3, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_H[2] = { { "ANM_sfh2mam1a", "CMP_sfh2mam1", 0, 2, 2, 0, 8 }, { 0, "CMP_sfh2mam2", 0, 2, 2, 0, 8 } };
FOBJECT_INFO_TABLE SubObjTBL_H[7] = {
    { 0, "CMP_sfh3wha1", 1, 2, 2, 2, 2 }, { "ANM_sfh3wha2a", "CMP_sfh3wha2", 1, 2, 2, 2, 2 },
    { 0, "CMP_sfh3shi1", 1, 2, 2, 2, 2 }, { 0, "CMP_sfh3hou1", 1, 2, 2, 0, 8 },
    { 0, "CMP_sfh3fis1", 1, 1, 1, 2, 2 }, { 0, "CMP_sfh3fis2", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfh3fis3", 1, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE BaseObjTBL_H[3] = {
    { "ANM_sfh4roc1a", "CMP_sfh4roc1", 2, 1, 1, 2, 2 },
    { "ANM_sfh4roc2a", "CMP_sfh4roc2", 2, 1, 1, 2, 2 },
    { "ANM_sfh4roc3a", "CMP_sfh4roc3", 2, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_H[3] = { { 0, "CMP_sfh4pil1", 2, 1, 1, 0, 8 }, { "ANM_sfh4pil2a", "CMP_sfh4pil2", 2, 1, 1, 2, 2 }, { 0, "CMP_sfh4pil3", 2, 1, 1, 0, 8 } };
const char* BaseMesh_H[1] = { "MDL_sfh5tur1" };
const char* SmallCoverMesh_H[7] = { "MDL_sfh5tur2", "MDL_sfh5tur3", "MDL_sfh5tur4", "MDL_sfh5tur5", "MDL_sfh5tur6", "MDL_sfh5tur7", "MDL_sfh5tur8" };
char* LargeCoverMesh_H[2];
const char* BgMatName_H[6] = { "MAT_sfh7bac1", "MAT_sfh7bac2", "MAT_sfh7bac3", "MAT_sfh7bac4", "MAT_sfh7bac5", "MAT_sfh7bac6" };
const char* BgMatName_H2[6] = { "MAT_sfh9dat1_3", "MAT_sfh9dat2_3", "MAT_sfh9dat3_3", "MAT_sfh9dat4_3", "MAT_sfh9dat5_3", "MAT_sfh9dat6_3" };
BG_INFO_TABLE BG_TBL_H[6] = {
    { "sfh7bac1", "CMP_sfh7bac1", "CMP_sfh7clo1_1", "CMP_sfh7clo1_2", "CMP_sfh7mou1", "LGT_sfh7lig_1", "ANM_sfh7bac1a", 160.0f, 205.0f, 218.0f, 250.0f, 7800.0f, 90.0f },
    { "sfh7bac2", "CMP_sfh7bac2", "CMP_sfh7clo2_1", "CMP_sfh7clo2_2", "CMP_sfh7mou2", "LGT_sfh7lig_2", "ANM_sfh7bac2a", 210.0f, 150.0f, 101.0f, 250.0f, 9800.0f, 90.0f },
    { "sfh7bac3", "CMP_sfh7bac3", "CMP_sfh7clo3_1", "CMP_sfh7clo3_2", "CMP_sfh7mou3", "LGT_sfh7lig_3", "ANM_sfh7bac3a", 26.0f, 60.0f, 70.0f, 2400.0f, 6800.0f, 70.0f },
    { "sfh7bac4", "CMP_sfh7bac4", "CMP_sfh7clo4_1", "CMP_sfh7clo4_2", "CMP_sfh7mou4", "LGT_sfh7lig_4", "ANM_sfh7bac4a", 86.0f, 105.0f, 102.0f, 300.0f, 2800.0f, 70.0f },
    { "sfh7bac5", "CMP_sfh7bac5", "CMP_sfh7clo5_1", "CMP_sfh7clo5_2", "CMP_sfh7mou5", "LGT_sfh7lig_5", "ANM_sfh7bac5a", 35.0f, 67.0f, 75.0f, 250.0f, 3000.0f, 75.0f },
    { "sfh7bac6", "CMP_sfh7bac6", "CMP_sfh7clo6_1", "CMP_sfh7clo6_2", "CMP_sfh7mou6", "LGT_sfh7lig_6", "ANM_sfh7bac6a", 30.0f, 45.0f, 50.0f, 250.0f, 2800.0f, 90.0f },
};
BG_INFO_TABLE BG_TBL_H2[6] = {
    { "CMP_sfh9bac1",
      "CMP_sfh9dat1_1",
      "CMP_sfh9dat1_2",
      "CMP_sfh9dat1_3",
      "CMP_sfh9mou1",
      "LGT_sfh9lig_1",
      "ANM_sfh9bac1a",
      160.0f,
      200.0f,
      215.0f,
      250.0f,
      7800.0f,
      90.0f },
    { "CMP_sfh9bac2",
      "CMP_sfh9dat2_1",
      "CMP_sfh9dat2_2",
      "CMP_sfh9dat2_3",
      "CMP_sfh9mou2",
      "LGT_sfh9lig_2",
      "ANM_sfh9bac2a",
      220.0f,
      135.0f,
      61.0f,
      250.0f,
      9800.0f,
      90.0f },
    { "CMP_sfh9bac3",
      "CMP_sfh9dat3_1",
      "CMP_sfh9dat3_2",
      "CMP_sfh9dat3_3",
      "CMP_sfh9mou3",
      "LGT_sfh9lig_3",
      "ANM_sfh9bac3a",
      30.0f,
      60.0f,
      65.0f,
      300.0f,
      2800.0f,
      70.0f },
    { "CMP_sfh9bac4",
      "CMP_sfh9dat4_1",
      "CMP_sfh9dat4_2",
      "CMP_sfh9dat4_3",
      "CMP_sfh9mou4",
      "LGT_sfh9lig_4",
      "ANM_sfh9bac4a",
      100.0f,
      120.0f,
      126.0f,
      300.0f,
      6800.0f,
      70.0f },
    { "CMP_sfh9bac5",
      "CMP_sfh9dat5_1",
      "CMP_sfh9dat5_2",
      "CMP_sfh9dat5_3",
      "CMP_sfh9mou5",
      "LGT_sfh9lig_5",
      "ANM_sfh9bac5a",
      35.0f,
      70.0f,
      80.0f,
      1250.0f,
      3800.0f,
      90.0f },
    { "CMP_sfh9bac6",
      "CMP_sfh9dat6_1",
      "CMP_sfh9dat6_2",
      "CMP_sfh9dat6_3",
      "CMP_sfh9mou6",
      "LGT_sfh9lig_6",
      "ANM_sfh9bac6a",
      30.0f,
      47.0f,
      50.0f,
      250.0f,
      2800.0f,
      90.0f },
};
BG_INFO_TABLE BG_TBL_H3[6] = {
    { "sfh7bac1", "CMP_sfh7bac1", "CMP_sfh7clo1_1", "CMP_sfh7clo1_2", "CMP_sfh7mou1", "LGT_sfh7lig_1", "ANM_sfh7bac1a", 160.0f, 205.0f, 218.0f, 250.0f, 7800.0f, 90.0f },
    { "sfh7bac2", "CMP_sfh7bac2", "CMP_sfh7clo2_1", "CMP_sfh7clo2_2", "CMP_sfh7mou2", "LGT_sfh7lig_2", "ANM_sfh7bac2a", 210.0f, 150.0f, 101.0f, 250.0f, 9800.0f, 90.0f },
    { "sfh7bac3", "CMP_sfh7bac3", "CMP_sfh7clo3_1", "CMP_sfh7clo3_2", "CMP_sfh7mou3", "LGT_sfh7lig_3", "ANM_sfh7bac3a", 26.0f, 60.0f, 70.0f, 2400.0f, 6800.0f, 70.0f },
    { "sfh7bac4", "CMP_sfh7bac4", "CMP_sfh7clo4_1", "CMP_sfh7clo4_2", "CMP_sfh7mou4", "LGT_sfh7lig_4", "ANM_sfh7bac4a", 86.0f, 105.0f, 102.0f, 300.0f, 2800.0f, 70.0f },
    { "sfh7bac5", "CMP_sfh7bac5", "CMP_sfh7clo5_1", "CMP_sfh7clo5_2", "CMP_sfh7mou5", "LGT_sfh7lig_5", "ANM_sfh7bac5a", 35.0f, 67.0f, 75.0f, 250.0f, 3000.0f, 75.0f },
    { "sfh7bac6", "CMP_sfh7bac6", "CMP_sfh7clo6_1", "CMP_sfh7clo6_2", "CMP_sfh7mou6", "LGT_sfh7lig_6", "ANM_sfh7bac6a", 30.0f, 45.0f, 50.0f, 250.0f, 2800.0f, 90.0f },
};
FOBJECT_INFO_TABLE EnterObjTBL_I[1] = { { "ANM_sfi1tow1a", "CMP_sfi1tow1", 3, 3, 3, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_I[2] = { { "ANM_sfi2tow1a", "CMP_sfi2tow1", 0, 3, 1, 2, 8 }, { "ANM_sfi2tow2a", "CMP_sfi2tow2", 0, 3, 1, 2, 8 } };
FOBJECT_INFO_TABLE SubObjTBL_I[4] = {
    { "ANM_sfi3roc1a", "CMP_sfi3roc1", 1, 2, 1, 2, 8 },
    { "ANM_sfi3roc2a", "CMP_sfi3roc2", 1, 3, 1, 2, 8 },
    { "ANM_sfi3pas1a", "CMP_sfi3pas1", 1, 3, 1, 2, 8 },
    { "ANM_sfi3pas2a", "CMP_sfi3pas2", 1, 3, 1, 2, 8 },
};
FOBJECT_INFO_TABLE BaseObjTBL_I[6] = {
    { "ANM_sfi4roc1a", "CMP_sfi4roc1", 2, 1, 1, 0, 2 }, { "ANM_sfi4roc2a", "CMP_sfi4roc2", 2, 1, 1, 0, 2 }, { "ANM_sfi4roc3a", "CMP_sfi4roc3", 2, 1, 1, 0, 2 },
    { "ANM_sfi3tom1a", "CMP_sfi3tom1", 1, 1, 1, 2, 2 }, { "ANM_sfi3tom2a", "CMP_sfi3tom2", 1, 2, 1, 2, 2 }, { 0, "CMP_sfi3tom3", 1, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_I[3] = { { 0, "CMP_sfi4tre1", 2, 1, 1, 0, 2 }, { 0, "CMP_sfi4tre2", 2, 1, 1, 0, 2 }, { 0, "CMP_sfi4tre3", 2, 1, 1, 0, 2 } };
BG_INFO_TABLE BG_TBL_I[8] = {
    { 0, "CMP_sfi7bac1", "CMP_sfi7clo1_1", "CMP_sfi7clo1_2", "CMP_sfi7mou1", "LGT_sfi7lig_1", "ANM_sfi7bac1a", 80.0f, 75.0f, 85.0f, 1250.0f, 7200.0f, 80.0f },
    { 0, "CMP_sfi7bac2", "CMP_sfi7clo2_1", "CMP_sfi7clo2_2", "CMP_sfi7mou2", "LGT_sfi7lig_2", "ANM_sfi7bac2a", 20.0f, 15.0f, 40.0f, 1250.0f, 7000.0f, 60.0f },
    { 0, "CMP_sfi7bac3", "CMP_sfi7clo3_1", "CMP_sfi7clo3_2", "CMP_sfi7mou3", "LGT_sfi7lig_3", "ANM_sfi7bac3a", 10.0f, 5.0f, 30.0f, 500.0f, 6500.0f, 60.0f },
    { 0, "CMP_sfi7bac4", "CMP_sfi7clo4_1", "CMP_sfi7clo4_2", "CMP_sfi7mou4", "LGT_sfi7lig_4", "ANM_sfi7bac4a", 0.0f, 10.0f, 55.0f, 250.0f, 6500.0f, 70.0f },
    { 0, "CMP_sfi7bac5", "CMP_sfi7clo5_1", "CMP_sfi7clo5_2", "CMP_sfi7mou5", "LGT_sfi7lig_5", "ANM_sfi7bac5a", 20.0f, 25.0f, 35.0f, 250.0f, 4500.0f, 70.0f },
    { 0, "CMP_sfi7bac6", "CMP_sfi7clo6_1", "CMP_sfi7clo6_2", "CMP_sfi7mou6", "LGT_sfi7lig_6", "ANM_sfi7bac6a", 5.0f, 5.0f, 45.0f, 200.0f, 6500.0f, 85.0f },
    { 0, "CMP_sfi7bac7", "CMP_sfi7clo7_1", "CMP_sfi7clo7_2", "CMP_sfi7mou7", "LGT_sfi7lig_7", "ANM_sfi7bac7a", 18.0f, 13.0f, 18.0f, 400.0f, 7500.0f, 90.0f },
    { 0, "CMP_sfi7bac8", "CMP_sfi7clo8_1", "CMP_sfi7clo8_2", "CMP_sfi7mou8", "LGT_sfi7lig_8", "ANM_sfi7bac8a", 15.0f, 10.0f, 20.0f, 500.0f, 6500.0f, 75.0f },
};
BG_INFO_TABLE BG_TBL_I2[8] = {
    { "CMP_sfi9bac1",
      "CMP_sfi9dat1_1",
      "CMP_sfi9dat1_2",
      "CMP_sfi9dat1_3",
      "CMP_sfi9mou1",
      "LGT_sfi9lig_1",
      "ANM_sfi9bac1a",
      17.0f,
      11.0f,
      13.0f,
      1250.0f,
      5500.0f,
      85.0f },
    { "CMP_sfi9bac2",
      "CMP_sfi9dat2_1",
      "CMP_sfi9dat2_2",
      "CMP_sfi9dat2_3",
      "CMP_sfi9mou2",
      "LGT_sfi9lig_2",
      "ANM_sfi9bac2a",
      17.0f,
      10.0f,
      17.0f,
      150.0f,
      6100.0f,
      90.0f },
    { "CMP_sfi9bac3",
      "CMP_sfi9dat3_1",
      "CMP_sfi9dat3_2",
      "CMP_sfi9dat3_3",
      "CMP_sfi9mou3",
      "LGT_sfi9lig_3",
      "ANM_sfi9bac3a",
      5.0f,
      5.0f,
      20.0f,
      1350.0f,
      7500.0f,
      90.0f },
    { "CMP_sfi9bac4",
      "CMP_sfi9dat4_1",
      "CMP_sfi9dat4_2",
      "CMP_sfi9dat4_3",
      "CMP_sfi9mou4",
      "LGT_sfi9lig_4",
      "ANM_sfi9bac4a",
      0.0f,
      5.0f,
      15.0f,
      1300.0f,
      6900.0f,
      85.0f },
    { "CMP_sfi9bac5",
      "CMP_sfi9dat5_1",
      "CMP_sfi9dat5_2",
      "CMP_sfi9dat5_3",
      "CMP_sfi9mou5",
      "LGT_sfi9lig_5",
      "ANM_sfi9bac5a",
      20.0f,
      0.0f,
      15.0f,
      1250.0f,
      7500.0f,
      70.0f },
    { "CMP_sfi9bac6",
      "CMP_sfi9dat6_1",
      "CMP_sfi9dat6_2",
      "CMP_sfi9dat6_3",
      "CMP_sfi9mou6",
      "LGT_sfi9lig_6",
      "ANM_sfi9bac6a",
      7.0f,
      16.0f,
      27.0f,
      400.0f,
      6500.0f,
      85.0f },
    { "CMP_sfi9bac7",
      "CMP_sfi9dat7_1",
      "CMP_sfi9dat7_2",
      "CMP_sfi9dat7_3",
      "CMP_sfi9mou7",
      "LGT_sfi9lig_7",
      "ANM_sfi9bac7a",
      10.0f,
      0.0f,
      7.0f,
      1200.0f,
      6500.0f,
      80.0f },
    { "CMP_sfi9bac8", "CMP_sfi9dat8_1", "CMP_sfi9dat8_2", "CMP_sfi9dat8_3", "CMP_sfi9mou8", "LGT_sfi9lig_8", "ANM_sfi9bac8a", 8.0f, 0.0f, 8.0f, 400.0f, 6500.0f, 85.0f },
};
BG_INFO_TABLE BG_TBL_I3[8] = {
    { 0, "CMP_sfi7bac1", "CMP_sfi7clo1_1", "CMP_sfi7clo1_2", "CMP_sfi7mou1", "LGT_sfi7lig_1", "ANM_sfi7bac1a", 10.0f, 5.0f, 25.0f, 1250.0f, 6800.0f, 80.0f },
    { 0, "CMP_sfi7bac2", "CMP_sfi7clo2_1", "CMP_sfi7clo2_2", "CMP_sfi7mou2", "LGT_sfi7lig_2", "ANM_sfi7bac2a", 10.0f, 7.0f, 10.0f, 1250.0f, 6800.0f, 84.0f },
    { 0, "CMP_sfi7bac3", "CMP_sfi7clo3_1", "CMP_sfi7clo3_2", "CMP_sfi7mou3", "LGT_sfi7lig_3", "ANM_sfi7bac3a", 10.0f, 5.0f, 30.0f, 500.0f, 6500.0f, 60.0f },
    { 0, "CMP_sfi7bac4", "CMP_sfi7clo4_1", "CMP_sfi7clo4_2", "CMP_sfi7mou4", "LGT_sfi7lig_4", "ANM_sfi7bac4a", 0.0f, 6.0f, 25.0f, 250.0f, 6500.0f, 70.0f },
    { 0, "CMP_sfi7bac5", "CMP_sfi7clo5_1", "CMP_sfi7clo5_2", "CMP_sfi7mou5", "LGT_sfi7lig_5", "ANM_sfi7bac5a", 30.0f, 27.0f, 40.0f, 250.0f, 4500.0f, 75.0f },
    { 0, "CMP_sfi7bac6", "CMP_sfi7clo6_1", "CMP_sfi7clo6_2", "CMP_sfi7mou6", "LGT_sfi7lig_6", "ANM_sfi7bac6a", 5.0f, 25.0f, 35.0f, 200.0f, 4300.0f, 80.0f },
    { 0, "CMP_sfi7bac7", "CMP_sfi7clo7_1", "CMP_sfi7clo7_2", "CMP_sfi7mou7", "LGT_sfi7lig_7", "ANM_sfi7bac7a", 18.0f, 13.0f, 18.0f, 400.0f, 7500.0f, 90.0f },
    { 0, "CMP_sfi7bac8", "CMP_sfi7clo8_1", "CMP_sfi7clo8_2", "CMP_sfi7mou8", "LGT_sfi7lig_8", "ANM_sfi7bac8a", 15.0f, 10.0f, 20.0f, 500.0f, 6500.0f, 75.0f },
};
const char* BaseMesh_I[1] = { "MDL_sfi5tur1" };
const char* SmallCoverMesh_I[7] = { "MDL_sfi5tur2", "MDL_sfi5tur3", "MDL_sfi5tur4", "MDL_sfi5tur5", "MDL_sfi5tur6", "MDL_sfi5tur7", "MDL_sfi5tur8" };
char* LargeCoverMesh_I[2];
const char* BgMatName_I[8] = { "MAT_sfi7bac1", "MAT_sfi7bac2", "MAT_sfi7bac3", "MAT_sfi7bac4", "MAT_sfi7bac5", "MAT_sfi7bac6", "MAT_sfi7bac7", "MAT_sfi7bac8" };
const char* BgMatName_I2[8] = {
    "MAT_sfi9dat1_3", "MAT_sfi9dat2_3", "MAT_sfi9dat3_3", "MAT_sfi9dat4_3", "MAT_sfi9dat5_3", "MAT_sfi9dat6_3", "MAT_sfi9dat7_3", "MAT_sfi9dat8_3",
};
FOBJECT_INFO_TABLE EnterObjTBL_K[1] = { { "ANM_sfk1sto1a", "CMP_sfk1sto1", 3, 2, 2, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_K[2] = { { "ANM_sfk2tre1a", "CMP_sfk2tre1", 0, 1, 1, 2, 2 }, { "ANM_sfk2tre2a", "CMP_sfk2tre2", 0, 1, 1, 2, 2 } };
FOBJECT_INFO_TABLE LakeObjTBL_K[1] = { { "ANM_sfk4lak1a", "CMP_sfk4lak1", 1, 1, 1, 0, 4 } };
FOBJECT_INFO_TABLE SubObjTBL_K[9] = {
    { 0, "CMP_sfk3roc1", 1, 2, 1, 0, 8 },
    { 0, "CMP_sfk3roc2", 1, 1, 1, 0, 8 },
    { 0, "CMP_sfk3roc1", 1, 2, 1, 0, 8 },
    { 0, "CMP_sfk3roc2", 1, 1, 1, 0, 8 },
    { 0, "CMP_sfk3ske1", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfk3ske2", 1, 1, 1, 2, 2 },
    { "ANM_sfk3pil3a", "CMP_sfk3pil1", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfk3pil2", 1, 1, 1, 2, 2 },
    { "ANM_sfk3pil3a", "CMP_sfk3pil3", 1, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE BaseObjTBL_K[3] = {
    { "ANM_sfk4ins1a", "CMP_sfk4ins1", 2, 1, 1, 2, 2 },
    { "ANM_sfk4ins2a", "CMP_sfk4ins2", 2, 1, 1, 2, 2 },
    { 0, "CMP_sfk4ins3", 2, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_K[2] = { { "ANM_sfk4tre1a", "CMP_sfk4tre1", 2, 1, 1, 2, 2 }, { 0, "CMP_sfk4tre2", 2, 1, 1, 2, 2 } };
const char* BaseMesh_K[1] = { "MDL_sfk5tur1" };
const char* SmallCoverMesh_K[7] = { "MDL_sfk5tur2", "MDL_sfk5tur3", "MDL_sfk5tur4", "MDL_sfk5tur5", "MDL_sfk5tur6", "MDL_sfk5tur7", "MDL_sfk5tur8" };
char* LargeCoverMesh_K[2];
const char* BgMatName_K[8] = { "MAT_sfk7bac1", "MAT_sfk7bac2", "MAT_sfk7bac3", "MAT_sfk7bac4", "MAT_sfk7bac5", "MAT_sfk7bac6", "MAT_sfk7bac7", "MAT_sfk7bac8" };
const char* BgMatName_K2[8] = {
    "MAT_sfk9dat1_3", "MAT_sfk9dat2_3", "MAT_sfk9dat3_3", "MAT_sfk9dat4_3", "MAT_sfk9dat5_3", "MAT_sfk9dat6_3", "MAT_sfk9dat7_3", "MAT_sfk9dat8_3",
};
BG_INFO_TABLE BG_TBL_K[8] = {
    { 0, "CMP_sfk7bac1", "CMP_sfk7clo1_1", "CMP_sfk7clo1_2", "CMP_sfk7mou1", "LGT_sfk7lig_1", "ANM_sfk7bac1a", 255.0f, 215.0f, 165.0f, 2050.0f, 10500.0f, 90.0f },
    { 0, "CMP_sfk7bac2", "CMP_sfk7clo2_1", "CMP_sfk7clo2_2", "CMP_sfk7mou2", "LGT_sfk7lig_2", "ANM_sfk7bac2a", 255.0f, 240.0f, 80.0f, 300.0f, 8500.0f, 70.0f },
    { 0, "CMP_sfk7bac3", "CMP_sfk7clo3_1", "CMP_sfk7clo3_2", "CMP_sfk7mou3", "LGT_sfk7lig_3", "ANM_sfk7bac3a", 45.0f, 30.0f, 15.0f, 200.0f, 8500.0f, 70.0f },
    { 0, "CMP_sfk7bac4", "CMP_sfk7clo4_1", "CMP_sfk7clo4_2", "CMP_sfk7mou4", "LGT_sfk7lig_4", "ANM_sfk7bac4a", 95.0f, 70.0f, 50.0f, 300.0f, 7500.0f, 70.0f },
    { 0, "CMP_sfk7bac5", "CMP_sfk7clo5_1", "CMP_sfk7clo5_2", "CMP_sfk7mou5", "LGT_sfk7lig_5", "ANM_sfk7bac5a", 10.0f, 10.0f, 25.0f, 1100.0f, 5500.0f, 70.0f },
    { 0, "CMP_sfk7bac6", "CMP_sfk7clo6_1", "CMP_sfk7clo6_2", "CMP_sfk7mou6", "LGT_sfk7lig_6", "ANM_sfk7bac6a", 32.0f, 35.0f, 40.0f, 200.0f, 4800.0f, 85.0f },
    { 0, "CMP_sfk7bac7", "CMP_sfk7clo7_1", "CMP_sfk7clo7_2", "CMP_sfk7mou7", "LGT_sfk7lig_7", "ANM_sfk7bac7a", 18.0f, 17.0f, 16.0f, 1100.0f, 4500.0f, 70.0f },
    { 0, "CMP_sfk7bac8", "CMP_sfk7clo8_1", "CMP_sfk7clo8_2", "CMP_sfk7mou8", "LGT_sfk7lig_8", "ANM_sfk7bac8a", 19.0f, 17.0f, 14.0f, 900.0f, 5000.0f, 80.0f },
};
BG_INFO_TABLE BG_TBL_K2[8] = {
    { "CMP_sfk9bac1",
      "CMP_sfk9dat1_1",
      "CMP_sfk9dat1_2",
      "CMP_sfk9dat1_3",
      "CMP_sfk9mou1",
      "LGT_sfk9lig_1",
      "ANM_sfk9bac1a",
      34.0f,
      28.0f,
      26.0f,
      350.0f,
      5500.0f,
      85.0f },
    { "CMP_sfk9bac2",
      "CMP_sfk9dat2_1",
      "CMP_sfk9dat2_2",
      "CMP_sfk9dat2_3",
      "CMP_sfk9mou2",
      "LGT_sfk9lig_2",
      "ANM_sfk9bac2a",
      255.0f,
      240.0f,
      80.0f,
      300.0f,
      8500.0f,
      70.0f },
    { "CMP_sfk9bac3",
      "CMP_sfk9dat3_1",
      "CMP_sfk9dat3_2",
      "CMP_sfk9dat3_3",
      "CMP_sfk9mou3",
      "LGT_sfk9lig_3",
      "ANM_sfk9bac3a",
      25.0f,
      8.0f,
      0.0f,
      1200.0f,
      7500.0f,
      70.0f },
    { "CMP_sfk9bac4",
      "CMP_sfk9dat4_1",
      "CMP_sfk9dat4_2",
      "CMP_sfk9dat4_3",
      "CMP_sfk9mou4",
      "LGT_sfk9lig_4",
      "ANM_sfk9bac4a",
      34.0f,
      26.0f,
      21.0f,
      700.0f,
      6500.0f,
      90.0f },
    { "CMP_sfk9bac5",
      "CMP_sfk9dat5_1",
      "CMP_sfk9dat5_2",
      "CMP_sfk9dat5_3",
      "CMP_sfk9mou5",
      "LGT_sfk9lig_5",
      "ANM_sfk9bac5a",
      21.0f,
      5.0f,
      31.0f,
      100.0f,
      7500.0f,
      75.0f },
    { "CMP_sfk9bac6",
      "CMP_sfk9dat6_1",
      "CMP_sfk9dat6_2",
      "CMP_sfk9dat6_3",
      "CMP_sfk9mou6",
      "LGT_sfk9lig_6",
      "ANM_sfk9bac6a",
      53.0f,
      40.0f,
      45.0f,
      200.0f,
      3000.0f,
      60.0f },
    { "CMP_sfk9bac7",
      "CMP_sfk9dat7_1",
      "CMP_sfk9dat7_2",
      "CMP_sfk9dat7_3",
      "CMP_sfk9mou7",
      "LGT_sfk9lig_7",
      "ANM_sfk9bac7a",
      27.0f,
      16.0f,
      8.0f,
      600.0f,
      6500.0f,
      70.0f },
    { "CMP_sfk9bac8",
      "CMP_sfk9dat8_1",
      "CMP_sfk9dat8_2",
      "CMP_sfk9dat8_3",
      "CMP_sfk9mou8",
      "LGT_sfk9lig_8",
      "ANM_sfk9bac8a",
      30.0f,
      13.0f,
      10.0f,
      1500.0f,
      7000.0f,
      65.0f },
};
BG_INFO_TABLE BG_TBL_K3[8] = {
    { 0, "CMP_sfk7bac1", "CMP_sfk7clo1_1", "CMP_sfk7clo1_2", "CMP_sfk7mou1", "LGT_sfk7lig_1", "ANM_sfk7bac1a", 33.0f, 28.0f, 27.0f, 2050.0f, 6500.0f, 90.0f },
    { 0, "CMP_sfk7bac2", "CMP_sfk7clo2_1", "CMP_sfk7clo2_2", "CMP_sfk7mou2", "LGT_sfk7lig_2", "ANM_sfk7bac2a", 255.0f, 240.0f, 80.0f, 300.0f, 8500.0f, 70.0f },
    { 0, "CMP_sfk7bac3", "CMP_sfk7clo3_1", "CMP_sfk7clo3_2", "CMP_sfk7mou3", "LGT_sfk7lig_3", "ANM_sfk7bac3a", 32.0f, 27.0f, 12.0f, 3200.0f, 8500.0f, 70.0f },
    { 0, "CMP_sfk7bac4", "CMP_sfk7clo4_1", "CMP_sfk7clo4_2", "CMP_sfk7mou4", "LGT_sfk7lig_4", "ANM_sfk7bac4a", 33.0f, 25.0f, 10.0f, 300.0f, 7500.0f, 85.0f },
    { 0, "CMP_sfk7bac5", "CMP_sfk7clo5_1", "CMP_sfk7clo5_2", "CMP_sfk7mou5", "LGT_sfk7lig_5", "ANM_sfk7bac5a", 10.0f, 10.0f, 35.0f, 1100.0f, 5500.0f, 70.0f },
    { 0, "CMP_sfk7bac6", "CMP_sfk7clo6_1", "CMP_sfk7clo6_2", "CMP_sfk7mou6", "LGT_sfk7lig_6", "ANM_sfk7bac6a", 33.0f, 32.0f, 35.0f, 200.0f, 4800.0f, 85.0f },
    { 0, "CMP_sfk7bac7", "CMP_sfk7clo7_1", "CMP_sfk7clo7_2", "CMP_sfk7mou7", "LGT_sfk7lig_7", "ANM_sfk7bac7a", 18.0f, 17.0f, 16.0f, 1100.0f, 4500.0f, 70.0f },
    { 0, "CMP_sfk7bac8", "CMP_sfk7clo8_1", "CMP_sfk7clo8_2", "CMP_sfk7mou8", "LGT_sfk7lig_8", "ANM_sfk7bac8a", 29.0f, 19.0f, 17.0f, 900.0f, 5000.0f, 80.0f },
};
FOBJECT_INFO_TABLE EnterObjTBL_M[1] = { { 0, "CMP_sfm1sto1", 3, 2, 2, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_M[2] = { { "ANM_sfm2mus1a", "CMP_sfm2mus1", 0, 2, 2, 2, 2 }, { "ANM_sfm2mus2a", "CMP_sfm2mus2", 0, 2, 2, 2, 2 } };
FOBJECT_INFO_TABLE LakeObjTBL_M[1] = { { 0, "CMP_sfm4lak1", 1, 1, 1, 0, 4 } };
FOBJECT_INFO_TABLE SubObjTBL_M[7] = {
    { 0, "CMP_sfm3roc1", 1, 2, 2, 2, 2 },
    { 0, "CMP_sfm3roc2", 1, 2, 2, 2, 2 },
    { "ANM_sfm3mus1a", "CMP_sfm3mus1", 1, 1, 1, 2, 2 },
    { 0, "CMP_sfm3mus2", 1, 1, 1, 2, 2 },
    { "ANM_sfm3spe1a", "CMP_sfm3spe1", 1, 1, 1, 2, 2 },
    { "ANM_sfm3spe2a", "CMP_sfm3spe2", 1, 1, 1, 2, 2 },
    { "ANM_sfm3spe3a", "CMP_sfm3spe3", 1, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE BaseObjTBL_M[3] = {
    { "ANM_sfm4roc1a", "CMP_sfm4roc1", 2, 1, 1, 2, 2 },
    { "ANM_sfm4roc2a", "CMP_sfm4roc2", 2, 1, 1, 2, 2 },
    { 0, "CMP_sfm4roc3", 2, 1, 1, 2, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_M[3] = {
    { "ANM_sfm4tre1a", "CMP_sfm4tre1", 2, 1, 1, 2, 8 },
    { "ANM_sfm4tre2a", "CMP_sfm4tre2", 2, 1, 1, 2, 8 },
    { "ANM_sfm4tre3a", "CMP_sfm4tre3", 2, 1, 1, 2, 8 },
};
BG_INFO_TABLE BG_TBL_M[8] = {
    { 0, "CMP_sfm7bac1", "CMP_sfm7clo1_1", "CMP_sfm7clo1_2", "CMP_sfm7mou1", "LGT_sfm7lig_1", "ANM_sfm7bac1a", 10.0f, 60.0f, 90.0f, 3300.0f, 8500.0f, 85.0f },
    { 0, "CMP_sfm7bac2", "CMP_sfm7clo2_1", "CMP_sfm7clo2_2", "CMP_sfm7mou2", "LGT_sfm7lig_2", "ANM_sfm7bac2a", 0.0f, 60.0f, 40.0f, 500.0f, 8500.0f, 70.0f },
    { 0, "CMP_sfm7bac3", "CMP_sfm7clo3_1", "CMP_sfm7clo3_2", "CMP_sfm7mou3", "LGT_sfm7lig_3", "ANM_sfm7bac3a", 0.0f, 19.0f, 30.0f, 300.0f, 6500.0f, 80.0f },
    { 0, "CMP_sfm7bac4", "CMP_sfm7clo4_1", "CMP_sfm7clo4_2", "CMP_sfm7mou4", "LGT_sfm7lig_4", "ANM_sfm7bac4a", 22.0f, 44.0f, 62.0f, 800.0f, 7500.0f, 69.0f },
    { 0, "CMP_sfm7bac5", "CMP_sfm7clo5_1", "CMP_sfm7clo5_2", "CMP_sfm7mou5", "LGT_sfm7lig_5", "ANM_sfm7bac5a", 0.0f, 20.0f, 50.0f, 200.0f, 4100.0f, 70.0f },
    { 0, "CMP_sfm7bac6", "CMP_sfm7clo6_1", "CMP_sfm7clo6_2", "CMP_sfm7mou6", "LGT_sfm7lig_6", "ANM_sfm7bac6a", 0.0f, 10.0f, 20.0f, 2000.0f, 7500.0f, 60.0f },
    { 0, "CMP_sfm7bac7", "CMP_sfm7clo7_1", "CMP_sfm7clo7_2", "CMP_sfm7mou7", "LGT_sfm7lig_7", "ANM_sfm7bac7a", 0.0f, 10.0f, 15.0f, 1000.0f, 8000.0f, 90.0f },
    { 0, "CMP_sfm7bac8", "CMP_sfm7clo8_1", "CMP_sfm7clo8_2", "CMP_sfm7mou8", "LGT_sfm7lig_8", "ANM_sfm7bac8a", 0.0f, 13.0f, 18.0f, 1500.0f, 7500.0f, 80.0f },
};
BG_INFO_TABLE BG_TBL_M2[8] = {
    { "CMP_sfm9bac1",
      "CMP_sfm9dat1_1",
      "CMP_sfm9dat1_2",
      "CMP_sfm9dat1_3",
      "CMP_sfm9mou1",
      "LGT_sfm9lig_1",
      "ANM_sfm9bac1a",
      10.0f,
      45.0f,
      70.0f,
      3300.0f,
      8500.0f,
      85.0f },
    { "CMP_sfm9bac2",
      "CMP_sfm9dat2_1",
      "CMP_sfm9dat2_2",
      "CMP_sfm9dat2_3",
      "CMP_sfm9mou2",
      "LGT_sfm9lig_2",
      "ANM_sfm9bac2a",
      10.0f,
      20.0f,
      15.0f,
      500.0f,
      6800.0f,
      80.0f },
    { "CMP_sfm9bac3",
      "CMP_sfm9dat3_1",
      "CMP_sfm9dat3_2",
      "CMP_sfm9dat3_3",
      "CMP_sfm9mou3",
      "LGT_sfm9lig_3",
      "ANM_sfm9bac3a",
      0.0f,
      10.0f,
      20.0f,
      1300.0f,
      6500.0f,
      80.0f },
    { "CMP_sfm9bac4",
      "CMP_sfm9dat4_1",
      "CMP_sfm9dat4_2",
      "CMP_sfm9dat4_3",
      "CMP_sfm9mou4",
      "LGT_sfm9lig_4",
      "ANM_sfm9bac4a",
      0.0f,
      25.0f,
      27.0f,
      700.0f,
      6800.0f,
      81.0f },
    { "CMP_sfm9bac5",
      "CMP_sfm9dat5_1",
      "CMP_sfm9dat5_2",
      "CMP_sfm9dat5_3",
      "CMP_sfm9mou5",
      "LGT_sfm9lig_5",
      "ANM_sfm9bac5a",
      0.0f,
      10.0f,
      23.0f,
      900.0f,
      6000.0f,
      80.0f },
    { "CMP_sfm9bac6",
      "CMP_sfm9dat6_1",
      "CMP_sfm9dat6_2",
      "CMP_sfm9dat6_3",
      "CMP_sfm9mou6",
      "LGT_sfm9lig_6",
      "ANM_sfm9bac6a",
      0.0f,
      10.0f,
      20.0f,
      1000.0f,
      7500.0f,
      80.0f },
    { "CMP_sfm9bac7", "CMP_sfm9dat7_1", "CMP_sfm9dat7_2", "CMP_sfm9dat7_3", "CMP_sfm9mou7", "LGT_sfm9lig_7", "ANM_sfm9bac7a", 1.0f, 1.0f, 4.0f, 1300.0f, 6000.0f, 70.0f },
    { "CMP_sfm9bac8",
      "CMP_sfm9dat8_1",
      "CMP_sfm9dat8_2",
      "CMP_sfm9dat8_3",
      "CMP_sfm9mou8",
      "LGT_sfm9lig_8",
      "ANM_sfm9bac8a",
      0.0f,
      5.0f,
      15.0f,
      1000.0f,
      7500.0f,
      60.0f },
};
BG_INFO_TABLE BG_TBL_M3[8] = {
    { 0, "CMP_sfm7bac1", "CMP_sfm7clo1_1", "CMP_sfm7clo1_2", "CMP_sfm7mou1", "LGT_sfm7lig_1", "ANM_sfm7bac1a", 10.0f, 60.0f, 90.0f, 3300.0f, 8500.0f, 85.0f },
    { 0, "CMP_sfm7bac2", "CMP_sfm7clo2_1", "CMP_sfm7clo2_2", "CMP_sfm7mou2", "LGT_sfm7lig_2", "ANM_sfm7bac2a", 10.0f, 20.0f, 20.0f, 500.0f, 8000.0f, 85.0f },
    { 0, "CMP_sfm7bac3", "CMP_sfm7clo3_1", "CMP_sfm7clo3_2", "CMP_sfm7mou3", "LGT_sfm7lig_3", "ANM_sfm7bac3a", 0.0f, 14.0f, 25.0f, 300.0f, 6500.0f, 80.0f },
    { 0, "CMP_sfm7bac4", "CMP_sfm7clo4_1", "CMP_sfm7clo4_2", "CMP_sfm7mou4", "LGT_sfm7lig_4", "ANM_sfm7bac4a", 12.0f, 34.0f, 42.0f, 800.0f, 5500.0f, 69.0f },
    { 0, "CMP_sfm7bac5", "CMP_sfm7clo5_1", "CMP_sfm7clo5_2", "CMP_sfm7mou5", "LGT_sfm7lig_5", "ANM_sfm7bac5a", 0.0f, 10.0f, 40.0f, 200.0f, 4100.0f, 70.0f },
    { 0, "CMP_sfm7bac6", "CMP_sfm7clo6_1", "CMP_sfm7clo6_2", "CMP_sfm7mou6", "LGT_sfm7lig_6", "ANM_sfm7bac6a", 0.0f, 10.0f, 20.0f, 2000.0f, 7500.0f, 60.0f },
    { 0, "CMP_sfm7bac7", "CMP_sfm7clo7_1", "CMP_sfm7clo7_2", "CMP_sfm7mou7", "LGT_sfm7lig_7", "ANM_sfm7bac7a", 0.0f, 10.0f, 15.0f, 1000.0f, 8000.0f, 90.0f },
    { 0, "CMP_sfm7bac8", "CMP_sfm7clo8_1", "CMP_sfm7clo8_2", "CMP_sfm7mou8", "LGT_sfm7lig_8", "ANM_sfm7bac8a", 0.0f, 13.0f, 18.0f, 1500.0f, 7500.0f, 80.0f },
};
const char* BaseMesh_M[1] = { "MDL_sfm5tur1" };
const char* SmallCoverMesh_M[7] = { "MDL_sfm5tur2", "MDL_sfm5tur3", "MDL_sfm5tur4", "MDL_sfm5tur5", "MDL_sfm5tur6", "MDL_sfm5tur7", "MDL_sfm5tur8" };
char* LargeCoverMesh_M[2];
const char* BgMatName_M[8] = { "MAT_sfm7bac1", "MAT_sfm7bac2", "MAT_sfm7bac3", "MAT_sfm7bac4", "MAT_sfm7bac5", "MAT_sfm7bac6", "MAT_sfm7bac7", "MAT_sfm7bac8" };
const char* BgMatName_M2[8] = {
    "MAT_sfm9dat1_3", "MAT_sfm9dat2_3", "MAT_sfm9dat3_3", "MAT_sfm9dat4_3", "MAT_sfm9dat5_3", "MAT_sfm9dat6_3", "MAT_sfm9dat7_3", "MAT_sfm9dat8_3",
};
FOBJECT_INFO_TABLE EnterObjTBL_P[1] = { { 0, "CMP_sfp1ste1", 3, 3, 2, 2, 2 } };
FOBJECT_INFO_TABLE KeyObjTBL_P[2] = { { "ANM_sfp2win1a", "CMP_sfp2win1", 0, 3, 2, 1, 8 }, { "ANM_sfp2win2a", "CMP_sfp2win2", 0, 3, 2, 1, 8 } };
FOBJECT_INFO_TABLE SubObjTBL_P[7] = {
    { 0, "CMP_sfp3tom1", 1, 1, 1, 0, 2 },
    { 0, "CMP_sfp3tom2", 1, 1, 1, 0, 2 },
    { 0, "CMP_sfp3tom3", 1, 1, 1, 0, 2 },
    { 0, "CMP_sfp3cal1", 1, 2, 2, 0, 8 },
    { 0, "CMP_sfp3cal2", 1, 2, 2, 0, 8 },
    { "ANM_sfp3win1a", "CMP_sfp3win1", 1, 1, 1, 1, 8 },
    { "ANM_sfp3win2a", "CMP_sfp3win2", 1, 1, 1, 1, 8 },
};
FOBJECT_INFO_TABLE LakeObjTBL_P[1] = { { 0, "CMP_sfp4lak1", 1, 1, 1, 0, 4 } };
FOBJECT_INFO_TABLE BaseObjTBL_P[3] = {
    { "ANM_sfp4roc1a", "CMP_sfp4roc1", 2, 1, 1, 0, 2 },
    { "ANM_sfp4roc2a", "CMP_sfp4roc2", 2, 1, 1, 0, 2 },
    { 0, "CMP_sfp4roc3", 2, 1, 1, 0, 2 },
};
FOBJECT_INFO_TABLE TreeObjTBL_P[3] = {
    { "ANM_sfp4tre1a", "CMP_sfp4tre1", 2, 1, 1, 0, 8 },
    { "ANM_sfp4tre2a", "CMP_sfp4tre2", 2, 1, 1, 0, 8 },
    { "ANM_sfp4tre3a", "CMP_sfp4tre3", 2, 1, 1, 0, 8 },
};
const char* BaseMesh_P[1] = { "MDL_sfp5tur1" };
const char* SmallCoverMesh_P[7] = { "MDL_sfp5tur2", "MDL_sfp5tur3", "MDL_sfp5tur4", "MDL_sfp5tur5", "MDL_sfp5tur6", "MDL_sfp5tur7", "MDL_sfp5tur8" };
char* LargeCoverMesh_P[2];
const char* BgMatName_P[8] = { "MAT_sfp7bac1", "MAT_sfp7bac2", "MAT_sfp7bac3", "MAT_sfp7bac4", "MAT_sfp7bac5", "MAT_sfp7bac6", "MAT_sfp7bac7", "MAT_sfp7bac8" };
const char* BgMatName_P2[8] = {
    "MAT_sfp9dat1_3", "MAT_sfp9dat2_3", "MAT_sfp9dat3_3", "MAT_sfp9dat4_3", "MAT_sfp9dat5_3", "MAT_sfp9dat6_3", "MAT_sfp9dat7_3", "MAT_sfp9dat8_3",
};
BG_INFO_TABLE BG_TBL_P[8] = {
    { 0, "CMP_sfp7bac1", "CMP_sfp7clo1_1", "CMP_sfp7clo1_2", "CMP_sfp7mou1", "LGT_sfp7lig_1", "ANM_sfp7bac1a", 126.0f, 125.0f, 110.0f, 1000.0f, 8800.0f, 90.0f },
    { 0, "CMP_sfp7bac2", "CMP_sfp7clo2_1", "CMP_sfp7clo2_2", "CMP_sfp7mou2", "LGT_sfp7lig_2", "ANM_sfp7bac2a", 54.0f, 62.0f, 37.0f, 250.0f, 7800.0f, 85.0f },
    { 0, "CMP_sfp7bac3", "CMP_sfp7clo3_1", "CMP_sfp7clo3_2", "CMP_sfp7mou3", "LGT_sfp7lig_3", "ANM_sfp7bac3a", 19.0f, 32.0f, 40.0f, 150.0f, 6800.0f, 90.0f },
    { 0, "CMP_sfp7bac4", "CMP_sfp7clo4_1", "CMP_sfp7clo4_2", "CMP_sfp7mou4", "LGT_sfp7lig_4", "ANM_sfp7bac4a", 66.0f, 89.0f, 68.0f, 200.0f, 7700.0f, 84.0f },
    { 0, "CMP_sfp7bac5", "CMP_sfp7clo5_1", "CMP_sfp7clo5_2", "CMP_sfp7mou5", "LGT_sfp7lig_5", "ANM_sfp7bac5a", 25.0f, 33.0f, 34.0f, 200.0f, 8000.0f, 95.0f },
    { 0, "CMP_sfp7bac6", "CMP_sfp7clo6_1", "CMP_sfp7clo6_2", "CMP_sfp7mou6", "LGT_sfp7lig_6", "ANM_sfp7bac6a", 29.0f, 44.0f, 42.0f, 100.0f, 8800.0f, 95.0f },
    { 0, "CMP_sfp7bac7", "CMP_sfp7clo7_1", "CMP_sfp7clo7_2", "CMP_sfp7mou7", "LGT_sfp7lig_7", "ANM_sfp7bac7a", 20.0f, 30.0f, 28.0f, 250.0f, 7800.0f, 100.0f },
    { 0, "CMP_sfp7bac8", "CMP_sfp7clo8_1", "CMP_sfp7clo8_2", "CMP_sfp7mou8", "LGT_sfp7lig_8", "ANM_sfp7bac8a", 19.0f, 26.0f, 6.0f, 100.0f, 7800.0f, 100.0f },
};
BG_INFO_TABLE BG_TBL_P2[8] = {
    { "CMP_sfp9bac1",
      "CMP_sfp9dat1_1",
      "CMP_sfp9dat1_2",
      "CMP_sfp9dat1_3",
      "CMP_sfp9mou1",
      "LGT_sfp9lig_1",
      "ANM_sfp9bac1a",
      116.0f,
      115.0f,
      90.0f,
      1000.0f,
      7000.0f,
      92.0f },
    { "CMP_sfp9bac2",
      "CMP_sfp9dat2_1",
      "CMP_sfp9dat2_2",
      "CMP_sfp9dat2_3",
      "CMP_sfp9mou2",
      "LGT_sfp9lig_2",
      "ANM_sfp9bac2a",
      54.0f,
      62.0f,
      37.0f,
      250.0f,
      7800.0f,
      85.0f },
    { "CMP_sfp9bac3",
      "CMP_sfp9dat3_1",
      "CMP_sfp9dat3_2",
      "CMP_sfp9dat3_3",
      "CMP_sfp9mou3",
      "LGT_sfp9lig_3",
      "ANM_sfp9bac3a",
      15.0f,
      28.0f,
      36.0f,
      150.0f,
      6800.0f,
      90.0f },
    { "CMP_sfp9bac4",
      "CMP_sfp9dat4_1",
      "CMP_sfp9dat4_2",
      "CMP_sfp9dat4_3",
      "CMP_sfp9mou4",
      "LGT_sfp9lig_4",
      "ANM_sfp9bac4a",
      66.0f,
      89.0f,
      68.0f,
      200.0f,
      7700.0f,
      84.0f },
    { "CMP_sfp9bac5",
      "CMP_sfp9dat5_1",
      "CMP_sfp9dat5_2",
      "CMP_sfp9dat5_3",
      "CMP_sfp9mou5",
      "LGT_sfp9lig_5",
      "ANM_sfp9bac5a",
      25.0f,
      33.0f,
      34.0f,
      200.0f,
      8000.0f,
      95.0f },
    { "CMP_sfp9bac6",
      "CMP_sfp9dat6_1",
      "CMP_sfp9dat6_2",
      "CMP_sfp9dat6_3",
      "CMP_sfp9mou6",
      "LGT_sfp9lig_6",
      "ANM_sfp9bac6a",
      29.0f,
      44.0f,
      42.0f,
      100.0f,
      8800.0f,
      95.0f },
    { "CMP_sfp9bac7",
      "CMP_sfp9dat7_1",
      "CMP_sfp9dat7_2",
      "CMP_sfp9dat7_3",
      "CMP_sfp9mou7",
      "LGT_sfp9lig_7",
      "ANM_sfp9bac7a",
      20.0f,
      30.0f,
      28.0f,
      250.0f,
      7800.0f,
      100.0f },
    { "CMP_sfp9bac8",
      "CMP_sfp9dat8_1",
      "CMP_sfp9dat8_2",
      "CMP_sfp9dat8_3",
      "CMP_sfp9mou8",
      "LGT_sfp9lig_8",
      "ANM_sfp9bac8a",
      19.0f,
      26.0f,
      6.0f,
      100.0f,
      7800.0f,
      100.0f },
};
BG_INFO_TABLE BG_TBL_P3[8] = {
    { 0, "CMP_sfp7bac1", "CMP_sfp7clo1_1", "CMP_sfp7clo1_2", "CMP_sfp7mou1", "LGT_sfp7lig_1", "ANM_sfp7bac1a", 126.0f, 125.0f, 110.0f, 1000.0f, 8800.0f, 90.0f },
    { 0, "CMP_sfp7bac2", "CMP_sfp7clo2_1", "CMP_sfp7clo2_2", "CMP_sfp7mou2", "LGT_sfp7lig_2", "ANM_sfp7bac2a", 54.0f, 62.0f, 37.0f, 250.0f, 7800.0f, 85.0f },
    { 0, "CMP_sfp7bac3", "CMP_sfp7clo3_1", "CMP_sfp7clo3_2", "CMP_sfp7mou3", "LGT_sfp7lig_3", "ANM_sfp7bac3a", 19.0f, 32.0f, 40.0f, 150.0f, 6800.0f, 90.0f },
    { 0, "CMP_sfp7bac4", "CMP_sfp7clo4_1", "CMP_sfp7clo4_2", "CMP_sfp7mou4", "LGT_sfp7lig_4", "ANM_sfp7bac4a", 66.0f, 89.0f, 68.0f, 200.0f, 7700.0f, 84.0f },
    { 0, "CMP_sfp7bac5", "CMP_sfp7clo5_1", "CMP_sfp7clo5_2", "CMP_sfp7mou5", "LGT_sfp7lig_5", "ANM_sfp7bac5a", 25.0f, 33.0f, 34.0f, 200.0f, 8000.0f, 95.0f },
    { 0, "CMP_sfp7bac6", "CMP_sfp7clo6_1", "CMP_sfp7clo6_2", "CMP_sfp7mou6", "LGT_sfp7lig_6", "ANM_sfp7bac6a", 29.0f, 44.0f, 42.0f, 100.0f, 8800.0f, 95.0f },
    { 0, "CMP_sfp7bac7", "CMP_sfp7clo7_1", "CMP_sfp7clo7_2", "CMP_sfp7mou7", "LGT_sfp7lig_7", "ANM_sfp7bac7a", 20.0f, 30.0f, 28.0f, 250.0f, 7800.0f, 100.0f },
    { 0, "CMP_sfp7bac8", "CMP_sfp7clo8_1", "CMP_sfp7clo8_2", "CMP_sfp7mou8", "LGT_sfp7lig_8", "ANM_sfp7bac8a", 19.0f, 26.0f, 6.0f, 100.0f, 7800.0f, 100.0f },
};
static const char* mapmsg[2] = { "Overall Map", "Default Map" };
// Field-type tables are indexed by WORLD::fieldType.
constexpr int kFieldTypeCount = 11;

const char* fieldccs[] = {
    "field_a", "field_b", "field_c", "field_d", 0, "field_g", "field_h", "field_i", "field_k", "field_m", "field_p",
};
static_assert(std::size(fieldccs) == kFieldTypeCount);
const char* fieldccs2[] = {
    "field_a1", "field_b1", "field_c1", "field_d1", 0, "field_g1", "field_h1", "field_i1", "field_k1", "field_m1", "field_p1",
};
static_assert(std::size(fieldccs2) == kFieldTypeCount);
const char* backccs[] = {
    "bg_a?", "bg_b?", "bg_c?", "bg_d?", "bg_p?", "bg_g?", "bg_h?", "bg_i?", "bg_k?", "bg_m?", "bg_p?",
};
static_assert(std::size(backccs) == kFieldTypeCount);
const char* backccs2[] = {
    "bg_a1_?", "bg_b1_?", "bg_c1_?", "bg_d1_?", 0, "bg_g1_?", "bg_h1_?", "bg_i1_?", "bg_k1_?", "bg_m1_?", "bg_p1_?",
};
static_assert(std::size(backccs2) == kFieldTypeCount);
const char* fieldminimap[] = {
    "TEX_sfamap", "TEX_sfbmap", "TEX_sfcmap", "TEX_sfdmap", "TEX_sfpmap", "TEX_sfgmap", "TEX_sfhmap", "TEX_sfimap", "TEX_sfkmap", "TEX_sfmmap", "TEX_sfpmap",
};
static_assert(std::size(fieldminimap) == kFieldTypeCount);
NAME_TABLE BaseMeshName[] = {
    { BaseMesh_A, 1 }, { BaseMesh_B, 1 }, { BaseMesh_C, 1 }, { BaseMesh_D, 1 }, { BaseMesh_P, 1 }, { BaseMesh_G, 1 },
    { BaseMesh_H, 1 }, { BaseMesh_I, 1 }, { BaseMesh_K, 1 }, { BaseMesh_M, 1 }, { BaseMesh_P, 1 },
};
static_assert(std::size(BaseMeshName) == kFieldTypeCount);
NAME_TABLE SmallMeshName[] = {
    { SmallCoverMesh_A, 7 }, { SmallCoverMesh_B, 7 }, { SmallCoverMesh_C, 7 }, { SmallCoverMesh_D, 7 }, { SmallCoverMesh_P, 7 }, { SmallCoverMesh_G, 7 },
    { SmallCoverMesh_H, 7 }, { SmallCoverMesh_I, 7 }, { SmallCoverMesh_K, 7 }, { SmallCoverMesh_M, 7 }, { SmallCoverMesh_P, 7 },
};
static_assert(std::size(SmallMeshName) == kFieldTypeCount);
NAME_TABLE BgMatName[] = {
    { BgMatName_A, 4 }, { BgMatName_B, 4 }, { BgMatName_C, 4 }, { BgMatName_D, 4 }, { BgMatName_P, 8 }, { BgMatName_G, 8 },
    { BgMatName_H, 6 }, { BgMatName_I, 8 }, { BgMatName_K, 8 }, { BgMatName_M, 8 }, { BgMatName_P, 8 },
};
static_assert(std::size(BgMatName) == kFieldTypeCount);
NAME_TABLE BgMatName2[] = {
    { BgMatName_A2, 4 }, { BgMatName_B2, 4 }, { BgMatName_C2, 4 }, { BgMatName_D2, 4 }, { BgMatName_P2, 8 }, { BgMatName_G2, 8 },
    { BgMatName_H2, 6 }, { BgMatName_I2, 8 }, { BgMatName_K2, 8 }, { BgMatName_M2, 8 }, { BgMatName_P2, 8 },
};
static_assert(std::size(BgMatName2) == kFieldTypeCount);
BG_TABLE BGTBL[] = {
    { BG_TBL_A, 4 }, { BG_TBL_B, 8 }, { BG_TBL_C, 4 }, { BG_TBL_D, 4 }, { BG_TBL_P, 8 }, { BG_TBL_G, 6 },
    { BG_TBL_H, 6 }, { BG_TBL_I, 8 }, { BG_TBL_K, 8 }, { BG_TBL_M, 8 }, { BG_TBL_P, 8 },
};
static_assert(std::size(BGTBL) == kFieldTypeCount);
BG_TABLE BGTBL2[] = {
    { BG_TBL_A2, 4 }, { BG_TBL_B2, 4 }, { BG_TBL_C2, 4 }, { BG_TBL_D2, 4 }, { 0, 0 },         { BG_TBL_G2, 6 },
    { BG_TBL_H2, 6 }, { BG_TBL_I2, 8 }, { BG_TBL_K2, 8 }, { BG_TBL_M2, 8 }, { BG_TBL_P2, 8 },
};
static_assert(std::size(BGTBL2) == kFieldTypeCount);
// Fog color and range of the normal backgrounds during the crisis
BG_TABLE BGTBL3[] = {
    { BG_TBL_A3, 4 }, { BG_TBL_B3, 4 }, { BG_TBL_C3, 4 }, { BG_TBL_D3, 4 }, { 0, 0 },         { BG_TBL_G3, 6 },
    { BG_TBL_H3, 6 }, { BG_TBL_I3, 8 }, { BG_TBL_K3, 8 }, { BG_TBL_M3, 8 }, { BG_TBL_P3, 8 },
};
static_assert(std::size(BGTBL3) == kFieldTypeCount);
FOBJECT_TABLE EnterObjTABLE[] = {
    { EnterObjTBL_A, 1 }, { EnterObjTBL_B, 1 }, { EnterObjTBL_C, 1 }, { EnterObjTBL_D, 1 }, { EnterObjTBL_P, 1 }, { EnterObjTBL_G, 1 },
    { EnterObjTBL_H, 1 }, { EnterObjTBL_I, 1 }, { EnterObjTBL_K, 1 }, { EnterObjTBL_M, 1 }, { EnterObjTBL_P, 1 },
};
static_assert(std::size(EnterObjTABLE) == kFieldTypeCount);
FOBJECT_TABLE KeyObjTABLE[] = {
    { KeyObjTBL_A, 2 }, { KeyObjTBL_B, 2 }, { KeyObjTBL_C, 2 }, { KeyObjTBL_D, 2 }, { KeyObjTBL_P, 2 }, { KeyObjTBL_G, 2 },
    { KeyObjTBL_H, 2 }, { KeyObjTBL_I, 2 }, { KeyObjTBL_K, 2 }, { KeyObjTBL_M, 2 }, { KeyObjTBL_P, 2 },
};
static_assert(std::size(KeyObjTABLE) == kFieldTypeCount);
FOBJECT_TABLE LakeObjTABLE[] = {
    { KeyObjTBL_A, 2 },
    { KeyObjTBL_B, 2 },
    { (FOBJECT_INFO_TABLE*)LakeObjTBL_C, 1 },
    { (FOBJECT_INFO_TABLE*)LakeObjTBL_D, 1 },
    { KeyObjTBL_P, 2 },
    { KeyObjTBL_G, 2 },
    { KeyObjTBL_H, 2 },
    { KeyObjTBL_I, 2 },
    { (FOBJECT_INFO_TABLE*)LakeObjTBL_K, 1 },
    { (FOBJECT_INFO_TABLE*)LakeObjTBL_M, 1 },
    { (FOBJECT_INFO_TABLE*)LakeObjTBL_P, 1 },
};
static_assert(std::size(LakeObjTABLE) == kFieldTypeCount);
FOBJECT_TABLE SubObjTABLE[] = {
    { SubObjTBL_A, 7 }, { SubObjTBL_B, 7 }, { SubObjTBL_C, 7 }, { SubObjTBL_D, 7 }, { SubObjTBL_P, 7 }, { SubObjTBL_G, 7 },
    { SubObjTBL_H, 7 }, { SubObjTBL_I, 4 }, { SubObjTBL_K, 9 }, { SubObjTBL_M, 7 }, { SubObjTBL_P, 7 },
};
static_assert(std::size(SubObjTABLE) == kFieldTypeCount);
FOBJECT_TABLE BaseObjTABLE[] = {
    { BaseObjTBL_A, 3 }, { BaseObjTBL_B, 3 }, { BaseObjTBL_C, 3 }, { BaseObjTBL_D, 3 }, { BaseObjTBL_P, 3 }, { BaseObjTBL_G, 3 },
    { BaseObjTBL_H, 3 }, { BaseObjTBL_I, 6 }, { BaseObjTBL_K, 3 }, { BaseObjTBL_M, 3 }, { BaseObjTBL_P, 3 },
};
static_assert(std::size(BaseObjTABLE) == kFieldTypeCount);
FOBJECT_TABLE TreeObjTABLE[] = {
    { TreeObjTBL_A, 3 }, { TreeObjTBL_B, 5 }, { TreeObjTBL_C, 3 }, { TreeObjTBL_D, 3 }, { TreeObjTBL_P, 3 }, { TreeObjTBL_G, 3 },
    { TreeObjTBL_H, 3 }, { TreeObjTBL_I, 3 }, { TreeObjTBL_K, 2 }, { TreeObjTBL_M, 3 }, { TreeObjTBL_P, 3 },
};
static_assert(std::size(TreeObjTABLE) == kFieldTypeCount);
const char* tobjCCS[5] = {
    "t1", "t2", "se3_5wh1", "t4", "t5",
};
const char* tobjAnm[5] = {
    "ANM_sft1s1a", "ANM_sft2bas1a", "ANM_se3_5wh1a", "ANM_sft4s1a", "ANM_sft5sle0",
};
// Minimap icon rects and anchors per field type (L, DUNGEON unlinked)
FIELDMAPICON FA_DUNGEON;
FIELDMAPICON FA_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FA_SUBOBJECT[7] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 },  { 144, 0, 18, 18, 9, 9 },
    { 132, 0, 18, 18, 9, 9 }, { 156, 0, 12, 12, 6, 6 }, { 150, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FA_BASEOBJECT[3] = {
    { 168, 0, 12, 12, 6, 6 },
    { 180, 0, 12, 12, 6, 6 },
    { 168, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FA_TREEOBJECT[3] = {
    { 192, 0, 12, 12, 6, 6 },
    { 216, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FB_DUNGEON;
FIELDMAPICON FB_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FB_SUBOBJECT[7] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
    { 120, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FB_BASEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FB_TREEOBJECT[5] = {
    { 240, 0, 12, 12, 6, 6 }, { 228, 12, 12, 12, 6, 6 }, { 216, 0, 12, 12, 6, 6 }, { 228, 0, 12, 12, 6, 6 }, { 240, 12, 12, 12, 6, 6 },
};
FIELDMAPICON FC_DUNGEON;
FIELDMAPICON FC_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FC_SUBOBJECT[7] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 },
    { 144, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FC_BASEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FC_TREEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FD_DUNGEON;
FIELDMAPICON FD_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FD_SUBOBJECT[7] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 },
    { 144, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FD_BASEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FD_TREEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FG_DUNGEON;
FIELDMAPICON FG_KEYOBJECT[2] = {
    { 132, 12, 18, 18, 9, 9 },
    { 114, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FG_SUBOBJECT[7] = {
    { 132, 0, 12, 12, 6, 6 },  { 156, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 }, { 150, 12, 18, 18, 9, 9 },
    { 168, 12, 18, 18, 9, 9 }, { 204, 0, 12, 12, 6, 6 }, { 216, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FG_BASEOBJECT[3] = {
    { 96, 0, 12, 12, 6, 6 },
    { 108, 0, 12, 12, 6, 6 },
    { 120, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FG_TREEOBJECT[3] = {
    { 168, 0, 12, 12, 6, 6 },
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FH_DUNGEON;
FIELDMAPICON FH_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FH_SUBOBJECT[7] = {
    { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 },
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FH_BASEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FH_TREEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FI_DUNGEON;
FIELDMAPICON FI_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FI_SUBOBJECT[4] = {
    { 96, 0, 12, 12, 6, 6 },
    { 108, 0, 12, 12, 6, 6 },
    { 120, 0, 12, 12, 6, 6 },
    { 132, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FI_BASEOBJECT[6] = {
    { 180, 0, 12, 12, 6, 6 }, { 192, 0, 12, 12, 6, 6 }, { 204, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FI_TREEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FK_DUNGEON;
FIELDMAPICON FK_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FK_SUBOBJECT[9] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 },
    { 132, 0, 12, 12, 6, 6 }, { 144, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FK_BASEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FK_TREEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FL_DUNGEON;
FIELDMAPICON FL_KEYOBJECT[2];
FIELDMAPICON FL_SUBOBJECT[7];
FIELDMAPICON FL_BASEOBJECT[3];
FIELDMAPICON FL_TREEOBJECT[3];
FIELDMAPICON FM_DUNGEON;
FIELDMAPICON FM_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FM_SUBOBJECT[7] = {
    { 96, 0, 12, 12, 6, 6 },  { 108, 0, 12, 12, 6, 6 }, { 120, 0, 12, 12, 6, 6 }, { 132, 0, 12, 12, 6, 6 },
    { 144, 0, 12, 12, 6, 6 }, { 156, 0, 12, 12, 6, 6 }, { 168, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FM_BASEOBJECT[3] = {
    { 180, 0, 12, 12, 6, 6 },
    { 192, 0, 12, 12, 6, 6 },
    { 204, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FM_TREEOBJECT[3] = {
    { 216, 0, 12, 12, 6, 6 },
    { 228, 0, 12, 12, 6, 6 },
    { 240, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FP_DUNGEON = { 96, 12, 18, 18, 9, 9 };
FIELDMAPICON FP_KEYOBJECT[2] = {
    { 114, 12, 18, 18, 9, 9 },
    { 132, 12, 18, 18, 9, 9 },
};
FIELDMAPICON FP_SUBOBJECT[9] = {
    { 168, 0, 12, 12, 6, 6 }, { 180, 0, 12, 12, 6, 6 }, { 192, 0, 12, 12, 6, 6 }, { 150, 12, 18, 18, 9, 9 }, { 168, 12, 18, 18, 9, 9 },
    { 204, 0, 12, 12, 6, 6 }, { 216, 0, 12, 12, 6, 6 }, { 216, 0, 12, 12, 6, 6 }, { 216, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FP_BASEOBJECT[3] = {
    { 132, 0, 12, 12, 6, 6 },
    { 144, 0, 12, 12, 6, 6 },
    { 156, 0, 12, 12, 6, 6 },
};
FIELDMAPICON FP_TREEOBJECT[3] = {
    { 96, 0, 12, 12, 6, 6 },
    { 108, 0, 12, 12, 6, 6 },
    { 120, 0, 12, 12, 6, 6 },
};
FIELDMAPICON* KeyIconTBL[] = { FA_KEYOBJECT, FB_KEYOBJECT, FC_KEYOBJECT, FD_KEYOBJECT, 0,           FG_KEYOBJECT,
                               FH_KEYOBJECT, FI_KEYOBJECT, FK_KEYOBJECT, FM_KEYOBJECT, FP_KEYOBJECT };
static_assert(std::size(KeyIconTBL) == kFieldTypeCount);
FIELDMAPICON* SubIconTBL[] = { FA_SUBOBJECT, FB_SUBOBJECT, FC_SUBOBJECT, FD_SUBOBJECT, 0,           FG_SUBOBJECT,
                               FH_SUBOBJECT, FI_SUBOBJECT, FK_SUBOBJECT, FM_SUBOBJECT, FP_SUBOBJECT };
static_assert(std::size(SubIconTBL) == kFieldTypeCount);
FIELDMAPICON* BaseIconTBL[] = { FA_BASEOBJECT, FB_BASEOBJECT, FC_BASEOBJECT, FD_BASEOBJECT, 0, FG_BASEOBJECT, FH_BASEOBJECT,
                                FI_BASEOBJECT, FK_BASEOBJECT, FM_BASEOBJECT, FP_BASEOBJECT };
static_assert(std::size(BaseIconTBL) == kFieldTypeCount);
FIELDMAPICON* TreeIconTBL[] = { FA_TREEOBJECT, FB_TREEOBJECT, FC_TREEOBJECT, FD_TREEOBJECT, 0, FG_TREEOBJECT, FH_TREEOBJECT,
                                FI_TREEOBJECT, FK_TREEOBJECT, FM_TREEOBJECT, FP_TREEOBJECT };
static_assert(std::size(TreeIconTBL) == kFieldTypeCount);
const char* field_i_etcObj[3] = {
    "CMP_sfi1tow1_a00",
    "CMP_sfi2tow1_a00",
    "CMP_sfi2tow2_a00",
};
const char* field_c_etcObj[3] = {
    "CMP_sfc4roc1_00",
    "CMP_sfc4roc2_a00",
    "CMP_sfc4roc3_00",
};

// The field minimap texture holds an 80x80 height image next to its icons, so fields of any size
// are scaled into it: positions below are in minimap quads (80 across) or half quads (160 across).
constexpr int kMiniMapQuads = 80;

// Field quad coordinate to minimap quad
static inline int MiniMapQuad(const FIELD* field, int q)
{
    return q * kMiniMapQuads / field->quads;
}

// World units to minimap half quads (300 units each at the retail field size)
static inline float MiniMapUnits(const FIELD* field, float w)
{
    return w * (2 * kMiniMapQuads) / field->maxx;
}

// Minimap quad to minimap pixel, across both map halves
static inline int MiniMapPos(int m, int* pos)
{
    if (m >= 40) {
        return pos[1] + (m - 40) * 4;
    }

    return pos[0] + m * 4;
}
#ifdef PC_PORT
void PC_UiMapBegin(int kind); // port/game/ui_map.cpp: UI mods' game.map
void PC_UiMapKite(float x, float y, float sx, float sy);
void PC_UiMapIcon(int kind, float x, float y, int index, const char* name, const float* pos, int faded);
#endif

void WORLD::DrawKeyObjectOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate)
{
    int i;
    int circleX;
    int circleY;

    for (i = 0; i < KeyObjNum; i++) {
        if (fobj2[i]->type == 1) {
            minimap->SetTexPos(KeyIconTBL[fieldType][fobj2[i]->idx].x, KeyIconTBL[fieldType][fobj2[i]->idx].y, 1);
            minimap->SetSize(KeyIconTBL[fieldType][fobj2[i]->idx].w, KeyIconTBL[fieldType][fobj2[i]->idx].h);
            minimap->SetAlpha(64.0f * rate);

            circleX = MiniMapPos(kMiniMapQuads - 1 - MiniMapQuad(field, fobj2[i]->mx), xpos);
            circleY = MiniMapPos(MiniMapQuad(field, fobj2[i]->my), ypos);

            minimap->SetDrawPos(circleX - subx - KeyIconTBL[fieldType][fobj2[i]->idx].ofsx, circleY - suby - KeyIconTBL[fieldType][fobj2[i]->idx].ofsy);
            minimap->SetCenter(0.0f, 0.0f);
            minimap->MakePacket(0, 1);
        }
        else if (fobj2[i]->type == 2) {
            minimap->SetTexPos(SubIconTBL[fieldType][fobj2[i]->idx].x, SubIconTBL[fieldType][fobj2[i]->idx].y, 1);
            minimap->SetSize(SubIconTBL[fieldType][fobj2[i]->idx].w, SubIconTBL[fieldType][fobj2[i]->idx].h);
            minimap->SetAlpha(64.0f * rate);

            circleX = MiniMapPos(kMiniMapQuads - 1 - MiniMapQuad(field, fobj2[i]->mx), xpos);
            circleY = MiniMapPos(MiniMapQuad(field, fobj2[i]->my), ypos);

            minimap->SetDrawPos(circleX - subx - SubIconTBL[fieldType][fobj2[i]->idx].ofsx, circleY - suby - SubIconTBL[fieldType][fobj2[i]->idx].ofsy);
            minimap->SetCenter(0.0f, 0.0f);
            minimap->MakePacket(0, 1);
        }
    }
}

void WORLD::DrawSubObjectOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate)
{
    int i;
    int j;
    int circleX;
    int circleY;

    for (i = 0; i < fobj.Width(); i++) {
        for (j = 0; j < fobj.Height(); j++) {
            if (fobj[i][j]) {
                if (fobj[i][j]->type == 3) {
                    minimap->SetTexPos(BaseIconTBL[fieldType][fobj[i][j]->idx].x, BaseIconTBL[fieldType][fobj[i][j]->idx].y, 1);
                    minimap->SetSize(BaseIconTBL[fieldType][fobj[i][j]->idx].w, BaseIconTBL[fieldType][fobj[i][j]->idx].h);
                    minimap->SetAlpha(64.0f * rate);

                    circleX = MiniMapPos(kMiniMapQuads - 1 - MiniMapQuad(field, fobj[i][j]->mx), xpos);
                    circleY = MiniMapPos(MiniMapQuad(field, fobj[i][j]->my), ypos);

                    minimap->SetDrawPos(circleX - subx - BaseIconTBL[fieldType][fobj[i][j]->idx].ofsx, circleY - suby - BaseIconTBL[fieldType][fobj[i][j]->idx].ofsy);
                    minimap->SetCenter(0.0f, 0.0f);
                    minimap->MakePacket(0, 1);
                }
                else if (fobj[i][j]->type == 4) {
                    minimap->SetTexPos(TreeIconTBL[fieldType][fobj[i][j]->idx].x, TreeIconTBL[fieldType][fobj[i][j]->idx].y, 1);
                    minimap->SetSize(TreeIconTBL[fieldType][fobj[i][j]->idx].w, TreeIconTBL[fieldType][fobj[i][j]->idx].h);
                    minimap->SetCenter(TreeIconTBL[fieldType][fobj[i][j]->idx].ofsx, TreeIconTBL[fieldType][fobj[i][j]->idx].ofsy);
                    minimap->SetAlpha(64.0f * rate);

                    circleX = MiniMapPos(kMiniMapQuads - 1 - MiniMapQuad(field, fobj[i][j]->mx), xpos);
                    circleY = MiniMapPos(MiniMapQuad(field, fobj[i][j]->my), ypos);

                    minimap->SetDrawPos(circleX - subx - TreeIconTBL[fieldType][fobj[i][j]->idx].ofsx, circleY - suby - TreeIconTBL[fieldType][fobj[i][j]->idx].ofsy);
                    minimap->SetCenter(0.0f, 0.0f);
                    minimap->MakePacket(0, 1);
                }
            }
        }
    }
}

void WORLD::DrawLakeOnMiniMap(int subx, int suby, int* xpos, int* ypos)
{
    sceVu0FVECTOR pos;
    int x;
    int y;
    int i;
    int circleX;
    int circleY;
    int posofs[18] = { 0, 0, -160, 0, 160, 0, 0, -160, 0, 160, -160, -160, 160, -160, -160, 160, 160, 160 };

    minimap->SetTexPos(185, 13, 1);
    minimap->SetSize(18, 18);
    minimap->SetAlpha(128);

    if (worldman->fieldMapMode == 1) {
        sceVu0CopyVector(pos, plw.pw->pos);
        x = MiniMapUnits(field, pos[0]);
        y = MiniMapUnits(field, pos[1]);
        subx = x;

        suby = 80 - y;

        x = MiniMapUnits(field, fobj2[water]->wp[0]);
        x = 160 - x;
        y = MiniMapUnits(field, fobj2[water]->wp[1]);

        for (i = 0; i < 9; i++) {
            minimap->SetDrawPos(x + (int)(subx - 80) - 9 + posofs[i * 2], y + suby - 9 + posofs[i * 2 + 1]);
            minimap->SetCenter(0.0f, 0.0f);
            minimap->MakePacket(0, 1);
        }
    }
    else {
        circleX = MiniMapPos(kMiniMapQuads - 1 - MiniMapQuad(field, fobj2[water]->mx), xpos);
        circleY = MiniMapPos(MiniMapQuad(field, fobj2[water]->my), ypos);

        minimap->SetDrawPos(circleX - subx - 9, circleY - suby - 9);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->MakePacket(0, 1);
    }
}

void WORLD::DrawCircleOnMiniMap(int subx, int suby, int* xpos, int* ypos)
{
    int i;
    int x;
    int y;
    int circleX;
    int circleY;
    int posofs[18] = { 0, 0, -160, 0, 160, 0, 0, -160, 0, 160, -160, -160, 160, -160, -160, 160, 160, 160 };
    sceVu0FVECTOR pos;
    ccEntryObj* temp;

    minimap->SetTexPos(80, 0, 1);
    minimap->SetSize(16, 16);
    if (worldman->fieldMapMode == 1) {
        sceVu0CopyVector(pos, plw.pw->pos);
        x = MiniMapUnits(field, pos[0]);
        y = MiniMapUnits(field, pos[1]);
        subx = x - 80;
        suby = 80 - y;
        minimap->SetTexPos(88, 8, 1);
        minimap->SetSize(4, 4);
    }

    for (temp = g_entCtrl->mcHead; temp; temp = temp->next) {
        if (worldman->fieldMapMode == 1) {
            x = MiniMapQuad(field, temp->entParam.x) * 2;
            x = 160 - x;
            y = MiniMapQuad(field, temp->entParam.y) * 2;
            for (i = 0; i < 9; i++) {
                minimap->SetDrawPos(x + subx - 1 + posofs[i * 2], y + suby - 1 + posofs[i * 2 + 1]);
                minimap->SetCenter(0.0f, 0.0f);
                if (temp->destFlag) {
                    if (PC_IsFixedTick() && temp->alpha) {
                        temp->alpha--;
                    }

                    minimap->SetAlpha(temp->alpha);
                }
                else {
                    temp->alpha = 128;
                    minimap->SetAlpha(128);
                }

                minimap->MakePacket(0, 1);
            }
        }
        else {
            circleX = kMiniMapQuads - 1 - MiniMapQuad(field, temp->entParam.x);
            circleY = MiniMapQuad(field, temp->entParam.y);
            circleX = MiniMapPos(circleX, xpos);
            circleY = MiniMapPos(circleY, ypos);
#ifdef PC_PORT
            PC_UiMapIcon(1, circleX - subx, circleY - suby, 0, 0, temp->entParam.pos, temp->destFlag); // (a portal; faded: opened)
#endif
            minimap->SetDrawPos(circleX - subx - 8, circleY - suby - 8);
            minimap->SetCenter(0.0f, 0.0f);
            if (temp->destFlag) {
                if (PC_IsFixedTick() && temp->alpha) {
                    temp->alpha--;
                }

                minimap->SetAlpha(temp->alpha);
            }
            else {
                temp->alpha = 128;
                minimap->SetAlpha(128);
            }

            minimap->MakePacket(0, 1);
        }
    }
}

void WORLD::DrawDungeonOnMiniMap(int subx, int suby, int* xpos, int* ypos)
{
    int circleX;
    int circleY;
    sceVu0FVECTOR pos;
    int x;
    int y;
    int i;
    int posofs[18] = { 0, 0, -160, 0, 160, 0, 0, -160, 0, 160, -160, -160, 160, -160, -160, 160, 160, 160 };

    minimap->SetTexPos(FP_DUNGEON.x, FP_DUNGEON.y, 1);
    minimap->SetSize(FP_DUNGEON.w, FP_DUNGEON.h);

    if (worldman->fieldMapMode == 1) {
        sceVu0CopyVector(pos, plw.pw->pos);
        x = MiniMapUnits(field, pos[0]);
        y = MiniMapUnits(field, pos[1]);
        subx = x;

        suby = 80 - y;

        x = MiniMapQuad(field, dx[0]) * 2;
        x = 160 - x;
        y = MiniMapQuad(field, dy[0]) * 2;

        for (i = 0; i < 9; i++) {
            minimap->SetTexPos(FP_DUNGEON.x, FP_DUNGEON.y, 1);
            minimap->SetSize(FP_DUNGEON.w, FP_DUNGEON.h);
            minimap->SetDrawPos(x + (int)(subx - 80) - 9 + posofs[i * 2], y + suby - 9 + posofs[i * 2 + 1]);
            minimap->SetCenter(0.0f, 0.0f);
            minimap->SetAlpha(128);
            minimap->MakePacket(0, 1);

            minimap->SetTexPos(81, 65, 1);
            minimap->SetSize(12, 15);
            minimap->SetDrawPos(x + (int)(subx - 80) - 6 + posofs[i * 2], y + suby - 17 + posofs[i * 2 + 1]);
            minimap->SetCenter(0.0f, 0.0f);
            minimap->MakePacket(0, 1);
        }
    }
    else {
        circleX = kMiniMapQuads - 1 - MiniMapQuad(field, dx[0]);
        circleY = MiniMapQuad(field, dy[0]);
        circleX = MiniMapPos(circleX, xpos);
        circleY = MiniMapPos(circleY, ypos);

        minimap->SetDrawPos(circleX - subx - FP_DUNGEON.ofsx, circleY - suby - FP_DUNGEON.ofsy);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(128);
        minimap->MakePacket(0, 1);
#ifdef PC_PORT
        PC_UiMapIcon(6, circleX - subx, circleY - suby, 0, 0, 0, 0); // (the dungeon's entrance)
#endif

        minimap->SetTexPos(81, 65, 1);
        minimap->SetSize(12, 15);
        minimap->SetDrawPos(circleX - subx - FP_DUNGEON.ofsx + 3, circleY - suby - FP_DUNGEON.ofsy - 8);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(128);
        minimap->MakePacket(0, 1);
    }
}

void WORLD::DrawHeightOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate)
{
    sceVu0FVECTOR pos;
    float x;
    float y;
    if (worldman->fieldMapMode == 1) {
        sceVu0CopyVector(pos, plw.pw->pos);
        x = MiniMapUnits(field, pos[0]);
        y = MiniMapUnits(field, pos[1]);
        subx = x;
        suby = y;

        suby = 80 - suby;

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 80, suby);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 240, suby);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx + 80, suby);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 80, suby - 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 80, suby + 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 240, suby - 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx + 80, suby - 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx - 240, suby + 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(80, 80);
        minimap->SetPos(subx + 80, suby + 160);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);
    }
    else {
        minimap->SetTexPos(0, 0, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(40, 40);
        minimap->SetDrawPos(xpos[0] - subx, ypos[0] - suby);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(112.0f * rate);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(40, 0, 1);
        minimap->SetDrawPos(xpos[1] - subx, ypos[0] - suby);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(0, 40, 1);
        minimap->SetDrawPos(xpos[0] - subx, ypos[1] - suby);
        minimap->MakePacket(0, 1);

        minimap->SetTexPos(40, 40, 1);
        minimap->SetDrawPos(xpos[1] - subx, ypos[1] - suby);

        minimap->MakePacket(0, 1);
    }
}

static inline void MiniMapCellIndices(float x, float y, int& subx, int& suby)
{
    subx = static_cast<int>(x);
    suby = static_cast<int>(y);
}

// each draw call scales the coordinates again.
static inline const volatile int& MiniMapDrawCoordinate(const int& coordinate)
{
    return coordinate;
}

static inline void WrapMiniMapOrigin(int offset, int& edge)
{
    if (offset < -159) {
        edge = 240;
    }
}

void WORLD::DrawMiniMap()
{
    int xpos[2];
    int ypos[2];
    int subx;
    int suby;
    float x;
    float y;
    sceVu0FVECTOR direc;
    sceVu0FVECTOR pos;
    int alpha;
    static float r = 0.0f;
    static float alpharate = 0.7f;

    if (worldman->fieldMapMode != 2) {
#ifdef PC_PORT
        PC_UiMapBegin(2);
        {
            float k = worldman->fieldMapMode == 1 ? 1.0f / 300.0f : 1.0f / 150.0f; // (the whole field: half the scale)
            PC_UiMapKite(80.0f, 80.0f, -k, k); // (Kite's arrow, the map round him)
        }
#endif
        minimap->transp = worldman->GetMapAlpha();
        minimap2->transp = worldman->GetMapAlpha();
        kanji->transp = worldman->GetMapAlpha();
        kanji->SetPos(10.0f, 6.0f);
        kanji->SetColor(7);
        if (worldman->fieldMapMode == 1) {
            kanji->Disp(mapmsg[0], -1, 1.0f, 1.0f);
        }
        else {
            kanji->Disp(mapmsg[1], -1, 1.0f, 1.0f);
        }

        ccRotate(r, 0.31415927f * PC_DtScale());
        alpha = static_cast<int>(64.0f * cosf(r)) + 80;
        if (alpha > 128) {
            alpha = 128;
        }

        sceVu0CopyVector(direc, plw.pw->dirc);
        plw.pw->GetPos(pos);
        x = MiniMapUnits(field, pos[0]);
        y = MiniMapUnits(field, pos[1]);
        MiniMapCellIndices(x, y, subx, suby);
        subx = 80 - subx;
        xpos[0] = -80;
        xpos[1] = 80;
        ypos[0] = -80;
        ypos[1] = 80;
        int x0 = xpos[0];
        if (x0 - subx * 2 >= 0) {
            xpos[1] = -240;
        }
        else {
            WrapMiniMapOrigin(x0 - subx * 2, xpos[0]);
        }

        int y0 = ypos[0];
        if (y0 - (suby - 80) * 2 >= 0) {
            ypos[1] = -240;
        }
        else {
            WrapMiniMapOrigin(y0 - (suby - 80) * 2, ypos[0]);
        }

        DrawHeightOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos, alpharate);
        if (worldman->fieldMapMode == 0) {
            DrawKeyObjectOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos, alpharate);
            DrawSubObjectOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos, alpharate);
        }

        switch (worldman->eventAreaNumber) {
        case 28:
        case 39:
        case 40:
        case 41:
        case 42:
        case 53:
        case 54:
        case 55:
        case 56:
        case 57:
        case 78:
        case 79:
        case 80:
        case 81:
        case 82:
        case 109:
        case 110:
        case 111:
        case 112:
        case 113:
            break;
        default:
            DrawDungeonOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos);
            break;
        }

        if (ccCheckFountain() == 1) {
            DrawLakeOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos);
        }

        if (mapFlag) {
            DrawCircleOnMiniMap(MiniMapDrawCoordinate(subx) * 2, (MiniMapDrawCoordinate(suby) - 80) * 2, xpos, ypos);
        }

        minimap2->SetTexPos(0, 80, 1);
        minimap2->SetTexelSize(16, 16);
        minimap2->SetDrawSize(16.0f, 16.0f);
        minimap2->SetPos(80.0f, 80.0f);
        minimap2->rot = direc[2];
        minimap2->SetCenter(-8.0f, -4.0f);
        minimap2->SetAlpha(alpha);
        minimap2->OnCtrl(0x40);
#ifdef PC_PORT
        if (!imoq_hud_hidden(PC_HUD_MAP_ARROW)) // (a UI mod draws its own: docs/ui-mods.md)
#endif
            minimap2->MakePacketS(0, 1);
        minimap2->OffCtrl(0x40);
        minimap->SetTexPos(96, 96, 1);
        minimap->SetDrawSize(160.0f, 160.0f);
        minimap->SetTexelSize(160, 160);
        minimap->SetPos(0.0f, 0.0f);
        minimap->SetCenter(0.0f, 0.0f);
        minimap->SetAlpha(0x70);
        minimap->MakePacket(0, 1);
        minimap2->SendPacketS();
        minimap->SendPacketS();
        worldman->SetActiveLayer(1);
    }
}

WORLD::WORLD()
{
    isHacked = 2;

    snowfirst = 0;
}

WORLD::~WORLD()
{
    Quit();
}

void WORLD::Quit()
{
    int i;
    int j;
    delete mirageWall;

    delete field;

    delete minimap;
    delete minimap2;
    delete kanji;
    delete eff2d;

    delete cmnEff;

    if (worldman->GetWeather() == 2 || worldman->GetWeather() == 3) {
        for (i = 0; i < std::ssize(rain); i++) {
            delete rain[i].eff;
            delete rain[i].mark;
        }
    }

    if (worldman->GetWeather() == 3) {
        delete thunder.eff[0];
        delete thunder.eff[1];
        delete thunder.eff[2];
        delete thunder.eff[3];
    }

    for (i = 0; i < chip.Width(); i++) {
        for (j = 0; j < chip.Height(); j++) {
            delete chip[i][j];
            if (fobj[i][j] != 0) {
                delete fobj[i][j];
            }
        }
    }

    for (i = 0; i < fcover.Width(); i++) {
        for (j = 0; j < fcover.Height(); j++) {
            if (fcover[i][j] != 0) {
                delete fcover[i][j];
            }
        }
    }

    for (FOBJECT2* object : fobj2) {
        delete object;
    }
    fobj2.clear();
    delete waterSurface;
    delete waterSurface2;
    delete waterSurface3;

    for (i = 0; i < 5; i++) {
        delete BG[i];
    }

    if (fieldType == 6) {
        delete BG[5];
    }
    delete tobj;
    delete bird;

    delete worldman->mapLayer;
#ifdef PC_PORT
    worldman->mapLayer = 0;
#endif

    delete lgtAnm;

    if (worldman->GetTime() == 2 || isHacked == 3 || saveData->crisis == 1) {
        if (worldman->GetFieldType() != 9) {
            for (i = 0; i < std::ssize(firefly); i++) {
                delete firefly[i];
            }
        }
    }
    if (worldman->GetFieldType() == 9) {
        for (i = 0; i < std::ssize(firefly2); i++) {
            delete firefly2[i];
        }
    }

    delete lensflare;

    delete texChunk;

    if (worldman->GetWeather() == 4 || worldman->GetWeather() == 5) {
        for (i = 0; i < std::ssize(snow); i++) {
            delete snow[i];
        }
    }

    if (fieldType == 0) {
        for (i = 0; i < std::ssize(snow); i++) {
            delete snow[i];
        }
    }
}

void CalcObjectVertexColor(float* amb, ccStream* ccs, ccObj* obj, ccDistantLight* light)
{
    int i;
    sceVu0FVECTOR n;
    sceVu0FVECTOR color;
    sceVu0FVECTOR direc;
    ccModel* model;
    ccMmat* mmat;
    ccModelDmaColor* colorData;
    ccModelDmaNormal* normalData;
    ccModelDmaVertex* vertexData;
    model = obj->model;

    if (model == 0) {
        return;
    }
    light->GetDirc(direc);

    for (mmat = model->mmat; mmat < model->mmat + model->mmatNum; mmat++) {
        colorData = mmat->colorData;
        normalData = mmat->normalData;
        vertexData = mmat->vertexData;

        if (model->type & 6) {
            continue;
        }
        for (i = 0; i < static_cast<int>(mmat->vertexNum); i++) {
            n[0] = normalData->x / 64.0f;
            n[1] = normalData->y / 64.0f;
            n[2] = normalData->z / 64.0f;

            if (n[0] == 0.0f && n[1] == 0.0f && n[2] == 1.0f) {
                color[0] = 0.0f;
            }
            color[0] = colorData->r;
            color[1] = colorData->g;
            color[2] = colorData->b;

            Lambert(light->dirc, n, color, amb, light->GetColor());

            colorData->r = (int)color[0];
            colorData->g = (int)color[1];
            colorData->b = (int)color[2];

            colorData++;
            normalData++;
            vertexData++;
        }
#ifdef PC_PORT
        PC_VkInvalidateMesh(mmat);
#endif
    }
}

void WORLD::SetRainEffect()
{
    int i;
    int j;
    for (i = 0; i < std::ssize(rain); i++) {
        j = fieldrand(4000) / 1000;
        switch (j) {
        case 0:
            if (worldman->GetWeather() == 2) {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai1", 0), 1);
            }
            else {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai7", 0), 1);
            }
            break;
        case 1:
            if (worldman->GetWeather() == 2) {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai2", 0), 1);
            }
            else {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai8", 0), 1);
            }
            break;
        case 2:
            if (worldman->GetWeather() == 2) {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai3", 0), 1);
            }
            else {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai9", 0), 1);
            }
            break;
        case 3:
            if (worldman->GetWeather() == 2) {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai4", 0), 1);
            }
            else {
                rain[i].eff = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai10", 0), 1);
            }
            break;
        }
        rain[i].mark = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8rai6", 0), 1);
        rain[i].state = 0;
        rain[i].anum = fieldrand(20);
        rain[i].flag = 0;
    }
}

inline void SetMapFrame(ccLayer* l)
{
    l->view->SetFrame(340.0f, 28.0f, 160.0f, 160.0f, 80.0f, 80.0f, 1.0f, 1.0f);
}

// Bakes the field light into vertex colors
inline void CalcClumpVertexColor(float* amb, ccStream* ccs, const char* name, ccDistantLight* light)
{
    ccClump* clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    int k;

    for (k = 0; k < clump->objNum; k++) {
        CalcObjectVertexColor(amb, ccs, (ccObj*)clump->objTbl[k], light);
    }

    delete clump;
}

void WORLD::Init()
{
    int i;
    int j;
    ccObj* obj;
    int r;
    int g;
    int b;
    unsigned int fogcolor;

    texChunk = 0;
    fireNum = 0;
    field = new FIELD;
    chip.Resize(field->chips, field->chips);
    fobj.Resize(field->chips, field->chips);
    fcover.Resize(field->chips, field->chips);
    fieldType = worldman->GetFieldType();
    bgNum = worldman->GetBG();
    mountNum = KeyObjNum = dungeonNum = 0;
    flag = 0;
    ofs_x = 0.0f;
    ofs_y = 0.0f;
    mapFlag = 0;
    worldman->mapLayer = new ccLayer(50, 0);
    SetMapFrame(worldman->mapLayer);
    minimap = new ccMask(512, 64);
    minimap->SetDrawLayer(worldman->mapLayer);
    if (isHacked == 2) {
        minimap->SetTex(fieldccs[fieldType], fieldminimap[fieldType], 1);
    }
    else {
        minimap->SetTex(fieldccs2[fieldType], fieldminimap[fieldType], 1);
    }

    minimap2 = new ccMask(16, 16);
    minimap2->SetDrawLayer(worldman->mapLayer);
    minimap2->SetTex("xallow0", "TEX_xallow0", 1);
    eff2d = new ccMask(64, 64);
    eff2d->SetDrawLayer(worldman->effLayer);
    eff2d->SetTex("field_eff", "TEX_sfsmo1", 1);
    kanji = ccInitKanji(16, 0);
    kanji->ctrl |= 0x10;
    kanji->SetDrawLayer(worldman->mapLayer);
    if (isHacked == 2) {
        ccs = ccStream::GetCCSAdrs(fieldccs[fieldType]);
    }
    else {
        ccs = ccStream::GetCCSAdrs(fieldccs2[fieldType]);
    }

    if (game->server == 0 || game->server == 1 || game->server == 2 || game->server == 3 || game->server == 4) {
        tccs = ccStream::GetCCSAdrs(tobjCCS[game->server]);
    }
    else {
        tccs = 0;
    }

    effccs = ccStream::GetCCSAdrs("field_eff");
    lensflare = new LENSFLARE(effccs);
    for (i = 0; i < std::ssize(rain); i++) {
        rain[i].eff = 0;
        rain[i].mark = 0;
    }

    thunder.eff[0] = 0;
    thunder.eff[1] = 0;
    thunder.eff[2] = 0;
    thunder.eff[3] = 0;
    field->SetCCS(ccs);
    for (i = 0; i < fobj.Width(); i++) {
        for (j = 0; j < fobj.Height(); j++) {
            fobj[i][j] = 0;
            chip[i][j] = 0;
        }
    }

    for (i = 0; i < fcover.Width(); i++) {
        for (j = 0; j < fcover.Height(); j++) {
            fcover[i][j] = 0;
        }
    }

    fobj2.clear();

    waterSurface = 0;
    waterSurface2 = 0;
    waterSurface3 = 0;
    for (i = 0; i < 5; i++) {
        BG[i] = 0;
    }

    // Background archive names end in the background number in place of '?'
    char bgName[16];
    if (saveData->crisis == 1 || isHacked == 3) {
        imoq::CopyText(bgName, backccs2[fieldType]);
        bgName[6] = bgNum + '1';
    }
    else {
        imoq::CopyText(bgName, backccs[fieldType]);
        bgName[4] = bgNum + '1';
    }
    bgccs = ccStream::GetCCSAdrs(bgName);

    if (saveData->crisis == 1 || isHacked == 3) {
        BG[0] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].p, 0));
        BG[1] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].clumpname0, 0));
        BG[2] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].clumpname1, 0));
        BG[3] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].clumpname2, 0));
        BG[4] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].clumpname3, 0));
        BG[0]->SetFogSw(0);
        BG[1]->SetFogSw(0);
        BG[2]->SetFogSw(0);
        BG[3]->SetFogSw(0);
        BG[4]->SetFogSw(0);
    }
    else {
        BG[0] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL[fieldType].p[bgNum].clumpname0, 0));
        BG[1] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL[fieldType].p[bgNum].clumpname1, 0));
        BG[2] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL[fieldType].p[bgNum].clumpname2, 0));
        BG[3] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(BGTBL[fieldType].p[bgNum].clumpname3, 0));
        BG[0]->SetFogSw(0);
        BG[1]->SetFogSw(0);
        BG[2]->SetFogSw(0);
        BG[3]->SetFogSw(0);
    }

    if (isHacked == 3) {
        r = BGTBL2[fieldType].p[bgNum].fr;
        g = BGTBL2[fieldType].p[bgNum].fg;
        b = BGTBL2[fieldType].p[bgNum].fb;
    }
    else {
        r = BGTBL[fieldType].p[bgNum].fr;
        g = BGTBL[fieldType].p[bgNum].fg;
        b = BGTBL[fieldType].p[bgNum].fb;
    }

    if (saveData->crisis == 1 && isHacked == 2) {
        r = BGTBL3[fieldType].p[bgNum].fr;
        g = BGTBL3[fieldType].p[bgNum].fg;
        b = BGTBL3[fieldType].p[bgNum].fb;
    }

    if (fieldType == 6) {
        const char* aur_name[6] = { "CMP_sfh7aur1", "CMP_sfh7aur2", "CMP_sfh7aur3", "CMP_sfh7aur4", "CMP_sfh7aur5", "CMP_sfh7aur6" };

        BG[5] = new ccClump((ccClumpChunk*)bgccs->GetChunkAdrsF(aur_name[bgNum], 0));
        BG[5]->SetFogSw(0);
    }

    sceVu0FVECTOR ambient;
    ccDistantLight* light;
    ccTexChunk* texc;

    fogcolor = (b << 16) | (g << 8) | r;
    if (isHacked == 3) {
        cc3d->SetFog(BGTBL2[fieldType].p[bgNum].near, BGTBL2[fieldType].p[bgNum].far, 0.0f, BGTBL2[fieldType].p[bgNum].per, fogcolor);
    }
    else {
        cc3d->SetFog(BGTBL[fieldType].p[bgNum].near, BGTBL[fieldType].p[bgNum].far, 0.0f, BGTBL[fieldType].p[bgNum].per, fogcolor);
    }

    if (saveData->crisis == 1 && isHacked == 2) {
        cc3d->SetFog(BGTBL3[fieldType].p[bgNum].near, BGTBL3[fieldType].p[bgNum].far, 0.0f, BGTBL3[fieldType].p[bgNum].per, fogcolor);
    }

    ccSys->SetClearColor(fogcolor & 0xFFFFFF);
    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);
    if (saveData->crisis == 1 || isHacked == 3) {
        lgtAnm->SetAnm((ccAnmChunk*)bgccs->GetChunkAdrsF(BGTBL2[fieldType].p[bgNum].anmname, 0), 0);
        lgtAnm->AnimateForward();
        light = (ccDistantLight*)lgtAnm->GetSubstAdrsF(BGTBL2[fieldType].p[bgNum].lgname, false);
    }
    else {
        lgtAnm->SetAnm((ccAnmChunk*)bgccs->GetChunkAdrsF(BGTBL[fieldType].p[bgNum].anmname, 0), 0);
        lgtAnm->AnimateForward();
        light = (ccDistantLight*)lgtAnm->GetSubstAdrsF(BGTBL[fieldType].p[bgNum].lgname, false);
    }

    lgtAnm->GetAmbient(ambient);
    cc3d->lightGrp.AddGrp(light);
    cc3d->SetAmbient(ambient);
    worldman->SetLightDirection(light);
    for (i = 0; i < EnterObjTABLE[fieldType].num; i++) {
        CalcClumpVertexColor(ambient, ccs, EnterObjTABLE[fieldType].p[i].clumpname, light);
    }

    for (i = 0; i < BaseObjTABLE[fieldType].num; i++) {
        CalcClumpVertexColor(ambient, ccs, BaseObjTABLE[fieldType].p[i].clumpname, light);
    }

    for (i = 0; i < SubObjTABLE[fieldType].num; i++) {
        CalcClumpVertexColor(ambient, ccs, SubObjTABLE[fieldType].p[i].clumpname, light);
    }

    for (i = 0; i < KeyObjTABLE[fieldType].num; i++) {
        CalcClumpVertexColor(ambient, ccs, KeyObjTABLE[fieldType].p[i].clumpname, light);
    }

    for (i = 0; i < TreeObjTABLE[fieldType].num; i++) {
        CalcClumpVertexColor(ambient, ccs, TreeObjTABLE[fieldType].p[i].clumpname, light);
    }

    if (fieldType == 10 || fieldType == 2 || fieldType == 3 || fieldType == 9 || fieldType == 8) {
        for (i = 0; i < LakeObjTABLE[fieldType].num; i++) {
            CalcClumpVertexColor(ambient, ccs, LakeObjTABLE[fieldType].p[i].clumpname, light);
        }
    }

    switch (fieldType) {
    case 2:
        for (i = 0; i < static_cast<int>(sizeof(field_c_etcObj) / sizeof(char*)); i++) {
            CalcClumpVertexColor(ambient, ccs, field_c_etcObj[i], light);
        }
        break;
    case 7:
        for (i = 0; i < static_cast<int>(sizeof(field_i_etcObj) / sizeof(char*)); i++) {
            CalcClumpVertexColor(ambient, ccs, field_i_etcObj[i], light);
        }
        break;
    }

    for (i = 0; i < chip.Width(); i++) {
        for (j = 0; j < chip.Height(); j++) {
            chip[i][j] = new FIELD_MESH;
            chip[i][j]->SetParent(field);
        }
    }

    bgTexGrp = (ccBltGrpChunk*)bgccs->GetChunkAdrsF("BLT_bg", 0);
    objTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj", 0);
    objTexGrp2 = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj2", 0);
    floorTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_floor", 0);
    for (i = 0; i < std::ssize(snow); i++) {
        snow[i] = 0;
    }

    if (worldman->GetWeather() == 4 || worldman->GetWeather() == 5) {
        if (worldman->GetWeather() == 5) {
            for (i = 0; i < std::ssize(snow); i++) {
                snow[i] = new SNOW(ccs, 1);
            }
        }
        else {
            for (i = 0; i < 100; i++) {
                snow[i] = new SNOW(ccs, 0);
            }
        }
    }

    if (fieldType == 0) {
        for (i = 0; i < 16; i++) {
            snow[i] = new SNOW(ccs, 2);
        }
    }

    if (fieldType == 2 || fieldType == 3 || fieldType == 5 || fieldType == 6) {
        smokeSleepTime = fieldrand(300);
        smokeSleepTime += 150;
        for (i = 0; i < 5; i++) {
            SetSmoke2d(i);
        }
    }

    tobj = 0;
    bird = 0;
    particle = ccStream::GetCCSAdrs("particle");
    cmnEff = 0;
    cmnEff = new ccEff((ccEffChunk*)particle->GetChunkAdrsF("EFF_x001", 0), 1);
    switch (fieldType) {
    case 0:
        DrawSteam(0);
        break;
    }

    if (worldman->GetFieldType() == 0 || worldman->GetFieldType() == 1 || worldman->GetFieldType() == 2 || worldman->GetFieldType() == 3) {
        mirage = ccStream::GetCCSAdrs("sfzair1");
        mirageWall = new ccAnm;
        mirageWall->SetAnm((ccAnmChunk*)mirage->GetChunkAdrsF("ANM_sfzair1a", 0), 0);
        mirageWall->SetFogSw(0);
        obj = (ccObj*)mirageWall->GetSubstAdrsF("OBJ_sfzair00", false);
        obj->Duplicate(0x2008);
        desc.flag = 0x50;
        desc.psm = 0;
        desc.tw = 7;
        desc.th = 7;
        desc.aref = 0x70;
        desc.mipmap = 0;
        desc.pos[0].x = 0x380;
        desc.pos[0].y = 0;
        texc = new ccTexChunk(&nullTexIndex, &nullClutIndex, &desc);
        texChunk = texc;
        ChangeTexOf(obj, texChunk, 0);
    }
    else {
        mirage = 0;
        mirageWall = 0;
    }
}

void WORLD::SetSmoke2d(int i)
{
    smoke2d[i].x = fieldrand(512);
    smoke2d[i].x = -smoke2d[i].x;
    smoke2d[i].y = fieldrand((u_int)SCREEN_H);

    smoke2d[i].speedX = fieldrand(20);
    smoke2d[i].speedX += 20;

    smoke2d[i].speedY = fieldrand(20);
    smoke2d[i].speedY -= 10;
    smoke2d[i].remX = 0.0f;
    smoke2d[i].remY = 0.0f;
}

static inline int EvenOf(int v)
{
    v /= 2;
    v *= 2;
    return v;
}

static inline int CheckMountSquare(FIELD* f, int x, int y, int half)
{
    return f->CheckMount(x, y, x + half, y + half);
}

// Up to 100 tries; even grid coordinates
int WORLD::MakeHill(int size)
{
    int x;
    int y;
    int i;
    int j;
    FRACTAL2* fractal;
    int cnt;
    cnt = 0;

    fractal = new FRACTAL2(size);
    fractal->Generate();
    do {
        x = fieldrand(field->quads - size);
        y = fieldrand(field->quads - size);

        int half = size / 2;
        if (!CheckMountSquare(field, x / 2 * 2 / 2, y / 2 * 2 / 2, half)) {
            goto found;
        }
        cnt++;
    } while (cnt != 100);
    delete fractal;
    return 0;
found:

    for (i = 0; i < size; i++) {
        for (j = 0; j < size; j++) {
            field->SetHeight(i + EvenOf(x), j + EvenOf(y), fractal->getHeight(i, j));

            field->mnt[x / 2 * 2 / 2 + i / 2][y / 2 * 2 / 2 + j / 2] = 1;
        }
    }

    delete fractal;

    return 1;
}

void WORLD::Generate()
{
    int i;
    int j;
    int k;
    int size;
    ccObj* obj;
    int cnt;
    int small = 0;
    int large;
    sceVu0FVECTOR pos = { field->maxx / 2, field->maxy / 2, 0.0f, 1.0f };
    sceVu0FVECTOR startPos;
    sceVu0FVECTOR ambient;
    float percent;
    float dist;
    int flag;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR flyPos;
    ccTexChunk* tex;
    unsigned char* texp;
    float h;
    ccTexChunk* texc;

    water = 0;
    field->MakeField(0);
    if (game->field) {
        // Event fields keep the centre chip and its neighbours flat and clear
        const int centre = field->chips / 2;
        for (j = -1; j < 2; j++) {
            for (i = -1; i < 2; i++) {
                field->check[centre + i][centre + j] = 1;
                field->mnt[centre + i][centre + j] = 1;
            }
        }

        field->Flat(centre, centre, 3, 3);
        field->CalcWorldMeshPosition(pos, centre, centre);
        worldman->SetStartPos(pos);
    }

    switch (worldman->wordparam->ground) {
    case 0:
        small = 3;
        large = 1;
        break;
    case 1:
        small = 5;
        large = 1;
        break;
    case 2:
        small = 8;
        large = 1;
        break;
    }

    while (large) {
        cnt = fieldrand(10);
        size = cnt + 20;
        if (MakeHill(size) == 1) {
            large--;
        }
    }

    while (small) {
        cnt = fieldrand(10);
        size = cnt + 10;
        if (MakeHill(size) == 1) {
            small--;
        }
    }

    cc3d->GetAmbient(ambient);
    for (i = 0; i < chip.Width(); i++) {
        for (j = 0; j < chip.Height(); j++) {
            chip[i][j]->SetClump(ccs, BaseMeshName[fieldType].p[0]);
        }
    }

    switch (worldman->eventAreaNumber) {
    case 28:
    case 39:
    case 40:
    case 41:
    case 42:
    case 53:
    case 54:
    case 55:
    case 56:
    case 57:
    case 78:
    case 79:
    case 80:
    case 81:
    case 82:
    case 109:
    case 110:
    case 111:
    case 112:
    case 113:
        break;
    default:
        SetDungeonEnter(0, &EnterObjTABLE[fieldType]);
        break;
    }

    if (fieldType == 10 || fieldType == 2 || fieldType == 3 || fieldType == 9 || fieldType == 8) {
        SetLake(&LakeObjTABLE[fieldType]);
    }

    maxKeyObj = 20;
    maxBaseObj = 35;
    maxSubObj = 30;
    maxTreeObj = 35;
    if (fieldType == 7) {
        maxKeyObj /= 2;
        maxBaseObj /= 3;
        maxTreeObj /= 2;
    }

    if (fieldType == 1) {
        maxTreeObj /= 6;
    }

    percent = 1.0f;
    switch (worldman->wordparam->object) {
    case 0:
        percent = 0.8f;
        break;
    case 1:
        percent = 0.9f;
        break;
    }

    maxKeyObj = maxKeyObj * percent;
    maxSubObj = maxSubObj * percent;
    maxBaseObj = maxBaseObj * percent;
    maxTreeObj = maxTreeObj * percent;
    field->InitQuad();
    SetKeyObject(&KeyObjTABLE[fieldType], maxKeyObj);
    SetSubObject(&SubObjTABLE[fieldType], maxSubObj);
    SetBaseObject(&BaseObjTABLE[fieldType], maxBaseObj);
    if (fieldType != 1) {
        SetTreeObject(&TreeObjTABLE[fieldType], maxTreeObj);
    }
    else {
        SetTreeObject_B(&TreeObjTABLE[fieldType], maxTreeObj);
    }

    field->InitQuad();
    if (saveData->crisis == 1 || isHacked == 3) {
        field->CalcVertexColor(ambient, (ccDistantLight*)lgtAnm->GetSubstAdrsF(BGTBL2[fieldType].p[bgNum].lgname, false));
    }
    else {
        field->CalcVertexColor(ambient, (ccDistantLight*)lgtAnm->GetSubstAdrsF(BGTBL[fieldType].p[bgNum].lgname, false));
    }

    SetCover();
    // The start search looks one chip past the last row and column. Those reads follow the retail
    // memory layout (the next column, then check2) so start positions and the random sequence match.
    auto occupied = [this](int x, int y) {
        if (y >= field->chips) {
            x++;
            y -= field->chips;
        }
        return x >= field->chips ? field->check2[x - field->chips][y] : field->check[x][y];
    };
    for (;;) {
        for (j = 0; j < field->chips; j++) {
            for (i = 0; i < field->chips; i++) {
                if (!occupied(i, j) && !occupied(i + 1, j) && !occupied(i, j + 1) && !occupied(i + 1, j + 1) && fieldrand(100) > 95) {
                    field->CalcWorldMeshPosition(startPos, i, j);
                    if (!worldman->IsProtectArea()) {
                        goto found;
                    }

                    dist = ccGetDist(startPos, worldman->dungeonPos[0]);
                    if (!(dist <= 7000.0f)) {
                        goto found;
                    }
                }
            }
        }
    }
found:
    if (game->field) {
        field->CalcWorldMeshPosition(startPos, field->chips / 2, field->chips / 2);
    }

    worldman->SetStartPos(startPos);
    if ((game->server == 0 || game->server == 1 || game->server == 2 || game->server == 3 || game->server == 4) && fieldrand(100) > 85) {
        tobj = new TOBJ;
        tobj->Init(tccs, tobjAnm[game->server], game->server);
    }

    if (worldman->GetWeather() == 2 || worldman->GetWeather() == 3) {
        SetRainEffect();
    }

    if (worldman->GetWeather() == 3) {
        thunder.cnt = 0;
        thunder.eff[0] = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8thu1", 0), 1);
        thunder.eff[0]->prim = thunder.eff[0]->GetPrim() & ~(ulong)0x20;
        thunder.eff[1] = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8thu2", 0), 1);
        thunder.eff[1]->prim = thunder.eff[1]->GetPrim() & ~(ulong)0x20;
        thunder.eff[2] = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8thu3", 0), 1);
        thunder.eff[2]->prim = thunder.eff[2]->GetPrim() & ~(ulong)0x20;
        thunder.eff[3] = new ccEff((ccEffChunk*)effccs->GetChunkAdrsF("EFF_sfp8thu4", 0), 1);
        thunder.eff[3]->prim = thunder.eff[3]->GetPrim() & ~(ulong)0x20;
    }

    if ((worldman->GetTime() == 2 || isHacked == 3 || saveData->crisis == 1) && worldman->GetFieldType() != 9) {
        for (i = 0; i < std::ssize(firefly); i++) {
            firefly[i] = new FIREFLY;
            flag = 1;
            while (flag) {
                pos[0] = fieldrand(worldman->maxx);
                pos[1] = fieldrand(worldman->maxy);
                pos[2] = GetHeight(pos[0], pos[1]);
                firefly[i]->SetBasePosition(pos);
                if (isHacked == 3) {
                    firefly[i]->Init(effccs, 600);
                }
                else {
                    firefly[i]->Init(effccs, "EFF_sfpfir_1", "EFF_sfpfir_2", 300);
                }

                flag = 0;
            }
        }
    }

    if (worldman->GetFieldType() == 9) {
        for (i = 0; i < std::ssize(firefly2); i++) {
            j = fieldrand(2000) - 1000;
            dirc[0] = j / 1000.0f;
            j = fieldrand(2000) - 1000;
            dirc[1] = j / 1000.0f;
            j = fieldrand(2000) - 1000;
            dirc[2] = j / 1000.0f;
            sceVu0CopyVector(flyPos, startPos);
            flyPos[2] = flyPos[2] + fieldrand(300);
            firefly2[i] = new FIREFLY2;
            firefly2[i]->Init(effccs, "EFF_sfzfir1");
            firefly2[i]->SetDirc(dirc);
            firefly2[i]->SetBasePosition(flyPos);
        }
    }

    tex = (ccTexChunk*)ccs->GetChunkAdrsF(fieldminimap[fieldType], 0);
    texp = tex->bltData ? (unsigned char*)tex->bltData->dataAdrs : nullptr;

    // Height image for the minimap, mirrored in x; the field is resampled to the image size
    for (j = 0; j < kMiniMapQuads; j++) {
        k = kMiniMapQuads - 1;
        for (i = 0; i < kMiniMapQuads; i++) {
            h = field->GetHeight(i * field->quads / kMiniMapQuads, j * field->quads / kMiniMapQuads);
            h *= 0.12402344f;
#ifdef PC_PORT
            // Below height 0 the PS2's conversion gives 0, so low ground stays mid-grey (pc_fptoui).
            texp[k + ((255 - j) << 8)] = (char)(unsigned char)pc_fptoui(h) + 128;
#else
            texp[k + ((255 - j) << 8)] = (unsigned char)h + 128;
#endif
            k--;
        }
    }
#ifdef PC_PORT
    if (tex && tex->bltData) {
        PC_VkInvalidateTex(tex->bltData);
    }
#endif

    if (fieldType == 10 && worldman->GetTime() != 2 && worldman->GetWeather() != 2 && worldman->GetWeather() != 3) {
            bird = new BIRD;
            bird->Init(effccs, "CMP_sfp8how1", 0);
            bird->SetPos(worldman->dungeonPos[0][0], worldman->dungeonPos[0][1]);
    }

    desc.flag = 0x50;
    desc.psm = 0;
    desc.tw = 7;
    desc.th = 7;
    desc.aref = 0x70;
    desc.mipmap = 0;
    desc.pos[0].x = 0x380;
    desc.pos[0].y = 0;
    if (!texChunk) {
        texc = new ccTexChunk(&nullTexIndex, &nullClutIndex, &desc);
        texChunk = texc;
    }

    if (waterSurface2) {
        obj = (ccObj*)waterSurface2->GetSubstAdrsF("OBJ_water00", false);
        obj->Duplicate(0x2008);
        ChangeTexOf(obj, texChunk, 0);
        obj = (ccObj*)waterSurface3->GetSubstAdrsF("OBJ_water00", false);
        obj->Duplicate(0x2000);
    }
}

// Truncated to the 16-bit texture offset
inline slong Ftoi12UV(float f)
{
    slong fixed_point = 0;

    VU_FTOI12(fixed_point, f);
    return fixed_point;
}

inline void ObjSetUV(ccObj* o, int u, int v, ccMaterialChunk* check, int mask)
{
    if (o->model) {
        o->model->SetUV(u, v, check, mask);
    }
}

inline void SetUVOf(ccObj* o, float u, float v, int n)
{
    unsigned short iu = Ftoi12UV(u);
    unsigned short iv = Ftoi12UV(v);

    ObjSetUV(o, iu, iv, 0, n);
}

void WORLD::DrawBG()
{
    static float v = 0.0f;

    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    ccMaterial* mat;
    static sceVu0FVECTOR rot2 = { 0.0f, 0.0f, 0.0f, 1.0f };
    static sceVu0FVECTOR rot3 = { 0.0f, 0.0f, 0.0f, 1.0f };
    float dt = PC_DtScale();

    BGPos[0] = ofs_x;
    BGPos[1] = ofs_y;
    BGPos[2] = 0.0f;

    if (saveData->crisis == 1 || isHacked == 3) {
        rot2[2] += 0.001f * dt;
        if (rot2[2] > 3.14f) {
            rot2[2] = -3.14f;
        }
        rot3[2] -= 0.001f * dt;
        if (rot3[2] < -3.14f) {
            rot3[2] = 3.14f;
        }

        const char* name = BgMatName2[fieldType].p[bgNum];
        mat = (ccMaterial*)bgccs->GetSubstAdrsF(name, 0);
        mat->v = Ftoi12(v) - mat->chunk->cropV;

        ccLayer::active = worldman->bgLayer[4];
        BG[4]->SetMatrix_PosRotZYX(BGPos, rot);
        BG[4]->Draw();

        v -= 0.003f * dt;
        if (v < 0.0f) {
            v += 1.0f;
        }
    }
    else {
        const char* name = BgMatName[fieldType].p[bgNum];
        mat = (ccMaterial*)bgccs->GetSubstAdrsF(name, 0);
        mat->v = Ftoi12(v) - mat->chunk->cropV;

        v += 0.003f * dt;
        if (v > 1.0f) {
            v -= 1.0f;
        }
    }

    ccLayer::active = worldman->bgLayer[0];
    BG[0]->SetMatrix_PosRotZYX(BGPos, rot);
    BG[0]->Draw();

    ccLayer::active = worldman->bgLayer[1];
    BG[1]->SetMatrix_PosRotZYX(BGPos, rot);
    BG[1]->Draw();

    ccLayer::active = worldman->bgLayer[2];
    BG[2]->SetMatrix_PosRotZYX(BGPos, rot2);
    BG[2]->Draw();

    if (fieldType == 6) {
        SetUVOf((ccObj*)BG[5]->objTbl[0], v, 0.0f, 2);
        BG[5]->SetMatrix_PosRotZYX(BGPos, rot3);
        BG[5]->Draw();
    }

    ccLayer::active = worldman->bgLayer[3];
    BG[3]->SetMatrix_PosRotZYX(BGPos, rot3);
    BG[3]->Draw();

    ccLayer::active = worldman->bgLayer[0];
}

void WORLD::DrawObject()
{
    int i;
    int j;
    int x;
    int y;
    int k;
    int l;
    x = ofs_x / FIELD::kChipUnits;
    y = ofs_y / FIELD::kChipUnits;

    for (i = 0; i < KeyObjNum; i++) {
        if (fobj2[i]->type != 0 && fobj2[i]->type != 1 && fobj2[i]->type != 6) {
            fobj2[i]->Draw();
        }
    }

    for (i = x - 6; i < x + 6; i++) {
        for (j = y - 6; j < y + 6; j++) {
            k = field->WrapChip(i);
            l = field->WrapChip(j);

            if (fobj[k][l] != 0) {
                if (fobj[k][l]->clump != 0) {
                    fobj[k][l]->clump->HitDisable();
                }
                else {
                    fobj[k][l]->anm->HitDisable();
                }
            }
            if (fobj[chip[k][l]->mx][chip[k][l]->my] != 0) {
                fobj[chip[k][l]->mx][chip[k][l]->my]->Draw(chip[k][l]->wp);
            }
        }
    }
}

void WORLD::DrawMesh()
{
    int i;
    int j;
    int x;
    int y;
    int k;
    int l;
    sceVu0FVECTOR lp;
    for (i = 0; i < KeyObjNum; i++) {
        if (fobj2[i]->type == 6) {
            fobj2[i]->Draw();
        }
    }

    x = ofs_x / FIELD::kChipUnits;
    y = ofs_y / FIELD::kChipUnits;

    for (i = x - 6; i < x + 6; i++) {
        for (j = y - 6; j < y + 6; j++) {
            chip[field->WrapChip(i)][field->WrapChip(j)]->draw();
        }
    }

    for (i = x - 6; i < x + 6; i++) {
        for (j = y - 6; j < y + 6; j++) {
            k = field->WrapChip(i);
            l = field->WrapChip(j);

            if (fcover[chip[k][l]->mx][chip[k][l]->my] != 0) {
                sceVu0AddVector(lp, fcover[chip[k][l]->mx][chip[k][l]->my]->pos, chip[k][l]->wp);

                fcover[chip[k][l]->mx][chip[k][l]->my]->Draw(lp);
            }
        }
    }
}

void WORLD::DrawRain()
{
    int x;
    int y;
    int i;
    sceVu0FVECTOR wp;
    sceVu0FVECTOR cpos;
    sceVu0FVECTOR tmp;
    sceVu0FMATRIX m;
    sceVu0FVECTOR crot;
    float r;
    static int tcnt = fieldrand(60) + 60;
    static int tcnt2 = 750;
    static int secnt = 0;
    static int seflag = 0;

    cameraGetPos(cpos, 1);
    for (i = 0; i < std::ssize(rain); i++) {
        // Retail re-places every drop on each call; that roll is a tick's.
        if (!rain[i].flag && PC_IsFixedTick()) {
            x = fieldrand(3000) - 1500;
            y = fieldrand(3000) - 1500;
            rain[i].pos[0] = x + cpos[0];
            rain[i].pos[1] = y + cpos[1];
            flag = 1;
        }

        ccTransPosW2P(tmp, rain[i].pos);
        ccTransPosP2W(wp, tmp);
        wp[2] = GetHeight(wp[0], wp[1]);
        sceVu0CopyVector(rain[i].eff->pos, wp);
        rain[i].eff->Draw(rain[i].anum);
        if (PC_IsFixedTick()) {
            rain[i].anum++;
            if (rain[i].anum == 20) {
                rain[i].anum = 0;
                rain[i].anum2 = 0;
                rain[i].state = 1;
                rain[i].flag = 0;
                sceVu0CopyVector(rain[i].pos2, rain[i].pos);
                rain[i].pos2[2] += 10.0f;
            }
        }

        if (rain[i].state == 1) {
            wp[2] = 10.0f + GetHeight(wp[0], wp[1]);
            sceVu0CopyVector(rain[i].mark->pos, wp);
            rain[i].mark->Draw(rain[i].anum2);
            if (PC_IsFixedTick()) {
                rain[i].anum2++;
                if (rain[i].anum2 == 15) {
                    rain[i].state = 0;
                }
            }
        }
    }

    if (worldman->GetWeather() == 3) {
        if (PC_IsFixedTick()) {
            tcnt--;
            tcnt2--;
            if (!tcnt) {
                thunder.type = fieldrand(4000) / 1000;
                thunder.eff[thunder.type]->pos[0] = 0.0f;
                thunder.eff[thunder.type]->pos[1] = -12000.0f;
                thunder.eff[thunder.type]->pos[1] += fieldrand(6000) - 3000;
                thunder.eff[thunder.type]->pos[2] = 900.0f;
                sceVu0UnitMatrix(m);
                if (checkCameraType() == 1) {
                    cameraGetRot2(crot, 1);
                }
                else {
                    cameraGetRot(crot, 1);
                }

                crot[0] = 0.0f;
                crot[1] = 0.0f;
            r = fieldrand(157);
            r /= 100.0f;
            r -= 0.785f;
                if (crot[2] + r < -3.14f || crot[2] + r > 3.14f) {
                    crot[2] = -1.0f * crot[2];
                }

                crot[2] += r;
                sceVu0RotMatrix(m, m, crot);
                sceVu0ApplyMatrix(thunder.eff[thunder.type]->pos, m, thunder.eff[thunder.type]->pos);
                thunder.cnt = 4;
                tcnt = fieldrand(30) + 30;
            }

            if (!tcnt2) {
                scFadeDef->EntryFlash(10, 0x80FFFFFF);
                tcnt2 = fieldrand(600) + 900;
                secnt = fieldrand(20) + 30;
                seflag = 1;
            }

            if (seflag) {
                secnt--;
            }

            if (!secnt && seflag == 1) {
            ccSeOn(0xEB);
                seflag = 0;
            }
        }

        if (thunder.cnt) {
            thunder.eff[thunder.type]->pos[0] += ofs_x;
            thunder.eff[thunder.type]->pos[1] += ofs_y;
            thunder.eff[thunder.type]->Draw(0);
            thunder.eff[thunder.type]->pos[0] -= ofs_x;
            thunder.eff[thunder.type]->pos[1] -= ofs_y;
            if (PC_IsFixedTick()) {
                thunder.cnt--;
            }
        }
    }
}

void WORLD::DrawSnow()
{
    int i;
    int weather;
    weather = worldman->GetWeather();

    if (weather == 4 || weather == 5) {
        if (weather == 5) {
            for (i = 0; i < std::ssize(snow); i++) {
                snow[i]->Move();
            }
            for (i = 0; i < std::ssize(snow); i++) {
                snow[i]->Draw();
            }
        }
        else {
            for (i = 0; i < 100; i++) {
                snow[i]->Move();
            }
            for (i = 0; i < 100; i++) {
                snow[i]->Draw();
            }
        }
    }
}

void WORLD::DrawEffect()
{
    int i;
    int weather = worldman->GetWeather();
    float dist;
    sceVu0FVECTOR tmp;
    sceVu0FVECTOR camPos;
    sceVu0FVECTOR expPos;
    sceVu0FVECTOR expSpd;
    sceVu0FMATRIX lmat;

    cameraGetPos(camPos, camID);
    if (weather == 2 || weather == 3) {
        DrawRain();
    }

    if (fieldType == 7) {
        for (i = 0; i < fireNum; i++) {
            ccTransPosW2P(tmp, firePos[i]);
            ccTransPosP2W(firePos[i], tmp);
            dist = ccGetDist(camPos, firePos[i]);

            if (PC_IsFixedTick() && dist < 6500.0f&& !(ccSys->count & 1)) {
                    sceVu0UnitMatrix(lmat);
                    sceVu0RotMatrixX(lmat, lmat, DEG2RAD(ccRand() & 0xFFFF));
                    sceVu0RotMatrixY(lmat, lmat, DEG2RAD(ccRand() & 0xFFFF));
                    sceVu0RotMatrixZ(lmat, lmat, DEG2RAD(ccRand() & 0xFFFF));
                    ClearVector(expSpd);
                    expSpd[0] = 10.0f;
                    sceVu0ApplyMatrix(expSpd, lmat, expSpd);
                    sceVu0CopyVector(expPos, firePos[i]);
                    expPos[0] += expSpd[0];
                    expPos[1] += expSpd[1];
                    expPos[2] += expSpd[2];
                    ClearVector(expSpd);
                    expSpd[0] = 1.0f;
                    sceVu0ApplyMatrix(expSpd, lmat, expSpd);
                    expSpd[2] += 2.5f;
                    effSmoke(expPos, expSpd, 1.0f, 8, 0xD0, 0x200, 0x20);
            }
        }
    }

    DrawSnow();
    if (fieldType == 0) {
        for (i = 0; i < 16; i++) {
            snow[i]->Move();
        }

        for (i = 0; i < 16; i++) {
            snow[i]->Draw();
        }
    }

    if (fieldType == 2 || fieldType == 3 || fieldType == 5 || fieldType == 6) {
        if (smokeSleepTime) {
            if (PC_IsFixedTick()) {
                smokeSleepTime--;
                if (!smokeSleepTime) {
                    smokeActiveTime = fieldrand(300);
                    smokeActiveTime += 150;
                    smokeAlpha = 1;
                    smokeNum = fieldrand(4);
                    smokeNum += 1;
                }
            }
        }
        else {
            if (PC_IsFixedTick()) {
                if (smokeActiveTime) {
                    smokeActiveTime--;
                }
                else {
                    if (smokeAlpha) {
                        smokeAlpha -= 0.005f;
                    }

                    if (smokeAlpha <= 0.0f) {
                        smokeSleepTime = fieldrand(300);
                        smokeSleepTime += 150;
                    }
                }
            }

            eff2d->transp = smokeAlpha;
            for (i = 0; i < smokeNum; i++) {
#ifdef PC_PORT
                {
                    // Widescreen compresses 2D toward the centre; the smoke drifts over the whole
                    // screen, so widen it to match (as fades are, PC_LayerFullWidth).
                    float wide = PC_Widescreen2DScale();
                    eff2d->SetDrawSize(512.0f / wide, 512.0f);
                    eff2d->SetTexelSize(0x80, 0x80);
                    eff2d->SetDrawPos((int)(256.0f + (smoke2d[i].x - 256.0f) / wide), smoke2d[i].y);
                }
#else
                eff2d->SetDrawSize(512.0f, 512.0f);
                eff2d->SetTexelSize(0x80, 0x80);
                eff2d->SetDrawPos(smoke2d[i].x, smoke2d[i].y);
#endif
                eff2d->SetCenter(0.0f, 0.0f);
                eff2d->SetAlpha(0x60);
                eff2d->MakePacket(0, 1);

                smoke2d[i].x += PC_StepFrac(smoke2d[i].speedX * PC_DtScale(), &smoke2d[i].remX);
                smoke2d[i].y += PC_StepFrac(smoke2d[i].speedY * PC_DtScale(), &smoke2d[i].remY);

                if (smoke2d[i].x > SCREEN_W || smoke2d[i].y > SCREEN_H || smoke2d[i].y < -512) {
                    smoke2d[i].x = fieldrand(512);
                    smoke2d[i].x = -smoke2d[i].x;
                    smoke2d[i].y = fieldrand((u_int)SCREEN_H);
                    smoke2d[i].speedX = fieldrand(20);
                    smoke2d[i].speedX += 20;
                    smoke2d[i].speedY = fieldrand(20);
                    smoke2d[i].speedY -= 10;
                    smoke2d[i].remX = 0.0f;
                    smoke2d[i].remY = 0.0f;
                }
            }

            eff2d->SendPacketS();
        }
    }

    if (worldman->GetTime() == 2 || isHacked == 3 || worldman->GetFieldType() == 9) {
        if (worldman->GetFieldType() == 9) {
            if (worldman->GetWeather() == 2 || worldman->GetWeather() == 3) {
                return;
            }

            for (i = 0; i < std::ssize(firefly2); i++) {
                firefly2[i]->Move();
                firefly2[i]->Draw();
            }
        }
        else {
            if (saveData->eventFlag[314] & 0x4000000000000000L) {
                return;
            }

            for (i = 0; i < std::ssize(firefly); i++) {
                firefly[i]->Move();
                firefly[i]->Draw();
            }
        }
    }
}

void WORLD::Draw()
{
    static float u = 0.0f;
    static float v = 0.0f;
    int i;
    sceVu0FMATRIX m;

    sceVu0FVECTOR pos = { 24000.0f, 24000.0f, 100.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR tmp;
    sceVu0FVECTOR ppos;
    sceVu0FVECTOR scale;
    ccMaterial* mat;
    ccObj* obj;
    if (!snowfirst) {
        snowfirst = 1;
        if (worldman->GetWeather() == 4 || worldman->GetWeather() == 5) {
            PcFixedDtScope fixed;
            for (i = 0; i < 10; i++) {
                DrawSnow();
            }
        }
    }

    if (!game->inBattle) {
        DrawMiniMap();
    }

    worldman->dof2->MakePacket(&sysLayer);
    worldman->dof->MakePacket(&sysLayer);

    worldman->SetActiveLayer(6);
    if (mirageWall) {
        sceVu0CopyVector(ppos, plw.pw->pos);
        ppos[2] = 0.0f;
        pos[0] = 0.0f;
        pos[1] = -6000.0f;
        if (worldman->GetFieldType() == 0 || worldman->GetFieldType() == 1) {
            pos[1] = -3000.0f;
        }
        pos[2] = 0.0f;
        pos[3] = 1.0f;

        if (checkCameraType() == 1) {
            cameraGetRot2(rot, 1);
        }
        else {
            cameraGetRot(rot, checkCameraID());
        }
        rot[0] = 0.0f;
        rot[1] = 0.0f;

        scale[0] = 1.3f;
        scale[1] = 1.0f;
        scale[2] = 1.0f;

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, rot);
        sceVu0ApplyMatrix(pos, m, pos);
        sceVu0AddVector(pos, ppos, pos);
        pos[3] = 1.0f;

        ccTransPosW2P(tmp, pos);
        ccTransPosP2W(pos, tmp);
        mirageWall->SetMatrix_PosRotXYZScale(pos, rot, scale);
        mirageWall->AnimateForward();
        mirageWall->SetLocalTp(0.7f);
        waterUVModifi((ccObj*)mirageWall->GetSubstAdrsF("OBJ_sfzair00", false));
        mirageWall->Draw();
    }

    if (waterSurface2) {
        mat = (ccMaterial*)effccs->GetSubstAdrsF("MAT_sfzwat1_1", 0);
        mat->u = Ftoi12(u) - mat->chunk->cropU;

        obj = (ccObj*)waterSurface3->GetSubstAdrsF("OBJ_water00", false);
        SetUVOf(obj, 0.0f, v, 1);

        worldman->SetActiveLayer(1);

        waterSurface2->GetWorldPos(pos);
        ccTransPosW2P(tmp, pos);
        ccTransPosP2W(pos, tmp);
        waterSurface->SetTransMatrix(pos);
        waterSurface->AnimateForward();
        waterSurface->Draw();

        waterSurface3->SetTransMatrix(pos);
        waterSurface3->AnimateForward();
        waterSurface3->Draw();

        worldman->SetActiveLayer(6);

        waterSurface2->SetTransMatrix(pos);
        waterSurface2->AnimateForward();
        waterUVModifi((ccObj*)waterSurface2->GetSubstAdrsF("OBJ_water00", false));
        waterSurface2->Draw();

        u += 0.005f * PC_DtScale();
        v += 0.005f * PC_DtScale();
        if (v > 1.0f) {
            u = PC_WrapUV(u);
            v = PC_WrapUV(v);
        }
    }

    worldman->refLayer->MakePacketDrawBuffTrans(texChunk);

    worldman->SetActiveLayer(1);

    objTexGrp->LockBlt();
    DrawObject();
    objTexGrp->UnlockBlt();
    objTexGrp->MakePacketLoadData(ccLayer::active);

    worldman->SetActiveLayer(2);

    objTexGrp2->LockBlt();
    for (i = 0; i < KeyObjNum; i++) {
        if (fobj2[i]->type == 0 || fobj2[i]->type == 1) {
            fobj2[i]->Draw();
        }
    }
    objTexGrp2->UnlockBlt();
    objTexGrp2->MakePacketLoadData(ccLayer::active);

    worldman->SetActiveLayer(4);

    floorTexGrp->LockBlt();
    DrawMesh();
    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);

    worldman->SetActiveLayer(3);

    DrawEffect();

    worldman->SetActiveLayer(5);

    if (tobj) {
        tobj->Move();
        tobj->Draw();
    }

    if (bird) {
        bird->Move();
        bird->Draw();
    }

    worldman->SetActiveLayer(3);

    if (worldman->CheckLensFlare()) {
        const char* dmynameP[7] = { "DMY_sfp7lig_1point", "DMY_sfp7lig_2point", "DMY_sfp7lig_3point", "DMY_sfp7lig_4point",
                              "DMY_sfp7lig_5point", "DMY_sfp7lig_6point", "DMY_sfp7lig_7point" };

        const char* dmynameK[7] = { "DMY_sfklig_1point", "DMY_sfklig_2point", "DMY_sfklig_3point", "DMY_sfklig_4point",
                              "DMY_sfklig_5point", "DMY_sfklig_6point", "DMY_sfklig_7point" };

        const char* dmynameG[7] = { "DMY_sfglig_1point", "DMY_sfglig_2point", "DMY_sfglig_3point", "DMY_sfglig_4point",
                              "DMY_sfglig_5point", "DMY_sfglig_6point", "DMY_sfglig_7point" };

        const char* dmynameH[7] = { "DMY_sfhlig_1point", "DMY_sfhlig_2point", "DMY_sfhlig_3point", "DMY_sfhlig_4point",
                              "DMY_sfhlig_5point", "DMY_sfhlig_6point", "DMY_sfhlig_7point" };

        const char* dmynameA[4] = { "DMY_sfalig_1point", "DMY_sfalig_2point", "DMY_sfalig_3point", "DMY_sfalig_4point" };

        const char* dmynameB[4] = { "DMY_sfblig_1point", "DMY_sfblig_2point", "DMY_sfblig_3point", "DMY_sfblig_4point" };

        const char* dmynameC[4] = { "DMY_sfclig_1point", "DMY_sfclig_2point", "DMY_sfclig_3point", "DMY_sfclig_4point" };

        const char* dmynameD[4] = { "DMY_sfdlig_1point", "DMY_sfdlig_2point", "DMY_sfdlig_3point", "DMY_sfdlig_4point" };

        const char* dmynameI[7] = { "DMY_sfilig_1point", "DMY_sfilig_2point", "DMY_sfilig_3point", "DMY_sfilig_4point",
                              "DMY_sfilig_5point", "DMY_sfilig_6point", "DMY_sfilig_7point" };

        const char* dmynameM[7] = { "DMY_sfmlig_1point", "DMY_sfmlig_2point", "DMY_sfmlig_3point", "DMY_sfmlig_4point",
                              "DMY_sfmlig_5point", "DMY_sfmlig_6point", "DMY_sfmlig_7point" };

        switch (fieldType) {
        case 0:

            lensflare->Draw(bgccs, dmynameA[bgNum], 1);
            break;
        case 1:

            lensflare->Draw(bgccs, dmynameB[bgNum], 1);
            break;
        case 2:

            lensflare->Draw(bgccs, dmynameC[bgNum], 1);
            break;
        case 3:

            lensflare->Draw(bgccs, dmynameD[bgNum], 1);
            break;
        case 5:

            lensflare->Draw(bgccs, dmynameG[bgNum], 1);
            break;
        case 6:

            lensflare->Draw(bgccs, dmynameH[bgNum], 1);
            break;
        case 7:

            lensflare->Draw(bgccs, dmynameI[bgNum], 1);
            break;
        case 8:

            lensflare->Draw(bgccs, dmynameK[bgNum], 1);
            break;
        case 9:

            lensflare->Draw(bgccs, dmynameM[bgNum], 1);
            break;
        case 10:

            lensflare->Draw(bgccs, dmynameP[bgNum], 1);
            break;
        }
    }

    switch (fieldType) {
    case 0:
        // Draws nothing: its timer, rolls, smoke and sound are a tick's.
        if (PC_IsFixedTick()) {
            DrawSteam(1);
        }
        break;
    }

    DrawBG();

    worldman->SetActiveLayer(0);
}

void WORLD::SetCenter(float x, float y)
{
    int i, j;
    ofs_x = x;
    ofs_y = y;

    field->mx = x / FIELD::kQuadUnits;
    field->my = y / FIELD::kQuadUnits;
    for (i = 0; i < chip.Width(); i++) {
        for (j = 0; j < chip.Height(); j++) {
            chip[i][j]->RelocateMesh(i, j);
        }
    }
}

void WORLD::AddCenter(float x, float y)
{
    int skip;

    skip = 0;
    ofs_x += x;
    ofs_y += y;

    field->flagx = skip;
    field->flagy = skip;

    if (!(ofs_x <= field->maxx)) {
        ofs_x += field->minx - field->maxx;
    }
    else if (ofs_x < field->minx) {
        ofs_x += field->maxx - field->minx;
    }

    if (!(ofs_y <= field->maxy)) {
        ofs_y += field->miny - field->maxy;
    }
    else if (ofs_y < field->miny) {
        ofs_y += field->maxy - field->miny;
    }
}

#ifdef PC_PORT
extern "C" void ps2_log(const char* fmt, ...);
#endif

// Returns -500 over a blocked cell
float WORLD::GetHeight(float xpos, float ypos)
{
    float x;
    float y;
    float xofs;
    float yofs;
    int mx;
    int my;

    x = xpos;
    y = ypos;

    mx = x / FIELD::kQuadUnits;
    my = y / FIELD::kQuadUnits;

#ifdef PC_PORT
    // WrapChip wraps one field's width: a position further out (or NaN, read as INT_MIN) indexes
    // far outside the grid, which the PS2's fixed array read as garbage and a host can't
    if (!(x == x && y == y) || static_cast<unsigned>(field->WrapChip(mx / 2)) >= static_cast<unsigned>(field->chips)
        || static_cast<unsigned>(field->WrapChip(my / 2)) >= static_cast<unsigned>(field->chips)) {
        static int logged;
        if (logged++ < 4) {
            ps2_log("[world] GetHeight outside the field: %g, %g (%d chips)", x, y, field->chips);
        }
        return -500.0f;
    }
#endif
    if (field->check3[field->WrapChip(mx / 2)][field->WrapChip(my / 2)] == 1) {
        return -500.0f;
    }

    xofs = fmod(x, FIELD::kQuadUnits);
    yofs = fmod(y, FIELD::kQuadUnits);

    sceVu0FVECTOR v[6] = {
        { 0.0f, FIELD::kQuadUnits, 0.0f, 1.0f },
        { 0.0f, 0.0f, 0.0f, 1.0f },
        { FIELD::kQuadUnits, FIELD::kQuadUnits, 0.0f, 1.0f },
        { FIELD::kQuadUnits, 0.0f, 0.0f, 1.0f },
        { FIELD::kQuadUnits, FIELD::kQuadUnits, 0.0f, 1.0f },
        { 0.0f, 0.0f, 0.0f, 1.0f },
    };
    sceVu0FVECTOR ls;
    sceVu0FVECTOR le;
    sceVu0FVECTOR ln;
    sceVu0FVECTOR n;
    float r;
    float x1;
    float y1;
    float z1;
    float x2;
    float y2;
    float z2;
    float x3;
    float y3;
    float z3;
    v[0][2] = field->GetHeight(mx, my + 1);
    v[1][2] = field->GetHeight(mx, my);
    v[2][2] = field->GetHeight(mx + 1, my + 1);

    v[3][2] = field->GetHeight(mx + 1, my);
    v[4][2] = field->GetHeight(mx + 1, my + 1);
    v[5][2] = field->GetHeight(mx, my);

    ls[0] = xofs;
    ls[1] = yofs;
    ls[2] = 2500.0f;

    le[0] = xofs;
    le[1] = yofs;
    le[2] = -1200.0f;

    x1 = v[0][0];
    y1 = v[0][1];
    z1 = v[0][2];
    x2 = v[1][0];
    y2 = v[1][1];
    z2 = v[1][2];
    x3 = v[2][0];
    y3 = v[2][1];
    z3 = v[2][2];
    ln[0] = (y2 - y1) * (z3 - z2) - (z2 - z1) * (y3 - y2);
    ln[1] = (z2 - z1) * (x3 - x2) - (x2 - x1) * (z3 - z2);
    ln[2] = (x2 - x1) * (y3 - y2) - (y2 - y1) * (x3 - x2);
    sceVu0Normalize(n, ln);
    r = collisionLP(ls, le, v[0], v[1], v[2], n);
    if (r != -1.0f) {
        return le[2];
    }
    ls[0] = xofs;
    ls[1] = yofs;
    ls[2] = 2500.0f;
    le[0] = xofs;
    le[1] = yofs;
    le[2] = -1200.0f;

    x1 = v[3][0];
    y1 = v[3][1];
    z1 = v[3][2];
    x2 = v[4][0];
    y2 = v[4][1];
    z2 = v[4][2];
    x3 = v[5][0];
    y3 = v[5][1];
    z3 = v[5][2];
    ln[0] = (y2 - y1) * (z3 - z2) - (z2 - z1) * (y3 - y2);
    ln[1] = (z2 - z1) * (x3 - x2) - (x2 - x1) * (z3 - z2);
    ln[2] = (x2 - x1) * (y3 - y2) - (y2 - y1) * (x3 - x2);
    sceVu0Normalize(n, ln);
    r = collisionLP(ls, le, v[3], v[4], v[5], n);
    if (r != -1.0f) {
        return le[2];
    }

    return -1.0f;
}

void WORLD::SetFood()
{
    ccEntryParam param;
    if (water != 0) {
        ccEntryParamClear(&param);

        sceVu0CopyVector(param.pos, fobj2[water]->wp);
        param.pos[2] = 0.0f;

        param.type = 1;
        param.id = 20;
        param.area = 1;
        param.entRoot = -1;
        param.areaNum = game->field;
        param.land = 0;

        g_entCtrl->entryObject(&param);
    }

    constexpr std::size_t kFoodPointsMax = 4; // retail: result.num < 4
    ccSubstSearchResult points;
    imoq::Vector<unsigned char> used;
    auto placeFood = [&](auto* object) {
        if (!object) {
            return;
        }
        points.entries.clear();
        if (object->anm) {
            object->anm->GetSubstAdrs("OBJ_xgfood0a*", &points);
        }
        else {
            object->clump->GetObjAdrsF("OBJ_xgfood0a*", 0, &points);
        }
        // Retail placed food only on objects with one to three points (its three-slot table);
        // larger ones get none, and draw nothing, so the random sequence stays retail's
        const auto count = points.entries.size();
        if (count == 0 || count >= kFoodPointsMax) {
            return;
        }
        used.clear();
        used.resize(count);
        for (auto remaining = fieldrand(count) + 1; remaining; --remaining) {
            // Retail's draw: k is unsigned, so ccRand()'s 32-bit value is taken unsigned before the
            // remainder (never negative)
            unsigned int k;
            do {
                k = static_cast<unsigned int>(ccRand()) % static_cast<unsigned int>(count);
            } while (used[k]);
            used[k] = 1;
            sceVu0FVECTOR pos;
            static_cast<ccCoord*>(points.entries[k].adrs)->GetWorldPos(pos);
            sceVu0AddVector(pos, pos, object->wp);
            pos[3] = 1.0f;
            ccEntryParamClear(&param);
            sceVu0CopyVector(param.pos, pos);
            param.type = 1;
            param.id = worldman->GetFood();
            param.area = 1;
            param.entRoot = -1;
            param.areaNum = game->field;
            param.land = 0;
            g_entCtrl->entryObject(&param);
        }
    };

    for (int i = 0; i < KeyObjNum; ++i) {
        placeFood(fobj2[i]);
    }
    // Preserve the retail traversal order so existing fields keep their random sequence.
    for (int j = 0; j < fobj.Height(); ++j) {
        for (int i = 0; i < fobj.Width(); ++i) {
            placeFood(fobj[i][j]);
        }
    }
}

void WORLD::SetSpecialObj()
{
    int i;
    int j;
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR in0;
    sceVu0FVECTOR in1;
    ccEntryParam param;

    worldman->GetDungeonMarkerPoint(in0, in1);
    ccEntryParamClear(&param);
    sceVu0CopyVector(param.pos, in0);
    param.type = 1;
    param.id = 0x15;
    param.area = 1;
    param.entRoot = -1;
    param.areaNum = game->field;
    param.land = 0;
    switch (worldman->eventAreaNumber) {
    case 0x1C:
    case 0x27:
    case 0x28:
    case 0x29:
    case 0x2A:
    case 0x35:
    case 0x36:
    case 0x37:
    case 0x38:
    case 0x39:
    case 0x4E:
    case 0x4F:
    case 0x50:
    case 0x51:
    case 0x52:
    case 0x6D:
    case 0x6E:
    case 0x6F:
    case 0x70:
    case 0x71:
        break;
    default:
        g_entCtrl->entryObject(&param);
        sceVu0CopyVector(param.pos, in1);
        g_entCtrl->entryObject(&param);
        break;
    }

    for (i = 0; i < KeyObjNum; i++) {
        result.entries.clear();
        if (fobj2[i]->anm) {
            fobj2[i]->anm->GetSubstAdrs("OBJ_xgsymb*", &result);
        }
        else {
            fobj2[i]->clump->GetObjAdrsF("OBJ_xgsymb*", 0, &result);
        }

        if (result.entries.size() && fieldrand(100) > 40) {
            coord = (ccCoord*)result.entries[fieldrand(result.entries.size())].adrs;
                coord->GetWorldPos(pos);
                sceVu0AddVector(pos, pos, fobj2[i]->wp);
                pos[3] = 1.0f;
                ccEntryParamClear(&param);
                sceVu0CopyVector(param.pos, pos);
                param.type = 1;
                param.id = 0x12;
                param.area = 1;
                param.entRoot = -1;
                param.areaNum = game->field;
                param.land = 0;
                g_entCtrl->entryObject(&param);
            }
        }

    for (j = 0; j < fobj.Height(); j++) {
        for (i = 0; i < fobj.Width(); i++) {
            result.entries.clear();
            if (fobj[i][j]) {
                if (fobj[i][j]->anm) {
                    fobj[i][j]->anm->GetSubstAdrs("OBJ_xgsymb*", &result);
                }

                if (result.entries.size() && fieldrand(100) > 40) {
                    coord = (ccCoord*)result.entries[fieldrand(result.entries.size())].adrs;
                        coord->GetWorldPos(pos);
                        sceVu0AddVector(pos, pos, fobj[i][j]->wp);
                        pos[3] = 1.0f;
                        ccEntryParamClear(&param);
                        sceVu0CopyVector(param.pos, pos);
                        param.type = 1;
                        param.id = 0x12;
                        param.area = 1;
                        param.entRoot = -1;
                        param.areaNum = game->field;
                        param.land = 0;
                        g_entCtrl->entryObject(&param);
                    }
                }
            }
        }

    if (worldman->GetFieldType() == 7) {
        for (j = 0; j < fobj.Height(); j++) {
            for (i = 0; i < fobj.Width(); i++) {
                if (fobj[i][j]) {
                    result.entries.clear();
                    if (fobj[i][j]->anm) {
                        fobj[i][j]->anm->GetSubstAdrs("OBJ_roc1fire", &result);
                    }

                    if (!result.entries.empty()) {
                        coord = (ccCoord*)result.entries[0].adrs;
                        coord->GetWorldPos(pos);
                        if (fireNum < std::ssize(firePos)) {
                        sceVu0AddVector(firePos[fireNum], pos, fobj[i][j]->wp);
                        firePos[fireNum][3] = 1.0f;
                        fireNum++;
                    }
                    }

                    result.entries.clear();
                    if (fobj[i][j]->anm) {
                        fobj[i][j]->anm->GetSubstAdrs("OBJ_roc3fire", &result);
                    }

                    if (!result.entries.empty()) {
                        coord = (ccCoord*)result.entries[0].adrs;
                        coord->GetWorldPos(pos);
                        if (fireNum < std::ssize(firePos)) {
                        sceVu0AddVector(firePos[fireNum], pos, fobj[i][j]->wp);
                        firePos[fireNum][3] = 1.0f;
                        fireNum++;
                    }
                }
            }
        }
    }
}
}

// Chosen magic portal position, kept to space later portals apart
struct alignas(16) PortalCandidate {
    sceVu0FVECTOR pos;
};

void WORLD::SetMagicCircle()
{
    int i;
    int j;
    int k;
    int l;
    int m;
    int w;
    int h;
    int cnt;
    ccEntryParam param;
    int cNum;
    int circleNum;
    float dist;
    // One portal candidate per 10x10-chip sector: 16 on a retail-size field
    constexpr int kSectorChips = 10;
    const int sectorsPerSide = field->chips / kSectorChips;
    const int sectors = sectorsPerSide * sectorsPerSide;
    imoq::Vector<int> circle(sectors, 0);
    imoq::Vector<PortalCandidate> pos(sectors);

    cNum = 0;
    circleNum = sectors * 3 / 4;

    // A quarter, half or three quarters of the sectors get a portal
    switch (worldman->wordparam->circleOfs) {
    case 0:
        circleNum = sectors / 4;
        break;
    case 1:
        circleNum = sectors / 2;
        break;
    case 2:
        circleNum = sectors * 3 / 4;
        break;
    case 3:
        return;
    }

    for (i = 0; i < circleNum; i++) {
        do {
            h = sectors;
            w = fieldrand(h);
        } while (circle[w] == 1);
        circle[w] = 1;
    }

    if (game->field != 0) {
        for (i = 0; i < std::ssize(circle); i++) {
            circle[i] = 1;
        }
    }

    for (j = 0; j < sectorsPerSide * kSectorChips; j += kSectorChips) {
        for (i = 0; i < sectorsPerSide * kSectorChips; i += kSectorChips) {
            do {
                cnt = 0;
                k = fieldrand(kSectorChips);
                l = fieldrand(kSectorChips);
                if (field->check[i + k][j + l] == 0) {
                    ccEntryParamClear(&param);
                    field->CalcWorldMeshPosition(param.pos, i + k, j + l);
                    param.pos[2] = GetHeight(param.pos[0], param.pos[1]);
                    dist = ccGetDist(worldman->fieldStartPos, param.pos);
                    for (m = 0; m < cNum; m++) {
                        if (ccGetDist(pos[m].pos, param.pos) < 6000.0f) {
                            dist = 4000.0f;
                        }
                    }

                    if (dist > 3500.0f) {
                        sceVu0CopyVector(pos[cNum].pos, param.pos);
                        if (worldman->eventAreaNumber != 14) {
                            if (circle[cNum]) {
                                param.type = 1;
                                param.id = 15;
                                param.area = 1;
                                param.entRoot = -1;
                                param.areaNum = game->field;
                                param.x = param.pos[0] / FIELD::kQuadUnits;
                                param.y = param.pos[1] / FIELD::kQuadUnits;
                                g_entCtrl->entryObject(&param);
                            }
                            else {
                                param.type = 0;
                                param.id = -1;
                                param.area = 1;
                                param.entRoot = -1;
                                param.areaNum = game->field;
                                g_entCtrl->entryObject(&param);
                            }
                        }

                        cNum++;
                        if (cNum == sectors) {
                            return;
                        }
                        break;
                    }
                }
                else {
                    cnt++;
                }
            } while (cnt != 100);
        }
    }
}

void WORLD::SetCover()
{
    int i;
    int j;
    FCOVER* fc;
    float xpos;
    float ypos;
    int x = 0;
    int y = 0;
    int t;
    float z;

    for (i = 0; i < field->chips; i++) {
        for (j = 0; j < field->chips; j++) {
            if (field->check2[i][j] != 1 && field->check3[i][j] == 0) {
                t = fieldrand(4);
                xpos = FIELD::kChipUnits * i;
                ypos = FIELD::kChipUnits * j;
                switch (t) {
                case 0:
                    x = y = 0;
                    xpos -= 300.0f;
                    ypos -= 300.0f;
                    break;
                case 1:
                    x = 1;
                    y = 0;
                    xpos += 300.0f;
                    ypos -= 300.0f;
                    break;
                case 2:
                    x = 0;
                    y = 1;
                    xpos -= 300.0f;
                    ypos += 300.0f;
                    break;
                case 3:
                    x = 1;
                    y = 1;
                    xpos += 300.0f;
                    ypos += 300.0f;
                    break;
                }

                z = GetHeight(xpos, ypos);
                fc = new FCOVER;
                fc->SetPosition(i, j, t, field, ccs, SmallMeshName[fieldType].p[fieldrand(SmallMeshName[fieldType].num)], z);
                fcover[i][j] = fc;
                field->SetSmallMESH(i * 2 + 1 + x, j * 2 + 1 + y, fcover[i][j]->model);
            }
        }
    }
}

void WORLD::SetDungeonEnter(int index, FOBJECT_TABLE* tbl)
{
    FOBJECT2* fp;
    int i;
    int x;
    int y;
    sceVu0FVECTOR dpos;
    float dist;

    for (i = 0; i < 1; i++) {
        for (;;) {
            x = fieldrand(field->chips - tbl->p->w);
            y = fieldrand(field->chips - tbl->p->h);
            if (field->CheckMount(x, y, x + tbl->p->w, y + tbl->p->h)) {
                continue;
            }
            if (field->CheckArea(x, y, x + tbl->p->w, y + tbl->p->h)) {
                continue;
            }

            if (game->field) {
                dpos[0] = FIELD::kChipUnits * x + FIELD::kChipUnits * tbl->p->w / 2.0f;
                dpos[1] = FIELD::kChipUnits * y + FIELD::kChipUnits * tbl->p->h / 2.0f;
                dpos[2] = 0.0f;
                dpos[3] = 0.0f;
                dist = ccGetDist(worldman->fieldStartPos, dpos);
                if (worldman->eventAreaNumber != 14) {
                    if (dist < 8000.0f) {
                        continue;
                    }
                }
                else if (!(dist < 8000.0f)) {
                    continue;
                }
            }
            break;
        }

        if (tbl->p->flat & 2) {
            field->Flat(x, y, tbl->p->w * 3, tbl->p->h * 3);
            field->Hide(x, y, tbl->p->w, tbl->p->h);
        }

        fp = new FOBJECT2;
        fp->type = 0;
        fp->SetPosition2(x, y, tbl->p->w, tbl->p->h, field, ccs, tbl->p->clumpname, tbl->p->anmname);
        fp->wp[2] = 0.0f;
        dx[index] = fp->mx;
        dy[index] = fp->my;
        worldman->dungeonPos[i][0] = fp->wp[0];
        worldman->dungeonPos[i][1] = fp->wp[1];
        worldman->dungeonPos[i][2] = 0.0f;
        sceVu0FVECTOR in0 = { 0.0f, 0.0f, 0.0f, 0.0f };
        sceVu0FVECTOR in1 = { 0.0f, 0.0f, 0.0f, 0.0f };
        ccDummyPosRotChunk* dmy;

        dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_inpoint0", 0);
        sceVu0AddVector(in0, in0, dmy->pos);
        sceVu0AddVector(in0, in0, fp->wp);
        dmy = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF("DMY_inpoint1", 0);
        sceVu0AddVector(in1, in1, dmy->pos);
        sceVu0AddVector(in1, in1, fp->wp);
        worldman->SetDungeonMarkerPoint(in0, in1);
        fp->HitEnable();
        fobj2.push_back(fp);
        KeyObjNum++;
    }
}

void WORLD::SetKeyObject(FOBJECT_TABLE* tbl, int loop)
{
    FOBJECT2* fp;
    int i;
    int x;
    int y;
    int cnt;
    int idx;
    FOBJECT_INFO_TABLE* ptr;
    cnt = 0;

    for (i = 0; i < loop; i++) {
        ptr = tbl->p;

        idx = fieldrand(tbl->num);
        ptr += idx;
        while (1) {
            x = fieldrand(field->chips - ptr->w);
            y = fieldrand(field->chips - ptr->h);

            if ((ptr->flat & 2) || (ptr->flat & 4)) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (ptr->flat & 8) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckAreaHeight(x, y, ptr->w, ptr->h)
                    && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (!field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                break;
            }

            cnt++;
            if (cnt == 300) {
                return;
            }
        }

        if (ptr->flat & 2) {
            field->Flat(x, y, ptr->w * 3, ptr->h * 3);
            field->Hide(x, y, ptr->w, ptr->h);
        }

        fp = new FOBJECT2;
        fp->type = 1;
        fp->idx = idx;
        fp->SetPosition2(x, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = GetHeight(fp->wp[0], fp->wp[1]);

        if (ptr->flat & 2) {
            fp->wp[2] = 0.0f;
        }

        fobj2.push_back(fp);
        KeyObjNum++;
    }
}

void WORLD::SetSubObject(FOBJECT_TABLE* tbl, int loop)
{
    FOBJECT2* fp;
    int i;
    int x;
    int y;
    int cnt;
    int idx;
    FOBJECT_INFO_TABLE* ptr;
    cnt = 0;

    for (i = 0; i < loop; i++) {
        ptr = tbl->p;

        idx = fieldrand(tbl->num);
        ptr += idx;
        while (1) {
            x = fieldrand(field->chips - ptr->w);
            y = fieldrand(field->chips - ptr->h);

            if ((ptr->flat & 2) || (ptr->flat & 4)) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (ptr->flat & 8) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckAreaHeight(x, y, ptr->w, ptr->h)
                    && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (!field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                break;
            }

            cnt++;
            if (cnt == 300) {
                return;
            }
        }
        if ((ptr->flat & 2) || (ptr->flat & 4)) {
            field->Hide(x, y, ptr->w, ptr->h);
            field->Flat(x, y, ptr->w * 3, ptr->h * 3);
        }
        fp = new FOBJECT2;
        fp->type = 2;
        fp->idx = idx;
        fp->SetPosition2(x, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = GetHeight(fp->wp[0], fp->wp[1]);

        if ((ptr->flat & 2) || (ptr->flat & 4)) {
            fp->wp[2] = 0.0f;
        }

        fobj2.push_back(fp);

        KeyObjNum++;
    }
}

void WORLD::SetLake(FOBJECT_TABLE* tbl)
{
    FOBJECT2* fp;
    int i;
    int j;
    int x;
    int y;
    int idx;
    FOBJECT_INFO_TABLE* ptr;
    ptr = tbl->p;

    idx = fieldrand(tbl->num);
    ptr += idx;
    do {
        x = fieldrand(field->chips - 3);
        y = fieldrand(field->chips - 3);
    } while (field->CheckMount(x, y, x + 3, y + 3) || field->CheckArea(x, y, x + 3, y + 3));

    field->Hide(x + 1, y + 1, 1, 1);
    field->Flat(x, y, 9, 9);

    for (j = y; j < y + 3; j++) {
        for (i = x; i < x + 3; i++) {
            field->check[i][j] = 1;
        }
    }

    fp = new FOBJECT2;
    fp->type = 7;
    fp->idx = idx;
    fp->SetPosition2(x + 1, y + 1, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
    fp->wp[2] = GetHeight(fp->wp[0], fp->wp[1]);

    fp->wp[2] = 0.0f;

    fobj2.push_back(fp);

    water = KeyObjNum;
    waterSurface = new ccAnm;
    waterSurface->SetAnm((ccAnmChunk*)effccs->GetChunkAdrsF("ANM_sfwat1_1a", 0), 0);
    waterSurface->SetTransMatrix(fp->wp);
    waterSurface2 = new ccAnm;
    waterSurface2->SetAnm((ccAnmChunk*)effccs->GetChunkAdrsF("ANM_sfwat1_1a", 0), 0);
    waterSurface2->SetTransMatrix(fp->wp);
    waterSurface3 = new ccAnm;
    waterSurface3->SetAnm((ccAnmChunk*)effccs->GetChunkAdrsF("ANM_sfwat1_1a", 0), 0);
    waterSurface3->SetTransMatrix(fp->wp);

    waterSurface->SetFogSw(0);
    waterSurface2->SetFogSw(0);
    waterSurface3->SetFogSw(0);

    KeyObjNum++;
}

void WORLD::SetBaseObject(FOBJECT_TABLE* tbl, int loop)
{
    FOBJECT* fp;
    int i;
    int x;
    int y;
    int cnt;
    int idx;
    FOBJECT_INFO_TABLE* ptr;
    cnt = 0;

    for (i = 0; i < loop; i++) {
        ptr = tbl->p;
        idx = fieldrand(tbl->num);
        ptr += idx;
        while (1) {
            x = fieldrand(field->chips - ptr->w);
            y = fieldrand(field->chips - ptr->h);

            if ((ptr->flat & 2) || (ptr->flat & 4)) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (ptr->flat & 8) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckAreaHeight(x, y, ptr->w, ptr->h)
                    && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (!field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                break;
            }

            cnt++;
            if (cnt == 300) {
                return;
            }
        }

        if (ptr->flat & 2) {
            field->Flat(x, y, ptr->w * 3, ptr->h * 3);
            field->Hide(x, y, ptr->w, ptr->h);
        }

        fp = new FOBJECT;
        fp->type = 3;
        fp->idx = idx;
        fp->SetPosition2(x, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = GetHeight(fp->wp[0], fp->wp[1]);

        if (ptr->flat & 2) {
            fp->wp[2] = 0.0f;
        }

        fobj[x][y] = fp;
    }
}

void WORLD::SetTreeObject(FOBJECT_TABLE* tbl, int loop)
{
    FOBJECT* fp;
    int i;
    int x;
    int y;
    int cnt;
    int idx;
    FOBJECT_INFO_TABLE* ptr;
    cnt = 0;

    for (i = 0; i < loop; i++) {
        ptr = tbl->p;
        idx = fieldrand(tbl->num);
        ptr += idx;
        while (1) {
            x = fieldrand(field->chips - ptr->w);
            y = fieldrand(field->chips - ptr->h);

            if ((ptr->flat & 2) || (ptr->flat & 4)) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (ptr->flat & 8) {
                if (!field->CheckMount(x, y, x + ptr->w, y + ptr->h) && !field->CheckAreaHeight(x, y, ptr->w, ptr->h)
                    && !field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                    break;
                }
            }
            else if (!field->CheckArea(x, y, x + ptr->w, y + ptr->h)) {
                break;
            }

            cnt++;
            if (cnt == 300) {
                return;
            }
        }

        if (ptr->flat & 2) {
            field->Flat(x, y, ptr->w * 3, ptr->h * 3);
            field->Hide(x, y, ptr->w, ptr->h);
        }

        fp = new FOBJECT;
        fp->type = 4;
        fp->idx = idx;
        fp->SetPosition2(x, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = GetHeight(fp->wp[0], fp->wp[1]);

        if (ptr->flat & 2) {
            fp->wp[2] = 0.0f;
        }

        fobj[x][y] = fp;
    }
}

void WORLD::SetTreeObject_B(FOBJECT_TABLE* tbl, int loop)
{
    FOBJECT* fp;
    int i;
    int j;
    int x;
    int y;
    int cnt;
    int len;
    FOBJECT_INFO_TABLE* ptr;
    cnt = 0;

    for (i = 0; i < loop; i++) {
        len = fieldrand(3) + 3;
        while (1) {
            x = fieldrand(field->chips - len);
            y = fieldrand(field->chips - 1);
            if (!field->CheckMount(x, y, x + len, y + 1) && !field->CheckArea(x, y, x + len, y + 1)) {
                break;
            }

            cnt++;
            if (cnt == 300) {
                return;
            }
        }

        field->Flat(x, y, len * 3, 3);
        field->Hide(x, y, len, 1);

        fp = new FOBJECT;
        fp->type = 4;
        fp->idx = fieldrand(2);
        ptr = tbl->p;
        ptr += fp->idx;
        fp->SetPosition2(x, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = 0.0f;
        fobj[x][y] = fp;

        for (j = 0; j < len - 2; j++) {
            fp = new FOBJECT;
            fp->type = 4;
            fp->idx = fieldrand(2) + 2;
            ptr = tbl->p;
            ptr += fp->idx;
            fp->SetPosition2(x + j + 1, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
            fp->wp[2] = 0.0f;
            fobj[x + j + 1][y] = fp;
        }

        fp = new FOBJECT;
        fp->type = 4;
        fp->idx = 4;
        ptr = tbl->p;
        ptr += fp->idx;
        fp->SetPosition2(x + len - 1, y, ptr->w, ptr->h, field, ccs, ptr->clumpname, ptr->anmname);
        fp->wp[2] = 0.0f;
        fobj[x + len - 1][y] = fp;
    }
}

void WORLD::SetHackFlag(int f)
{
    isHacked = f;
}

void WORLD::DrawSteam(int flag)
{
    int i;
    int size;
    int cnt;
    sceVu0FVECTOR pos2;
    int x;
    int y;
    static int life = 0;
    static int sleep = 0;
    static int num;
    static sceVu0FVECTOR pos;

    if (!flag) {
        sleep = 0;
        num = 0;
        return;
    }

    if (!sleep) {
        if (!num) {
            x = fieldrand(2000) - 1000;
            y = fieldrand(2000) - 1000;
            pos[0] = x;
            pos[1] = y;
            ccTransPosP2W(pos, pos);
            pos[2] = GetHeight(pos[0], pos[1]) + 20.0f;
            pos[3] = 1.0f;

            ccSeOn3D(0x2B, pos);
        }

        sleep = fieldrand(4) + 3;

        cnt = fieldrand(5) + 2;
        for (i = 0; i < cnt; i++) {
            pos2[0] = fieldrand(50);
            pos2[0] /= 100.0f;
            pos2[1] = fieldrand(50);
            pos2[1] /= 100.0f;
            pos2[2] = fieldrand(10) + 10;
            pos2[3] = 1.0f;
            size = fieldrand(5) + 3;
            life = fieldrand(3) + 1;
            life *= 10;
            effSmoke(pos, pos2, size, life, 0x6D, 0x200, 0x20);
        }

        num++;
        if (num == 8) {
            sleep = fieldrand(6) + 4;
            sleep *= 30;
            num = 0;
        }
    }

    sleep--;
}

void WORLD::ShowMap()
{
    mapFlag = 1;
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/world_registry.inc" // (the asset tools' text and tables)
#endif
