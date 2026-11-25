#ifndef WORLD_H
#define WORLD_H

#include "libvu0.h"
#include "source/dungeon.h"
#include "source/field.h"
#include "source/fieldmesh.h"
#include "source/fobject.h"
#include "source/fractal.h"
#include "source/snow.h"
#include "source/tobj.h"

class FOBJECT_INFO_TABLE;
class ccAnm;
class ccBltGrpChunk;
class ccClump;
class ccDistantLight;
class ccEff;
class ccKanji;
class ccMask;
class ccObj;
class ccStream;
class ccTexChunk;

class RAIN {
public:
    /* 0x00 */ ccEff* eff;
    /* 0x04 */ ccEff* mark;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR pos2;
    /* 0x30 */ int anum;
    /* 0x34 */ int anum2;
    /* 0x38 */ int state;
    /* 0x3C */ int flag;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_RAIN[sizeof(RAIN) == 0x40 ? 1 : -1];
#endif

class THUNDER {
public:
    /* 0x00 */ ccEff* eff[4];
    /* 0x10 */ int cnt;
    /* 0x14 */ int type;
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_THUNDER[sizeof(THUNDER) == 0x18 ? 1 : -1];
#endif

class SMOKE2D {
public:
    /* 0x00 */ int x;
    /* 0x04 */ int y;
    /* 0x08 */ int speedX;
    /* 0x0C */ int speedY;
#ifdef PC_PORT
    float remX;
    float remY;
#endif
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_SMOKE2D[sizeof(SMOKE2D) == 0x10 ? 1 : -1];
#endif

class FOBJECT_INFO_TABLE {
public:
    /* 0x00 */ char* anmname;
    /* 0x04 */ char* clumpname;
    /* 0x08 */ int type;
    /* 0x0C */ int w;
    /* 0x10 */ int h;
    /* 0x14 */ int rotflag;
    /* 0x18 */ int flat;
}; /* size 0x1C */
#ifndef PC_PORT
typedef char check_size_FOBJECT_INFO_TABLE[sizeof(FOBJECT_INFO_TABLE) == 0x1C ? 1 : -1];
#endif

class FOBJECT_TABLE {
public:
    /* 0x00 */ FOBJECT_INFO_TABLE* p;
    /* 0x04 */ int num;
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_FOBJECT_TABLE[sizeof(FOBJECT_TABLE) == 0x8 ? 1 : -1];
#endif

// Field: 80x80 height grid drawn as 40x40 mesh chips
class WORLD {
public:
    /* 0x0000 */ int maxKeyObj;
    /* 0x0004 */ int maxBaseObj;
    /* 0x0008 */ int maxSubObj;
    /* 0x000C */ int maxTreeObj;
    /* 0x0010 */ int fieldType;
    /* 0x0014 */ int bgNum;
    /* 0x0018 */ int KeyObjNum;
    /* 0x001C */ int flag;
    /* 0x0020 */ int mountNum;
    /* 0x0024 */ int dungeonNum;
    /* 0x0028 */ int isEventArea;
    /* 0x002C */ int isHacked;
    /* 0x0030 */ int water;
    /* 0x0034 */ int snowfirst;
    /* 0x0038 */ SNOW* snow[200];
    /* 0x0358 */ int fireNum;
    /* 0x0360 */ sceVu0FVECTOR firePos[35];
    /* 0x0590 */ FIELD_MESH* chip[40][40];
    /* 0x1E90 */ FOBJECT* fobj[40][40];
    /* 0x3790 */ FCOVER* fcover[40][40];
    /* 0x5090 */ FOBJECT2* fobj2[200];
    /* 0x53B0 */ ccAnm* waterSurface;
    /* 0x53B4 */ ccAnm* waterSurface2;
    /* 0x53B8 */ ccAnm* waterSurface3;
    /* 0x53BC */ ccTexChunk* texChunk;
    /* 0x53C0 */ ccTexChunkDesc desc;
    /* 0x53D8 */ int dx[3];
    /* 0x53E4 */ int dy[3];
    /* 0x53F0 */ int raintype;
    /* 0x5400 */ RAIN rain[50];
    /* 0x6080 */ THUNDER thunder;
    /* 0x60A0 */ sceVu0FVECTOR BGPos;
    /* 0x60B0 */ ccClump* BG[6];
    /* 0x60C8 */ LENSFLARE* lensflare;
    /* 0x60CC */ TOBJ* tobj;
    /* 0x60D0 */ FIREFLY* firefly[5];
    /* 0x60E4 */ FIREFLY2* firefly2[15];
    /* 0x6120 */ BIRD* bird;
    /* 0x6124 */ ccBltGrpChunk* bgTexGrp;
    /* 0x6128 */ ccBltGrpChunk* objTexGrp;
    /* 0x612C */ ccBltGrpChunk* objTexGrp2;
    /* 0x6130 */ ccBltGrpChunk* floorTexGrp;
    /* 0x6134 */ ccMask* minimap;
    /* 0x6138 */ ccMask* minimap2;
    /* 0x613C */ ccMask* eff2d;
    /* 0x6140 */ float ofs_x;
    /* 0x6144 */ float ofs_y;
    /* 0x6148 */ ccStream* ccs;
    /* 0x614C */ ccStream* bgccs;
    /* 0x6150 */ ccStream* tccs;
    /* 0x6154 */ ccStream* effccs;
    /* 0x6158 */ ccStream* particle;
    /* 0x615C */ ccStream* mirage;
    /* 0x6160 */ ccAnm* mirageWall;
    /* 0x6164 */ ccAnm* lgtAnm;
    /* 0x6168 */ FIELD* field;
    /* 0x616C */ ccEff* cmnEff;
    /* 0x6170 */ int mapFlag;
    /* 0x6174 */ ccKanji* kanji;
    /* 0x6178 */ SMOKE2D smoke2d[5];
    /* 0x61C8 */ int smokeNum;
    /* 0x61CC */ int smokeActiveTime;
    /* 0x61D0 */ int smokeSleepTime;
    /* 0x61D4 */ int smokeAlpha;

