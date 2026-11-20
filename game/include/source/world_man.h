#ifndef WORLD_MAN_H
#define WORLD_MAN_H

#include "libvu0.h"
#include "source/eventarea.h"
#include "source/roottown.h"
#include "source/world.h"

class WORDPARAM;
class ccBufferSampling;
class ccDistantLight;
class ccLayer;
class ccShadowPacket;

class WARP {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ int block;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_WARP[sizeof(WARP) == 0x20 ? 1 : -1];
#endif

class WORLD_MAN {
public:
    /* 0x00 */ int transMode;
    /* 0x04 */ int mirageFlag;
    /* 0x08 */ int flag;
    /* 0x0C */ int bgnum;
    /* 0x10 */ int fieldtype;
    /* 0x20 */ sceVu0FVECTOR position;
    /* 0x30 */ int numDungeon;
    /* 0x34 */ int dungeonType[3];
    /* 0x40 */ unsigned int eventAreaSeed;
    /* 0x44 */ unsigned int fieldSeed;
    /* 0x48 */ unsigned int dungeonSeed[3];
    /* 0x54 */ int entryFlag[4];
    /* 0x64 */ int GateNum;
    /* 0x70 */ sceVu0FVECTOR eventStartPos;
    /* 0x80 */ sceVu0FVECTOR centerPos;
    /* 0x90 */ sceVu0FVECTOR lightDirc;
    /* 0xA0 */ ccDistantLight* mainLight;
    /* 0xB0 */ sceVu0FVECTOR transCenter;
    /* 0xC0 */ sceVu0FVECTOR transDiff;
    /* 0xD0 */ sceVu0FVECTOR inPoint[2];
    /* 0xF0 */ int hackFlag;
    /* 0xF4 */ int prevFlag;
    /* 0xF8 */ int prevBlock;
    /* 0xFC */ int prevFloor;
    /* 0x100 */ int lastRoom;
    /* 0x110 */ sceVu0FVECTOR prevPos;
    /* 0x120 */ int eventAreaNumber;
    /* 0x124 */ int eventAreaFlag;
    /* 0x128 */ int townMapMode;
    /* 0x12C */ int fieldMapMode;
    /* 0x130 */ int dungeonMapMode;
    /* 0x134 */ int timeSym;
    /* 0x138 */ int dungeonLevelNum;
    /* 0x13C */ int dungeonRoomNum;
    /* 0x140 */ int clutType;
    /* 0x144 */ int texType;
    /* 0x148 */ float mapAlpha;
    /* 0x14C */ int A;
    /* 0x150 */ int B;
    /* 0x154 */ int C;
    /* 0x158 */ WORDPARAM* wordparam;
    /* 0x15C */ int defSE;
    /* 0x160 */ int specialRoom;
    /* 0x164 */ int dungeonback;
    /* 0x168 */ int warpFlag;
    /* 0x170 */ WARP warpPoint[21];
    /* 0x410 */ ccShadowPacket* shadow;
    /* 0x414 */ ccShadowPacket* shadow2;
    /* 0x418 */ ccBufferSampling* dof;
    /* 0x41C */ ccBufferSampling* dof2;
    /* 0x420 */ float minx;
    /* 0x424 */ float miny;
    /* 0x428 */ float maxx;
    /* 0x42C */ float maxy;
    /* 0x430 */ ROOTTOWN* roottown;
    /* 0x434 */ WORLD* world;
    /* 0x438 */ DUNGEON* dungeon[3];
    /* 0x444 */ EVENTAREA* eventmap;
    /* 0x450 */ sceVu0FVECTOR fieldStartPos;
    /* 0x460 */ sceVu0FVECTOR dungeonPos[3];
    /* 0x490 */ ccLayer* mapLayer;
    /* 0x494 */ ccLayer* bgLayer[10];
    /* 0x4BC */ ccLayer* objLayer;
    /* 0x4C0 */ ccLayer* obj2Layer;
    /* 0x4C4 */ ccLayer* floorLayer;
    /* 0x4C8 */ ccLayer* effLayer;
    /* 0x4CC */ ccLayer* charLayer;
    /* 0x4D0 */ ccLayer* refLayer;

    WORLD_MAN();
    int CheckEventArea();
    int GetEventAreaNumber();
    int GetFieldType();
    int GetTime();
    int GetWeather();
    int CheckLensFlare();
    int GetFieldAttrb();
    int GetFood();
    int IsProtectArea();
    void GoField();
    void RoomSelect(int floor, int block);
    int GetLastRoom()
    {
        return lastRoom;
    }

