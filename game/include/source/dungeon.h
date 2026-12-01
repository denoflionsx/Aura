#ifndef DUNGEON_H
#define DUNGEON_H

#include "imoq/grid.h"
#include "imoq/vector.h"

#include "libvu0.h"
#include "system/libcc3d.h"
#include "source/constants.h"

class ccAnm;
class ccMask;
class ccStream;

class EDITDUNGEON;
class FIREFLY;
class GIMPOS;
class LEAF;
class BLOCKOBJECT_INFO;
class ROOM_INFO;
class FOOT;
class SNOW;
class ccKanji;

// One dungeon layout cell. Room indices are 16-bit so DUNGEON::NoRoom() (== roomsPerFloor) never
// wraps onto a real room.
class MAP_INFO {
public:
    unsigned char d; // door direction bits
    unsigned short next; // room through this cell's door, or NoRoom()
    unsigned short here; // room covering this cell, or NoRoom()
};

class ANIM_INFO {
public:
    /* 0x00 */ char k;
    /* 0x01 */ char r;
    /* 0x02 */ unsigned char size;
    /* 0x04 */ ROOM_INFO* info;
}; /* size 0x8 */

class MINIMAP_INFO {
public:
    /* 0x00 */ unsigned char size;
    /* 0x01 */ unsigned char direc;
    /* 0x02 */ unsigned char flag;
}; /* size 0x3 */

class ROOMDATA {
public:
    /* 0x00 */ int floor;
    /* 0x04 */ int index;
    /* 0x08 */ int x;
    /* 0x0C */ int y;
    /* 0x10 */ int type;
    /* 0x14 */ int size;
    /* 0x18 */ int modelIndex;
    /* 0x1C */ int tpFlag;
    /* 0x20 */ int eventFlag;
    /* 0x24 */ int dirc;
    /* 0x28 */ int nFlag;
    /* 0x2C */ int sFlag;
    /* 0x30 */ int eFlag;
    /* 0x34 */ int wFlag;
    /* 0x38 */ int next0;
    /* 0x3C */ int next1;
    /* 0x40 */ int next2;
    /* 0x44 */ int next3;
    /* 0x48 */ int itemID;
    int GetIndex()
    {
        return index;
    }
}; /* size 0x4c */

class GIMMICKDATA {
public:
    /* 0x00 */ int floor;
    /* 0x04 */ int index;
    /* 0x08 */ int x;
    /* 0x0C */ int y;
    /* 0x10 */ int type;
    /* 0x14 */ int kind;
    /* 0x18 */ int flag;
    /* 0x1C */ int direc;
}; /* size 0x20 */

class EDITDUNGEON {
public:
    /* 0x00 */ int evNumber;
    /* 0x04 */ int index;
    /* 0x08 */ ROOMDATA* roomname;
    /* 0x0C */ int roomnum;
    /* 0x10 */ GIMMICKDATA* gimname;
    /* 0x14 */ int gimnum;
}; /* size 0x18 */

EDITDUNGEON* GetEditDungeonPtr(int evNumber);

class ROOMLIGHT {
public:
    /* 0x00 */ int patNum;
    /* 0x04 */ int patNum2;
    /* 0x10 */ sceVu0FVECTOR effPos;
    /* 0x20 */ sceVu0FVECTOR effPos2;
    /* 0x30 */ ccEff* eff;
    /* 0x34 */ ccEff* eff2;
    /* 0x38 */ ccOmniLight* light;
    /* 0x3C */ int use;

    ROOMLIGHT();

    void Draw();

    ~ROOMLIGHT();
}; /* size 0x40 */

