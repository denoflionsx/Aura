#ifndef MOTHER_H
#define MOTHER_H

class ccLayer;
class ccScFade;

class ccGame {
public:
    /* 0x00 */ int status;
    /* 0x04 */ int request[4];
    /* 0x14 */ int area;
    /* 0x18 */ int areaPrev;
    /* 0x1C */ int server;
    /* 0x20 */ int town;
    /* 0x24 */ int field;
    /* 0x28 */ int dungeon;
    /* 0x2C */ int floor;
    /* 0x30 */ int block;
    /* 0x34 */ int serverPrev;
    /* 0x38 */ int townPrev;
    /* 0x3C */ int fieldPrev;
    /* 0x40 */ int dungeonPrev;
    /* 0x44 */ int floorPrev;
    /* 0x48 */ int blockPrev;
    /* 0x4C */ int enableReset;
    /* 0x50 */ int setupMode;
    /* 0x54 */ int gametype;
    /* 0x58 */ int inBattle;
    /* 0x5C */ int inBattleCnt;
    /* 0x60 */ float inBattleDist;
    /* 0x64 */ int gameCnt[3];
    /* 0x70 */ int gameCntTotal;
    /* 0x74 */ int gameCntStop;
    /* 0x78 */ int areaLevel;
    /* 0x7C */ int pauseFlag;
    /* 0x80 */ ccLayer* layer;
    /* 0x84 */ ccScFade* fade;

    ccGame();
    ~ccGame();
    void Init();
    void ChangeRequest(int num, int sf);
    void InitScene();
    void ChangeScene(int a, int t, int fd, int d, int f, int b);
    void ChangeArea(int a, int n);
    int CheckSceneReplace();
    int CompArea();
    int CompTown();
    int CompField();
    int CompDungeon();
    void SetInBattle(int n);

    void SetInBattleDist(float distance)
    {
        inBattleDist = distance;
    }

    int GetArea()
    {
        return area;
    }

    int GetField()
    {
        return field;
    }

    int GetTown()
    {
        return town;
    }

    int GetServer()
    {
        return server;
    }

    int GetAreaPrev()
    {
        return areaPrev;
    }

    int GetFieldPrev()
    {
        return fieldPrev;
    }

    int GetDungeon()
    {
        return dungeon;
    }

    int GetDungeonPrev()
    {
        return dungeonPrev;
    }

    int GetBlock()
    {
        return block;
    }

    int GetFloor()
    {
        return floor;
    }

    int GetFloorPrev()
    {
        return floorPrev;
    }

    int GetStatus()
    {
        return status;
    }

    int GetGameCnt(int n)
    {
        return gameCnt[n];
    }

    void SetEnableResetFlag(int f)
    {
        enableReset = f;
    }

    float GetInBattleDist()
    {
        return inBattleDist;
    }
}; /* size 0x88 */

inline constexpr int kMinVolume = 1;
inline constexpr int kMaxVolume = 4;

extern int volumeNum;
extern unsigned char ResetOpFlg;
extern ccGame* game;

int ccGetVolumeFromClearFlag(int clearFlag);
void ccSyncVolumeFromSave();

void ccResetPlayTime();
void ccAddPlayTime();
void ccThMother(void* data);
int ccLoadOverlay(int num, const char* fn);
// Set by the loaded overlay: frees the heap memory its globals own. Overlay globals are rebuilt by
// the overlay's static constructors each time it loads and never destroyed, so ccLoadOverlay calls
// this (while that overlay's code is still in memory) before loading another.
extern void (*ccOverlayRelease)();
void ccSetFileListTown();
void ccSetFileListTownDel();
void ccSetFileListField();
void ccSetFileListFieldDel();
void ccSetFileListDungeon();
void ccSetFileListDungeonDel();

void ccSetFileListCmn();
void ccSetFileListGcmn();

inline void SetStatus(int st, ccGame* g)
{
    g->status = st;
}

inline void SetPauseFlag(int sw, ccGame* g)
{
    g->pauseFlag = sw;
}

inline int InBattle(ccGame* g)
{
    return g->inBattle;
}

#endif