    void SetActiveLayer(int layer);
    void Enter(float* pos);
    void Draw();
    void SetCenter(float x, float y);
    void AddCenter(float x, float y);
    void SleepDistantLight();
    void AwakeDistantLight();
    void SetLightDirection(ccDistantLight* light);
    void SetStartPos(float* pos);
    void SetTransMode(int mode);
    int GetTransMode();
    void SetTransCenter(float* pos);
    void GetTransCenter(float* pos);
    void SetTransDiff(float* diff);
    float GetHeight(float x, float y);
    void GetCenter(float* center);
    void SetMapAlpha(float alpha);
    float GetMapAlpha();
    int GetTownType();
    int GetBG();
    void Init();
    void Quit();
    void SetEventData();
    void DeleteEvent();
    void RequestCCS(int type);
    void GO(int area);
    class EVENTAREA_INFO* GetEventAreaInfo();
    class EVENTAREA_INFO* GetEventAreaInfo(int field);
    int GetDungeonType();
    WORDPARAM* GetWordParamPtr(int id);
    WORDPARAM* GetWordParamFromEvCode(int evcode, int part);
    int GetWordParamPart(int id);
    int GetWordParamID(char* str);
    WORDPARAM* GetWordParamPtr(int type, int index, int id);
    void SimGenerateCode(int w0, int w1, int w2);
    void SetGenerateCode(int w0, int w1, int w2);
    void SetABC();
    void EntryGimmick();
    void ChangeMapMode();
    void SetDungeonTypeFromField();
    void SetDungeonTexClut();
    void Get2DMapInfo(int* mm);
    unsigned char* Get2DMapPtr();
    void Get2DPos(float* p, float* m);
    void Get3DPos(float* p, float* m);
    void SetLastStage();
    void SetPrevRoom(float* pos);
    void GoPrevRoom();
    void SetDungeonMarkerPoint(float* in0, float* in1);
    void GetDungeonMarkerPoint(float* in0, float* in1);
    void SetCharPosition(float* p0, float* p1, float* p2, float* p3);
    int ShowMap();
}; /* size 0x4e0 */
#ifndef PC_PORT
typedef char check_size_WORLD_MAN[sizeof(WORLD_MAN) == 0x4e0 ? 1 : -1];
#endif

extern WORLD_MAN* worldman;

class ccStream;

class WORDPARAM {
public:
    /* 0x00 */ char* word;
    /* 0x04 */ int ID;
    /* 0x08 */ int pri;
    /* 0x0C */ int fieldType;
    /* 0x10 */ int dungeonSize;
    /* 0x14 */ int weather;
    /* 0x18 */ int ground;
    /* 0x1C */ int object;
    /* 0x20 */ int areaLevel;
    /* 0x24 */ int enemyOfs;
    /* 0x28 */ int itemOfs;
    /* 0x2C */ int circleOfs;
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_WORDPARAM[sizeof(WORDPARAM) == 0x30 ? 1 : -1];
#endif

class MOVETEX {
public:
    /* 0x00 */ float u;
    /* 0x04 */ float v;
    /* 0x08 */ float u_step;
    /* 0x0C */ float v_step;
    /* 0x10 */ char* matname;
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_MOVETEX[sizeof(MOVETEX) == 0x14 ? 1 : -1];
#endif

class EVENTAREA_INFO {
public:
    /* 0x00 */ int code;
    /* 0x04 */ char* wordA;
    /* 0x08 */ char* wordB;
    /* 0x0C */ char* wordC;
    /* 0x10 */ int server;
    /* 0x14 */ int circle;
    /* 0x18 */ int enemy;
    /* 0x1C */ int item;
    /* 0x20 */ int model;
    /* 0x24 */ int flag;
    /* 0x28 */ int type;
    /* 0x2C */ int bgnum;
    /* 0x30 */ int dungeonNum;
    /* 0x34 */ int protect[8];
}; /* size 0x54 */
#ifndef PC_PORT
typedef char check_size_EVENTAREA_INFO[sizeof(EVENTAREA_INFO) == 0x54 ? 1 : -1];
#endif

class DUNGEON_INFO {
public:
    /* 0x00 */ int levelMax;
    /* 0x04 */ int roomMax;
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_DUNGEON_INFO[sizeof(DUNGEON_INFO) == 0x8 ? 1 : -1];
#endif

extern DUNGEON_INFO dungeonData[11];
extern unsigned int seed;
extern int randcnt;

unsigned int fieldrand(unsigned int range);
int ccCheckEventAreaNum(int w0, int w1, int w2);
EVENTAREA_INFO* ccGetEventAreaInfo(int num);
void MoveTexture(MOVETEX* tex, ccStream* ccs);

void ccThFieldDisp(void* data);
void fieldSel();
void dungeonSel();

extern char* DungeonName[];
extern char* DungeonName2[];

extern char* TownCCS[5];
extern char* TownDCCS[5];
extern char* tobjName[5];

#endif