class DUNGEON {
public:
    /* 0x00 */ int code;
    /* 0x04 */ int level;
    /* 0x08 */ int nowLevel;
    /* 0x0C */ int dungeonDirec;
    /* 0x10 */ int type;
    /* 0x14 */ int isEventArea;
    /* 0x18 */ int floorRoomNum;
    /* 0x1C */ int CloseStart;
    /* 0x20 */ int lockNum;
    /* 0x24 */ int lockOff;
    /* 0x28 */ int doorAnm;
    /* 0x2C */ int doorFlag;
    /* 0x30 */ int symFlag;
    /* 0x34 */ int symFloor;
    /* 0x38 */ int symBlock;
    /* 0x3C */ int gimIdx;
    /* 0x40 */ int ishack;
    /* 0x44 */ int lakeFlag;
    /* 0x48 */ int stillOpenDoor;
    /* 0x4C */ int roomEnterFlag;
    /* 0x50 */ unsigned int fog;
    imoq::Vector<SNOW*> fire; // one per OBJ_o_magma marker in the current room model
    /* 0x144 */ float* fogParam;
    /* 0x148 */ int fogIndex;
    /* 0x14C */ ccClutChunk* clut0[64];
    /* 0x24C */ ccClutChunk* clut1[64];
    /* 0x34C */ ccStream* effccs;
    /* 0x350 */ ccClump* BG[5];
    /* 0x364 */ ccAnm* water[3];
    /* 0x370 */ ccDirectLight* directLight;
    imoq::Vector<ROOMLIGHT*> roomlight;
    imoq::Vector<ccAnm*> door; // one per door marker in the current room model
    /* 0x404 */ ccClutRoll* clutAnm;
    /* 0x408 */ ccTexChunk* texChunk;
    /* 0x40C */ ccTexChunkDesc desc;
    imoq::Vector<GIMPOS> gimPos; // gimmicks placed in this dungeon, any number per floor
    /* 0x428 */ int directNum;
    /* 0x42C */ int mapHideFlag;
    static constexpr float kCellUnits = 750.0f; // world units per layout cell
    static constexpr int kMapPixelUnits = 300; // world units per minimap pixel
    static constexpr int kMapMargin = 12; // minimap texture border, in texels
    int layoutCells; // layout cells per side
    int mapPixels; // minimap pixels per side
    float Extent() const
    {
        return layoutCells * kCellUnits;
    }
    void BlitMiniMap(bool fillEmpty);
    // Floors and rooms per floor: at least imoq::kDungeonFloors / kDungeonRoomsPerFloor, more when
    // the dungeon's edit data uses more. Room index roomsPerFloor means "no room".
    int roomsPerFloor;
    int NoRoom() const
    {
        return roomsPerFloor;
    }
    /* 0x430 */ int maxFloor;
    // Per floor: room layout cells, kCellUnits across, layoutCells per side
    imoq::Vector<imoq::Grid<MAP_INFO>> realmap;
    // Per floor and room ([floor][room]), sized maxFloor x roomsPerFloor
    imoq::Grid<ccAnm*> room;
    imoq::Grid<ANIM_INFO> animIdx;
    imoq::Grid<MINIMAP_INFO> minimap;
    imoq::Vector<ROOMDATA> roomdata; // maxFloor * roomsPerFloor entries
    // Per floor: minimap pixels, kMapPixelUnits across, mapPixels per side
    imoq::Vector<imoq::Grid<unsigned char>> smallmap;
    imoq::Grid<float> rotate;
    imoq::Grid<float[4], 16> pos;
    imoq::Grid<char> flag;
    imoq::Vector<int> UpRoom; // per floor; NoRoom() when none
    imoq::Vector<int> DownRoom; // per floor; NoRoom() when none
    imoq::Grid<float[4], 16> startpos; // per floor: up and down stair positions
    /* 0x934 */ EDITDUNGEON* edit;
    /* 0x940 */ sceVu0FVECTOR center;
    /* 0x950 */ ccDistantLight* envLight[2];
    // Objects placed at the current room model's markers; one slot per marker
    imoq::Vector<ccClump*> object;
    imoq::Vector<ccAnm*> anmobj;
    imoq::Vector<ccAnm*> anmobj2;
    /* 0xC50 */ ccClump* blockObject;
    /* 0xC54 */ ccStream* ccs;
    /* 0xC58 */ ccStream* spccs;
    /* 0xC5C */ ccMask* map;
    /* 0xC60 */ ccMask* map1;
    /* 0xC64 */ ccMask* map2;
    /* 0xC68 */ ccMask* map3;
    /* 0xC6C */ ccKanji* kanji[2];
    /* 0xC74 */ ccBltGrpChunk* objTexGrp;
    /* 0xC78 */ FIREFLY* firefly[5];
    /* 0xC8C */ ccAnm* tree;
    /* 0xC90 */ LEAF* leaf[20];

    DUNGEON(int n);
    ~DUNGEON();
    void Generate();
    void GetStartPosition(float* pos);
    int GotoNextRoom(float* nxt, float* now);
    int GetLevel()
    {
        return level;
    }

    int GetDownRoom()
    {
        return DownRoom[level];
    }

