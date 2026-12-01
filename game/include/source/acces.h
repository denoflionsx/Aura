#ifndef SOURCE_ACCES_H
#define SOURCE_ACCES_H

#include "imoq/vector.h"
#include "source/rect.h"
#include "system/system.h"

class WallData;
class ccAnm;
class ccLayer;
class ccMask;
class ccKanji;
class ccTscb;

class Acces_control {
public:
    /* 0x00 */ imoq::Vector<WallData*> wallList;
    /* 0x0C */ int pushflg;
    /* 0x10 */ int pushcnt;
    /* 0x14 */ int listNO;
    /* 0x18 */ int Numremit;
    /* 0x1C */ int WallNumber;
    /* 0x20 */ int Accesmode;
    /* 0x24 */ int wallProccess;
    /* 0x28 */ int ChangeFlg;
    /* 0x2C */ int MinMax;
    /* 0x30 */ char KillFlg;
    /* 0x34 */ ccAnm* ScrBack;
    /* 0x38 */ ccAnm* Temp;
    /* 0x3C */ RECT scrsize;
    /* 0x4C */ RECT laysize;
    /* 0x5C */ signed short RepeatCount;
    /* 0x60 */ int shiftRemit;
    /* 0x64 */ int UpRemit;
    /* 0x68 */ unsigned char PhantomFlg;
    /* 0x69 */ char PhantomCharFlg[9];
    /* 0x74 */ ccAnm* PhantomAnm;
    /* 0x78 */ const char* HideCharStr[9];
    /* 0x9C */ const char* ViewCharStr[9];
    /* 0xC0 */ ccKanji* kanji;
    /* 0xC4 */ ccLayer* layer;
    /* 0xC8 */ ccLayer* ScrLayer;
    /* 0xCC */ ccMask* mask;
    /* 0xD0 */ ccMask* scrmask;
    /* 0xD4 */ WallData* TempWall;
    /* 0xD8 */ WallData* OldWall;
    /* 0xDC */ ccTscb* tscb;

    int MainAcces_control();
    Acces_control();
    ~Acces_control();
    void ResetData();
    void SetData();
    void ControlDataSet(ccLayer* TempLayer, ccAnm* Back, WallData* wall);
    void DelData();
    void AddWallList();
    void WallList();
    void TimeAlphaCurDraw(int x, int y, int Modeflg);
    void CheckPhantomWall(WallData* Data);
    int ChangeWall();
    static void ccThWallLoad(void* tscbtemp);
    void DrawBack();
    void PhantomDrawBack();
    void SetLength();
    void WriteList();
    void ListMove();

    unsigned char KeyRepeat(unsigned int key)
    {
        if (ccSys->pad[0].push & key) {
            pushflg = 1;
            return 1;
        }
        else if (ccSys->pad[0].unpush & key) {
            RepeatCount = 30;
            pushflg = 0;
            return 0;
        }
        else if (ccSys->pad[0].repeat & key) {
            pushcnt++;
            if (pushcnt == RepeatCount) {
                RepeatCount = 9;
                pushcnt = 2;
                return 1;
            }
        }

        return 0;
    }
}; /* size 0xe0 */

#endif
