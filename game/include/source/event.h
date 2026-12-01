#ifndef EVENT_H
#define EVENT_H

#include "types.h"
#include "source/common.h"

class ccTscb;
class ccEntryObj;
class ccSpcChar;

class ccEvTarget {
public:
    /* 0x00 */ signed short type;
    /* 0x02 */ signed short code;
    int GetType()
    {
        return type;
    }
}; /* size 0x4 */

class ccEvEntry {
public:
    /* 0x00 */ signed short type;
    /* 0x02 */ signed short code;
    /* 0x04 */ signed short marker;
    /* 0x06 */ signed short param;
}; /* size 0x8 */

class ccEvEntryMc {
public:
    /* 0x00 */ signed short type;
    /* 0x02 */ signed short code;
    /* 0x04 */ signed short marker;
    /* 0x06 */ signed short param;
}; /* size 0x8 */

class ccEvAreaCode {
public:
    /* 0x00 */ signed short code;
    /* 0x02 */ signed short except;
}; /* size 0x4 */

class ccEvPos {
public:
    /* 0x00 */ signed short floor;
    /* 0x02 */ signed short block;
    /* 0x04 */ int posnum;
    /* 0x08 */ float dirc;
    /* 0x10 */ sceVu0FVECTOR pos;
}; /* size 0x20 */

class ccEvPoint {
public:
    /* 0x00 */ signed short floor;
    /* 0x02 */ signed short block;
    /* 0x04 */ int evnum;
}; /* size 0x8 */

class ccEvCamz {
public:
    /* 0x00 */ signed short ctrlType;
    /* 0x02 */ signed short spdType;
    /* 0x04 */ signed short inpNum;
    /* 0x06 */ signed short pad;
    /* 0x08 */ float inpAlpha;
    /* 0x0C */ float rate;
    /* 0x10 */ float cnt;
    /* 0x20 */ sceVu0FVECTOR now;
    /* 0x30 */ sceVu0FVECTOR start;
    /* 0x40 */ sceVu0FVECTOR target;
    /* 0x50 */ sceVu0FVECTOR inpPos[16];
}; /* size 0x150 */

class ccEvCamCtrl {
public:
    /* 0x00 */ signed short vpCtrl;
    /* 0x02 */ signed short cpCtrl;
    /* 0x04 */ int charType;
    /* 0x08 */ int charID;
    /* 0x0C */ float height;
    /* 0x10 */ float vpRate;
    /* 0x20 */ sceVu0FVECTOR vp;
    /* 0x30 */ sceVu0FVECTOR vpTarget;
    /* 0x40 */ float cpRate;
    /* 0x44 */ float dist;
    /* 0x48 */ float distTarget;
    /* 0x4C */ float rot[2];
    /* 0x54 */ signed short rotTarget[2];
    /* 0x60 */ sceVu0FVECTOR cp;
    /* 0x70 */ ccEvCamz zcam[2];
#ifdef PC_PORT
    float pcOrbitFrac; // orbit (cpCtrl 3): sub-unit turn carried between frames
#endif
}; /* size 0x310 */

class ccEvPhase {
public:
    /* 0x00 */ signed short phase;
    /* 0x02 */ signed short comp;
}; /* size 0x4 */

class ccEvGstatus {
public:
    /* 0x00 */ signed short status;
}; /* size 0x2 */

class ccEvScene {
public:
    /* 0x00 */ signed short area;
    /* 0x02 */ signed short town;
    /* 0x04 */ signed short field;
    /* 0x06 */ signed short dungeon;
    /* 0x08 */ signed short floor;
    /* 0x0A */ signed short block;
}; /* size 0xc */

class ccEvFlagLocal {
public:
    /* 0x00 */ signed short num;
}; /* size 0x2 */

class ccEvOpenStatus {
public:
    /* 0x00 */ signed short index;
    /* 0x02 */ signed short num;
    /* 0x04 */ signed short comp;
}; /* size 0x6 */

class ccEvCurrentOpen {
public:
    /* 0x00 */ ccEvPhase phase;
    /* 0x04 */ ccEvGstatus status;
    /* 0x06 */ ccEvScene scene;
    /* 0x12 */ ccEvFlagLocal flag;
    /* 0x14 */ ccEvOpenStatus openStatus;
    /* 0x1C */ int openStatusRangeFlag;
}; /* size 0x20 */