    void CloseDoor2(int, int);
    void CloseDoor(int lvl, int idx);
    void OpenDoor(int lvl, int idx);
    void DeleteRoom(int lvl, int idx);
    void GetBanRoom(BLOCKOBJECT_INFO* info);
    void MakeRealMap();
    void MakeFloor();
    void MakeRoom(int idx, FOOT* foot, ROOM_INFO* info, int num);
    void MakeRoom(ROOMDATA* roomdata, ROOM_INFO* info, int num);
    void SetAllGim(int idx);
    int CheckEntryCircle(int lvl, int idx);
    void DrawWater();
    void ChangeClut(ccEff* eff, const char* add);
    void EntryBreakObjectMain(const char* name, int gimID);
    int CheckEntryItemBox(int lvl, int idx);
    void EntryObject(ccCoord* coord, int lvl, int idx, const char* name, int num);
    int GetNearDoorPosition(float* nxt, float* now, int floor, int block);
    void DrawEff();
    void SetClutList(const char* add);
    int MakeMiniMap(int idx);
    void SetAnmObject(int lvl, int idx);
    void MoveDoor(int here);
    void SetDoor(int lvl, int idx);
    void SetObject(int lvl, int idx);
    void DrawBG(int here);
    void DrawMap();
    void SetWater(int lvl, int idx);
    void SetLight(int lvl, int idx);
    void Draw();
    void SetCenter(float x, float y);
    void AddCenter(float x, float y);
    float GetHeight(float x, float y);
    void GetRoom2DPos(int* pos2d);
    void ClearRoom();
    void SetRoom(int floor, int block);
    void RoomSelect(float* nxt, int floor, int block);
    int ShowMap();
    void SetIDOL();
    void SetItemBox();
    void SetMagicCircle();
    void EntryBreakObject();
}; /* size 0xCE0 */

// A placed gimmick (chest, idol, circle...): floor and room are full-width so dungeons past 255
// rooms keep them; type -1 marks a free entry.
class alignas(16) GIMPOS {
public:
    sceVu0FVECTOR pos;
    sceVu0FVECTOR dirc;
    short floor;
    short room;
    short type;
};

class ROOM_INFO {
public:
    /* 0x00 */ const char** roomobj;
    /* 0x04 */ unsigned int num;
    /* 0x08 */ unsigned char exit;
    /* 0x0C */ float r;
}; /* size 0x10 */

extern EDITDUNGEON EditDungeon[90];
extern float dungeonFog[36];
extern float dungeonFog_C1[36];
extern float dungeonFog_C2[36];
extern float dungeonFog_TEX[36];
extern float dungeonFog_TEX_C1[36];
extern float dungeonFog_TEX_C2[36];
extern float dungeonFog_forest[36];
extern float dungeonFog_hacked[36];
extern float dungeonFog_hacked_C1[36];
extern float dungeonFog_hacked_C2[36];
extern float dungeonFog_hacked_TEX[36];
extern float dungeonFog_hacked_TEX_C1[36];
extern float dungeonFog_hacked_TEX_C2[36];
extern ROOM_INFO lroom_info4[23];
extern ROOM_INFO lroom_info4_2[23];
extern ROOM_INFO lroom_infoA[23];
extern ROOM_INFO lroom_infoA_2[23];
extern ROOM_INFO lroom_infoB[23];
extern ROOM_INFO lroom_infoB_2[23];
extern ROOM_INFO lroom_infoC[23];
extern ROOM_INFO lroom_infoC_2[23];
extern ROOM_INFO lroom_infoE0[23];
extern ROOM_INFO lroom_infoE1[23];
extern ROOM_INFO lroom_infoE2[23];
extern ROOM_INFO lroom_infoE4[23];
extern ROOM_INFO lroom_infoX[23];
extern ROOM_INFO mroom_info4[23];
extern ROOM_INFO mroom_infoA[23];
extern ROOM_INFO mroom_infoB[23];
extern ROOM_INFO mroom_infoC[23];
extern ROOM_INFO mroom_infoE0[23];
extern ROOM_INFO mroom_infoE1[23];
extern ROOM_INFO mroom_infoE2[23];
extern ROOM_INFO mroom_infoE4[23];
extern ROOM_INFO mroom_infoX[23];
extern ROOM_INFO sroom_info4[23];
extern ROOM_INFO sroom_infoA[23];
extern ROOM_INFO sroom_infoB[23];
extern ROOM_INFO sroom_infoC[23];
extern ROOM_INFO sroom_infoE0[23];
extern ROOM_INFO sroom_infoE1[23];
extern ROOM_INFO sroom_infoE2[23];
extern ROOM_INFO sroom_infoE4[23];
extern ROOM_INFO sroom_infoX[23];

#endif