    void DrawKeyObjectOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate);
    void DrawSubObjectOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate);
    void DrawLakeOnMiniMap(int subx, int suby, int* xpos, int* ypos);
    void DrawCircleOnMiniMap(int subx, int suby, int* xpos, int* ypos);
    void DrawDungeonOnMiniMap(int subx, int suby, int* xpos, int* ypos);
    void DrawHeightOnMiniMap(int subx, int suby, int* xpos, int* ypos, float rate);
    void DrawMiniMap();
    WORLD();
    ~WORLD();
    void Quit();
    void SetRainEffect();
    void Init();
    void SetSmoke2d(int i);
    int MakeHill(int size);
    void Generate();
    void DrawBG();
    void DrawObject();
    void DrawMesh();
    void DrawRain();
    void DrawSnow();
    void DrawEffect();
    void Draw();
    void SetCenter(float x, float y);
    void AddCenter(float x, float y);
    float GetHeight(float xpos, float ypos);
    void SetFood();
    void SetSpecialObj();
    void SetMagicCircle();
    void SetCover();
    void SetDungeonEnter(int index, FOBJECT_TABLE* tbl);
    void SetKeyObject(FOBJECT_TABLE* tbl, int loop);
    void SetSubObject(FOBJECT_TABLE* tbl, int loop);
    void SetLake(FOBJECT_TABLE* tbl);
    void SetBaseObject(FOBJECT_TABLE* tbl, int loop);
    void SetTreeObject(FOBJECT_TABLE* tbl, int loop);
    void SetTreeObject_B(FOBJECT_TABLE* tbl, int loop);
    void SetHackFlag(int f);
    void DrawSteam(int flag);
    void ShowMap();
}; /* size 0x61E0 */
#ifndef PC_PORT
typedef char check_size_WORLD[sizeof(WORLD) == 0x61E0 ? 1 : -1];
#endif

void CalcObjectVertexColor(float* amb, ccStream* ccs, ccObj* obj, ccDistantLight* light);

#endif
