#include <vector>
#include "pc_language.h"
#include "pc_room.h"
#include "pc_vk_render.h"
#include "pc_hud.h"

#include "portability.h"
#include "source/dungeon.h"

#include "source/calc.h"
#include "source/ccnavi.h"
#include "source/ccSaveData.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/fractal.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/sdmng.h"
#include "source/sndlib.h"
#include "source/snow.h"
#include "source/vector.h"
#include "source/water.h"
#include "source/world_man.h"

#include "system/font.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/sysblt.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "cchalt.h"
#include "math.h"
#include "string.h"
#include <iterator>
#include "imoq/text.h"
#include "source/constants.h"

class FOOT {
public:
    /* 0x00 */ int x;
    /* 0x04 */ int y;
    /* 0x08 */ unsigned char direc;
    /* 0x09 */ unsigned char back;
    /* 0x0C */ int live;
    /* 0x10 */ unsigned char size;
    /* 0x11 */ unsigned char exitSize[4];
    /* 0x18 */ int exitNum;
    /* 0x1C */ int nextX[4];
    /* 0x2C */ int nextY[4];
    /* 0x40 */ sceVu0FVECTOR pos;
    /* 0x50 */ int roomNumber;
    /* 0x54 */ unsigned char oldDirec;
    int noRoom; // room index of free layout cells (DUNGEON::NoRoom)

    FOOT(int level, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int noRoom);
    FOOT(int level, int n, int xpos, int ypos, int s, unsigned char d, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int noRoom);
    int Move(int level, int d, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int flag, int);
    unsigned char CheckDirection(int level, std::vector<imoq::Grid<MAP_INFO>>& RealMap);
}; /* size 0x60 */

class BLOCKOBJECT_INFO {
public:
    /* 0x00 */ int lvl;
    /* 0x04 */ int roomNum;
    /* 0x08 */ int prevRoom;
}; /* size 0xC */

static inline void SetCoordMatrix(ccCoord* c, float (*m)[4])
{
    sceVu0CopyMatrix(c->matrix, m);
    c->matCalcSW = 1;
}

static inline ccAnmChunk* AnmChunkOf(ccStream* s, const char* name)
{
    return (ccAnmChunk*)s->GetChunkAdrsF(name, 0);
}

static inline void SetMapStatus(ccMenuCtrl* m, int status)
{
    m->mapStatus = status;
}

static inline float EffectPatternTransparency(ccEff* eff, unsigned short frame)
{
    return eff->transparency * ((float)eff->pat[frame].transparency / 4096.0f);
}

inline ROOMLIGHT::ROOMLIGHT()
{
    use = 0;
    patNum = 0;
    patNum2 = 0;
    eff = 0;
    eff2 = 0;
    light = 0;
}

inline void ROOMLIGHT::Draw()
{
    // The torches' pattern steps on ticks.
    int fixed = PC_IsFixedTick();
    if (eff) {
        eff->Draw(effPos, patNum);
        if (eff2) {
            eff2->Draw(effPos2, patNum2);
            patNum2 += fixed;
            if (patNum2 >= eff2->patNum) {
                patNum2 = 0;
            }
        }

        light->intensity = EffectPatternTransparency(eff, patNum);
        patNum += fixed;
        if (patNum >= eff->patNum) {
            patNum = 0;
        }
    }
}

static inline void SetFarDownStart(ccOmniLight* l, float s)
{
    l->farDownStart = s;
}

static inline void SetFarDown(ccOmniLight* l, float e)
{
    l->farDownEnd = e;
    l->farDownEnd2 = e * e;
}

static inline void AddLight(ccLight* l)
{
    cc3d->lightGrp.AddGrp(l);
}

static inline void OffPrim(ccEff* e, ulong f)
{
    e->prim = e->GetPrim() & ~f;
}

static inline void SetupRoomLightSecondary(ROOMLIGHT* roomlight, ccStream* stream, ccCoord* coord, const char* name, float x, float y, float z)
{
    sceVu0FVECTOR ofs;
    sceVu0FVECTOR p;

    ofs[0] = x;
    ofs[1] = y;
    ofs[2] = z;
    ofs[3] = 0.0f;
    roomlight->eff2 = new ccEff((ccEffChunk*)stream->GetChunkAdrsF(name, 0), 1);
    coord->UpdateLWMatrix();
    sceVu0CopyVector(p, coord->lwMatrix[3]);
    sceVu0ApplyMatrix(roomlight->effPos2, coord->lwMatrix, ofs);
    sceVu0AddVector(roomlight->effPos2, roomlight->effPos2, p);
    roomlight->patNum2 = fieldrand(roomlight->eff2->patNum);
}

static inline void PlayDoorSound(int type, float* pos)
{
    switch (type) {
    case 0:
    case 4:
        ccSeOn3D(45, pos);
        break;
    case 1:
    case 5:
        ccSeOn3D(46, pos);
        break;
    case 2:
    case 6:
        ccSeOn3D(47, pos);
        break;
    case 3:
    case 7:
        ccSeOn3D(51, pos);
        break;
    case 8:
    case 9:
        ccSeOn3D(48, pos);
        break;
    }
}

static inline void DisableObjectHit(ccObj* obj)
{
    if (obj->model) {
        if (obj->model->hit) {
            obj->model->hit->HitDisable();
        }
    }
}

static inline void ChangeDungeonAnmClut(DUNGEON* dungeon, ccAnm* anm)
{
    int i;

    if (dungeon->type != 8 && dungeon->type != 9) {
        for (i = 0; i < std::ssize(dungeon->clut0); i++) {
            if (!dungeon->clut0[i]) {
                break;
            }

            anm->ChangeClut(dungeon->clut1[i], dungeon->clut0[i]);
        }
    }
}

static inline void StoreGimmickPosition(DUNGEON* d, float* pos, float* dirc, int room, int type)
{
    int i;

    for (i = 0; i < std::ssize(d->gimPos); i++) {
        if (d->gimPos[i].type == -1) {
            break;
        }
    }
    if (i == std::ssize(d->gimPos)) {
        d->gimPos.push_back({}); // retail wrote past a full table here
    }

    sceVu0CopyVector(d->gimPos[i].pos, pos);
    sceVu0CopyVector(d->gimPos[i].dirc, dirc);
    d->gimPos[i].floor = d->level;
    d->gimPos[i].room = room;
    d->gimPos[i].type = type;
}

// Rotation of m about Z
static inline void MatrixZDirection(float* dirc, float m[4][4])
{
    sceVu0FVECTOR v;
    sceVu0FMATRIX tmp;
    float z;

    sceVu0CopyMatrix(tmp, m);
    ZeroVector(v);
    v[0] = 1.0f;
    sceVu0ApplyMatrix(v, tmp, v);
    z = atan2f(v[1], v[0]);
    dirc[0] = 0.0f;
    dirc[1] = 0.0f;
    dirc[2] = z;
    dirc[3] = 0.0f;
}

static inline int TakeGimmickPosition(DUNGEON* d, int type)
{
    int i;

    for (i = 0; i < std::ssize(d->gimPos); i++) {
        if (d->gimPos[i].type == type) {
            d->gimPos[i].type = -1;
            return i;
        }
    }

    return -1;
}

static inline ROOMDATA* FindEditRoom(EDITDUNGEON* edit, int floor, int block)
{
    int i;

    if (!edit) {
        return 0;
    }

    for (i = 0; i < edit->roomnum; i++) {
        if (floor == edit->roomname[i].floor && block == edit->roomname[i].index) {
            return &edit->roomname[i];
        }
    }

    return 0;
}

static inline int ToDigit(int n)
{
    return n + '0';
}

// Edit ID: type in the high half, number below; num receives the number
static inline int ItemCodeFromEditID(int id, int& num)
{
    int c0;
    int c1;
    int c2;
    int type;

    type = id >> 16;
    num = id - (type << 16);
    int rem = num % 100;
    c0 = num / 100 + '0';
    int code = (type << 24) | (c0 << 16);
    num = rem;
    c1 = num / 10 + '0';
    int code2 = (c1 << 8) | code;
    c2 = num % 10 + '0';
    return ccGetItemEditCode(c2 | code2);
}

static inline void ChangeDungeonClut(DUNGEON* dungeon, ccClump* clump)
{
    int i;

    if ((dungeon->type == 8 || dungeon->type == 9) && worldman->GetBG()) {
        for (i = 0; i < std::ssize(dungeon->clut0); i++) {
            if (!dungeon->clut0[i]) {
                break;
            }

            clump->ChangeClut(dungeon->clut1[i], dungeon->clut0[i]);
        }
    }
}

static inline void ChangeDungeonClut(DUNGEON* dungeon, ccAnm* anm)
{
    int i;

    if ((dungeon->type == 8 || dungeon->type == 9) && worldman->GetBG()) {
        for (i = 0; i < std::ssize(dungeon->clut0); i++) {
            if (!dungeon->clut0[i]) {
                break;
            }

            anm->ChangeClut(dungeon->clut1[i], dungeon->clut0[i]);
        }
    }
}

static inline int EventRoomType(EDITDUNGEON* edit, int floor, int block)
{
    int i;

    if (!edit) {
        return 0;
    }

    for (i = 0; i < edit->roomnum; i++) {
        if (edit->roomname[i].type >= 16 && floor == edit->roomname[i].floor && block == edit->roomname[i].index) {
            return edit->roomname[i].type;
        }
    }

    return 0;
}

inline void SetUVOf(ccAnm* a, float u, float v, int n)
{
    unsigned short iu = Ftoi12(u);
    unsigned short iv = Ftoi12(v);

    a->SetUV(iu, iv, 0, n);
}

const char* sroom_obj_infoA0[5] = { "ANM_sd1s0n00", "ANM_sd1s0n01", "ANM_sd1s0n30", "ANM_sd1s0n40", "ANM_sd1s0n60" };
const char* sroom_obj_infoA1[5] = { "ANM_sd1s1n00", "ANM_sd1s1n30", "ANM_sd1s1n50", "ANM_sd1s1n60", "ANM_sd1s1n80" };
const char* sroom_obj_infoA2[5] = { "ANM_sd1s2n00", "ANM_sd1s2n01", "ANM_sd1s2n30", "ANM_sd1s2n60", "ANM_sd1s2n80" };
const char* sroom_obj_infoA3[4] = { "ANM_sd1s3n00", "ANM_sd1s3n30", "ANM_sd1s3n40", "ANM_sd1s3n80" };
const char* sroom_obj_infoA4[4] = { "ANM_sd1s4n00", "ANM_sd1s4n01", "ANM_sd1s4n40", "ANM_sd1s4n80" };
const char* sroom_obj_infoA5[1] = { "ANM_sd1s5n00" };
const char* sroom_obj_infoA6[1] = { "ANM_sd1s6n00" };
const char* mroom_obj_infoA0[6] = { "ANM_sd1m0n00", "ANM_sd1m0n01", "ANM_sd1m0n30", "ANM_sd1m0n40", "ANM_sd1m0n50", "ANM_sd1m0n60" };
const char* mroom_obj_infoA1[8] = { "ANM_sd1m1n00", "ANM_sd1m1n01", "ANM_sd1m1n30", "ANM_sd1m1n31", "ANM_sd1m1n40", "ANM_sd1m1n50", "ANM_sd1m1n60", "ANM_sd1m1n99" };
const char* mroom_obj_infoA2[8] = { "ANM_sd1m2n00", "ANM_sd1m2n01", "ANM_sd1m2n30", "ANM_sd1m2n31", "ANM_sd1m2n40", "ANM_sd1m2n50", "ANM_sd1m2n60", "ANM_sd1m2n99" };
const char* mroom_obj_infoA3[7] = { "ANM_sd1m3n00", "ANM_sd1m3n01", "ANM_sd1m3n30", "ANM_sd1m3n40", "ANM_sd1m3n50", "ANM_sd1m3n60", "ANM_sd1m3n99" };
const char* mroom_obj_infoA4[7] = { "ANM_sd1m4n00", "ANM_sd1m4n01", "ANM_sd1m4n30", "ANM_sd1m4n40", "ANM_sd1m4n50", "ANM_sd1m4n60", "ANM_sd1m4n99" };
const char* mroom_obj_infoA5[1] = { "ANM_sd1m5n00" };
const char* mroom_obj_infoA6[1] = { "ANM_sd1m6n00" };
const char* lroom_obj_infoA0[7] = { "ANM_sd1l0n00", "ANM_sd1l0n20", "ANM_sd1l0n30", "ANM_sd1l0n31", "ANM_sd1l0n40", "ANM_sd1l0n50", "ANM_sd1l0n60" };
const char* lroom_obj_infoA1[7] = { "ANM_sd1l1n00", "ANM_sd1l1n01", "ANM_sd1l1n30", "ANM_sd1l1n31", "ANM_sd1l1n40", "ANM_sd1l1n50", "ANM_sd1l1n60" };
const char* lroom_obj_infoA2[7] = { "ANM_sd1l2n00", "ANM_sd1l2n01", "ANM_sd1l2n30", "ANM_sd1l2n31", "ANM_sd1l2n40", "ANM_sd1l2n50", "ANM_sd1l2n60" };
const char* lroom_obj_infoA3[6] = { "ANM_sd1l3n00", "ANM_sd1l3n01", "ANM_sd1l3n30", "ANM_sd1l3n40", "ANM_sd1l3n50", "ANM_sd1l3n60" };
const char* lroom_obj_infoA4[6] = { "ANM_sd1l4n00", "ANM_sd1l4n01", "ANM_sd1l4n30", "ANM_sd1l4n40", "ANM_sd1l4n50", "ANM_sd1l4n60" };
const char* lroom_obj_infoA0_2[7] = { "ANM_sd1l0n00", "ANM_sd1l0n20", "ANM_sd1l0n30", "ANM_sd1l0n31", "ANM_sd1l0n40", "ANM_sd1l0n50", "ANM_sd1l0n60" };
const char* lroom_obj_infoA1_2[10] = {
    "ANM_sd1l1n00", "ANM_sd1l1n01", "ANM_sd1l1n30", "ANM_sd1l1n31", "ANM_sd1l1n40", "ANM_sd1l1n50", "ANM_sd1l1n60", "ANM_sd1l1n01", "ANM_sd1l1n30", "ANM_sd1l1n31",
};
const char* lroom_obj_infoA2_2[11] = {
    "ANM_sd1l2n00", "ANM_sd1l2n01", "ANM_sd1l2n30", "ANM_sd1l2n31", "ANM_sd1l2n40", "ANM_sd1l2n50",
    "ANM_sd1l2n60", "ANM_sd1l2n30", "ANM_sd1l2n31", "ANM_sd1l2n30", "ANM_sd1l2n31",
};
const char* lroom_obj_infoA3_2[11] = {
    "ANM_sd1l3n00", "ANM_sd1l3n01", "ANM_sd1l3n30", "ANM_sd1l3n40", "ANM_sd1l3n50", "ANM_sd1l3n60",
    "ANM_sd1l3n00", "ANM_sd1l3n30", "ANM_sd1l3n40", "ANM_sd1l3n50", "ANM_sd1l3n60",
};
const char* lroom_obj_infoA4_2[10] = {
    "ANM_sd1l4n00", "ANM_sd1l4n01", "ANM_sd1l4n30", "ANM_sd1l4n40", "ANM_sd1l4n50", "ANM_sd1l4n60", "ANM_sd1l4n00", "ANM_sd1l4n40", "ANM_sd1l4n50", "ANM_sd1l4n60",
};

const char* lroom_obj_infoA5[1] = { "ANM_sd1l5n00" };
const char* lroom_obj_infoA6[1] = { "ANM_sd1l6n00" };

ROOM_INFO sroom_infoA[23] = {
    { sroom_obj_infoA0, 5, 1, 3.1415927f }, { sroom_obj_infoA0, 5, 2, 0.0f },         { sroom_obj_infoA0, 5, 8, -1.5707964f }, { sroom_obj_infoA0, 5, 4, 1.5707964f },
    { sroom_obj_infoA1, 5, 3, 0.0f },       { sroom_obj_infoA1, 5, 12, 1.5707964f },  { sroom_obj_infoA2, 5, 9, -1.5707964f }, { sroom_obj_infoA2, 5, 10, 0.0f },
    { sroom_obj_infoA2, 5, 6, 1.5707964f }, { sroom_obj_infoA2, 5, 5, 3.1415927f },   { sroom_obj_infoA3, 4, 11, 0.0f },       { sroom_obj_infoA3, 4, 14, 1.5707964f },
    { sroom_obj_infoA3, 4, 7, 3.1415927f }, { sroom_obj_infoA3, 4, 13, -1.5707964f }, { sroom_obj_infoA4, 4, 15, 0.0f },       { sroom_obj_infoA5, 1, 17, 3.1415927f },
    { sroom_obj_infoA5, 1, 18, 0.0f },      { sroom_obj_infoA5, 1, 24, -1.5707964f }, { sroom_obj_infoA5, 1, 20, 1.5707964f }, { sroom_obj_infoA6, 1, 33, 3.1415927f },
    { sroom_obj_infoA6, 1, 34, 0.0f },      { sroom_obj_infoA6, 1, 40, -1.5707964f }, { sroom_obj_infoA6, 1, 36, 1.5707964f },
};
ROOM_INFO mroom_infoA[23] = {
    { mroom_obj_infoA0, 6, 1, 3.1415927f }, { mroom_obj_infoA0, 6, 2, 0.0f },         { mroom_obj_infoA0, 6, 8, -1.5707964f }, { mroom_obj_infoA0, 6, 4, 1.5707964f },
    { mroom_obj_infoA1, 8, 3, 0.0f },       { mroom_obj_infoA1, 8, 12, 1.5707964f },  { mroom_obj_infoA2, 8, 9, -1.5707964f }, { mroom_obj_infoA2, 8, 10, 0.0f },
    { mroom_obj_infoA2, 8, 6, 1.5707964f }, { mroom_obj_infoA2, 8, 5, 3.1415927f },   { mroom_obj_infoA3, 7, 11, 0.0f },       { mroom_obj_infoA3, 7, 14, 1.5707964f },
    { mroom_obj_infoA3, 7, 7, 3.1415927f }, { mroom_obj_infoA3, 7, 13, -1.5707964f }, { mroom_obj_infoA4, 7, 15, 0.0f },       { mroom_obj_infoA5, 1, 17, 3.1415927f },
    { mroom_obj_infoA5, 1, 18, 0.0f },      { mroom_obj_infoA5, 1, 24, -1.5707964f }, { mroom_obj_infoA5, 1, 20, 1.5707964f }, { mroom_obj_infoA6, 1, 33, 3.1415927f },
    { mroom_obj_infoA6, 1, 34, 0.0f },      { mroom_obj_infoA6, 1, 40, -1.5707964f }, { mroom_obj_infoA6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoA[23] = {
    { lroom_obj_infoA0, 7, 1, 3.1415927f }, { lroom_obj_infoA0, 7, 2, 0.0f },         { lroom_obj_infoA0, 7, 8, -1.5707964f }, { lroom_obj_infoA0, 7, 4, 1.5707964f },
    { lroom_obj_infoA1, 7, 3, 0.0f },       { lroom_obj_infoA1, 7, 12, 1.5707964f },  { lroom_obj_infoA2, 7, 9, -1.5707964f }, { lroom_obj_infoA2, 7, 10, 0.0f },
    { lroom_obj_infoA2, 7, 6, 1.5707964f }, { lroom_obj_infoA2, 7, 5, 3.1415927f },   { lroom_obj_infoA3, 6, 11, 0.0f },       { lroom_obj_infoA3, 6, 14, 1.5707964f },
    { lroom_obj_infoA3, 6, 7, 3.1415927f }, { lroom_obj_infoA3, 6, 13, -1.5707964f }, { lroom_obj_infoA4, 6, 15, 0.0f },       { lroom_obj_infoA5, 1, 17, 3.1415927f },
    { lroom_obj_infoA5, 1, 18, 0.0f },      { lroom_obj_infoA5, 1, 24, -1.5707964f }, { lroom_obj_infoA5, 1, 20, 1.5707964f }, { lroom_obj_infoA6, 1, 33, 3.1415927f },
    { lroom_obj_infoA6, 1, 34, 0.0f },      { lroom_obj_infoA6, 1, 40, -1.5707964f }, { lroom_obj_infoA6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoA_2[23] = {
    { lroom_obj_infoA0_2, 7, 1, 3.1415927f },   { lroom_obj_infoA0_2, 7, 2, 0.0f },          { lroom_obj_infoA0_2, 7, 8, -1.5707964f },
    { lroom_obj_infoA0_2, 7, 4, 1.5707964f },   { lroom_obj_infoA1_2, 10, 3, 0.0f },         { lroom_obj_infoA1_2, 10, 12, 1.5707964f },
    { lroom_obj_infoA2_2, 11, 9, -1.5707964f }, { lroom_obj_infoA2_2, 11, 10, 0.0f },        { lroom_obj_infoA2_2, 11, 6, 1.5707964f },
    { lroom_obj_infoA2_2, 11, 5, 3.1415927f },  { lroom_obj_infoA3_2, 11, 11, 0.0f },        { lroom_obj_infoA3_2, 11, 14, 1.5707964f },
    { lroom_obj_infoA3_2, 11, 7, 3.1415927f },  { lroom_obj_infoA3_2, 11, 13, -1.5707964f }, { lroom_obj_infoA4_2, 10, 15, 0.0f },
    { lroom_obj_infoA5, 1, 17, 3.1415927f },    { lroom_obj_infoA5, 1, 18, 0.0f },           { lroom_obj_infoA5, 1, 24, -1.5707964f },
    { lroom_obj_infoA5, 1, 20, 1.5707964f },    { lroom_obj_infoA6, 1, 33, 3.1415927f },     { lroom_obj_infoA6, 1, 34, 0.0f },
    { lroom_obj_infoA6, 1, 40, -1.5707964f },   { lroom_obj_infoA6, 1, 36, 1.5707964f },
};
const char* sroom_obj_infoB0[5] = { "ANM_sd2s0n00", "ANM_sd2s0n01", "ANM_sd2s0n30", "ANM_sd2s0n31", "ANM_sd2s0n40" };
const char* sroom_obj_infoB1[5] = { "ANM_sd2s1n00", "ANM_sd2s1n30", "ANM_sd2s1n40", "ANM_sd2s1n50", "ANM_sd2s1n80" };
const char* sroom_obj_infoB2[5] = { "ANM_sd2s2n00", "ANM_sd2s2n01", "ANM_sd2s2n30", "ANM_sd2s2n40", "ANM_sd2s2n80" };
const char* sroom_obj_infoB3[4] = { "ANM_sd2s3n00", "ANM_sd2s3n30", "ANM_sd2s3n40", "ANM_sd2s3n80" };
const char* sroom_obj_infoB4[4] = { "ANM_sd2s4n00", "ANM_sd2s4n01", "ANM_sd2s4n40", "ANM_sd2s4n80" };
const char* sroom_obj_infoB5[1] = { "ANM_sd2s5n00" };
const char* sroom_obj_infoB6[1] = { "ANM_sd2s6n00" };
const char* mroom_obj_infoB0[6] = { "ANM_sd2m0n00", "ANM_sd2m0n01", "ANM_sd2m0n30", "ANM_sd2m0n31", "ANM_sd2m0n40", "ANM_sd2m0n50" };
const char* mroom_obj_infoB1[8] = { "ANM_sd2m1n00", "ANM_sd2m1n01", "ANM_sd2m1n30", "ANM_sd2m1n31", "ANM_sd2m1n32", "ANM_sd2m1n40", "ANM_sd2m1n50", "ANM_sd2m1n99" };
const char* mroom_obj_infoB2[8] = { "ANM_sd2m2n00", "ANM_sd2m2n01", "ANM_sd2m2n02", "ANM_sd2m2n30", "ANM_sd2m2n31", "ANM_sd2m2n40", "ANM_sd2m2n50", "ANM_sd2m2n99" };
const char* mroom_obj_infoB3[7] = { "ANM_sd2m3n00", "ANM_sd2m3n01", "ANM_sd2m3n30", "ANM_sd2m3n31", "ANM_sd2m3n40", "ANM_sd2m3n50", "ANM_sd2m3n99" };
const char* mroom_obj_infoB4[7] = { "ANM_sd2m4n00", "ANM_sd2m4n01", "ANM_sd2m4n30", "ANM_sd2m4n31", "ANM_sd2m4n40", "ANM_sd2m4n50", "ANM_sd2m4n99" };
const char* mroom_obj_infoB5[1] = { "ANM_sd2m5n00" };
const char* mroom_obj_infoB6[1] = { "ANM_sd2m6n00" };
const char* lroom_obj_infoB0[7] = { "ANM_sd2l0n00", "ANM_sd2l0n01", "ANM_sd2l0n20", "ANM_sd2l0n30", "ANM_sd2l0n31", "ANM_sd2l0n40", "ANM_sd2l0n50" };
const char* lroom_obj_infoB1[7] = { "ANM_sd2l1n00", "ANM_sd2l1n01", "ANM_sd2l1n02", "ANM_sd2l1n30", "ANM_sd2l1n31", "ANM_sd2l1n40", "ANM_sd2l1n50" };
const char* lroom_obj_infoB2[7] = { "ANM_sd2l2n00", "ANM_sd2l2n01", "ANM_sd2l2n02", "ANM_sd2l2n30", "ANM_sd2l2n31", "ANM_sd2l2n40", "ANM_sd2l2n50" };
const char* lroom_obj_infoB3[6] = { "ANM_sd2l3n00", "ANM_sd2l3n01", "ANM_sd2l3n02", "ANM_sd2l3n30", "ANM_sd2l3n40", "ANM_sd2l3n50" };
const char* lroom_obj_infoB4[6] = { "ANM_sd2l4n00", "ANM_sd2l4n01", "ANM_sd2l4n02", "ANM_sd2l4n30", "ANM_sd2l4n40", "ANM_sd2l4n50" };

const char* lroom_obj_infoB0_2[12] = {
    "ANM_sd2l0n00", "ANM_sd2l0n01", "ANM_sd2l0n20", "ANM_sd2l0n30", "ANM_sd2l0n31", "ANM_sd2l0n40",
    "ANM_sd2l0n50", "ANM_sd2l0n20", "ANM_sd2l0n30", "ANM_sd2l0n31", "ANM_sd2l0n40", "ANM_sd2l0n50",
};
const char* lroom_obj_infoB1_2[10] = {
    "ANM_sd2l1n00", "ANM_sd2l1n01", "ANM_sd2l1n02", "ANM_sd2l1n30", "ANM_sd2l1n31", "ANM_sd2l1n40", "ANM_sd2l1n50", "ANM_sd2l1n01", "ANM_sd2l1n30", "ANM_sd2l1n31",
};
const char* lroom_obj_infoB2_2[16] = {
    "ANM_sd2l2n00", "ANM_sd2l2n01", "ANM_sd2l2n02", "ANM_sd2l2n30", "ANM_sd2l2n31", "ANM_sd2l2n40", "ANM_sd2l2n50", "ANM_sd2l2n00",
    "ANM_sd2l2n02", "ANM_sd2l2n30", "ANM_sd2l2n31", "ANM_sd2l2n40", "ANM_sd2l2n50", "ANM_sd2l2n02", "ANM_sd2l2n30", "ANM_sd2l2n31",
};
const char* lroom_obj_infoB3_2[11] = {
    "ANM_sd2l3n00", "ANM_sd2l3n01", "ANM_sd2l3n02", "ANM_sd2l3n30", "ANM_sd2l3n40", "ANM_sd2l3n50",
    "ANM_sd2l3n00", "ANM_sd2l3n02", "ANM_sd2l3n30", "ANM_sd2l3n40", "ANM_sd2l3n50",
};
const char* lroom_obj_infoB4_2[10] = {
    "ANM_sd2l4n00", "ANM_sd2l4n01", "ANM_sd2l4n02", "ANM_sd2l4n30", "ANM_sd2l4n40", "ANM_sd2l4n50", "ANM_sd2l4n00", "ANM_sd2l4n02", "ANM_sd2l4n40", "ANM_sd2l4n50",
};

const char* lroom_obj_infoB5[1] = { "ANM_sd2l5n00" };
const char* lroom_obj_infoB6[1] = { "ANM_sd2l6n00" };

ROOM_INFO sroom_infoB[23] = {
    { sroom_obj_infoB0, 5, 1, 3.1415927f }, { sroom_obj_infoB0, 5, 2, 0.0f },         { sroom_obj_infoB0, 5, 8, -1.5707964f }, { sroom_obj_infoB0, 5, 4, 1.5707964f },
    { sroom_obj_infoB1, 5, 3, 0.0f },       { sroom_obj_infoB1, 5, 12, 1.5707964f },  { sroom_obj_infoB2, 5, 9, -1.5707964f }, { sroom_obj_infoB2, 5, 10, 0.0f },
    { sroom_obj_infoB2, 5, 6, 1.5707964f }, { sroom_obj_infoB2, 5, 5, 3.1415927f },   { sroom_obj_infoB3, 4, 11, 0.0f },       { sroom_obj_infoB3, 4, 14, 1.5707964f },
    { sroom_obj_infoB3, 4, 7, 3.1415927f }, { sroom_obj_infoB3, 4, 13, -1.5707964f }, { sroom_obj_infoB4, 4, 15, 0.0f },       { sroom_obj_infoB5, 1, 17, 3.1415927f },
    { sroom_obj_infoB5, 1, 18, 0.0f },      { sroom_obj_infoB5, 1, 24, -1.5707964f }, { sroom_obj_infoB5, 1, 20, 1.5707964f }, { sroom_obj_infoB6, 1, 33, 3.1415927f },
    { sroom_obj_infoB6, 1, 34, 0.0f },      { sroom_obj_infoB6, 1, 40, -1.5707964f }, { sroom_obj_infoB6, 1, 36, 1.5707964f },
};
ROOM_INFO mroom_infoB[23] = {
    { mroom_obj_infoB0, 6, 1, 3.1415927f }, { mroom_obj_infoB0, 6, 2, 0.0f },         { mroom_obj_infoB0, 6, 8, -1.5707964f }, { mroom_obj_infoB0, 6, 4, 1.5707964f },
    { mroom_obj_infoB1, 8, 3, 0.0f },       { mroom_obj_infoB1, 8, 12, 1.5707964f },  { mroom_obj_infoB2, 8, 9, -1.5707964f }, { mroom_obj_infoB2, 8, 10, 0.0f },
    { mroom_obj_infoB2, 8, 6, 1.5707964f }, { mroom_obj_infoB2, 8, 5, 3.1415927f },   { mroom_obj_infoB3, 7, 11, 0.0f },       { mroom_obj_infoB3, 7, 14, 1.5707964f },
    { mroom_obj_infoB3, 7, 7, 3.1415927f }, { mroom_obj_infoB3, 7, 13, -1.5707964f }, { mroom_obj_infoB4, 7, 15, 0.0f },       { mroom_obj_infoB5, 1, 17, 3.1415927f },
    { mroom_obj_infoB5, 1, 18, 0.0f },      { mroom_obj_infoB5, 1, 24, -1.5707964f }, { mroom_obj_infoB5, 1, 20, 1.5707964f }, { mroom_obj_infoB6, 1, 33, 3.1415927f },
    { mroom_obj_infoB6, 1, 34, 0.0f },      { mroom_obj_infoB6, 1, 40, -1.5707964f }, { mroom_obj_infoB6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoB[23] = {
    { lroom_obj_infoB0, 7, 1, 3.1415927f }, { lroom_obj_infoB0, 7, 2, 0.0f },         { lroom_obj_infoB0, 7, 8, -1.5707964f }, { lroom_obj_infoB0, 7, 4, 1.5707964f },
    { lroom_obj_infoB1, 7, 3, 0.0f },       { lroom_obj_infoB1, 7, 12, 1.5707964f },  { lroom_obj_infoB2, 7, 9, -1.5707964f }, { lroom_obj_infoB2, 7, 10, 0.0f },
    { lroom_obj_infoB2, 7, 6, 1.5707964f }, { lroom_obj_infoB2, 7, 5, 3.1415927f },   { lroom_obj_infoB3, 6, 11, 0.0f },       { lroom_obj_infoB3, 6, 14, 1.5707964f },
    { lroom_obj_infoB3, 6, 7, 3.1415927f }, { lroom_obj_infoB3, 6, 13, -1.5707964f }, { lroom_obj_infoB4, 6, 15, 0.0f },       { lroom_obj_infoB5, 1, 17, 3.1415927f },
    { lroom_obj_infoB5, 1, 18, 0.0f },      { lroom_obj_infoB5, 1, 24, -1.5707964f }, { lroom_obj_infoB5, 1, 20, 1.5707964f }, { lroom_obj_infoB6, 1, 33, 3.1415927f },
    { lroom_obj_infoB6, 1, 34, 0.0f },      { lroom_obj_infoB6, 1, 40, -1.5707964f }, { lroom_obj_infoB6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoB_2[23] = {
    { lroom_obj_infoB0_2, 12, 1, 3.1415927f },  { lroom_obj_infoB0_2, 12, 2, 0.0f },         { lroom_obj_infoB0_2, 12, 8, -1.5707964f },
    { lroom_obj_infoB0_2, 12, 4, 1.5707964f },  { lroom_obj_infoB1_2, 10, 3, 0.0f },         { lroom_obj_infoB1_2, 10, 12, 1.5707964f },
    { lroom_obj_infoB2_2, 16, 9, -1.5707964f }, { lroom_obj_infoB2_2, 16, 10, 0.0f },        { lroom_obj_infoB2_2, 16, 6, 1.5707964f },
    { lroom_obj_infoB2_2, 16, 5, 3.1415927f },  { lroom_obj_infoB3_2, 11, 11, 0.0f },        { lroom_obj_infoB3_2, 11, 14, 1.5707964f },
    { lroom_obj_infoB3_2, 11, 7, 3.1415927f },  { lroom_obj_infoB3_2, 11, 13, -1.5707964f }, { lroom_obj_infoB4_2, 10, 15, 0.0f },
    { lroom_obj_infoB5, 1, 17, 3.1415927f },    { lroom_obj_infoB5, 1, 18, 0.0f },           { lroom_obj_infoB5, 1, 24, -1.5707964f },
    { lroom_obj_infoB5, 1, 20, 1.5707964f },    { lroom_obj_infoB6, 1, 33, 3.1415927f },     { lroom_obj_infoB6, 1, 34, 0.0f },
    { lroom_obj_infoB6, 1, 40, -1.5707964f },   { lroom_obj_infoB6, 1, 36, 1.5707964f },
};
const char* sroom_obj_infoC0[5] = { "ANM_sd3s0n00", "ANM_sd3s0n01", "ANM_sd3s0n30", "ANM_sd3s0n40", "ANM_sd3s0n80" };
const char* sroom_obj_infoC1[5] = { "ANM_sd3s1n00", "ANM_sd3s1n01", "ANM_sd3s1n30", "ANM_sd3s1n40", "ANM_sd3s1n80" };
const char* sroom_obj_infoC2[5] = { "ANM_sd3s2n00", "ANM_sd3s2n01", "ANM_sd3s2n30", "ANM_sd3s2n40", "ANM_sd3s2n80" };
const char* sroom_obj_infoC3[4] = { "ANM_sd3s3n00", "ANM_sd3s3n30", "ANM_sd3s3n40", "ANM_sd3s3n80" };
const char* sroom_obj_infoC4[4] = { "ANM_sd3s4n00", "ANM_sd3s4n01", "ANM_sd3s4n40", "ANM_sd3s4n80" };
const char* sroom_obj_infoC5[1] = { "ANM_sd3s5n00" };
const char* sroom_obj_infoC6[1] = { "ANM_sd3s6n00" };
const char* mroom_obj_infoC0[7] = { "ANM_sd3m0n00", "ANM_sd3m0n01", "ANM_sd3m0n30", "ANM_sd3m0n40", "ANM_sd3m0n50", "ANM_sd3m0n60", "ANM_sd3m0n99" };
const char* mroom_obj_infoC1[8] = { "ANM_sd3m1n00", "ANM_sd3m1n01", "ANM_sd3m1n30", "ANM_sd3m1n40", "ANM_sd3m1n41", "ANM_sd3m1n50", "ANM_sd3m1n60", "ANM_sd3m1n99" };
const char* mroom_obj_infoC2[8] = { "ANM_sd3m2n00", "ANM_sd3m2n01", "ANM_sd3m2n02", "ANM_sd3m2n30", "ANM_sd3m2n40", "ANM_sd3m2n50", "ANM_sd3m2n60", "ANM_sd3m2n99" };
const char* mroom_obj_infoC3[7] = { "ANM_sd3m3n00", "ANM_sd3m3n01", "ANM_sd3m3n30", "ANM_sd3m3n40", "ANM_sd3m3n50", "ANM_sd3m3n60", "ANM_sd3m3n99" };
const char* mroom_obj_infoC4[7] = { "ANM_sd3m4n00", "ANM_sd3m4n01", "ANM_sd3m4n30", "ANM_sd3m4n31", "ANM_sd3m4n50", "ANM_sd3m4n60", "ANM_sd3m4n99" };
const char* mroom_obj_infoC5[1] = { "ANM_sd3m5n00" };
const char* mroom_obj_infoC6[1] = { "ANM_sd3m6n00" };
const char* lroom_obj_infoC0[7] = { "ANM_sd3l0n00", "ANM_sd3l0n01", "ANM_sd3l0n30", "ANM_sd3l0n40", "ANM_sd3l0n41", "ANM_sd3l0n50", "ANM_sd3l0n60" };
const char* lroom_obj_infoC1[7] = { "ANM_sd3l1n00", "ANM_sd3l1n01", "ANM_sd3l1n30", "ANM_sd3l1n31", "ANM_sd3l1n40", "ANM_sd3l1n50", "ANM_sd3l1n60" };
const char* lroom_obj_infoC2[7] = { "ANM_sd3l2n00", "ANM_sd3l2n01", "ANM_sd3l2n30", "ANM_sd3l2n40", "ANM_sd3l2n41", "ANM_sd3l2n50", "ANM_sd3l2n60" };
const char* lroom_obj_infoC3[6] = { "ANM_sd3l3n00", "ANM_sd3l3n01", "ANM_sd3l3n30", "ANM_sd3l3n40", "ANM_sd3l3n50", "ANM_sd3l3n60" };
const char* lroom_obj_infoC4[6] = { "ANM_sd3l4n00", "ANM_sd3l4n01", "ANM_sd3l4n30", "ANM_sd3l4n40", "ANM_sd3l4n50", "ANM_sd3l4n60" };

const char* lroom_obj_infoC0_2[12] = {
    "ANM_sd3l0n00", "ANM_sd3l0n01", "ANM_sd3l0n30", "ANM_sd3l0n40", "ANM_sd3l0n41", "ANM_sd3l0n50",
    "ANM_sd3l0n60", "ANM_sd3l0n01", "ANM_sd3l0n30", "ANM_sd3l0n40", "ANM_sd3l0n41", "ANM_sd3l0n50",
};
const char* lroom_obj_infoC1_2[10] = {
    "ANM_sd3l1n00", "ANM_sd3l1n01", "ANM_sd3l1n30", "ANM_sd3l1n31", "ANM_sd3l1n40", "ANM_sd3l1n50", "ANM_sd3l1n60", "ANM_sd3l1n01", "ANM_sd3l1n30", "ANM_sd3l1n31",
};
const char* lroom_obj_infoC2_2[13] = {
    "ANM_sd3l2n00", "ANM_sd3l2n01", "ANM_sd3l2n30", "ANM_sd3l2n40", "ANM_sd3l2n41", "ANM_sd3l2n50", "ANM_sd3l2n60",
    "ANM_sd3l2n00", "ANM_sd3l2n30", "ANM_sd3l2n40", "ANM_sd3l2n41", "ANM_sd3l2n50", "ANM_sd3l2n60",
};
const char* lroom_obj_infoC3_2[11] = {
    "ANM_sd3l3n00", "ANM_sd3l3n01", "ANM_sd3l3n30", "ANM_sd3l3n40", "ANM_sd3l3n50", "ANM_sd3l3n60",
    "ANM_sd3l3n00", "ANM_sd3l3n30", "ANM_sd3l3n40", "ANM_sd3l3n50", "ANM_sd3l3n60",
};
const char* lroom_obj_infoC4_2[10] = {
    "ANM_sd3l4n00", "ANM_sd3l4n01", "ANM_sd3l4n30", "ANM_sd3l4n40", "ANM_sd3l4n50", "ANM_sd3l4n60", "ANM_sd3l4n00", "ANM_sd3l4n40", "ANM_sd3l4n50", "ANM_sd3l4n60",
};

const char* lroom_obj_infoC5[1] = { "ANM_sd3l5n00" };
const char* lroom_obj_infoC6[1] = { "ANM_sd3l6n00" };

ROOM_INFO sroom_infoC[23] = {
    { sroom_obj_infoC0, 5, 1, 3.1415927f }, { sroom_obj_infoC0, 5, 2, 0.0f },         { sroom_obj_infoC0, 5, 8, -1.5707964f }, { sroom_obj_infoC0, 5, 4, 1.5707964f },
    { sroom_obj_infoC1, 5, 3, 0.0f },       { sroom_obj_infoC1, 5, 12, 1.5707964f },  { sroom_obj_infoC2, 5, 9, -1.5707964f }, { sroom_obj_infoC2, 5, 10, 0.0f },
    { sroom_obj_infoC2, 5, 6, 1.5707964f }, { sroom_obj_infoC2, 5, 5, 3.1415927f },   { sroom_obj_infoC3, 4, 11, 0.0f },       { sroom_obj_infoC3, 4, 14, 1.5707964f },
    { sroom_obj_infoC3, 4, 7, 3.1415927f }, { sroom_obj_infoC3, 4, 13, -1.5707964f }, { sroom_obj_infoC4, 4, 15, 0.0f },       { sroom_obj_infoC5, 1, 17, 3.1415927f },
    { sroom_obj_infoC5, 1, 18, 0.0f },      { sroom_obj_infoC5, 1, 24, -1.5707964f }, { sroom_obj_infoC5, 1, 20, 1.5707964f }, { sroom_obj_infoC6, 1, 33, 3.1415927f },
    { sroom_obj_infoC6, 1, 34, 0.0f },      { sroom_obj_infoC6, 1, 40, -1.5707964f }, { sroom_obj_infoC6, 1, 36, 1.5707964f },
};
ROOM_INFO mroom_infoC[23] = {
    { mroom_obj_infoC0, 7, 1, 3.1415927f }, { mroom_obj_infoC0, 7, 2, 0.0f },         { mroom_obj_infoC0, 7, 8, -1.5707964f }, { mroom_obj_infoC0, 7, 4, 1.5707964f },
    { mroom_obj_infoC1, 8, 3, 0.0f },       { mroom_obj_infoC1, 8, 12, 1.5707964f },  { mroom_obj_infoC2, 8, 9, -1.5707964f }, { mroom_obj_infoC2, 8, 10, 0.0f },
    { mroom_obj_infoC2, 8, 6, 1.5707964f }, { mroom_obj_infoC2, 8, 5, 3.1415927f },   { mroom_obj_infoC3, 7, 11, 0.0f },       { mroom_obj_infoC3, 7, 14, 1.5707964f },
    { mroom_obj_infoC3, 7, 7, 3.1415927f }, { mroom_obj_infoC3, 7, 13, -1.5707964f }, { mroom_obj_infoC4, 7, 15, 0.0f },       { mroom_obj_infoC5, 1, 17, 3.1415927f },
    { mroom_obj_infoC5, 1, 18, 0.0f },      { mroom_obj_infoC5, 1, 24, -1.5707964f }, { mroom_obj_infoC5, 1, 20, 1.5707964f }, { mroom_obj_infoC6, 1, 33, 3.1415927f },
    { mroom_obj_infoC6, 1, 34, 0.0f },      { mroom_obj_infoC6, 1, 40, -1.5707964f }, { mroom_obj_infoC6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoC[23] = {
    { lroom_obj_infoC0, 7, 1, 3.1415927f }, { lroom_obj_infoC0, 7, 2, 0.0f },         { lroom_obj_infoC0, 7, 8, -1.5707964f }, { lroom_obj_infoC0, 7, 4, 1.5707964f },
    { lroom_obj_infoC1, 7, 3, 0.0f },       { lroom_obj_infoC1, 7, 12, 1.5707964f },  { lroom_obj_infoC2, 7, 9, -1.5707964f }, { lroom_obj_infoC2, 7, 10, 0.0f },
    { lroom_obj_infoC2, 7, 6, 1.5707964f }, { lroom_obj_infoC2, 7, 5, 3.1415927f },   { lroom_obj_infoC3, 6, 11, 0.0f },       { lroom_obj_infoC3, 6, 14, 1.5707964f },
    { lroom_obj_infoC3, 6, 7, 3.1415927f }, { lroom_obj_infoC3, 6, 13, -1.5707964f }, { lroom_obj_infoC4, 6, 15, 0.0f },       { lroom_obj_infoC5, 1, 17, 3.1415927f },
    { lroom_obj_infoC5, 1, 18, 0.0f },      { lroom_obj_infoC5, 1, 24, -1.5707964f }, { lroom_obj_infoC5, 1, 20, 1.5707964f }, { lroom_obj_infoC6, 1, 33, 3.1415927f },
    { lroom_obj_infoC6, 1, 34, 0.0f },      { lroom_obj_infoC6, 1, 40, -1.5707964f }, { lroom_obj_infoC6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoC_2[23] = {
    { lroom_obj_infoC0_2, 12, 1, 3.1415927f },  { lroom_obj_infoC0_2, 12, 2, 0.0f },         { lroom_obj_infoC0_2, 12, 8, -1.5707964f },
    { lroom_obj_infoC0_2, 12, 4, 1.5707964f },  { lroom_obj_infoC1_2, 10, 3, 0.0f },         { lroom_obj_infoC1_2, 10, 12, 1.5707964f },
    { lroom_obj_infoC2_2, 13, 9, -1.5707964f }, { lroom_obj_infoC2_2, 13, 10, 0.0f },        { lroom_obj_infoC2_2, 13, 6, 1.5707964f },
    { lroom_obj_infoC2_2, 13, 5, 3.1415927f },  { lroom_obj_infoC3_2, 11, 11, 0.0f },        { lroom_obj_infoC3_2, 11, 14, 1.5707964f },
    { lroom_obj_infoC3_2, 11, 7, 3.1415927f },  { lroom_obj_infoC3_2, 11, 13, -1.5707964f }, { lroom_obj_infoC4_2, 10, 15, 0.0f },
    { lroom_obj_infoC5, 1, 17, 3.1415927f },    { lroom_obj_infoC5, 1, 18, 0.0f },           { lroom_obj_infoC5, 1, 24, -1.5707964f },
    { lroom_obj_infoC5, 1, 20, 1.5707964f },    { lroom_obj_infoC6, 1, 33, 3.1415927f },     { lroom_obj_infoC6, 1, 34, 0.0f },
    { lroom_obj_infoC6, 1, 40, -1.5707964f },   { lroom_obj_infoC6, 1, 36, 1.5707964f },
};
const char* sroom_obj_infoX0[6] = { "ANM_sd4s0n00", "ANM_sd4s0n01", "ANM_sd4s0n02", "ANM_sd4s0n03", "ANM_sd4s0n04", "ANM_sd4s0n05" };
const char* sroom_obj_infoX1[2] = { "ANM_sd4s1n00", "ANM_sd4s1n01" };
const char* sroom_obj_infoX2[2] = { "ANM_sd4s2n00", "ANM_sd4s2n01" };
const char* sroom_obj_infoX3[2] = { "ANM_sd4s3n00", "ANM_sd4s3n01" };
const char* sroom_obj_infoX4[2] = { "ANM_sd4s4n00", "ANM_sd4s4n01" };
const char* sroom_obj_infoX5[1] = { "ANM_sd4s0n00" };
const char* sroom_obj_infoX6[1] = { "ANM_sd4s6n00" };
const char* mroom_obj_infoX0[4] = { "ANM_sd4m0n00", "ANM_sd4m0n01", "ANM_sd4m0n02", "ANM_sd4m0n03" };
const char* mroom_obj_infoX1[3] = { "ANM_sd4m1n00", "ANM_sd4m1n01", "ANM_sd4m1n30" };
const char* mroom_obj_infoX2[3] = { "ANM_sd4m2n00", "ANM_sd4m2n01", "ANM_sd4m2n30" };
const char* mroom_obj_infoX3[3] = { "ANM_sd4m3n00", "ANM_sd4m3n01", "ANM_sd4m3n30" };
const char* mroom_obj_infoX4[3] = { "ANM_sd4m4n00", "ANM_sd4m4n01", "ANM_sd4m4n30" };
const char* mroom_obj_infoX5[1] = { "ANM_sd4m0n00" };
const char* mroom_obj_infoX6[1] = { "ANM_sd4m6n00" };
const char* lroom_obj_infoX0[4] = { "ANM_sd4l0n00", "ANM_sd4l0n01", "ANM_sd4l0n30", "ANM_sd4l0n31" };
const char* lroom_obj_infoX1[3] = { "ANM_sd4l1n00", "ANM_sd4l1n30", "ANM_sd4l1n31" };
const char* lroom_obj_infoX2[3] = { "ANM_sd4l2n00", "ANM_sd4l2n30", "ANM_sd4l2n31" };
const char* lroom_obj_infoX3[3] = { "ANM_sd4l3n00", "ANM_sd4l3n30", "ANM_sd4l3n31" };
const char* lroom_obj_infoX4[3] = { "ANM_sd4l4n00", "ANM_sd4l4n30", "ANM_sd4l4n31" };
const char* lroom_obj_infoX5[1] = { "ANM_sd4l0n00" };
const char* lroom_obj_infoX6[1] = { "ANM_sd4l6n00" };
ROOM_INFO sroom_infoX[23] = {
    { sroom_obj_infoX0, 6, 1, 3.1415927f }, { sroom_obj_infoX0, 6, 2, 0.0f },         { sroom_obj_infoX0, 6, 8, -1.5707964f }, { sroom_obj_infoX0, 6, 4, 1.5707964f },
    { sroom_obj_infoX1, 2, 3, 0.0f },       { sroom_obj_infoX1, 2, 12, 1.5707964f },  { sroom_obj_infoX2, 2, 9, -1.5707964f }, { sroom_obj_infoX2, 2, 10, 0.0f },
    { sroom_obj_infoX2, 2, 6, 1.5707964f }, { sroom_obj_infoX2, 2, 5, 3.1415927f },   { sroom_obj_infoX3, 2, 11, 0.0f },       { sroom_obj_infoX3, 2, 14, 1.5707964f },
    { sroom_obj_infoX3, 2, 7, 3.1415927f }, { sroom_obj_infoX3, 2, 13, -1.5707964f }, { sroom_obj_infoX4, 2, 15, 0.0f },       { sroom_obj_infoX5, 1, 17, 3.1415927f },
    { sroom_obj_infoX5, 1, 18, 0.0f },      { sroom_obj_infoX5, 1, 24, -1.5707964f }, { sroom_obj_infoX5, 1, 20, 1.5707964f }, { sroom_obj_infoX6, 1, 33, 3.1415927f },
    { sroom_obj_infoX6, 1, 34, 0.0f },      { sroom_obj_infoX6, 1, 40, -1.5707964f }, { sroom_obj_infoX6, 1, 36, 1.5707964f },
};
ROOM_INFO mroom_infoX[23] = {
    { mroom_obj_infoX0, 4, 1, 3.1415927f }, { mroom_obj_infoX0, 4, 2, 0.0f },         { mroom_obj_infoX0, 4, 8, -1.5707964f }, { mroom_obj_infoX0, 4, 4, 1.5707964f },
    { mroom_obj_infoX1, 3, 3, 0.0f },       { mroom_obj_infoX1, 3, 12, 1.5707964f },  { mroom_obj_infoX2, 3, 9, -1.5707964f }, { mroom_obj_infoX2, 3, 10, 0.0f },
    { mroom_obj_infoX2, 3, 6, 1.5707964f }, { mroom_obj_infoX2, 3, 5, 3.1415927f },   { mroom_obj_infoX3, 3, 11, 0.0f },       { mroom_obj_infoX3, 3, 14, 1.5707964f },
    { mroom_obj_infoX3, 3, 7, 3.1415927f }, { mroom_obj_infoX3, 3, 13, -1.5707964f }, { mroom_obj_infoX4, 3, 15, 0.0f },       { mroom_obj_infoX5, 1, 17, 3.1415927f },
    { mroom_obj_infoX5, 1, 18, 0.0f },      { mroom_obj_infoX5, 1, 24, -1.5707964f }, { mroom_obj_infoX5, 1, 20, 1.5707964f }, { mroom_obj_infoX6, 1, 33, 3.1415927f },
    { mroom_obj_infoX6, 1, 34, 0.0f },      { mroom_obj_infoX6, 1, 40, -1.5707964f }, { mroom_obj_infoX6, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_infoX[23] = {
    { lroom_obj_infoX0, 4, 1, 3.1415927f }, { lroom_obj_infoX0, 4, 2, 0.0f },         { lroom_obj_infoX0, 4, 8, -1.5707964f }, { lroom_obj_infoX0, 4, 4, 1.5707964f },
    { lroom_obj_infoX1, 3, 3, 0.0f },       { lroom_obj_infoX1, 3, 12, 1.5707964f },  { lroom_obj_infoX2, 3, 9, -1.5707964f }, { lroom_obj_infoX2, 3, 10, 0.0f },
    { lroom_obj_infoX2, 3, 6, 1.5707964f }, { lroom_obj_infoX2, 3, 5, 3.1415927f },   { lroom_obj_infoX3, 3, 11, 0.0f },       { lroom_obj_infoX3, 3, 14, 1.5707964f },
    { lroom_obj_infoX3, 3, 7, 3.1415927f }, { lroom_obj_infoX3, 3, 13, -1.5707964f }, { lroom_obj_infoX4, 3, 15, 0.0f },       { lroom_obj_infoX5, 1, 17, 3.1415927f },
    { lroom_obj_infoX5, 1, 18, 0.0f },      { lroom_obj_infoX5, 1, 24, -1.5707964f }, { lroom_obj_infoX5, 1, 20, 1.5707964f }, { lroom_obj_infoX6, 1, 33, 3.1415927f },
    { lroom_obj_infoX6, 1, 34, 0.0f },      { lroom_obj_infoX6, 1, 40, -1.5707964f }, { lroom_obj_infoX6, 1, 36, 1.5707964f },
};
const char* sroom_obj_info40[5] = { "ANM_sd5s0n00", "ANM_sd5s0n01", "ANM_sd5s0n30", "ANM_sd5s0n40", "ANM_sd5s0n80" };
const char* sroom_obj_info41[5] = { "ANM_sd5s1n00", "ANM_sd5s1n01", "ANM_sd5s1n30", "ANM_sd5s1n40", "ANM_sd5s1n80" };
const char* sroom_obj_info42[5] = { "ANM_sd5s2n00", "ANM_sd5s2n01", "ANM_sd5s2n30", "ANM_sd5s2n40", "ANM_sd5s2n80" };
const char* sroom_obj_info43[4] = { "ANM_sd5s3n00", "ANM_sd5s3n01", "ANM_sd5s3n40", "ANM_sd5s3n80" };
const char* sroom_obj_info44[4] = { "ANM_sd5s4n00", "ANM_sd5s4n01", "ANM_sd5s4n40", "ANM_sd5s4n80" };
const char* sroom_obj_info45[1] = { "ANM_sd5s5n00" };
const char* sroom_obj_info46[1] = { "ANM_sd5s6n00" };
const char* mroom_obj_info40[7] = { "ANM_sd5m0n00", "ANM_sd5m0n01", "ANM_sd5m0n30", "ANM_sd5m0n31", "ANM_sd5m0n40", "ANM_sd5m0n70", "ANM_sd5m0n99" };
const char* mroom_obj_info41[8] = { "ANM_sd5m1n00", "ANM_sd5m1n01", "ANM_sd5m1n30", "ANM_sd5m1n31", "ANM_sd5m1n40", "ANM_sd5m1n41", "ANM_sd5m1n70", "ANM_sd5m1n99" };
const char* mroom_obj_info42[8] = { "ANM_sd5m2n00", "ANM_sd5m2n01", "ANM_sd5m2n02", "ANM_sd5m2n30", "ANM_sd5m2n31", "ANM_sd5m2n40", "ANM_sd5m2n70", "ANM_sd5m2n99" };
const char* mroom_obj_info43[7] = { "ANM_sd5m3n00", "ANM_sd5m3n01", "ANM_sd5m3n30", "ANM_sd5m3n31", "ANM_sd5m3n40", "ANM_sd5m3n70", "ANM_sd5m3n99" };
const char* mroom_obj_info44[7] = { "ANM_sd5m4n00", "ANM_sd5m4n01", "ANM_sd5m4n30", "ANM_sd5m4n31", "ANM_sd5m4n40", "ANM_sd5m4n70", "ANM_sd5m4n99" };
const char* mroom_obj_info45[1] = { "ANM_sd5m5n00" };
const char* mroom_obj_info46[1] = { "ANM_sd5m6n00" };
const char* lroom_obj_info40[7] = { "ANM_sd5l0n00", "ANM_sd5l0n01", "ANM_sd5l0n30", "ANM_sd5l0n31", "ANM_sd5l0n40", "ANM_sd5l0n41", "ANM_sd5l0n70" };
const char* lroom_obj_info41[7] = { "ANM_sd5l1n00", "ANM_sd5l1n01", "ANM_sd5l1n30", "ANM_sd5l1n31", "ANM_sd5l1n40", "ANM_sd5l1n41", "ANM_sd5l1n70" };
const char* lroom_obj_info42[7] = { "ANM_sd5l2n00", "ANM_sd5l2n01", "ANM_sd5l2n30", "ANM_sd5l2n31", "ANM_sd5l2n40", "ANM_sd5l2n41", "ANM_sd5l2n70" };
const char* lroom_obj_info43[6] = { "ANM_sd5l3n00", "ANM_sd5l3n01", "ANM_sd5l3n30", "ANM_sd5l3n31", "ANM_sd5l3n40", "ANM_sd5l3n70" };
const char* lroom_obj_info44[6] = { "ANM_sd5l4n00", "ANM_sd5l4n01", "ANM_sd5l4n30", "ANM_sd5l4n31", "ANM_sd5l4n40", "ANM_sd5l4n70" };

const char* lroom_obj_info40_2[12] = {
    "ANM_sd5l0n00", "ANM_sd5l0n01", "ANM_sd5l0n30", "ANM_sd5l0n31", "ANM_sd5l0n40", "ANM_sd5l0n41",
    "ANM_sd5l0n70", "ANM_sd5l0n01", "ANM_sd5l0n30", "ANM_sd5l0n31", "ANM_sd5l0n40", "ANM_sd5l0n41",
};
const char* lroom_obj_info41_2[10] = {
    "ANM_sd5l1n00", "ANM_sd5l1n01", "ANM_sd5l1n30", "ANM_sd5l1n31", "ANM_sd5l1n40", "ANM_sd5l1n41", "ANM_sd5l1n70", "ANM_sd5l1n01", "ANM_sd5l1n31", "ANM_sd5l1n41",
};
const char* lroom_obj_info42_2[13] = {
    "ANM_sd5l2n00", "ANM_sd5l2n01", "ANM_sd5l2n30", "ANM_sd5l2n31", "ANM_sd5l2n40", "ANM_sd5l2n41", "ANM_sd5l2n70",
    "ANM_sd5l2n00", "ANM_sd5l2n30", "ANM_sd5l2n31", "ANM_sd5l2n40", "ANM_sd5l2n41", "ANM_sd5l2n70",
};
const char* lroom_obj_info43_2[11] = {
    "ANM_sd5l3n00", "ANM_sd5l3n01", "ANM_sd5l3n30", "ANM_sd5l3n31", "ANM_sd5l3n40", "ANM_sd5l3n70",
    "ANM_sd5l3n00", "ANM_sd5l3n30", "ANM_sd5l3n31", "ANM_sd5l3n40", "ANM_sd5l3n70",
};
const char* lroom_obj_info44_2[10] = {
    "ANM_sd5l4n00", "ANM_sd5l4n01", "ANM_sd5l4n30", "ANM_sd5l4n31", "ANM_sd5l4n40", "ANM_sd5l4n70", "ANM_sd5l4n00", "ANM_sd5l4n30", "ANM_sd5l4n40", "ANM_sd5l4n70",
};

const char* lroom_obj_info45[1] = { "ANM_sd5l5n00" };
const char* lroom_obj_info46[1] = { "ANM_sd5l6n00" };

ROOM_INFO sroom_info4[23] = {
    { sroom_obj_info40, 5, 1, 3.1415927f }, { sroom_obj_info40, 5, 2, 0.0f },         { sroom_obj_info40, 5, 8, -1.5707964f }, { sroom_obj_info40, 5, 4, 1.5707964f },
    { sroom_obj_info41, 5, 3, 0.0f },       { sroom_obj_info41, 5, 12, 1.5707964f },  { sroom_obj_info42, 5, 9, -1.5707964f }, { sroom_obj_info42, 5, 10, 0.0f },
    { sroom_obj_info42, 5, 6, 1.5707964f }, { sroom_obj_info42, 5, 5, 3.1415927f },   { sroom_obj_info43, 4, 11, 0.0f },       { sroom_obj_info43, 4, 14, 1.5707964f },
    { sroom_obj_info43, 4, 7, 3.1415927f }, { sroom_obj_info43, 4, 13, -1.5707964f }, { sroom_obj_info44, 4, 15, 0.0f },       { sroom_obj_info45, 1, 17, 3.1415927f },
    { sroom_obj_info45, 1, 18, 0.0f },      { sroom_obj_info45, 1, 24, -1.5707964f }, { sroom_obj_info45, 1, 20, 1.5707964f }, { sroom_obj_info46, 1, 33, 3.1415927f },
    { sroom_obj_info46, 1, 34, 0.0f },      { sroom_obj_info46, 1, 40, -1.5707964f }, { sroom_obj_info46, 1, 36, 1.5707964f },
};
ROOM_INFO mroom_info4[23] = {
    { mroom_obj_info40, 7, 1, 3.1415927f }, { mroom_obj_info40, 7, 2, 0.0f },         { mroom_obj_info40, 7, 8, -1.5707964f }, { mroom_obj_info40, 7, 4, 1.5707964f },
    { mroom_obj_info41, 8, 3, 0.0f },       { mroom_obj_info41, 8, 12, 1.5707964f },  { mroom_obj_info42, 8, 9, -1.5707964f }, { mroom_obj_info42, 8, 10, 0.0f },
    { mroom_obj_info42, 8, 6, 1.5707964f }, { mroom_obj_info42, 8, 5, 3.1415927f },   { mroom_obj_info43, 7, 11, 0.0f },       { mroom_obj_info43, 7, 14, 1.5707964f },
    { mroom_obj_info43, 7, 7, 3.1415927f }, { mroom_obj_info43, 7, 13, -1.5707964f }, { mroom_obj_info44, 7, 15, 0.0f },       { mroom_obj_info45, 1, 17, 3.1415927f },
    { mroom_obj_info45, 1, 18, 0.0f },      { mroom_obj_info45, 1, 24, -1.5707964f }, { mroom_obj_info45, 1, 20, 1.5707964f }, { mroom_obj_info46, 1, 33, 3.1415927f },
    { mroom_obj_info46, 1, 34, 0.0f },      { mroom_obj_info46, 1, 40, -1.5707964f }, { mroom_obj_info46, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_info4[23] = {
    { lroom_obj_info40, 7, 1, 3.1415927f }, { lroom_obj_info40, 7, 2, 0.0f },         { lroom_obj_info40, 7, 8, -1.5707964f }, { lroom_obj_info40, 7, 4, 1.5707964f },
    { lroom_obj_info41, 7, 3, 0.0f },       { lroom_obj_info41, 7, 12, 1.5707964f },  { lroom_obj_info42, 7, 9, -1.5707964f }, { lroom_obj_info42, 7, 10, 0.0f },
    { lroom_obj_info42, 7, 6, 1.5707964f }, { lroom_obj_info42, 7, 5, 3.1415927f },   { lroom_obj_info43, 6, 11, 0.0f },       { lroom_obj_info43, 6, 14, 1.5707964f },
    { lroom_obj_info43, 6, 7, 3.1415927f }, { lroom_obj_info43, 6, 13, -1.5707964f }, { lroom_obj_info44, 6, 15, 0.0f },       { lroom_obj_info45, 1, 17, 3.1415927f },
    { lroom_obj_info45, 1, 18, 0.0f },      { lroom_obj_info45, 1, 24, -1.5707964f }, { lroom_obj_info45, 1, 20, 1.5707964f }, { lroom_obj_info46, 1, 33, 3.1415927f },
    { lroom_obj_info46, 1, 34, 0.0f },      { lroom_obj_info46, 1, 40, -1.5707964f }, { lroom_obj_info46, 1, 36, 1.5707964f },
};
ROOM_INFO lroom_info4_2[23] = {
    { lroom_obj_info40_2, 12, 1, 3.1415927f },  { lroom_obj_info40_2, 12, 2, 0.0f },         { lroom_obj_info40_2, 12, 8, -1.5707964f },
    { lroom_obj_info40_2, 12, 4, 1.5707964f },  { lroom_obj_info41_2, 10, 3, 0.0f },         { lroom_obj_info41_2, 10, 12, 1.5707964f },
    { lroom_obj_info42_2, 13, 9, -1.5707964f }, { lroom_obj_info42_2, 13, 10, 0.0f },        { lroom_obj_info42_2, 13, 6, 1.5707964f },
    { lroom_obj_info42_2, 13, 5, 3.1415927f },  { lroom_obj_info43_2, 11, 11, 0.0f },        { lroom_obj_info43_2, 11, 14, 1.5707964f },
    { lroom_obj_info43_2, 11, 7, 3.1415927f },  { lroom_obj_info43_2, 11, 13, -1.5707964f }, { lroom_obj_info44_2, 10, 15, 0.0f },
    { lroom_obj_info45, 1, 17, 3.1415927f },    { lroom_obj_info45, 1, 18, 0.0f },           { lroom_obj_info45, 1, 24, -1.5707964f },
    { lroom_obj_info45, 1, 20, 1.5707964f },    { lroom_obj_info46, 1, 33, 3.1415927f },     { lroom_obj_info46, 1, 34, 0.0f },
    { lroom_obj_info46, 1, 40, -1.5707964f },   { lroom_obj_info46, 1, 36, 1.5707964f },
};
const char* sroom_obj_infoE0[6] = { "ANM_sd1s0n00", "ANM_sd1s0n60", "ANM_sd1s0n00", "ANM_sd1s0n00", "ANM_sd1s0n00", "ANM_sd1s0n00" };
const char* sroom_obj_infoE1[6] = { "ANM_sd1s1n00", "ANM_sd1s1n50", "ANM_sd1s1n30", "ANM_sd1s1n60", "ANM_sd1s1n00", "ANM_sd1s1n00" };
const char* sroom_obj_infoE2[6] = { "ANM_sd1s2n00", "ANM_sd1s2n60", "ANM_sd1s2n30", "ANM_sd1s2n01", "ANM_sd1s2n00", "ANM_sd1s2n00" };
const char* sroom_obj_infoE3[6] = { "ANM_sd1s3n00", "ANM_sd1s3n30", "ANM_sd1s3n00", "ANM_sd1s3n00", "ANM_sd1s3n00", "ANM_sd1s3n00" };
const char* sroom_obj_infoE4[6] = { "ANM_sd1s4n00", "ANM_sd1s4n40", "ANM_sd1s4n00", "ANM_sd1s4n00", "ANM_sd1s4n00", "ANM_sd1s4n00" };
const char* sroom_obj_infoE5[6] = { "ANM_sd1s5n00", "ANM_sd1s5n00", "ANM_sd1s5n00", "ANM_sd1s5n00", "ANM_sd1s5n00", "ANM_sd1s5n00" };
const char* sroom_obj_infoE6[6] = { "ANM_sd1s6n00", "ANM_sd1s6n00", "ANM_sd1s6n00", "ANM_sd1s6n00", "ANM_sd1s6n00", "ANM_sd1s6n00" };
const char* mroom_obj_infoE0[6] = { "ANM_sd1m0n00", "ANM_sd1m0n30", "ANM_sd1m0n01", "ANM_sd1m0n00", "ANM_sd1m0n00", "ANM_sd1m0n99" };
const char* mroom_obj_infoE1[6] = { "ANM_sd1m1n00", "ANM_sd1m1n60", "ANM_sd1m1n30", "ANM_sd1m1n50", "ANM_sd1m1n00", "ANM_sd1m1n99" };
const char* mroom_obj_infoE2[6] = { "ANM_sd1m2n00", "ANM_sd1m2n60", "ANM_sd1m2n99", "ANM_sd1m2n00", "ANM_sd1m2n00", "ANM_sd1m2n99" };
const char* mroom_obj_infoE3[6] = { "ANM_sd1m3n00", "ANM_sd1m3n00", "ANM_sd1m3n00", "ANM_sd1m3n00", "ANM_sd1m3n00", "ANM_sd1m3n99" };
const char* mroom_obj_infoE4[6] = { "ANM_sd1m4n00", "ANM_sd1m4n50", "ANM_sd1m4n00", "ANM_sd1m4n00", "ANM_sd1m4n00", "ANM_sd1m4n99" };
const char* mroom_obj_infoE5[6] = { "ANM_sd1m5n00", "ANM_sd1m5n00", "ANM_sd1m5n00", "ANM_sd1m5n00", "ANM_sd1m5n00", "ANM_sd1m5n00" };
const char* mroom_obj_infoE6[6] = { "ANM_sd1m6n00", "ANM_sd1m6n00", "ANM_sd1m6n00", "ANM_sd1m6n00", "ANM_sd1m6n00", "ANM_sd1m6n00" };
const char* lroom_obj_infoE0[6] = { "ANM_sd1l0n20", "ANM_sd1l0n30", "ANM_sd1l0n00", "ANM_sd1l0n00", "ANM_sd1l0n00", "ANM_sd1l0n00" };
const char* lroom_obj_infoE1[6] = { "ANM_sd1l1n00", "ANM_sd1l1n00", "ANM_sd1l1n00", "ANM_sd1l1n00", "ANM_sd1l1n00", "ANM_sd1l1n00" };
const char* lroom_obj_infoE2[6] = { "ANM_sd1l2n00", "ANM_sd1l2n01", "ANM_sd1l2n00", "ANM_sd1l2n00", "ANM_sd1l2n00", "ANM_sd1l2n00" };
const char* lroom_obj_infoE3[6] = { "ANM_sd1l3n00", "ANM_sd1l3n01", "ANM_sd1l3n00", "ANM_sd1l3n00", "ANM_sd1l3n00", "ANM_sd1l3n00" };
const char* lroom_obj_infoE4[6] = { "ANM_sd1l4n00", "ANM_sd1l4n00", "ANM_sd1l4n00", "ANM_sd1l4n00", "ANM_sd1l4n00", "ANM_sd1l4n00" };
const char* lroom_obj_infoE5[6] = { "ANM_sd1l5n00", "ANM_sd1l5n00", "ANM_sd1l5n00", "ANM_sd1l5n00", "ANM_sd1l5n00", "ANM_sd1l5n00" };
const char* lroom_obj_infoE6[6] = { "ANM_sd1l6n00", "ANM_sd1l6n00", "ANM_sd1l6n00", "ANM_sd1l6n00", "ANM_sd1l6n00", "ANM_sd1l6n00" };
ROOM_INFO sroom_infoE0[23] = {
    { sroom_obj_infoE0, 6, 1, 3.1415927f }, { sroom_obj_infoE0, 6, 2, 0.0f },         { sroom_obj_infoE0, 6, 8, -1.5707964f }, { sroom_obj_infoE0, 6, 4, 1.5707964f },
    { sroom_obj_infoE1, 6, 3, 0.0f },       { sroom_obj_infoE1, 6, 12, 1.5707964f },  { sroom_obj_infoE2, 6, 9, -1.5707964f }, { sroom_obj_infoE2, 6, 10, 0.0f },
    { sroom_obj_infoE2, 6, 6, 1.5707964f }, { sroom_obj_infoE2, 6, 5, 3.1415927f },   { sroom_obj_infoE3, 6, 11, 0.0f },       { sroom_obj_infoE3, 6, 14, 1.5707964f },
    { sroom_obj_infoE3, 6, 7, 3.1415927f }, { sroom_obj_infoE3, 6, 13, -1.5707964f }, { sroom_obj_infoE4, 6, 15, 0.0f },       { sroom_obj_infoE5, 6, 17, 3.1415927f },
    { sroom_obj_infoE5, 6, 18, 0.0f },      { sroom_obj_infoE5, 6, 24, -1.5707964f }, { sroom_obj_infoE5, 6, 20, 1.5707964f }, { sroom_obj_infoE6, 6, 33, 3.1415927f },
    { sroom_obj_infoE6, 6, 34, 0.0f },      { sroom_obj_infoE6, 6, 40, -1.5707964f }, { sroom_obj_infoE6, 6, 36, 1.5707964f },
};
ROOM_INFO mroom_infoE0[23] = {
    { mroom_obj_infoE0, 6, 1, 3.1415927f }, { mroom_obj_infoE0, 6, 2, 0.0f },         { mroom_obj_infoE0, 6, 8, -1.5707964f }, { mroom_obj_infoE0, 6, 4, 1.5707964f },
    { mroom_obj_infoE1, 6, 3, 0.0f },       { mroom_obj_infoE1, 6, 12, 1.5707964f },  { mroom_obj_infoE2, 6, 9, -1.5707964f }, { mroom_obj_infoE2, 6, 10, 0.0f },
    { mroom_obj_infoE2, 6, 6, 1.5707964f }, { mroom_obj_infoE2, 6, 5, 3.1415927f },   { mroom_obj_infoE3, 6, 11, 0.0f },       { mroom_obj_infoE3, 6, 14, 1.5707964f },
    { mroom_obj_infoE3, 6, 7, 3.1415927f }, { mroom_obj_infoE3, 6, 13, -1.5707964f }, { mroom_obj_infoE4, 6, 15, 0.0f },       { mroom_obj_infoE5, 6, 17, 3.1415927f },
    { mroom_obj_infoE5, 6, 18, 0.0f },      { mroom_obj_infoE5, 6, 24, -1.5707964f }, { mroom_obj_infoE5, 6, 20, 1.5707964f }, { mroom_obj_infoE6, 6, 33, 3.1415927f },
    { mroom_obj_infoE6, 6, 34, 0.0f },      { mroom_obj_infoE6, 6, 40, -1.5707964f }, { mroom_obj_infoE6, 6, 36, 1.5707964f },
};
ROOM_INFO lroom_infoE0[23] = {
    { lroom_obj_infoE0, 6, 1, 3.1415927f }, { lroom_obj_infoE0, 6, 2, 0.0f },         { lroom_obj_infoE0, 6, 8, -1.5707964f }, { lroom_obj_infoE0, 6, 4, 1.5707964f },
    { lroom_obj_infoE1, 6, 3, 0.0f },       { lroom_obj_infoE1, 6, 12, 1.5707964f },  { lroom_obj_infoE2, 6, 9, -1.5707964f }, { lroom_obj_infoE2, 6, 10, 0.0f },
    { lroom_obj_infoE2, 6, 6, 1.5707964f }, { lroom_obj_infoE2, 6, 5, 3.1415927f },   { lroom_obj_infoE3, 6, 11, 0.0f },       { lroom_obj_infoE3, 6, 14, 1.5707964f },
    { lroom_obj_infoE3, 6, 7, 3.1415927f }, { lroom_obj_infoE3, 6, 13, -1.5707964f }, { lroom_obj_infoE4, 6, 15, 0.0f },       { lroom_obj_infoE5, 6, 17, 3.1415927f },
    { lroom_obj_infoE5, 6, 18, 0.0f },      { lroom_obj_infoE5, 6, 24, -1.5707964f }, { lroom_obj_infoE5, 6, 20, 1.5707964f }, { lroom_obj_infoE6, 6, 33, 3.1415927f },
    { lroom_obj_infoE6, 6, 34, 0.0f },      { lroom_obj_infoE6, 6, 40, -1.5707964f }, { lroom_obj_infoE6, 6, 36, 1.5707964f },
};
const char* sroom_obj_infoE01[6] = { "ANM_sd2s0n00", "ANM_sd2s0n30", "ANM_sd2s0n40", "ANM_sd2s0n00", "ANM_sd2s0n00", "ANM_sd2s0n00" };
const char* sroom_obj_infoE11[6] = { "ANM_sd2s1n00", "ANM_sd2s1n30", "ANM_sd2s1n50", "ANM_sd2s1n00", "ANM_sd2s1n00", "ANM_sd2s1n00" };
const char* sroom_obj_infoE21[6] = { "ANM_sd2s2n00", "ANM_sd2s2n01", "ANM_sd2s2n30", "ANM_sd2s2n00", "ANM_sd2s2n00", "ANM_sd2s2n00" };
const char* sroom_obj_infoE31[6] = { "ANM_sd2s3n00", "ANM_sd2s3n30", "ANM_sd2s3n40", "ANM_sd2s3n00", "ANM_sd2s3n00", "ANM_sd2s3n00" };
const char* sroom_obj_infoE41[6] = { "ANM_sd2s4n00", "ANM_sd2s4n40", "ANM_sd2s4n80", "ANM_sd2s4n00", "ANM_sd2s4n00", "ANM_sd2s4n00" };
const char* sroom_obj_infoE51[3] = { "ANM_sd2s5n00", "ANM_sd2s5n00", "ANM_sd2s5n00" };
const char* sroom_obj_infoE61[3] = { "ANM_sd2s6n00", "ANM_sd2s6n00", "ANM_sd2s6n00" };
const char* mroom_obj_infoE01[6] = { "ANM_sd2m0n00", "ANM_sd2m0n01", "ANM_sd2m0n30", "ANM_sd2m0n00", "ANM_sd2m0n00", "ANM_sd2m0n99" };
const char* mroom_obj_infoE11[6] = { "ANM_sd2m1n00", "ANM_sd2m1n30", "ANM_sd2m1n31", "ANM_sd2m1n00", "ANM_sd2m1n00", "ANM_sd2m1n99" };
const char* mroom_obj_infoE21[6] = { "ANM_sd2m2n00", "ANM_sd2m2n01", "ANM_sd2m2n02", "ANM_sd2m2n30", "ANM_sd2m2n00", "ANM_sd2m2n99" };
const char* mroom_obj_infoE31[6] = { "ANM_sd2m3n00", "ANM_sd2m3n00", "ANM_sd2m3n00", "ANM_sd2m3n00", "ANM_sd2m3n00", "ANM_sd2m3n99" };
const char* mroom_obj_infoE41[6] = { "ANM_sd2m4n00", "ANM_sd2m4n30", "ANM_sd2m4n50", "ANM_sd2m4n31", "ANM_sd2m4n00", "ANM_sd2m4n99" };
const char* mroom_obj_infoE51[6] = { "ANM_sd2m5n00", "ANM_sd2m5n00", "ANM_sd2m5n00", "ANM_sd2m5n00", "ANM_sd2m5n00", "ANM_sd2m5n00" };
const char* mroom_obj_infoE61[6] = { "ANM_sd2m6n00", "ANM_sd2m6n00", "ANM_sd2m6n00", "ANM_sd2m6n00", "ANM_sd2m6n00", "ANM_sd2m6n00" };
const char* lroom_obj_infoE01[6] = { "ANM_sd2l0n00", "ANM_sd2l0n20", "ANM_sd2l0n30", "ANM_sd2l0n00", "ANM_sd2l0n00", "ANM_sd2l0n00" };
const char* lroom_obj_infoE11[6] = { "ANM_sd2l1n00", "ANM_sd2l1n00", "ANM_sd2l1n00", "ANM_sd2l1n00", "ANM_sd2l1n00", "ANM_sd2l1n00" };
const char* lroom_obj_infoE21[6] = { "ANM_sd2l2n00", "ANM_sd2l2n01", "ANM_sd2l2n00", "ANM_sd2l2n00", "ANM_sd2l2n00", "ANM_sd2l2n00" };
const char* lroom_obj_infoE31[6] = { "ANM_sd2l3n00", "ANM_sd2l3n01", "ANM_sd2l3n00", "ANM_sd2l3n00", "ANM_sd2l3n00", "ANM_sd2l3n00" };
const char* lroom_obj_infoE41[6] = { "ANM_sd2l4n00", "ANM_sd2l4n00", "ANM_sd2l4n00", "ANM_sd2l4n00", "ANM_sd2l4n00", "ANM_sd2l4n00" };
const char* lroom_obj_infoE51[6] = { "ANM_sd2l5n00", "ANM_sd2l5n00", "ANM_sd2l5n00", "ANM_sd2l5n00", "ANM_sd2l5n00", "ANM_sd2l5n00" };
const char* lroom_obj_infoE61[6] = { "ANM_sd2l6n00", "ANM_sd2l6n00", "ANM_sd2l6n00", "ANM_sd2l6n00", "ANM_sd2l6n00", "ANM_sd2l6n00" };
ROOM_INFO sroom_infoE1[23] = {
    { sroom_obj_infoE01, 6, 1, 3.1415927f },   { sroom_obj_infoE01, 6, 2, 0.0f },         { sroom_obj_infoE01, 6, 8, -1.5707964f },
    { sroom_obj_infoE01, 6, 4, 1.5707964f },   { sroom_obj_infoE11, 6, 3, 0.0f },         { sroom_obj_infoE11, 6, 12, 1.5707964f },
    { sroom_obj_infoE21, 6, 9, -1.5707964f },  { sroom_obj_infoE21, 6, 10, 0.0f },        { sroom_obj_infoE21, 6, 6, 1.5707964f },
    { sroom_obj_infoE21, 6, 5, 3.1415927f },   { sroom_obj_infoE31, 6, 11, 0.0f },        { sroom_obj_infoE31, 6, 14, 1.5707964f },
    { sroom_obj_infoE31, 6, 7, 3.1415927f },   { sroom_obj_infoE31, 6, 13, -1.5707964f }, { sroom_obj_infoE41, 6, 15, 0.0f },
    { sroom_obj_infoE51, 3, 17, 3.1415927f },  { sroom_obj_infoE51, 3, 18, 0.0f },        { sroom_obj_infoE51, 3, 24, -1.5707964f },
    { sroom_obj_infoE51, 3, 20, 1.5707964f },  { sroom_obj_infoE61, 3, 33, 3.1415927f },  { sroom_obj_infoE61, 3, 34, 0.0f },
    { sroom_obj_infoE61, 3, 40, -1.5707964f }, { sroom_obj_infoE61, 3, 36, 1.5707964f },
};
ROOM_INFO mroom_infoE1[23] = {
    { mroom_obj_infoE01, 6, 1, 3.1415927f },   { mroom_obj_infoE01, 6, 2, 0.0f },         { mroom_obj_infoE01, 6, 8, -1.5707964f },
    { mroom_obj_infoE01, 6, 4, 1.5707964f },   { mroom_obj_infoE11, 6, 3, 0.0f },         { mroom_obj_infoE11, 6, 12, 1.5707964f },
    { mroom_obj_infoE21, 6, 9, -1.5707964f },  { mroom_obj_infoE21, 6, 10, 0.0f },        { mroom_obj_infoE21, 6, 6, 1.5707964f },
    { mroom_obj_infoE21, 6, 5, 3.1415927f },   { mroom_obj_infoE31, 6, 11, 0.0f },        { mroom_obj_infoE31, 6, 14, 1.5707964f },
    { mroom_obj_infoE31, 6, 7, 3.1415927f },   { mroom_obj_infoE31, 6, 13, -1.5707964f }, { mroom_obj_infoE41, 6, 15, 0.0f },
    { mroom_obj_infoE51, 6, 17, 3.1415927f },  { mroom_obj_infoE51, 6, 18, 0.0f },        { mroom_obj_infoE51, 6, 24, -1.5707964f },
    { mroom_obj_infoE51, 6, 20, 1.5707964f },  { mroom_obj_infoE61, 6, 33, 3.1415927f },  { mroom_obj_infoE61, 6, 34, 0.0f },
    { mroom_obj_infoE61, 6, 40, -1.5707964f }, { mroom_obj_infoE61, 6, 36, 1.5707964f },
};
ROOM_INFO lroom_infoE1[23] = {
    { lroom_obj_infoE01, 6, 1, 3.1415927f },   { lroom_obj_infoE01, 6, 2, 0.0f },         { lroom_obj_infoE01, 6, 8, -1.5707964f },
    { lroom_obj_infoE01, 6, 4, 1.5707964f },   { lroom_obj_infoE11, 6, 3, 0.0f },         { lroom_obj_infoE11, 6, 12, 1.5707964f },
    { lroom_obj_infoE21, 6, 9, -1.5707964f },  { lroom_obj_infoE21, 6, 10, 0.0f },        { lroom_obj_infoE21, 6, 6, 1.5707964f },
    { lroom_obj_infoE21, 6, 5, 3.1415927f },   { lroom_obj_infoE31, 6, 11, 0.0f },        { lroom_obj_infoE31, 6, 14, 1.5707964f },
    { lroom_obj_infoE31, 6, 7, 3.1415927f },   { lroom_obj_infoE31, 6, 13, -1.5707964f }, { lroom_obj_infoE41, 6, 15, 0.0f },
    { lroom_obj_infoE51, 6, 17, 3.1415927f },  { lroom_obj_infoE51, 6, 18, 0.0f },        { lroom_obj_infoE51, 6, 24, -1.5707964f },
    { lroom_obj_infoE51, 6, 20, 1.5707964f },  { lroom_obj_infoE61, 6, 33, 3.1415927f },  { lroom_obj_infoE61, 6, 34, 0.0f },
    { lroom_obj_infoE61, 6, 40, -1.5707964f }, { lroom_obj_infoE61, 6, 36, 1.5707964f },
};
const char* sroom_obj_infoE02[6] = { "ANM_sd3s0n00", "ANM_sd3s0n40", "ANM_sd3s0n00", "ANM_sd3s0n00", "ANM_sd3s0n00", "ANM_sd3s0n00" };
const char* sroom_obj_infoE12[6] = { "ANM_sd3s1n00", "ANM_sd3s1n01", "ANM_sd3s1n00", "ANM_sd3s1n00", "ANM_sd3s1n00", "ANM_sd3s1n00" };
const char* sroom_obj_infoE22[6] = { "ANM_sd3s2n00", "ANM_sd3s2n40", "ANM_sd3s2n00", "ANM_sd3s2n00", "ANM_sd3s2n00", "ANM_sd3s2n00" };
const char* sroom_obj_infoE32[6] = { "ANM_sd3s3n00", "ANM_sd3s3n30", "ANM_sd3s3n00", "ANM_sd3s3n00", "ANM_sd3s3n00", "ANM_sd3s3n00" };
const char* sroom_obj_infoE42[6] = { "ANM_sd3s4n00", "ANM_sd3s4n01", "ANM_sd3s4n00", "ANM_sd3s4n00", "ANM_sd3s4n00", "ANM_sd3s4n00" };
const char* sroom_obj_infoE52[6] = { "ANM_sd3s5n00", "ANM_sd3s5n00", "ANM_sd3s5n00", "ANM_sd3s5n00", "ANM_sd3s5n00", "ANM_sd3s5n00" };
const char* sroom_obj_infoE62[6] = { "ANM_sd3s6n00", "ANM_sd3s6n00", "ANM_sd3s6n00", "ANM_sd3s6n00", "ANM_sd3s6n00", "ANM_sd3s6n00" };
const char* mroom_obj_infoE02[6] = { "ANM_sd3m0n00", "ANM_sd3m0n30", "ANM_sd3m0n00", "ANM_sd3m0n00", "ANM_sd3m0n00", "ANM_sd3m0n99" };
const char* mroom_obj_infoE12[6] = { "ANM_sd3m1n00", "ANM_sd3m1n30", "ANM_sd3m1n00", "ANM_sd3m1n00", "ANM_sd3m1n00", "ANM_sd3m1n99" };
const char* mroom_obj_infoE22[6] = { "ANM_sd3m2n00", "ANM_sd3m2n01", "ANM_sd3m2n02", "ANM_sd3m2n00", "ANM_sd3m2n00", "ANM_sd3m2n99" };
const char* mroom_obj_infoE32[6] = { "ANM_sd3m3n00", "ANM_sd3m3n30", "ANM_sd3m3n00", "ANM_sd3m3n00", "ANM_sd3m3n00", "ANM_sd3m3n99" };
const char* mroom_obj_infoE42[6] = { "ANM_sd3m4n00", "ANM_sd3m4n01", "ANM_sd3m4n30", "ANM_sd3m4n31", "ANM_sd3m4n50", "ANM_sd3m4n99" };
const char* mroom_obj_infoE52[6] = { "ANM_sd3m5n00", "ANM_sd3m5n00", "ANM_sd3m5n00", "ANM_sd3m5n00", "ANM_sd3m5n00", "ANM_sd3m5n00" };
const char* mroom_obj_infoE62[6] = { "ANM_sd3m6n00", "ANM_sd3m6n00", "ANM_sd3m6n00", "ANM_sd3m6n00", "ANM_sd3m6n00", "ANM_sd3m6n00" };
const char* lroom_obj_infoE02[6] = { "ANM_sd3l0n00", "ANM_sd3l0n01", "ANM_sd3l0n30", "ANM_sd3l0n00", "ANM_sd3l0n00", "ANM_sd3l0n00" };
const char* lroom_obj_infoE12[6] = { "ANM_sd3l1n00", "ANM_sd3l1n30", "ANM_sd3l1n31", "ANM_sd3l1n00", "ANM_sd3l1n00", "ANM_sd3l1n00" };
const char* lroom_obj_infoE22[6] = { "ANM_sd3l2n00", "ANM_sd3l2n40", "ANM_sd3l2n00", "ANM_sd3l2n00", "ANM_sd3l2n00", "ANM_sd3l2n00" };
const char* lroom_obj_infoE32[6] = { "ANM_sd3l3n00", "ANM_sd3l3n01", "ANM_sd3l3n00", "ANM_sd3l3n00", "ANM_sd3l3n00", "ANM_sd3l3n00" };
const char* lroom_obj_infoE42[6] = { "ANM_sd3l4n00", "ANM_sd3l4n00", "ANM_sd3l4n00", "ANM_sd3l4n00", "ANM_sd3l4n00", "ANM_sd3l4n00" };
const char* lroom_obj_infoE52[6] = { "ANM_sd3l5n00", "ANM_sd3l5n00", "ANM_sd3l5n00", "ANM_sd3l5n00", "ANM_sd3l5n00", "ANM_sd3l5n00" };
const char* lroom_obj_infoE62[6] = { "ANM_sd3l6n00", "ANM_sd3l6n00", "ANM_sd3l6n00", "ANM_sd3l6n00", "ANM_sd3l6n00", "ANM_sd3l6n00" };
ROOM_INFO sroom_infoE2[23] = {
    { sroom_obj_infoE02, 6, 1, 3.1415927f },   { sroom_obj_infoE02, 6, 2, 0.0f },         { sroom_obj_infoE02, 6, 8, -1.5707964f },
    { sroom_obj_infoE02, 6, 4, 1.5707964f },   { sroom_obj_infoE12, 6, 3, 0.0f },         { sroom_obj_infoE12, 6, 12, 1.5707964f },
    { sroom_obj_infoE22, 6, 9, -1.5707964f },  { sroom_obj_infoE22, 6, 10, 0.0f },        { sroom_obj_infoE22, 6, 6, 1.5707964f },
    { sroom_obj_infoE22, 6, 5, 3.1415927f },   { sroom_obj_infoE32, 6, 11, 0.0f },        { sroom_obj_infoE32, 6, 14, 1.5707964f },
    { sroom_obj_infoE32, 6, 7, 3.1415927f },   { sroom_obj_infoE32, 6, 13, -1.5707964f }, { sroom_obj_infoE42, 6, 15, 0.0f },
    { sroom_obj_infoE52, 6, 17, 3.1415927f },  { sroom_obj_infoE52, 6, 18, 0.0f },        { sroom_obj_infoE52, 6, 24, -1.5707964f },
    { sroom_obj_infoE52, 6, 20, 1.5707964f },  { sroom_obj_infoE62, 6, 33, 3.1415927f },  { sroom_obj_infoE62, 6, 34, 0.0f },
    { sroom_obj_infoE62, 6, 40, -1.5707964f }, { sroom_obj_infoE62, 6, 36, 1.5707964f },
};
ROOM_INFO mroom_infoE2[23] = {
    { mroom_obj_infoE02, 6, 1, 3.1415927f },   { mroom_obj_infoE02, 6, 2, 0.0f },         { mroom_obj_infoE02, 6, 8, -1.5707964f },
    { mroom_obj_infoE02, 6, 4, 1.5707964f },   { mroom_obj_infoE12, 6, 3, 0.0f },         { mroom_obj_infoE12, 6, 12, 1.5707964f },
    { mroom_obj_infoE22, 6, 9, -1.5707964f },  { mroom_obj_infoE22, 6, 10, 0.0f },        { mroom_obj_infoE22, 6, 6, 1.5707964f },
    { mroom_obj_infoE22, 6, 5, 3.1415927f },   { mroom_obj_infoE32, 6, 11, 0.0f },        { mroom_obj_infoE32, 6, 14, 1.5707964f },
    { mroom_obj_infoE32, 6, 7, 3.1415927f },   { mroom_obj_infoE32, 6, 13, -1.5707964f }, { mroom_obj_infoE42, 6, 15, 0.0f },
    { mroom_obj_infoE52, 6, 17, 3.1415927f },  { mroom_obj_infoE52, 6, 18, 0.0f },        { mroom_obj_infoE52, 6, 24, -1.5707964f },
    { mroom_obj_infoE52, 6, 20, 1.5707964f },  { mroom_obj_infoE62, 6, 33, 3.1415927f },  { mroom_obj_infoE62, 6, 34, 0.0f },
    { mroom_obj_infoE62, 6, 40, -1.5707964f }, { mroom_obj_infoE62, 6, 36, 1.5707964f },
};
ROOM_INFO lroom_infoE2[23] = {
    { lroom_obj_infoE02, 6, 1, 3.1415927f },   { lroom_obj_infoE02, 6, 2, 0.0f },         { lroom_obj_infoE02, 6, 8, -1.5707964f },
    { lroom_obj_infoE02, 6, 4, 1.5707964f },   { lroom_obj_infoE12, 6, 3, 0.0f },         { lroom_obj_infoE12, 6, 12, 1.5707964f },
    { lroom_obj_infoE22, 6, 9, -1.5707964f },  { lroom_obj_infoE22, 6, 10, 0.0f },        { lroom_obj_infoE22, 6, 6, 1.5707964f },
    { lroom_obj_infoE22, 6, 5, 3.1415927f },   { lroom_obj_infoE32, 6, 11, 0.0f },        { lroom_obj_infoE32, 6, 14, 1.5707964f },
    { lroom_obj_infoE32, 6, 7, 3.1415927f },   { lroom_obj_infoE32, 6, 13, -1.5707964f }, { lroom_obj_infoE42, 6, 15, 0.0f },
    { lroom_obj_infoE52, 6, 17, 3.1415927f },  { lroom_obj_infoE52, 6, 18, 0.0f },        { lroom_obj_infoE52, 6, 24, -1.5707964f },
    { lroom_obj_infoE52, 6, 20, 1.5707964f },  { lroom_obj_infoE62, 6, 33, 3.1415927f },  { lroom_obj_infoE62, 6, 34, 0.0f },
    { lroom_obj_infoE62, 6, 40, -1.5707964f }, { lroom_obj_infoE62, 6, 36, 1.5707964f },
};
const char* sroom_obj_infoE04[6] = { "ANM_sd5s0n00", "ANM_sd5s0n01", "ANM_sd5s0n40", "ANM_sd5s0n00", "ANM_sd5s0n00", "ANM_sd5s0n00" };
const char* sroom_obj_infoE14[6] = { "ANM_sd5s1n00", "ANM_sd5s1n30", "ANM_sd5s1n40", "ANM_sd5s1n00", "ANM_sd5s1n00", "ANM_sd5s1n00" };
const char* sroom_obj_infoE24[6] = { "ANM_sd5s2n00", "ANM_sd5s2n30", "ANM_sd5s2n00", "ANM_sd5s2n00", "ANM_sd5s2n00", "ANM_sd5s2n00" };
const char* sroom_obj_infoE34[6] = { "ANM_sd5s3n00", "ANM_sd5s3n40", "ANM_sd5s3n00", "ANM_sd5s3n00", "ANM_sd5s3n00", "ANM_sd5s3n00" };
const char* sroom_obj_infoE44[6] = { "ANM_sd5s4n00", "ANM_sd5s4n40", "ANM_sd5s4n00", "ANM_sd5s4n00", "ANM_sd5s4n00", "ANM_sd5s4n00" };
const char* sroom_obj_infoE54[6] = { "ANM_sd5s5n00", "ANM_sd5s5n00", "ANM_sd5s5n00", "ANM_sd5s5n00", "ANM_sd5s5n00", "ANM_sd5s5n00" };
const char* sroom_obj_infoE64[6] = { "ANM_sd5s6n00", "ANM_sd5s6n00", "ANM_sd5s6n00", "ANM_sd5s6n00", "ANM_sd5s6n00", "ANM_sd5s6n00" };
const char* mroom_obj_infoE04[6] = { "ANM_sd5m0n00", "ANM_sd5m0n01", "ANM_sd5m0n00", "ANM_sd5m0n00", "ANM_sd5m0n00", "ANM_sd5m0n99" };
const char* mroom_obj_infoE14[6] = { "ANM_sd5m1n00", "ANM_sd5m1n30", "ANM_sd5m1n00", "ANM_sd5m1n00", "ANM_sd5m1n00", "ANM_sd5m1n99" };
const char* mroom_obj_infoE24[6] = { "ANM_sd5m2n00", "ANM_sd5m2n01", "ANM_sd5m2n02", "ANM_sd5m2n00", "ANM_sd5m2n00", "ANM_sd5m2n99" };
const char* mroom_obj_infoE34[6] = { "ANM_sd5m3n00", "ANM_sd5m3n01", "ANM_sd5m3n00", "ANM_sd5m3n00", "ANM_sd5m3n00", "ANM_sd5m3n99" };
const char* mroom_obj_infoE44[6] = { "ANM_sd5m4n00", "ANM_sd5m4n30", "ANM_sd5m4n31", "ANM_sd5m4n00", "ANM_sd5m4n00", "ANM_sd5m4n99" };
const char* mroom_obj_infoE54[6] = { "ANM_sd5m5n00", "ANM_sd5m5n00", "ANM_sd5m5n00", "ANM_sd5m5n00", "ANM_sd5m5n00", "ANM_sd5m5n00" };
const char* mroom_obj_infoE64[6] = { "ANM_sd5m6n00", "ANM_sd5m6n00", "ANM_sd5m6n00", "ANM_sd5m6n00", "ANM_sd5m6n00", "ANM_sd5m6n00" };
const char* lroom_obj_infoE04[6] = { "ANM_sd5l0n00", "ANM_sd5l0n01", "ANM_sd5l0n30", "ANM_sd5l0n00", "ANM_sd5l0n00", "ANM_sd5l0n00" };
const char* lroom_obj_infoE14[6] = { "ANM_sd5l1n00", "ANM_sd5l1n30", "ANM_sd5l1n31", "ANM_sd5l1n00", "ANM_sd5l1n00", "ANM_sd5l1n00" };
const char* lroom_obj_infoE24[6] = { "ANM_sd5l2n00", "ANM_sd5l2n40", "ANM_sd5l2n00", "ANM_sd5l2n00", "ANM_sd5l2n00", "ANM_sd5l2n00" };
const char* lroom_obj_infoE34[6] = { "ANM_sd5l3n00", "ANM_sd5l3n01", "ANM_sd5l3n00", "ANM_sd5l3n00", "ANM_sd5l3n00", "ANM_sd5l3n00" };
const char* lroom_obj_infoE44[6] = { "ANM_sd5l4n00", "ANM_sd5l4n00", "ANM_sd5l4n00", "ANM_sd5l4n00", "ANM_sd5l4n00", "ANM_sd5l4n00" };
const char* lroom_obj_infoE54[6] = { "ANM_sd5l5n00", "ANM_sd5l5n00", "ANM_sd5l5n00", "ANM_sd5l5n00", "ANM_sd5l5n00", "ANM_sd5l5n00" };
const char* lroom_obj_infoE64[6] = { "ANM_sd5l6n00", "ANM_sd5l6n00", "ANM_sd5l6n00", "ANM_sd5l6n00", "ANM_sd5l6n00", "ANM_sd5l6n00" };
ROOM_INFO sroom_infoE4[23] = {
    { sroom_obj_infoE04, 6, 1, 3.1415927f },   { sroom_obj_infoE04, 6, 2, 0.0f },         { sroom_obj_infoE04, 6, 8, -1.5707964f },
    { sroom_obj_infoE04, 6, 4, 1.5707964f },   { sroom_obj_infoE14, 6, 3, 0.0f },         { sroom_obj_infoE14, 6, 12, 1.5707964f },
    { sroom_obj_infoE24, 6, 9, -1.5707964f },  { sroom_obj_infoE24, 6, 10, 0.0f },        { sroom_obj_infoE24, 6, 6, 1.5707964f },
    { sroom_obj_infoE24, 6, 5, 3.1415927f },   { sroom_obj_infoE34, 6, 11, 0.0f },        { sroom_obj_infoE34, 6, 14, 1.5707964f },
    { sroom_obj_infoE34, 6, 7, 3.1415927f },   { sroom_obj_infoE34, 6, 13, -1.5707964f }, { sroom_obj_infoE44, 6, 15, 0.0f },
    { sroom_obj_infoE54, 6, 17, 3.1415927f },  { sroom_obj_infoE54, 6, 18, 0.0f },        { sroom_obj_infoE54, 6, 24, -1.5707964f },
    { sroom_obj_infoE54, 6, 20, 1.5707964f },  { sroom_obj_infoE64, 6, 33, 3.1415927f },  { sroom_obj_infoE64, 6, 34, 0.0f },
    { sroom_obj_infoE64, 6, 40, -1.5707964f }, { sroom_obj_infoE64, 6, 36, 1.5707964f },
};
ROOM_INFO mroom_infoE4[23] = {
    { mroom_obj_infoE04, 6, 1, 3.1415927f },   { mroom_obj_infoE04, 6, 2, 0.0f },         { mroom_obj_infoE04, 6, 8, -1.5707964f },
    { mroom_obj_infoE04, 6, 4, 1.5707964f },   { mroom_obj_infoE14, 6, 3, 0.0f },         { mroom_obj_infoE14, 6, 12, 1.5707964f },
    { mroom_obj_infoE24, 6, 9, -1.5707964f },  { mroom_obj_infoE24, 6, 10, 0.0f },        { mroom_obj_infoE24, 6, 6, 1.5707964f },
    { mroom_obj_infoE24, 6, 5, 3.1415927f },   { mroom_obj_infoE34, 6, 11, 0.0f },        { mroom_obj_infoE34, 6, 14, 1.5707964f },
    { mroom_obj_infoE34, 6, 7, 3.1415927f },   { mroom_obj_infoE34, 6, 13, -1.5707964f }, { mroom_obj_infoE44, 6, 15, 0.0f },
    { mroom_obj_infoE54, 6, 17, 3.1415927f },  { mroom_obj_infoE54, 6, 18, 0.0f },        { mroom_obj_infoE54, 6, 24, -1.5707964f },
    { mroom_obj_infoE54, 6, 20, 1.5707964f },  { mroom_obj_infoE64, 6, 33, 3.1415927f },  { mroom_obj_infoE64, 6, 34, 0.0f },
    { mroom_obj_infoE64, 6, 40, -1.5707964f }, { mroom_obj_infoE64, 6, 36, 1.5707964f },
};
ROOM_INFO lroom_infoE4[23] = {
    { lroom_obj_infoE04, 6, 1, 3.1415927f },   { lroom_obj_infoE04, 6, 2, 0.0f },         { lroom_obj_infoE04, 6, 8, -1.5707964f },
    { lroom_obj_infoE04, 6, 4, 1.5707964f },   { lroom_obj_infoE14, 6, 3, 0.0f },         { lroom_obj_infoE14, 6, 12, 1.5707964f },
    { lroom_obj_infoE24, 6, 9, -1.5707964f },  { lroom_obj_infoE24, 6, 10, 0.0f },        { lroom_obj_infoE24, 6, 6, 1.5707964f },
    { lroom_obj_infoE24, 6, 5, 3.1415927f },   { lroom_obj_infoE34, 6, 11, 0.0f },        { lroom_obj_infoE34, 6, 14, 1.5707964f },
    { lroom_obj_infoE34, 6, 7, 3.1415927f },   { lroom_obj_infoE34, 6, 13, -1.5707964f }, { lroom_obj_infoE44, 6, 15, 0.0f },
    { lroom_obj_infoE54, 6, 17, 3.1415927f },  { lroom_obj_infoE54, 6, 18, 0.0f },        { lroom_obj_infoE54, 6, 24, -1.5707964f },
    { lroom_obj_infoE54, 6, 20, 1.5707964f },  { lroom_obj_infoE64, 6, 33, 3.1415927f },  { lroom_obj_infoE64, 6, 34, 0.0f },
    { lroom_obj_infoE64, 6, 40, -1.5707964f }, { lroom_obj_infoE64, 6, 36, 1.5707964f },
};

class DUNGEON_ATTRB {
public:
    /* 0x0 */ int tpFlag;
    /* 0x4 */ int dungeonType;
}; /* size 0x8 */

ROOMDATA D0001_room[10] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 12, 10, 0, 2, 0, 0, 1, 14, 0, 0, 0, 0, 20, 0, 2, 3, 0 },
    { 0, 2, 8, 16, 0, 0, 0, 0, 6, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 0, 3, 28, 14, 0, 1, 0, 0, 2, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 0, 4, 30, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 }, { 1, 0, 18, 22, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 18, 14, 0, 1, 0, 0, 3, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },     { 1, 2, 26, 14, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 3, 10, 14, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 1, 4, 18, 6, 14, 1, 0, 1, 5, 2, 0, 0, 0, 0, 20, 1, 20, 20, 3211265 },
};
GIMMICKDATA D0001_gim[15] = {
    { 0, 2, 7500, 13500, 0, 0, 4456504, 2 },  { 0, 4, 24046, 9000, 2, 4, 0, 0 },  { 0, 0, 15093, 21046, 0, 0, 5373957, 1 }, { 1, 1, 16640, 13171, 2, 3, 0, 1 },
    { 1, 1, 16640, 13453, 2, 0, 0, 0 },       { 1, 1, 16921, 13734, 2, 1, 0, 0 }, { 1, 1, 16500, 13781, 2, 2, 0, 0 },       { 0, 0, 14765, 21046, 3, 1, 0, 1 },
    { 1, 2, 22875, 13546, 2, 5, 0, 0 },       { 1, 3, 10500, 13734, 2, 6, 0, 0 }, { 1, 0, 16640, 19828, 2, 7, 0, 0 },       { 1, 2, 22546, 13546, 0, 0, 5373957, 0 },
    { 1, 3, 10171, 13500, 0, 0, 5373953, 0 }, { 1, 3, 11906, 13500, 1, 0, 0, 0 }, { 1, 2, 21093, 13500, 1, 0, 0, 0 },
};
DUNGEON_ATTRB D0021;
ROOMDATA D0021_room[20] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 2, 0 },
    { 0, 2, 24, 18, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 1, 3, 0 },    { 0, 3, 32, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 4, 20, 2, 0, 2, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 5, 20, 0 },     { 0, 5, 12, 6, 13, 1, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 1, 0, 29, 8, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },  { 1, 1, 21, 6, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 0, 0 },
    { 1, 2, 17, 8, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 1, 0 },    { 1, 3, 17, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },
    { 1, 4, 15, 16, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 5, 6, 0 },    { 1, 5, 11, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 1, 6, 23, 16, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 4, 20, 0 },    { 1, 7, 25, 24, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 0, 28, 12, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 2, 1, 26, 16, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 20, 2, 20, 0 },
    { 2, 2, 18, 16, 5, 1, 0, 0, 2, 12, 0, 0, 0, 0, 20, 20, 3, 1, 0 },   { 2, 3, 10, 16, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 4, 5, 20, 2, 0 },
    { 2, 4, 10, 8, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },    { 2, 5, 10, 24, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
};
GIMMICKDATA D0021_gim[10] = {
    { 0, 3, 25500, 16593, 0, 0, 0, 3 }, { 1, 5, 9750, 15046, 0, 0, 0, 2 },  { 0, 5, 12046, 7359, 3, 4, 0, 2 },  { 2, 2, 16546, 15000, 2, 3, 0, 0 },
    { 0, 0, 15093, 20953, 2, 0, 0, 1 }, { 2, 2, 18468, 14953, 2, 1, 0, 2 }, { 2, 2, 16218, 15000, 2, 2, 0, 2 }, { 2, 2, 17484, 13968, 2, 4, 0, 3 },
    { 2, 2, 17671, 15796, 2, 5, 0, 3 }, { 2, 1, 19875, 15046, 3, 6, 0, 0 },
};
DUNGEON_ATTRB D0031;
ROOMDATA D0031_room[38] = {
    { 0, 0, 19, 6, 12, 0, 0, 0, 1, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 0, 1, 17, 10, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 0, 20, 20, 2, 0 },
    { 0, 2, 25, 12, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 6, 3, 1, 20, 0 },     { 0, 3, 25, 16, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },
    { 0, 4, 23, 20, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 5, 20, 0 },    { 0, 5, 19, 22, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 0, 6, 25, 8, 1, 0, 1, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 1, 0, 20, 24, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 1, 4, 18, 1, 2, 1, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 0, 0 },     { 1, 2, 8, 10, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },
    { 1, 3, 8, 2, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 2, 20, 6, 0 },     { 1, 4, 16, 12, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 5, 4, 12, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },    { 1, 6, 16, 4, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 0, 16, 6, 12, 0, 0, 0, 2, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },  { 2, 1, 20, 6, 3, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 0, 20, 0 },
    { 2, 2, 18, 10, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 1, 20, 3, 20, 0 },    { 2, 3, 10, 10, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 4, 20, 2, 0 },
    { 2, 4, 10, 18, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 5, 0 },    { 2, 5, 18, 20, 3, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 4, 20, 0 },
    { 2, 6, 18, 24, 12, 0, 0, 0, 0, 33, 0, 0, 0, 0, 5, 20, 20, 20, 0 }, { 2, 7, 12, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 3, 0, 18, 16, 12, 0, 0, 0, 3, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 3, 1, 18, 20, 2, 0, 2, 0, 0, 9, 0, 0, 0, 0, 0, 20, 20, 2, 0 },
    { 3, 2, 22, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 3, 3, 22, 10, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 5, 20, 0 },
    { 3, 5, 18, 12, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 3, 0 },   { 3, 6, 14, 12, 2, 0, 2, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 5, 0 },
    { 3, 7, 14, 16, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 6, 8, 20, 20, 0 },    { 3, 8, 14, 20, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 4, 0, 18, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 5, 20, 20, 20, 0 }, { 4, 1, 16, 20, 5, 1, 0, 0, 4, 3, 0, 0, 0, 0, 2, 5, 20, 20, 0 },
    { 4, 2, 16, 12, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 6, 7, 0 },    { 4, 3, 14, 28, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 4, 4, 22, 28, 2, 0, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },   { 4, 5, 18, 28, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 1, 0, 3, 4, 0 },
    { 4, 6, 8, 12, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },    { 4, 7, 24, 12, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
};
GIMMICKDATA D0031_gim[10] = {
    { 4, 1, 15000, 18421, 2, 2, 0, 0 }, { 4, 5, 15000, 21421, 3, 6, 0, 0 }, { 4, 1, 15000, 17625, 2, 3, 0, 1 }, { 2, 7, 10546, 6234, 0, 0, 0, 1 },
    { 4, 3, 12000, 22500, 0, 0, 0, 2 }, { 1, 4, 13500, 10500, 0, 0, 0, 3 }, { 4, 1, 14718, 17578, 2, 4, 0, 1 }, { 4, 1, 15000, 16218, 2, 1, 0, 1 },
    { 0, 0, 15796, 5953, 2, 0, 0, 0 },  { 0, 2, 20250, 10500, 3, 4, 0, 3 },
};
DUNGEON_ATTRB D0041;
ROOMDATA D0041_room[17] = {
    { 0, 0, 17, 33, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 15, 25, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 17, 21, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 0, 4, 17, 17, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 13, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 1, 3, 15, 5, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 1, 4, 23, 9, 2, 2, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },    { 1, 5, 11, 15, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },
    { 1, 6, 17, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 1, 7, 3, 13, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 2, 3, 16, 6, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 2, 20, 4, 0 },
    { 2, 4, 24, 6, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
};
GIMMICKDATA D0041_gim[5] = {
    { 2, 2, 15093, 12656, 2, 0, 0, 1 }, { 2, 1, 15093, 16875, 3, 6, 0, 0 }, { 2, 2, 15046, 15093, 2, 1, 0, 0 },
    { 2, 2, 15234, 14109, 2, 2, 0, 1 }, { 2, 2, 14625, 13781, 2, 3, 0, 1 },
};
DUNGEON_ATTRB D0051;
ROOMDATA D0051_room[35] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 18, 22, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },
    { 0, 2, 14, 22, 2, 0, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },    { 0, 3, 16, 14, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 1, 20, 20, 0 },
    { 0, 4, 10, 22, 2, 0, 2, 0, 0, 11, 0, 0, 0, 0, 7, 9, 20, 2, 0 },     { 0, 5, 22, 22, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 0, 6, 26, 22, 2, 0, 2, 0, 0, 7, 0, 0, 0, 0, 8, 11, 5, 20, 0 },     { 0, 7, 8, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 13, 4, 20, 20, 0 },
    { 0, 8, 24, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 12, 6, 20, 20, 0 },    { 0, 9, 10, 26, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 0, 10, 16, 6, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 13, 12, 0 },   { 0, 11, 26, 26, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 0, 12, 24, 6, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 8, 10, 20, 0 },    { 0, 13, 8, 6, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 10, 0 },
    { 1, 0, 26, 18, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 4, 20, 20, 0 },  { 1, 1, 18, 22, 1, 0, 1, 0, 0, 13, 0, 0, 0, 0, 7, 20, 3, 2, 0 },
    { 1, 2, 22, 22, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 4, 0 },    { 1, 3, 14, 22, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },
    { 1, 4, 26, 22, 1, 0, 1, 0, 0, 7, 0, 0, 0, 0, 0, 9, 2, 20, 0 },      { 1, 5, 10, 22, 1, 0, 1, 0, 0, 11, 0, 0, 0, 0, 6, 8, 20, 3, 0 },
    { 1, 6, 10, 18, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 1, 7, 16, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 1, 20, 20, 0 },
    { 1, 8, 8, 26, 2, 1, 2, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },     { 1, 9, 24, 26, 2, 1, 2, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 10, 16, 6, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 7, 12, 11, 0 },   { 1, 11, 24, 6, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 13, 20, 10, 20, 0 },
    { 1, 12, 8, 6, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 14, 20, 20, 10, 0 },    { 1, 13, 26, 2, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 11, 20, 20, 0 },
    { 1, 14, 10, 2, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 12, 20, 20, 0 }, { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 0, 2, 20, 0 },     { 2, 2, 12, 24, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 1, 0 },
    { 2, 3, 8, 24, 2, 0, 2, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 2, 0 },      { 2, 4, 6, 16, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 5, 3, 20, 20, 0 },
    { 2, 5, 6, 8, 0, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
};
GIMMICKDATA D0051_gim[5] = {
    { 0, 9, 9000, 21046, 0, 0, 0, 0 }, { 0, 5, 17953, 18000, 3, 4, 0, 2 }, { 1, 13, 21000, 3093, 0, 0, 0, 0 },
    { 1, 6, 8953, 15187, 0, 0, 0, 1 }, { 1, 1, 15000, 18750, 3, 4, 0, 0 },
};
DUNGEON_ATTRB D0061;
ROOMDATA D0061_room[22] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 6, 4, 0 },
    { 0, 2, 16, 10, 4, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 11, 5, 0 },    { 0, 3, 18, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 24, 18, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 5, 24, 10, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 8, 4, 2, 9, 0 },
    { 0, 6, 8, 18, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 1, 0 },    { 0, 7, 10, 26, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 0, 8, 24, 2, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 10, 0 },   { 0, 9, 32, 12, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 0, 10, 32, 4, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },   { 0, 11, 12, 12, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 0, 11, 23, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 }, { 1, 1, 15, 21, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 0, 20, 0 },
    { 1, 2, 15, 13, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 2, 0, 20, 5, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 2, 6, 0, 0, 0, 0, 20, 1, 3, 20, 0 },    { 2, 3, 8, 14, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 2, 0 },
    { 2, 4, 8, 6, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },    { 2, 5, 24, 22, 2, 1, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0061_gim[10] = {
    { 2, 2, 15187, 12093, 2, 1, 0, 1 }, { 2, 2, 14671, 12468, 2, 0, 0, 0 }, { 2, 2, 15281, 14343, 2, 2, 0, 0 }, { 2, 2, 14953, 14390, 2, 3, 0, 0 },
    { 2, 2, 15421, 14625, 2, 4, 0, 0 }, { 0, 3, 14953, 6046, 0, 0, 0, 1 },  { 0, 7, 9000, 21046, 0, 0, 0, 0 },  { 2, 1, 15046, 16875, 3, 6, 0, 0 },
    { 2, 2, 15234, 12562, 2, 5, 0, 0 }, { 2, 2, 14953, 12750, 2, 6, 0, 0 },
};
DUNGEON_ATTRB D0071;
ROOMDATA D0071_room[17] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 12, 10, 2, 2, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 0, 2, 28, 16, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 0, 3, 8, 16, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 0, 27, 15, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 1, 1, 15, 21, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 4, 20, 0 },
    { 1, 2, 15, 13, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 3, 0 },   { 1, 3, 23, 15, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 0, 0 },
    { 1, 4, 11, 23, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },   { 1, 5, 7, 23, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 2, 0, 28, 24, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 2, 1, 16, 22, 7, 1, 0, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 3, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 2, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 2, 3, 24, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 0, 0 },
    { 2, 4, 16, 6, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 6, 5, 0 },     { 2, 5, 24, 6, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 6, 8, 6, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
};
GIMMICKDATA D0071_gim[5] = {
    { 2, 2, 14859, 13031, 2, 0, 0, 1 }, { 2, 2, 15234, 13921, 2, 1, 0, 0 }, { 2, 2, 15562, 14062, 2, 2, 0, 0 },
    { 2, 2, 14953, 14015, 2, 3, 0, 0 }, { 2, 1, 15093, 16875, 3, 6, 0, 0 },
};
DUNGEON_ATTRB D0081;
ROOMDATA D0081_room[16] = {
    { 0, 0, 24, 2, 6, 0, 0, 0, 2, 18, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 0, 1, 22, 18, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 0, 2, 24, 26, 7, 0, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 3, 18, 8, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 0, 4, 24, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },    { 0, 5, 22, 6, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 0, 4, 3, 6, 0 },
    { 0, 6, 30, 8, 1, 0, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },    { 1, 0, 13, 6, 6, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 1, 13, 10, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 0, 20, 20, 2, 0 },    { 1, 2, 17, 8, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 3, 1, 20, 0 },
    { 1, 3, 13, 16, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },   { 1, 4, 19, 4, 7, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 0, 20, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 18, 23, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },
    { 2, 2, 14, 3, 25, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 2, 3, 20, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 1, 20, 20, 0 },
};
GIMMICKDATA D0081_gim[2] = { { 0, 3, 14953, 7453, 0, 0, 0, 2 }, { 2, 3, 16500, 14718, 3, 6, 0, 0 } };
DUNGEON_ATTRB D0091;
ROOMDATA D0091_room[26] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 7, 4, 0 },
    { 0, 2, 16, 10, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 6, 20, 0 },    { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 24, 18, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 5, 24, 10, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 6, 8, 10, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },    { 0, 7, 8, 18, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 17, 25, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 8, 4, 0 },
    { 1, 2, 15, 13, 0, 1, 0, 0, 1, 3, 0, 0, 0, 0, 3, 6, 20, 20, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 21, 25, 2, 0, 2, 0, 0, 13, 0, 0, 0, 0, 5, 20, 1, 10, 0 },   { 1, 5, 21, 21, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },
    { 1, 6, 17, 21, 2, 0, 2, 0, 0, 13, 0, 0, 0, 0, 2, 20, 7, 5, 0 },    { 1, 7, 13, 21, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 1, 8, 13, 25, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 1, 0 },   { 1, 9, 5, 23, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 11, 20, 20, 8, 0 },
    { 1, 10, 25, 23, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 12, 20, 4, 20, 0 },  { 1, 11, 7, 19, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 9, 20, 20, 0 },
    { 1, 12, 27, 19, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 10, 20, 20, 0 }, { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 3, 4, 0 },     { 2, 2, 16, 14, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 3, 8, 22, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 2, 4, 24, 22, 1, 1, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0091_gim[5] = {
    { 1, 2, 14203, 14390, 2, 0, 0, 1 }, { 1, 12, 21750, 15750, 0, 0, 0, 1 }, { 1, 11, 6750, 15843, 0, 0, 0, 1 },
    { 1, 7, 11203, 17250, 0, 0, 0, 0 }, { 1, 1, 14203, 19875, 3, 4, 0, 1 },
};
DUNGEON_ATTRB D0101;
ROOMDATA D0101_room[27] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 2, 0, 9, 4, 0 },
    { 0, 2, 16, 10, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 5, 0 },   { 0, 3, 16, 2, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 2, 8, 7, 0 },
    { 0, 4, 24, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 5, 24, 10, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 7, 4, 2, 20, 0 },
    { 0, 6, 12, 12, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 2, 0 }, { 0, 7, 24, 2, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 3, 20, 0 },
    { 0, 8, 8, 2, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },     { 0, 9, 8, 18, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 0, 23, 24, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 1, 1, 15, 22, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 4, 5, 0, 0 },
    { 1, 2, 17, 18, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 6, 1, 20, 20, 0 },    { 1, 3, 17, 10, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 11, 6, 8, 7, 0 },
    { 1, 4, 17, 30, 2, 0, 2, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 1, 5, 11, 24, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 6, 17, 14, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },    { 1, 7, 21, 8, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 10, 20, 3, 20, 0 },
    { 1, 8, 9, 8, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 3, 0 },      { 1, 9, 11, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 1, 10, 23, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },   { 1, 11, 17, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 0, 12, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 12, 28, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 3, 0 },
    { 2, 2, 12, 6, 25, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 2, 3, 16, 26, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 2, 5, 18, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 3, 20, 20, 0 },
};
GIMMICKDATA D0101_gim[6] = {
    { 1, 9, 9750, 4546, 0, 0, 0, 1 },   { 1, 11, 14203, 6046, 0, 0, 0, 0 }, { 1, 5, 9750, 19500, 0, 0, 0, 0 },
    { 1, 10, 18703, 4218, 0, 0, 0, 0 }, { 1, 10, 18703, 5109, 0, 0, 0, 0 }, { 2, 5, 15093, 17015, 3, 6, 0, 0 },
};
DUNGEON_ATTRB D0111;
ROOMDATA D0111_room[21] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 16, 18, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 8, 6, 0 },
    { 0, 4, 8, 10, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },     { 0, 5, 24, 10, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 0, 6, 24, 18, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 5, 7, 1, 20, 0 },      { 0, 7, 24, 26, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 0, 8, 8, 18, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 4, 9, 20, 1, 0 },      { 0, 9, 8, 26, 2, 1, 2, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 1, 0, 15, 21, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },  { 1, 1, 23, 13, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 11, 0 },
    { 1, 2, 15, 13, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 3, 0, 4, 1, 0 },      { 1, 3, 17, 9, 1, 0, 1, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 7, 13, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 2, 0 },     { 1, 9, 3, 15, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 1, 11, 31, 15, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 2, 0, 12, 24, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 1, 16, 22, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 3, 0, 4, 0 },      { 2, 2, 16, 14, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 3, 18, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },    { 2, 4, 24, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },
    { 2, 5, 28, 22, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
};
GIMMICKDATA D0111_gim[6] = {
    { 2, 2, 14343, 13406, 2, 0, 0, 2 }, { 2, 2, 15140, 13406, 2, 1, 0, 3 }, { 2, 2, 15375, 13968, 2, 2, 0, 3 },
    { 2, 2, 15890, 12984, 2, 3, 0, 3 }, { 1, 9, 3703, 12796, 0, 0, 0, 2 },  { 2, 3, 15046, 24046, 0, 0, 0, 0 },
};
DUNGEON_ATTRB D0121;
ROOMDATA D0121_room[41] = {
    { 0, 0, 17, 33, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 15, 25, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 15, 17, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 0, 3, 25, 21, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 4, 23, 25, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 0, 5, 7, 25, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 0, 6, 9, 21, 3, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 1, 0, 17, 21, 12, 0, 0, 0, 3, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 1, 1, 11, 15, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 2, 0 },   { 1, 2, 15, 13, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 3, 0, 1, 4, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },  { 1, 4, 23, 15, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 6, 0 },
    { 1, 5, 7, 15, 2, 0, 2, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 1, 0 },    { 1, 6, 27, 15, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 7, 4, 20, 0 },
    { 1, 7, 25, 19, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },   { 1, 8, 5, 19, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 5, 0 },
    { 2, 2, 16, 14, 3, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 9, 0 },   { 2, 3, 32, 8, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 0 },
    { 2, 4, 8, 22, 2, 1, 2, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },    { 2, 5, 24, 22, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 9, 20, 1, 20, 0 },
    { 2, 6, 8, 14, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 4, 20, 2, 0 },     { 2, 7, 4, 8, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 8, 0 },
    { 2, 8, 8, 6, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 7, 20, 0 },      { 2, 9, 24, 14, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 10, 5, 2, 20, 0 },
    { 2, 10, 24, 6, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 3, 0 },   { 3, 0, 23, 26, 12, 0, 0, 0, 5, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 3, 1, 15, 24, 7, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 0, 0 },   { 3, 2, 15, 16, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 5, 0 },
    { 3, 3, 7, 16, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 10, 4, 20, 2, 0 },    { 3, 4, 7, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 1, 0 },
    { 3, 5, 23, 16, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 2, 20, 0 },    { 3, 6, 25, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 3, 8, 23, 8, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 6, 5, 9, 20, 0 },      { 3, 9, 15, 8, 7, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 2, 10, 8, 0 },
    { 3, 10, 7, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 9, 0 },    { 4, 0, 16, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 4, 1, 14, 25, 0, 1, 0, 0, 6, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 4, 2, 14, 17, 0, 1, 0, 0, 7, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 4, 3, 10, 1, 16, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
};
GIMMICKDATA D0121_gim[1] = { { 4, 2, 13500, 13312, 3, 6, 0, 0 } };
DUNGEON_ATTRB D0151;
ROOMDATA D0151_room[56] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 16, 18, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 7, 0 },
    { 0, 2, 16, 10, 1, 1, 1, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },    { 0, 4, 12, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },
    { 0, 5, 4, 18, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 4, 0 },      { 0, 6, 6, 14, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 0, 7, 24, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 8, 0 },    { 0, 8, 28, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 7, 20, 0 },
    { 0, 9, 30, 14, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },  { 1, 0, 9, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 2, 20, 4, 5, 0 },     { 1, 2, 15, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 1, 4, 7, 21, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 9, 0, 20, 1, 0 },
    { 1, 5, 23, 21, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 7, 6, 1, 20, 0 },      { 1, 6, 25, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 1, 7, 23, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 5, 20, 20, 0 },     { 1, 8, 23, 5, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 9, 7, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 4, 20, 20, 0 },     { 1, 10, 7, 5, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 9, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 2, 1, 16, 22, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 12, 6, 2, 2, 2, 0, 0, 14, 0, 0, 0, 0, 20, 1, 3, 4, 0 },      { 2, 3, 4, 10, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 2, 0 },
    { 2, 4, 28, 10, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 2, 20, 0 },     { 2, 5, 4, 18, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 9, 20, 20, 0 },
    { 2, 6, 28, 18, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 7, 20, 20, 0 },     { 2, 7, 28, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 8, 20, 0 },
    { 2, 8, 24, 28, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },    { 2, 9, 4, 26, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 10, 0 },
    { 2, 10, 12, 28, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 9, 20, 0 }, { 3, 0, 5, 30, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 9, 28, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 2, 0 },     { 3, 2, 17, 28, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 3, 0 },
    { 3, 3, 25, 28, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },     { 3, 4, 25, 20, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 5, 3, 20, 20, 0 },
    { 3, 5, 21, 4, 0, 2, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },      { 3, 6, 5, 4, 0, 2, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 5, 0 },
    { 3, 7, 9, 20, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 9, 8, 0 },      { 3, 8, 17, 22, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 3, 9, 5, 22, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },     { 4, 0, 9, 22, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 4, 1, 21, 20, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 12, 0 },   { 4, 2, 13, 20, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 0, 20, 0 },
    { 4, 3, 21, 28, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 14, 0 },   { 4, 4, 21, 12, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 10, 0 },
    { 4, 5, 23, 8, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },      { 4, 6, 19, 8, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 5, 0 },
    { 4, 7, 15, 8, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 6, 0 },     { 4, 8, 13, 12, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 4, 9, 13, 28, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 3, 0 },     { 4, 10, 29, 14, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 11, 4, 20, 0 },
    { 4, 11, 29, 18, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 10, 12, 20, 20, 0 },  { 4, 12, 29, 22, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 11, 13, 1, 20, 0 },
    { 4, 13, 29, 26, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 12, 14, 20, 20, 0 },  { 4, 14, 29, 30, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 13, 20, 3, 20, 0 },
};
GIMMICKDATA D0151_gim[5] = {
    { 1, 6, 20250, 23390, 0, 0, 0, 0 }, { 0, 6, 6000, 12234, 0, 0, 0, 1 },       { 2, 8, 19546, 22500, 0, 0, 0, 3 },
    { 3, 9, 5250, 18000, 0, 0, 0, 2 },  { 4, 7, 12750, 7593, 0, 0, 5767169, 0 },
};
DUNGEON_ATTRB D0161;
ROOMDATA D0161_room[21] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 12, 2, 2, 2, 2, 0, 0, 14, 0, 0, 0, 0, 20, 1, 7, 6, 0 },     { 0, 3, 32, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 0, 4, 24, 18, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 3, 0 },   { 0, 5, 8, 18, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 14, 1, 0 },
    { 0, 6, 28, 8, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 2, 20, 0 },  { 0, 7, 8, 8, 3, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 14, 4, 20, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },   { 1, 0, 22, 28, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 1, 26, 26, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 2, 20, 0, 20, 0 },    { 1, 2, 28, 22, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 26, 14, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 2, 4, 20, 0 },    { 1, 4, 18, 14, 3, 1, 0, 0, 0, 13, 0, 0, 0, 0, 5, 20, 6, 3, 0 },
    { 1, 5, 20, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 1, 6, 2, 10, 1, 2, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 2, 3, 24, 22, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 4, 8, 22, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
};
GIMMICKDATA D0161_gim[5] = {
    { 2, 2, 15375, 14531, 2, 1, 0, 3 }, { 2, 2, 14531, 14484, 2, 0, 0, 2 }, { 2, 2, 14953, 14859, 2, 2, 0, 0 },
    { 2, 2, 14953, 14250, 2, 3, 0, 1 }, { 0, 3, 25500, 16500, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0171;
ROOMDATA D0171_room[45] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 5, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 16, 10, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 0, 3, 30, 26, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 0, 4, 24, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 6, 0 },   { 0, 5, 12, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 1, 0 },
    { 0, 6, 28, 18, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 10, 3, 4, 20, 0 },    { 0, 7, 4, 18, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 8, 9, 20, 5, 0 },
    { 0, 8, 4, 10, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 13, 0 },   { 0, 9, 6, 26, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 0, 10, 28, 10, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 6, 11, 20, 0 },  { 0, 11, 24, 12, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
    { 0, 13, 12, 12, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },  { 1, 0, 11, 15, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 7, 13, 20, 0 },
    { 1, 1, 15, 21, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 2, 20, 4, 5, 0 },    { 1, 2, 17, 17, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 4, 11, 23, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },    { 1, 5, 23, 23, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 6, 20, 1, 20, 0 },
    { 1, 6, 23, 19, 2, 0, 2, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 9, 0 },   { 1, 7, 11, 19, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 4, 8, 20, 0 },
    { 1, 8, 7, 19, 2, 0, 2, 0, 0, 9, 0, 0, 0, 0, 13, 20, 20, 7, 0 },    { 1, 9, 27, 19, 2, 0, 2, 0, 0, 5, 0, 0, 0, 0, 10, 20, 6, 20, 0 },
    { 1, 10, 27, 15, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 9, 11, 20, 0 },  { 1, 11, 23, 15, 0, 0, 0, 0, 2, 8, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
    { 1, 13, 7, 15, 1, 0, 1, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 0, 0 },   { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },
    { 2, 3, 18, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 }, { 2, 4, 24, 14, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 7, 2, 20, 0 },
    { 2, 5, 8, 14, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 2, 0 },    { 2, 6, 10, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 2, 7, 26, 22, 0, 0, 0, 0, 3, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },   { 3, 0, 16, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 25, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 7, 3, 0 },    { 3, 2, 14, 13, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 3, 3, 20, 25, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 1, 8, 0 },    { 3, 4, 20, 21, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 3, 5, 20, 0 },
    { 3, 5, 16, 21, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 6, 4, 0 },    { 3, 6, 12, 21, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 5, 0 },
    { 3, 7, 12, 25, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 3, 8, 24, 23, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 10, 11, 3, 20, 0 },
    { 3, 9, 4, 19, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },   { 3, 10, 26, 19, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 3, 11, 26, 31, 0, 0, 0, 0, 4, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
};
GIMMICKDATA D0171_gim[10] = {
    { 0, 9, 6000, 20718, 0, 0, 0, 0 },        { 0, 9, 6000, 21187, 0, 0, 0, 0 },         { 3, 11, 21000, 24890, 0, 0, 4522041, 0 },
    { 0, 9, 6000, 21562, 0, 0, 4522038, 0 },  { 1, 11, 18750, 12843, 0, 0, 4522039, 2 }, { 2, 6, 9000, 18093, 0, 0, 0, 0 },
    { 3, 10, 21046, 15890, 0, 0, 0, 1 },      { 0, 13, 10500, 10500, 0, 0, 0, 0 },       { 3, 7, 10453, 20250, 0, 0, 0, 2 },
    { 2, 7, 21046, 18093, 0, 0, 4522040, 0 },
};
DUNGEON_ATTRB D0181;
ROOMDATA D0181_room[21] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 12, 10, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 18, 6, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },     { 0, 3, 22, 6, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 5, 0 },
    { 0, 4, 14, 6, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 2, 0 },    { 0, 5, 26, 6, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 0, 6, 10, 6, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 1, 0, 10, 26, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 1, 14, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 3, 0 },   { 1, 2, 22, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 4, 0 },
    { 1, 3, 18, 26, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 5, 20, 1, 2, 0 },    { 1, 4, 26, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 5, 12, 10, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },    { 1, 6, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 2, 3, 24, 22, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 2, 4, 8, 22, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },     { 2, 5, 24, 14, 14, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 3, 20, 20, 3342416 },
    { 2, 6, 8, 14, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
};
GIMMICKDATA D0181_gim[9] = {
    { 0, 0, 15000, 21328, 2, 0, 0, 1 }, { 2, 5, 21000, 14578, 2, 1, 0, 0 }, { 0, 0, 15000, 21609, 2, 4, 0, 0 },
    { 0, 0, 15375, 21468, 2, 6, 0, 0 }, { 0, 0, 14625, 21515, 2, 5, 0, 0 }, { 2, 5, 21328, 14625, 2, 2, 0, 0 },
    { 2, 5, 20718, 14625, 2, 3, 0, 0 }, { 1, 4, 20953, 21000, 0, 0, 0, 3 }, { 0, 6, 9046, 6046, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0201;
ROOMDATA D0201_room[42] = {
    { 0, 0, 16, 26, 12, 1, 0, 0, 1, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 }, { 0, 1, 18, 18, 1, 0, 1, 0, 0, 15, 0, 0, 0, 0, 2, 4, 5, 6, 0 },
    { 0, 2, 16, 10, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 7, 8, 0 },     { 0, 3, 18, 6, 13, 0, 0, 0, 2, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 18, 22, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 1, 0, 20, 20, 0 },    { 0, 5, 14, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 1, 0 },
    { 0, 6, 22, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 9, 0 },   { 0, 7, 12, 12, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 2, 0 },
    { 0, 8, 24, 12, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 12, 0 },  { 0, 9, 26, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 0, 10, 10, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },  { 0, 11, 8, 12, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 0, 12, 28, 12, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },  { 1, 0, 19, 23, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 1, 1, 15, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 2, 0 },   { 1, 2, 19, 19, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 1, 7, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 3, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },  { 1, 4, 17, 13, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 5, 20, 0 },
    { 1, 5, 9, 11, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 4, 0 },    { 1, 6, 11, 19, 1, 0, 1, 0, 0, 11, 0, 0, 0, 0, 5, 8, 20, 1, 0 },
    { 1, 7, 23, 17, 2, 1, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 1, 8, 9, 23, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 11, 9, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 5, 4, 0 },    { 2, 3, 18, 10, 13, 0, 0, 0, 4, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 4, 24, 16, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 10, 0 },  { 2, 5, 12, 16, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 2, 0 },
    { 2, 6, 4, 14, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 12, 20, 5, 0 },   { 2, 7, 28, 24, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 8, 20, 9, 20, 0 },
    { 2, 8, 28, 20, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 10, 7, 20, 20, 0 },   { 2, 9, 24, 24, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 7, 0 },
    { 2, 10, 28, 16, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 8, 4, 20, 0 },   { 2, 11, 12, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 12, 1, 0 },
    { 2, 12, 4, 22, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 11, 0 },   { 3, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 15, 21, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },     { 3, 2, 15, 13, 0, 1, 0, 0, 5, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 3, 23, 23, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },   { 3, 4, 11, 23, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
    { 3, 5, 27, 21, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },  { 3, 6, 3, 21, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
};
GIMMICKDATA D0201_gim[18] = {
    { 0, 0, 15093, 24421, 2, 0, 0, 1 },  { 0, 0, 15093, 23859, 2, 1, 0, 1 },  { 0, 0, 15421, 24093, 2, 2, 0, 1 },  { 0, 3, 15000, 5953, 2, 4, 0, 1 },
    { 1, 3, 14343, 8437, 2, 5, 0, 1 },   { 2, 3, 15046, 9046, 2, 6, 0, 1 },   { 3, 2, 14250, 13500, 2, 7, 0, 0 },  { 3, 2, 14156, 13031, 2, 14, 0, 1 },
    { 3, 2, 14625, 13546, 2, 8, 0, 0 },  { 3, 2, 13968, 13546, 2, 9, 0, 0 },  { 3, 2, 14296, 14250, 2, 10, 0, 0 }, { 3, 2, 14625, 14296, 2, 11, 0, 0 },
    { 3, 2, 13968, 14296, 2, 12, 0, 0 }, { 3, 2, 14531, 14625, 2, 13, 0, 0 }, { 0, 0, 14765, 24093, 2, 3, 0, 1 },  { 0, 3, 15000, 6703, 2, 15, 0, 0 },
    { 0, 3, 15375, 6609, 2, 16, 0, 0 },  { 0, 3, 14578, 6656, 2, 17, 0, 0 },
};
DUNGEON_ATTRB D0211;
ROOMDATA D0211_room[26] = {
    { 0, 0, 17, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 15, 24, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 17, 20, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 0, 3, 15, 12, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 2, 5, 8, 0 },
    { 0, 4, 17, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 0, 5, 11, 14, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 0, 8, 23, 14, 1, 0, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },   { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 3, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },    { 1, 2, 23, 21, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 8, 0 },  { 1, 4, 7, 21, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 1, 5, 23, 13, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },    { 1, 6, 7, 13, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },
    { 1, 7, 25, 9, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 5, 8, 20, 0 },     { 1, 8, 21, 9, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 7, 0 },
    { 1, 9, 9, 9, 2, 0, 2, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 10, 0 },    { 1, 10, 13, 9, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 9, 20, 0 },
    { 2, 0, 24, 24, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 2, 1, 16, 22, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 2, 3, 4, 0, 0 },
    { 2, 2, 16, 14, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 6, 7, 0 },     { 2, 3, 18, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 4, 12, 24, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 2, 5, 16, 6, 14, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 2, 20, 20, 5570564 },
    { 2, 6, 8, 14, 3, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },    { 2, 7, 24, 14, 3, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
};
GIMMICKDATA D0211_gim[5] = {
    { 1, 10, 11203, 8250, 0, 0, 0, 3 }, { 2, 3, 15000, 24000, 0, 0, 0, 0 }, { 2, 5, 15328, 8578, 2, 1, 0, 0 },
    { 2, 5, 14625, 8578, 2, 2, 0, 0 },  { 2, 5, 14953, 8531, 2, 0, 0, 0 },
};
DUNGEON_ATTRB D0221;
ROOMDATA D0221_room[21] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 16, 18, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },
    { 0, 2, 24, 18, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 6, 1, 20, 0 },        { 0, 3, 8, 18, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 1, 0 },
    { 0, 4, 12, 2, 1, 2, 1, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },        { 0, 5, 10, 26, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 0, 6, 26, 26, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 2, 20, 20, 20, 0 },     { 1, 0, 17, 9, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 1, 15, 21, 4, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 4, 3, 0 },        { 1, 2, 15, 13, 4, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 1, 20, 20, 0 },
    { 1, 3, 23, 17, 2, 2, 2, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },        { 1, 4, 11, 23, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
    { 1, 5, 29, 13, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },       { 1, 6, 3, 21, 4, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 4, 0 },
    { 1, 7, 5, 17, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },      { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 4, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },        { 2, 2, 12, 6, 1, 2, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },
    { 2, 3, 28, 10, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },        { 2, 4, 4, 10, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 2, 5, 28, 2, 14, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 3, 20, 20, 3211324 },
};
GIMMICKDATA D0221_gim[11] = {
    { 0, 0, 15093, 20343, 2, 0, 0, 1 }, { 1, 5, 23250, 11671, 0, 0, 0, 1 }, { 2, 5, 24046, 5531, 2, 4, 0, 0 },  { 1, 5, 23250, 10921, 0, 0, 0, 1 },
    { 0, 5, 9000, 20578, 0, 0, 0, 0 },  { 0, 5, 9046, 21187, 0, 0, 0, 0 },  { 0, 0, 15046, 20671, 2, 1, 0, 0 }, { 0, 0, 15515, 20484, 2, 2, 0, 0 },
    { 0, 0, 14671, 20390, 2, 3, 0, 0 }, { 2, 5, 23718, 5437, 2, 6, 0, 0 },  { 2, 5, 24375, 5437, 2, 5, 0, 0 },
};
DUNGEON_ATTRB D0241;
ROOMDATA D0241_room[18] = {
    { 0, 0, 16, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 16, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 0, 2, 20, 0 },
    { 0, 2, 6, 16, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 8, 9, 10, 1, 0 },     { 0, 3, 22, 16, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 5, 4, 20, 7, 0 },
    { 0, 4, 22, 24, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 3, 20, 20, 20, 0 }, { 0, 5, 22, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 6, 20, 0 },
    { 0, 6, 14, 8, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 1, 8, 5, 0 },     { 0, 7, 30, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 0, 8, 6, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 2, 20, 6, 0 },     { 0, 9, 6, 24, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 0, 10, 2, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },   { 1, 0, 20, 1, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 1, 20, 9, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 0, 3, 2, 20, 0 },      { 1, 2, 12, 9, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },
    { 1, 3, 16, 17, 26, 2, 0, 1, 1, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 1, 4, 4, 9, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 6, 5, 20, 2, 0 },
    { 1, 5, 6, 17, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },    { 1, 6, 6, 5, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
};
GIMMICKDATA D0241_gim[6] = {
    { 0, 10, 3000, 15046, 0, 0, 0, 2 }, { 0, 7, 23953, 15093, 0, 0, 0, 3 }, { 1, 1, 18046, 12375, 3, 6, 0, 0 },
    { 1, 5, 6000, 14296, 0, 0, 0, 0 },  { 1, 6, 6000, 5250, 0, 0, 0, 1 },   { 1, 3, 18000, 18562, 2, 0, 0, 0 },
};
DUNGEON_ATTRB D0251;
ROOMDATA D0251_room[33] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 16, 18, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 5, 0 },
    { 0, 2, 16, 10, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 7, 20, 0 },        { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 8, 18, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },         { 0, 5, 24, 18, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 1, 20, 0 },
    { 0, 6, 24, 10, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },       { 0, 7, 8, 10, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 2, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 1, 1, 17, 25, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 0, 20, 20, 0 },
    { 1, 2, 15, 13, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 5, 4, 0 },        { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 23, 13, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 8, 2, 7, 0 },        { 1, 5, 7, 13, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 12, 6, 2, 0 },
    { 1, 6, 3, 15, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },        { 1, 7, 31, 15, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 1, 8, 25, 21, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },       { 1, 9, 17, 21, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 2, 1, 11, 10, 0 },
    { 1, 10, 21, 21, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 9, 20, 0 },      { 1, 11, 13, 21, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 12, 9, 0 },
    { 1, 12, 9, 21, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 11, 0 },       { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },        { 2, 2, 16, 14, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 9, 1, 3, 4, 64 },
    { 2, 3, 8, 14, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 8, 6, 12, 2, 0 },         { 2, 4, 24, 14, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 7, 5, 2, 11, 0 },
    { 2, 5, 26, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },       { 2, 6, 10, 22, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 7, 26, 10, 1, 0, 1, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },       { 2, 8, 10, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 9, 16, 6, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 4259904 }, { 2, 11, 32, 16, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 12, 4, 16, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
};
GIMMICKDATA D0251_gim[6] = {
    { 2, 5, 21000, 18187, 0, 0, 65, 0 }, { 2, 8, 9000, 9046, 0, 0, 3211329, 1 }, { 1, 8, 20250, 18000, 0, 0, 0, 0 },
    { 1, 8, 20250, 17390, 0, 0, 0, 0 },  { 1, 8, 20203, 16828, 0, 0, 0, 0 },     { 1, 6, 3703, 12796, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0261;
ROOMDATA D0261_room[31] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 12, 10, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 2, 0 },
    { 0, 2, 28, 16, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 5, 3, 1, 20, 0 },         { 0, 3, 28, 20, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 0, 4, 8, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },        { 0, 5, 28, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 6, 8, 16, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 4, 7, 20, 1, 0 },         { 0, 7, 8, 20, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 1, 1, 15, 21, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 4, 0 },
    { 1, 2, 9, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },       { 1, 4, 23, 21, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 1, 5, 23, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },        { 1, 6, 7, 21, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 10, 20, 1, 0 },
    { 1, 7, 7, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },         { 1, 8, 7, 5, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 7, 20, 20, 0 },
    { 1, 9, 23, 5, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },        { 1, 10, 9, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 2, 1, 16, 22, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 11, 12, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 3, 4, 68 },        { 2, 3, 12, 16, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 2, 4, 24, 16, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },       { 2, 5, 18, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 2, 6, 18, 6, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 5, 9, 7, 0 },         { 2, 7, 22, 6, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 8, 0 },
    { 2, 8, 26, 4, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 5505045 }, { 2, 9, 14, 6, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 6, 0 },
    { 2, 10, 6, 4, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 9, 0 },        { 2, 11, 8, 22, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 12, 24, 22, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0261_gim[2] = { { 2, 3, 10453, 13500, 0, 0, 0, 2 }, { 0, 7, 7546, 16593, 0, 0, 0, 0 } };
DUNGEON_ATTRB D0271;
ROOMDATA D0271_room[34] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 18, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 16, 14, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 10, 4, 0 },    { 0, 3, 18, 6, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 5, 7, 6, 0 },
    { 0, 4, 24, 16, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 12, 0 },  { 0, 5, 18, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },
    { 0, 6, 22, 6, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },    { 0, 7, 14, 6, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 0, 10, 12, 16, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 2, 0 }, { 0, 11, 4, 14, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 14, 20, 10, 0 },
    { 0, 12, 28, 14, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 13, 4, 20, 0 },  { 0, 13, 28, 22, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 12, 20, 20, 20, 0 },
    { 0, 14, 4, 22, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 11, 20, 20, 20, 0 },  { 1, 0, 13, 25, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 1, 17, 25, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 3, 9, 0, 2, 0 },     { 1, 2, 21, 25, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 3, 17, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 1, 4, 17, 17, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 6, 5, 0 },
    { 1, 5, 21, 15, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 7, 0 },   { 1, 6, 9, 15, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 4, 0 },
    { 1, 7, 29, 17, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 5, 20, 0 }, { 1, 8, 5, 17, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 1, 9, 17, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 2, 0, 14, 30, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 2, 1, 16, 22, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 5, 7, 0 },    { 2, 2, 16, 14, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 4718656 },
    { 2, 3, 18, 30, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 0, 4, 0 },    { 2, 4, 22, 30, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 5, 8, 22, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },     { 2, 6, 8, 14, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 10, 5, 20, 2, 0 },
    { 2, 7, 24, 22, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },    { 2, 8, 24, 14, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 7, 20, 20, 0 },
    { 2, 9, 26, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },   { 2, 10, 10, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
};
GIMMICKDATA D0271_gim[4] = {
    { 2, 9, 21000, 8531, 0, 0, 3211330, 1 },
    { 2, 9, 21000, 9468, 0, 0, 0, 1 },
    { 2, 10, 9046, 8718, 0, 0, 0, 1 },
    { 0, 6, 17953, 6046, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0291;
ROOMDATA D0291_room[28] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 8, 0, 2, 4, 0 },
    { 0, 2, 12, 20, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },    { 0, 3, 28, 14, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 10, 13, 5, 20, 0 },
    { 0, 4, 24, 20, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 5, 24, 16, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 3, 0 },
    { 0, 6, 12, 16, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 7, 20, 0 },    { 0, 7, 4, 14, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 11, 12, 20, 6, 0 },
    { 0, 8, 18, 14, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 9, 1, 20, 20, 0 },    { 0, 9, 16, 6, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 0, 10, 30, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 0, 11, 6, 10, 1, 0, 1, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 0, 12, 6, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },   { 0, 13, 30, 22, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 1, 0, 25, 17, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 1, 1, 15, 21, 3, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 5, 4, 0 },
    { 1, 2, 15, 13, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 23, 21, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 20, 1, 20, 0 },    { 1, 5, 7, 21, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },
    { 1, 7, 9, 17, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 2, 0, 18, 22, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 14, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },    { 2, 2, 24, 6, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 5, 3, 20, 0 },
    { 2, 3, 16, 6, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 4, 2, 0 },     { 2, 4, 8, 6, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 3, 0 },
    { 2, 5, 24, 14, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 1, 20, 0 },   { 2, 6, 8, 14, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 1, 0 },
};
GIMMICKDATA D0291_gim[16] = {
    { 1, 0, 20859, 14203, 0, 0, 4456450, 1 },  { 2, 3, 15046, 6890, 2, 0, 0, 0 },        { 2, 3, 15234, 8062, 2, 1, 0, 1 },
    { 2, 3, 14765, 7734, 2, 2, 0, 1 },         { 2, 3, 15093, 8812, 2, 3, 0, 0 },        { 2, 1, 15140, 10921, 3, 6, 0, 0 },
    { 0, 12, 6000, 18140, 0, 0, 0, 0 },        { 0, 10, 24000, 8953, 0, 0, 0, 1 },       { 0, 13, 24796, 17906, 0, 0, 4456450, 0 },
    { 0, 13, 24046, 18093, 0, 0, 4456487, 0 }, { 1, 0, 19875, 14203, 0, 0, 4456451, 1 }, { 1, 0, 20296, 14203, 0, 0, 4456487, 1 },
    { 2, 0, 15703, 17906, 0, 0, 4456450, 1 },  { 2, 0, 14343, 17906, 0, 0, 4456451, 1 }, { 2, 0, 15093, 17906, 0, 0, 4456487, 1 },
    { 0, 13, 23296, 17953, 0, 0, 4456451, 0 },
};
DUNGEON_ATTRB D0301;
ROOMDATA D0301_room[23] = {
    { 0, 0, 18, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 24, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 12, 8, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },     { 0, 3, 18, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 24, 24, 3, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 0, 5, 8, 24, 3, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 2, 0, 3, 4, 0 },
    { 1, 2, 17, 17, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 7, 1, 20, 20, 0 },    { 1, 3, 11, 23, 3, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
    { 1, 4, 23, 23, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },   { 1, 5, 27, 21, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 8, 20, 4, 20, 0 },
    { 1, 6, 3, 21, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 3, 0 },     { 1, 7, 15, 9, 1, 1, 1, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 8, 29, 17, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 }, { 1, 9, 5, 17, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 2, 0, 26, 22, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 2, 1, 16, 14, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 2, 0 },
    { 2, 2, 24, 14, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 0, 1, 20, 0 },    { 2, 3, 16, 6, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 4, 6, 0 },
    { 2, 4, 8, 6, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 3, 0 },     { 2, 5, 8, 14, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 1, 0 },
    { 2, 6, 24, 6, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
};
GIMMICKDATA D0301_gim[15] = {
    { 1, 9, 5250, 14296, 0, 0, 0, 1 },        { 2, 3, 14953, 8718, 2, 0, 0, 0 },        { 2, 3, 15468, 7687, 2, 1, 0, 1 },
    { 2, 3, 15609, 8578, 2, 2, 0, 0 },        { 2, 3, 16218, 9187, 2, 3, 0, 0 },        { 2, 3, 15140, 9234, 2, 4, 0, 0 },
    { 0, 0, 15656, 25546, 0, 0, 4456450, 1 }, { 0, 0, 15000, 25406, 0, 0, 4456485, 1 }, { 0, 0, 14343, 25546, 0, 0, 4456450, 0 },
    { 1, 0, 14671, 23343, 0, 0, 4456485, 1 }, { 1, 0, 13781, 23343, 0, 0, 4456485, 1 }, { 2, 0, 21562, 17578, 0, 0, 4456450, 1 },
    { 2, 0, 20343, 17578, 0, 0, 4456450, 1 }, { 2, 0, 21562, 18375, 0, 0, 4456485, 1 }, { 2, 1, 15093, 11015, 3, 6, 0, 0 },
};
DUNGEON_ATTRB D0311;
ROOMDATA D0311_room[25] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 18, 14, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 6, 1, 3, 4, 0 },     { 0, 3, 14, 14, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 2, 0 },
    { 0, 4, 22, 14, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },    { 0, 5, 22, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 6, 18, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 0, 7, 14, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 5, 1, 0, 0, 2, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 13, 7, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },    { 1, 3, 23, 13, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 2, 20, 0 },
    { 1, 4, 7, 13, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 2, 0 },     { 1, 5, 15, 5, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 8, 20, 7, 6, 0 },
    { 1, 6, 23, 5, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 5, 20, 0 },     { 1, 7, 7, 5, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 5, 0 },
    { 1, 8, 17, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },  { 2, 0, 32, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 2, 1, 16, 18, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 9, 20, 20, 0 },    { 2, 3, 16, 6, 17, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 4, 18, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 2, 6, 24, 26, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 9, 20, 0 },
    { 2, 7, 24, 18, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 8, 0 },   { 2, 8, 32, 20, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 0, 7, 20, 0 },
    { 2, 9, 16, 26, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 1, 20, 20, 6, 0 },
};
GIMMICKDATA D0311_gim[13] = {
    { 0, 7, 12656, 8437, 0, 0, 4456457, 1 },  { 2, 4, 15000, 10921, 3, 6, 0, 0 },       { 0, 7, 11390, 8390, 0, 0, 4456457, 1 },
    { 0, 7, 12000, 8859, 0, 0, 4456474, 1 },  { 0, 5, 17953, 9046, 0, 0, 0, 1 },        { 0, 6, 14953, 8953, 3, 4, 0, 1 },
    { 2, 0, 24890, 19875, 0, 0, 4456457, 2 }, { 1, 0, 14250, 23250, 0, 0, 4456474, 1 }, { 1, 0, 15000, 23156, 0, 0, 4456487, 1 },
    { 2, 0, 26203, 18984, 0, 0, 4456487, 3 }, { 2, 0, 24890, 18937, 0, 0, 4456474, 2 }, { 2, 0, 26156, 19921, 0, 0, 4456474, 3 },
    { 1, 0, 13500, 23156, 0, 0, 4456474, 1 },
};
DUNGEON_ATTRB D0321;
ROOMDATA D0321_room[29] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 16, 10, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 0, 4, 24, 18, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 6, 1, 11, 0 },
    { 0, 5, 8, 18, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 7, 13, 1, 0 },    { 0, 6, 24, 26, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 8, 0 },
    { 0, 7, 8, 26, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 9, 20, 0 },     { 0, 8, 32, 28, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 0, 9, 4, 28, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 12, 20, 20, 7, 0 },    { 0, 10, 32, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 11, 20, 20, 20, 0 },
    { 0, 11, 32, 20, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 10, 4, 20, 0 },  { 0, 12, 4, 24, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 9, 20, 20, 0 },
    { 0, 13, 4, 20, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },   { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 5, 1, 0, 0, 1, 15, 0, 0, 0, 0, 2, 0, 4, 6, 0 },     { 1, 2, 15, 13, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 10, 11, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },  { 1, 4, 11, 23, 7, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },
    { 1, 5, 3, 21, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 4, 0 },     { 1, 6, 23, 23, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 7, 0 },
    { 1, 7, 27, 21, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 8, 20, 6, 20, 0 },    { 1, 8, 27, 13, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 9, 3, 13, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 1, 10, 11, 15, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 11, 23, 15, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },  { 2, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 18, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 2, 2, 16, 14, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 2, 3, 16, 6, 24, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
};
GIMMICKDATA D0321_gim[25] = {
    { 0, 12, 4781, 19359, 0, 0, 4456469, 1 }, { 1, 1, 14250, 19125, 2, 0, 0, 1 },       { 1, 1, 14343, 19640, 2, 1, 0, 0 },
    { 1, 1, 14062, 20531, 2, 2, 0, 0 },       { 2, 2, 15000, 11015, 3, 6, 0, 1 },       { 2, 2, 15046, 12750, 2, 3, 0, 1 },
    { 2, 2, 15140, 14343, 2, 4, 0, 0 },       { 2, 2, 15515, 15046, 2, 5, 0, 0 },       { 2, 2, 14859, 14953, 2, 6, 0, 0 },
    { 2, 2, 13125, 15375, 2, 10, 0, 0 },      { 2, 2, 13640, 13921, 2, 7, 0, 3 },       { 2, 2, 13218, 13875, 2, 8, 0, 2 },
    { 2, 2, 13640, 14343, 2, 9, 0, 0 },       { 0, 12, 4218, 19359, 0, 0, 4456469, 1 }, { 1, 0, 13687, 22875, 0, 0, 4456485, 1 },
    { 1, 0, 13734, 23718, 0, 0, 4456469, 1 }, { 1, 0, 14953, 23671, 0, 0, 4456469, 1 }, { 1, 0, 14859, 22781, 0, 0, 4456485, 1 },
    { 2, 0, 15421, 20578, 0, 0, 4456469, 1 }, { 2, 0, 14625, 20578, 0, 0, 4456485, 1 }, { 0, 8, 25546, 22593, 0, 0, 0, 3 },
    { 0, 10, 25500, 19546, 0, 0, 0, 0 },      { 0, 13, 4453, 16546, 0, 0, 0, 2 },       { 2, 0, 15046, 21468, 0, 0, 4456485, 1 },
    { 1, 11, 18703, 12703, 3, 4, 0, 3 },
};
DUNGEON_ATTRB D0331;
ROOMDATA D0331_room[21] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 16, 10, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 24, 18, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 7, 0 },   { 0, 5, 8, 18, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
    { 0, 6, 4, 20, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },    { 0, 7, 32, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 13, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 15, 5, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 4, 5, 0 },
    { 1, 4, 7, 5, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 3, 0 },     { 1, 5, 23, 5, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 7, 0 },
    { 1, 6, 3, 7, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 4, 0 },   { 1, 7, 31, 7, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 2, 0, 24, 28, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 2, 1, 16, 26, 4, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 0, 0 },
    { 2, 2, 20, 2, 29, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 2, 3, 24, 18, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 2, 20, 4, 20, 0 },
    { 2, 4, 16, 18, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 3, 0 },
};
GIMMICKDATA D0331_gim[12] = {
    { 2, 3, 21046, 13921, 3, 6, 0, 0 },       { 0, 3, 15421, 5859, 0, 0, 4456485, 1 },  { 0, 3, 14578, 5859, 0, 0, 4456480, 1 },
    { 2, 0, 19265, 21796, 0, 0, 4456485, 2 }, { 0, 7, 25453, 16546, 3, 4, 0, 3 },       { 0, 6, 4453, 16593, 0, 0, 0, 2 },
    { 1, 0, 14625, 22781, 0, 0, 4456485, 1 }, { 1, 0, 13828, 22828, 0, 0, 4456480, 1 }, { 1, 0, 14625, 23671, 0, 0, 4456457, 1 },
    { 1, 0, 13875, 23625, 0, 0, 4456457, 1 }, { 2, 0, 19218, 23156, 0, 0, 4456457, 2 }, { 2, 0, 19406, 22453, 0, 0, 4456480, 2 },
};
DUNGEON_ATTRB D0341;
ROOMDATA D0341_room[35] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 3, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 3, 0 },
    { 0, 2, 24, 10, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },    { 0, 3, 24, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 1, 20, 0 },
    { 0, 4, 8, 18, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 0, 6, 8, 10, 7, 1, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 10, 20, 0 },
    { 0, 7, 24, 2, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 2, 8, 20, 0 },     { 0, 8, 16, 2, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 7, 0 },
    { 0, 9, 8, 2, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 8, 0 },     { 0, 10, 4, 12, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 11, 12, 20, 6, 0 },
    { 0, 11, 4, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 10, 20, 20, 0 }, { 0, 12, 4, 16, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 10, 20, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 3, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 0, 20, 2, 0 },
    { 1, 2, 23, 23, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 4, 0 },   { 1, 3, 7, 5, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 8, 0 },
    { 1, 4, 27, 21, 3, 1, 0, 0, 0, 7, 0, 0, 0, 0, 6, 5, 2, 20, 0 },     { 1, 5, 29, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 6, 29, 17, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },   { 1, 7, 15, 13, 3, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 1, 9, 20, 0 },
    { 1, 8, 15, 5, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 7, 3, 10, 0 },    { 1, 9, 7, 13, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 7, 0 },
    { 1, 10, 23, 5, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 11, 12, 8, 20, 0 },   { 1, 11, 25, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 1, 12, 25, 13, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 10, 20, 20, 20, 0 }, { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 2, 2, 16, 14, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },
    { 2, 3, 16, 6, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 2, 4, 24, 16, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 6, 0 },
    { 2, 5, 12, 16, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },   { 2, 6, 28, 14, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 7, 4, 14, 7, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 9, 20, 5, 0 },     { 2, 8, 6, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 2, 9, 6, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
};
GIMMICKDATA D0341_gim[16] = {
    { 0, 12, 4546, 13500, 0, 0, 0, 0 },       { 2, 3, 15046, 6843, 2, 0, 0, 1 },        { 2, 3, 15281, 7125, 2, 1, 0, 0 },
    { 2, 3, 14859, 7125, 2, 2, 0, 0 },        { 2, 3, 15046, 7453, 2, 3, 0, 0 },        { 0, 11, 5203, 7125, 0, 0, 4456487, 3 },
    { 1, 6, 23203, 14484, 0, 0, 0, 0 },       { 2, 8, 6000, 9000, 0, 0, 0, 0 },         { 0, 11, 3843, 7125, 0, 0, 4456462, 2 },
    { 0, 11, 5203, 8062, 0, 0, 4456463, 3 },  { 1, 0, 14671, 22687, 0, 0, 4456462, 1 }, { 1, 0, 13781, 22734, 0, 0, 4456463, 1 },
    { 1, 0, 13828, 23625, 0, 0, 4456487, 1 }, { 2, 0, 15609, 23484, 0, 0, 4456462, 1 }, { 2, 0, 14343, 23484, 0, 0, 4456463, 1 },
    { 2, 0, 15609, 24375, 0, 0, 4456487, 1 },
};
DUNGEON_ATTRB D0351;
ROOMDATA D0351_room[32] = {
    { 0, 0, 17, 9, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },    { 0, 1, 17, 5, 2, 0, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 2, 3, 0 },
    { 0, 2, 13, 5, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },      { 0, 3, 21, 5, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },
    { 0, 4, 5, 3, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 2, 0 },       { 0, 5, 25, 3, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 8, 3, 20, 0 },
    { 0, 6, 7, 11, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 4, 12, 20, 20, 0 },      { 0, 8, 27, 11, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 5, 10, 20, 20, 0 },
    { 0, 10, 25, 15, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 8, 11, 20, 20, 0 },    { 0, 11, 25, 23, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 10, 20, 14, 20, 0 },
    { 0, 12, 5, 15, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 6, 13, 20, 20, 0 },     { 0, 13, 5, 23, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 12, 20, 20, 20, 0 },
    { 0, 14, 21, 25, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 11, 0 }, { 1, 0, 31, 11, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 1, 1, 17, 5, 1, 0, 1, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 2, 0 },      { 1, 2, 21, 5, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 4, 0 },
    { 1, 4, 25, 3, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 2, 20, 0 },       { 1, 6, 27, 11, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 0, 0 },
    { 1, 8, 15, 13, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 9, 10, 20, 20, 0 },     { 1, 9, 17, 9, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1, 8, 20, 20, 0 },
    { 1, 10, 15, 21, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 8, 11, 20, 20, 0 },    { 1, 11, 17, 29, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 12, 0 },
    { 1, 12, 21, 29, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 13, 0 },  { 1, 13, 25, 27, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 14, 20, 12, 20, 0 },
    { 1, 14, 27, 23, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 13, 20, 20, 0 }, { 2, 0, 18, 22, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 2, 1, 24, 14, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },    { 2, 2, 16, 14, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },
    { 2, 3, 16, 6, 0, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 2, 5, 4, 0 },       { 2, 4, 24, 6, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 1, 3, 20, 0 },
    { 2, 5, 8, 6, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 3, 0 },       { 2, 6, 8, 14, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
};
GIMMICKDATA D0351_gim[9] = {
    { 2, 0, 15375, 17953, 0, 0, 4456450, 0 },  { 2, 3, 15187, 7171, 2, 0, 0, 1 },         { 2, 0, 14484, 17953, 0, 0, 4456450, 0 },
    { 0, 14, 17156, 19687, 0, 0, 4456450, 2 }, { 0, 14, 17203, 20953, 0, 0, 4456485, 2 }, { 1, 0, 25312, 9140, 0, 0, 4456485, 2 },
    { 1, 0, 24281, 9234, 0, 0, 4456450, 2 },   { 1, 0, 25312, 10453, 0, 0, 4456485, 2 },  { 1, 0, 24234, 10406, 0, 0, 4456450, 2 },
};
DUNGEON_ATTRB D0361;
ROOMDATA D0361_room[31] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 18, 14, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 0, 3, 18, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 4, 18, 10, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 3, 2, 5, 6, 0 },     { 0, 5, 10, 8, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 4, 0 },
    { 0, 6, 22, 8, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 8, 0 },    { 0, 7, 6, 10, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 5, 0 },
    { 0, 8, 30, 10, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 9, 20, 6, 20, 0 },    { 0, 9, 30, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 0, 10, 6, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 5, 4, 0 },    { 1, 2, 7, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 5, 20, 20, 0 },
    { 1, 3, 7, 5, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 2, 20, 20, 0 },      { 1, 4, 23, 21, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 1, 20, 0 },
    { 1, 5, 7, 21, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 1, 0 },     { 1, 6, 23, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 4, 20, 20, 0 },
    { 1, 7, 23, 5, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },     { 1, 8, 25, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 9, 9, 1, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },     { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 7, 4, 0 },     { 2, 2, 16, 14, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 6, 0 },
    { 2, 3, 16, 6, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 2, 4, 24, 22, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 1, 20, 0 },
    { 2, 5, 8, 14, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },    { 2, 6, 24, 14, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 2, 7, 8, 22, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 5, 8, 20, 1, 0 },     { 2, 8, 10, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 2, 9, 26, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
};
GIMMICKDATA D0361_gim[18] = {
    { 0, 9, 24046, 6046, 0, 0, 0, 0 },        { 2, 3, 15000, 8109, 2, 0, 0, 1 },        { 2, 3, 15375, 8906, 2, 1, 0, 0 },
    { 2, 3, 14531, 8906, 2, 2, 0, 0 },        { 2, 3, 15000, 9375, 2, 3, 0, 0 },        { 2, 3, 14906, 7218, 2, 4, 0, 1 },
    { 2, 8, 9000, 24046, 0, 0, 0, 0 },        { 2, 9, 21000, 24000, 3, 4, 0, 0 },       { 0, 10, 6703, 5812, 0, 0, 4456480, 1 },
    { 0, 10, 5296, 5859, 0, 0, 4456480, 1 },  { 1, 0, 14859, 22828, 0, 0, 4456456, 1 }, { 1, 0, 13734, 22781, 0, 0, 4456456, 1 },
    { 1, 0, 14859, 23812, 0, 0, 4456481, 1 }, { 0, 3, 15000, 5906, 3, 4, 0, 1 },        { 1, 0, 13687, 23718, 0, 0, 4456481, 1 },
    { 2, 0, 15750, 23531, 0, 0, 4456456, 1 }, { 2, 0, 14296, 23484, 0, 0, 4456481, 1 }, { 2, 0, 15046, 24093, 0, 0, 4456480, 1 },
};
DUNGEON_ATTRB D0371;
ROOMDATA D0371_room[53] = {
    { 0, 0, 17, 31, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 17, 27, 0, 0, 0, 0, 3, 15, 5, 0, 5, 1, 4, 0, 3, 2, 0 },
    { 0, 2, 21, 27, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },    { 0, 3, 13, 27, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 0, 4, 17, 23, 0, 0, 0, 0, 0, 15, 2, 5, 5, 5, 5, 1, 6, 7, 0 },      { 0, 5, 17, 19, 0, 0, 0, 0, 0, 15, 5, 3, 5, 5, 10, 4, 8, 9, 0 },
    { 0, 6, 13, 23, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 0, 7, 21, 23, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 0, 8, 13, 19, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },    { 0, 9, 21, 19, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 0, 10, 17, 15, 0, 0, 0, 0, 0, 15, 5, 5, 4, 5, 13, 5, 11, 12, 0 },  { 0, 11, 13, 15, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
    { 0, 12, 21, 15, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 0 },  { 0, 13, 17, 11, 0, 0, 0, 0, 0, 3, 0, 5, 0, 0, 14, 10, 20, 20, 0 },
    { 0, 14, 17, 7, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 13, 20, 20, 0 }, { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 2, 0 },    { 1, 2, 23, 21, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },
    { 1, 3, 23, 13, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 9, 2, 4, 20, 0 },      { 1, 4, 15, 13, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 1, 5, 3, 0 },
    { 1, 5, 7, 13, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 7, 6, 20, 4, 0 },      { 1, 6, 7, 21, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 1, 7, 7, 5, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 5, 10, 8, 0 },      { 1, 8, 15, 5, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 1, 9, 23, 5, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 11, 0 },    { 1, 10, 3, 7, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 1, 11, 31, 7, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 9, 20, 0 },    { 2, 0, 31, 18, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 1, 23, 16, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 0, 0 },     { 2, 2, 19, 0, 1, 2, 1, 0, 0, 6, 0, 0, 0, 0, 20, 1, 3, 20, 0 },
    { 2, 3, 3, 0, 2, 2, 2, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 2, 0 },      { 2, 4, 7, 16, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 3, 5, 9, 20, 0 },
    { 2, 5, 7, 24, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 10, 6, 0 },     { 2, 6, 15, 24, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 7, 0 },
    { 2, 7, 23, 24, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 8, 0 },    { 2, 8, 31, 26, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 2, 9, 3, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },     { 2, 10, 3, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 3, 0, 4, 16, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 3, 1, 8, 14, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 2, 0 },
    { 3, 2, 16, 14, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 5, 20, 1, 3, 0 },     { 3, 3, 24, 14, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 6, 2, 9, 0 },
    { 3, 4, 16, 22, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 8, 7, 6, 0 },     { 3, 5, 16, 6, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 3, 6, 24, 22, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 4, 20, 0 },     { 3, 7, 8, 22, 1, 1, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 3, 8, 18, 30, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 4, 20, 20, 20, 0 },  { 3, 9, 32, 16, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 4, 0, 18, 1, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 4, 1, 16, 25, 0, 1, 0, 0, 2, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 4, 2, 18, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },     { 4, 3, 16, 5, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 4, 20, 20, 0 },
    { 4, 4, 16, 13, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },
};
GIMMICKDATA D0371_gim[26] = {
    { 0, 4, 14250, 18703, 3, 7, 0, 0 },       { 0, 5, 14343, 15796, 3, 8, 0, 0 },       { 0, 10, 14343, 12703, 3, 9, 0, 0 },
    { 0, 13, 14296, 9703, 3, 10, 0, 0 },      { 0, 1, 14296, 21796, 3, 11, 0, 0 },      { 0, 14, 14906, 7218, 0, 0, 4456451, 0 },
    { 4, 2, 15000, 18281, 3, 6, 0, 0 },       { 1, 11, 25218, 6796, 0, 0, 0, 3 },       { 1, 11, 24703, 6796, 0, 0, 0, 3 },
    { 1, 11, 24187, 6796, 0, 0, 0, 3 },       { 2, 10, 3750, 21000, 0, 0, 0, 2 },       { 3, 9, 25500, 13546, 3, 4, 0, 0 },
    { 0, 14, 13546, 7125, 0, 0, 4456451, 0 }, { 0, 14, 13593, 6140, 0, 0, 4456450, 0 }, { 0, 14, 14859, 6234, 0, 0, 4456450, 0 },
    { 1, 0, 15000, 23203, 0, 0, 4456457, 0 }, { 1, 0, 13593, 23156, 0, 0, 4456457, 0 }, { 2, 0, 24703, 14390, 0, 0, 4456450, 2 },
    { 2, 0, 24796, 15656, 0, 0, 4456451, 2 }, { 3, 0, 4218, 12890, 0, 0, 4456450, 3 },  { 3, 0, 4265, 14062, 0, 0, 4456451, 3 },
    { 3, 0, 5109, 14109, 0, 0, 4456457, 3 },  { 3, 0, 4968, 12843, 0, 0, 4456457, 3 },  { 4, 0, 15515, 2015, 0, 0, 4456457, 0 },
    { 4, 0, 14531, 2015, 0, 0, 4456450, 0 },  { 4, 0, 15562, 2812, 0, 0, 4456451, 0 },
};
DUNGEON_ATTRB D0391;
ROOMDATA D0391_room[34] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 16, 10, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 4, 5, 0 },     { 0, 3, 18, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 8, 10, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 7, 20, 8, 2, 0 },     { 0, 5, 24, 10, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 2, 11, 0 },
    { 0, 6, 26, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },  { 0, 7, 10, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 8, 4, 12, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 0, 11, 32, 12, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 1, 0, 23, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 }, { 1, 1, 17, 25, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 14, 20, 13, 4, 0 },
    { 1, 2, 15, 13, 5, 1, 0, 0, 2, 3, 0, 0, 0, 0, 3, 14, 20, 20, 0 },   { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 21, 23, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 5, 0, 1, 20, 0 },     { 1, 5, 23, 19, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 9, 0 },
    { 1, 6, 7, 19, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 7, 0 },    { 1, 7, 11, 19, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 13, 6, 20, 0 },
    { 1, 8, 25, 11, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 9, 20, 20, 0 },   { 1, 9, 27, 19, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 5, 20, 0 },
    { 1, 10, 5, 11, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },   { 1, 11, 11, 31, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 13, 20, 20, 20, 0 },
    { 1, 13, 9, 23, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 11, 20, 1, 0 },   { 1, 14, 17, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 1, 20, 20, 0 },
    { 2, 0, 26, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 7, 20, 20, 20, 0 }, { 2, 1, 22, 22, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 7, 0 },
    { 2, 2, 18, 14, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 4, 0 },    { 2, 3, 16, 6, 5, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 4, 22, 14, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 2, 20, 0 },    { 2, 5, 22, 18, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 11, 6, 0 },
    { 2, 6, 26, 18, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 5, 20, 0 },    { 2, 7, 26, 22, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 6, 0, 1, 20, 0 },
    { 2, 10, 18, 22, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },  { 2, 11, 18, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
};
GIMMICKDATA D0391_gim[12] = {
    { 2, 11, 15328, 14953, 0, 0, 0, 0 }, { 2, 3, 15093, 7500, 2, 0, 0, 0 },  { 2, 3, 15046, 7968, 2, 1, 0, 0 },   { 2, 3, 15046, 8343, 2, 2, 0, 0 },
    { 2, 3, 15375, 8203, 2, 3, 0, 0 },   { 2, 3, 14718, 8203, 2, 4, 0, 0 },  { 2, 11, 14625, 14953, 0, 0, 0, 0 }, { 1, 2, 14343, 12796, 2, 12, 0, 1 },
    { 2, 10, 15000, 18093, 0, 0, 0, 0 }, { 1, 11, 9750, 24750, 0, 0, 0, 0 }, { 0, 7, 9046, 6046, 0, 0, 0, 1 },    { 0, 11, 25500, 10546, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0401;
ROOMDATA D0401_room[28] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 3, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 1, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 18, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 0, 4, 18, 10, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 3, 2, 6, 5, 0 },     { 0, 5, 22, 8, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 0, 6, 10, 8, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 7, 2, 0 },    { 1, 2, 23, 23, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 5, 20, 1, 4, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 11, 20, 20, 0 }, { 1, 4, 27, 23, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 12, 2, 20, 0 },
    { 1, 5, 23, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },    { 1, 6, 21, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 11, 20, 0 },
    { 1, 7, 11, 23, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 9, 20, 8, 1, 0 },    { 1, 8, 7, 23, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 13, 20, 7, 0 },
    { 1, 9, 11, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 10, 7, 20, 20, 0 },   { 1, 10, 9, 11, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 11, 0 },
    { 1, 11, 17, 13, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 10, 6, 0 },  { 1, 12, 25, 27, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 13, 5, 27, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },   { 2, 0, 10, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 6, 5, 0 },    { 2, 2, 18, 18, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 2, 3, 16, 6, 5, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 2, 4, 18, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },
    { 2, 5, 24, 22, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },  { 2, 6, 8, 22, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 1, 0 },
};
GIMMICKDATA D0401_gim[10] = {
    { 0, 1, 15234, 17343, 2, 2, 0, 0 }, { 0, 1, 15000, 17062, 2, 0, 0, 0 }, { 0, 1, 14812, 17390, 2, 1, 0, 0 }, { 0, 1, 15000, 18421, 2, 9, 0, 0 },
    { 2, 3, 15093, 8437, 2, 3, 0, 0 },  { 2, 3, 15000, 6984, 2, 4, 0, 1 },  { 2, 3, 15093, 7781, 2, 5, 0, 1 },  { 2, 3, 15093, 8718, 2, 6, 0, 0 },
    { 2, 3, 15796, 9140, 2, 7, 0, 0 },  { 2, 3, 14531, 9140, 2, 8, 0, 0 },
};
DUNGEON_ATTRB D0411;
ROOMDATA D0411_room[30] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 11, 0, 20, 20, 0 },
    { 0, 2, 14, 10, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 9, 12, 20, 8, 0 },   { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 0, 4, 22, 14, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 5, 20, 11, 6, 0 },   { 0, 5, 22, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 4, 8, 20, 0 },
    { 0, 6, 26, 12, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },   { 0, 7, 22, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 0, 8, 18, 10, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 2, 20, 0 },    { 0, 9, 14, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 11, 18, 14, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 12, 4, 0 },  { 0, 12, 14, 14, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 13, 11, 0 },
    { 0, 13, 6, 12, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 12, 0 },  { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 17, 25, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 9, 10, 0 },   { 1, 2, 15, 13, 0, 1, 0, 0, 2, 3, 0, 0, 0, 0, 3, 4, 20, 20, 0 },
    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },  { 1, 4, 17, 21, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 5, 20, 0 },
    { 1, 5, 13, 21, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 9, 6, 4, 0 },    { 1, 6, 5, 19, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 7, 21, 21, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 8, 0 },  { 1, 8, 25, 19, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 1, 9, 13, 25, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },    { 1, 10, 21, 25, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 1, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 2, 3, 16, 6, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 4, 24, 14, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 2, 5, 8, 14, 14, 1, 0, 0, 3, 8, 0, 0, 0, 0, 20, 20, 20, 2, 4522050 },
};
GIMMICKDATA D0411_gim[12] = {
    { 0, 1, 14812, 15140, 2, 10, 0, 1 }, { 0, 1, 15421, 15890, 2, 1, 0, 3 }, { 0, 1, 14718, 15890, 2, 2, 0, 2 }, { 0, 1, 15375, 16546, 2, 3, 0, 3 },
    { 0, 1, 14718, 16500, 2, 4, 0, 2 },  { 0, 1, 15093, 16125, 2, 0, 0, 0 }, { 1, 2, 14343, 12750, 2, 5, 0, 1 }, { 2, 5, 10406, 13078, 2, 6, 0, 3 },
    { 0, 1, 15468, 15093, 2, 11, 0, 1 }, { 0, 7, 18093, 6046, 0, 0, 0, 1 },  { 2, 5, 10312, 13406, 2, 7, 0, 3 }, { 2, 5, 10406, 13781, 2, 8, 0, 3 },
};
DUNGEON_ATTRB D0421;
ROOMDATA D0421_room[18] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 12, 10, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },
    { 0, 3, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 21, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 2, 0, 5, 20, 0 },     { 1, 2, 15, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 15, 5, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 4, 20, 0 },     { 1, 4, 11, 7, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 7, 3, 0 },
    { 1, 5, 11, 23, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 1, 0 },   { 1, 7, 3, 5, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 9, 20, 20, 0 },
    { 1, 8, 3, 21, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 5, 0 },     { 1, 9, 3, 13, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 8, 20, 20, 0 },
    { 1, 10, 5, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 12, 14, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 3, 0, 2, 4, 0 },     { 2, 2, 4, 18, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 3, 16, 6, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },    { 2, 4, 28, 18, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0421_gim[14] = {
    { 1, 4, 9703, 6796, 0, 0, 0, 2 },         { 2, 3, 15000, 6937, 2, 0, 0, 1 },        { 2, 3, 15000, 7500, 2, 1, 0, 0 },
    { 2, 3, 15515, 7734, 2, 2, 0, 0 },        { 2, 3, 14671, 7687, 2, 3, 0, 0 },        { 0, 3, 15750, 5625, 0, 0, 4456451, 3 },
    { 0, 3, 14296, 5625, 0, 0, 4456450, 2 },  { 0, 3, 15750, 6468, 0, 0, 4456487, 3 },  { 1, 0, 14718, 23296, 0, 0, 4456450, 1 },
    { 1, 0, 13828, 23250, 0, 0, 4456451, 1 }, { 2, 0, 15609, 23578, 0, 0, 4456487, 3 }, { 2, 0, 15609, 24562, 0, 0, 4456451, 3 },
    { 2, 0, 14437, 23625, 0, 0, 4456487, 2 }, { 2, 0, 14437, 24562, 0, 0, 4456450, 2 },
};
DUNGEON_ATTRB D0431;
ROOMDATA D0431_room[25] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 5, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 18, 14, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 4, 1, 5, 6, 0 },     { 0, 3, 8, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 0, 4, 18, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 0, 5, 14, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 2, 0 },
    { 0, 6, 22, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 7, 0 },   { 0, 7, 26, 12, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 6, 20, 0 },
    { 0, 8, 6, 12, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 5, 0 },     { 0, 9, 28, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 1, 2, 15, 13, 0, 1, 0, 0, 3, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 23, 23, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 10, 20, 1, 20, 0 },   { 1, 5, 11, 23, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 1, 6, 11, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 5, 20, 20, 0 },    { 1, 7, 11, 15, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 1, 10, 23, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 4, 20, 20, 0 },  { 1, 11, 23, 15, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 3, 1, 4, 20, 0 },     { 2, 3, 16, 6, 0, 1, 0, 0, 4, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 4, 8, 14, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
};
GIMMICKDATA D0431_gim[8] = {
    { 2, 3, 15046, 9468, 2, 2, 0, 0 }, { 1, 2, 14296, 12890, 2, 1, 0, 1 }, { 2, 3, 15093, 7687, 2, 0, 0, 1 }, { 2, 3, 15375, 9562, 2, 3, 0, 0 },
    { 2, 3, 14671, 9562, 2, 4, 0, 0 }, { 2, 3, 14718, 7828, 2, 5, 0, 0 },  { 2, 3, 15468, 7828, 2, 6, 0, 0 }, { 0, 9, 22500, 7453, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0441;
ROOMDATA D0441_room[29] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 16, 18, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 6, 0 },
    { 0, 4, 12, 20, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 1, 0 },       { 0, 5, 12, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 9, 20, 20, 0 },
    { 0, 6, 24, 20, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 1, 20, 0 },        { 0, 7, 24, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 8, 20, 20, 0 },
    { 0, 8, 22, 28, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 10, 20, 0 },       { 0, 9, 10, 28, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 0, 10, 18, 30, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 8, 0 },    { 1, 0, 23, 23, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 1, 15, 21, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 0, 0 },        { 1, 2, 15, 13, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 3, 0 },
    { 1, 3, 23, 15, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },        { 1, 4, 23, 11, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 9, 0 },
    { 1, 5, 11, 15, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 2, 0 },        { 1, 6, 11, 11, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 10, 20, 0 },
    { 1, 9, 27, 11, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 12, 4, 20, 0 },       { 1, 10, 7, 11, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 11, 20, 6, 0 },
    { 1, 11, 7, 15, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 10, 20, 20, 20, 0 },      { 1, 12, 27, 15, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 9, 20, 20, 20, 0 },
    { 2, 0, 8, 8, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 5, 20, 20, 0 },       { 2, 2, 18, 14, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 3, 7, 4, 6, 0 },
    { 2, 3, 16, 6, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 4522266 }, { 2, 4, 14, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 2, 0 },
    { 2, 5, 6, 12, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 0, 20, 20, 4, 0 },         { 2, 6, 22, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 8, 0 },
    { 2, 7, 18, 18, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },       { 2, 8, 26, 12, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 6, 20, 0 },
    { 2, 9, 28, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
};
GIMMICKDATA D0441_gim[7] = {
    { 1, 11, 6750, 12187, 0, 0, 0, 0 }, { 2, 3, 15093, 9609, 2, 0, 0, 1 },  { 2, 3, 15421, 9656, 2, 1, 0, 3 }, { 2, 3, 14765, 9656, 2, 2, 0, 2 },
    { 1, 11, 6750, 12843, 0, 0, 0, 0 }, { 1, 11, 6750, 13453, 0, 0, 0, 0 }, { 2, 9, 22500, 7593, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0451;
ROOMDATA D0451_room[29] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 12, 10, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 16, 2, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },     { 0, 3, 24, 2, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 5, 0 },
    { 0, 4, 8, 2, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },     { 0, 5, 32, 4, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 0, 7, 4, 4, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 4, 0 },     { 0, 8, 4, 8, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 1, 0, 17, 9, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 1, 1, 15, 13, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 0, 20, 4, 5, 0 },
    { 1, 2, 31, 3, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 11, 20, 20, 0 }, { 1, 3, 3, 7, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
    { 1, 4, 7, 13, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 1, 0 },    { 1, 5, 23, 13, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },
    { 1, 8, 23, 5, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 11, 0 },   { 1, 10, 7, 5, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 3, 20, 0 },
    { 1, 11, 31, 7, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 8, 20, 0 },    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 22, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 7, 0 },    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 5, 10, 0 },
    { 2, 3, 16, 6, 0, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 2, 4, 12, 24, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 2, 5, 12, 16, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 2, 0 },   { 2, 6, 12, 20, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 5, 4, 8, 20, 0 },
    { 2, 7, 24, 24, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 1, 20, 0 },    { 2, 8, 4, 18, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 2, 9, 24, 20, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 10, 7, 20, 11, 0 },  { 2, 10, 24, 16, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 2, 20, 0 },
    { 2, 11, 28, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 9, 20, 0 },
};
GIMMICKDATA D0451_gim[7] = {
    { 2, 3, 15000, 8015, 2, 1, 0, 0 }, { 2, 3, 15000, 7593, 2, 0, 0, 1 }, { 2, 3, 15609, 8859, 2, 2, 0, 0 },   { 2, 3, 14390, 8953, 2, 3, 0, 0 },
    { 0, 5, 25500, 4453, 0, 0, 0, 3 }, { 1, 3, 3703, 6750, 0, 0, 0, 2 },  { 2, 11, 22546, 16593, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0461;
ROOMDATA D0461_room[23] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 16, 10, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 0, 4, 24, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },
    { 0, 5, 8, 18, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },     { 0, 6, 10, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 5, 20, 20, 0 },
    { 0, 7, 8, 6, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },   { 0, 8, 26, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },
    { 0, 9, 24, 6, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },    { 1, 0, 15, 29, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 17, 25, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 3, 0 },     { 1, 2, 11, 9, 0, 2, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 3, 21, 25, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 1, 5, 13, 25, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 0, 12, 24, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 }, { 2, 1, 16, 22, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 0, 20, 0 },
    { 2, 2, 18, 18, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 4, 1, 5, 6, 0 },     { 2, 3, 16, 6, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 4, 18, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },    { 2, 5, 14, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 2, 0 },
    { 2, 6, 22, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 7, 0 },   { 2, 7, 26, 16, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 2, 9, 6, 16, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
};
GIMMICKDATA D0461_gim[4] = {
    { 1, 5, 11296, 20390, 0, 0, 0, 2 },
    { 2, 3, 15000, 7453, 2, 0, 0, 1 },
    { 2, 3, 15140, 8156, 2, 1, 0, 0 },
    { 2, 3, 14718, 8343, 2, 2, 0, 0 },
};
DUNGEON_ATTRB D0471;
ROOMDATA D0471_room[30] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 2, 0 },
    { 0, 2, 24, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 3, 16, 10, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 1, 7, 5, 0 },
    { 0, 4, 24, 2, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 6, 20, 0 },     { 0, 5, 24, 10, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 0, 6, 16, 2, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 4, 0 },    { 0, 7, 8, 10, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 9, 20, 3, 0 },
    { 0, 8, 10, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 0, 9, 10, 18, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 1, 0, 17, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 21, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 8, 4, 0 },
    { 1, 2, 15, 13, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 3, 20, 7, 10, 0 },   { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 23, 23, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },   { 1, 5, 27, 21, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 6, 13, 4, 20, 0 },
    { 1, 6, 27, 13, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 12, 5, 10, 20, 0 },   { 1, 7, 11, 15, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 8, 11, 23, 2, 0, 2, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 1, 0 },    { 1, 9, 11, 19, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 8, 11, 20, 0 },
    { 1, 10, 23, 15, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 6, 0 },  { 1, 11, 3, 17, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 9, 0 },
    { 1, 12, 29, 9, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },   { 1, 13, 29, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 2, 0, 12, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 }, { 2, 1, 18, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 2, 0 },
    { 2, 2, 22, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 2, 3, 18, 4, 34, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 4, 10, 24, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 1, 0 },   { 2, 5, 24, 20, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 3, 2, 20, 20, 0 },
};
GIMMICKDATA D0471_gim[6] = {
    { 2, 5, 19546, 15421, 3, 6, 0, 0 }, { 1, 12, 23296, 8250, 0, 0, 0, 1 },  { 0, 9, 9000, 15093, 0, 0, 0, 0 },
    { 2, 3, 19687, 7921, 2, 0, 0, 1 },  { 1, 13, 23296, 23343, 0, 0, 0, 0 }, { 1, 7, 9703, 12796, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0481;
ROOMDATA D0481_room[25] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },
    { 0, 2, 24, 18, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 3, 16, 10, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 5, 0 },
    { 0, 4, 8, 18, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 1, 0 },     { 0, 5, 24, 10, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 3, 20, 0 },
    { 0, 8, 8, 10, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 0, 9, 16, 2, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 1, 0, 16, 26, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 16, 18, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 11, 4, 0 },
    { 1, 2, 10, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 10, 8, 20, 0 },    { 1, 3, 24, 16, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 4, 20, 20, 0 },
    { 1, 4, 24, 20, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 1, 5, 22, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 6, 20, 0 },
    { 1, 6, 18, 10, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 2, 5, 0 },  { 1, 8, 6, 10, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 10, 12, 16, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 11, 20, 20, 0 },  { 1, 11, 12, 20, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 1, 0 },
    { 2, 0, 24, 16, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 2, 20, 0 }, { 2, 1, 16, 22, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 4, 0, 0 },     { 2, 3, 16, 6, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 5505035 },
    { 2, 4, 12, 16, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 5, 6, 20, 2, 0 },    { 2, 5, 12, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 6, 12, 20, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
};
GIMMICKDATA D0481_gim[3] = { { 2, 5, 10453, 10500, 0, 0, 3211331, 1 }, { 2, 6, 10453, 16546, 0, 0, 0, 0 }, { 1, 8, 5953, 9046, 0, 0, 0, 2 } };
DUNGEON_ATTRB D0491;
ROOMDATA D0491_room[25] = {
    { 0, 0, 18, 9, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 16, 1, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 0, 2, 24, 3, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },    { 0, 3, 12, 3, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },
    { 0, 4, 4, 1, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 3, 0 },     { 0, 5, 28, 1, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 2, 20, 0 },
    { 0, 6, 30, 9, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 7, 20, 20, 0 },     { 0, 7, 28, 13, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 9, 20, 0 },
    { 0, 8, 6, 9, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 10, 20, 20, 0 },     { 0, 9, 20, 13, 13, 1, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 0, 10, 4, 13, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 11, 0 },   { 0, 11, 12, 13, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 0 },
    { 1, 0, 23, 21, 12, 1, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 1, 1, 15, 21, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 4, 5, 0, 0 },
    { 1, 2, 15, 13, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 17, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 1, 5, 7, 21, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 14, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 2, 3, 16, 6, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 5570585 },
    { 2, 4, 24, 14, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 2, 5, 8, 14, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },
    { 2, 7, 4, 16, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
};
GIMMICKDATA D0491_gim[2] = { { 1, 4, 14250, 23250, 3, 4, 0, 0 }, { 2, 7, 4500, 13593, 0, 0, 0, 2 } };
DUNGEON_ATTRB D0501;
ROOMDATA D0501_room[26] = {
    { 0, 0, 18, 26, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 18, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 7, 0 },
    { 0, 4, 12, 20, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },   { 0, 5, 8, 20, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 10, 6, 20, 4, 0 },
    { 0, 6, 6, 24, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },    { 0, 7, 24, 20, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 8, 0 },
    { 0, 8, 28, 20, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 11, 9, 7, 20, 0 },    { 0, 9, 26, 24, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 0, 10, 6, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 13, 5, 20, 20, 0 },   { 0, 11, 26, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 12, 8, 20, 20, 0 },
    { 0, 12, 28, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 11, 20, 20, 0 },  { 0, 13, 8, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 1, 0, 17, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 1, 1, 21, 19, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 2, 20, 0 },
    { 1, 2, 17, 21, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 1, 0 },    { 1, 3, 17, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 1, 5, 17, 13, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 8, 0 },    { 1, 6, 9, 19, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 2, 0 },
    { 1, 8, 21, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 1, 5, 20, 0 },    { 1, 9, 9, 11, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 2, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 22, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 5, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 2, 3, 16, 6, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 4718657 },
    { 2, 4, 8, 22, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 2, 5, 24, 22, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0501_gim[2] = { { 0, 12, 22546, 7031, 0, 0, 0, 0 }, { 0, 12, 22546, 7875, 0, 0, 0, 0 } };
DUNGEON_ATTRB D0511;
ROOMDATA D0511_room[33] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 28, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 20, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 0, 3, 10, 4, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 0, 4, 22, 22, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 0, 5, 10, 22, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 6, 16, 0, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 1, 0, 17, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 1, 2, 17, 20, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 5, 1, 4, 3, 0 },
    { 1, 3, 21, 20, 2, 0, 2, 0, 0, 5, 0, 0, 0, 0, 6, 20, 2, 20, 0 },    { 1, 4, 13, 20, 2, 0, 2, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 2, 0 },
    { 1, 5, 17, 16, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 1, 6, 21, 16, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 3, 20, 20, 0 },
    { 1, 7, 13, 16, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 10, 4, 20, 20, 0 },   { 1, 8, 17, 12, 1, 0, 1, 0, 0, 13, 0, 0, 0, 0, 11, 20, 10, 9, 0 },
    { 1, 9, 21, 12, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 6, 8, 20, 0 },    { 1, 10, 13, 12, 1, 0, 1, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 8, 0 },
    { 1, 11, 17, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 }, { 2, 0, 17, 33, 12, 0, 0, 0, 3, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 15, 25, 3, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 2, 0 },    { 2, 2, 23, 25, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },
    { 2, 3, 23, 17, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },    { 2, 4, 23, 9, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 3, 5, 20, 0 },
    { 2, 5, 15, 9, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 10, 9, 20, 4, 0 },    { 2, 6, 7, 25, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },
    { 2, 7, 7, 17, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },     { 2, 8, 7, 9, 1, 1, 1, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 2, 9, 17, 17, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },   { 2, 10, 17, 5, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 3, 0, 18, 31, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 3, 1, 16, 23, 5, 1, 0, 0, 5, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 3, 2, 12, 7, 30, 2, 0, 1, 6, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
};
GIMMICKDATA D0511_gim[10] = {
    { 3, 1, 15093, 22125, 2, 1, 0, 0 },  { 3, 1, 15421, 21046, 2, 0, 0, 0 }, { 3, 1, 15234, 20015, 2, 2, 0, 1 }, { 3, 1, 15515, 18796, 2, 3, 0, 3 },
    { 3, 1, 14859, 18796, 2, 4, 0, 2 },  { 3, 1, 15093, 17671, 3, 6, 0, 0 }, { 0, 5, 8953, 18000, 3, 30, 0, 0 }, { 1, 5, 14203, 13593, 3, 31, 0, 0 },
    { 2, 9, 14250, 14250, 3, 32, 0, 0 }, { 0, 4, 17953, 17906, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0521;
ROOMDATA D0521_room[25] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },
    { 0, 2, 16, 20, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 0, 3, 22, 20, 1, 2, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 0, 4, 10, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 8, 3, 0 },     { 1, 2, 17, 20, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 3, 23, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 1, 4, 23, 16, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 5, 3, 20, 20, 0 },
    { 1, 5, 23, 8, 3, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },     { 1, 6, 15, 8, 3, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 7, 10, 5, 0 },
    { 1, 7, 17, 16, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 }, { 1, 8, 7, 24, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 1, 0 },
    { 1, 9, 7, 16, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 10, 8, 20, 20, 0 },    { 1, 10, 7, 8, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 6, 0 },
    { 2, 0, 18, 19, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 }, { 2, 1, 8, 3, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 2, 16, 3, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 2, 3, 8, 11, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 1, 7, 20, 4, 0 },
    { 2, 4, 16, 11, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 2, 0, 3, 5, 0 },     { 2, 5, 24, 11, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 6, 8, 4, 20, 0 },
    { 2, 6, 24, 3, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 2, 7, 10, 19, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 8, 26, 19, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
};
GIMMICKDATA D0521_gim[8] = {
    { 2, 2, 15093, 5906, 2, 0, 0, 0 }, { 2, 2, 15375, 6328, 2, 1, 0, 0 },   { 2, 2, 14906, 6328, 2, 2, 0, 0 },  { 2, 2, 15093, 4687, 2, 3, 0, 1 },
    { 2, 4, 15187, 8671, 3, 6, 0, 0 }, { 1, 2, 14203, 16453, 3, 32, 0, 0 }, { 0, 4, 8906, 21046, 3, 31, 0, 0 }, { 2, 8, 21000, 15796, 3, 30, 0, 0 },
};
DUNGEON_ATTRB D0531;
ROOMDATA D0531_room[38] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 7, 0 },
    { 0, 2, 14, 8, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 9, 20, 5, 8, 0 },     { 0, 3, 6, 24, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 0, 4, 22, 16, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 8, 7, 10, 6, 0 },    { 0, 5, 6, 8, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 6, 30, 16, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },   { 0, 7, 22, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 0, 8, 22, 8, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 4, 2, 20, 0 },     { 0, 9, 16, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 10, 18, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },  { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 1, 2, 17, 20, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 17, 16, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 2, 5, 4, 0 },    { 1, 4, 21, 14, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 6, 10, 3, 20, 0 },
    { 1, 5, 9, 14, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 8, 7, 20, 3, 0 },     { 1, 6, 21, 6, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 9, 20, 0 },
    { 1, 7, 11, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },   { 1, 8, 9, 6, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 9, 0 },
    { 1, 9, 17, 8, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 6, 0 },    { 1, 10, 23, 22, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 2, 0, 17, 17, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 2, 1, 15, 21, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 9, 20, 20, 0 },
    { 2, 2, 23, 21, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 8, 20, 20, 0 },    { 2, 3, 7, 21, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 5, 10, 20, 20, 0 },
    { 2, 4, 23, 13, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },    { 2, 5, 7, 13, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 2, 6, 25, 9, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },  { 2, 7, 9, 9, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 8, 23, 29, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 9, 20, 0 },    { 2, 9, 15, 29, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 10, 8, 0 },
    { 2, 10, 7, 29, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 9, 0 },    { 3, 0, 11, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 3, 1, 17, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },    { 3, 2, 11, 6, 19, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 3, 11, 28, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 4, 0 },   { 3, 4, 15, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 1, 20, 3, 20, 0 },
};
GIMMICKDATA D0531_gim[7] = {
    { 3, 2, 14296, 11109, 2, 0, 0, 0 }, { 3, 2, 14718, 11531, 2, 0, 0, 0 }, { 3, 2, 14109, 11484, 2, 0, 0, 0 }, { 0, 10, 14953, 15000, 3, 32, 0, 0 },
    { 3, 1, 14250, 16968, 3, 6, 0, 0 }, { 1, 7, 9750, 18093, 3, 30, 0, 0 }, { 2, 7, 8250, 8250, 3, 31, 0, 0 },
};
DUNGEON_ATTRB D0541;
ROOMDATA D0541_room[28] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 2, 0 },
    { 0, 2, 22, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 0, 3, 22, 16, 7, 1, 0, 0, 0, 7, 0, 0, 0, 0, 10, 2, 4, 20, 0 },
    { 0, 4, 14, 16, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 1, 5, 3, 0 },    { 0, 5, 6, 16, 1, 1, 1, 0, 0, 11, 0, 0, 0, 0, 6, 9, 20, 4, 0 },
    { 0, 6, 6, 8, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 7, 0 },     { 0, 7, 14, 8, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 6, 20, 0 },
    { 0, 8, 16, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 0, 9, 8, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 0, 10, 24, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 1, 2, 15, 16, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 3, 0 },
    { 1, 3, 23, 16, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },    { 1, 4, 33, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 1, 5, 23, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 6, 0 },    { 1, 6, 31, 8, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 7, 5, 20, 0 },
    { 1, 7, 33, 16, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },   { 2, 0, 18, 27, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 1, 16, 11, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 2, 20, 20, 6, 0 },    { 2, 2, 16, 3, 5, 1, 0, 0, 2, 6, 0, 0, 0, 0, 20, 1, 5, 20, 0 },
    { 2, 3, 16, 19, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 1, 0, 8, 4, 0 },     { 2, 4, 24, 19, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 6, 20, 3, 20, 0 },
    { 2, 5, 8, 3, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },     { 2, 6, 24, 11, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 4, 1, 20, 0 },
    { 2, 7, 8, 11, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 1, 0 },    { 2, 8, 12, 21, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
};
GIMMICKDATA D0541_gim[13] = {
    { 2, 2, 15281, 6140, 2, 4, 0, 0 },   { 2, 2, 15656, 6375, 2, 5, 0, 0 },  { 2, 2, 15000, 6328, 2, 6, 0, 0 },  { 2, 2, 15234, 4593, 2, 7, 0, 1 },
    { 0, 0, 13546, 25171, 2, 3, 0, 1 },  { 0, 0, 13546, 25734, 2, 0, 0, 0 }, { 0, 0, 13875, 26062, 2, 1, 0, 0 }, { 0, 0, 13406, 26062, 2, 2, 0, 0 },
    { 2, 2, 15328, 5390, 2, 8, 0, 1 },   { 0, 9, 7500, 19593, 3, 30, 0, 0 }, { 2, 1, 15093, 8671, 3, 6, 0, 0 },  { 1, 7, 26296, 13406, 3, 32, 0, 0 },
    { 2, 8, 10406, 17296, 3, 31, 0, 0 },
};
DUNGEON_ATTRB D0551;
ROOMDATA D0551_room[42] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 14, 24, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 0, 2, 22, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },     { 0, 3, 6, 24, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 0, 4, 24, 20, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 0, 5, 8, 20, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 1, 1, 15, 24, 4, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 2, 0 },
    { 1, 2, 23, 24, 4, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 1, 4, 0 },     { 1, 3, 25, 20, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 2, 20, 20, 0 },
    { 1, 4, 31, 26, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 13, 20, 2, 20, 0 },    { 1, 6, 7, 24, 4, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },
    { 1, 7, 9, 20, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },      { 1, 8, 7, 12, 1, 1, 1, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 11, 25, 16, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 3, 12, 20, 0 },   { 1, 12, 17, 14, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 11, 0 },
    { 1, 13, 31, 22, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 2, 0, 19, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 17, 23, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 7, 0, 2, 3, 0 },      { 2, 2, 13, 25, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },
    { 2, 3, 25, 25, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 6, 20, 1, 20, 0 },     { 2, 4, 23, 13, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 2, 5, 5, 23, 4, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },     { 2, 6, 25, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 3, 20, 20, 0 },
    { 2, 7, 19, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 8, 1, 20, 20, 0 },     { 2, 8, 19, 15, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 7, 9, 20, 0 },
    { 2, 9, 15, 15, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 8, 0 },   { 2, 10, 7, 13, 13, 1, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 },
    { 3, 0, 23, 24, 12, 1, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },  { 3, 1, 19, 26, 1, 0, 1, 0, 0, 13, 0, 0, 0, 0, 2, 20, 3, 0, 0 },
    { 3, 2, 19, 22, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 3, 3, 11, 24, 1, 1, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 4, 0, 18, 27, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 4, 1, 18, 23, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },
    { 4, 2, 16, 15, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 7, 1, 20, 20, 0 },     { 4, 3, 22, 23, 1, 0, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 4, 4, 14, 23, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 4, 7, 18, 11, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 9, 8, 0 },
    { 4, 8, 22, 11, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 11, 0 },   { 4, 9, 14, 11, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 7, 0 },
    { 4, 10, 6, 9, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 9, 0 },     { 4, 11, 26, 9, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },
};
GIMMICKDATA D0551_gim[8] = {
    { 4, 2, 15093, 15187, 2, 0, 0, 0 }, { 4, 2, 15468, 15515, 2, 1, 0, 0 }, { 4, 2, 14859, 15468, 2, 2, 0, 0 }, { 4, 2, 15187, 13171, 2, 3, 0, 1 },
    { 4, 2, 13687, 13968, 2, 4, 0, 0 }, { 0, 4, 19453, 16500, 0, 0, 0, 1 }, { 4, 1, 15000, 17671, 3, 6, 0, 0 }, { 4, 2, 15093, 16171, 2, 5, 0, 0 },
};
DUNGEON_ATTRB D0561;
ROOMDATA D0561_room[29] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 6, 5, 0 },    { 0, 3, 14, 8, 3, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 4, 0 },
    { 0, 4, 22, 8, 4, 1, 0, 0, 0, 7, 0, 0, 0, 0, 8, 5, 3, 20, 0 },      { 0, 5, 22, 16, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },
    { 0, 6, 6, 16, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 2, 0 },     { 0, 7, 6, 8, 4, 1, 0, 0, 0, 11, 0, 0, 0, 0, 9, 6, 20, 3, 0 },
    { 0, 8, 24, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 0, 9, 8, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 24, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 16, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 7, 3, 0 },     { 1, 3, 23, 16, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },
    { 1, 4, 25, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 }, { 1, 5, 15, 8, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 1, 6, 9, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },    { 1, 7, 7, 16, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 2, 0 },
    { 1, 8, 15, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 2, 0, 14, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 10, 20, 20, 20, 0 },
    { 2, 1, 16, 11, 4, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 3, 20, 20, 0 },    { 2, 2, 16, 3, 5, 1, 0, 0, 1, 6, 0, 0, 0, 0, 20, 1, 6, 20, 0 },
    { 2, 3, 18, 19, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 9, 4, 0 },    { 2, 4, 22, 19, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 6, 8, 3, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },     { 2, 7, 8, 11, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 9, 14, 19, 1, 0, 1, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 3, 0 },  { 2, 10, 12, 23, 4, 1, 0, 0, 0, 7, 0, 0, 0, 0, 9, 0, 13, 20, 0 },
    { 2, 13, 4, 23, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
};
GIMMICKDATA D0561_gim[5] = {
    { 2, 2, 15140, 5156, 2, 0, 0, 1 },  { 0, 8, 19453, 4500, 3, 32, 0, 0 },  { 2, 1, 15046, 8625, 3, 6, 0, 0 },
    { 1, 6, 8296, 10453, 3, 31, 0, 0 }, { 2, 4, 17953, 15750, 3, 30, 0, 0 },
};
DUNGEON_ATTRB D0571;
ROOMDATA D0571_room[28] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 4, 0 },
    { 0, 2, 14, 16, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 0, 3, 14, 8, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 22, 24, 3, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 6, 0 },   { 0, 5, 6, 24, 3, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 1, 0 },
    { 0, 6, 30, 26, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 4, 20, 0 }, { 0, 7, 2, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 0, 3, 18, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 4, 0 },  { 1, 1, 15, 24, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 2, 6, 20, 20, 0 },
    { 1, 2, 15, 16, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 3, 1, 4, 5, 0 },     { 1, 3, 15, 8, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 4, 7, 16, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 2, 0 },    { 1, 5, 23, 16, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 7, 0 },
    { 1, 6, 17, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 7, 31, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 2, 0, 17, 4, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 2, 1, 15, 24, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 2, 20, 7, 6, 0 },
    { 2, 2, 15, 16, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 2, 3, 15, 8, 3, 1, 0, 0, 0, 15, 0, 0, 0, 0, 0, 2, 4, 5, 0 },
    { 2, 4, 7, 8, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },     { 2, 5, 23, 8, 2, 1, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 6, 23, 26, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 2, 7, 11, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 0, 12, 27, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 3, 0 }, { 3, 1, 18, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 3, 20, 20, 0 },
    { 3, 2, 12, 5, 31, 2, 0, 1, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 3, 3, 16, 25, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 1, 20, 0, 20, 0 },
};
GIMMICKDATA D0571_gim[4] = {
    { 3, 1, 15000, 16218, 3, 6, 0, 0 },
    { 0, 7, 2906, 21000, 3, 31, 0, 0 },
    { 1, 7, 24796, 15000, 3, 30, 0, 0 },
    { 2, 7, 9750, 21046, 3, 32, 0, 0 },
};
DUNGEON_ATTRB D0591;
ROOMDATA D0591_room[26] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 0, 20, 2, 0 },
    { 0, 2, 22, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 3, 0 },   { 0, 3, 26, 26, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },
    { 0, 4, 24, 18, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 0, 5, 20, 6, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 11, 20, 0 },
    { 0, 6, 18, 14, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 7, 20, 0 }, { 0, 7, 10, 12, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 10, 9, 20, 6, 0 },
    { 0, 8, 16, 20, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 1, 9, 20, 0 },    { 0, 9, 12, 20, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 8, 0 },
    { 0, 10, 12, 8, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 11, 0 },  { 0, 11, 16, 8, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 5, 0 },
    { 1, 0, 11, 26, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 }, { 1, 1, 15, 24, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 9, 0, 3, 0 },
    { 1, 2, 17, 20, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 1, 3, 23, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 9, 17, 32, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 2, 0, 18, 23, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 1, 16, 11, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 2, 3, 20, 11, 0 },   { 2, 2, 16, 3, 0, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 3, 18, 19, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 1, 0, 5, 20, 0 },     { 2, 5, 14, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 3, 0 },
    { 2, 6, 6, 17, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },    { 2, 9, 26, 17, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 10, 20, 20, 20, 0 },
    { 2, 10, 28, 13, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 11, 20, 0 },  { 2, 11, 24, 13, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 10, 0 },
};
GIMMICKDATA D0591_gim[6] = {
    { 2, 2, 15046, 6187, 2, 0, 0, 0 }, { 2, 2, 15375, 6328, 2, 1, 0, 0 }, { 2, 2, 14765, 6375, 2, 2, 0, 0 },
    { 2, 2, 15140, 4031, 2, 3, 0, 1 }, { 2, 2, 15234, 4453, 2, 4, 0, 0 }, { 2, 2, 14906, 4453, 2, 5, 0, 0 },
};
DUNGEON_ATTRB D0601;
ROOMDATA D0601_room[21] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 0, 3, 14, 8, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 7, 6, 0 },
    { 0, 4, 22, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 0, 5, 10, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 6, 22, 10, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 0, 7, 10, 10, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 1, 0, 12, 15, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 2, 0 }, { 1, 1, 18, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 6, 20, 20, 0 },
    { 1, 2, 16, 13, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 1, 0, 3, 0 },     { 1, 3, 24, 15, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 4, 18, 9, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 2, 20, 20, 0 },     { 1, 5, 16, 1, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 1, 6, 16, 25, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 2, 0, 16, 27, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 1, 16, 11, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 2, 3, 20, 5, 0 },    { 2, 2, 16, 3, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 3, 16, 19, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 1, 0, 4, 20, 0 },     { 2, 4, 8, 19, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 2, 5, 24, 11, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0601_gim[9] = {
    { 2, 2, 15000, 6093, 2, 0, 0, 0 }, { 2, 2, 15562, 6234, 2, 1, 0, 0 }, { 2, 2, 14671, 6234, 2, 2, 0, 0 },
    { 2, 2, 15093, 4687, 2, 3, 0, 1 }, { 2, 2, 15234, 7734, 2, 7, 0, 0 }, { 2, 2, 14859, 7734, 2, 8, 0, 0 },
    { 2, 2, 15421, 6656, 2, 4, 0, 3 }, { 2, 2, 15093, 6703, 2, 5, 0, 2 }, { 2, 2, 14531, 6703, 2, 6, 0, 2 },
};
DUNGEON_ATTRB D0611;
ROOMDATA D0611_room[24] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 1, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 16, 20, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },    { 0, 3, 20, 20, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },
    { 0, 4, 12, 20, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 2, 0 },    { 0, 5, 18, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 0, 6, 10, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 4, 20, 20, 0 },    { 0, 7, 20, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 0, 8, 12, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },    { 1, 0, 17, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 1, 2, 17, 20, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 15, 12, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 6, 2, 5, 4, 0 },     { 1, 4, 23, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 7, 0 },
    { 1, 5, 11, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 3, 0 },   { 1, 6, 17, 8, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 3, 20, 20, 0 },
    { 1, 7, 27, 12, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },   { 1, 8, 3, 12, 13, 1, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 9, 15, 0, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },    { 2, 0, 24, 11, 12, 1, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 1, 16, 11, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 3, 4, 0, 0 },     { 2, 2, 16, 3, 0, 1, 0, 0, 4, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 3, 18, 19, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 2, 4, 8, 11, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
};
GIMMICKDATA D0611_gim[8] = {
    { 0, 1, 13546, 18984, 2, 0, 0, 1 }, { 1, 1, 14203, 19078, 2, 1, 0, 1 }, { 2, 2, 14953, 5859, 2, 9, 0, 0 }, { 2, 2, 15421, 5953, 2, 10, 0, 0 },
    { 2, 2, 14671, 5953, 2, 11, 0, 0 }, { 2, 2, 14953, 5296, 2, 8, 0, 1 },  { 0, 8, 10453, 7500, 0, 0, 0, 1 }, { 2, 3, 15046, 15750, 0, 0, 0, 0 },
};
DUNGEON_ATTRB D0621;
ROOMDATA D0621_room[19] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 10, 16, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 6, 3, 0 },
    { 0, 2, 16, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 0, 3, 26, 20, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 0, 6, 2, 20, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 1, 0, 7, 24, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 1, 15, 24, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 0, 4, 0 },    { 1, 2, 15, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 15, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 6, 5, 0 },     { 1, 4, 23, 24, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 5, 23, 8, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 },  { 1, 6, 7, 8, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 2, 0, 6, 17, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 3, 0 },  { 2, 1, 26, 17, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },
    { 2, 2, 16, 3, 0, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },    { 2, 3, 14, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 4, 0 },
    { 2, 4, 18, 19, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 5, 20, 3, 8, 0 },    { 2, 5, 16, 11, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },
    { 2, 8, 22, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },
};
GIMMICKDATA D0621_gim[4] = {
    { 2, 2, 15140, 4921, 2, 0, 0, 1 },
    { 2, 2, 15187, 5437, 2, 1, 0, 0 },
    { 2, 2, 14859, 5625, 2, 2, 0, 0 },
    { 0, 2, 13593, 10546, 3, 4, 0, 1 },
};
DUNGEON_ATTRB D0631;
ROOMDATA D0631_room[19] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 14, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },
    { 0, 2, 24, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },     { 0, 3, 14, 16, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 6, 0 },
    { 0, 4, 8, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },        { 0, 5, 6, 16, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 3, 0 },
    { 0, 6, 22, 16, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 3, 20, 0 },        { 1, 0, 17, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },        { 1, 2, 15, 16, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 3, 0 },
    { 1, 3, 23, 16, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },        { 1, 4, 19, 0, 0, 2, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 7, 0 },
    { 1, 5, 7, 16, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },        { 1, 7, 35, 6, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 0, 12, 21, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 3, 0 },     { 2, 1, 16, 11, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 3, 20, 20, 0 },
    { 2, 2, 16, 3, 14, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 1, 20, 20, 5570572 }, { 2, 3, 16, 19, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 0, 4, 0 },
    { 2, 4, 24, 21, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
};
GIMMICKDATA D0631_gim[4] = {
    { 2, 4, 19453, 17250, 0, 0, 0, 3 },
    { 2, 1, 15093, 10687, 2, 0, 0, 1 },
    { 2, 1, 15187, 11015, 2, 1, 0, 0 },
    { 2, 1, 14906, 11109, 2, 2, 0, 0 },
};
DUNGEON_ATTRB D0641;
ROOMDATA D0641_room[27] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 16, 28, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 6, 5, 0 },
    { 0, 2, 16, 24, 0, 0, 0, 0, 2, 15, 10, 0, 10, 1, 7, 1, 4, 3, 0 },       { 0, 3, 20, 24, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 2, 20, 0 },
    { 0, 4, 12, 24, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 2, 0 },       { 0, 5, 20, 28, 0, 0, 0, 0, 0, 5, 10, 0, 0, 0, 3, 20, 1, 20, 0 },
    { 0, 6, 12, 28, 0, 0, 0, 0, 0, 9, 10, 0, 0, 0, 4, 20, 20, 1, 0 },       { 0, 7, 16, 20, 0, 0, 0, 0, 3, 15, 0, 0, 10, 10, 10, 2, 9, 8, 0 },
    { 0, 8, 20, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },       { 0, 9, 12, 20, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 0, 10, 14, 12, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 11, 7, 20, 20, 0 },      { 0, 11, 16, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 1, 0, 18, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 1, 1, 16, 22, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 18, 18, 0, 0, 0, 0, 4, 15, 9, 0, 2, 9, 5, 1, 3, 4, 0 },         { 1, 3, 14, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 4, 22, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },       { 1, 5, 18, 14, 0, 0, 0, 0, 5, 15, 9, 0, 3, 9, 8, 2, 7, 6, 0 },
    { 1, 6, 22, 14, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },       { 1, 7, 14, 14, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 8, 18, 10, 0, 0, 0, 0, 6, 15, 0, 0, 9, 9, 11, 5, 9, 10, 0 },       { 1, 9, 14, 10, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 8, 0 },
    { 1, 10, 22, 10, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },      { 1, 11, 18, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 2, 0, 18, 19, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 2, 1, 16, 11, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 3, 14, 1, 0, 0, 7, 2, 0, 0, 0, 0, 20, 1, 20, 20, 4522267 },
};
GIMMICKDATA D0641_gim[14] = {
    { 0, 2, 13546, 19546, 2, 0, 0, 1 },  { 0, 7, 13546, 16500, 2, 1, 0, 1 }, { 0, 0, 13546, 25500, 2, 8, 0, 1 },  { 0, 7, 13593, 17343, 3, 7, 0, 0 },
    { 0, 1, 13546, 23109, 3, 16, 0, 0 }, { 1, 2, 14953, 15093, 2, 2, 0, 1 }, { 1, 5, 14953, 12000, 2, 3, 0, 1 },  { 1, 8, 14953, 9000, 2, 4, 0, 1 },
    { 1, 5, 15000, 12750, 3, 8, 0, 0 },  { 1, 8, 14906, 9750, 3, 9, 0, 0 },  { 1, 1, 15093, 21609, 3, 15, 0, 0 }, { 2, 2, 15093, 7312, 2, 6, 0, 0 },
    { 2, 2, 14765, 7500, 2, 7, 0, 0 },   { 2, 2, 15000, 6890, 2, 5, 0, 1 },
};
DUNGEON_ATTRB D0651;
ROOMDATA D0651_room[22] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 11, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 3, 0 },
    { 0, 3, 22, 24, 11, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },  { 0, 4, 6, 24, 11, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
    { 0, 5, 30, 26, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 0, 6, 2, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 1, 0, 11, 26, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 }, { 1, 1, 15, 24, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 0, 2, 0 },
    { 1, 2, 23, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 1, 3, 15, 16, 6, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 1, 4, 15, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 6, 5, 0 },     { 1, 5, 23, 10, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 7, 0 },
    { 1, 6, 11, 10, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 4, 0 },   { 1, 7, 27, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 5, 20, 0 },
    { 1, 8, 3, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 6, 0 },    { 1, 9, 27, 16, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 1, 10, 3, 16, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },   { 2, 0, 16, 19, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 11, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },     { 2, 2, 16, 3, 14, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 1, 20, 20, 4522268 },
    { 2, 3, 24, 13, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 2, 4, 12, 13, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
};
GIMMICKDATA D0651_gim[6] = {
    { 2, 2, 14953, 6843, 2, 0, 0, 1 }, { 2, 2, 15187, 7218, 2, 1, 0, 0 },  { 2, 2, 14765, 7312, 2, 2, 0, 0 },
    { 0, 6, 2953, 21000, 0, 0, 0, 2 }, { 2, 4, 10406, 11250, 0, 0, 0, 2 }, { 2, 3, 19500, 11296, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0661;
ROOMDATA D0661_room[40] = {
    { 0, 0, 17, 29, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 15, 21, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 17, 17, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 6, 1, 20, 9, 0 },    { 0, 3, 25, 5, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 0, 4, 7, 9, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 12, 10, 20, 6, 0 },    { 0, 5, 23, 9, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 3, 11, 6, 20, 0 },
    { 0, 6, 15, 9, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 4, 5, 0 },     { 0, 8, 13, 17, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 2, 0 },
    { 0, 9, 21, 17, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 11, 0 },  { 0, 10, 9, 17, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 8, 0 },
    { 0, 11, 25, 17, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 9, 20, 0 },   { 0, 12, 9, 5, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 1, 0, 19, 21, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 5, 20, 20, 20, 0 }, { 1, 1, 19, 5, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 2, 17, 9, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 1, 5, 4, 3, 0 },      { 1, 3, 25, 9, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 4, 9, 9, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },     { 1, 5, 19, 17, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 0, 17, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 11, 15, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 2, 2, 27, 19, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 2, 3, 3, 19, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 1, 0 },
    { 2, 4, 5, 15, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },     { 2, 5, 29, 15, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 2, 6, 27, 7, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 8, 20, 0 },     { 2, 7, 3, 7, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 9, 0 },
    { 2, 8, 19, 7, 13, 1, 0, 0, 2, 40, 0, 0, 0, 0, 20, 20, 20, 6, 0 },  { 2, 9, 11, 7, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 3, 0, 24, 28, 12, 1, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 3, 1, 16, 28, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 2, 0, 0 },
    { 3, 2, 8, 28, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 3, 3, 12, 12, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 3, 4, 18, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 4, 0, 19, 20, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 4, 1, 17, 12, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 3, 4, 0 },     { 4, 2, 17, 4, 0, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 4, 3, 13, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },   { 4, 4, 25, 14, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 6, 0 },
    { 4, 5, 5, 12, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },    { 4, 6, 29, 12, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
};
GIMMICKDATA D0661_gim[3] = { { 0, 0, 14250, 22640, 2, 0, 0, 1 }, { 2, 8, 15281, 8250, 2, 1, 0, 2 }, { 4, 2, 15796, 5625, 2, 2, 0, 1 } };
DUNGEON_ATTRB D0671;
ROOMDATA D0671_room[25] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 1, 3, 20, 0 },    { 0, 3, 6, 16, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 5, 4, 20, 2, 0 },
    { 0, 4, 8, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },    { 0, 5, 8, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 16, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 3, 0 },   { 1, 3, 23, 16, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 4, 5, 2, 20, 0 },
    { 1, 4, 25, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 1, 5, 25, 24, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 0, 17, 4, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 2, 1, 13, 16, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 2, 11, 20, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 1, 20, 9, 6, 0 },    { 2, 3, 15, 8, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 0, 20, 5, 4, 0 },
    { 2, 4, 23, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 3, 20, 0 },     { 2, 5, 11, 10, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 3, 0 },
    { 2, 6, 19, 16, 1, 2, 1, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },    { 2, 7, 3, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 5, 0 },
    { 2, 8, 5, 16, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 7, 9, 20, 20, 0 },     { 2, 9, 3, 20, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 2, 0 },
    { 3, 0, 18, 29, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 3, 1, 16, 21, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 3, 2, 12, 5, 35, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
};
GIMMICKDATA D0671_gim[4] = {
    { 3, 1, 15046, 16125, 3, 6, 0, 1 },
    { 3, 2, 14906, 9609, 2, 0, 0, 1 },
    { 1, 4, 20203, 10406, 0, 0, 0, 1 },
    { 0, 4, 7453, 19546, 0, 0, 0, 0 },
};
DUNGEON_ATTRB D0681;
ROOMDATA D0681_room[42] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 3, 0, 4, 20, 0 },
    { 0, 2, 8, 14, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 10, 5, 7, 6, 0 },     { 0, 3, 16, 20, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 1, 20, 20, 0 },
    { 0, 4, 10, 26, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },    { 0, 5, 10, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },
    { 0, 6, 16, 16, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 2, 20, 0 },    { 0, 7, 4, 16, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 2, 0 },
    { 0, 8, 4, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 7, 20, 20, 0 },     { 0, 9, 2, 4, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 12, 8, 20, 11, 0 },
    { 0, 10, 10, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 2, 20, 20, 0 },  { 0, 11, 10, 6, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 10, 9, 20, 0 },
    { 0, 12, 4, 0, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 9, 20, 20, 0 },  { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 3, 0, 20, 2, 0 },    { 1, 2, 23, 26, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 1, 3, 17, 20, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },    { 1, 4, 17, 16, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 6, 0 },
    { 1, 5, 23, 22, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 1, 6, 21, 14, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 7, 20, 4, 9, 0 },
    { 1, 7, 23, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },    { 1, 8, 23, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 1, 9, 29, 16, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 10, 20, 6, 20, 0 },   { 1, 10, 29, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 9, 20, 20, 0 },
    { 1, 11, 27, 4, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 12, 10, 20, 20, 0 },  { 1, 12, 29, 0, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 11, 20, 20, 0 },
    { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 23, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 18, 19, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 6, 0 },     { 2, 3, 16, 11, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 2, 4, 18, 7, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },  { 2, 5, 14, 19, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 2, 6, 22, 19, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 3, 0, 18, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 17, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 5, 3, 0 },    { 3, 2, 16, 9, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 5505036 },
    { 3, 3, 24, 17, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 3, 4, 24, 9, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 3, 5, 8, 17, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },     { 3, 6, 8, 9, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 5, 20, 2, 0 },
    { 3, 7, 26, 5, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 3, 8, 10, 5, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
};
GIMMICKDATA D0681_gim[5] = {
    { 3, 7, 21046, 5296, 0, 0, 4718658, 1 }, { 2, 6, 18046, 15703, 0, 0, 0, 3 }, { 2, 5, 11906, 15750, 0, 0, 0, 2 },
    { 1, 5, 18703, 17953, 0, 0, 0, 1 },      { 1, 8, 18703, 6000, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0691;
ROOMDATA D0691_room[36] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 10, 16, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 7, 9, 0 },
    { 0, 2, 10, 0, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 6, 3, 0 },     { 0, 3, 26, 6, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 6, 6, 6, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 2, 0 },      { 0, 7, 6, 22, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 0, 8, 6, 2, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },   { 0, 9, 26, 22, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 17, 28, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 1, 2, 21, 26, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 1, 3, 9, 26, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 1, 4, 23, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 10, 2, 20, 20, 0 },   { 1, 5, 11, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },
    { 1, 6, 9, 14, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 8, 0 },    { 1, 8, 17, 16, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 13, 20, 6, 10, 0 },
    { 1, 10, 21, 14, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 8, 20, 0 },   { 1, 13, 17, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 23, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },
    { 2, 2, 24, 23, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 2, 3, 8, 23, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 4, 12, 7, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 6, 5, 0 },     { 2, 5, 28, 13, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 6, 8, 13, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 3, 0, 4, 11, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 3, 1, 16, 17, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 10, 3, 4, 0 },   { 3, 2, 16, 9, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 5505037 },
    { 3, 3, 8, 17, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },     { 3, 4, 24, 17, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },
    { 3, 5, 8, 9, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 6, 3, 0, 2, 0 },        { 3, 6, 8, 1, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 7, 0 },
    { 3, 7, 16, 1, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 6, 20, 0 },     { 3, 8, 24, 9, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },
    { 3, 9, 24, 1, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 8, 20, 20, 0 },    { 3, 10, 18, 25, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
};
GIMMICKDATA D0691_gim[5] = {
    { 0, 1, 19500, 16921, 3, 0, 0, 0 }, { 3, 10, 15000, 20250, 0, 0, 4259905, 0 }, { 0, 9, 21046, 18000, 0, 0, 0, 3 },
    { 0, 3, 21000, 6046, 0, 0, 0, 3 },  { 2, 6, 7406, 11296, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0701;
ROOMDATA D0701_room[34] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 2, 3, 0 },
    { 0, 2, 6, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },     { 0, 3, 22, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 0, 4, 18, 8, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },     { 0, 5, 2, 8, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 0, 6, 22, 0, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 7, 20, 0 },     { 0, 7, 18, 2, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 0, 8, 6, 0, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 9, 0 },     { 0, 9, 14, 2, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },
    { 1, 0, 21, 28, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 1, 1, 17, 28, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 2, 0, 0 },
    { 1, 2, 13, 28, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 1, 3, 15, 20, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 1, 4, 17, 16, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 8, 5, 0 },    { 1, 5, 21, 16, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 4, 20, 0 },
    { 1, 6, 21, 12, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 7, 0 },   { 1, 7, 25, 10, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 1, 8, 13, 16, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 4, 0 },    { 1, 9, 13, 12, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 8, 10, 20, 0 },
    { 1, 10, 5, 10, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 9, 0 },   { 2, 0, 3, 17, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 1, 11, 13, 0, 2, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 0, 2, 0 },    { 2, 2, 27, 17, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 3, 15, 5, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 4, 0 },     { 2, 4, 23, 5, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 5, 7, 5, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },     { 3, 0, 8, 17, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 16, 17, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 6, 0, 3, 0 },     { 3, 2, 16, 9, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 5505038 },
    { 3, 3, 24, 17, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 5, 1, 20, 0 },     { 3, 4, 26, 13, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 3, 5, 26, 25, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },   { 3, 6, 16, 25, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
};
GIMMICKDATA D0701_gim[3] = { { 0, 9, 11906, 3000, 0, 0, 0, 3 }, { 3, 5, 21000, 20296, 0, 0, 0, 0 }, { 3, 4, 21000, 11343, 0, 0, 4653120, 1 } };
DUNGEON_ATTRB D0711;
ROOMDATA D0711_room[38] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 5, 0 },
    { 0, 2, 14, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 7, 6, 0 },     { 0, 3, 14, 8, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 10, 2, 8, 9, 0 },
    { 0, 4, 10, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 0, 5, 22, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 0, 6, 22, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 0, 7, 10, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 8, 10, 10, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 3, 0 }, { 0, 9, 22, 10, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 0, 10, 16, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 1, 0, 31, 16, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 1, 1, 15, 10, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 5, 6, 2, 0, 0 },     { 1, 2, 7, 14, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 3, 4, 20, 1, 0 },
    { 1, 3, 9, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },  { 1, 4, 9, 22, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 1, 5, 19, 2, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },    { 1, 6, 19, 26, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 18, 27, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },
    { 2, 2, 22, 25, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 2, 3, 10, 25, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 2, 4, 18, 23, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },    { 2, 5, 18, 19, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 8, 4, 7, 6, 0 },
    { 2, 6, 22, 19, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 5, 20, 0 }, { 2, 7, 14, 19, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 2, 8, 18, 15, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 5, 20, 20, 0 },    { 2, 9, 18, 11, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 14, 8, 11, 10, 0 },
    { 2, 10, 22, 11, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 12, 0 }, { 2, 11, 14, 11, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 13, 9, 0 },
    { 2, 12, 26, 9, 0, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 0 },  { 2, 13, 6, 9, 0, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 11, 0 },
    { 2, 14, 18, 7, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 9, 20, 20, 0 },   { 3, 0, 12, 19, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 16, 17, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 4, 0, 3, 0 },     { 3, 2, 16, 9, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 5505039 },
    { 3, 3, 24, 19, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 3, 4, 16, 25, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
};
GIMMICKDATA D0711_gim[6] = {
    { 0, 5, 18000, 21000, 0, 0, 0, 3 },       { 0, 7, 9000, 15046, 0, 0, 0, 2 },  { 0, 9, 18000, 9000, 0, 0, 0, 3 },
    { 3, 3, 19546, 15843, 0, 0, 4325441, 3 }, { 2, 14, 15000, 6796, 0, 0, 0, 1 }, { 2, 7, 11859, 15890, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0721;
ROOMDATA D0721_room[31] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 10, 8, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },     { 0, 3, 14, 0, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 1, 0, 15, 28, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 11, 12, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },
    { 1, 2, 27, 16, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 1, 3, 3, 16, 13, 1, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 4, 15, 4, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },    { 2, 0, 28, 18, 12, 1, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 1, 20, 18, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 2, 4, 20, 0, 0 },    { 2, 2, 20, 10, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 1, 3, 20, 0 },
    { 2, 3, 12, 10, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 7, 9, 2, 0 },    { 2, 4, 20, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 1, 20, 5, 20, 0 },
    { 2, 5, 12, 26, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 8, 4, 0 },    { 2, 6, 14, 22, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 7, 14, 18, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },   { 2, 8, 8, 28, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 12, 20, 20, 5, 0 },
    { 2, 9, 8, 12, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 3, 0 },   { 2, 10, 8, 16, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 9, 20, 20, 20, 0 },
    { 2, 12, 8, 24, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 }, { 3, 0, 24, 27, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 22, 19, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 0, 10, 20, 0 },    { 3, 2, 16, 9, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 5505040 },
    { 3, 3, 24, 11, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },   { 3, 4, 24, 15, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 3, 5, 12, 15, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 6, 20, 20, 0 },    { 3, 6, 10, 19, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 5, 9, 20, 10, 0 },
    { 3, 7, 12, 11, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 2, 0 },   { 3, 9, 12, 27, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 3, 10, 18, 21, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 1, 0 },
};
GIMMICKDATA D0721_gim[3] = { { 2, 10, 7453, 13593, 0, 0, 0, 0 }, { 2, 7, 12000, 14953, 3, 4, 0, 0 }, { 3, 3, 19453, 9890, 0, 0, 3211327, 1 } };
DUNGEON_ATTRB D0731;
ROOMDATA D0731_room[34] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 14, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 7, 6, 0 },
    { 0, 2, 10, 8, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 4, 3, 0 },       { 0, 3, 26, 14, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 4, 6, 14, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },     { 0, 5, 14, 0, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 6, 22, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },    { 0, 7, 10, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 0, 7, 8, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 5, 20, 20, 2, 0 },     { 1, 1, 11, 16, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 2, 6, 20, 20, 0 },
    { 1, 2, 15, 8, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },      { 1, 3, 15, 0, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 5, 4, 0 },
    { 1, 4, 23, 0, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 3, 20, 0 },      { 1, 5, 7, 0, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 0, 20, 3, 0 },
    { 1, 6, 17, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 1, 7, 23, 8, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 2, 20, 0 },
    { 2, 0, 18, 14, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 2, 1, 16, 18, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 0, 2, 6, 5, 0 },
    { 2, 2, 16, 26, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 1, 20, 20, 7, 0 },     { 2, 3, 24, 24, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 10, 0 },
    { 2, 4, 12, 24, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 6, 8, 9, 20, 0 },      { 2, 5, 24, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 2, 6, 12, 20, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 1, 0 },    { 2, 7, 24, 28, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 2, 20, 0 },
    { 2, 8, 12, 28, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 2, 0 },     { 2, 9, 4, 22, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 2, 10, 28, 22, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 3, 0, 8, 17, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 16, 17, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 4, 0 },    { 3, 2, 16, 9, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 5505041 },
    { 3, 3, 20, 27, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },    { 3, 4, 24, 17, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 5, 6, 1, 20, 0 },
    { 3, 5, 24, 9, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 2, 20, 0 },      { 3, 6, 24, 25, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 3, 20, 0 },
};
GIMMICKDATA D0731_gim[5] = {
    { 3, 3, 16546, 21890, 0, 0, 3211332, 2 }, { 2, 5, 19453, 16546, 0, 0, 0, 3 }, { 2, 8, 10500, 22640, 0, 0, 0, 0 },
    { 0, 3, 21046, 12093, 0, 0, 0, 3 },       { 0, 7, 8906, 21046, 3, 4, 0, 2 },
};
DUNGEON_ATTRB D0741;
ROOMDATA D0741_room[38] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },      { 0, 1, 14, 24, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 12, 2, 0 },
    { 0, 2, 22, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 13, 20, 1, 20, 0 },        { 0, 3, 18, 18, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 13, 0 },
    { 0, 4, 22, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 13, 5, 20, 0 },         { 0, 5, 14, 8, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 4, 0 },
    { 0, 6, 6, 8, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 11, 20, 5, 0 },          { 0, 7, 14, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 11, 20, 0 },
    { 0, 11, 6, 16, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 12, 20, 7, 0 },       { 0, 12, 6, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 11, 20, 20, 1, 0 },
    { 0, 13, 22, 16, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 2, 3, 20, 0 },         { 1, 0, 25, 28, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 1, 17, 28, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 2, 0 },        { 1, 2, 21, 28, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 1, 0, 0 },
    { 1, 3, 21, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 2, 20, 20, 0 },         { 1, 4, 17, 24, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 1, 5, 13, 24, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 7, 6, 20, 4, 0 },         { 1, 6, 13, 28, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 1, 7, 13, 20, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 10, 20, 0 },        { 1, 8, 17, 20, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 },
    { 1, 9, 21, 20, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 8, 20, 0 },         { 1, 10, 9, 20, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 2, 0, 25, 18, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },      { 2, 1, 17, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 4, 2, 0, 0 },
    { 2, 2, 13, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },        { 2, 3, 19, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },
    { 2, 4, 19, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1, 6, 20, 20, 0 },         { 2, 5, 17, 4, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 6, 17, 28, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 4, 20, 20, 20, 0 },      { 3, 0, 16, 1, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 1, 16, 9, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 2, 20, 20, 0 },          { 3, 2, 16, 17, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 4, 3, 0 },
    { 3, 3, 24, 17, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 5, 2, 20, 0 },         { 3, 4, 8, 17, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },
    { 3, 5, 24, 25, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 5505042 }, { 3, 6, 16, 27, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },
    { 3, 7, 8, 25, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 8, 6, 0 },          { 3, 8, 4, 27, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
};
GIMMICKDATA D0741_gim[5] = {
    { 3, 8, 4546, 21843, 0, 0, 3211333, 2 }, { 3, 6, 13546, 21843, 0, 0, 0, 3 }, { 0, 7, 11906, 15046, 0, 0, 0, 3 },
    { 1, 10, 8156, 16500, 0, 0, 0, 2 },      { 1, 4, 14156, 19546, 0, 0, 0, 3 },
};
DUNGEON_ATTRB D0751;
ROOMDATA D0751_room[39] = {
    { 0, 0, 20, 24, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 18, 16, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 2, 3, 0 },
    { 0, 2, 10, 16, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 4, 9, 20, 1, 0 },    { 0, 3, 26, 16, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 5, 11, 1, 20, 0 },
    { 0, 4, 12, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },    { 0, 5, 28, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 0, 6, 10, 4, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 8, 0 },    { 0, 7, 26, 4, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 10, 20, 0 },
    { 0, 8, 18, 6, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 6, 20, 0 },  { 0, 9, 12, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 0, 10, 22, 6, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 7, 0 },   { 0, 11, 28, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 1, 0, 11, 18, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 3, 9, 0 },  { 1, 1, 17, 8, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 10, 12, 8, 0 },
    { 1, 2, 23, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 11, 0 },  { 1, 3, 3, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 5, 6, 20, 20, 0 },
    { 1, 4, 29, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 13, 11, 20, 20, 0 },  { 1, 5, 5, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 14, 3, 20, 20, 0 },
    { 1, 6, 5, 24, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 3, 20, 20, 20, 0 },  { 1, 7, 29, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 11, 20, 20, 20, 0 },
    { 1, 8, 21, 6, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 13, 0 },   { 1, 9, 15, 16, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 10, 20, 0, 2, 0 },
    { 1, 10, 17, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1, 9, 20, 20, 0 },   { 1, 11, 27, 16, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 7, 2, 20, 0 },
    { 1, 12, 9, 6, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 14, 1, 0 },   { 1, 13, 29, 8, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 8, 20, 0 },
    { 1, 14, 5, 8, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 12, 0 },   { 2, 0, 18, 13, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 1, 18, 17, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 0, 20, 4, 3, 0 },    { 2, 2, 24, 11, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 3, 22, 15, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 1, 20, 0 },    { 2, 4, 10, 15, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 2, 5, 12, 11, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 3, 0, 18, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 17, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 0, 3, 20, 0 },    { 3, 3, 8, 17, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 1, 0 },
    { 3, 4, 8, 9, 5, 1, 0, 0, 2, 3, 0, 0, 0, 0, 8, 3, 20, 20, 0 },      { 3, 7, 16, 1, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 5505043 },
    { 3, 8, 8, 1, 0, 1, 0, 0, 3, 10, 0, 0, 0, 0, 20, 4, 20, 7, 0 },
};
GIMMICKDATA D0751_gim[7] = {
    { 0, 10, 17953, 6000, 0, 0, 0, 2 }, { 3, 4, 9140, 9656, 2, 1, 0, 0 },   { 0, 0, 16546, 19218, 2, 0, 0, 1 }, { 3, 4, 8484, 10218, 2, 2, 0, 0 },
    { 0, 9, 10406, 19640, 0, 0, 0, 0 }, { 1, 7, 23296, 19640, 0, 0, 0, 0 }, { 2, 2, 19500, 9703, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0761;
ROOMDATA D0761_room[36] = {
    { 0, 0, 16, 28, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 0, 1, 22, 14, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 0, 2, 16, 24, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 7, 0, 4, 3, 0 },     { 0, 3, 20, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 5, 0 },
    { 0, 4, 12, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 2, 0 },   { 0, 5, 24, 22, 3, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 10, 3, 20, 0 },
    { 0, 6, 14, 12, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 7, 9, 1, 0 },    { 0, 7, 16, 20, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 0, 8, 4, 22, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 11, 20, 4, 0 },   { 0, 9, 10, 14, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 6, 0 },
    { 0, 10, 26, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 5, 20, 20, 20, 0 },  { 0, 11, 6, 30, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 1, 0, 5, 20, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 5, 0 },  { 1, 1, 17, 28, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 8, 20, 3, 2, 0 },
    { 1, 2, 21, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 1, 20, 0 },    { 1, 3, 9, 26, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 1, 5, 9, 18, 3, 1, 0, 0, 0, 7, 0, 0, 0, 0, 6, 3, 0, 20, 0 },      { 1, 6, 5, 2, 1, 2, 1, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 9, 0 },
    { 1, 7, 23, 22, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 1, 8, 17, 24, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 9, 21, 8, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 0 },    { 2, 0, 18, 27, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },
    { 2, 1, 8, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },   { 2, 2, 18, 23, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 3, 0 },
    { 2, 3, 22, 23, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 6, 0 },   { 2, 4, 14, 23, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },
    { 2, 5, 22, 5, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 10, 6, 20, 20, 0 },    { 2, 6, 26, 21, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 3, 20, 0 },
    { 2, 7, 6, 21, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 4, 0 },     { 2, 8, 2, 5, 2, 2, 2, 0, 0, 3, 0, 0, 0, 0, 1, 7, 20, 20, 0 },
    { 2, 10, 28, 1, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 3, 0, 18, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 17, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 3, 2, 16, 9, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 4, 3, 19 },
    { 3, 3, 24, 9, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },    { 3, 4, 8, 9, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
};
GIMMICKDATA D0761_gim[7] = {
    { 0, 11, 5953, 24046, 3, 33, 0, 0 }, { 3, 2, 15093, 9468, 2, 0, 0, 1 }, { 3, 1, 15140, 13125, 3, 6, 0, 0 }, { 1, 9, 17250, 7546, 3, 34, 0, 0 },
    { 2, 10, 22453, 2203, 3, 35, 0, 0 }, { 0, 9, 8953, 12000, 0, 0, 0, 2 }, { 1, 7, 18750, 17953, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0771;
ROOMDATA D0771_room[42] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 7, 0 },
    { 0, 2, 28, 16, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 9, 20, 20, 0 }, { 0, 3, 4, 16, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 0, 4, 10, 26, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },    { 0, 5, 10, 22, 2, 0, 2, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },
    { 0, 6, 2, 20, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 5, 0 },     { 0, 7, 22, 26, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },
    { 0, 8, 22, 22, 2, 0, 2, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 9, 0 },   { 0, 9, 26, 20, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 8, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 16, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 3, 0 },    { 1, 3, 23, 16, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 7, 20, 2, 6, 0 },
    { 1, 4, 7, 16, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 8, 5, 2, 0 },     { 1, 5, 3, 18, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
    { 1, 6, 31, 18, 2, 0, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },   { 1, 7, 25, 12, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 1, 8, 9, 24, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },    { 2, 0, 32, 25, 12, 0, 0, 0, 3, 20, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 2, 1, 16, 23, 2, 1, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 2, 0 },   { 2, 2, 24, 23, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 4, 20, 1, 0, 0 },
    { 2, 3, 8, 23, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 5, 20, 8, 1, 0 },     { 2, 4, 24, 15, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },
    { 2, 5, 8, 15, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },     { 2, 6, 10, 11, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 7, 26, 11, 2, 0, 2, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },   { 2, 8, 4, 25, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 3, 0, 18, 30, 12, 0, 0, 0, 4, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 3, 1, 16, 22, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 3, 4, 0 },
    { 3, 2, 18, 18, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },    { 3, 3, 8, 22, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 1, 0 },
    { 3, 4, 24, 22, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 9, 20, 1, 20, 0 },    { 3, 5, 16, 10, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 2, 7, 6, 0 },
    { 3, 6, 24, 10, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },   { 3, 7, 8, 10, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 3, 8, 10, 18, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 }, { 3, 9, 26, 18, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 4, 0, 24, 30, 12, 0, 0, 0, 5, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 }, { 4, 1, 18, 24, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 3, 0 },
    { 4, 2, 2, 18, 32, 2, 0, 0, 6, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 4, 3, 22, 22, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 0, 1, 20, 0 },
};
GIMMICKDATA D0771_gim[7] = {
    { 0, 3, 4453, 13453, 3, 27, 0, 0 }, { 1, 7, 20296, 10500, 3, 28, 0, 0 }, { 2, 7, 20953, 9750, 3, 29, 0, 0 }, { 1, 8, 8296, 19546, 0, 0, 0, 0 },
    { 2, 8, 4546, 20296, 0, 0, 0, 2 },  { 3, 9, 21093, 14906, 3, 4, 0, 1 },  { 4, 1, 13968, 19500, 3, 6, 0, 0 },
};
DUNGEON_ATTRB D0781;
ROOMDATA D0781_room[37] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 14, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 7, 3, 0 },
    { 0, 2, 16, 20, 1, 0, 1, 0, 0, 15, 0, 0, 0, 0, 8, 1, 12, 6, 0 },     { 0, 3, 22, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 5, 0 },
    { 0, 4, 24, 18, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 5, 20, 20, 0 },    { 0, 5, 26, 26, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 4, 20, 3, 20, 0 },
    { 0, 6, 20, 20, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },    { 0, 7, 10, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 1, 0 },
    { 0, 8, 14, 12, 2, 1, 2, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 0, 9, 6, 26, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 11, 20, 20, 7, 0 },
    { 0, 10, 26, 14, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 0, 11, 4, 18, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 13, 9, 20, 12, 0 },
    { 0, 12, 12, 20, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 2, 0 },  { 0, 13, 6, 14, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 11, 20, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 1, 1, 15, 24, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 1, 2, 23, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },     { 1, 3, 7, 24, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 1, 4, 19, 8, 13, 2, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },   { 1, 5, 9, 20, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 0, 10, 20, 12, 2, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 2, 1, 16, 16, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 16, 12, 1, 0, 1, 0, 0, 15, 0, 0, 0, 0, 5, 1, 4, 3, 0 },      { 2, 3, 20, 10, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 2, 20, 0 },
    { 2, 4, 8, 10, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 2, 0 },      { 2, 5, 16, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 2, 6, 22, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 2, 7, 10, 6, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 3, 0, 18, 25, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 3, 1, 16, 17, 2, 1, 2, 0, 4, 15, 0, 0, 0, 0, 2, 0, 3, 5, 0 },
    { 3, 2, 16, 9, 5, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 1, 20, 20, 19 },    { 3, 3, 12, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },
    { 3, 4, 4, 17, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 3, 0 },     { 3, 5, 24, 19, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 6, 0 },
    { 3, 6, 28, 17, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 5, 20, 0 },     { 3, 7, 28, 25, 2, 1, 2, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 3, 8, 4, 25, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
};
GIMMICKDATA D0781_gim[5] = {
    { 0, 13, 6000, 12046, 3, 34, 0, 0 }, { 0, 6, 16500, 16546, 3, 4, 0, 3 }, { 1, 5, 8250, 16546, 3, 33, 0, 0 },
    { 2, 7, 9000, 6000, 3, 35, 0, 0 },   { 2, 5, 13546, 7500, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0791;
ROOMDATA D0791_room[54] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 10, 8, 0, 2, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },      { 0, 3, 16, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 26, 14, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },   { 0, 5, 6, 14, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 24, 4, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 0, 3, 20, 0 },
    { 1, 2, 23, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 13, 6, 20, 20, 0 },   { 1, 3, 11, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 1, 0 },
    { 1, 4, 7, 26, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 3, 0 },     { 1, 5, 5, 18, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 7, 0 },
    { 1, 6, 21, 14, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 1, 7, 13, 20, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 5, 20, 0 },
    { 1, 8, 13, 16, 1, 0, 1, 0, 0, 11, 0, 0, 0, 0, 9, 7, 20, 10, 0 },   { 1, 9, 11, 8, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 11, 8, 20, 20, 0 },
    { 1, 10, 17, 16, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },  { 1, 11, 13, 4, 1, 0, 1, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 12, 0 },
    { 1, 12, 17, 4, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 13, 0 }, { 1, 13, 21, 2, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 12, 20, 0 },
    { 2, 0, 10, 4, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 6, 20, 20, 0 },  { 2, 1, 18, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 7, 20, 20, 0 },
    { 2, 2, 16, 14, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 3, 0 },    { 2, 3, 24, 16, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 2, 9, 0 },
    { 2, 4, 24, 12, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 8, 3, 20, 20, 0 },    { 2, 5, 12, 16, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 10, 2, 0 },
    { 2, 6, 12, 12, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 0, 5, 20, 20, 0 },    { 2, 7, 16, 26, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 8, 22, 4, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 2, 9, 28, 14, 4, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 10, 4, 14, 4, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },   { 3, 0, 24, 0, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 3, 1, 10, 20, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 }, { 3, 2, 22, 24, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 6, 0 },
    { 3, 3, 18, 24, 1, 0, 1, 0, 0, 15, 0, 0, 0, 0, 11, 8, 4, 2, 0 },    { 3, 4, 14, 24, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 3, 0 },
    { 3, 5, 10, 24, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 1, 20, 20, 4, 0 },    { 3, 6, 26, 24, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 7, 20, 2, 20, 0 },
    { 3, 7, 26, 20, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },   { 3, 8, 18, 28, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 3, 9, 16, 8, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 11, 14, 10, 0 },  { 3, 10, 24, 8, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 20, 9, 20, 0 },
    { 3, 11, 16, 16, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 3, 20, 20, 0 },   { 3, 12, 8, 0, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 14, 20, 20, 0 },
    { 3, 14, 8, 8, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 12, 20, 20, 9, 0 },    { 4, 0, 18, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 4, 1, 16, 16, 0, 1, 0, 0, 3, 15, 0, 0, 0, 0, 2, 0, 6, 3, 0 },     { 4, 2, 16, 8, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 9, 10, 0 },
    { 4, 3, 24, 16, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 4, 4, 28, 8, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 3276872 },
    { 4, 5, 4, 8, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 9, 0 },     { 4, 6, 8, 16, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 4, 9, 12, 10, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 2, 0 },   { 4, 10, 24, 10, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 4, 0 },
};
GIMMICKDATA D0791_gim[5] = {
    { 1, 10, 14296, 13500, 3, 33, 0, 0 }, { 4, 2, 15000, 8203, 2, 0, 0, 0 },  { 3, 7, 21000, 16453, 3, 34, 0, 0 },
    { 0, 4, 20953, 12046, 3, 35, 0, 0 },  { 3, 8, 15046, 22640, 3, 4, 0, 0 },
};
DUNGEON_ATTRB D0801;
ROOMDATA D0801_room[43] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 16, 28, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 20, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 4, 1, 5, 3, 0 },     { 0, 3, 22, 20, 2, 1, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 4, 14, 12, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 6, 2, 8, 7, 0 },     { 0, 5, 6, 20, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 6, 16, 8, 3, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 0, 7, 22, 14, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 0, 8, 10, 14, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },   { 1, 0, 7, 22, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 1, 1, 11, 16, 3, 2, 0, 0, 0, 15, 0, 0, 0, 0, 4, 2, 0, 3, 0 },     { 1, 2, 17, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 3, 27, 22, 1, 0, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 1, 4, 15, 8, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 0, 18, 26, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 2, 1, 18, 30, 1, 0, 1, 0, 0, 13, 0, 0, 0, 0, 0, 20, 3, 2, 0 },
    { 2, 2, 22, 28, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 2, 3, 10, 28, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 2, 4, 22, 20, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },    { 2, 5, 10, 20, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 2, 6, 22, 12, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },    { 2, 7, 10, 12, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 8, 5, 20, 20, 0 },
    { 2, 8, 10, 4, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 11, 7, 20, 20, 0 },    { 2, 9, 22, 4, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 6, 20, 20, 0 },
    { 2, 10, 24, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 9, 20, 20, 0 },   { 2, 11, 12, 0, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 3, 0, 17, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 3, 1, 23, 16, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 2, 20, 0 },
    { 3, 2, 15, 16, 7, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 6, 1, 0 },    { 3, 3, 23, 8, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 1, 4, 7, 0 },
    { 3, 4, 15, 8, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 9, 20, 5, 3, 0 },     { 3, 5, 7, 8, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 6, 8, 4, 0 },
    { 3, 6, 7, 16, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 2, 0 },     { 3, 7, 31, 10, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 3, 8, 3, 10, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },    { 3, 9, 17, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 4, 0, 18, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 4, 1, 16, 16, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 4, 2, 16, 8, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 5, 3, 0 },     { 4, 3, 24, 8, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 9, 20, 2, 20, 0 },
    { 4, 5, 8, 8, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 2, 0 },      { 4, 8, 8, 0, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 3342429 },
    { 4, 9, 24, 0, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
};
GIMMICKDATA D0801_gim[4] = {
    { 4, 2, 15000, 8203, 2, 0, 0, 0 },
    { 3, 7, 24796, 9046, 3, 33, 0, 0 },
    { 1, 3, 21750, 18046, 3, 35, 0, 0 },
    { 2, 10, 19453, 1546, 3, 34, 0, 0 },
};
DUNGEON_ATTRB D0811;
ROOMDATA D0811_room[41] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 0, 1, 14, 24, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 8, 2, 0 },
    { 0, 2, 22, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },        { 0, 4, 18, 8, 1, 2, 1, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 5, 2, 18, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 },      { 0, 8, 6, 24, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 1, 0 },
    { 0, 9, 6, 16, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 8, 5, 20, 0 },         { 1, 0, 19, 26, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 1, 1, 11, 16, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 4, 20, 0 },      { 1, 2, 11, 24, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 0, 0 },
    { 1, 3, 3, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 2, 0 },         { 1, 4, 3, 16, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 5, 3, 20, 20, 0 },
    { 1, 5, 3, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 6, 0 },         { 1, 6, 11, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 5, 8, 0 },
    { 1, 7, 35, 10, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },       { 1, 8, 19, 4, 2, 2, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 7, 0 },
    { 2, 0, 15, 3, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },      { 2, 1, 15, 11, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 0, 20, 4, 3, 0 },
    { 2, 2, 23, 19, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 3, 8, 20, 20, 0 },        { 2, 3, 23, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 1, 20, 0 },
    { 2, 4, 11, 13, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 1, 0 },       { 2, 5, 3, 11, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 4, 0 },
    { 2, 6, 3, 19, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 7, 0 },         { 2, 7, 11, 19, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 6, 20, 0 },
    { 2, 8, 25, 27, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },       { 3, 0, 4, 26, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 12, 26, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 4, 20, 0, 2, 0 },        { 3, 2, 20, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 8, 20, 1, 20, 0 },
    { 3, 3, 14, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },       { 3, 4, 14, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },
    { 3, 5, 12, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 4, 20, 20, 0 },        { 3, 8, 22, 22, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 2, 20, 20, 0 },
    { 3, 9, 20, 14, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 10, 8, 20, 20, 0 },       { 3, 10, 22, 10, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 9, 20, 20, 0 },
    { 3, 11, 20, 2, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 10, 20, 20, 0 },    { 4, 0, 16, 24, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 4, 1, 16, 16, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },        { 4, 2, 16, 8, 5, 1, 0, 0, 1, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 4, 3, 8, 0, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },         { 4, 4, 16, 0, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 3, 5, 0 },
    { 4, 5, 24, 0, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 3407943 },
};
GIMMICKDATA D0811_gim[4] = {
    { 3, 3, 12000, 9093, 3, 35, 0, 0 },
    { 4, 2, 15000, 8203, 2, 0, 0, 0 },
    { 2, 8, 20250, 21796, 3, 34, 0, 0 },
    { 1, 7, 27656, 9000, 3, 33, 0, 0 },
};
DUNGEON_ATTRB D0821;
ROOMDATA D0821_room[50] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 3, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 0, 1, 10, 16, 2, 2, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 6, 3, 0 },
    { 0, 2, 10, 0, 1, 2, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 8, 5, 0 },       { 0, 3, 26, 20, 2, 1, 2, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 0, 5, 26, 4, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 2, 20, 0 },    { 0, 6, 2, 20, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },
    { 0, 7, 2, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 6, 20, 20, 0 },       { 0, 8, 2, 4, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 2, 0 },
    { 1, 0, 3, 15, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 1, 1, 11, 11, 2, 2, 2, 0, 0, 5, 0, 0, 0, 0, 3, 20, 0, 20, 0 },
    { 1, 2, 23, 3, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 3, 20, 0 },    { 1, 3, 15, 3, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 2, 0 },
    { 2, 0, 3, 15, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 2, 1, 11, 17, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 2, 0 },
    { 2, 2, 15, 17, 2, 0, 2, 0, 0, 7, 0, 0, 0, 0, 5, 7, 1, 20, 0 },       { 2, 3, 21, 25, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 4, 20, 11, 20, 0 },
    { 2, 4, 23, 21, 1, 0, 1, 0, 0, 7, 0, 0, 0, 0, 9, 3, 6, 20, 0 },       { 2, 5, 13, 9, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 2, 20, 8, 0 },
    { 2, 6, 19, 21, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 4, 0 },     { 2, 7, 15, 21, 1, 0, 1, 0, 0, 11, 0, 0, 0, 0, 2, 11, 20, 6, 0 },
    { 2, 8, 21, 9, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 9, 5, 20, 0 },       { 2, 9, 23, 17, 2, 0, 2, 0, 0, 11, 0, 0, 0, 0, 8, 4, 20, 10, 0 },
    { 2, 10, 27, 17, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 12, 0 },   { 2, 11, 13, 25, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 3, 0 },
    { 2, 12, 31, 15, 13, 1, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 10, 20, 0 }, { 3, 0, 3, 15, 12, 1, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 3, 1, 11, 17, 2, 0, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 0, 2, 0 },     { 3, 2, 15, 17, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 9, 1, 5, 0 },
    { 3, 3, 15, 13, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 8, 7, 0 },      { 3, 4, 23, 15, 1, 1, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 3, 5, 19, 17, 2, 0, 2, 0, 0, 13, 0, 0, 0, 0, 7, 20, 2, 4, 0 },      { 3, 6, 13, 5, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 3, 20, 20, 0 },
    { 3, 7, 19, 13, 1, 0, 1, 0, 0, 6, 0, 0, 0, 0, 20, 5, 3, 20, 0 },      { 3, 8, 11, 13, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 3, 9, 13, 21, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 11, 20, 20, 0 },     { 3, 10, 15, 1, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 3, 11, 15, 29, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 9, 20, 20, 20, 0 },    { 4, 0, 18, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 4, 1, 16, 16, 2, 1, 2, 0, 2, 3, 0, 0, 0, 0, 2, 4, 20, 20, 0 },      { 4, 2, 16, 8, 5, 1, 0, 0, 1, 14, 0, 0, 0, 0, 20, 1, 11, 12, 0 },
    { 4, 3, 18, 28, 0, 0, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 7, 5, 0 },       { 4, 4, 18, 24, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 1, 3, 8, 6, 0 },
    { 4, 5, 22, 28, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },     { 4, 6, 22, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 9, 0 },
    { 4, 7, 14, 28, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },     { 4, 8, 14, 24, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 10, 4, 0 },
    { 4, 9, 26, 22, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 20, 0 },     { 4, 10, 6, 22, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 8, 0 },
    { 4, 11, 8, 8, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },      { 4, 12, 24, 8, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 3473478 },
};
GIMMICKDATA D0821_gim[4] = {
    { 3, 8, 9750, 11250, 0, 0, 0, 2 },
    { 4, 2, 15000, 8203, 2, 0, 0, 0 },
    { 4, 5, 18046, 22546, 3, 34, 0, 0 },
    { 3, 11, 12750, 23296, 3, 35, 0, 0 },
};
DUNGEON_ATTRB D0831;
ROOMDATA D0831_room[52] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 1, 6, 3, 0 },     { 0, 3, 22, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 4, 0 },
    { 0, 4, 26, 18, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 13, 20, 3, 20, 0 },   { 0, 5, 16, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 6, 10, 18, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 2, 0 },   { 0, 7, 6, 18, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 14, 20, 20, 6, 0 },
    { 0, 9, 20, 8, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 12, 0 },   { 0, 10, 12, 8, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 11, 20, 0 },
    { 0, 11, 4, 6, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 14, 20, 10, 0 },  { 0, 12, 24, 6, 3, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 13, 9, 20, 0 },
    { 0, 13, 26, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 12, 4, 20, 20, 0 },  { 0, 14, 6, 14, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 7, 20, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 0, 7, 2, 0 },
    { 1, 2, 23, 26, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 8, 0 },   { 1, 3, 27, 22, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 9, 8, 20, 20, 0 },
    { 1, 4, 21, 16, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 }, { 1, 5, 17, 20, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 6, 13, 16, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 12, 20, 0 },  { 1, 7, 11, 26, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 14, 1, 0 },
    { 1, 8, 27, 26, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 2, 20, 0 },    { 1, 9, 25, 14, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 4, 20, 0 },
    { 1, 12, 5, 14, 11, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 13, 20, 6, 0 }, { 1, 13, 7, 22, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 12, 14, 20, 20, 0 },
    { 1, 14, 7, 26, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 13, 20, 20, 7, 0 },   { 2, 0, 18, 15, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 7, 6, 0 },
    { 2, 1, 16, 23, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 8, 20, 3, 2, 0 },    { 2, 2, 24, 25, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 2, 3, 12, 25, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 1, 0 },    { 2, 4, 12, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 2, 5, 24, 21, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },    { 2, 6, 22, 13, 3, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 7, 10, 13, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 0, 0 },   { 2, 8, 18, 19, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 3, 1, 15, 24, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },
    { 3, 2, 23, 24, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 3, 3, 23, 16, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },
    { 3, 4, 7, 24, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },     { 3, 5, 7, 16, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 4, 20, 20, 0 },
    { 3, 6, 7, 8, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 5, 10, 9, 0 },     { 3, 7, 23, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 8, 0 },
    { 3, 8, 31, 10, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 7, 20, 0 },   { 3, 9, 15, 8, 1, 1, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 6, 7, 0 },
    { 3, 10, 3, 10, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 6, 0 }, { 4, 0, 24, 29, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 4, 1, 16, 27, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 0, 0 },    { 4, 2, 16, 15, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 4, 20, 20, 0 },
    { 4, 3, 16, 7, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },    { 4, 4, 18, 23, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 1, 20, 20, 0 },
};
GIMMICKDATA D0831_gim[6] = {
    { 1, 6, 11250, 13453, 3, 28, 0, 0 }, { 0, 9, 16406, 7500, 3, 29, 0, 0 }, { 4, 2, 15140, 11812, 3, 6, 0, 0 },
    { 3, 8, 24703, 9000, 3, 27, 0, 0 },  { 0, 10, 10593, 7453, 0, 0, 0, 3 }, { 1, 5, 14250, 16500, 3, 4, 0, 1 },
};
DUNGEON_ATTRB D0841;
ROOMDATA D0841_room[89] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 14, 24, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 5, 0 },
    { 0, 2, 14, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 7, 1, 6, 3, 0 },      { 0, 3, 22, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 4, 10, 26, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 0, 5, 22, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 0, 6, 10, 18, 2, 0, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },    { 0, 7, 14, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 0, 8, 16, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },   { 1, 0, 17, 28, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 1, 15, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 2, 0 },     { 1, 2, 23, 8, 0, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 3, 0 },
    { 1, 3, 31, 10, 13, 0, 0, 0, 0, 36, 0, 0, 0, 0, 20, 20, 2, 20, 0 },  { 1, 4, 17, 24, 2, 0, 2, 0, 0, 15, 0, 0, 0, 0, 5, 0, 8, 9, 0 },
    { 1, 5, 15, 16, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 1, 4, 6, 20, 0 },      { 1, 6, 7, 16, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 8, 13, 24, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },    { 1, 9, 21, 24, 1, 0, 1, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 0 },
    { 2, 0, 4, 17, 12, 0, 0, 0, 0, 24, 0, 0, 0, 0, 20, 20, 20, 5, 0 },   { 2, 1, 16, 23, 3, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 2, 0 },
    { 2, 2, 24, 23, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },     { 2, 3, 24, 15, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 11, 2, 7, 6, 0 },
    { 2, 4, 8, 23, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },      { 2, 5, 8, 15, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 10, 4, 0, 8, 0 },
    { 2, 6, 32, 17, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },    { 2, 7, 20, 17, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 2, 8, 16, 17, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },    { 2, 10, 10, 11, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 2, 11, 26, 11, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 }, { 3, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 15, 24, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },     { 3, 2, 15, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 3, 3, 15, 8, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 2, 5, 4, 0 },      { 3, 4, 23, 8, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 3, 20, 0 },
    { 3, 5, 7, 8, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 3, 0 },       { 3, 6, 9, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 3, 7, 25, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },     { 4, 0, 17, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 4, 1, 15, 23, 7, 1, 0, 0, 0, 15, 0, 0, 0, 0, 7, 0, 4, 2, 0 },      { 4, 2, 23, 23, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },
    { 4, 3, 25, 19, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },     { 4, 4, 7, 23, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 4, 5, 9, 19, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 8, 4, 20, 20, 0 },      { 4, 6, 23, 11, 1, 1, 1, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 4, 7, 17, 19, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 9, 1, 20, 20, 0 },     { 4, 8, 7, 11, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 5, 20, 20, 0 },
    { 4, 9, 15, 11, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },    { 4, 10, 9, 7, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 5, 0, 16, 30, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 5, 1, 16, 26, 2, 0, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 3, 0 },
    { 5, 3, 20, 24, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },     { 5, 4, 8, 24, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 5, 5, 20, 16, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },     { 5, 6, 8, 16, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 8, 4, 20, 20, 0 },
    { 5, 7, 20, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 9, 20, 0 },      { 5, 8, 8, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 9, 0 },
    { 5, 9, 16, 10, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 10, 20, 8, 7, 0 },    { 5, 10, 16, 6, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 9, 20, 20, 0 },
    { 6, 0, 17, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 6, 1, 15, 23, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 2, 0, 5, 20, 0 },
    { 6, 2, 17, 19, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },     { 6, 3, 15, 11, 3, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 2, 20, 4, 0 },
    { 6, 4, 23, 13, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 6, 0 },    { 6, 5, 11, 25, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 1, 0 },
    { 6, 6, 27, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 8, 4, 20, 0 },     { 6, 7, 3, 23, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 5, 0 },
    { 6, 8, 29, 19, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 },  { 6, 9, 5, 19, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 0 },
    { 7, 0, 29, 18, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 7, 1, 29, 22, 2, 0, 2, 0, 0, 5, 0, 0, 0, 0, 0, 20, 2, 20, 0 },
    { 7, 2, 21, 20, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 1, 0 },    { 7, 3, 5, 16, 2, 2, 2, 0, 0, 11, 0, 0, 0, 0, 4, 5, 20, 2, 0 },
    { 7, 4, 9, 8, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },       { 7, 5, 11, 32, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 7, 6, 11, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },   { 8, 0, 16, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 8, 1, 14, 23, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },     { 8, 2, 22, 23, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 8, 3, 6, 23, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },      { 8, 4, 22, 15, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 8, 5, 6, 15, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 8, 3, 20, 7, 0 },      { 8, 6, 22, 7, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 8, 7, 14, 15, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 9, 20, 5, 20, 0 },     { 8, 8, 6, 7, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 8, 9, 16, 11, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 9, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 9, 1, 16, 23, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },     { 9, 2, 12, 3, 24, 2, 0, 0, 1, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 9, 3, 18, 19, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 1, 20, 20, 0 },
};
GIMMICKDATA D0841_gim[10] = {
    { 9, 3, 15000, 14671, 3, 6, 0, 0 }, { 0, 3, 17953, 15000, 3, 4, 0, 3 }, { 0, 5, 18140, 21046, 0, 0, 0, 3 }, { 1, 8, 11156, 19500, 0, 0, 0, 2 },
    { 2, 8, 13500, 14250, 3, 4, 0, 3 }, { 2, 10, 9046, 9703, 0, 0, 0, 1 },  { 2, 7, 16453, 14296, 0, 0, 0, 2 }, { 2, 6, 25546, 14343, 0, 0, 0, 3 },
    { 6, 9, 5156, 15656, 0, 0, 0, 1 },  { 7, 5, 9750, 25500, 3, 4, 0, 0 },
};
DUNGEON_ATTRB D0861;
ROOMDATA D0861_room[30] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 1, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 5, 4, 0 },     { 0, 3, 14, 8, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 22, 16, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 2, 20, 0 },    { 0, 5, 6, 16, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 0, 6, 24, 12, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 }, { 1, 0, 17, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 11, 16, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 1, 2, 17, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 15, 4, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 6, 4, 0 },     { 1, 4, 23, 4, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 3, 20, 0 },
    { 1, 5, 25, 12, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },   { 1, 6, 7, 4, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 3, 0 },
    { 1, 7, 9, 12, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 },  { 2, 0, 18, 18, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 1, 16, 22, 0, 1, 0, 0, 0, 13, 0, 0, 0, 0, 0, 20, 2, 3, 0 },    { 2, 2, 8, 22, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
    { 2, 3, 24, 22, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 2, 4, 24, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 3, 20, 20, 0 },
    { 2, 5, 8, 14, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },     { 2, 6, 26, 10, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 7, 10, 10, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 3, 0, 18, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 17, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 3, 0 },     { 3, 2, 16, 9, 14, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 1, 20, 20, 4522265 },
    { 3, 3, 24, 17, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 3, 4, 24, 9, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 3, 5, 8, 17, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },     { 3, 6, 8, 9, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
};
GIMMICKDATA D0861_gim[7] = {
    { 0, 0, 13500, 25171, 2, 0, 0, 1 }, { 0, 1, 11484, 20953, 2, 0, 0, 2 }, { 0, 1, 11953, 20953, 2, 4, 0, 3 }, { 0, 1, 12000, 20437, 2, 6, 0, 3 },
    { 0, 1, 12328, 20250, 2, 6, 0, 3 }, { 1, 5, 20203, 10500, 0, 0, 0, 0 }, { 2, 7, 9000, 9000, 0, 0, 0, 1 },
};
DUNGEON_ATTRB D0871;
ROOMDATA D0871_room[31] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 10, 16, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 2, 4, 0 },
    { 0, 2, 2, 20, 11, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 1, 0 },    { 0, 3, 2, 12, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
    { 0, 4, 26, 20, 11, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },   { 0, 5, 26, 12, 13, 1, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 1, 0, 15, 28, 12, 1, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 17, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 1, 2, 15, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 1, 3, 15, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 5, 4, 0 },
    { 1, 4, 23, 8, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 3, 20, 0 },     { 1, 5, 7, 8, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 3, 0 },
    { 1, 6, 9, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 1, 7, 25, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 0, 17, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 15, 23, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 15, 15, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 1, 4, 5, 0 },     { 2, 3, 15, 7, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },
    { 2, 4, 7, 15, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 2, 0 },     { 2, 5, 23, 15, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 6, 0 },
    { 2, 6, 31, 17, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },   { 2, 7, 17, 3, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 2, 9, 7, 7, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 10, 3, 0 },      { 2, 10, 3, 9, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 },
    { 3, 0, 22, 25, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 3, 20, 0 }, { 3, 1, 16, 17, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 3, 6, 5, 0 },
    { 3, 2, 16, 9, 5, 1, 0, 0, 2, 2, 0, 0, 0, 0, 20, 1, 20, 20, 19 },   { 3, 3, 18, 25, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 4, 0, 0 },
    { 3, 4, 14, 25, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },   { 3, 5, 24, 17, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 3, 6, 8, 17, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
};
GIMMICKDATA D0871_gim[18] = {
    { 1, 7, 20250, 4546, 0, 0, 0, 1 },        { 3, 2, 15140, 10218, 2, 0, 0, 3 },       { 3, 2, 14859, 10218, 2, 1, 0, 2 },       { 3, 2, 15046, 10593, 2, 2, 0, 0 },
    { 3, 2, 16593, 8718, 0, 0, 5570578, 3 },  { 3, 2, 16640, 9375, 0, 0, 5570579, 3 },  { 3, 2, 16687, 10078, 0, 0, 5570580, 3 }, { 3, 2, 15609, 7921, 0, 0, 5373957, 1 },
    { 3, 2, 14953, 7921, 0, 0, 5373973, 1 },  { 3, 2, 14296, 7921, 0, 0, 5373957, 1 },  { 3, 2, 13359, 8718, 0, 0, 5570582, 2 },  { 3, 2, 13312, 9375, 0, 0, 5570583, 2 },
    { 3, 2, 13312, 10125, 0, 0, 5373972, 2 }, { 3, 2, 16687, 10734, 0, 0, 5570581, 3 }, { 3, 2, 13312, 10781, 0, 0, 5373954, 2 }, { 2, 6, 24750, 14296, 0, 0, 0, 3 },
    { 2, 7, 14203, 3890, 0, 0, 0, 1 },        { 3, 4, 11906, 20296, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0881;
ROOMDATA D0881_room[41] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 1, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 5, 1, 0, 0, 2, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 0, 2, 14, 16, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 5, 1, 20, 4, 0 },    { 0, 4, 22, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 2, 20, 0 },
    { 0, 5, 14, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 6, 20, 0 },     { 0, 6, 10, 10, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 5, 0 },
    { 1, 0, 20, 31, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 }, { 1, 1, 16, 31, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 3, 20, 2, 0, 0 },
    { 1, 2, 12, 31, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },   { 1, 3, 14, 23, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },
    { 1, 4, 10, 7, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 3, 6, 5, 0 },     { 1, 5, 26, 11, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 7, 20, 4, 20, 0 },
    { 1, 6, 2, 11, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 4, 0 },     { 1, 7, 28, 7, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 1, 8, 4, 7, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },     { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 16, 23, 5, 1, 0, 0, 3, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },    { 2, 2, 16, 15, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 1, 20, 20, 0 },
    { 2, 3, 28, 13, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 13, 20, 0 },   { 2, 4, 26, 17, 5, 1, 0, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 2, 5, 6, 17, 13, 1, 0, 0, 0, 33, 0, 0, 0, 0, 7, 20, 20, 20, 0 },  { 2, 6, 16, 7, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 9, 12, 0 },
    { 2, 7, 8, 13, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 11, 0 },   { 2, 9, 12, 9, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 11, 20, 6, 0 },
    { 2, 11, 12, 13, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 7, 20, 0 },   { 2, 12, 24, 9, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 13, 6, 20, 0 },
    { 2, 13, 24, 13, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 12, 20, 20, 3, 0 },  { 3, 0, 16, 4, 12, 1, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 1, 16, 12, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 3, 20, 20, 0 },    { 3, 2, 24, 20, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 3, 20, 0 },
    { 3, 3, 16, 20, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 1, 20, 5, 2, 0 },    { 3, 4, 8, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 5, 20, 20, 0 },
    { 3, 5, 8, 20, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 3, 0 },     { 3, 6, 24, 12, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 3, 7, 10, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },  { 3, 8, 26, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 4, 0, 18, 24, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 4, 1, 16, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 0, 4, 3, 0 },
    { 4, 2, 16, 8, 5, 1, 0, 0, 4, 2, 0, 0, 0, 0, 20, 1, 20, 20, 0 },    { 4, 3, 24, 16, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 4, 4, 12, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
};
GIMMICKDATA D0881_gim[7] = {
    { 0, 1, 13546, 18984, 2, 0, 0, 1 }, { 2, 1, 14953, 20296, 2, 1, 0, 1 }, { 4, 2, 14953, 8953, 2, 2, 0, 1 },  { 1, 2, 10546, 24890, 0, 0, 0, 2 },
    { 1, 8, 4500, 6796, 0, 0, 0, 1 },   { 3, 8, 21000, 7453, 0, 0, 0, 1 },  { 4, 4, 10359, 15000, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0891;
ROOMDATA D0891_room[34] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 14, 24, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 4, 0, 20, 5, 0 },
    { 0, 2, 6, 6, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 3, 0 },    { 0, 3, 10, 0, 0, 2, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 12, 0 },
    { 0, 4, 14, 16, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 1, 20, 6, 0 },    { 0, 5, 22, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 1, 20, 0 },
    { 0, 6, 22, 16, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 5, 4, 9, 0 },     { 0, 9, 30, 16, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 10, 20, 6, 20, 0 },
    { 0, 10, 32, 12, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 11, 9, 20, 20, 0 },   { 0, 11, 30, 4, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 10, 12, 20, 0 },
    { 0, 12, 26, 6, 0, 0, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 3, 11, 0 },   { 1, 0, 27, 6, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 1, 1, 15, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 5, 20, 20, 0 },     { 1, 2, 15, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },
    { 1, 3, 11, 0, 0, 2, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 4, 0, 0 },      { 1, 4, 7, 6, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 1, 5, 17, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 2, 0, 18, 4, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 2, 1, 16, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 2, 20, 20, 0 },      { 2, 2, 16, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 1, 5, 4, 3, 0 },
    { 2, 3, 24, 16, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 8, 0 },    { 2, 4, 8, 16, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 14, 2, 0 },
    { 2, 5, 16, 24, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 7, 6, 0 },     { 2, 6, 24, 26, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 2, 7, 12, 26, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 5, 0 },    { 2, 8, 32, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 3, 20, 0 },
    { 2, 10, 4, 14, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 14, 20, 20, 0 }, { 2, 14, 4, 18, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 4, 0 },
    { 3, 0, 18, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },  { 3, 1, 16, 17, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 2, 3, 5, 6, 0 },
    { 3, 2, 16, 9, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 1, 20, 20, 19 },    { 3, 3, 16, 25, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 1, 0, 20, 20, 0 },
    { 3, 5, 8, 17, 14, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },    { 3, 6, 24, 17, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
};
GIMMICKDATA D0891_gim[7] = {
    { 3, 2, 14953, 9093, 2, 0, 0, 1 },  { 3, 2, 14953, 9609, 2, 1, 0, 0 },  { 3, 2, 15375, 9656, 2, 2, 0, 0 }, { 3, 2, 14484, 9703, 2, 3, 0, 0 },
    { 2, 6, 19500, 21093, 0, 0, 0, 3 }, { 2, 8, 25593, 15093, 0, 0, 0, 3 }, { 1, 4, 6750, 6046, 0, 0, 0, 2 },
};
DUNGEON_ATTRB D0901;
ROOMDATA D0901_room[34] = {
    { 0, 0, 19, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 },     { 0, 1, 15, 28, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 2, 0 },
    { 0, 2, 19, 28, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 1, 7, 0 },        { 0, 3, 13, 20, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 1, 20, 20, 0 },
    { 0, 4, 21, 20, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 11, 7, 20, 20, 0 },       { 0, 6, 15, 8, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 10, 20, 20, 0 },
    { 0, 7, 23, 28, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 2, 20, 0 },        { 0, 8, 23, 8, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 11, 20, 20, 0 },
    { 0, 10, 13, 12, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 6, 3, 20, 11, 0 },      { 0, 11, 21, 12, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 8, 4, 10, 20, 0 },
    { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },     { 1, 1, 17, 28, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 10, 0, 20, 3, 0 },
    { 1, 3, 21, 26, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 1, 4, 0 },       { 1, 4, 29, 26, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 3, 20, 0 },
    { 1, 5, 29, 18, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },        { 1, 6, 21, 18, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 5, 0 },
    { 1, 9, 17, 20, 0, 0, 0, 0, 0, 11, 0, 0, 0, 0, 14, 10, 20, 6, 0 },      { 1, 10, 17, 24, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 9, 1, 20, 20, 0 },
    { 1, 14, 17, 16, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 9, 20, 20, 0 },    { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 12, 15, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },        { 2, 2, 16, 7, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 3, 4, 0 },
    { 2, 3, 12, 9, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 2, 0 },         { 2, 4, 24, 9, 0, 0, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },
    { 2, 5, 24, 5, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },      { 2, 6, 12, 5, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 3, 0, 10, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 3, 20, 20, 20, 0 },     { 3, 1, 16, 1, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },
    { 3, 2, 16, 9, 14, 1, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 4, 20, 5373974 }, { 3, 3, 8, 17, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 4, 0, 20, 6, 0 },
    { 3, 4, 8, 9, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 3, 7, 2, 0 },           { 3, 5, 8, 1, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 1, 0 },
    { 3, 6, 16, 17, 5, 1, 0, 0, 0, 4, 0, 0, 0, 0, 2, 20, 3, 20, 0 },        { 3, 7, 4, 11, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 4, 0 },
};
GIMMICKDATA D0901_gim[2] = { { 3, 7, 4546, 9796, 3, 4, 0, 2 }, { 2, 6, 10453, 5250, 0, 0, 0, 1 } };
DUNGEON_ATTRB D0911;
ROOMDATA D0911_room[43] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 14, 24, 0, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 0, 3, 2, 0 },
    { 0, 2, 22, 24, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 0, 3, 6, 24, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 0, 4, 14, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 8, 1, 6, 5, 0 },     { 0, 5, 22, 16, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 9, 2, 4, 20, 0 },
    { 0, 6, 6, 16, 0, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 3, 20, 4, 0 },     { 0, 7, 6, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 8, 0 },
    { 0, 8, 14, 8, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 10, 4, 7, 9, 0 },     { 0, 9, 22, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 8, 20, 0 },
    { 0, 10, 16, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 }, { 1, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 15, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 0, 8, 2, 0 },     { 1, 2, 23, 24, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 1, 3, 15, 16, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 7, 4, 0 },    { 1, 4, 23, 16, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 5, 2, 3, 20, 0 },
    { 1, 5, 23, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 6, 20, 0 },     { 1, 6, 15, 8, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 10, 20, 9, 5, 0 },
    { 1, 7, 7, 16, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 9, 8, 20, 3, 0 },     { 1, 8, 7, 24, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 1, 0 },
    { 1, 9, 7, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 6, 0 },     { 1, 10, 17, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 2, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 16, 23, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },
    { 2, 2, 24, 23, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 2, 3, 8, 23, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 2, 4, 24, 15, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 2, 20, 20, 0 },    { 2, 5, 16, 15, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 2, 6, 8, 15, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },     { 2, 7, 8, 7, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 8, 0 },
    { 2, 8, 16, 7, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 10, 5, 7, 20, 0 },     { 2, 9, 24, 7, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 2, 10, 18, 3, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 }, { 3, 0, 18, 25, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 3, 1, 16, 17, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 0, 9, 3, 0 },    { 3, 2, 16, 9, 14, 1, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 5505044 },
    { 3, 3, 24, 17, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },    { 3, 4, 24, 9, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },
    { 3, 5, 8, 9, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 9, 20, 20, 0 },      { 3, 6, 8, 1, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 8, 0 },
    { 3, 7, 24, 1, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 4, 8, 20, 0 },     { 3, 8, 16, 1, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 2, 6, 7, 0 },
    { 3, 9, 8, 17, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },
};
GIMMICKDATA D0911_gim[1] = { { 3, 0, 8484, 21656, 2, 0, 0, 0 } };
DUNGEON_ATTRB D120;
ROOMDATA D120_room[25] = {
    { 0, 0, 17, 12, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 15, 4, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 5, 0 },
    { 0, 2, 23, 20, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 6, 20, 8, 20, 0 },    { 0, 3, 7, 12, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 7, 20, 20, 0 },
    { 0, 4, 7, 4, 7, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 1, 0 },     { 0, 5, 23, 4, 7, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 6, 1, 20, 0 },
    { 0, 6, 23, 12, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 5, 2, 20, 20, 0 },    { 0, 7, 7, 20, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 3, 20, 20, 20, 0 },
    { 0, 8, 15, 20, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 2, 0 },    { 0, 9, 17, 16, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 1, 0, 17, 12, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 15, 4, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },
    { 1, 2, 23, 4, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 3, 1, 20, 0 },     { 1, 3, 25, 12, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 2, 6, 20, 20, 0 },
    { 1, 4, 7, 4, 1, 1, 1, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 1, 0 },     { 1, 5, 9, 12, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 4, 7, 20, 20, 0 },
    { 1, 6, 19, 16, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 3, 8, 20, 20, 0 },    { 1, 7, 3, 16, 2, 2, 2, 0, 0, 3, 0, 0, 0, 0, 5, 9, 20, 20, 0 },
    { 1, 8, 25, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 6, 20, 20, 20, 0 }, { 1, 9, 9, 32, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 7, 20, 20, 20, 0 },
    { 2, 0, 18, 20, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 }, { 2, 1, 16, 24, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 0, 20, 20, 2, 0 },
    { 2, 2, 24, 24, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 2, 3, 24, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 2, 6, 24, 8, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
};
GIMMICKDATA D120_gim[3] = { { 1, 9, 8203, 25593, 3, 4, 0, 0 }, { 2, 6, 15937, 10828, 2, 0, 0, 0 }, { 0, 0, 14250, 9843, 2, 1, 0, 1 } };
DUNGEON_ATTRB D121;
ROOMDATA D121_room[28] = {
    { 0, 0, 16, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 0, 1, 10, 16, 2, 2, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },
    { 0, 2, 26, 20, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },     { 0, 3, 26, 12, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 0, 4, 2, 20, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },      { 0, 5, 2, 12, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },
    { 0, 6, 26, 4, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 3, 7, 20, 0 },      { 0, 7, 18, 4, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 6, 0 },
    { 0, 8, 10, 4, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 11, 9, 20, 0 },     { 0, 9, 2, 4, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 8, 0 },
    { 0, 10, 20, 12, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 7, 20, 20, 20, 0 }, { 0, 11, 12, 12, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 1, 0, 17, 0, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 1, 1, 15, 4, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 0, 20, 4, 2, 0 },
    { 1, 2, 23, 4, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 3, 1, 20, 0 },      { 1, 3, 23, 12, 7, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 5, 20, 20, 0 },
    { 1, 4, 7, 4, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 1, 0 },      { 1, 5, 25, 20, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 6, 20, 0 },
    { 1, 6, 21, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 8, 5, 0 },    { 1, 7, 7, 12, 7, 1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 1, 8, 17, 20, 1, 0, 1, 0, 0, 13, 0, 0, 0, 0, 9, 20, 10, 6, 0 },    { 1, 9, 17, 16, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 },
    { 1, 10, 13, 20, 1, 0, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 11, 8, 0 },  { 1, 11, 9, 20, 1, 0, 1, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 10, 0 },
    { 2, 0, 17, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 2, 1, 15, 25, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 15, 17, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },     { 2, 3, 15, 9, 5, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 2, 20, 20, 0 },
};
GIMMICKDATA D121_gim[1] = { { 0, 11, 10500, 10546, 3, 4, 0, 0 } };
DUNGEON_ATTRB D122;
ROOMDATA D122_room[27] = {
    { 0, 0, 28, 28, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 2, 20, 20, 20, 0 }, { 0, 1, 10, 8, 1, 2, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 3, 0 },
    { 0, 2, 26, 20, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 3, 0, 20, 20, 0 },    { 0, 3, 26, 12, 3, 1, 0, 0, 0, 7, 0, 0, 0, 0, 6, 2, 1, 20, 0 },
    { 0, 4, 2, 20, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 5, 8, 20, 20, 0 },     { 0, 5, 2, 12, 3, 1, 0, 0, 0, 11, 0, 0, 0, 0, 9, 4, 20, 1, 0 },
    { 0, 6, 26, 4, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },    { 0, 8, 4, 28, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 4, 20, 20, 20, 0 },
    { 0, 9, 2, 4, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },     { 1, 0, 17, 0, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 1, 1, 15, 4, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 5, 20, 20, 0 },     { 1, 2, 25, 16, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 4, 9, 20, 20, 0 },
    { 1, 3, 9, 16, 1, 0, 1, 0, 0, 3, 0, 0, 0, 0, 7, 10, 20, 20, 0 },    { 1, 4, 23, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 1, 5, 15, 12, 3, 1, 0, 0, 0, 3, 0, 0, 0, 0, 1, 6, 20, 20, 0 },    { 1, 6, 15, 20, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 12, 10, 9, 0 },
    { 1, 7, 7, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 11, 3, 20, 20, 0 },     { 1, 8, 25, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 1, 9, 23, 20, 3, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 6, 20, 0 },    { 1, 10, 7, 20, 3, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 6, 0 },
    { 1, 11, 9, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 1, 12, 17, 28, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6, 20, 20, 20, 0 },
    { 2, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 2, 1, 15, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 2, 2, 17, 20, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 3, 1, 20, 20, 0 },    { 2, 3, 15, 12, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 2, 4, 15, 4, 14, 1, 0, 0, 1, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
};
GIMMICKDATA D122_gim[4] = { { 1, 12, 14203, 22640, 3, 4, 0, 0 }, { 1, 8, 20203, 4171, 0, 0, 0, 1 }, { 1, 8, 20203, 5015, 0, 0, 0, 1 }, { 2, 4, 7406, 7640, 2, 0, 0, 0 } };
DUNGEON_ATTRB D123;
ROOMDATA D123_room[34] = {
    { 0, 0, 30, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 28, 24, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 2, 0, 10, 20, 0 },
    { 0, 2, 28, 16, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 3, 1, 11, 20, 0 },    { 0, 3, 28, 8, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 4, 20, 0 },
    { 0, 4, 20, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 11, 5, 3, 0 },    { 0, 5, 12, 8, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 12, 6, 4, 0 },
    { 0, 6, 4, 8, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 5, 0 },     { 0, 7, 4, 16, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 6, 8, 20, 12, 0 },
    { 0, 8, 4, 24, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 13, 20, 9, 0 },    { 0, 9, 12, 24, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 12, 20, 8, 10, 0 },
    { 0, 10, 20, 24, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 11, 20, 9, 1, 0 },  { 0, 11, 20, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 4, 10, 12, 2, 0 },
    { 0, 12, 12, 16, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 5, 9, 7, 11, 0 },   { 0, 13, 6, 32, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 1, 0, 18, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 16, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 0, 5, 2, 0 },
    { 1, 2, 24, 24, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 9, 20, 1, 20, 0 },    { 1, 3, 16, 16, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 1, 10, 9, 0 },
    { 1, 4, 24, 8, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 9, 7, 20, 0 },     { 1, 5, 8, 24, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 10, 20, 20, 1, 0 },
    { 1, 6, 18, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 7, 20, 20, 0 },  { 1, 7, 16, 8, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 6, 20, 8, 4, 0 },
    { 1, 8, 8, 8, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 10, 20, 7, 0 },    { 1, 9, 24, 16, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 4, 2, 3, 20, 0 },
    { 1, 10, 8, 16, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 5, 20, 3, 0 },    { 2, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 2, 1, 15, 24, 5, 1, 0, 0, 0, 15, 0, 0, 0, 0, 3, 0, 6, 5, 0 },     { 2, 2, 23, 16, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 3, 20, 0 },
    { 2, 3, 15, 16, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 7, 1, 4, 2, 0 },     { 2, 4, 7, 16, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 3, 0 },
    { 2, 5, 23, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 1, 20, 0 },    { 2, 6, 7, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 1, 0 },
    { 2, 7, 15, 8, 0, 1, 0, 0, 1, 3, 0, 0, 0, 0, 8, 3, 20, 20, 0 },     { 2, 8, 15, 0, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 7, 20, 20, 5570590 },
};
GIMMICKDATA D123_gim[1] = { { 0, 11, 21000, 15187, 2, 0, 0, 0 } };
DUNGEON_ATTRB D124;
ROOMDATA D124_room[41] = {
    { 0, 0, 18, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 0, 1, 18, 29, 0, 0, 0, 0, 1, 14, 0, 0, 0, 0, 20, 0, 4, 2, 0 },
    { 0, 2, 22, 27, 1, 1, 1, 0, 3, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 0, 3, 22, 19, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 8, 20, 0 },
    { 0, 4, 10, 27, 1, 1, 1, 0, 2, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },    { 0, 5, 10, 19, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 4, 20, 8, 0 },
    { 0, 6, 18, 17, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 8, 20, 20, 0 }, { 0, 8, 18, 21, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 6, 20, 5, 3, 0 },
    { 1, 0, 18, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 1, 1, 18, 29, 0, 0, 0, 0, 4, 14, 0, 0, 0, 0, 20, 0, 5, 2, 0 },
    { 1, 2, 22, 27, 5, 1, 0, 0, 6, 5, 0, 0, 0, 0, 3, 20, 1, 20, 0 },    { 1, 3, 22, 19, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 1, 4, 22, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 8, 20, 0 },    { 1, 5, 10, 27, 5, 1, 0, 0, 5, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 1, 6, 10, 19, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 7, 5, 20, 20, 0 },    { 1, 7, 10, 11, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 6, 20, 8, 0 },
    { 1, 8, 18, 13, 0, 0, 0, 0, 0, 14, 0, 0, 0, 0, 20, 9, 7, 4, 0 },    { 1, 9, 18, 17, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 2, 0, 18, 1, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 4, 20, 20, 0 },  { 2, 1, 18, 29, 0, 0, 0, 0, 0, 13, 0, 0, 0, 0, 11, 20, 7, 9, 0 },
    { 2, 2, 10, 11, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 10, 6, 20, 20, 0 },   { 2, 3, 22, 11, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 8, 5, 20, 20, 0 },
    { 2, 4, 18, 5, 0, 0, 0, 0, 7, 13, 0, 0, 0, 0, 0, 20, 10, 8, 0 },    { 2, 5, 22, 19, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 3, 9, 20, 20, 0 },
    { 2, 6, 10, 19, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 2, 7, 20, 20, 0 },    { 2, 7, 10, 27, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },
    { 2, 8, 22, 3, 5, 1, 0, 0, 8, 6, 0, 0, 0, 0, 20, 3, 4, 20, 0 },     { 2, 9, 22, 27, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },
    { 2, 10, 10, 3, 5, 1, 0, 0, 9, 10, 0, 0, 0, 0, 20, 2, 20, 4, 0 },   { 2, 11, 18, 25, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },
    { 3, 0, 18, 31, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 }, { 3, 1, 16, 23, 5, 1, 0, 0, 10, 14, 0, 0, 0, 0, 20, 0, 10, 4, 0 },
    { 3, 2, 16, 15, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 3, 20, 7, 6, 0 },    { 3, 3, 18, 11, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 8, 2, 20, 20, 0 },
    { 3, 4, 24, 25, 1, 0, 1, 0, 0, 5, 0, 0, 0, 0, 5, 20, 1, 20, 0 },    { 3, 5, 24, 21, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 6, 4, 20, 20, 0 },
    { 3, 6, 24, 17, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 20, 5, 2, 20, 0 },    { 3, 7, 12, 17, 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 2, 0 },
    { 3, 8, 16, 3, 14, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },   { 3, 9, 12, 21, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 7, 10, 20, 20, 0 },
    { 3, 10, 12, 25, 1, 0, 1, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 1, 0 },
};
GIMMICKDATA D124_gim[2] = { { 3, 8, 14953, 5484, 2, 0, 0, 0 }, { 3, 2, 15000, 14343, 2, 1, 0, 0 } };
DUNGEON_ATTRB D125;
ROOMDATA D125_room[149] = {
    { 0, 0, 18, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 0, 1, 18, 29, 0, 0, 0, 0, 1, 3, 0, 0, 0, 0, 10, 0, 20, 20, 0 },
    { 0, 2, 18, 5, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 3, 20, 20, 0 },    { 0, 3, 16, 9, 5, 1, 0, 0, 0, 13, 0, 0, 0, 0, 2, 20, 5, 4, 0 },
    { 0, 4, 24, 9, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 8, 3, 20, 0 },       { 0, 5, 8, 9, 2, 1, 2, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 3, 0 },
    { 0, 6, 24, 21, 1, 1, 1, 0, 0, 5, 0, 0, 0, 0, 8, 20, 10, 20, 0 },     { 0, 7, 8, 21, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 9, 20, 20, 10, 0 },
    { 0, 8, 26, 17, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 6, 20, 20, 0 },      { 0, 9, 10, 17, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 5, 7, 20, 20, 0 },
    { 0, 10, 16, 21, 5, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 1, 7, 6, 0 },     { 1, 0, 18, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 1, 1, 16, 25, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },      { 1, 2, 24, 25, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 1, 3, 8, 25, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 1, 0 },       { 1, 4, 24, 17, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 5, 20, 0 },
    { 1, 5, 16, 17, 1, 1, 1, 0, 0, 13, 0, 0, 0, 0, 7, 20, 6, 4, 0 },      { 1, 6, 8, 17, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 5, 0 },
    { 1, 7, 16, 9, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 8, 5, 20, 20, 0 },       { 1, 8, 16, 1, 0, 1, 0, 0, 0, 14, 0, 0, 0, 0, 20, 7, 10, 9, 0 },
    { 1, 9, 24, 3, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 8, 20, 0 },      { 1, 10, 12, 3, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 8, 0 },
    { 2, 0, 28, 30, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 2, 1, 20, 28, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 0, 0 },
    { 2, 2, 12, 28, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 1, 0 },      { 2, 3, 12, 20, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 5, 2, 20, 4, 0 },
    { 2, 4, 20, 20, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 6, 20, 3, 20, 0 },      { 2, 5, 12, 12, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 6, 0 },
    { 2, 6, 20, 12, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 8, 4, 5, 20, 0 },       { 2, 7, 12, 4, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 9, 8, 0 },
    { 2, 8, 20, 4, 2, 1, 2, 0, 0, 6, 0, 0, 0, 0, 20, 6, 7, 20, 0 },       { 2, 9, 8, 6, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 7, 0 },
    { 3, 0, 30, 25, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },   { 3, 1, 14, 19, 1, 2, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 0, 0 },
    { 3, 2, 6, 23, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 3, 8, 20, 1, 0 },       { 3, 3, 6, 15, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 3, 4, 6, 7, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 7, 3, 20, 5, 0 },        { 3, 5, 14, 3, 2, 2, 2, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 6, 0 },
    { 3, 6, 30, 9, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 5, 20, 0 },      { 3, 7, 8, 3, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 3, 8, 8, 31, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2, 20, 20, 20, 0 },      { 4, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 5, 20, 20, 20, 0 },
    { 4, 1, 23, 16, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 2, 8, 0 },     { 4, 2, 15, 16, 2, 1, 2, 0, 0, 15, 0, 0, 0, 0, 4, 5, 3, 1, 0 },
    { 4, 3, 7, 16, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 2, 0 },      { 4, 4, 15, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 2, 20, 20, 0 },
    { 4, 5, 15, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },      { 4, 6, 3, 18, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 3, 0 },
    { 4, 7, 17, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 4, 8, 31, 18, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 5, 0, 19, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 5, 1, 17, 24, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 5, 2, 17, 16, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 1, 7, 6, 0 },      { 5, 3, 17, 8, 1, 1, 1, 0, 0, 12, 0, 0, 0, 0, 20, 20, 4, 5, 0 },
    { 5, 4, 9, 8, 5, 1, 0, 0, 0, 11, 0, 0, 0, 0, 8, 7, 20, 3, 0 },        { 5, 5, 25, 8, 5, 1, 0, 0, 0, 7, 0, 0, 0, 0, 9, 6, 3, 20, 0 },
    { 5, 6, 25, 16, 2, 1, 2, 0, 0, 5, 0, 0, 0, 0, 5, 20, 2, 20, 0 },      { 5, 7, 9, 16, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 4, 20, 20, 2, 0 },
    { 5, 8, 11, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },    { 5, 9, 27, 4, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 6, 0, 18, 32, 12, 0, 0, 0, 2, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 6, 1, 16, 24, 1, 1, 1, 0, 0, 15, 0, 0, 0, 0, 2, 0, 5, 3, 0 },
    { 6, 2, 16, 16, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 1, 6, 4, 0 },      { 6, 3, 24, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 6, 4, 24, 16, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 7, 3, 2, 20, 0 },       { 6, 5, 8, 24, 4, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 6, 6, 8, 16, 2, 1, 2, 0, 0, 9, 0, 0, 0, 0, 8, 20, 20, 2, 0 },       { 6, 7, 24, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 9, 4, 20, 20, 0 },
    { 6, 8, 8, 8, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 6, 20, 20, 0 },       { 6, 9, 24, 0, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 7, 11, 20, 0 },
    { 6, 10, 8, 0, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 8, 20, 12, 0 },     { 6, 11, 20, 2, 13, 0, 0, 0, 0, 40, 0, 0, 0, 0, 20, 20, 20, 9, 0 },
    { 6, 12, 16, 2, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 20, 20, 10, 20, 0 },    { 7, 0, 29, 21, 12, 0, 0, 0, 0, 20, 0, 0, 0, 0, 20, 20, 1, 20, 0 },
    { 7, 1, 13, 15, 2, 2, 2, 0, 0, 13, 0, 0, 0, 0, 2, 20, 12, 0, 0 },     { 7, 2, 19, 11, 2, 0, 2, 0, 0, 3, 0, 0, 0, 0, 5, 1, 20, 20, 0 },
    { 7, 3, 23, 5, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 5, 6, 0 },      { 7, 4, 11, 5, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 7, 5, 0 },
    { 7, 5, 19, 7, 1, 0, 1, 0, 0, 14, 0, 0, 0, 0, 20, 2, 4, 3, 0 },       { 7, 6, 31, 5, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 8, 3, 20, 0 },
    { 7, 7, 3, 5, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 9, 20, 4, 0 },       { 7, 8, 31, 13, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 6, 10, 20, 20, 0 },
    { 7, 9, 3, 13, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 7, 11, 20, 20, 0 },      { 7, 10, 33, 21, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 8, 20, 20, 20, 0 },
    { 7, 11, 5, 21, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 9, 20, 20, 20, 0 },     { 7, 12, 9, 21, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 1, 0 },
    { 8, 0, 31, 15, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },   { 8, 1, 29, 19, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 20, 2, 20, 0 },
    { 8, 2, 21, 19, 2, 1, 2, 0, 0, 11, 0, 0, 0, 0, 6, 9, 20, 1, 0 },      { 8, 3, 13, 19, 2, 1, 2, 0, 0, 7, 0, 0, 0, 0, 7, 8, 4, 20, 0 },
    { 8, 4, 5, 19, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 3, 0 },       { 8, 5, 7, 15, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 8, 6, 21, 11, 5, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 2, 7, 20, 0 },      { 8, 7, 13, 11, 5, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 3, 20, 6, 0 },
    { 8, 8, 13, 27, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 3, 20, 20, 9, 0 },      { 8, 9, 21, 27, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 8, 20, 0 },
    { 9, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },   { 9, 1, 15, 24, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 9, 2, 15, 16, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 4, 1, 20, 20, 0 },      { 9, 3, 29, 0, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 5, 20, 20, 0 },
    { 9, 4, 15, 8, 2, 1, 2, 0, 0, 14, 0, 0, 0, 0, 20, 2, 6, 5, 0 },       { 9, 5, 23, 4, 1, 2, 1, 0, 0, 5, 0, 0, 0, 0, 3, 20, 4, 20, 0 },
    { 9, 6, 7, 8, 1, 1, 1, 0, 0, 9, 0, 0, 0, 0, 7, 20, 20, 4, 0 },        { 9, 7, 7, 0, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 6, 20, 20, 0 },
    { 10, 0, 27, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },  { 10, 1, 25, 25, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 2, 0, 20, 20, 0 },
    { 10, 2, 25, 17, 1, 1, 1, 0, 0, 7, 0, 0, 0, 0, 3, 1, 11, 20, 0 },     { 10, 3, 25, 9, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 2, 20, 20, 0 },
    { 10, 4, 25, 1, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 20, 3, 5, 20, 0 },      { 10, 5, 17, 1, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 4, 0 },
    { 10, 6, 9, 1, 0, 1, 0, 0, 0, 10, 0, 0, 0, 0, 20, 7, 20, 5, 0 },      { 10, 7, 9, 9, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 6, 8, 20, 20, 0 },
    { 10, 8, 9, 17, 1, 1, 1, 0, 0, 3, 0, 0, 0, 0, 7, 9, 20, 20, 0 },      { 10, 9, 9, 25, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 8, 10, 20, 20, 0 },
    { 10, 10, 11, 33, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 9, 20, 20, 20, 0 }, { 10, 11, 17, 17, 5, 1, 0, 0, 0, 8, 0, 0, 0, 0, 20, 20, 20, 2, 0 },
    { 11, 0, 11, 3, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 5, 20, 20, 0 },   { 11, 1, 25, 7, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 10, 2, 20, 20, 0 },
    { 11, 2, 25, 15, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 1, 9, 20, 20, 0 },     { 11, 3, 17, 15, 2, 1, 2, 0, 0, 3, 0, 0, 0, 0, 4, 8, 20, 20, 0 },
    { 11, 4, 17, 7, 5, 1, 0, 0, 0, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },     { 11, 5, 9, 7, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 6, 20, 4, 0 },
    { 11, 6, 9, 15, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 5, 7, 20, 20, 0 },      { 11, 7, 9, 23, 0, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 8, 0 },
    { 11, 8, 17, 23, 2, 1, 2, 0, 0, 13, 0, 0, 0, 0, 3, 20, 7, 9, 0 },     { 11, 9, 25, 23, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 2, 20, 8, 20, 0 },
    { 11, 10, 27, 3, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 12, 0, 17, 32, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 12, 1, 15, 24, 1, 1, 1, 0, 0, 14, 0, 0, 0, 0, 20, 0, 3, 2, 0 },     { 12, 2, 23, 24, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 4, 20, 1, 20, 0 },
    { 12, 3, 7, 24, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 5, 20, 20, 1, 0 },      { 12, 4, 19, 8, 0, 2, 0, 0, 0, 3, 0, 0, 0, 0, 6, 2, 20, 20, 0 },
    { 12, 5, 3, 8, 1, 2, 1, 0, 0, 3, 0, 0, 0, 0, 7, 3, 20, 20, 0 },       { 12, 6, 25, 4, 13, 0, 0, 0, 0, 34, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
    { 12, 7, 9, 4, 2, 0, 2, 0, 0, 2, 0, 0, 0, 0, 20, 5, 20, 20, 0 },      { 13, 0, 26, 33, 12, 0, 0, 0, 0, 17, 0, 0, 0, 0, 1, 20, 20, 20, 0 },
    { 13, 1, 20, 17, 1, 2, 1, 0, 0, 7, 0, 0, 0, 0, 3, 0, 2, 20, 0 },      { 13, 2, 4, 17, 0, 2, 0, 0, 0, 10, 0, 0, 0, 0, 20, 5, 20, 1, 0 },
    { 13, 3, 24, 9, 1, 1, 1, 0, 0, 6, 0, 0, 0, 0, 20, 1, 4, 20, 0 },      { 13, 4, 16, 9, 5, 1, 0, 0, 0, 12, 0, 0, 0, 0, 20, 20, 6, 3, 0 },
    { 13, 5, 10, 33, 13, 0, 0, 0, 0, 33, 0, 0, 0, 0, 2, 20, 20, 20, 0 },  { 13, 6, 8, 9, 2, 1, 2, 0, 0, 8, 0, 0, 0, 0, 20, 2, 20, 4, 0 },
    { 14, 0, 31, 17, 12, 0, 0, 0, 0, 18, 0, 0, 0, 0, 20, 1, 20, 20, 0 },  { 14, 1, 29, 21, 5, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 20, 2, 20, 0 },
    { 14, 2, 13, 17, 1, 2, 1, 0, 0, 13, 0, 0, 0, 0, 3, 20, 4, 1, 0 },     { 14, 3, 17, 9, 5, 1, 0, 0, 0, 3, 0, 0, 0, 0, 5, 2, 20, 20, 0 },
    { 14, 4, 5, 21, 5, 1, 0, 0, 0, 9, 0, 0, 0, 0, 6, 20, 20, 2, 0 },      { 14, 5, 17, 1, 5, 1, 0, 0, 3, 2, 0, 0, 0, 0, 20, 3, 20, 20, 0 },
    { 14, 6, 7, 17, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 20, 4, 20, 20, 0 },
};
GIMMICKDATA D125_gim[8] = {
    { 4, 8, 25265, 15046, 0, 0, 0, 3 }, { 4, 8, 24750, 15046, 0, 0, 0, 3 }, { 4, 8, 24234, 15046, 0, 0, 0, 3 }, { 4, 6, 4359, 15000, 0, 0, 0, 2 },
    { 4, 6, 3796, 15000, 0, 0, 0, 2 },  { 4, 6, 3328, 15000, 0, 0, 0, 2 },  { 14, 5, 15750, 3796, 2, 0, 0, 1 }, { 13, 2, 15000, 18703, 2, 0, 0, 0 },
};
void PC_HudBegin(int part); // port/game/hud_scale.cpp
void PC_HudEnd();
float dungeonFog[36] = {
    0.0f,  10.0f, 15.0f, 200.0f, 4000.0f, 80.0f, 55.0f, 75.0f, 80.0f, 10.0f,  80.0f, 120.0f, 0.0f, 4000.0f, 50.0f, 50.0f, 60.0f, 70.0f,
    10.0f, 10.0f, 20.0f, 0.0f,   5000.0f, 80.0f, 60.0f, 60.0f, 80.0f, 100.0f, 0.0f,  120.0f, 0.0f, 4000.0f, 60.0f, 90.0f, 30.0f, 120.0f,
};
float dungeonFog_TEX[36] = {
    0.0f,  30.0f, 20.0f, 200.0f, 7000.0f, 100.0f, 50.0f, 60.0f, 60.0f, 30.0f, 5.0f,  10.0f, 0.0f,   4000.0f, 60.0f, 80.0f, 60.0f, 30.0f,
    40.0f, 10.0f, 0.0f,  200.0f, 4000.0f, 60.0f,  80.0f, 30.0f, 30.0f, 15.0f, 15.0f, 5.0f,  200.0f, 5000.0f, 85.0f, 50.0f, 70.0f, 40.0f,
};
float dungeonFog_C1[36] = {
    0.0f, 10.0f, 30.0f, 300.0f, 3000.0f, 80.0f, 40.0f, 50.0f, 60.0f, 45.0f, 35.0f, 10.0f, 0.0f, 3000.0f, 75.0f, 50.0f, 40.0f, 20.0f,
    0.0f, 20.0f, 20.0f, 0.0f,   4000.0f, 90.0f, 50.0f, 55.0f, 60.0f, 0.0f,  5.0f,  15.0f, 0.0f, 5000.0f, 80.0f, 50.0f, 60.0f, 70.0f,
};
float dungeonFog_C2[36] = {
    30.0f, 20.0f, 10.0f, 300.0f, 4000.0f, 70.0f, 50.0f, 40.0f, 10.0f, 35.0f, 20.0f, 40.0f, 0.0f,   3000.0f, 75.0f, 40.0f, 20.0f, 60.0f,
    10.0f, 20.0f, 30.0f, 0.0f,   4000.0f, 70.0f, 20.0f, 40.0f, 50.0f, 20.0f, 45.0f, 45.0f, 200.0f, 4000.0f, 80.0f, 20.0f, 60.0f, 50.0f,
};
float dungeonFog_TEX_C1[36] = {
    40.0f, 20.0f, 40.0f, 300.0f, 6000.0f, 90.0f, 50.0f, 20.0f, 60.0f, 40.0f, 50.0f, 100.0f, 0.0f, 4000.0f, 60.0f, 40.0f, 40.0f, 70.0f,
    30.0f, 10.0f, 40.0f, 0.0f,   5000.0f, 80.0f, 50.0f, 40.0f, 80.0f, 30.0f, 60.0f, 60.0f,  0.0f, 5000.0f, 80.0f, 30.0f, 80.0f, 60.0f,
};
float dungeonFog_TEX_C2[36] = {
    20.0f, 20.0f, 30.0f, 300.0f, 3000.0f, 80.0f, 40.0f, 30.0f, 70.0f, 40.0f, 60.0f, 20.0f, 0.0f,   2000.0f, 60.0f, 40.0f, 60.0f, 30.0f,
    35.0f, 15.0f, 45.0f, 200.0f, 4000.0f, 70.0f, 50.0f, 10.0f, 40.0f, 40.0f, 15.0f, 45.0f, 200.0f, 4000.0f, 75.0f, 40.0f, 20.0f, 60.0f,
};
float dungeonFog_hacked[36] = {
    0.0f,  10.0f, 30.0f, 200.0f, 4000.0f, 80.0f, 35.0f, 75.0f, 100.0f, 0.0f,  80.0f, 140.0f, 0.0f, 4000.0f, 50.0f, 30.0f, 60.0f, 90.0f,
    10.0f, 20.0f, 20.0f, 0.0f,   5000.0f, 80.0f, 20.0f, 50.0f, 60.0f,  80.0f, 20.0f, 120.0f, 0.0f, 4000.0f, 60.0f, 60.0f, 50.0f, 120.0f,
};
float dungeonFog_hacked_C1[36] = {
    0.0f,  10.0f, 30.0f, 200.0f, 4000.0f, 80.0f, 35.0f, 75.0f, 100.0f, 0.0f,  80.0f, 140.0f, 0.0f, 4000.0f, 50.0f, 30.0f, 60.0f, 90.0f,
    10.0f, 20.0f, 20.0f, 0.0f,   5000.0f, 80.0f, 20.0f, 50.0f, 60.0f,  80.0f, 20.0f, 120.0f, 0.0f, 4000.0f, 60.0f, 60.0f, 50.0f, 120.0f,
};
float dungeonFog_hacked_C2[36] = {
    0.0f,  10.0f, 30.0f, 200.0f, 4000.0f, 80.0f, 35.0f, 75.0f, 100.0f, 0.0f,  80.0f, 140.0f, 0.0f, 4000.0f, 50.0f, 30.0f, 60.0f, 90.0f,
    10.0f, 20.0f, 20.0f, 0.0f,   5000.0f, 80.0f, 20.0f, 50.0f, 60.0f,  80.0f, 20.0f, 120.0f, 0.0f, 4000.0f, 60.0f, 60.0f, 50.0f, 120.0f,
};
float dungeonFog_hacked_TEX[36] = {
    0.0f,  30.0f, 40.0f, 200.0f, 7000.0f, 100.0f, 35.0f, 55.0f, 60.0f, 60.0f, 50.0f, 120.0f, 0.0f,   4000.0f, 60.0f, 30.0f, 20.0f, 60.0f,
    10.0f, 20.0f, 25.0f, 200.0f, 4000.0f, 60.0f,  20.0f, 45.0f, 50.0f, 40.0f, 70.0f, 100.0f, 200.0f, 5000.0f, 85.0f, 30.0f, 70.0f, 90.0f,
};
float dungeonFog_hacked_TEX_C1[36] = {
    0.0f,  30.0f, 40.0f, 200.0f, 7000.0f, 100.0f, 35.0f, 55.0f, 60.0f, 60.0f, 50.0f, 120.0f, 0.0f,   4000.0f, 60.0f, 30.0f, 20.0f, 60.0f,
    10.0f, 20.0f, 25.0f, 200.0f, 4000.0f, 60.0f,  20.0f, 45.0f, 50.0f, 40.0f, 70.0f, 100.0f, 200.0f, 5000.0f, 85.0f, 30.0f, 70.0f, 90.0f,
};
float dungeonFog_hacked_TEX_C2[36] = {
    0.0f,  30.0f, 40.0f, 200.0f, 7000.0f, 100.0f, 35.0f, 55.0f, 60.0f, 60.0f, 50.0f, 120.0f, 0.0f,   4000.0f, 60.0f, 40.0f, 50.0f, 90.0f,
    10.0f, 20.0f, 25.0f, 200.0f, 4000.0f, 60.0f,  20.0f, 45.0f, 50.0f, 40.0f, 70.0f, 100.0f, 200.0f, 5000.0f, 85.0f, 30.0f, 70.0f, 90.0f,
};
float dungeonFog_forest[36] = {
    60.0f, 100.0f, 110.0f, 1000.0f, 7000.0f, 75.0f, 50.0f, 70.0f, 70.0f, 15.0f, 10.0f, 20.0f, 1000.0f, 5000.0f, 80.0f, 100.0f, 60.0f, 40.0f,
    40.0f, 30.0f,  40.0f,  0.0f,    3000.0f, 90.0f, 30.0f, 10.0f, 50.0f, 50.0f, 70.0f, 80.0f, 1000.0f, 5000.0f, 80.0f, 40.0f,  50.0f, 70.0f,
};
EDITDUNGEON EditDungeon[90] = {
    { 14, 0, (ROOMDATA*)D0001_room, 10, (GIMMICKDATA*)D0001_gim, 15 },  { 17, 0, (ROOMDATA*)D0021_room, 20, (GIMMICKDATA*)D0021_gim, 10 },
    { 18, 0, (ROOMDATA*)D0031_room, 38, (GIMMICKDATA*)D0031_gim, 10 },  { 19, 0, (ROOMDATA*)D0041_room, 17, (GIMMICKDATA*)D0041_gim, 5 },
    { 20, 0, (ROOMDATA*)D0051_room, 35, (GIMMICKDATA*)D0051_gim, 5 },   { 21, 0, (ROOMDATA*)D0061_room, 22, (GIMMICKDATA*)D0061_gim, 10 },
    { 22, 0, (ROOMDATA*)D0071_room, 17, (GIMMICKDATA*)D0071_gim, 5 },   { 23, 0, (ROOMDATA*)D0081_room, 16, (GIMMICKDATA*)D0081_gim, 2 },
    { 24, 0, (ROOMDATA*)D0091_room, 26, (GIMMICKDATA*)D0091_gim, 5 },   { 25, 0, (ROOMDATA*)D0101_room, 27, (GIMMICKDATA*)D0101_gim, 6 },
    { 26, 0, (ROOMDATA*)D0111_room, 21, (GIMMICKDATA*)D0111_gim, 6 },   { 27, 0, (ROOMDATA*)D0121_room, 41, (GIMMICKDATA*)D0121_gim, 1 },
    { 30, 0, (ROOMDATA*)D0161_room, 21, (GIMMICKDATA*)D0161_gim, 5 },   { 31, 0, (ROOMDATA*)D0171_room, 45, (GIMMICKDATA*)D0171_gim, 10 },
    { 29, 0, (ROOMDATA*)D0151_room, 56, (GIMMICKDATA*)D0151_gim, 5 },   { 32, 0, (ROOMDATA*)D0181_room, 21, (GIMMICKDATA*)D0181_gim, 9 },
    { 33, 1, (ROOMDATA*)D0201_room, 42, (GIMMICKDATA*)D0201_gim, 18 },  { 34, 0, (ROOMDATA*)D0211_room, 26, (GIMMICKDATA*)D0211_gim, 5 },
    { 35, 0, (ROOMDATA*)D0221_room, 21, (GIMMICKDATA*)D0221_gim, 11 },  { 16, 0, (ROOMDATA*)D0241_room, 18, (GIMMICKDATA*)D0241_gim, 6 },
    { 36, 0, (ROOMDATA*)D0251_room, 33, (GIMMICKDATA*)D0251_gim, 6 },   { 37, 0, (ROOMDATA*)D0261_room, 31, (GIMMICKDATA*)D0261_gim, 2 },
    { 38, 0, (ROOMDATA*)D0271_room, 34, (GIMMICKDATA*)D0271_gim, 4 },   { 44, 0, (ROOMDATA*)D0291_room, 28, (GIMMICKDATA*)D0291_gim, 16 },
    { 45, 0, (ROOMDATA*)D0301_room, 23, (GIMMICKDATA*)D0301_gim, 15 },  { 46, 0, (ROOMDATA*)D0311_room, 25, (GIMMICKDATA*)D0311_gim, 13 },
    { 47, 0, (ROOMDATA*)D0321_room, 29, (GIMMICKDATA*)D0321_gim, 25 },  { 48, 1, (ROOMDATA*)D0331_room, 21, (GIMMICKDATA*)D0331_gim, 12 },
    { 49, 0, (ROOMDATA*)D0341_room, 35, (GIMMICKDATA*)D0341_gim, 16 },  { 50, 0, (ROOMDATA*)D0351_room, 32, (GIMMICKDATA*)D0351_gim, 9 },
    { 51, 0, (ROOMDATA*)D0361_room, 31, (GIMMICKDATA*)D0361_gim, 18 },  { 52, 0, (ROOMDATA*)D0371_room, 53, (GIMMICKDATA*)D0371_gim, 26 },
    { 61, 0, (ROOMDATA*)D0421_room, 18, (GIMMICKDATA*)D0421_gim, 14 },  { 58, 0, (ROOMDATA*)D0391_room, 34, (GIMMICKDATA*)D0391_gim, 12 },
    { 59, 0, (ROOMDATA*)D0401_room, 28, (GIMMICKDATA*)D0401_gim, 10 },  { 60, 0, (ROOMDATA*)D0411_room, 30, (GIMMICKDATA*)D0411_gim, 12 },
    { 62, 0, (ROOMDATA*)D0431_room, 25, (GIMMICKDATA*)D0431_gim, 8 },   { 63, 0, (ROOMDATA*)D0441_room, 29, (GIMMICKDATA*)D0441_gim, 7 },
    { 64, 0, (ROOMDATA*)D0451_room, 29, (GIMMICKDATA*)D0451_gim, 7 },   { 65, 0, (ROOMDATA*)D0461_room, 23, (GIMMICKDATA*)D0461_gim, 4 },
    { 66, 0, (ROOMDATA*)D0471_room, 30, (GIMMICKDATA*)D0471_gim, 6 },   { 67, 0, (ROOMDATA*)D0471_room, 30, (GIMMICKDATA*)D0471_gim, 6 },
    { 68, 0, (ROOMDATA*)D0481_room, 25, (GIMMICKDATA*)D0481_gim, 3 },   { 69, 0, (ROOMDATA*)D0491_room, 25, (GIMMICKDATA*)D0491_gim, 2 },
    { 70, 1, (ROOMDATA*)D0501_room, 26, (GIMMICKDATA*)D0501_gim, 2 },   { 120, 0, (ROOMDATA*)D120_room, 25, (GIMMICKDATA*)D120_gim, 3 },
    { 71, 0, (ROOMDATA*)D0511_room, 33, (GIMMICKDATA*)D0511_gim, 10 },  { 72, 1, (ROOMDATA*)D0521_room, 25, (GIMMICKDATA*)D0521_gim, 8 },
    { 73, 0, (ROOMDATA*)D0531_room, 38, (GIMMICKDATA*)D0531_gim, 7 },   { 74, 0, (ROOMDATA*)D0541_room, 28, (GIMMICKDATA*)D0541_gim, 13 },
    { 75, 0, (ROOMDATA*)D0551_room, 42, (GIMMICKDATA*)D0551_gim, 8 },   { 76, 0, (ROOMDATA*)D0561_room, 29, (GIMMICKDATA*)D0561_gim, 5 },
    { 77, 0, (ROOMDATA*)D0571_room, 28, (GIMMICKDATA*)D0571_gim, 4 },   { 86, 0, (ROOMDATA*)D0621_room, 19, (GIMMICKDATA*)D0621_gim, 4 },
    { 83, 0, (ROOMDATA*)D0591_room, 26, (GIMMICKDATA*)D0591_gim, 6 },   { 84, 0, (ROOMDATA*)D0601_room, 21, (GIMMICKDATA*)D0601_gim, 9 },
    { 85, 0, (ROOMDATA*)D0611_room, 24, (GIMMICKDATA*)D0611_gim, 8 },   { 87, 0, (ROOMDATA*)D0631_room, 19, (GIMMICKDATA*)D0631_gim, 4 },
    { 88, 0, (ROOMDATA*)D0641_room, 27, (GIMMICKDATA*)D0641_gim, 14 },  { 89, 0, (ROOMDATA*)D0651_room, 22, (GIMMICKDATA*)D0651_gim, 6 },
    { 90, 0, (ROOMDATA*)D0661_room, 40, (GIMMICKDATA*)D0661_gim, 3 },   { 91, 0, (ROOMDATA*)D0671_room, 25, (GIMMICKDATA*)D0671_gim, 4 },
    { 92, 0, (ROOMDATA*)D0681_room, 42, (GIMMICKDATA*)D0681_gim, 5 },   { 93, 0, (ROOMDATA*)D0691_room, 36, (GIMMICKDATA*)D0691_gim, 5 },
    { 94, 0, (ROOMDATA*)D0701_room, 34, (GIMMICKDATA*)D0701_gim, 3 },   { 95, 0, (ROOMDATA*)D0711_room, 38, (GIMMICKDATA*)D0711_gim, 6 },
    { 96, 0, (ROOMDATA*)D0721_room, 31, (GIMMICKDATA*)D0721_gim, 3 },   { 97, 0, (ROOMDATA*)D0731_room, 34, (GIMMICKDATA*)D0731_gim, 5 },
    { 98, 0, (ROOMDATA*)D0741_room, 38, (GIMMICKDATA*)D0741_gim, 5 },   { 99, 0, (ROOMDATA*)D0751_room, 39, (GIMMICKDATA*)D0751_gim, 7 },
    { 121, 0, (ROOMDATA*)D121_room, 28, (GIMMICKDATA*)D121_gim, 1 },    { 123, 0, (ROOMDATA*)D123_room, 34, (GIMMICKDATA*)D123_gim, 1 },
    { 100, 0, (ROOMDATA*)D0761_room, 36, (GIMMICKDATA*)D0761_gim, 7 },  { 101, 0, (ROOMDATA*)D0771_room, 42, (GIMMICKDATA*)D0771_gim, 7 },
    { 102, 0, (ROOMDATA*)D0781_room, 37, (GIMMICKDATA*)D0781_gim, 5 },  { 103, 1, (ROOMDATA*)D0791_room, 54, (GIMMICKDATA*)D0791_gim, 5 },
    { 104, 0, (ROOMDATA*)D0801_room, 43, (GIMMICKDATA*)D0801_gim, 4 },  { 105, 0, (ROOMDATA*)D0811_room, 41, (GIMMICKDATA*)D0811_gim, 4 },
    { 106, 0, (ROOMDATA*)D0821_room, 50, (GIMMICKDATA*)D0821_gim, 4 },  { 107, 0, (ROOMDATA*)D0831_room, 52, (GIMMICKDATA*)D0831_gim, 6 },
    { 108, 0, (ROOMDATA*)D0841_room, 89, (GIMMICKDATA*)D0841_gim, 10 }, { 117, 0, (ROOMDATA*)D0891_room, 34, (GIMMICKDATA*)D0891_gim, 7 },
    { 114, 0, (ROOMDATA*)D0861_room, 30, (GIMMICKDATA*)D0861_gim, 7 },  { 115, 0, (ROOMDATA*)D0871_room, 31, (GIMMICKDATA*)D0871_gim, 18 },
    { 116, 0, (ROOMDATA*)D0881_room, 41, (GIMMICKDATA*)D0881_gim, 7 },  { 122, 0, (ROOMDATA*)D122_room, 27, (GIMMICKDATA*)D122_gim, 4 },
    { 124, 0, (ROOMDATA*)D124_room, 41, (GIMMICKDATA*)D124_gim, 2 },    { 125, 0, (ROOMDATA*)D125_room, 149, (GIMMICKDATA*)D125_gim, 8 },
    { 118, 0, (ROOMDATA*)D0901_room, 34, (GIMMICKDATA*)D0901_gim, 2 },  { 119, 0, (ROOMDATA*)D0911_room, 43, (GIMMICKDATA*)D0911_gim, 1 },
};

class KUJIRA_SMOKE {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ int cnt;
}; /* size 0x20 */

void DUNGEON::GetBanRoom(BLOCKOBJECT_INFO* info)
{
    int i;

    if (!edit) {
        info->lvl = -1;
        return;
    }

    for (i = 0; i < edit->roomnum; i++) {
        info->lvl = edit->roomname[i].floor;
        info->roomNum = edit->roomname[i].index;

        if (saveData->CheckAreaBan(game->GetField(), game->GetDungeon(), info->lvl, info->roomNum)) {
            if (edit->roomname[i].next0 != 20) {
                info->prevRoom = edit->roomname[i].next0;
            }
            if (edit->roomname[i].next1 != 20) {
                info->prevRoom = edit->roomname[i].next1;
            }
            if (edit->roomname[i].next2 != 20) {
                info->prevRoom = edit->roomname[i].next2;
            }
            if (edit->roomname[i].next3 != 20) {
                info->prevRoom = edit->roomname[i].next3;
            }
            return;
        }
    }

    info->lvl = -1;
}

static int CheckBossEffect()
{
    switch (game->field) {
    case 17:
        if (saveData->eventFlag[14] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 19:
        if (saveData->eventFlag[18] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 18:
        if (saveData->eventFlag[17] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 21:
        if (saveData->eventFlag[21] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 22:
        if (saveData->eventFlag[24] & 0x4000000000000000L) {
            return 0;
        }
        break;

    case 44:
        if (saveData->eventFlag[104] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 45:
        if (saveData->eventFlag[105] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 50:
        if (saveData->eventFlag[113] & 0x4000000000000000L) {
            return 0;
        }
        break;

    case 72:
        if (saveData->eventFlag[206] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 74:
        if (saveData->eventFlag[209] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 75:
        if (saveData->eventFlag[213] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 76:
        if (saveData->eventFlag[214] & 0x4000000000000000L) {
            return 0;
        }
        break;

    case 100:
        if (saveData->eventFlag[302] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 107:
        if (saveData->eventFlag[307] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 103:
    case 104:
    case 105:
    case 106:
        if (saveData->eventFlag[311] & 0x4000000000000000L) {
            return 0;
        }
        break;
    case 108:
        if (saveData->eventFlag[312] & 0x4000000000000000L) {
            return 0;
        }
        break;

    case 23:
    case 25:
    case 48:
    case 71:
    case 77:
    case 101:
        return 0;

    default:
        return 1;
    }

    return 1;
}

EDITDUNGEON* GetEditDungeonPtr(int val)
{
    int i;

    if (val) {
        for (i = 0; i < static_cast<int>(sizeof(EditDungeon) / sizeof(EditDungeon[0])); i++) {
            if (val == EditDungeon[i].evNumber) {
                return &EditDungeon[i];
            }
        }
    }

    return 0;
}

static int ChooseRoomSize()
{
    int exit;
    unsigned int s;
    s = fieldrand(100);
    exit = 1;

    if (volumeNum == 1 && (game->server == 0 || game->server == 1)) {
        if (s < 20) {
            exit = 0;
        }
        else if (s < 50) {
            exit = 2;
        }
    }
    else if (s < 20) {
        exit = 0;
    }
    else if (s < 40) {
        exit = 2;
    }

    return exit;
}

FOOT::FOOT(int level, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int noRoomIndex)
    : noRoom(noRoomIndex)
{
    int i;
    int j;
    int door = 0;
    int roomsize = 0;
    float blocksize;

    blocksize = DUNGEON::kCellUnits;
    x = RealMap[level].Width() / 2;
    y = RealMap[level].Height() / 2;
    roomNumber = 0;
    live = 1;
    direc = 0;
    oldDirec = 0;

    // Result unused; keeps the RNG sequence
    fieldrand(1000);
    size = ChooseRoomSize();
    if (volumeNum != 1 && game->server >= 2 && size == 2 && fieldrand(100) > 30) {
        size = 1;
    }

    switch (size) {
    case 0:
        door = 1;
        roomsize = 4;
        break;
    case 1:
        door = 3;
        roomsize = 8;
        break;
    case 2:
        door = 7;
        roomsize = 16;
        break;
    }

    x -= roomsize / 2;
    y -= roomsize / 2;
    pos[0] = blocksize * (x + roomsize / 2);
    pos[1] = blocksize * (y + roomsize / 2);
    exitNum = 1;
    for (i = 0; i < std::ssize(exitSize); i++) {
        exitSize[i] = 0x80;
    }

    if (!(direc & 2)) {
        direc = 2;
        exitSize[1] = ChooseRoomSize();
    }

    for (j = y; j < y + roomsize; j++) {
        for (i = x; i < x + roomsize; i++) {
            RealMap[level][i][j].here = 0;
        }
    }

    if (direc & 1) {
        RealMap[level][x + door][y].d = 1;
        RealMap[level][x + door + 1][y].d = 1;
    }

    if (direc & 2) {
        RealMap[level][x + door][y + roomsize - 1].d = 2;
        RealMap[level][x + door + 1][y + roomsize - 1].d = 2;
    }

    if (direc & 4) {
        RealMap[level][x][y + door].d = 4;
        RealMap[level][x][y + door + 1].d = 4;
    }

    if (direc & 8) {
        RealMap[level][x + roomsize - 1][y + door].d = 8;
        RealMap[level][x + roomsize - 1][y + door + 1].d = 8;
    }
}

FOOT::FOOT(int level, int n, int xpos, int ypos, int s, unsigned char d, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int noRoomIndex)
    : noRoom(noRoomIndex)
{
    int i;
    int j;
    int door = 0;
    int roomsize = 0;
    float blocksize;

    blocksize = DUNGEON::kCellUnits;
    x = xpos;
    y = ypos;
    roomNumber = n;
    live = 1;
    direc = 0;
    oldDirec = d;
    size = s;
    switch (s) {
    case 0:
        door = 1;
        roomsize = 4;
        break;
    case 1:
        door = 3;
        roomsize = 8;
        break;
    case 2:
        door = 7;
        roomsize = 16;
        break;
    }

    for (j = y; j < y + roomsize; j++) {
        for (i = x; i < x + roomsize; i++) {
            RealMap[level][i][j].here = n;
        }
    }

    pos[0] = blocksize * (x + roomsize / 2);
    pos[1] = blocksize * (y + roomsize / 2);
retry:
    exitNum = fieldrand(4000) / 1000;
    if (!exitNum) {
        exitNum = 1;
    }

    for (i = 0; i < std::ssize(exitSize); i++) {
        exitSize[i] = 0x80;
    }

    i = exitNum;
    while (i) {
        // Retail: only 0-3 match; other draws retry
        switch (fieldrand(400) / 4) {
        case 0:
            if (!(direc & 1)) {
                direc |= 1;
                exitSize[0] = ChooseRoomSize();
                i--;
            }
            break;
        case 1:
            if (!(direc & 2)) {
                direc |= 2;
                exitSize[1] = ChooseRoomSize();
                i--;
            }
            break;
        case 2:
            if (!(direc & 4)) {
                direc |= 4;
                exitSize[2] = ChooseRoomSize();
                i--;
            }
            break;
        case 3:
            if (!(direc & 8)) {
                direc |= 8;
                exitSize[3] = ChooseRoomSize();
                i--;
            }
            break;
        }
    }

    if (direc & d) {
        switch (d) {
        case 1:
            exitSize[0] = 0x80;
            break;
        case 2:
            exitSize[1] = 0x80;
            break;
        case 4:
            exitSize[2] = 0x80;
            break;
        case 8:
            exitSize[3] = 0x80;
            break;
        }

        direc -= d;
        exitNum--;
        if (!exitNum) {
            goto retry;
        }
    }

    if (level == worldman->dungeonLevelNum - 1) {
        for (i = 0; i < std::ssize(exitSize); i++) {
            if (exitSize[i] != 0x80) {
                exitSize[i] = 1;
            }
        }
    }

    if (oldDirec & 1) {
        RealMap[level][x + door][y].d = 1;
        RealMap[level][x + door + 1][y].d = 1;
    }

    if (oldDirec & 2) {
        RealMap[level][x + door][y + roomsize - 1].d = 2;
        RealMap[level][x + door + 1][y + roomsize - 1].d = 2;
    }

    if (oldDirec & 4) {
        RealMap[level][x][y + door].d = 4;
        RealMap[level][x][y + door + 1].d = 4;
    }

    if (oldDirec & 8) {
        RealMap[level][x + roomsize - 1][y + door].d = 8;
        RealMap[level][x + roomsize - 1][y + door + 1].d = 8;
    }
}

int FOOT::Move(int level, int d, std::vector<imoq::Grid<MAP_INFO>>& RealMap, int flag, int)
{
    int i;
    int j;
    int roomsize = 0;
    int loopsize = 0;
    int door = 0;
    int ofs = 0;
    if (exitSize[d] == 0x80) {
        return 0;
    }

    switch (size) {
    case 0:
        door = 1;
        roomsize = 4;
        break;
    case 1:
        door = 3;
        roomsize = 8;
        break;
    case 2:
        door = 7;
        roomsize = 16;
        break;
    }

    switch (exitSize[d]) {
    case 0:

        switch (size) {
        case 0:
            ofs = 0;
            break;
        case 1:
            ofs = 2;
            break;
        case 2:
            ofs = 6;
            break;
        }
        loopsize = 4;
        break;
    case 1:

        switch (size) {
        case 0:
            ofs = -2;
            break;
        case 1:
            ofs = 0;
            break;
        case 2:
            ofs = 4;
            break;
        }
        loopsize = 8;
        break;
    case 2:

        switch (size) {
        case 0:
            ofs = -6;
            break;
        case 1:
            ofs = -4;
            break;
        case 2:
            ofs = 0;
            break;
        }
        loopsize = 16;
        break;
    }

    switch (d) {
    case 0:
        nextX[d] = x + ofs;
        nextY[d] = y - loopsize;
        break;
    case 1:
        nextX[d] = x + ofs;
        nextY[d] = y + roomsize;
        break;
    case 2:
        nextX[d] = x - loopsize;
        nextY[d] = y + ofs;
        break;
    case 3:
        nextX[d] = x + roomsize;
        nextY[d] = y + ofs;
        break;
    }

    if (!RealMap[level].Contains(nextX[d], nextY[d])) {
        return 0;
    }

    for (j = nextY[d]; j < nextY[d] + loopsize; j++) {
        for (i = nextX[d]; i < nextX[d] + loopsize; i++) {
            if (!RealMap[level].Contains(i, j)) {
                return 0;
            }
            if (RealMap[level][i][j].here != noRoom) {
                return 0;
            }
        }
    }

    if (!flag) {
        return 1;
    }

    switch (d) {
    case 0:

        RealMap[level][x + door][y].d = 1;
        RealMap[level][x + door + 1][y].d = 1;
        break;
    case 1:

        RealMap[level][x + door][y + roomsize - 1].d = 2;
        RealMap[level][x + door + 1][y + roomsize - 1].d = 2;
        break;
    case 2:

        RealMap[level][x][y + door].d = 4;
        RealMap[level][x][y + door + 1].d = 4;
        break;
    case 3:

        RealMap[level][x + roomsize - 1][y + door].d = 8;
        RealMap[level][x + roomsize - 1][y + door + 1].d = 8;
        break;
    }

    return 1;
}

unsigned char FOOT::CheckDirection(int level, std::vector<imoq::Grid<MAP_INFO>>& RealMap)
{
    int roomsize = 0;
    int door = 0;
    int d;
    d = 0;

    switch (size) {
    case 0:
        roomsize = 4;
        door = 1;
        break;
    case 1:
        roomsize = 8;
        door = 3;
        break;
    case 2:
        roomsize = 16;
        door = 7;
        break;
    }

    if (y - 1 > 0 && RealMap[level][x + door][y].d) {
        if (RealMap[level][x + door][y - 1].d && RealMap[level][x + door + 1][y - 1].d) {
            RealMap[level][x + door][y].next = RealMap[level][x + door][y - 1].here;
            RealMap[level][x + door + 1][y].next = RealMap[level][x + door][y - 1].here;
            d |= 1;
        }
    }

    if (y + roomsize < RealMap[level].Height() && RealMap[level][x + door][y + roomsize - 1].d) {
        if (RealMap[level][x + door][y + roomsize].d && RealMap[level][x + door + 1][y + roomsize].d) {
            RealMap[level][x + door][y + roomsize - 1].next = RealMap[level][x + door][y + roomsize].here;
            RealMap[level][x + door + 1][y + roomsize - 1].next = RealMap[level][x + door + 1][y + roomsize].here;

            d |= 2;
        }
    }

    if (x - 1 > 0 && RealMap[level][x][y + door].d) {
        if (RealMap[level][x - 1][y + door].d && RealMap[level][x - 1][y + door + 1].d) {
            RealMap[level][x][y + door].next = RealMap[level][x - 1][y + door].here;
            RealMap[level][x][y + door + 1].next = RealMap[level][x - 1][y + door + 1].here;

            d |= 4;
        }
    }

    if (x + roomsize < RealMap[level].Width() && RealMap[level][x + roomsize - 1][y + door].d) {
        if (RealMap[level][x + roomsize][y + door].d && RealMap[level][x + roomsize][y + door + 1].d) {
            RealMap[level][x + roomsize - 1][y + door].next = RealMap[level][x + roomsize][y + door].here;
            RealMap[level][x + roomsize - 1][y + door + 1].next = RealMap[level][x + roomsize][y + door + 1].here;

            d |= 8;
        }
    }
    return d;
}

static inline void SetBgColor(ccSystem* sys, unsigned int color)
{
    sys->bgColor = color & 0xFFFFFF;
    *(ulong*)&sys->db.clear0.rgbaq = *(ulong*)&sys->db.clear1.rgbaq = (ulong)(sys->bgColor | 0x80000000) | ((ulong)0x3F800000 << 32);
}

static inline EDITDUNGEON* FindEditDungeon(int val, int idx)
{
    int i;

    if (worldman->GetFieldType() == 4 && idx == 0) {
        return 0;
    }

    if (val) {
        for (i = 0; i < static_cast<int>(sizeof(EditDungeon) / sizeof(EditDungeon[0])); i++) {
            if (val == EditDungeon[i].evNumber && idx == EditDungeon[i].index) {
                return &EditDungeon[i];
            }
        }
    }

    return 0;
}

// Object slot i, growing the list to reach it
template <class T> static T*& Slot(std::vector<T*>& slots, int i)
{
    if (i >= std::ssize(slots)) {
        slots.resize(i + 1, nullptr);
    }
    return slots[i];
}

template <class T> static void ClearSlots(std::vector<T*>& slots)
{
    for (T* p : slots) {
        delete p;
    }
    slots.clear();
}

static inline void SetMaskLayer(ccMask* m, ccLayer* l)
{
    m->layer = l;
}

static inline void SetKanjiLayer(ccKanji* k, ccLayer* l)
{
    k->layer = l;
}

DUNGEON::DUNGEON(int c)
{
    int i;
    int j;
    int k;

    roomEnterFlag = 1;
    mapHideFlag = 0;
    gimIdx = 0;
    symFlag = 0;
    lockNum = 0;
    lockOff = 0;
    doorAnm = 0;
    lakeFlag = 0;
    isEventArea = worldman->GetEventAreaNumber();
    // Size the per-floor and per-room tables to cover the edit data (event dungeons)
    maxFloor = imoq::kDungeonFloors;
    roomsPerFloor = imoq::kDungeonRoomsPerFloor;
    if (const EDITDUNGEON* layout = FindEditDungeon(worldman->eventAreaNumber, c)) {
        for (i = 0; i < layout->roomnum; ++i) {
            maxFloor = std::max(maxFloor, layout->roomname[i].floor + 1);
            roomsPerFloor = std::max(roomsPerFloor, layout->roomname[i].index + 1);
        }
    }
    if (roomsPerFloor > 0xFFFE) {
        CC_HALT() // layout cells store room indices in 16 bits, with roomsPerFloor as "no room"
        roomsPerFloor = 0xFFFE;
    }

    layoutCells = imoq::kDungeonLayoutCells;
    mapPixels = static_cast<int>(Extent()) / kMapPixelUnits;
    realmap.clear();
    realmap.resize(maxFloor);
    smallmap.clear();
    smallmap.resize(maxFloor);
    for (i = 0; i < maxFloor; ++i) {
        realmap[i].Resize(layoutCells, layoutCells);
        smallmap[i].Resize(mapPixels, mapPixels);
    }
    animIdx.Resize(maxFloor, roomsPerFloor);
    minimap.Resize(maxFloor, roomsPerFloor);
    roomdata.clear();
    roomdata.resize(maxFloor * roomsPerFloor);
    startpos.Resize(maxFloor, 2);
    rotate.Resize(maxFloor, roomsPerFloor);
    pos.Resize(maxFloor, roomsPerFloor);
    room.Resize(maxFloor, roomsPerFloor);
    flag.Resize(maxFloor, roomsPerFloor);
    UpRoom.clear();
    UpRoom.resize(maxFloor, NoRoom());
    DownRoom.clear();
    DownRoom.resize(maxFloor, NoRoom());
    if (isEventArea && worldman->GetFieldType() == 4 && !c) {
        isEventArea = 0;
    }

    clutAnm = 0;
    tree = 0;
    sceVu0FVECTOR amb = { 0.2f, 0.2f, 0.2f, 1.0f };
    level = 0;
    blockObject = 0;
    for (i = 0; i < 3; ++i) {
        water[i] = 0;
    }

    for (i = 0; i < std::ssize(leaf); ++i) {
        leaf[i] = 0;
    }

    directLight = 0;
    roomlight.clear();

    gimPos.clear();

    type = worldman->GetDungeonType();
    if (worldman->texType == 1) {
        ccs = ccStream::GetCCSAdrs(DungeonName2[worldman->GetDungeonType() * 2 + 1]);
    }
    else {
        ccs = ccStream::GetCCSAdrs(DungeonName[worldman->GetDungeonType() * 2 + 1]);
    }

    for (i = 0; i < 64; ++i) {
        clut0[i] = 0;
        clut1[i] = 0;
    }

    if (type == 8 || type == 9) {
        switch (worldman->GetBG()) {
        case 1:
            SetClutList("c1");
            break;
        case 2:
            SetClutList("c2");
            break;
        case 3:
            SetClutList("c3");
            break;
        }
    }
    else {
        switch (type) {
        case 0:
        case 1:
        case 2:
        case 3:
            if (worldman->clutType == 3) {
                SetClutList("c1");
            }

            if (worldman->clutType == 4) {
                SetClutList("c2");
            }
            break;
        }
    }

    ishack = worldman->hackFlag;
    if (saveData->eventFlag[314] & 0x4000000000000000L) {
        ishack = 2;
    }

    code = c;
    center[0] = 0.0f;
    center[1] = 0.0f;
    kanji[0] = ccInitKanji(16, 0);
    kanji[0]->ctrl |= 0x10;
    SetKanjiLayer(kanji[0], fontLayer);
    fog = 0;
    fogParam = dungeonFog;
    fogIndex = 0;
    if (worldman->clutType == 2 && !worldman->texType) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog;
            fogIndex = type;
        }
    }

    if (worldman->clutType == 3 && !worldman->texType) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked_C1;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog_C1;
            fogIndex = type;
        }
    }

    if (worldman->clutType == 4 && !worldman->texType) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked_C2;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog_C2;
            fogIndex = type;
        }
    }

    if (worldman->clutType == 2 && worldman->texType == 1) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked_TEX;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog_TEX;
            fogIndex = type;
        }
    }

    if (worldman->clutType == 3 && worldman->texType == 1) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked_TEX_C1;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog_TEX_C1;
            fogIndex = type;
        }
    }

    if (worldman->clutType == 4 && worldman->texType == 1) {
        if (type == 8 || type == 9) {
            fogParam = dungeonFog_forest;
            fogIndex = worldman->GetBG();
        }
        else if (type >= 4) {
            fogParam = dungeonFog_hacked_TEX_C2;
            fogIndex = type - 4;
        }
        else {
            fogParam = dungeonFog_TEX_C2;
            fogIndex = type;
        }
    }

    int r = fogParam[fogIndex * 9];
    int g = fogParam[fogIndex * 9 + 1];
    int b = fogParam[fogIndex * 9 + 2];
    amb[0] = fogParam[fogIndex * 9 + 6] / 255.0f;
    amb[1] = fogParam[fogIndex * 9 + 7] / 255.0f;
    amb[2] = fogParam[fogIndex * 9 + 8] / 255.0f;
    fog = (b << 16) | (g << 8) | r;
    cc3d->SetFog(fogParam[fogIndex * 9 + 3], fogParam[fogIndex * 9 + 4], 0.0f, fogParam[fogIndex * 9 + 5], fog);
    SetBgColor(ccSys, fog);
    cc3d->SetAmbient(amb);
    worldman->mapLayer = new ccLayer(50, 0);
    worldman->mapLayer->SetFrame(340.0f, 28.0f, 160.0f, 160.0f);
    map1 = new ccMask(50, 5);
    map1->SetDrawLayer(worldman->mapLayer);
    if (worldman->texType == 1) {
        map1->SetTex(DungeonName2[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap01", 1);
    }
    else {
        map1->SetTex(DungeonName[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap01", 1);
    }

    map = new ccMask(2, 0);
    SetMaskLayer(map, worldman->mapLayer);
    if (worldman->texType == 1) {
        map->SetTex(DungeonName2[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap01", 1);
    }
    else {
        map->SetTex(DungeonName[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap01", 1);
    }

    map2 = new ccMask(2, 0);
    SetMaskLayer(map2, worldman->mapLayer);
    if (worldman->texType == 1) {
        map2->SetTex(DungeonName2[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap02", 1);
    }
    else {
        map2->SetTex(DungeonName[worldman->GetDungeonType() * 2 + 1], "TEX_xdsmap02", 1);
    }

    map3 = new ccMask(50, 5);
    SetMaskLayer(map3, worldman->mapLayer);
    map3->SetTex("xallow0", "TEX_xallow0", 1);
    for (i = 0; i < maxFloor; ++i) {
        for (j = 0; j < roomsPerFloor; ++j) {
            animIdx[i][j].info = 0;
            flag[i][j] = 0;
            room[i][j] = 0;
            minimap[i][j].flag = 0;
        }
    }

    for (k = 0; k < maxFloor; ++k) {
        realmap[k].Fill({ 0, static_cast<unsigned short>(NoRoom()), static_cast<unsigned short>(NoRoom()) });
    }

    for (i = 0; i < std::ssize(roomdata); ++i) {
        roomdata[i].floor = maxFloor;
    }

    c = code;
    edit = FindEditDungeon(worldman->eventAreaNumber, c);
    if (edit) {
        for (i = 0; i < edit->roomnum; ++i) {
            memcpy(&roomdata[i], &edit->roomname[i], sizeof(ROOMDATA));
        }
    }

    sceVu0FVECTOR color = { 0.7f, 0.7f, 0.7f, 0.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 0.0f };
    rot[0] = -0.8f;
    rot[1] = 0.0f;
    rot[2] = -0.6f;
    envLight[0] = new ccDistantLight;
    sceVu0CopyVector(envLight[0]->color, color);
    envLight[0]->SetMatrix_RotZYX(rot);
    AddLight(envLight[0]);
    worldman->SetLightDirection(envLight[0]);

    desc.flag = 0x50;
    desc.psm = 0;
    desc.tw = 7;
    desc.th = 7;
    desc.aref = 0x70;
    desc.mipmap = 0;
    desc.pos[0].x = 896;
    desc.pos[0].y = 0;
    ccTexChunk* texc = new ccTexChunk(&nullTexIndex, &nullClutIndex, &desc);
    texChunk = texc;

    worldman->specialRoom = -1;
    BG[0] = 0;
    BG[1] = 0;
    BG[2] = 0;
    BG[3] = 0;
    BG[4] = 0;
    for (i = 0; i < std::ssize(firefly); ++i) {
        firefly[i] = 0;
    }

    if (type == 8) {
        effccs = ccStream::GetCCSAdrs("field_eff");
        switch (worldman->GetBG()) {
        case 0:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l0_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m0_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_l0_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_m0_", 0));
            break;
        case 1:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l1_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m1_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_l1_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_m1_", 0));
            break;
        case 2:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l2_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m2_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_l2_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_m2_", 0));
            break;
        case 3:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l3_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m3_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_l3_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_clo_m3_", 0));
            break;
        }

        BG[0]->SetFogSw(0);
        BG[1]->SetFogSw(0);
        BG[2]->SetFogSw(0);
        BG[3]->SetFogSw(0);
    }

    if (type == 9) {
        effccs = ccStream::GetCCSAdrs("field_eff");
        switch (worldman->GetBG()) {
        case 0:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l0_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m0_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_l0_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_m0_", 0));
            BG[4] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_s0_", 0));
            break;
        case 1:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l1_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m1_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_l1_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_m1_", 0));
            BG[4] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_s1_", 0));
            break;
        case 2:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l2_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m2_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_l2_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_m2_", 0));
            BG[4] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_s2_", 0));
            break;
        case 3:
            BG[0] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_l3_", 0));
            BG[1] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_bac_m3_", 0));
            BG[2] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_l3_", 0));
            BG[3] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_m3_", 0));
            BG[4] = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_ero_s3_", 0));
            break;
        }

        BG[0]->SetFogSw(0);
        BG[1]->SetFogSw(0);
        BG[2]->SetFogSw(0);
        BG[3]->SetFogSw(0);
        BG[4]->SetFogSw(0);
    }

    if (type == 9) {
        objTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_obj", 0);
    }
}

DUNGEON::~DUNGEON()
{
    int i;
    int j;
    ClearSlots(fire);
    for (i = 0; i < std::ssize(leaf); i++) {
        delete leaf[i];
    }

    delete tree;

    delete clutAnm;

    delete texChunk;

    delete kanji[0];

    for (i = 0; i < std::ssize(water); i++) {
        delete water[i];
    }
    for (i = 0; i < std::ssize(BG); i++) {
        delete BG[i];
    }

    delete blockObject;
    blockObject = 0;

    ClearSlots(door);

    if (directLight) {
        cc3d->lightGrp.DelGrp(directLight);
    }
    for (i = 0; i < maxFloor; i++) {
        for (j = 0; j < room.Height(); j++) {
            delete room[i][j];
        }
    }

    for (i = 0; i < std::ssize(firefly); i++) {
        delete firefly[i];
    }

    cc3d->DelLightGrp(envLight[0]);
    delete envLight[0];

    delete map;
    delete map1;
    delete map2;
    delete map3;
    delete worldman->mapLayer;
    worldman->mapLayer = 0;

    ClearSlots(object);
    ClearSlots(anmobj);
    ClearSlots(anmobj2);

    for (i = 0; i < std::ssize(roomlight); i++) {
        delete roomlight[i];
    }
}

void DUNGEON::MakeRoom(int idx, FOOT* foot, ROOM_INFO* info, int num)
{
    int k;
    int r;
    int exit;
    unsigned char direc;
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR circlePos;
    ccCoord* coord;

    ccSubstSearchResult result;
    ccSubstSearchResult result2;
    ccSubstSearchResult result3;
    ccSubstSearchResult result4;
    const char* symroom[10] = { "ANM_sd1m0n90", "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd1m0n90",
                                "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd4m0n80", "ANM_sd4m0n80" };
    char name[128];

    direc = foot->CheckDirection(level, realmap);

    if (idx == UpRoom[level]) {
        direc |= 16;
    }
    if (idx == DownRoom[level]) {
        direc |= 32;
    }

    for (k = 0; k < num; k++) {
        if (direc == info[k].exit) {
            r = fieldrand(info[k].num);
            room[level][idx] = new ccAnm;

            exit = 0;
            if (direc & 1) {
                exit++;
            }
            if (direc & 2) {
                exit++;
            }
            if (direc & 4) {
                exit++;
            }
            if (direc & 8) {
                exit++;
            }
            if (!(direc & 16) && !(direc & 32)) {
                if (type != 8 && type != 9) {
                    if (exit == 1 && foot->size == 1 && level == worldman->dungeonLevelNum - 1 && !symFlag) {
                        room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(symroom[type], 0), 0);
                        symFlag = 1;
                        symFloor = level;
                        symBlock = idx;
                    }
                    else {
                        room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info[k].roomobj[r], 0), 0);
                    }
                }
                else if (exit == 1 && foot->size == 1 && !lakeFlag) {
                    room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(symroom[type], 0), 0);
                    lakeFlag = 1;
                    symFloor = level;
                    symBlock = idx;
                }
                else {
                    room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info[k].roomobj[r], 0), 0);
                }
            }
            else {
                room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info[k].roomobj[r], 0), 0);
            }

            room[level][idx]->AnimateForward();

            animIdx[level][idx].k = k;
            animIdx[level][idx].r = r;
            animIdx[level][idx].size = foot->size;
            animIdx[level][idx].info = info;

            rotate[level][idx] = info[k].r;
            pos[level][idx][0] = foot->pos[0];
            pos[level][idx][1] = foot->pos[1];
            rot[2] = rotate[level][idx];
            p[0] = pos[level][idx][0];
            p[1] = pos[level][idx][1];
            room[level][idx]->SetMatrix_PosRotZYX(p, rot);

            minimap[level][idx].size = foot->size;
            minimap[level][idx].direc = 128;

            if (direc & 32) {
                minimap[level][idx].direc = 4;
            }
            else if (direc & 16) {
                minimap[level][idx].direc = 3;
            }
            else if (exit == 2 && (direc & 1) && (direc & 2)) {
                minimap[level][idx].direc = 5;
            }
            else if (exit == 2 && (direc & 4) && (direc & 8)) {
                minimap[level][idx].direc = 5;
            }
            else {
                if (exit == 2) {
                    minimap[level][idx].direc = 6;
                }
                else if (exit == 3) {
                    minimap[level][idx].direc = 0;
                }
                else if (exit == 4) {
                    minimap[level][idx].direc = 1;
                }
                else if (exit == 1) {
                    if (minimap[level][idx].direc == 128) {
                        minimap[level][idx].direc = 2;
                    }
                }
            }

            if (direc & 16) {
                if (type != 8 && type != 9) {
                    imoq::CopyText(name, "OBJ_0ppp");

                    coord = static_cast<ccObj*>(room[level][idx]->GetSubstAdrsF(name, false));
                    coord->UpdateLWMatrix();
                    coord->GetWorldPos(circlePos);

                    sceVu0CopyVector(startpos[level][0], circlePos);

                    if (rotate[level][idx] == 0.0f) {
                        startpos[level][0][3] = 3.1415927f;
                    }
                    if (rotate[level][idx] == 3.1415927f) {
                        startpos[level][0][3] = 0.0f;
                    }
                    if (rotate[level][idx] == 1.5707964f) {
                        startpos[level][0][3] = -1.5707964f;
                    }
                    if (rotate[level][idx] == -1.5707964f) {
                        startpos[level][0][3] = 1.5707964f;
                    }
                }
                else {
                    sceVu0CopyVector(startpos[0][0], p);
                    if (worldman->GetFieldType() == 4 && code == 0) {
                        if (level == 0 && idx == 0) {
                            if (rotate[level][idx] == 0.0f) {
                                startpos[level][0][3] = 3.1415927f;
                            }
                            if (rotate[level][idx] == 3.1415927f) {
                                startpos[level][0][3] = 0.0f;
                            }
                            if (rotate[level][idx] == 1.5707964f) {
                                startpos[level][0][3] = -1.5707964f;
                            }
                            if (rotate[level][idx] == -1.5707964f) {
                                startpos[level][0][3] = 1.5707964f;
                            }
                        }
                    }
                }
            }
            if (direc & 32) {
                imoq::CopyText(name, "OBJ_0ppp");

                coord = static_cast<ccObj*>(room[level][idx]->GetSubstAdrsF(name, false));
                coord->UpdateLWMatrix();
                coord->GetWorldPos(circlePos);

                sceVu0CopyVector(startpos[level][1], circlePos);

                if (rotate[level][idx] == 0.0f) {
                    startpos[level][1][3] = 3.1415927f;
                }
                if (rotate[level][idx] == 3.1415927f) {
                    startpos[level][1][3] = 0.0f;
                }
                if (rotate[level][idx] == 1.5707964f) {
                    startpos[level][1][3] = -1.5707964f;
                }
                if (rotate[level][idx] == -1.5707964f) {
                    startpos[level][1][3] = 1.5707964f;
                }
            }

            SetAllGim(idx);

            DeleteRoom(level, idx);
            return;
        }
    }
}

void DUNGEON::SetAllGim(int idx)
{
    int i;

    sceVu0FVECTOR circlePos;
    sceVu0FVECTOR tmp;
    sceVu0FVECTOR tmp2;
    sceVu0FVECTOR dirc;
    sceVu0FMATRIX m;
    ccCoord* coord;
    ccSubstSearchResult result;
    ccSubstSearchResult result2;
    ccSubstSearchResult result3;
    ccSubstSearchResult result4;
    sceVu0FVECTOR ofs;

    result.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ppi*", &result);
    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);

        tmp[0] = 0.0f;
        tmp[1] = -150.0f;
        tmp[2] = 0.0f;
        tmp[3] = 1.0f;

        sceVu0ApplyMatrix(tmp, coord->lwMatrix, tmp);
        sceVu0SubVector(tmp2, tmp, circlePos);

        dirc[0] = 0.0f;
        dirc[1] = 0.0f;
        dirc[2] = atan2(tmp2[0], -1.0f * tmp2[1]);

        dirc[3] = 0.0f;

        if (CheckEntryItemBox(level, idx) == 1) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 0);
        }
    }

    result2.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ppm*", &result2);
    for (i = 0; i < std::ssize(result2.entries); i++) {
        coord = (ccCoord*)result2.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);

        tmp[0] = 0.0f;
        tmp[1] = -150.0f;
        tmp[2] = 0.0f;
        tmp[3] = 1.0f;

        sceVu0ApplyMatrix(tmp, coord->lwMatrix, tmp);
        sceVu0SubVector(tmp2, tmp, circlePos);

        dirc[0] = 0.0f;
        dirc[1] = 0.0f;
        dirc[2] = atan2f(tmp2[0], tmp2[1]);
        dirc[2] = atan2f(tmp[0], tmp[1]);

        dirc[3] = 0.0f;

        if (CheckEntryCircle(level, idx) == 1) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 1);
        }
    }

    result3.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ppg", &result3);
    for (i = 0; i < std::ssize(result3.entries); i++) {
        coord = (ccCoord*)result3.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        StoreGimmickPosition(this, circlePos, dirc, idx, 2);
    }

    result3.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_o_fountain_l0_", &result3);
    for (i = 0; i < std::ssize(result3.entries); i++) {
        coord = (ccCoord*)result3.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        StoreGimmickPosition(this, circlePos, dirc, idx, 2);
    }

    result4.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ps0*", &result4);
    for (i = 0; i < std::ssize(result4.entries); i++) {
        ofs[0] = 0.0f;
        ofs[1] = -400.0f;
        ofs[2] = 0.0f;
        ofs[3] = 0.0f;

        coord = (ccCoord*)result4.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);
        sceVu0ApplyMatrix(ofs, coord->lwMatrix, ofs);
        sceVu0AddVector(circlePos, ofs, circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        if (fieldrand(100) > 30) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 3);
        }
    }

    result4.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ps1*", &result4);
    for (i = 0; i < std::ssize(result4.entries); i++) {
        ofs[0] = -200.0f;
        ofs[1] = -100.0f;
        ofs[2] = 150.0f;
        ofs[3] = 0.0f;

        coord = (ccCoord*)result4.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);
        sceVu0ApplyMatrix(ofs, coord->lwMatrix, ofs);
        sceVu0AddVector(circlePos, ofs, circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        if (fieldrand(100) > 30) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 4);
        }
    }

    result4.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ps2*", &result4);
    for (i = 0; i < std::ssize(result4.entries); i++) {
        ofs[0] = 0.0f;
        ofs[1] = 0.0f;
        ofs[2] = 150.0f;
        ofs[3] = 0.0f;

        coord = (ccCoord*)result4.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);
        sceVu0ApplyMatrix(ofs, coord->lwMatrix, ofs);
        sceVu0AddVector(circlePos, ofs, circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        if (fieldrand(100) > 30) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 5);
        }
    }

    result4.entries.clear();
    room[level][idx]->GetSubstAdrs("OBJ_0ps3*", &result4);
    for (i = 0; i < std::ssize(result4.entries); i++) {
        ofs[0] = 0.0f;
        ofs[1] = -150.0f;
        ofs[2] = 0.0f;
        ofs[3] = 0.0f;

        coord = (ccCoord*)result4.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(circlePos);
        sceVu0ApplyMatrix(ofs, coord->lwMatrix, ofs);
        sceVu0AddVector(circlePos, ofs, circlePos);

        sceVu0CopyMatrix(m, coord->lwMatrix);
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        MatrixZDirection(dirc, m);

        if (fieldrand(100) > 30) {
            StoreGimmickPosition(this, circlePos, dirc, idx, 6);
        }
    }
}

void DUNGEON::MakeRoom(ROOMDATA* roomdata, ROOM_INFO* info, int num)
{
    int k;
    int r;
    int exit;
    int idx;
    int roomsize = 0;
    int ret;
    unsigned char direc;
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR circlePos;
    sceVu0FVECTOR rpos;
    char name[128];
    float blocksize = kCellUnits;
    ccSubstSearchResult result3;

    const char* symroom[10] = { "ANM_sd1m0n90", "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd1m0n90",
                                "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd4m0n80", "ANM_sd4m0n80" };

    if (roomdata->floor != level) {
        return;
    }

    idx = roomdata->GetIndex();
    if (idx >= roomsPerFloor) {
        // Deliberate trap
        CC_HALT()
    }

    ret = EventRoomType(edit, level, idx);
    if (ret == 0) {
        switch (roomdata->size) {
        case 0:
            roomsize = 4;
            break;
        case 1:
            roomsize = 8;
            break;
        case 2:
            roomsize = 16;
            break;
        }
    }
    else {
        roomsize = 16;
    }

    rpos[0] = blocksize * (roomdata->x + roomsize / 2);
    rpos[1] = blocksize * (roomdata->y + roomsize / 2);

    // Never read
    rpos[2] = 0.0f;
    direc = roomdata->dirc;
    for (k = 0; k < num; k++) {
        if (direc == info[k].exit) {
            r = roomdata->type;
            if (r >= 6) {
                r = 0;
            }

            room[level][idx] = new ccAnm;
            if (roomdata->type >= 12) {
                switch (roomdata->type) {
                case 12:
                case 13:
                    r = 0;
                    room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info[k].roomobj[0], 0), 0);
                    break;
                case 14:
                    room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(symroom[type], 0), 0);
                    symFlag = 1;
                    symFloor = level;
                    symBlock = idx;
                    break;
                case 16:
                case 17:
                case 18:
                case 19:
                case 20:
                case 21:
                case 22:
                case 23:
                case 24:
                case 34:
                    pos[level][idx][0] = rpos[0];
                    pos[level][idx][1] = rpos[1];
                    DeleteRoom(level, idx);
                    return;
                case 25:
                    if (worldman->eventAreaNumber == 23) {
                        spccs = ccStream::GetCCSAdrs("se1_3");
                        room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_3_1a", 0), 0);
                    }
                    else if (worldman->eventAreaNumber == 25) {
                        spccs = ccStream::GetCCSAdrs("se1_4");
                        room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_4_1a", 0), 0);
                    }
                    break;
                case 28:
                    spccs = ccStream::GetCCSAdrs("se1_4");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_4_1a", 0), 0);
                    break;
                case 26:
                    spccs = ccStream::GetCCSAdrs("se1_7_2");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_7sh2a", 0), 0);
                    break;
                case 35:
                    spccs = ccStream::GetCCSAdrs("se3_5_2");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_5_2a", 0), 0);
                    break;
                case 29:
                    spccs = ccStream::GetCCSAdrs("se2_2");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se2_2_1a", 0), 0);
                    break;
                case 30:
                    spccs = ccStream::GetCCSAdrs("se3_1");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_1_1a", 0), 0);
                    break;
                case 31:
                    spccs = ccStream::GetCCSAdrs("se3_3");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_3_1a", 0), 0);
                    break;
                case 32:
                    spccs = ccStream::GetCCSAdrs("se4_2");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_2_1a", 0), 0);
                    break;
                case 33:
                    spccs = ccStream::GetCCSAdrs("se4_6");
                    room[level][idx]->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_6_1a", 0), 0);
                    break;
                default:
                    r = 0;
                    break;
                }
            }
            else {
                room[level][idx]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info[k].roomobj[r], 0), 0);
            }

            room[level][idx]->AnimateForward();
            animIdx[level][idx].k = k;
            animIdx[level][idx].r = r;
            animIdx[level][idx].size = roomdata->size;
            animIdx[level][idx].info = info;
            rotate[level][idx] = info[k].r;
            pos[level][idx][0] = rpos[0];
            pos[level][idx][1] = rpos[1];
            rot[2] = rotate[level][idx];
            p[0] = pos[level][idx][0];
            p[1] = pos[level][idx][1];
            room[level][idx]->SetMatrix_PosRotZYX(p, rot);
            exit = 0;
            if (direc & 1) {
                exit++;
            }

            if (direc & 2) {
                exit++;
            }

            if (direc & 4) {
                exit++;
            }

            if (direc & 8) {
                exit++;
            }

            minimap[level][idx].size = roomdata->size;
            minimap[level][idx].direc = 128;
            if (direc & 32) {
                minimap[level][idx].direc = 4;
            }
            else if (direc & 16) {
                minimap[level][idx].direc = 3;
            }
            else if (exit == 2 && (direc & 1) && (direc & 2)) {
                minimap[level][idx].direc = 5;
            }
            else if (exit == 2 && (direc & 4) && (direc & 8)) {
                minimap[level][idx].direc = 5;
            }
            else {
                if (exit == 2) {
                    minimap[level][idx].direc = 6;
                }
                else if (exit == 3) {
                    minimap[level][idx].direc = 0;
                }
                else if (exit == 4) {
                    minimap[level][idx].direc = 1;
                }
                else if (exit == 1) {
                    if (minimap[level][idx].direc == 128) {
                        minimap[level][idx].direc = 2;
                    }
                }
            }

            minimap[level][idx].flag = 0;
            if (direc & 16) {
                if (type != 8 && type != 9) {
                    imoq::CopyText(name, "OBJ_0ppp");
                    ccCoord* coord = static_cast<ccObj*>(room[level][idx]->GetSubstAdrsF(name, false));
                    coord->UpdateLWMatrix();
                    coord->GetWorldPos(circlePos);
                    sceVu0CopyVector(startpos[level][0], circlePos);
                    if (rotate[level][idx] == 0.0f) {
                        startpos[level][0][3] = 3.1415927f;
                    }

                    if (rotate[level][idx] == 3.1415927f) {
                        startpos[level][0][3] = 0.0f;
                    }

                    if (rotate[level][idx] == 1.5707964f) {
                        startpos[level][0][3] = -1.5707964f;
                    }

                    if (rotate[level][idx] == -1.5707964f) {
                        startpos[level][0][3] = 1.5707964f;
                    }
                }
            }

            if (direc & 32) {
                imoq::CopyText(name, "OBJ_0ppp");
                ccCoord* coord = static_cast<ccObj*>(room[level][idx]->GetSubstAdrsF(name, false));
                coord->UpdateLWMatrix();
                coord->GetWorldPos(circlePos);
                sceVu0CopyVector(startpos[level][1], circlePos);
                if (rotate[level][idx] == 0.0f) {
                    startpos[level][1][3] = 3.1415927f;
                }

                if (rotate[level][idx] == 3.1415927f) {
                    startpos[level][1][3] = 0.0f;
                }

                if (rotate[level][idx] == 1.5707964f) {
                    startpos[level][1][3] = -1.5707964f;
                }

                if (rotate[level][idx] == -1.5707964f) {
                    startpos[level][1][3] = 1.5707964f;
                }
            }

            SetAllGim(idx);
            DeleteRoom(level, idx);
            return;
        }
    }
}

void DUNGEON::MakeRealMap()
{
    int i;
    int j;
    int k;
    int door = 0;
    int roomsize = 0;
    for (i = 0; i < std::ssize(roomdata); i++) {
        if (roomdata[i].floor == level) {
            switch (roomdata[i].size) {
            case 0:
                door = 1;
                roomsize = 4;
                break;
            case 1:
                door = 3;
                roomsize = 8;
                break;
            case 2:
                door = 7;
                roomsize = 16;
                break;
            }

            for (j = 0; j < roomsize; j++) {
                for (k = 0; k < roomsize; k++) {
                    realmap[level][j + roomdata[i].x][k + roomdata[i].y].here = roomdata[i].index;
                }
            }
            if (roomdata[i].dirc & 1) {
                realmap[level][roomdata[i].x + door][roomdata[i].y].d = 1;
                realmap[level][roomdata[i].x + door + 1][roomdata[i].y].d = 1;
                realmap[level][roomdata[i].x + door][roomdata[i].y].next = roomdata[i].next0;
                realmap[level][roomdata[i].x + door + 1][roomdata[i].y].next = roomdata[i].next0;
            }

            if (roomdata[i].dirc & 2) {
                realmap[level][roomdata[i].x + door][roomdata[i].y + roomsize - 1].d = 2;
                realmap[level][roomdata[i].x + door + 1][roomdata[i].y + roomsize - 1].d = 2;
                realmap[level][roomdata[i].x + door][roomdata[i].y + roomsize - 1].next = roomdata[i].next1;
                realmap[level][roomdata[i].x + door + 1][roomdata[i].y + roomsize - 1].next = roomdata[i].next1;
            }

            if (roomdata[i].dirc & 4) {
                realmap[level][roomdata[i].x][roomdata[i].y + door].d = 4;
                realmap[level][roomdata[i].x][roomdata[i].y + door + 1].d = 4;
                realmap[level][roomdata[i].x][roomdata[i].y + door].next = roomdata[i].next2;
                realmap[level][roomdata[i].x][roomdata[i].y + door + 1].next = roomdata[i].next2;
            }

            if (roomdata[i].dirc & 8) {
                realmap[level][roomdata[i].x + roomsize - 1][roomdata[i].y + door].d = 8;
                realmap[level][roomdata[i].x + roomsize - 1][roomdata[i].y + door + 1].d = 8;
                realmap[level][roomdata[i].x + roomsize - 1][roomdata[i].y + door].next = roomdata[i].next3;
                realmap[level][roomdata[i].x + roomsize - 1][roomdata[i].y + door + 1].next = roomdata[i].next3;
            }
        }
    }
}

void DUNGEON::SetIDOL()
{
    int i;
    ccEntryParam param;
    float rot;
    ROOMDATA* roomdata;
    int id;

    for (;;) {
        i = TakeGimmickPosition(this, 2);
        if (i == -1) {
            break;
        }

        param = {};
        sceVu0CopyVector(param.pos, gimPos[i].pos);
        param.type = 1;
        if (worldman->timeSym == 1 && type != 8 && type != 9) {
            param.id = 44;
        }
        else if (lakeFlag == 1) {
            param.id = 20;
        }
        else {
            switch (worldman->GetFieldAttrb()) {
            case 0:
                param.id = 42;
                break;
            case 1:
                param.id = 38;
                break;
            case 2:
                param.id = 39;
                break;
            case 3:
                param.id = 40;
                break;
            case 4:
                param.id = 41;
                break;
            case 5:
                param.id = 43;
                break;
            }
        }

        param.area = 2;
        param.floor = gimPos[i].floor;
        param.block = gimPos[i].room;
        param.land = 0;
        rot = rotate[param.floor][param.block];
        ccRotate(rot, 3.14f);
        param.dirc[2] = rot;
        param.entRoot = -1;
        param.areaNum = game->dungeon;
        if (isEventArea) {
            param.entRoot = 0;
            param.param[0] = gimIdx;
            roomdata = FindEditRoom(edit, gimPos[i].floor, gimPos[i].room);
            if (roomdata->itemID) {
                param.param[1] = ItemCodeFromEditID(roomdata->itemID, id);
            }

            gimIdx++;
        }

        g_entCtrl->entryObject(&param);
    }
}

void DUNGEON::SetItemBox()
{
    int i;
    int idx;
    int cnt;
    ccEntryParam param;
    sceVu0FVECTOR dmy;

    int paramTbl[53] = { 6, 1, 0, 0, 17, 0, 19, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                         6, 6, 6, 6, 6,  6, 6,  6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6 };
    BLOCKOBJECT_INFO info;

    DeleteRoom(0, 0);
    paramTbl[5] = worldman->GetFood();
    for (;;) {
        i = TakeGimmickPosition(this, 0);
        if (i == -1) {
            break;
        }

        param = {};
        sceVu0CopyVector(param.pos, gimPos[i].pos);
        sceVu0CopyVector(param.dirc, gimPos[i].dirc);
        param.type = 1;
        cnt = fieldrand(100);
        param.id = 0;
        if (cnt < 10) {
            if (type == 8 || type == 9) {
                param.id = worldman->GetFood();
            }
            else {
                param.id = 22;
            }
        }
        else if (cnt < 30) {
            param.id = worldman->GetFood();
        }

        param.area = 2;
        param.floor = gimPos[i].floor;
        param.block = gimPos[i].room;
        param.entRoot = -1;
        param.areaNum = game->dungeon;
        SetRoom(gimPos[i].floor, gimPos[i].room);
        g_entCtrl->entryObject(&param);
        DeleteRoom(gimPos[i].floor, gimPos[i].room);
    }

    if (isEventArea && edit) {
        for (i = 0; i < edit->gimnum; i++) {
            param = {};
            dmy[0] = edit->gimname[i].x;
            dmy[1] = edit->gimname[i].y;
            dmy[2] = 0.0f;

            // Retail bug: dmy[3] is unset on the first pass
            sceVu0CopyVector(param.pos, dmy);
            param.type = 1;
            param.area = 2;
            param.floor = edit->gimname[i].floor;
            param.block = edit->gimname[i].index;
            param.entRoot = 0;
            param.areaNum = game->GetDungeon();
            dmy[3] = 0.0f;
            dmy[2] = 0.0f;
            dmy[1] = 0.0f;
            dmy[0] = 0.0f;
            switch (edit->gimname[i].direc) {
            case 0:
                dmy[2] = 0.0f;
                break;
            case 1:
                dmy[2] = 3.1415927f;
                break;
            case 2:
                dmy[2] = 1.5707964f;
                break;
            case 3:
                dmy[2] = -1.5707964f;
                break;
            }

            sceVu0CopyVector(param.dirc, dmy);
            switch (EventRoomType(edit, param.floor, param.block)) {
            case 16:
            case 17:
            case 18:
            case 19:
            case 20:
            case 21:
            case 22:
            case 23:
            case 24:
            case 34:
                break;
            default:
                SetRoom(param.floor, param.block);
                break;
            }

            switch (edit->gimname[i].type) {
            case 0:
                dmy[0] = edit->gimname[i].x;
                dmy[1] = edit->gimname[i].y;
                dmy[2] = 250.0f;
                sceVu0CopyVector(param.pos, dmy);
                param.id = 0;
                switch (edit->gimname[i].kind) {
                case 0:
                    param.id = 0;
                    break;
                case 1:
                    param.id = 2;
                    break;
                case 2:
                    param.id = 4;
                    break;
                }

                if (edit->gimname[i].flag) {
                    int c0;
                    int c1;
                    int c2;
                    int type;

                    c0 = edit->gimname[i].flag & 0xFF;
                    c0 -= c0 % 100;
                    c0 = c0 / 100 + '0';
                    c1 = edit->gimname[i].flag & 0xFF;
                    c1 -= c1 % 10;
                    c1 = c1 / 10 + '0';
                    c2 = edit->gimname[i].flag & 0xFF;
                    c2 = ToDigit(c2 % 10);
                    type = edit->gimname[i].flag >> 16;
                    param.param[1] = ccGetItemEditCode((type << 24) | (c0 << 16) | (c1 << 8) | c2);
                }

                param.param[0] = gimIdx;
                gimIdx++;
                g_entCtrl->entryObject(&param);
                break;
            case 3:
                if (edit->gimname[i].kind < 7 || edit->gimname[i].kind >= 27) {
                    param.id = paramTbl[edit->gimname[i].kind];
                    if (param.id == 19) {
                        GetBanRoom(&info);
                        if (info.lvl == -1) {
                            GetNearDoorPosition(param.pos, param.pos, param.floor, param.block);
                            param.param[0] = gimIdx;
                            gimIdx++;
                            if (CheckBossEffect() == 1) {
                                g_entCtrl->entryObject(&param);
                            }
                        }
                    }
                    else {
                        if (edit->gimname[i].kind >= 27) {
                            param.param[1] = (edit->gimname[i].kind - 27) | 0xF0000;
                        }

                        if (edit->gimname[i].kind == 0) {
                            param.param[1] = 0;
                        }

                        param.param[0] = gimIdx;
                        gimIdx++;
                        g_entCtrl->entryObject(&param);
                    }
                }
                break;
            }

            idx = EventRoomType(edit, param.floor, param.block);
            if (idx != 34 && idx != 24 && idx != 23 && idx != 22 && idx != 21 && idx != 20 && idx != 19 && idx != 18 && idx != 17 && idx != 16) {
                DeleteRoom(param.floor, param.block);
            }
        }
    }

    if (!worldman->dungeonback) {
        SetRoom(0, 0);
    }
    else {
        DeleteRoom(0, worldman->lastRoom);
        SetRoom(0, worldman->lastRoom);
    }

    worldman->dungeonback = 0;
}

void DUNGEON::SetMagicCircle()
{
    int i;
    ccEntryParam param;
    sceVu0FVECTOR dmy;

    for (;;) {
        i = TakeGimmickPosition(this, 1);
        if (i == -1) {
            break;
        }

        param = {};
        sceVu0CopyVector(param.pos, gimPos[i].pos);
        param.pos[2] = 0.0f;

        param.type = 1;
        param.id = 15;
        param.area = 2;
        param.floor = gimPos[i].floor;
        param.block = gimPos[i].room;
        param.entRoot = -1;
        param.areaNum = game->GetDungeon();

        g_entCtrl->entryObject(&param);
    }

    if (isEventArea && edit) {
        for (i = 0; i < edit->gimnum; i++) {
            if (edit->gimname[i].type == 1) {
                param = {};

                dmy[0] = edit->gimname[i].x;
                dmy[1] = edit->gimname[i].y;
                dmy[2] = 0.0f;
                // Retail bug: dmy[3] is never set
                sceVu0CopyVector(param.pos, dmy);

                param.type = 1;
                param.id = 15;
                param.area = 2;
                param.floor = edit->gimname[i].floor;
                param.block = edit->gimname[i].index;
                param.entRoot = -1;
                param.areaNum = game->GetDungeon();

                param.param[0] = gimIdx;
                gimIdx++;

                g_entCtrl->entryObject(&param);
            }
        }
    }

    if (type == 8 || type == 9) {
        for (;;) {
            i = TakeGimmickPosition(this, 3);
            if (i == -1) {
                break;
            }
            param = {};
            sceVu0CopyVector(param.pos, gimPos[i].pos);

            param.type = 1;
            param.id = 18;
            param.area = 2;
            param.floor = gimPos[i].floor;
            param.block = gimPos[i].room;
            param.entRoot = -1;
            param.areaNum = game->GetDungeon();
            param.land = 0;
            g_entCtrl->entryObject(&param);
        }
        for (;;) {
            i = TakeGimmickPosition(this, 4);
            if (i == -1) {
                break;
            }
            param = {};
            sceVu0CopyVector(param.pos, gimPos[i].pos);

            param.type = 1;
            param.id = 18;
            param.area = 2;
            param.floor = gimPos[i].floor;
            param.block = gimPos[i].room;
            param.entRoot = -1;
            param.areaNum = game->GetDungeon();
            param.land = 0;
            g_entCtrl->entryObject(&param);
        }
        for (;;) {
            i = TakeGimmickPosition(this, 5);
            if (i == -1) {
                break;
            }
            param = {};
            sceVu0CopyVector(param.pos, gimPos[i].pos);

            param.type = 1;
            param.id = 18;
            param.area = 2;
            param.floor = gimPos[i].floor;
            param.block = gimPos[i].room;
            param.entRoot = -1;
            param.areaNum = game->GetDungeon();
            param.land = 0;
            g_entCtrl->entryObject(&param);
        }
        for (;;) {
            i = TakeGimmickPosition(this, 6);
            if (i == -1) {
                break;
            }
            param = {};
            sceVu0CopyVector(param.pos, gimPos[i].pos);

            param.type = 1;
            param.id = 18;
            param.area = 2;
            param.floor = gimPos[i].floor;
            param.block = gimPos[i].room;
            param.entRoot = -1;
            param.areaNum = game->GetDungeon();
            param.land = 0;
            g_entCtrl->entryObject(&param);
        }
    }
}

void DUNGEON::EntryBreakObjectMain(const char* name, int gimID)
{
    int i;
    ccCoord* coord;
    sceVu0FVECTOR entryPos;

    ccSubstSearchResult result;
    int idx;
    ccEntryParam param;
    int breakID[4];
    idx = game->GetBlock();

    result.entries.clear();

    switch (type) {
    case 0:
    case 4:
        breakID[0] = 8;
        breakID[1] = 10;
        breakID[2] = 7;
        breakID[3] = 12;
        break;
    case 1:
    case 5:
        breakID[0] = 8;
        breakID[1] = 9;
        breakID[2] = 7;
        breakID[3] = 12;
        break;
    case 2:
    case 6:
        breakID[0] = 10;
        breakID[1] = 9;
        breakID[2] = 11;
        breakID[3] = 12;
        break;
    case 3:
    case 7:
        breakID[0] = 13;
        breakID[1] = 14;
        breakID[2] = 11;
        breakID[3] = 12;
        break;
    }

    room[level][idx]->GetSubstAdrs(name, &result);

    // Never read

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        coord->UpdateLWMatrix();
        coord->GetWorldPos(entryPos);

        param = {};
        sceVu0CopyVector(param.pos, entryPos);
        param.type = 1;
        param.id = breakID[fieldrand(4)];

        if (gimID) {
            param.id = gimID;
        }

        param.area = 2;
        param.floor = level;
        param.block = idx;
        param.entRoot = 2;
        param.areaNum = game->dungeon;
        param.land = 0;
        g_entCtrl->entryObject(&param);
    }
}

void DUNGEON::EntryBreakObject()
{
    int i;
    ROOMDATA* roomdata;
    int objType[4] = {};

    if (type == 8 || type == 9) {
        return;
    }

    if (game->field == 14) {
        return;
    }
    if (edit) {
        roomdata = edit->roomname;
        for (i = 0; i < edit->roomnum; i++) {
            if (roomdata[i].eventFlag) {
                if (level == roomdata[i].floor && roomdata[i].index == game->GetBlock()) {
                    return;
                }
            }
        }
    }

    switch (type) {
    case 0:
    case 4:
        objType[0] = 8;
        objType[1] = 10;
        objType[2] = 7;
        objType[3] = 12;
        break;
    case 1:
    case 5:
        objType[0] = 8;
        objType[1] = 9;
        objType[2] = 7;
        objType[3] = 12;
        break;
    case 2:
    case 6:
        objType[0] = 10;
        objType[1] = 9;
        objType[2] = 11;
        objType[3] = 12;
        break;
    case 3:
    case 7:
        objType[0] = 13;
        objType[1] = 14;
        objType[2] = 11;
        objType[3] = 12;
        break;
    }

    EntryBreakObjectMain("OBJ_0pr2*", 0);
    EntryBreakObjectMain("OBJ_0pr4*", objType[0]);
    EntryBreakObjectMain("OBJ_0pr5*", objType[1]);
    EntryBreakObjectMain("OBJ_0pr6*", objType[2]);
    EntryBreakObjectMain("OBJ_0pr7*", objType[3]);
}

void DUNGEON::MakeFloor()
{
    int i;
    int j;
    int k;
    int roomNum = 0;
    int result;
    int d;
    int flag = 1;

    if (isEventArea) {
        UpRoom[level] = 0;
        if (level != maxFloor - 1) {
            for (i = 0; i < std::ssize(roomdata); i++) {
                if (roomdata[i].floor == level && (roomdata[i].dirc & 32)) {
                    DownRoom[level] = roomdata[i].index;
                }
            }
        }

        int rn = edit->roomnum;
        for (i = 0; i < rn; i++) {
            switch (type) {
            case 0:
            case 4:
                if (roomdata[i].size == 0) {
                    MakeRoom(&roomdata[i], sroom_infoE0, 23);
                }

                if (roomdata[i].size == 1) {
                    MakeRoom(&roomdata[i], mroom_infoE0, 23);
                }

                if (roomdata[i].size == 2) {
                    MakeRoom(&roomdata[i], lroom_infoE0, 23);
                }
                break;
            case 1:
            case 5:
                if (roomdata[i].size == 0) {
                    MakeRoom(&roomdata[i], sroom_infoE1, 23);
                }

                if (roomdata[i].size == 1) {
                    MakeRoom(&roomdata[i], mroom_infoE1, 23);
                }

                if (roomdata[i].size == 2) {
                    MakeRoom(&roomdata[i], lroom_infoE1, 23);
                }
                break;
            case 2:
            case 6:
                if (roomdata[i].size == 0) {
                    MakeRoom(&roomdata[i], sroom_infoE2, 23);
                }

                if (roomdata[i].size == 1) {
                    MakeRoom(&roomdata[i], mroom_infoE2, 23);
                }

                if (roomdata[i].size == 2) {
                    MakeRoom(&roomdata[i], lroom_infoE2, 23);
                }
                break;
            case 3:
            case 7:
                if (roomdata[i].size == 0) {
                    MakeRoom(&roomdata[i], sroom_infoE4, 23);
                }

                if (roomdata[i].size == 1) {
                    MakeRoom(&roomdata[i], mroom_infoE4, 23);
                }

                if (roomdata[i].size == 2) {
                    MakeRoom(&roomdata[i], lroom_infoE4, 23);
                }
                break;
            }
        }

        return;
    }

    unsigned char direc[4] = { 1, 2, 4, 8 };
    unsigned char rDirec[4] = { 2, 1, 8, 4 };
    std::vector<FOOT*> foot(roomsPerFloor, nullptr);
    int cnt;
retry:
    realmap[level].Fill({ 0, static_cast<unsigned short>(NoRoom()), static_cast<unsigned short>(NoRoom()) });

    for (i = 0; i < std::ssize(foot); i++) {
        foot[i] = 0;
    }

    foot[roomNum] = new FOOT(level, realmap, NoRoom());
    if (!foot[roomNum]) {
        ccHalt();
    }

    cnt = 0;
    for (;;) {
        cnt++;
        if (floorRoomNum * 2 < cnt) {
            for (i = 0; i < std::ssize(foot); i++) {
                FOOT* f = foot[i];
                if (f) {
                    delete f;
                }
            }

            roomNum = 0;
            goto retry;
        }

        for (i = 0; i < roomNum + 1; i++) {
            if (foot[i]->live != 1) {
                continue;
            }

            for (j = 0; j < 4; j++) {
                if (foot[i]->exitSize[j] != 128 && foot[i]->Move(level, j, realmap, 0, i) == 0) {
                    foot[i]->exitSize[j] = 128;
                    foot[i]->direc -= direc[j];
                }
            }

            for (k = 0; k < 4; k++) {
                if (foot[i]->exitSize[k] == 128) {
                    continue;
                }

                if (foot[i]->Move(level, k, realmap, 1, i) == 1) {
                    foot[i]->live = 0;
                    roomNum++;
                    foot[roomNum] = new FOOT(level, roomNum, foot[i]->nextX[k], foot[i]->nextY[k], foot[i]->exitSize[k], rDirec[k], realmap, NoRoom());
                }

                if (roomNum == floorRoomNum - 1) {
                    goto generated;
                }
            }
        }
    }
generated:
    cnt = 0;
    for (i = 0; i < floorRoomNum; i++) {
        if (foot[i]->exitNum == 1) {
            cnt++;
        }
    }

    if (cnt < 2) {
        for (i = 0; i < std::ssize(foot); i++) {
            FOOT* f = foot[i];
            if (f) {
                delete f;
            }
        }

        roomNum = 0;
        goto retry;
    }

    UpRoom[level] = 0;
    if (level != worldman->dungeonLevelNum - 1) {
        while (flag) {
            for (i = 0; i < floorRoomNum; i++) {
                result = foot[i]->CheckDirection(level, realmap);
                d = result;
                if ((d == 1 || d == 2 || d == 4 || d == 8) && fieldrand(100) > 90) {
                    if (UpRoom[level] != i) {
                        DownRoom[level] = i;
                        flag = 0;
                    }
                }
            }
        }
    }

    for (i = 0; i < floorRoomNum; i++) {
        if (foot[i]->size == 0) {
            switch (type) {
            case 0:
                MakeRoom(i, foot[i], sroom_infoA, 23);
                break;
            case 4:
                MakeRoom(i, foot[i], sroom_infoE0, 23);
                break;
            case 1:
                MakeRoom(i, foot[i], sroom_infoB, 23);
                break;
            case 5:
                MakeRoom(i, foot[i], sroom_infoE1, 23);
                break;
            case 2:
                MakeRoom(i, foot[i], sroom_infoC, 23);
                break;
            case 6:
                MakeRoom(i, foot[i], sroom_infoE2, 23);
                break;
            case 3:
                MakeRoom(i, foot[i], sroom_info4, 23);
                break;
            case 7:
                MakeRoom(i, foot[i], sroom_infoE4, 23);
                break;
            case 8:
                MakeRoom(i, foot[i], sroom_infoX, 23);
                break;
            case 9:
                MakeRoom(i, foot[i], sroom_infoX, 23);
                break;
            }
        }

        if (foot[i]->size == 1) {
            switch (type) {
            case 0:
                MakeRoom(i, foot[i], mroom_infoA, 23);
                break;
            case 4:
                MakeRoom(i, foot[i], mroom_infoE0, 23);
                break;
            case 1:
                MakeRoom(i, foot[i], mroom_infoB, 23);
                break;
            case 5:
                MakeRoom(i, foot[i], mroom_infoE1, 23);
                break;
            case 2:
                MakeRoom(i, foot[i], mroom_infoC, 23);
                break;
            case 6:
                MakeRoom(i, foot[i], mroom_infoE2, 23);
                break;
            case 3:
                MakeRoom(i, foot[i], mroom_info4, 23);
                break;
            case 7:
                MakeRoom(i, foot[i], mroom_infoE4, 23);
                break;
            case 8:
                MakeRoom(i, foot[i], mroom_infoX, 23);
                break;
            case 9:
                MakeRoom(i, foot[i], mroom_infoX, 23);
                break;
            }
        }

        if (foot[i]->size == 2) {
            if (volumeNum == 1 && (game->GetServer() == 0 || game->GetServer() == 1)) {
                switch (type) {
                case 0:
                    MakeRoom(i, foot[i], lroom_infoA, 23);
                    break;
                case 4:
                    MakeRoom(i, foot[i], lroom_infoE0, 23);
                    break;
                case 1:
                    MakeRoom(i, foot[i], lroom_infoB, 23);
                    break;
                case 5:
                    MakeRoom(i, foot[i], lroom_infoE1, 23);
                    break;
                case 2:
                    MakeRoom(i, foot[i], lroom_infoC, 23);
                    break;
                case 6:
                    MakeRoom(i, foot[i], lroom_infoE2, 23);
                    break;
                case 3:
                    MakeRoom(i, foot[i], lroom_info4, 23);
                    break;
                case 7:
                    MakeRoom(i, foot[i], lroom_infoE4, 23);
                    break;
                case 8:
                    MakeRoom(i, foot[i], lroom_infoX, 23);
                    break;
                case 9:
                    MakeRoom(i, foot[i], lroom_infoX, 23);
                    break;
                }
            }
            else {
                switch (type) {
                case 0:
                    MakeRoom(i, foot[i], lroom_infoA_2, 23);
                    break;
                case 4:
                    MakeRoom(i, foot[i], lroom_infoE0, 23);
                    break;
                case 1:
                    MakeRoom(i, foot[i], lroom_infoB_2, 23);
                    break;
                case 5:
                    MakeRoom(i, foot[i], lroom_infoE1, 23);
                    break;
                case 2:
                    MakeRoom(i, foot[i], lroom_infoC_2, 23);
                    break;
                case 6:
                    MakeRoom(i, foot[i], lroom_infoE2, 23);
                    break;
                case 3:
                    MakeRoom(i, foot[i], lroom_info4_2, 23);
                    break;
                case 7:
                    MakeRoom(i, foot[i], lroom_infoE4, 23);
                    break;
                case 8:
                    MakeRoom(i, foot[i], lroom_infoX, 23);
                    break;
                case 9:
                    MakeRoom(i, foot[i], lroom_infoX, 23);
                    break;
                }
            }
        }
    }

    for (i = 0; i < std::ssize(foot); i++) {
        FOOT* f = foot[i];
        if (f) {
            delete f;
        }
    }
}

void DUNGEON::Generate()
{
    int k = maxFloor;

    if (isEventArea) {
        for (level = 0; level < maxFloor; level++) {
            MakeRealMap();
        }
    }
    else {
        if (worldman->A == 131 && type != 8 && type != 9) {
            worldman->dungeonLevelNum = 4;
        }
        k = worldman->dungeonLevelNum;
    }

    if (type == 8 || type == 9) {
        k = 1;
    }

    for (level = 0; level < k; level++) {
        floorRoomNum = worldman->dungeonRoomNum + fieldrand(5);
        if (floorRoomNum >= roomsPerFloor) {
            floorRoomNum = roomsPerFloor - 3;
        }

        MakeFloor();
    }
    level = 0;

    if (worldman->prevFlag) {
        SetRoom(worldman->prevFloor, worldman->prevBlock);
        worldman->prevFlag = 0;
    }
    else {
        SetRoom(0, 0);
    }
}

void DUNGEON::SetClutList(const char* add)
{
    int i;
    int num;
    const char* clutlist;

    const char* clutlist0[52] = {
        "CLT_sd100c00", "CLT_sd100c01", "CLT_sd100c02", "CLT_sd100c03", "CLT_sd100f00", "CLT_sd100f01", "CLT_sd100f02", "CLT_sd100f03", "CLT_sd100f04",
        "CLT_sd100f05", "CLT_sd100f06", "CLT_sd100f07", "CLT_sd100f08", "CLT_sd100g00", "CLT_sd100g01", "CLT_sd100g02", "CLT_sd100g03", "CLT_sd100g04",
        "CLT_sd100g05", "CLT_sd100g06", "CLT_sd100g07", "CLT_sd100g08", "CLT_sd100o00", "CLT_sd100o01", "CLT_sd100o02", "CLT_sd100o03", "CLT_sd100o04",
        "CLT_sd100o05", "CLT_sd100o06", "CLT_sd100o07", "CLT_sd100o08", "CLT_sd100o09", "CLT_sd100o10", "CLT_sd100p00", "CLT_sd100p01", "CLT_sd100p02",
        "CLT_sd100p03", "CLT_sd100p04", "CLT_sd100p05", "CLT_sd100w00", "CLT_sd100w01", "CLT_sd100w02", "CLT_sd100w03", "CLT_sd100w04", "CLT_sd100w05",
        "CLT_sd100w06", "CLT_sd100w07", "CLT_sd100w08", "CLT_sd100w09", "CLT_sd100w10", "CLT_sd100w11", "CLT_sd100w14",
    };

    const char* clutlist1[62] = {
        "CLT_sd200c00", "CLT_sd200c01", "CLT_sd200c02", "CLT_sd200c03", "CLT_sd200f00", "CLT_sd200f01", "CLT_sd200f02", "CLT_sd200f03", "CLT_sd200f04",
        "CLT_sd200f05", "CLT_sd200f06", "CLT_sd200f07", "CLT_sd200f08", "CLT_sd200g00", "CLT_sd200g01", "CLT_sd200g02", "CLT_sd200g03", "CLT_sd200g04",
        "CLT_sd200g05", "CLT_sd200g06", "CLT_sd200g07", "CLT_sd200g08", "CLT_sd200o00", "CLT_sd200o01", "CLT_sd200o02", "CLT_sd200o03", "CLT_sd200o04",
        "CLT_sd200o05", "CLT_sd200o06", "CLT_sd200o07", "CLT_sd200o08", "CLT_sd200o09", "CLT_sd200o10", "CLT_sd200o11", "CLT_sd200o12", "CLT_sd200o13",
        "CLT_sd200o14", "CLT_sd200p00", "CLT_sd200p01", "CLT_sd200p02", "CLT_sd200p03", "CLT_sd200p04", "CLT_sd200p06", "CLT_sd200p07", "CLT_sd200w00",
        "CLT_sd200w01", "CLT_sd200w02", "CLT_sd200w03", "CLT_sd200w04", "CLT_sd200w05", "CLT_sd200w06", "CLT_sd200w07", "CLT_sd200w08", "CLT_sd200w09",
        "CLT_sd200w10", "CLT_sd200w11", "CLT_sd200w12", "CLT_sd200w13", "CLT_sd200o15", "CLT_sd200o16", "CLT_sd200o17", "CLT_sd200o18",
    };

    const char* clutlist2[37] = {
        "CLT_sd300f00", "CLT_sd300f01", "CLT_sd300f02", "CLT_sd300f03", "CLT_sd300f04", "CLT_sd300f05", "CLT_sd300f06", "CLT_sd300f07", "CLT_sd300g00", "CLT_sd300g01",
        "CLT_sd300g02", "CLT_sd300g03", "CLT_sd300g04", "CLT_sd300g05", "CLT_sd300g06", "CLT_sd300g07", "CLT_sd300g08", "CLT_sd300o00", "CLT_sd300o01", "CLT_sd300o02",
        "CLT_sd300o03", "CLT_sd300o04", "CLT_sd300o05", "CLT_sd300o06", "CLT_sd300o07", "CLT_sd300o08", "CLT_sd300o09", "CLT_sd300o10", "CLT_sd300o11", "CLT_sd300w00",
        "CLT_sd300w01", "CLT_sd300w02", "CLT_sd300w03", "CLT_sd300w04", "CLT_sd300w05", "CLT_sd300w06", "CLT_sd300w07",
    };

    const char* clutlist3[42] = {
        "CLT_sd500c00", "CLT_sd500c01", "CLT_sd500c02", "CLT_sd500c03", "CLT_sd500f00", "CLT_sd500f01", "CLT_sd500f02", "CLT_sd500f03", "CLT_sd500f04",
        "CLT_sd500g00", "CLT_sd500g01", "CLT_sd500g02", "CLT_sd500g03", "CLT_sd500g04", "CLT_sd500g05", "CLT_sd500g06", "CLT_sd500g07", "CLT_sd500g08",
        "CLT_sd500o00", "CLT_sd500o01", "CLT_sd500o02", "CLT_sd500o03", "CLT_sd500o04", "CLT_sd500o05", "CLT_sd500o06", "CLT_sd500o07", "CLT_sd500o08",
        "CLT_sd500o09", "CLT_sd500o10", "CLT_sd500o12", "CLT_sd500o13", "CLT_sd500o14", "CLT_sd500p00", "CLT_sd500p01", "CLT_sd500p02", "CLT_sd500w00",
        "CLT_sd500w01", "CLT_sd500w02", "CLT_sd500w03", "CLT_sd500w04", "CLT_sd500w05", "CLT_sd500w06",
    };

    const char* clutlist4[40] = {
        "CLT_sd400f00", "CLT_sd400f01", "CLT_sd400f02", "CLT_sd400f03", "CLT_sd400f04", "CLT_sd400f05", "CLT_sd400f06", "CLT_sd400o00", "CLT_sd400o01", "CLT_sd400o02",
        "CLT_sd400o03", "CLT_sd400o04", "CLT_sd400o05", "CLT_sd400o06", "CLT_sd400o07", "CLT_sd400o08", "CLT_sd400o09", "CLT_sd400o10", "CLT_sd400o11", "CLT_sd400o12",
        "CLT_sd400o13", "CLT_sd400o14", "CLT_sd400o15", "CLT_sd400o16", "CLT_sd400o17", "CLT_sd400o18", "CLT_sd400o19", "CLT_sd400o20", "CLT_sd400o21", "CLT_sd400o22",
        "CLT_sd400o23", "CLT_sd400o24", "CLT_sd400o25", "CLT_sd400w00", "CLT_sd400w01", "CLT_sd400w02", "CLT_sd400w03", "CLT_sd400w04", "CLT_sd400w05", "CLT_sd400w06",
    };
    char clutname[128];

    switch (type) {
    case 0:
        num = 52;
        clutlist = clutlist0[0];
        break;
    case 1:
        num = 62;
        clutlist = clutlist1[0];
        break;
    case 2:
        num = 37;
        clutlist = clutlist2[0];
        break;
    case 3:
        num = 42;
        clutlist = clutlist3[0];
        break;
    case 8:
    case 9:
        num = 40;
        clutlist = clutlist4[0];
        break;
    default:
        return;
    }

    for (i = 0; i < num; i++) {
        switch (type) {
        case 0:
            clutlist = clutlist0[i];
            break;
        case 1:
            clutlist = clutlist1[i];
            break;
        case 2:
            clutlist = clutlist2[i];
            break;
        case 3:
            clutlist = clutlist3[i];
            break;
        case 8:
        case 9:
            clutlist = clutlist4[i];
            break;
        }

        imoq::CopyText(clutname, clutlist);
        imoq::AppendText(clutname, add);
        if (num < 64) {
            ccClutChunk* c0 = (ccClutChunk*)ccs->GetChunkAdrsF(clutlist, 0);
            clut0[i] = c0;
            ccClutChunk* c1 = (ccClutChunk*)ccs->GetChunkAdrsF(clutname, 0);
            clut1[i] = c1;
        }
        clutlist++;
    }
}

static inline ccClutChunk* ClutChunkOf(ccStream* s, const char* name)
{
    return (ccClutChunk*)s->GetChunkAdrsF(name, 0);
}

void DUNGEON::ChangeClut(ccEff* eff, const char* add)
{
    if (type == 8 || type == 9) {
        return;
    }
    int i;
    int num;
    ccClutChunk* clutA;
    ccClutChunk* clutB;
    const char* clutlist;
    const char* clutlist0[1] = { "CLT_sd100o11" };

    const char* clutlist1[1] = { "CLT_sd200o19" };
    char clutname[128];

    switch (type) {
    case 0:

        clutlist = clutlist0[0];
        num = 1;
        break;
    case 1:

        clutlist = clutlist1[0];
        num = 1;
        break;
    default:
        return;
    }

    for (i = 0; i < num; i++) {
        switch (type) {
        case 0:
        case 4:
            clutlist = clutlist0[i];
            break;
        case 1:
        case 5:
            clutlist = clutlist1[i];
            break;
        }

        imoq::CopyText(clutname, clutlist);
        imoq::AppendText(clutname, add);
        clutA = ClutChunkOf(ccs, clutlist);
        clutB = ClutChunkOf(ccs, clutname);
        eff->ChangeClut(clutB, clutA);
        clutlist++;
    }
}

void DUNGEON::DeleteRoom(int lvl, int idx)
{
    int i;

    delete clutAnm;
    clutAnm = 0;

    delete tree;
    tree = 0;

    for (i = 0; i < std::ssize(leaf); i++) {
        delete leaf[i];
        leaf[i] = 0;
    }

    ClearSlots(fire);

    delete room[lvl][idx];
    room[lvl][idx] = 0;

    delete blockObject;
    blockObject = 0;

    if (directLight) {
        cc3d->lightGrp.DelGrp(directLight);
    }

    for (i = 0; i < std::ssize(water); i++) {
        delete water[i];
        water[i] = 0;
    }

    for (i = 0; i < std::ssize(firefly); i++) {
        delete firefly[i];
        firefly[i] = 0;
    }

    ClearSlots(object);
    ClearSlots(anmobj);
    ClearSlots(anmobj2);

    for (ROOMLIGHT* light : roomlight) {
        delete light;
    }

    roomlight.clear();

    ClearSlots(door);
}

void DUNGEON::SetRoom(int lvl, int idx)
{
    int i;
    int ret;
    sceVu0FVECTOR ambient;
    sceVu0FVECTOR amb = { 0.2f, 0.2f, 0.2f, 1.0f };
    ROOMDATA* roomdata;
    sceVu0FVECTOR p;
    sceVu0FVECTOR rot;
    sceVu0FVECTOR rpos;
    const char* symroom[10] = { "ANM_sd1m0n90", "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd1m0n90",
                                "ANM_sd2m0n90", "ANM_sd3m0n90", "ANM_sd5m0n90", "ANM_sd4m0n80", "ANM_sd4m0n80" };
    float blocksize = kCellUnits;

    stillOpenDoor = 0;
    CloseStart = 0;

    if (directLight) {
        cc3d->lightGrp.DelGrp(directLight);
    }

    room[lvl][idx] = new ccAnm;

    if ((lakeFlag == 1 || symFlag == 1) && symFloor == lvl && symBlock == idx) {
        amb[0] = fogParam[fogIndex * 9 + 6] / 255.0f;
        amb[1] = fogParam[fogIndex * 9 + 7] / 255.0f;
        amb[2] = fogParam[fogIndex * 9 + 8] / 255.0f;
        cc3d->SetFog(fogParam[fogIndex * 9 + 3], fogParam[fogIndex * 9 + 4], 0.0f, fogParam[fogIndex * 9 + 5], fog);
        cc3d->SetAmbient(amb);

        if (symFlag == 1) {
            {
                ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF(symroom[type], 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            ChangeDungeonClut(this, room[lvl][idx]);
            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
        }
        else {
            {
                ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF(symroom[type], 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            ChangeDungeonClut(this, room[lvl][idx]);
            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
        }
    }
    else {
        ret = EventRoomType(edit, lvl, idx);
        switch (ret) {
        case 25:

            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            if (worldman->eventAreaNumber == 23) {
                {
                    ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_3_1a", 0);
                    room[lvl][idx]->SetAnm(anm, 0);
                }
                room[lvl][idx]->AnimateForward();
                directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se1_3lig1", false);
            }
            else if (worldman->eventAreaNumber == 25) {
                {
                    ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_4_1a", 0);
                    room[lvl][idx]->SetAnm(anm, 0);
                }
                room[lvl][idx]->AnimateForward();
                directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se1_3lig1", false);
            }
            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 28:
            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_4_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se1_3lig1", false);
            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 26:
            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 8) * blocksize;
            rpos[1] = (roomdata->y + 8) * blocksize;
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;

            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_7sh2a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            room[lvl][idx]->GetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 3.1415927f;

            break;
        case 29:
            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se2_2_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se2_2lig1", false);
            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 30:

            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_1_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se3_1lig1", false);

            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 31:

            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_3_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se3_3lig1", false);

            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 32:

            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_2_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            room[lvl][idx]->GetAmbient(ambient);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rpos[0] = pos[lvl][idx][0];
            rpos[1] = pos[lvl][idx][1];
            rpos[2] = 0.0f;

            tree = new ccAnm;
            tree->SetAnm((ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_2lea", 0), 0);
            tree->SetTransMatrix(rpos);
            tree->AnimateForward();

            for (i = 0; i < std::ssize(leaf); i++) {
                leaf[i] = new LEAF(spccs, rpos);
            }

            rotate[lvl][idx] = 0.0f;

            break;
        case 33:
            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);

            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_6_1a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            directLight = (ccDirectLight*)room[lvl][idx]->GetSubstAdrsF("LGT_se4_6lig1", false);

            directLight->SetMatrix_PosRotZYX(rpos, rot);
            room[lvl][idx]->GetAmbient(ambient);
            AddLight(directLight);
            cc3d->SetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        case 35:

            roomdata = FindEditRoom(edit, lvl, idx);
            rpos[0] = (roomdata->x + 4) * blocksize;
            rpos[1] = (roomdata->y + 4) * blocksize;
            rpos[2] = 0.0f;
            room[lvl][idx]->SetLightEnv(LIGHT_ENV_GLOBAL);
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_5_2a", 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }
            room[lvl][idx]->AnimateForward();
            room[lvl][idx]->GetAmbient(ambient);
            cc3d->SetFog(32767.0f, 65536.0f, 0.0f, 100.0f, 0);

            rotate[lvl][idx] = 0.0f;

            break;
        default:

            amb[0] = fogParam[fogIndex * 9 + 6] / 255.0f;
            amb[1] = fogParam[fogIndex * 9 + 7] / 255.0f;
            amb[2] = fogParam[fogIndex * 9 + 8] / 255.0f;
            cc3d->SetFog(fogParam[fogIndex * 9 + 3], fogParam[fogIndex * 9 + 4], 0.0f, fogParam[fogIndex * 9 + 5], fog);
            cc3d->SetAmbient(amb);

            {
                const int kIdx = static_cast<unsigned char>(animIdx[lvl][idx].k);
                const int rIdx = static_cast<unsigned char>(animIdx[lvl][idx].r);
                ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF(animIdx[lvl][idx].info[kIdx].roomobj[rIdx], 0);
                room[lvl][idx]->SetAnm(anm, 0);
            }

            ChangeDungeonClut(this, room[lvl][idx]);

            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, room[lvl][idx]);
            }
            break;
        }
    }

    room[lvl][idx]->AnimateForward();

    p[0] = pos[lvl][idx][0];
    p[1] = pos[lvl][idx][1];
    p[2] = 0.0f;
    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = rotate[lvl][idx];

    room[lvl][idx]->SetMatrix_PosRotZYX(p, rot);

    room[lvl][idx]->HitEnable(1);
    room[lvl][idx]->SetHitMatrix();

    SetWater(lvl, idx);
    SetLight(lvl, idx);
    SetObject(lvl, idx);
    SetDoor(lvl, idx);
    SetAnmObject(lvl, idx);

    if ((type == 8 || type == 9) && (worldman->GetTime() == 2 || ishack == 3 || saveData->crisis == 1)) {
        for (i = 0; i < std::ssize(firefly); i++) {
            delete firefly[i];
        }

        for (i = 0; i < std::ssize(firefly); i++) {
            firefly[i] = new FIREFLY;

            rpos[0] = p[0] + fieldrand(1000);
            rpos[1] = p[1] + fieldrand(1000);

            rpos[2] = 0.0f;
            firefly[i]->SetBasePosition(rpos);

            if (ishack == 3 || saveData->crisis == 1) {
                firefly[i]->Init(effccs, 600);
            }
            else {
                firefly[i]->Init(effccs, "EFF_sfpfir_1", "EFF_sfpfir_2", 300);
            }
        }
    }
}

void DUNGEON::ClearRoom()
{
    int i, j;

    for (i = 0; i < maxFloor; i++) {
        for (j = 0; j < roomsPerFloor; j++) {
            DeleteRoom(i, j);
        }
    }
}

void DUNGEON::SetAnmObject(int lvl, int idx)
{
    int i;
    int k = 0;
    sceVu0FVECTOR p, dmy, rot;
    sceVu0FMATRIX m;
    ccSubstSearchResult result;
    ccCoord* coord;

    const char* serachName[4] = { "OBJ_0pag0_*", "OBJ_0pac0_*", "OBJ_0par0_*", "OBJ_0pab0_*" };

    const char* anmName[4] = { "ANM_sd1ag0_a", "ANM_sd2ag0_a", "ANM_sd3ag0_a", "ANM_sd5ag0_a" };

    if (type >= 4) {
        return;
    }

    ClearSlots(anmobj2);

    room[lvl][idx]->GetSubstAdrs(serachName[type], &result);
    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        if (!Slot(anmobj2, k)) {
            anmobj2[k] = new ccAnm;
            anmobj2[k]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(anmName[type], 0), 0);
            anmobj2[k]->AnimateForward();
            p[0] = pos[lvl][idx][0];
            p[1] = pos[lvl][idx][1];
            p[2] = 0.0f;
            rot[0] = 0.0f;
            rot[1] = 0.0f;
            rot[2] = rotate[lvl][idx];
            sceVu0CopyVector(dmy, coord->matrix[3]);

            sceVu0CopyMatrix(m, coord->matrix);
            sceVu0RotMatrix(m, m, rot);
            sceVu0TransMatrix(m, m, p);
            sceVu0CopyMatrix(anmobj2[k]->matrix, m);
            anmobj2[k]->matCalcSW = 1;
            anmobj2[k]->HitEnable(1);
            anmobj2[k]->SetHitMatrix();

            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, anmobj2[k]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, anmobj2[k]);
            }

            k++;
        }
    }
}

void DUNGEON::SetWater(int lvl, int idx)
{
    int i;
    sceVu0FVECTOR p;
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FMATRIX mat;
    ccObj* obj;

    const char* waterAnmName[10] = { "ANM_sd1af0_a", "ANM_sd2af0_a", "ANM_sd3af0_a", "ANM_sd5af0_a", "ANM_sd1af0_a",
                                     "ANM_sd2af0_a", "ANM_sd3af0_a", "ANM_sd5af0_a", "ANM_sd4af0_a", "ANM_sd4af0_a" };

    const char* waterObjName[10] = { "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_",
                                     "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_", "OBJ_f_8s40_" };
    sceVu0FVECTOR firePos;

    for (i = 0; i < std::ssize(water); i++) {
        delete water[i];
        water[i] = 0;
    }

    result.entries.clear();
    room[lvl][idx]->GetSubstAdrs("OBJ_0paf0_", &result);

    p[0] = pos[lvl][idx][0];
    p[1] = pos[lvl][idx][1];
    p[2] = 0.0f;

    if (!result.entries.empty()) {
        coord = (ccCoord*)result.entries[0].adrs;

        sceVu0CopyMatrix(mat, coord->matrix);
        sceVu0TransMatrix(mat, mat, p);

        water[0] = new ccAnm;
        water[0]->SetAnm(AnmChunkOf(ccs, waterAnmName[type]), 0);
        water[0]->SetFogSw(0);
        obj = (ccObj*)water[0]->GetSubstAdrsF(waterObjName[type], false);
        obj->Duplicate(0x2008);
        ChangeTexOf(obj, texChunk, 0);

        water[1] = new ccAnm;
        water[1]->SetAnm(AnmChunkOf(ccs, waterAnmName[type]), 0);
        water[1]->SetFogSw(0);
        obj = (ccObj*)water[1]->GetSubstAdrsF(waterObjName[type], false);
        obj->Duplicate(0x2000);

        water[2] = new ccAnm;
        water[2]->SetAnm(AnmChunkOf(ccs, waterAnmName[type]), 0);
        water[2]->SetFogSw(0);
        obj = (ccObj*)water[2]->GetSubstAdrsF(waterObjName[type], false);
        obj->Duplicate(0x2000);

        SetCoordMatrix(water[0], mat);
        water[0]->AnimateForward();
        SetCoordMatrix(water[1], mat);
        water[1]->AnimateForward();
        SetCoordMatrix(water[2], mat);
        water[2]->AnimateForward();
    }

    result.entries.clear();
    room[lvl][idx]->GetSubstAdrs("OBJ_o_magma*", &result);

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        sceVu0CopyMatrix(mat, coord->lwMatrix);

        sceVu0CopyVector(firePos, mat[3]);

        firePos[2] = -100.0f;

        Slot(fire, i) = new SNOW(ccs, firePos);
        if (worldman->clutType == 3) {
            ChangeClut(fire[i]->eff, "c1");
        }
        if (worldman->clutType == 4) {
            ChangeClut(fire[i]->eff, "c2");
        }
    }
}

ROOMLIGHT::~ROOMLIGHT()
{
    use = 0;
    delete eff;
    delete eff2;
    if (light) {
        cc3d->lightGrp.DelGrp(light);
    }
    delete light;
}

// Retail: j and coord are set but never read

static void SetupRoomLight(ROOMLIGHT* roomlight, ccStream* stream, unsigned int color, ccCoord* coord, const char* name, float x, float y, float z)
{
    sceVu0FVECTOR ofs;
    sceVu0FVECTOR p;

    ofs[0] = x;
    ofs[1] = y;
    ofs[2] = z;
    ofs[3] = 0.0f;
    roomlight->eff = new ccEff((ccEffChunk*)stream->GetChunkAdrsF(name, 0), 1);
    OffPrim(roomlight->eff, 0x20);
    coord->UpdateLWMatrix();
    sceVu0CopyVector(p, coord->lwMatrix[3]);
    sceVu0ApplyMatrix(roomlight->effPos, coord->lwMatrix, ofs);
    sceVu0AddVector(roomlight->effPos, roomlight->effPos, p);
    roomlight->patNum = fieldrand(roomlight->eff->patNum);
    roomlight->use = 1;
    roomlight->light = new ccOmniLight;
    ccSetColor(roomlight->light->color, color, 1.0f);
    SetFarDownStart(roomlight->light, 100.0f);
    SetFarDown(roomlight->light, 250.0f);

    roomlight->light->SetTransMatrix(p);
    AddLight(roomlight->light);
}

void DUNGEON::SetLight(int lvl, int idx)
{
    int i;
    int cnt = 0;
    unsigned int color;
    ccSubstSearchResult result;

    for (ROOMLIGHT* light : roomlight) {
        delete light;
    }

    roomlight.clear();

    result.entries.clear();

    room[lvl][idx]->GetSubstAdrs("OBJ_o_light_m0*", &result);

    for (i = 0; i < std::ssize(result.entries); i++) {
        switch (type) {
        case 0:
        case 4:

            roomlight.push_back(new ROOMLIGHT);
            color = 0xE6FAFA;

            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lel0_", 0.0f, -2.35f, 310.0f);
            cnt++;
            break;
        case 1:
        case 5:

            roomlight.push_back(new ROOMLIGHT);
            color = 0xE6FAFA;

            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lel0_", 0.0f, -0.35f, 310.0f);
            cnt++;
            break;
        case 2:
        case 6:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;

            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", 0.0f, 175.0f, 215.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", 0.0f, 175.0f, 215.0f);
            cnt++;
            break;
        case 3:
        case 7:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x6EC3E1;

            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0leb0_", 0.0f, 64.0f, 416.0f);
            cnt++;
            break;
        }
    }

    result.entries.clear();
    room[lvl][idx]->GetSubstAdrs("OBJ_o_light_s0*", &result);
    for (i = 0; i < std::ssize(result.entries); i++) {
        switch (type) {
        case 0:
        case 4:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0let0_", 0.0f, 0.0f, 90.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0let1_", 0.0f, 0.0f, 90.0f);
            cnt++;
            break;
        case 1:
        case 5:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", 45.0f, 0.0f, 205.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", 45.0f, 0.0f, 205.0f);
            cnt++;

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", -45.0f, 0.0f, 205.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", -45.0f, 0.0f, 205.0f);
            cnt++;
            break;
        case 2:
        case 6:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", 0.0f, 10.0f, 215.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", 0.0f, 10.0f, 215.0f);
            cnt++;
            break;
        case 3:
        case 7:

            roomlight.push_back(new ROOMLIGHT);
            color = 0xE6FAFA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0leb0_", 0.0f, 0.0f, 400.0f);
            cnt++;

            roomlight.push_back(new ROOMLIGHT);
            color = 0xE6FAFA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0leb0_", 100.0f, 0.0f, 275.0f);
            cnt++;

            roomlight.push_back(new ROOMLIGHT);
            color = 0xE6FAFA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0leb0_", -100.0f, 0.0f, 200.0f);
            cnt++;
            break;
        }
    }

    result.entries.clear();
    room[lvl][idx]->GetSubstAdrs("OBJ_o_altar_l0*", &result);
    for (i = 0; i < std::ssize(result.entries); i++) {
        switch (type) {
        case 2:
        case 6:

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", 200.0f, 310.0f, 215.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", 200.0f, 310.0f, 215.0f);
            cnt++;

            roomlight.push_back(new ROOMLIGHT);
            color = 0x96B4FA;
            SetupRoomLight(roomlight[cnt], ccs, color, (ccCoord*)result.entries[i].adrs, "EFF_0lec0_", -200.0f, 310.0f, 215.0f);
            SetupRoomLightSecondary(roomlight[cnt], ccs, (ccCoord*)result.entries[i].adrs, "EFF_0lec1_", -200.0f, 310.0f, 215.0f);
            cnt++;
            break;
        }
    }
}

void DUNGEON::EntryObject(ccCoord* coord, int lvl, int idx, const char* name, int num)
{
    sceVu0FVECTOR p;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m;

    Slot(object, num) = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    p[0] = pos[lvl][idx][0];
    p[1] = pos[lvl][idx][1];
    p[2] = 0.0f;
    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = rotate[lvl][idx];

    sceVu0CopyMatrix(m, coord->matrix);
    sceVu0RotMatrix(m, m, rot);
    sceVu0TransMatrix(m, m, p);
    sceVu0CopyMatrix(object[num]->matrix, m);
    object[num]->matCalcSW = 1;
    object[num]->HitEnable(1);
    object[num]->SetHitMatrix(object[num]->matrix);

    ChangeDungeonClut(this, object[num]);
}

void DUNGEON::SetObject(int lvl, int idx)
{
    int i, k;
    sceVu0FVECTOR p, dmy, rot;
    sceVu0FMATRIX m;
    ccSubstSearchResult result;
    ccCoord* coord;

    if (type == 8 || type == 9) {
        k = 0;

        result.entries.clear();
        room[level][idx]->GetSubstAdrs("OBJ_0ps0*", &result);
        for (i = 0; i < std::ssize(result.entries); i++) {
            coord = (ccCoord*)result.entries[i].adrs;
            EntryObject(coord, lvl, idx, "CMP_o_statue_l2_", k);
            k++;
        }

        result.entries.clear();
        room[level][idx]->GetSubstAdrs("OBJ_0ps1*", &result);
        for (i = 0; i < std::ssize(result.entries); i++) {
            coord = (ccCoord*)result.entries[i].adrs;
            EntryObject(coord, lvl, idx, "CMP_o_statue_l3_", k);
            k++;
        }

        result.entries.clear();
        room[level][idx]->GetSubstAdrs("OBJ_0ps2*", &result);
        for (i = 0; i < std::ssize(result.entries); i++) {
            coord = (ccCoord*)result.entries[i].adrs;
            EntryObject(coord, lvl, idx, "CMP_o_flower_l2_", k);
            k++;
        }

        result.entries.clear();
        room[level][idx]->GetSubstAdrs("OBJ_0ps3*", &result);
        for (i = 0; i < std::ssize(result.entries); i++) {
            coord = (ccCoord*)result.entries[i].adrs;
            EntryObject(coord, lvl, idx, "CMP_o_flower_l3_", k);
            k++;
        }

        result.entries.clear();
        room[level][idx]->GetSubstAdrs("OBJ_0ps4*", &result);
        for (i = 0; i < std::ssize(result.entries); i++) {
            coord = (ccCoord*)result.entries[i].adrs;
            switch (fieldrand(4)) {
            case 0:
                EntryObject(coord, lvl, idx, "CMP_o_statue_l0_", k);
                break;
            case 1:
                EntryObject(coord, lvl, idx, "CMP_o_statue_l1_", k);
                break;
            case 2:
                EntryObject(coord, lvl, idx, "CMP_o_flower_l0_", k);
                break;
            case 3:
                EntryObject(coord, lvl, idx, "CMP_o_flower_l1_", k);
                break;
            }
            k++;
        }
    }

    if (type != 3 && type != 7) {
        return;
    }

    ClearSlots(anmobj);

    k = 0;
    room[lvl][idx]->GetSubstAdrs("OBJ_0paw0*", &result);
    p[0] = pos[lvl][idx][0];
    p[1] = pos[lvl][idx][1];
    p[2] = 0.0f;
    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        if (!Slot(anmobj, k)) {
            anmobj[k] = new ccAnm;
            anmobj[k]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5aw0_a", 0), 0);
            anmobj[k]->AnimateForward();
            p[0] = pos[lvl][idx][0];
            p[1] = pos[lvl][idx][1];
            p[2] = 0.0f;
            rot[0] = 0.0f;
            rot[1] = 0.0f;
            rot[2] = rotate[lvl][idx];
            sceVu0CopyVector(dmy, coord->matrix[3]);

            sceVu0CopyMatrix(m, coord->matrix);
            sceVu0RotMatrix(m, m, rot);
            sceVu0TransMatrix(m, m, p);
            sceVu0CopyMatrix(anmobj[k]->matrix, m);
            anmobj[k]->matCalcSW = 1;
            anmobj[k]->HitEnable(1);
            anmobj[k]->SetHitMatrix();

            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, anmobj[k]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, anmobj[k]);
            }
        }
        k++;
    }
    result.entries.clear();
    room[lvl][idx]->GetSubstAdrs("OBJ_0paw1*", &result);
    p[0] = pos[lvl][idx][0];
    p[1] = pos[lvl][idx][1];
    p[2] = 0.0f;
    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        if (!Slot(anmobj, k)) {
            anmobj[k] = new ccAnm;
            anmobj[k]->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5aw1_a", 0), 0);
            anmobj[k]->AnimateForward();
            p[0] = pos[lvl][idx][0];
            p[1] = pos[lvl][idx][1];
            p[2] = 0.0f;
            rot[0] = 0.0f;
            rot[1] = 0.0f;
            rot[2] = rotate[lvl][idx];
            sceVu0CopyVector(dmy, coord->matrix[3]);

            sceVu0CopyMatrix(m, coord->matrix);
            sceVu0RotMatrix(m, m, rot);
            sceVu0TransMatrix(m, m, p);
            sceVu0CopyMatrix(anmobj[k]->matrix, m);
            anmobj[k]->matCalcSW = 1;
            anmobj[k]->HitEnable(1);
            anmobj[k]->SetHitMatrix();

            if (worldman->clutType == 3) {
                ChangeDungeonAnmClut(this, anmobj[k]);
            }
            if (worldman->clutType == 4) {
                ChangeDungeonAnmClut(this, anmobj[k]);
            }
        }
        k++;
    }
}

static inline unsigned char CheckActiveDoor(int lvl, int idx)
{
    return ccCheckActiveObject(lvl, idx);
}

void DUNGEON::SetDoor(int lvl, int idx)
{
    int i;
    int j;
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FVECTOR p;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m;
    unsigned char flag;
    const char* doorname[1] = { "OBJ_0pae0_*" };
    EDITDUNGEON* now;
    sceVu0FVECTOR nxtRoomPos;
    sceVu0FVECTOR doorPos[4];
    BLOCKOBJECT_INFO info;
    float gDist[4];
    int minA;
    int minB;
    lockNum = 0;
    lockOff = 0;
    doorAnm = 0;
    doorFlag = 0;

    room[lvl][idx]->GetSubstAdrs(doorname[0], &result);

    lockNum = result.entries.size();

    ClearSlots(door);

    now = GetEditDungeonPtr(isEventArea);
    if (now) { // Retail: empty loop
        for (j = 0; j < now->gimnum; j++) {
        }
    }

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;

        Slot(door, i) = new ccAnm;

        switch (type) {
        case 0: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 1: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 2: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 3: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;

        case 4: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 5:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 6:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 7:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 8:

        case 9: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd4ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        }
            ChangeDungeonClut(this, door[i]);
            break;
        }

        p[0] = pos[lvl][idx][0];
        p[1] = pos[lvl][idx][1];
        p[2] = 0.0f;
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = rotate[lvl][idx];

        sceVu0CopyMatrix(m, coord->matrix);
        sceVu0RotMatrix(m, m, rot);
        sceVu0TransMatrix(m, m, p);
        sceVu0CopyMatrix(door[i]->matrix, m);

        door[i]->matCalcSW = 1;

        flag = CheckActiveDoor(lvl, idx);
        if (flag == 1) {
            doorFlag = 1;
            PcFixedDtScope fixed; // run the door's animation to its end: a whole frame per call
            for (j = 0; j < static_cast<int>(door[i]->anmChunk->frameMax); j++) {
                door[i]->AnimateForward();
            }
        }
        else {
            door[i]->AnimateForward();
        }
        door[i]->HitEnable(1);
        door[i]->SetHitMatrix();

        if (worldman->clutType == 3) {
            ChangeDungeonAnmClut(this, door[i]);
        }
        if (worldman->clutType == 4) {
            ChangeDungeonAnmClut(this, door[i]);
        }
    }

    delete blockObject;
    blockObject = 0;

    if (game->field) {
        GetBanRoom(&info);

        if (info.lvl == lvl && info.prevRoom == idx) {
            blockObject = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF("CMP_o_block_m0_", 0));

            sceVu0CopyVector(nxtRoomPos, pos[info.lvl][info.roomNum]);

            result.entries.clear();
            room[lvl][idx]->GetSubstAdrs("OBJ_w_0g10_*", &result);
            if (result.entries.empty()) {
                room[lvl][idx]->GetSubstAdrs(doorname[0], &result);
            }
            for (i = 0; i < std::ssize(result.entries); i++) {
                coord = (ccCoord*)result.entries[i].adrs;
                p[0] = pos[lvl][idx][0];
                p[1] = pos[lvl][idx][1];
                p[2] = 0.0f;
                rot[0] = 0.0f;
                rot[1] = 0.0f;
                rot[2] = rotate[lvl][idx];

                sceVu0CopyMatrix(m, coord->matrix);
                sceVu0RotMatrix(m, m, rot);
                sceVu0TransMatrix(m, m, p);
                sceVu0CopyVector(doorPos[i], m[3]);
            }

            gDist[0] = 100000.0f;
            gDist[1] = 100000.0f;
            gDist[2] = 100000.0f;
            gDist[3] = 100000.0f;

            if (result.entries.size() > 0) {
                gDist[0] = ccGetDist(nxtRoomPos, doorPos[0]);
            }
            if (result.entries.size() >= 2) {
                gDist[1] = ccGetDist(nxtRoomPos, doorPos[1]);
            }
            if (result.entries.size() >= 3) {
                gDist[2] = ccGetDist(nxtRoomPos, doorPos[2]);
            }
            if (result.entries.size() >= 4) {
                gDist[3] = ccGetDist(nxtRoomPos, doorPos[3]);
            }
            minA = 0;
            if (gDist[0] < gDist[1]) {
                minA = 0;
            }
            else {
                minA = 1;
            }
            if (gDist[2] < gDist[3]) {
                minB = 2;
            }
            else {
                minB = 3;
            }

            coord = (ccCoord*)result.entries[(gDist[minA] < gDist[minB]) ? minA : minB].adrs;

            p[0] = pos[lvl][idx][0];
            p[1] = pos[lvl][idx][1];
            p[2] = 0.0f;
            rot[0] = 0.0f;
            rot[1] = 0.0f;
            rot[2] = rotate[lvl][idx];

            sceVu0CopyMatrix(m, coord->matrix);
            sceVu0RotMatrix(m, m, rot);
            sceVu0TransMatrix(m, m, p);
            SetCoordMatrix(blockObject, m);
            blockObject->HitEnable(1);
            blockObject->SetHitMatrix(m);
        }
    }
}

void DUNGEON::CloseDoor2(int, int)
{
    stillOpenDoor = 0;
    if (door.empty() || !door[0]) {
        return;
    }
    CloseStart = door[0]->anmChunk->frameMax;
}

void DUNGEON::OpenDoor(int lvl, int idx)
{
    int i;
    int j;
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FVECTOR p;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m;
    const char* doorname[1] = { "OBJ_0pae0_*" };
    EDITDUNGEON* now;

    lockNum = 0;
    lockOff = 0;
    doorAnm = 0;
    doorFlag = 0;

    room[lvl][idx]->GetSubstAdrs(doorname[0], &result);

    lockNum = result.entries.size();

    ClearSlots(door);

    now = GetEditDungeonPtr(isEventArea);
    if (now) { // Retail: empty loop
        for (j = 0; j < now->gimnum; j++) {
        }
    }

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;

        Slot(door, i) = new ccAnm;

        switch (type) {
        case 0: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 1: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 2: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 3: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;

        case 4: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 5: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 6: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 7: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 8:

        case 9: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd4ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        }
            ChangeDungeonClut(this, door[i]);
            break;
        }

        p[0] = pos[lvl][idx][0];
        p[1] = pos[lvl][idx][1];
        p[2] = 0.0f;
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = rotate[lvl][idx];

        sceVu0CopyMatrix(m, coord->matrix);
        sceVu0RotMatrix(m, m, rot);
        sceVu0TransMatrix(m, m, p);
        sceVu0CopyMatrix(door[i]->matrix, m);

        door[i]->matCalcSW = 1;

        doorFlag = 1;
        stillOpenDoor = 1;
        {
            PcFixedDtScope fixed;
            for (j = 0; j < static_cast<int>(door[i]->anmChunk->frameMax); j++) {
                door[i]->AnimateForward();
            }
        }

        door[i]->HitEnable(1);
        door[i]->SetHitMatrix();

        if (worldman->clutType == 3) {
            ChangeDungeonAnmClut(this, door[i]);
        }
        if (worldman->clutType == 4) {
            ChangeDungeonAnmClut(this, door[i]);
        }
    }
}

void DUNGEON::CloseDoor(int lvl, int idx)
{
    int i;
    ccSubstSearchResult result;
    ccCoord* coord;
    sceVu0FVECTOR p;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m;

    const char* doorname[1] = { "OBJ_0pae0_*" };

    lockNum = 0;
    lockOff = 0;
    doorAnm = 0;
    doorFlag = 0;

    room[lvl][idx]->GetSubstAdrs(doorname[0], &result);

    lockNum = result.entries.size();

    ClearSlots(door);

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;

        Slot(door, i) = new ccAnm;

        switch (type) {
        case 0: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 1: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 2: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 3: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;

        case 4: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd1ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 5:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd2ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 6:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd3ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 7:

        {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd5ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        } break;
        case 8:

        case 9: {
            ccAnmChunk* anm = (ccAnmChunk*)ccs->GetChunkAdrsF("ANM_sd4ae0_a", 0);
            door[i]->SetAnm(anm, 0);
        }
            ChangeDungeonClut(this, door[i]);
            break;
        }

        p[0] = pos[lvl][idx][0];
        p[1] = pos[lvl][idx][1];
        p[2] = 0.0f;
        rot[0] = 0.0f;
        rot[1] = 0.0f;
        rot[2] = rotate[lvl][idx];

        sceVu0CopyMatrix(m, coord->matrix);
        sceVu0RotMatrix(m, m, rot);
        sceVu0TransMatrix(m, m, p);
        sceVu0CopyMatrix(door[i]->matrix, m);

        door[i]->matCalcSW = 1;

        door[i]->AnimateForward();

        door[i]->HitEnable(1);
        door[i]->SetHitMatrix();

        if (worldman->clutType == 3) {
            ChangeDungeonAnmClut(this, door[i]);
        }
        if (worldman->clutType == 4) {
            ChangeDungeonAnmClut(this, door[i]);
        }
    }
}

void DUNGEON::RoomSelect(float* nxt, int floor, int block)
{
    int ret;
    ccCoord* coord;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR dmy;
    sceVu0FVECTOR lp;
    sceVu0FVECTOR rot;
    ccSubstSearchResult result;
    sceVu0FMATRIX m;

    roomEnterFlag = 1;
    mapHideFlag = 2;
    SetMapStatus(ccMenu, 3);

    p[0] = pos[floor][block][0];
    p[1] = pos[floor][block][1];
    p[2] = 0.0f;

    level = floor;

    sceVu0CopyVector(nxt, p);

    switch (isEventArea) {
    case 71:
        ret = EventRoomType(edit, floor, block);
        switch (ret) {
        case 30:
            worldman->specialRoom = 0;
            room[floor][block]->SetTransMatrix(p);
            room[floor][block]->AnimateForward();
            coord = (ccCoord*)room[floor][block]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            return;
        }
        break;
    case 77:

        ret = EventRoomType(edit, floor, block);
        switch (ret) {
        case 31:
            worldman->specialRoom = 0;
            room[floor][block]->SetTransMatrix(p);
            room[floor][block]->AnimateForward();
            coord = (ccCoord*)room[floor][block]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            return;
        }
        break;
    }

    result.entries.clear();
    room[floor][block]->GetSubstAdrs("OBJ_w_0g10_*", &result);
    if (result.entries.empty()) {
        room[floor][block]->GetSubstAdrs("OBJ_0pae0_*", &result);
    }
    if (result.entries.empty()) {
        return;
    }

    coord = (ccCoord*)result.entries[0].adrs;

    rot[0] = 0.0f;
    rot[1] = 0.0f;
    rot[2] = worldman->dungeon[game->GetDungeon()]->rotate[floor][block];

    lp[0] = 0.0f;
    lp[1] = -200.0f;
    lp[2] = 0.0f;
    lp[3] = 1.0f;

    coord->GetWorldPos(p);
    sceVu0UnitMatrix(m);
    sceVu0RotMatrix(m, m, rot);
    sceVu0ApplyMatrix(lp, coord->lwMatrix, lp);
    sceVu0CopyVector(nxt, lp);
}

int DUNGEON::GetNearDoorPosition(float* nxt, float* now, int floor, int block)
{
    int i;
    ccCoord* coord;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR doorPos;

    ccSubstSearchResult result;
    float dist;
    dist = 12000.0f;

    p[0] = pos[floor][block][0];
    p[1] = pos[floor][block][1];
    p[2] = 0.0f;

    sceVu0CopyVector(nxt, now);

    result.entries.clear();
    room[floor][block]->GetSubstAdrs("OBJ_w_0g10_*", &result);
    if (result.entries.empty()) {
        room[floor][block]->GetSubstAdrs("OBJ_0pae0_*", &result);
    }
    if (result.entries.empty()) {
        return 0;
    }

    for (i = 0; i < std::ssize(result.entries); i++) {
        coord = (ccCoord*)result.entries[i].adrs;
        coord->GetWorldPos(p);

        if (!(dist <= ccGetDist(now, p))) {
            dist = ccGetDist(now, p);
            sceVu0CopyVector(doorPos, p);
        }
    }
    // Retail bug: doorPos is unset if no door is within 12000
    sceVu0CopyVector(nxt, doorPos);
    return 1;
}

static inline int MapHere(DUNGEON* d, int y, int x)
{
    return d->realmap[d->level][x][y].here;
}

static inline int MapNext(DUNGEON* d, int y, int x)
{
    return d->realmap[d->level][x][y].next;
}

static inline unsigned char MapDir(DUNGEON* d, int y, int x)
{
    return d->realmap[d->level][x][y].d;
}

// Online (port/game/net_presence.cpp: a member brought to the leader's room for a scene): the floor's
// rooms let go and a door that leads into `target` in `door`, for WORLD_MAN::Enter to go through as if
// Kite had touched it. 0: no such door, or a room this save may not enter or that leads out to a stage.
int PC_DungeonDoorInto(DUNGEON* d, int target, float* door)
{
    const int level = d->level;
    if (target < 0 || target >= d->NoRoom()) {
        return 0;
    }
    if (EventRoomType(d->edit, level, target)) {
        const int area = d->isEventArea;
        if (area == 27 || area == 46 || area == 66 || area == 47 || area == 73 || area == 108
            || saveData->CheckAreaBan(area == 16 || area == 91 ? 108 : area, game->GetDungeon(), level, target)) {
            return 0;
        }
    }
    const auto& map = d->realmap[level];
    for (int x = 0; x < map.Width(); x++) {
        for (int y = 0; y < map.Height(); y++) {
            const MAP_INFO& cell = map[x][y];
            if (!cell.d || cell.here == target || cell.here >= d->NoRoom() || cell.next != target) {
                continue;
            }
            if (d->isEventArea) { // (an exit with a warp leads elsewhere: GotoNextRoom)
                const ROOMDATA* r = FindEditRoom(d->edit, level, cell.here);
                if (r && ((cell.next == r->next0 && r->nFlag) || (cell.next == r->next1 && r->sFlag) || (cell.next == r->next2 && r->wFlag) || (cell.next == r->next3 && r->eFlag))) {
                    continue;
                }
            }
            sceVu0CopyVector(door, plw.pw->pos);
            door[0] = (x + 0.5f) * DUNGEON::kCellUnits;
            door[1] = (y + 0.5f) * DUNGEON::kCellUnits;
            for (int i = 0; i < d->room.Height(); i++) {
                if (d->room[level][i]) {
                    d->room[level][i]->HitDisable();
                    d->DeleteRoom(level, i);
                }
            }
            return 1;
        }
    }
    return 0;
}

int DUNGEON::GotoNextRoom(float* nxt, float* now)
{
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR dmy;
    ccCoord* coord;
    ROOMDATA* roomdata;
    int ret;
    int here;
    int next;
    unsigned char direc;
    float blocksize = kCellUnits;
    ccDummyPosRotChunk* dmyPosRot;
    PC_RoomTime("request: a door touched");
    here = MapHere(this, (int)(now[1] / blocksize), (int)(now[0] / blocksize));
    next = MapNext(this, (int)(now[1] / blocksize), (int)(now[0] / blocksize));
    direc = MapDir(this, (int)(now[1] / blocksize), (int)(now[0] / blocksize));

    p[0] = pos[level][here][0];
    p[1] = pos[level][here][1];
    worldman->SetPrevRoom(p);

    if (room[level][here]) { // (the port: PC_DungeonDoorInto has let go of the rooms)
        room[level][here]->HitDisable();

        DeleteRoom(level, here);
    }

    worldman->specialRoom = -1;

    if (next == NoRoom() && UpRoom[level] == here) {
        mapHideFlag = 1;
        SetMapStatus(ccMenu, 3);

        if (level != 0) {
            sceVu0CopyVector(nxt, startpos[level - 1][1]);
            SetRoom(level - 1, DownRoom[level - 1]);
        }

        roomEnterFlag = 1;
        return NoRoom(); // up the stairs
    }
    if (next == NoRoom() && DownRoom[level] == here) {
        mapHideFlag = 1;
        SetMapStatus(ccMenu, 3);

        if (type == 8 || type == 9) {
            return -1;
        }
        sceVu0CopyVector(nxt, startpos[level + 1][0]);

        SetRoom(level + 1, UpRoom[level + 1]);
        roomEnterFlag = 1;
        return -1;
    }

    switch (isEventArea) {
    case 23:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 25:
            if (saveData->CheckAreaBan(23, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_3_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 25:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 25:
        case 28:

            if (saveData->CheckAreaBan(25, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_4_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 48:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 29:

            if (saveData->CheckAreaBan(48, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se2_2_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 71:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 30:
            if (saveData->CheckAreaBan(71, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_1_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 77:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 31:
            if (saveData->CheckAreaBan(77, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_3_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 101:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 32:
            if (saveData->CheckAreaBan(101, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            worldman->specialRoom = 0;

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se4_2_1a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();
            {
                // The room light now only sets the world light direction
                ccDistantLight* light = (ccDistantLight*)room[level][next]->GetSubstAdrsF("LGT_se4_2lig1", false);
                sceVu0FVECTOR dirc = { 0.0f, 1.0995574f, 0.7853982f, 0.0f };

                light->GetDirc(dirc);
                worldman->SetLightDirc(dirc);
            }

            coord = (ccCoord*)room[level][next]->GetSubstAdrsF("OBJ_user_point", false);
            coord->GetWorldPos(dmy);
            sceVu0CopyVector(nxt, dmy);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 16:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 26:
            if (saveData->CheckAreaBan(108, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se1_7sh2a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();

            delete room[level][next];
            room[level][next] = 0;
            goto offset;
        default:
            goto normal;
        }
    case 91:
        ret = EventRoomType(edit, level, next);
        switch (ret) {
        case 35:
            if (saveData->CheckAreaBan(108, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }

            p[0] = pos[level][next][0];
            p[1] = pos[level][next][1];

            room[level][next] = new ccAnm;
            {
                ccAnmChunk* anm = (ccAnmChunk*)spccs->GetChunkAdrsF("ANM_se3_5_2a", 0);
                room[level][next]->SetAnm(anm, 0);
            }
            room[level][next]->SetTransMatrix(p);
            room[level][next]->AnimateForward();

            dmyPosRot = (ccDummyPosRotChunk*)spccs->GetChunkAdrsF("DMY_marker01", 0);

            sceVu0CopyVector(nxt, dmyPosRot->pos);
            sceVu0AddVector(nxt, nxt, p);
            delete room[level][next];
            room[level][next] = 0;
            break;
        default:
            goto normal;
        }
        break;
    case 27:
    case 46:
    case 66:
    case 47:
    case 73:
    case 108:

        ret = EventRoomType(edit, level, next);
        if (ret) {
            if (saveData->CheckAreaBan(isEventArea, game->GetDungeon(), level, next)) {
                SetRoom(level, here);
                return -100;
            }
            if (isEventArea == 66) {
                saveData->SetAreaBan(isEventArea, game->GetDungeon(), level, next);
            }
            return -255;
        }
        goto normal;
    default:
        goto normal;
    }
    goto enter;
normal:
    worldman->warpFlag = 0;

    if (isEventArea && (isEventArea != 88 || !(saveData->eventFlag[260] & 0x4000000000000000L))) {
        roomdata = FindEditRoom(edit, level, here);
        // Each exit's warp flag is a 1-based warp point index; retail tested the east and
        // west flags crosswise, reading warpPoint[-1] when only one of them was set.
        const auto warpTo = [&](int flag) {
            if (flag <= 0 || flag > std::ssize(worldman->warpPoint)) {
                return false;
            }
            sceVu0CopyVector(nxt, worldman->warpPoint[flag - 1].pos);
            if (isEventArea == 52) {
                nxt[3] = 0.0f;
            }
            next = worldman->warpPoint[flag - 1].block;
            worldman->warpFlag = 1;
            return true;
        };
        const int exits[][2] = {
            { roomdata->next0, roomdata->nFlag },
            { roomdata->next1, roomdata->sFlag },
            { roomdata->next2, roomdata->wFlag },
            { roomdata->next3, roomdata->eFlag },
        };
        int exitFlag = 0;
        for (const auto& exit : exits) {
            if (next == exit[0] && exit[1]) {
                exitFlag = exit[1];
                break;
            }
        }
        if (!warpTo(exitFlag)) {
            goto offset;
        }
    }
    else {
        goto offset;
    }
    goto enter;
offset:
    sceVu0CopyVector(nxt, now);
    switch (direc) {
    case 2:
        nxt[1] += 1125.0f;

        nxt[3] = 3.1415927f;
        break;
    case 1:
        nxt[1] -= 1125.0f;

        nxt[3] = 0.0f;
        break;
    case 8:
        nxt[0] += 1125.0f;

        nxt[3] = 1.5707964f;
        break;
    case 4:
        nxt[0] -= 1125.0f;

        nxt[3] = -1.5707964f;
        break;
    }
    PC_RoomDoorTaken(nxt); // (port: seamless door changes, pc_room.h)
enter:

    SetRoom(level, next);
    roomEnterFlag = 1;

    return next & 0xFF;
}

#define SET_TEXTURE_DATA(dst, tex) (dst) = (tex)->bltData ? (unsigned char*)(tex)->bltData->dataAdrs : nullptr;

// Copies the explored minimap pixels into TEX_xdsmap02, mirrored in x, inside its margin. The
// texture's own size bounds the copy, so a larger texture shows a larger map.
void DUNGEON::BlitMiniMap(bool fillEmpty)
{
    ccTexChunk* tex = (ccTexChunk*)ccs->GetChunkAdrsF("TEX_xdsmap02", 0);
    unsigned char* texp;
    SET_TEXTURE_DATA(texp, tex)
    if (!texp) {
        return;
    }
    const imoq::Grid<unsigned char>& map = smallmap[level];
    const int w = tex->w;
    const int h = tex->h;
    const int n = std::min({ mapPixels, w - kMapMargin, h - kMapMargin });
    for (int j = 0; j < n; j++) {
        unsigned char* row = texp + (h - 1 - (j + kMapMargin)) * w + kMapMargin;
        for (int i = 0; i < n; i++) {
            unsigned char& texel = row[n - 1 - i];
            switch (map[i][j]) {
            case 1:
                texel = 0xFF;
                break;
            case 2:
                texel = 0xFE;
                break;
            case 3:
                texel = 0xFD;
                break;
            case 4:
                texel = 0xFB;
                break;
            default:
                if (fillEmpty) {
                    texel = 1;
                }
                break;
            }
        }
    }
    PC_VkInvalidateTex(tex->bltData); // map pixels rewritten in place
}

// World position to minimap pixel, mirrored in x like the minimap image
static inline int MapPixelX(const DUNGEON* d, float x)
{
    return d->mapPixels - static_cast<int>(x / DUNGEON::kMapPixelUnits);
}

static inline int MapPixelY(float y)
{
    return static_cast<int>(y / DUNGEON::kMapPixelUnits);
}
void PC_UiMapBegin(int kind); // port/game/ui_map.cpp: UI mods' game.map
void PC_UiMapKite(float x, float y, float sx, float sy);
void PC_UiMapIcon(int kind, float x, float y, int index, const char* name, const float* pos, int faded);
void PC_UiMapRoom(float x, float y);
int PC_NetCircleUsedAt(const float* pos); // port/game/net_enemies.cpp: a portal the mmo server has cleared

void DUNGEON::DrawMap()
{
    static float r = 0.0f;
    static float alpharate = 0.7f;
    int i;
    int x;
    int y;
    int sx;
    int sy;
    int idol;
    int tx;
    int ty;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    int alpha;
    sceVu0FVECTOR d;
    ccEntryObj* temp;

    if (worldman->dungeonMapMode != 1 && worldman->specialRoom == -1) {
        if (mapHideFlag != 0) {
            BlitMiniMap(true);

            if (mapHideFlag != 2 && !eventMng->puppetShow) {
                SetMapStatus(ccMenu, 1);
            }

            mapHideFlag = 0;
        }

        map->transp = worldman->GetMapAlpha();
        map1->transp = worldman->GetMapAlpha();
        map2->transp = worldman->GetMapAlpha();
        map3->transp = worldman->GetMapAlpha();
        kanji[0]->transp = worldman->GetMapAlpha();
        ccRotate(r, 0.31415927f * PC_DtScale());
        alpha = (int)(64.0f * cosf(r)) + 80;
        if (alpha > 128) {
            alpha = 128;
        }

        sceVu0CopyVector(p, plw.pw->pos);
        sx = MapPixelX(this, p[0]);
        sy = MapPixelY(p[1]);
        sx = (float)(sx * 2) - 80.0f;
        sy = (float)(sy * 2) - 80.0f;
        sceVu0CopyVector(d, plw.pw->dirc);
        PC_UiMapBegin(3);
        PC_UiMapKite(((float)mapPixels - p[0] / kMapPixelUnits) * 2.0f - sx, p[1] / kMapPixelUnits * 2.0f - sy, -2.0f / kMapPixelUnits, 2.0f / kMapPixelUnits); // (as the icons: MapPixelX * 2 - sx)
        for (i = 0; i < roomsPerFloor; i++) {
            if (minimap[level][i].flag == 1) {
                PC_UiMapRoom(pos[level][i][0], pos[level][i][1]);
            }
        }
        temp = g_entCtrl->mcHead;
        map1->rot = 0.0f;
        map1->SetCenter(0.0f, 0.0f);
        map1->SetTexPos(239, 1, 1);
        map1->SetTexelSize(4, 4);
        map1->SetDrawSize(4.0f, 4.0f);
        while (temp) {
            // (one the mmo server has cleared isn't drawn: its room may not be loaded to take it away)
            if (temp->entParam.floor == level && minimap[level][temp->entParam.block].flag == 1 && !PC_NetCircleUsedAt(temp->entParam.pos)) {
                tx = temp->entParam.pos[0];
                ty = temp->entParam.pos[1];
                x = mapPixels - tx / kMapPixelUnits;
                y = ty / kMapPixelUnits;
                x *= 2;
                y *= 2;
                x -= 1;
                if (tx % kMapPixelUnits > kMapPixelUnits * 2 / 3) {
                    x -= 2;
                }

                if (ty % kMapPixelUnits <= kMapPixelUnits * 2 / 3) {
                    y -= 2;
                }

                map1->SetPos(x - sx, y - sy);
                map1->SetAlpha(128);
                map1->MakePacket(0, 1);
                PC_UiMapIcon(1, x - sx + 2, y - sy + 2, 0, 0, temp->entParam.pos, 0); // (a portal)
            }

            temp = temp->next;
        }

        temp = g_entCtrl->gimHead;
        map1->rot = 0.0f;
        map1->SetCenter(0.0f, 0.0f);
        map1->SetTexPos(243, 1, 1);
        map1->SetTexelSize(4, 4);
        map1->SetDrawSize(4.0f, 4.0f);
        while (temp) {
            if (temp->entParam.floor == level && minimap[level][temp->entParam.block].flag == 1) {
                idol = 0;
                if (temp->entParam.id >= 38 && temp->entParam.id < 45) {
                    idol = 1;
                }

                if (temp->entParam.id <= 5 || temp->entParam.id == 17 || idol == 1) {
                    tx = temp->entParam.pos[0];
                    ty = temp->entParam.pos[1];
                    x = mapPixels - tx / kMapPixelUnits;
                    y = ty / kMapPixelUnits;
                    x *= 2;
                    y *= 2;
                    x -= 1;
                    if (tx % kMapPixelUnits > kMapPixelUnits * 2 / 3) {
                        x -= 2;
                    }

                    if (ty % kMapPixelUnits <= kMapPixelUnits * 2 / 3) {
                        y -= 2;
                    }

                    if ((temp->entParam.id != 17 && idol != 1) || temp->entParam.param[2]) {
                        PC_UiMapIcon(2, x - sx + 2, y - sy + 2, temp->entParam.id, 0, temp->entParam.pos, 0); // (named by its kind: ui_map.cpp)
                    }
                    map1->SetPos(x - sx, y - sy);
                    map1->SetAlpha(128);
                    if (temp->entParam.id == 17 || idol == 1) {
                        if (temp->entParam.param[2]) {
                            map1->MakePacket(0, 1);
                        }
                    }
                    else {
                        map1->MakePacket(0, 1);
                    }
                }
            }

            temp = temp->next;
        }

        if (UpRoom[level] != NoRoom() && minimap[level][UpRoom[level]].flag == 1) {
            x = MapPixelX(this, startpos[level][0][0]);
            y = MapPixelY(startpos[level][0][1]);
            map1->SetTexPos(PC_LocPicture(233, 54, 104, 205, 147), PC_LocPicture(45, 245, 245, 245, 245), 1);
            map1->SetTexelSize(PC_LocPicture(14, 35, 30, 20, 40), 10);
            map1->SetDrawSize(PC_LocPicture(14.0f, 35.0f, 30.0f, 20.0f, 40.0f), 10.0f);
            map1->SetPos(x * 2 - sx, y * 2 - sy);
            map1->rot = 0.0f;
            map1->SetCenter(PC_LocPicture(-6.0f, -17.0f, -15.0f, -10.0f, -20.0f), -5.0f);
            map1->SetAlpha(alpha);
            if (type != 8 && type != 9) {
                map1->MakePacket(0, 1);
            }
            if (type != 8 && type != 9) {
                PC_UiMapIcon(3, x * 2 - sx, y * 2 - sy, 0, 0, startpos[level][0], 0); // (the way up)
            }
        }

        if (DownRoom[level] != NoRoom() && minimap[level][DownRoom[level]].flag == 1) {
            x = MapPixelX(this, startpos[level][1][0]);
            y = MapPixelY(startpos[level][1][1]);
            map1->SetTexPos(PC_LocPicture(225, 56, 113, 205, 151), PC_LocPicture(19, 229, 229, 227, 229), 1);
            map1->SetTexelSize(PC_LocPicture(29, 30, 12, 20, 33), PC_LocPicture(10, 10, 10, 12, 10));
            map1->SetDrawSize(PC_LocPicture(29.0f, 30.0f, 12.0f, 20.0f, 33.0f), PC_LocPicture(10.0f, 10.0f, 10.0f, 12.0f, 10.0f));
            map1->SetPos(x * 2 - sx, y * 2 - sy);
            map1->rot = 0.0f;
            map1->SetCenter(PC_LocPicture(-15.0f, -15.0f, -6.0f, -10.0f, -16.0f), -5.0f);
            map1->SetAlpha(alpha);
            map1->MakePacket(0, 1);
            PC_UiMapIcon(4, x * 2 - sx, y * 2 - sy, 0, 0, startpos[level][1], 0); // (the way down)
        }

        if (type == 8 || type == 9) {
            temp = g_entCtrl->gimHead;
            for (i = 0; i < g_entCtrl->gimNum; i++) {
                if (temp->entParam.id == 20 && minimap[level][temp->entParam.block].flag == 1) {
                    x = MapPixelX(this, temp->entParam.pos[0]);
                    y = MapPixelY(temp->entParam.pos[1]);
                    map1->rot = 0.0f;
                    map1->SetCenter(0.0f, 0.0f);
                    map1->SetTexPos(225, 70, 1);
                    map1->SetTexelSize(18, 18);
                    map1->SetDrawSize(18.0f, 18.0f);
                    map1->SetPos(x * 2 - 9 - sx, y * 2 - 9 - sy);
                    map1->SetAlpha(128);
                    map1->MakePacket(0, 1);
                    PC_UiMapIcon(2, x * 2 - sx, y * 2 - sy, 20, 0, temp->entParam.pos, 0);
                    break;
                }

                temp = temp->next;
            }
        }

        map3->SetTexPos(0, 0, 1);
        map3->SetTexelSize(16, 16);
        map3->SetDrawSize(16.0f, 16.0f);
        map3->SetPos(80.0f, 80.0f);
        map3->rot = d[2];
        map3->SetCenter(-8.0f, -4.0f);
        map3->SetAlpha(alpha);
        map3->ctrl |= 0x40;
        if (!imoq_hud_hidden(PC_HUD_MAP_ARROW)) // (a UI mod draws its own: docs/ui-mods.md)
            map3->MakePacketS(0, 1);
        map3->ctrl &= ~0x40;
        map->SetTexPos(0, 0, 1);
        const int mapTexels = mapPixels + 2 * kMapMargin;
        map->SetDrawSize(2.0f * mapTexels, 2.0f * mapTexels);
        map->SetTexelSize(mapTexels, mapTexels);
        map->SetPos(-2 * kMapMargin - sx, -2 * kMapMargin - sy);
        map->SetAlpha(64.0f * alpharate);
        map->MakePacket(0, 1);
        map2->SetTexPos(0, 0, 1);
        map2->SetDrawSize(2.0f * mapTexels, 2.0f * mapTexels);
        map2->SetTexelSize(mapTexels, mapTexels);
        map2->SetPos(-2 * kMapMargin - sx, -2 * kMapMargin - sy);
        map2->SetAlpha(128);
        map2->MakePacket(0, 1);
        map3->SendPacketS();
        map1->SendPacketS();
        map2->SendPacket();
        map->SendPacket();
        worldman->SetActiveLayer(1);
        if (type != 8 && type != 9) {
            kanji[0]->SetPos(350.0f, 34.0f);
            kanji[0]->SetColor(7);
            char floorLabel[16];
            imoq::FormatText(floorLabel, "B %d", level + 1);
            kanji[0]->Disp(floorLabel, -1, 1.0f, 1.0f);
        }
    }
}

void DUNGEON::MoveDoor(int here)
{
    int i;
    ccObj* obj;
    sceVu0FVECTOR n = { 0.0f, 0.0f, -1.0f, 1.0f };

    doorAnm = ccCheckActiveObject();
    if (room[level][here]) {
        for (i = 0; i < std::ssize(door); i++) {
            if (door[i]) {
                if (!stillOpenDoor) {
                    if (doorAnm) {
                        if (!doorFlag) {
                            sceVu0CopyVector(n, door[i]->matrix[3]);
                            PlayDoorSound(type, n);
                        }

                        lockOff = door[i]->AnimateForward();
                        door[i]->HitEnable(1);
                        if (type != 3 && type != 7 && type != 8 && type != 9) {
                            door[i]->SetHitMatrix();
                        }

                        if (lockOff) {
                            if (type != 0 && type != 1 && type != 4 && type != 5 && type != 2 && type != 6) {
                                obj = (ccObj*)door[i]->GetSubstAdrsF("OBJ_w_9e20_", false);
                                DisableObjectHit(obj);
                            }
                        }
                    }
                    else {
                        // CloseStart stays at its start until the next tick: the sound is for the first frame to see it.
                        static unsigned char pcCloseSounded[4];
                        if (CloseStart == static_cast<int>(door[i]->GetAnmFrameMax())) {
                            if (!pcCloseSounded[i]) {
                                sceVu0CopyVector(n, door[i]->matrix[3]);
                                PlayDoorSound(type, n);
                            }
                            pcCloseSounded[i] = PC_DynamicTimestepActive();
                        }
                        else {
                            pcCloseSounded[i] = 0;
                        }

                        if (CloseStart) {
                            obj = (ccObj*)door[i]->GetSubstAdrsF("OBJ_w_9e20_", false);
                            sceVu0CopyVector(n, obj->matrix[3]);
                            n[2] = n[2] - 6.4f * PC_DtScale();
                            obj->SetTransMatrix(n);
                            door[i]->HitEnable(1);
                            door[i]->SetHitMatrix();
                        }
                    }
                }

                door[i]->Draw();
            }
        }

        if (doorAnm) {
            doorFlag = 1;
        }
        if (!PC_IsFixedTick()) {
            return;
        }

        if (CloseStart == 1) {
            SetDoor(level, here);
        }

        if (CloseStart) {
            CloseStart--;
        }
    }
}

int DUNGEON::MakeMiniMap(int here)
{
    int i;
    int j;
    int sx;
    int sy;
    int step = 0;
    float x = 0.0f;
    float y = 0.0f;
    float length;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR p2 = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (here >= roomsPerFloor) {
        return 0;
    }

    if (!minimap[level][here].flag) {
        minimap[level][here].flag = 1;
        p[0] = pos[level][here][0];
        p[1] = pos[level][here][1];
        p[2] = 1500.0f;
        p2[0] = pos[level][here][0];
        p2[1] = pos[level][here][1];
        p2[2] = -500.0f;
        if (!EventRoomType(edit, level, here)) {
            switch (minimap[level][here].size) {
            case 0:
                x = 150.0f + (p[0] - 1800.0f);
                y = 15.0f + (150.0f + (p[1] - 1800.0f));
                step = 12;
                break;
            case 1:
                x = 150.0f + (p[0] - 3300.0f);
                y = 15.0f + (150.0f + (p[1] - 3300.0f));
                step = 22;
                break;
            case 2:
                x = 150.0f + (p[0] - 6300.0f);
                y = 15.0f + (150.0f + (p[1] - 6300.0f));
                step = 42;
                break;
            }
        }
        else {
            x = 150.0f + (p[0] - 6300.0f);
            y = 15.0f + (150.0f + (p[1] - 6300.0f));
            step = 82;
        }

        p[1] = y;
        p2[1] = y;
        for (j = 0; j < step; j++) {
            p[0] = x;
            p2[0] = x;
            for (i = 0; i < step; i++) {
                sx = (int)((p[0] - 150.0f) / kMapPixelUnits);
                sy = (int)((p[1] - 165.0f) / kMapPixelUnits);
                if (smallmap[level].Contains(sx, sy) && (length = ccHitCheckLM(p, p2, 0xFFFFFFFF)) != -1.0f) {
                    if (!smallmap[level][sx][sy]) {
                        if (hitResultNearest.face.attlibute & 0x20000) {
                            smallmap[level][sx][sy] = 3;
                        }
                        else if (hitResultNearest.face.attlibute & 0x80000) {
                            smallmap[level][sx][sy] = 2;
                        }
                        else if ((hitResultNearest.face.attlibute & 0xF0F0F0) == 0xC0C0) {
                            smallmap[level][sx][sy] = 4;
                        }
                        else if ((hitResultNearest.face.attlibute & 0xF0F0F0) == 0x303030) {
                            smallmap[level][sx][sy] = 0;
                        }
                        else {
                            smallmap[level][sx][sy] = 1;
                        }
                    }
                }

                p[0] += 300.0f;
                p2[0] += 300.0f;
                p[2] = 1500.0f;
                p2[2] = -500.0f;
            }

            p[1] += 300.0f;
            p2[1] += 300.0f;
        }

        return 1;
    }

    return 0;
}

void DUNGEON::DrawEff()
{
    int i;
    for (i = 0; i < std::ssize(fire); i++) {
        if (fire[i]) {
            fire[i]->Move();
            fire[i]->Draw();
        }
    }

    for (i = 0; i < std::ssize(roomlight); i++) {
        if (roomlight[i]) {
            roomlight[i]->Draw();
        }
    }

    if ((type == 8 || type == 9) && (worldman->GetTime() == 2 || ishack == 3 || saveData->crisis == 1) && !(saveData->eventFlag[314] & 0x4000000000000000L)) {
        for (i = 0; i < std::ssize(firefly); i++) {
            firefly[i]->Move();
            firefly[i]->Draw();
        }
    }

    if (tree) {
        tree->AnimateForward();
        tree->Draw();

        for (i = 0; i < std::ssize(leaf); i++) {
            leaf[i]->Move();
            leaf[i]->Draw();
        }
    }
}

void DUNGEON::DrawWater()
{
    static float u = 0.0f;

    if (water[0]) {
        water[0]->AnimateForward();
        water[1]->AnimateForward();
        water[2]->AnimateForward();

        SetUVOf(water[1], u, 0.0f, 2);
        SetUVOf(water[2], 0.0f, u, 1);

        u = 0.005f * PC_DtScale() + u;
        if (u >= 1.0f) {
            u = 0.0f;
        }

        waterUVModifi((ccObj*)water[0]->GetSubstAdrsF("OBJ_f_8s40_", false));
        worldman->SetActiveLayer(1);
        water[1]->Draw();
        water[2]->Draw();
        worldman->SetActiveLayer(6);
        water[0]->Draw();
        worldman->refLayer->MakePacketDrawBuffTrans(texChunk);
    }
}

void DUNGEON::DrawBG(int here)
{
    static float v = 0.0f;
    sceVu0FVECTOR BGPos;
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };
    static sceVu0FVECTOR rot2 = { 0.0f, 0.0f, 0.0f, 1.0f };
    static sceVu0FVECTOR rot3 = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR scale;
    ccMaterial* mat = nullptr;
    if (type == 8 || type == 9) {
        BGPos[0] = pos[level][here][0];
        BGPos[1] = pos[level][here][1];
        BGPos[2] = 0.0f;

        if (type == 8) {
            switch (worldman->GetBG()) {
            case 0:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp7bac1", 0);
                break;
            case 1:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp7bac2", 0);
                break;
            case 2:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp7bac3", 0);
                break;
            case 3:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp7bac4", 0);
                break;
            }
            mat->v = Ftoi12(v) - mat->chunk->cropV;
            mat->ScrollV = 0.003f;
            v += mat->ScrollV * PC_DtScale();
            if (!(v <= 1.0f)) {
                v -= 1.0f;
            }
        }
        if (type == 9) {
            switch (worldman->GetBG()) {
            case 0:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp9dat1_3", 0);
                break;
            case 1:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp9dat2_3", 0);
                break;
            case 2:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp9dat3_3", 0);
                break;
            case 3:
                mat = (ccMaterial*)ccs->GetSubstAdrsF("MAT_sfp9dat4_3", 0);
                break;
            }
            mat->v = Ftoi12(v) - mat->chunk->cropV;
            v += 0.003f * PC_DtScale();
            if (!(v <= 1.0f)) {
                v -= 1.0f;
            }
        }

        switch (minimap[level][here].size) {
        case 0:
            scale[0] = scale[1] = scale[2] = 0.5f;
            break;
        case 1:
            scale[0] = scale[1] = scale[2] = 1.0f;
            break;
        case 2:
            scale[0] = scale[1] = scale[2] = 1.5f;
            break;
        }

        ccLayer::active = worldman->bgLayer[0];
        BG[0]->SetMatrix_PosRotZYXScale(BGPos, rot, scale);
        BG[0]->Draw();

        ccLayer::active = worldman->bgLayer[1];
        BG[1]->SetMatrix_PosRotZYXScale(BGPos, rot, scale);
        BG[1]->Draw();

        ccLayer::active = worldman->bgLayer[2];
        BG[2]->SetMatrix_PosRotZYXScale(BGPos, rot2, scale);
        BG[2]->Draw();

        ccLayer::active = worldman->bgLayer[3];
        BG[3]->SetMatrix_PosRotZYXScale(BGPos, rot3, scale);
        BG[3]->Draw();

        if (type == 9) {
            ccLayer::active = worldman->bgLayer[4];
            BG[4]->SetMatrix_PosRotZYXScale(BGPos, rot2, scale);
            BG[4]->Draw();
        }
    }
}

void DUNGEON::Draw()
{
    int i;
    int xp;
    int yp;
    int ret;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0IVECTOR pos2d;
    sceVu0FVECTOR postmp;
    int here;
    unsigned int bgcol;

    GetRoom2DPos(pos2d);
    sceVu0CopyVector(p, plw.pw->pos);
    xp = (int)(p[0] / kCellUnits);
    yp = (int)(p[1] / kCellUnits);
    here = realmap[level][xp][yp].here;
    worldman->Get2DPos(p, postmp);
    DrawBG(here);
    worldman->SetActiveLayer(1);
    DrawWater();
    worldman->SetActiveLayer(3);
    DrawEff();
    worldman->SetActiveLayer(1);
    if (type == 9) {
        objTexGrp->LockBlt();
    }

    // Same order as the retail per-slot loop
    const int slots = std::max({ std::ssize(object), std::ssize(anmobj), std::ssize(anmobj2) });
    for (i = 0; i < slots; i++) {
        if (i < std::ssize(object) && object[i]) {
            object[i]->Draw();
        }
        if (i < std::ssize(anmobj) && anmobj[i]) {
            anmobj[i]->AnimateForward();
            anmobj[i]->Draw();
        }
        if (i < std::ssize(anmobj2) && anmobj2[i]) {
            anmobj2[i]->AnimateForward();
            anmobj2[i]->Draw();
        }
    }

    MoveDoor(here);
    worldman->SetActiveLayer(1);
    ret = MakeMiniMap(here);
    if (ret) {
        BlitMiniMap(false);
    }

    if (room[level][here]) {
        bgcol = ccSys->bgColor;
        if (fog != bgcol) {
            SetBgColor(ccSys, fog);
        }

        if (roomEnterFlag) {
            SetPathFindingMap();
            roomEnterFlag = 0;
        }

        PC_VkBeginRoom();
        room[level][here]->Draw();
        PC_VkEndTerrain();
    }

    if (blockObject) {
        blockObject->Draw();
    }

    if (type == 9) {
        objTexGrp->UnlockBlt();
        objTexGrp->MakePacketLoadData(ccLayer::active);
    }

    worldman->SetActiveLayer(1);
    if (!game->inBattle) {
        PC_HudBegin(1); // the HUD scale option: what is drawn over the map follows it
        DrawMap();
        PC_HudEnd();
    }

    worldman->SetActiveLayer(0);
}

void DUNGEON::SetCenter(float x, float y)
{
    center[0] = x;
    center[1] = y;
}

void DUNGEON::AddCenter(float x, float y)
{
    center[0] += x;
    center[1] += y;
}

float DUNGEON::GetHeight(float x, float y)
{
    return 0.0f;
}

void DUNGEON::GetStartPosition(float* p)
{
    sceVu0CopyVector(p, startpos[0][0]);
}

void DUNGEON::GetRoom2DPos(int* pos2d)
{
    int here;
    int size = 0;
    int ret;
    sceVu0FVECTOR tmp;

    here = game->block;

    ret = EventRoomType(edit, level, here);

    if (!ret) {
        switch (minimap[level][here].size) {
        case 0:
            size = 10;
            break;
        case 1:
            size = 20;
            break;
        case 2:
            size = 40;
            break;
        }
    }
    else {
        size = 80;
    }

    worldman->Get2DPos(pos[level][here], tmp);
    pos2d[0] = (int)tmp[0];
    pos2d[1] = (int)tmp[1];
    if (ret == 32) {
        size = 40;
    }

    pos2d[0] -= size / 2;
    pos2d[1] -= size / 2;
    pos2d[2] = size;
    if (pos2d[0] < 0) {
        pos2d[0] = 0;
    }

    if (pos2d[1] < 0) {
        pos2d[1] = 0;
    }
}

int DUNGEON::ShowMap()
{
    int now;
    sceVu0FVECTOR p = { 0.0f, 0.0f, 0.0f, 1.0f };
    int here;

    sceVu0CopyVector(p, plw.pw->pos);
    here = realmap[level][(int)(p[0] / kCellUnits)][(int)(p[1] / kCellUnits)].here;
    // All in one call: each room takes the place of Kite's until it is mapped, and one room a call
    // left the dungeon out of the picture when no menu hid it (an item used from a UI mod).
    DeleteRoom(level, here);
    for (now = 0; now < animIdx.Height(); now++) {
        if (animIdx[level][now].info && !minimap[level][now].flag) {
            SetRoom(level, now);
            MakeMiniMap(now);
            DeleteRoom(level, now);
        }
    }

    BlitMiniMap(false);
    SetRoom(level, here);
    return 1;
}

int DUNGEON::CheckEntryCircle(int lvl, int idx)
{
    int i;
    ROOMDATA* roomdata;
    if (!edit) {
        return 1;
    }

    for (i = 0; i < edit->gimnum; i++) {
        if (lvl == edit->gimname[i].floor && idx == edit->gimname[i].index) {
            switch (edit->gimname[i].type) {
            case 0:
                break;
            case 1:
                return 0;

            case 2:
                return 0;

            case 3:
                return 0;

            case 4:
                return 0;
            }
        }
    }

    roomdata = edit->roomname;
    for (i = 0; i < edit->roomnum; i++) {
        if (roomdata[i].eventFlag) {
            if (lvl == roomdata[i].floor && idx == roomdata[i].index) {
                return 0;
            }
        }
    }

    return 1;
}

int DUNGEON::CheckEntryItemBox(int lvl, int idx)
{
    int i;
    ROOMDATA* roomdata;

    if (!edit) {
        if (fieldrand(100) < 20) {
            return 0;
        }
        return 1;
    }
    for (i = 0; i < edit->gimnum; i++) {
        if (lvl == edit->gimname[i].floor && idx == edit->gimname[i].index) {
            switch (edit->gimname[i].type) {
            case 0:
                return 0;

            case 1:
                return 0;

            case 2:
                return 0;

            case 3:
                return 0;

            case 4:
                return 0;
            }
        }
    }

    roomdata = edit->roomname;
    for (i = 0; i < edit->roomnum; i++) {
        if (roomdata[i].eventFlag) {
            if (lvl == roomdata[i].floor && idx == roomdata[i].index) {
                return 0;
            }
        }
    }
    if (fieldrand(100) < 20) {
        return 0;
    }
    else {
        return 1;
    }
}

#include "pc_text.h"
#include "source/dungeon_registry.inc"
