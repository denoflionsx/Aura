#ifndef SOURCE_AUDIO_H
#define SOURCE_AUDIO_H

#include "msl_vector.h"
#include "source/rect.h"
#include "system/system.h"

class WaveData;
class StrData;
class ccLayer;
class ccKanji;
class ccMask;

class Audio_control {
public:
    /* 0x00 */ std::vector<WaveData*> WaveList;
    /* 0x0C */ std::vector<StrData*> StrList;
    /* 0x18 */ std::vector<int> StrNumList; // Game volume each movie needs
    /* 0x24 */ int pushflg;
    /* 0x28 */ int pushcnt;
    /* 0x2C */ int ClearFlg;
    /* 0x30 */ int listNO;
    /* 0x34 */ int Numremit;
    /* 0x38 */ int WaveNumber;
    /* 0x3C */ int StrNumber;
    /* 0x40 */ int Accesmode;
    /* 0x44 */ int MinMax;
    /* 0x48 */ char KillFlg;
    /* 0x4C */ int NowNum;
    /* 0x50 */ int PreviewCount;
    /* 0x54 */ RECT scrsize;
    /* 0x64 */ RECT laysize;
    /* 0x74 */ RECT Tmpsize;
    /* 0x84 */ signed short RepeatCount;
    /* 0x88 */ int shiftRemit;
    /* 0x8C */ int UpRemit;
    /* 0x90 */ int AccsMode;
    /* 0x94 */ ccKanji* kanji;
    /* 0x98 */ ccKanji* Strkanji;
    /* 0x9C */ ccKanji* Infokanji;
    /* 0xA0 */ ccLayer* layer;
    /* 0xA4 */ ccLayer* ScrLayer;
    /* 0xA8 */ ccMask* mask;
    /* 0xAC */ ccMask* scrmask;
    /* 0xB0 */ WaveData* TempWave;
    /* 0xB4 */ StrData* TempStr;
    /* 0xB8 */ ccTscb* bgmLoad;
    /* 0xBC */ unsigned char loadFlag;

    int MainAudio_control();
    Audio_control();
    ~Audio_control();
    void ResetData();
    void SetData();
    void ControlDataSet(ccLayer* TempLayer);
    void DelData();
    void AddWaveList();
    void AddStrList();
    int SelectMode();
    void Strlist();
    void StartStream();
    void SimplePlayStream(int num);
    void Wavelist();
    void ChangeWeve();
    void TimeAlphaCurDraw(int x, int y, int Modeflg);
    void DrawBack();
    void SetLength(int MinMax, int Number);
    void WriteStrList(int listNO, int MinMax);
    void WriteList();
    void ListMove(int& listNO, int& MinMax, int& Number);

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
}; /* size 0xc0 */
#ifndef PC_PORT
typedef char check_size_Audio_control[sizeof(Audio_control) == 0xc0 ? 1 : -1];
#endif

#endif