class ccEvTbl {
public:
    /* 0x00 */ short* tbl;
    /* 0x04 */ const char* str;
}; /* size 0x8 */

class ccEvent {
public:
    /* 0x00 */ int actEvent;
    /* 0x04 */ int status;
    /* 0x08 */ int bossEntry;
    /* 0x0C */ int enablePhase;
    /* 0x10 */ int msgSelect;
    /* 0x14 */ int msgNum;
    /* 0x18 */ int entryNpcNum;
    /* 0x1C */ int registNpcNum;
    /* 0x20 */ signed short registNpc[16];
    /* 0x40 */ ccEvTarget target[16];
    /* 0x80 */ ccEvEntry entry[16];
    /* 0x100 */ ccEvEntryMc entryMc[16];
    /* 0x180 */ ccEvAreaCode areaCode[16];
    /* 0x1C0 */ ccEvPos evPos[16];
    /* 0x3C0 */ ccEvPoint evPoint[16];
    /* 0x440 */ ccEvCamCtrl cam;
    /* 0x750 */ ccEvCurrentOpen currentOpen;
    /* 0x770 */ ulong operate;
    /* 0x778 */ signed short operateSet;
    /* 0x77A */ signed short areaCodeSet[3];
    /* 0x780 */ ccChar* operateTarget;
    /* 0x784 */ int crisis;
    /* 0x788 */ int fadeNum;
    /* 0x78C */ int puppetShow;
    /* 0x790 */ int entWorldType;
    /* 0x794 */ int entServer;
    /* 0x798 */ int entWorldRank;
    /* 0x79C */ int spcMode[6];
    /* 0x7B4 */ int normalCamID;
    /* 0x7B8 */ ccTscb* camTscb;
    /* 0x7BC */ ccTscb* bossTscb;
    /* 0x7C0 */ ccTscb* holdTscb;
    /* 0x7C4 */ float cloak[5];

    ccEvent();
    int GetEnablePhase()
    {
        return enablePhase;
    }

    void Init();
    void ClearCurrentOpen();
    int CheckCurrentOpen(int grp);
    void DispInfo(const char* str0, const char* str1, char* str2);
    signed short* SetCurrentOpen(signed short* tbl);
    int CheckOpen(signed short*& eot, int grp, int ev, int lv);
    int Execute(signed short*& eot, int grp, int ev, int lv);
    void CamCtrl();
    void CamzCtrl();
    void CamzInpCtrl();
    void CamzMovMain(ccEvCamz* lzp);
    void CamzInpMain(ccEvCamz* lzp);
    void DelAreaCode(ccEvAreaCode* e);
    void DelTarget(ccEvTarget* e);
    ccEntryObj* GetEnemy(int code);
    ccEntryObj* GetNpc(int code);
    ccSpcChar* GetSpc(int code);
    void AddAreaCode(ccEvAreaCode* e);
    int CheckAreaCode(signed short c0, signed short c1, signed short c2);
    int AddTarget(ccEvTarget* e);
    void AddOperate(int num, int except, int sf);
    void DelOperate(int num, int except, int sf);
    int AddEntry(ccEvEntry* e);
    int AddEntryMc(ccEvEntryMc* e);
    void MenuBan();
    int CheckOperate(int num, int flag);
    void MenuClr();
    void SetEventPoint(int floor, int block, int evnum);
    void SetEventPos(int floor, int block, int posnum, float dirc, float* pos);

    ccEvTarget* GetTarget(int n)
    {
        return &target[n];
    }

    ccEvEntry* GetEntry(int n)
    {
        return &entry[n];
    }

    ccEvEntryMc* GetEntryMc(int n)
    {
        return &entryMc[n];
    }

    ccEvAreaCode* GetAreaCode(int n)
    {
        return &areaCode[n];
    }

    ccEvPos* GetEvPos(int n)
    {
        return &evPos[n];
    }

    int GetBossEntry()
    {
        return bossEntry;
    }

    ccEvPoint* GetEvPoint(int index)
    {
        return &evPoint[index];
    }

    int GetFadeNum()
    {
        return fadeNum;
    }
}; /* size 0x7e0 */

extern ccEvent* eventMng;

// World position of event marker num as the "near marker" condition finds it: the town model's
// marker in a town, the event position with that number in a field or dungeon. False if none.
bool ccEventMarkerPos(int num, float* out);

#endif
