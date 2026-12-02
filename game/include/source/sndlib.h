#ifndef SNDLIB_H
#define SNDLIB_H

#include "types.h"

class ccAnmNote;
class STREAMDATA;

class ccChar;
class WaveData;

class SQTBL {
public:
    /* 0x0 */ int midiPort;
    /* 0x4 */ int hdPort;
    /* 0x8 */ unsigned short vol;
}; /* size 0xc */

class SQ_FADE {
public:
    /* 0x00 */ unsigned char fadeSw;
    /* 0x02 */ unsigned short per;
    /* 0x04 */ unsigned short endVol;
    /* 0x08 */ int rate;
    /* 0x0C */ int time;
    /* 0x10 */ int volume;
}; /* size 0x14 */

class SELECTSE {
public:
    /* 0x0 */ signed short charType;
    /* 0x2 */ signed short skillID;
}; /* size 0x4 */

class CCSND_STR {
public:
    /* 0x0 */ unsigned int code;
    /* 0x4 */ char note;
    /* 0x5 */ char velocity;
    /* 0x6 */ char pan;
    /* 0x7 */ char loopnum;
    /* 0x8 */ unsigned short param[2];
}; /* size 0xc */

class CCSND_STR_BGM {
public:
    /* 0x0 */ signed short bgm1;
    /* 0x2 */ signed short bgm2;
    /* 0x4 */ signed short fadeTime;
    /* 0x6 */ signed short vol1;
    /* 0x8 */ signed short vol2;
    /* 0xA */ signed short param;
}; /* size 0xc */

class ccSndStrTbl {
public:
    /* 0x0 */ CCSND_STR* strse;
    /* 0x4 */ CCSND_STR_BGM* strbgm;
}; /* size 0x8 */

class ccSound {
public:
    /* 0x000 */ int mainVol;
    /* 0x004 */ int bgmVol;
    /* 0x008 */ int seVol;
    /* 0x00C */ int outputMode;
    /* 0x010 */ spointer iopSQAddrOld;
    /* 0x014 */ unsigned char standby;
    /* 0x015 */ unsigned char loadFlag;
    /* 0x016 */ unsigned char sndDebugFlag;
    /* 0x017 */ unsigned char gameStart;
    /* 0x018 */ int fieldNum;
    /* 0x01C */ int sdRemote[8];
    /* 0x03C */ int sdData[8];
    /* 0x05C */ unsigned char changeBgmVol;
    /* 0x05D */ unsigned char changeSeVol;
    /* 0x05E */ unsigned char fieldType;
    /* 0x05F */ unsigned char battleField;
    /* 0x060 */ unsigned char bgmChangeFlag;
    /* 0x061 */ unsigned char bgmStopFlag;
    /* 0x062 */ unsigned char moviePlayerFlag;
    /* 0x063 */ unsigned char gateHackFlag;
    /* 0x064 */ unsigned char sqNum;
    /* 0x065 */ char loopID[8];
    /* 0x070 */ SQTBL sqtbl[3];
    /* 0x094 */ SQ_FADE fade[3];
    /* 0x0D0 */ SELECTSE selWordsBuf[4];
    /* 0x0E0 */ CCSND_STR* strtbl;
    /* 0x0E4 */ ccSndStrTbl strsndtbl;
    /* 0x0EC */ int skillVoiceNum;
    /* 0x0F0 */ int sqLoadParam;
    /* 0x0F4 */ signed short loopNum[4][2];
    /* 0x104 */ char playtype;
    /* 0x105 */ char stageParam;
    /* 0x108 */ int free[4];
    /* 0x120 */ sceVu0FVECTOR freeVec; // sceVu0FVECTOR
    /* 0x130 */ unsigned char rpcCmd;
    /* 0x131 */ unsigned char rpcCmd3;
    /* 0x132 */ unsigned char waterFlag;
    /* 0x133 */ unsigned char tobjFlag;
    /* 0x134 */ unsigned char soundOffFlag;
    /* 0x135 */ unsigned char bgmWavFlag;
    /* 0x136 */ unsigned char evVoiceFlag;
    /* 0x137 */ unsigned char sqReadyFlag;
    /* 0x138 */ unsigned char staffRollFlag;
    /* 0x139 */ unsigned char wordsOffFlag; // Mutation
    /* 0x13A */ unsigned char pgBgmFlag; // Mutation
    /* 0x13C */ int wavCode;
    /* 0x140 */ int voiceCmdBuf[2];
    /* 0x148 */ int testVelocity;

