#ifndef SAVEDATA_H
#define SAVEDATA_H

#include "source/sdmng.h"
#include "system/system.h"

class ccAnm;
class ccKanji;
class ccLayer;
class ccMask;
class ccMenuWindow;
class ccStream;

#include "source/rect.h"

#include "source/cur_xy.h"

class SaveData_control {
public:
    /* 0x000 */ int alpha;
    /* 0x004 */ unsigned char RecheckFlg;
    /* 0x005 */ unsigned char PacketFlg;
    /* 0x008 */ int NowSaveNo;
    /* 0x00C */ int listNO;
    /* 0x010 */ int TempListNo;
    /* 0x014 */ int SaveMode;
    /* 0x018 */ int SubMode;
    /* 0x01C */ int pushflg;
    /* 0x020 */ int pushcnt;
    /* 0x024 */ int Slot;
    /* 0x028 */ int Slot1Max;
    /* 0x02C */ int Slot2Max;
    /* 0x030 */ int HI;
    /* 0x034 */ int WID;
    /* 0x038 */ int fn;
    /* 0x03C */ int delcount;
    /* 0x040 */ char* ProcChar;
    /* 0x044 */ char* SubCh;
    /* 0x048 */ int dialog;
    /* 0x04C */ int tempPN;
    /* 0x050 */ float MoveY;
    /* 0x054 */ unsigned char ParFlg;
    /* 0x056 */ signed short RepeatCount;
    /* 0x058 */ int shiftRemit;
    /* 0x05C */ ccLayer* CurLayer;
    /* 0x060 */ ccLayer* Layer;
    /* 0x064 */ ccLayer* infoLayer;
    /* 0x068 */ ccKanji* kanji;
    /* 0x06C */ ccKanji* Oldkanji;
    /* 0x070 */ ccKanji* infokanji;
    /* 0x074 */ ccKanji* diakanji;
    /* 0x078 */ ccMask* mask;
    /* 0x07C */ ccMask* info;
    /* 0x080 */ ccMask* icon;
    /* 0x084 */ ccAnm* Back;
    /* 0x088 */ ccAnm* tempback;
    /* 0x08C */ RECT laysize;
    /* 0x09C */ RECT Windowsize;
    /* 0x0AC */ RECT Mojipos;
    /* 0x0BC */ RECT InfoMojipos;
    /* 0x0CC */ RECT YNpos;
    /* 0x0DC */ CUR_XY WinPos;
    /* 0x0E4 */ ccMenuWindow* menuWindow;
    /* 0x0E8 */ ccSaveDataInfo* infoState;
    /* 0x0EC */ ccSaveDataInfo m_DammyInfoState;

    int MainSaveData_control();
    void SetData(ccStream* ccsc, ccLayer* TempLay);
    void DelData();
    SaveData_control();
    ~SaveData_control();
    void ReCheckData();
    void ResetData();
    void DrawBack();
    void DiaWindow();
    void DrawCur();
    void TimeAlphaCurDraw(int x, int y, int Modeflg);
    void DispButton(int dx, int dy);
    void SlotSelect();
    void SlotStateData();
    void Slot_control();
    void SetSavePar(ccSaveDataInfo* infoState, int no);
    void SaveData();
    void ListMove();
    void InfoWindow(char* str, int pn);
    void ResWindow();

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
}; /* size 0x108 */
#ifndef PC_PORT
typedef char check_size_SaveData_control[sizeof(SaveData_control) == 0x108 ? 1 : -1];
#endif

#endif