    ccSound();
    void gameInterrupt();
    void ccFade();
    void ccSceneFade();
    void sdCommand();
    void initBeforeLoad();
    void initAfterLoad();
    void bgmChange();
    void strSeInit(int code);
    void strSeEnd();
    int GetMainVol()
    {
        return mainVol;
    }

    int GetOutputMode()
    {
        return outputMode;
    }

    SELECTSE* GetSelWordsBuf(int n)
    {
        return &selWordsBuf[n];
    }
}; /* size 0x150 */

extern ccSound* ccSnd;

void ccSetMainVol(int vol);
void ccSqPlay(int sqId);
void ccSqStop(int sqId);
void ccSqFade(int sqId, unsigned short per, int t, unsigned char sw);
void ccSqPlayFade(int sqId, unsigned short per, int t);
void ccSeOn(int code);
void ccSetInputVol(int vol);
void ccEvVoiceRequest(int grp, int num);
void ccEvVoiceStop();
void ccBgmPlay(int code);
void ccPgBgmInit();
void ccPgBgmEnd(int f);
void ccSndMoviePlayer(int sw, int bgm);
void ccSndWavInterlude(int playNum);
void ccSndChangeData(WaveData* wave, int old);
void ccBgmStop();
void tobjSeLoopStart(float* pos);
void tobjSeLoop(float* pos, float alpha);
void ccSoundFadeOut();
void ccSeOn3D(int code, float* pos);
void ccSeOn3DNote(int code, float* pos, char note);
void ccVoicePgFood(int id);
void ccSeSetParamInu(unsigned int param, ccChar* ch);

class SETBL {
public:
    /* 0x0 */ char progNo;
    /* 0x1 */ char port;
    /* 0x2 */ char ch;
    /* 0x3 */ char note;
    /* 0x4 */ char velocity;
    /* 0x5 */ char dummy;
    /* 0x6 */ short decay;
}; /* size 0x8 */

class SE_NT {
public:
    /* 0x0 */ int code;
    /* 0x4 */ char note;
    /* 0x5 */ char velocity;
    /* 0x6 */ short dummy;
}; /* size 0x8 */

void ccSetBgmVol(int vol);
void ccSetSeVol(int vol);
void ccSetOutputMode(int mode);
void ccSeOnNote(int code, char note);
int ccSeOn3DLoop(int code, float* pos);
void ccSeOffLoop(int code, int id);
void ccSeSetParamSPC(unsigned int param, ccChar* ch);
void ccSeSetParamPC(unsigned int param, ccChar* ch, int ccstype);
void ccSeSetParamEnemy(unsigned int param, ccChar* ch, int category);
void ccPortVolSet(int port, unsigned short vol);
void ccAllSoundOff();
void ccSndBgmCtrl();
void ccSndStreamSE(ccAnmNote* note);
void ccSndStreamCtrl(int code, STREAMDATA* sdata, int param);
void ccSndEvRequest(int cmd, int param1, int param2, int param3);
void ccVoiceRequest(int id, int mesNum);
int ccCheckVoiceGrp(int id);
void ccSndGameOver();
void ccSndGateHack(int sw);
int ccWordsPlay(int code, ccChar* cp);

void ccMesVoicePlay();
void ccSeOnPCStep(ccChar* pc);

void ccSndChangeOption();
void waterTest();
void bgmChurch();
void bgmBreed();
void skillVoicePlay();
void wavPlay();
void evVoicePlay();
void ccSndGateHackCtrl();

inline int SeVolOf(ccSound* s)
{
    return s->seVol;
}

inline int BgmVolOf(ccSound* s)
{
    return s->bgmVol;
}

#endif
