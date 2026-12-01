#include "source/sndlib.h"
#include "source/evWav1.h"
#include "source/evWav2.h"
#include "source/evWav3.h"
#include "source/evWav4.h"
#include "source/setbl.h"
#include "source/sndSYS.h"
#include "libsdr.h"
#include "modmsin.h"
#include "source/common.h"
#include "source/skillparam.h"
#include "source/strtbl.h"
#include "source/stream.h"
#include "system/libccs2.h"
#include "system/libccs.h"
#include "source/event.h"
#include "source/ccSaveData.h"
#include "source/mother.h"
#include "source/camera.h"
#include "source/world_man.h"
#include "source/roottown.h"
#include "source/player.h"
#include "system/syshelper.h"
#include "source/calc.h"
#include "math.h"
#include "string.h"
#include "source/seWavTbl.h"
#include "source/sndtbl.h"
#include "source/town01.h"
#include "source/voicetbl.h"
#include "cslmidi.h"
#include <iterator>
#include "source/skilltbl.h"
#include "imoq/text.h"
#include "source/constants.h"

static int looptest;
// Unused

static int seHitAttr(int hitAttr);
static void ccSndStreamBGM(int param);

class VOICE_BANK {
public:
    /* 0x00 */ unsigned int ofs;
    /* 0x04 */ unsigned int siz;
    /* 0x08 */ unsigned int mode;
    /* 0x0C */ unsigned int vol;
    /* 0x10 */ char fName[48];
}; /* size 0x40 */

static VOICE_BANK vBank __attribute__((aligned(64)));
static VOICE_DATA* vdRequest;
static int voiceFile;

static int calcVel(float* pos, SETBL* se);
static int calcPan(float* pos);

inline int MainVolOf(ccSound* s)
{
    return s->mainVol;
}
inline int OutputModeOf(ccSound* s)
{
    return s->outputMode;
}

void ccSetMainVol(int vol)
{
    int volume;
    int cur = MainVolOf(ccSnd);
    if (cur != vol) {
        volume = (vol * 0x3FFF) >> 8;
        ccSnd->mainVol = vol;
        ccSnd->sdRemote[0] = 1;
        ccSnd->sdData[0] = volume;
    }
}

void ccSetBgmVol(int vol)
{
    int volume = vol;
    if (vol < 0) {
        volume = 0;
    }
    if (vol > 256) {
        volume = 256;
    }

    if (vol != BgmVolOf(ccSnd)) {
        ccSnd->bgmVol = volume;

        ccSnd->changeBgmVol = 1;
    }
}

void ccSetSeVol(int vol)
{
    int volume = vol;
    if (vol < 0) {
        volume = 0;
    }
    if (vol > 256) {
        volume = 256;
    }

    if (vol != SeVolOf(ccSnd)) {
        ccSnd->seVol = volume;

        ccSnd->changeSeVol = 1;
    }
}

void ccSetInputVol(int vol)
{
    sceSdRemote(1, 0x8010, 0xF80, vol);
    sceSdRemote(1, 0x8010, 0x1080, vol);
}

void ccSetOutputMode(int mode)
{
    if (mode == OutputModeOf(ccSnd)) {
        return;
    }
    if ((unsigned int)mode < 2) {
        ccSnd->outputMode = mode;

        // The sound thread sends command 3 and its argument to the IOP.
        ccSnd->sdRemote[2] = 3;
        ccSnd->sdData[2] = mode;
    }
}

void ccSndChangeOption()
{
    if (ccSnd->changeBgmVol != 0) {
        if (game->GetStatus() == 5) {
            switch (game->area) {
            case 0:
                if (ccSnd->stageParam == 3) {
                    if (ccSnd->free[0] == 0) {
                        ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                        ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                    }
                    else {
                        ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                        ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                    }
                }
                else {
                    ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                    ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                    ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                }
                break;

            case 1:
            case 2:
                if (ccSnd->stageParam == 2) {
                    if (ccSnd->free[1] != 1) {
                        ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                    }
                    else {
                        ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                        ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                    }
                }
                else {
                    switch (ccSnd->playtype) {
                    case 1:
                    case 2:
                        ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                        ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                        ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                        break;
                    default:
                        ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                        ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                        ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                        break;
                    }
                }
                break;
            default:
                ccPortVolSet(1, ccSnd->sqtbl[0].vol);
                ccPortVolSet(2, ccSnd->sqtbl[1].vol);
                ccPortVolSet(3, ccSnd->sqtbl[2].vol);
                break;
            }
        }
        else {
            ccPortVolSet(1, ccSnd->sqtbl[0].vol);
            ccPortVolSet(2, ccSnd->sqtbl[1].vol);
            ccPortVolSet(3, ccSnd->sqtbl[2].vol);
        }
        ccSnd->changeBgmVol = 0;
    }

    if (ccSnd->changeSeVol != 0) {
        ccPortVolSet(0, 256);

        ccSnd->changeSeVol = 0;
    }
}

void ccSqPlay(int sqId)
{
    int hdport;
    int midiport;

    if (sqId < ccSnd->sqNum) {
        if (sqStatus[sqId] == 1 || sqStatus[sqId] == 3) {
            return;
        }

        hdport = ccSnd->sqtbl[sqId].hdPort;
        midiport = ccSnd->sqtbl[sqId].midiPort;

        hdSynPortVol[hdport] = ccSnd->sqtbl[sqId].vol;
        ccPortVolSet(hdport, hdSynPortVol[hdport]);
        ccSndCmd3(midiport + 0x110, 0);
        sqStatus[sqId] = 1;
    }
}

void ccSqPlayVol(int sqId, unsigned short vol)
{
    int hdport;
    int midiport;

    if (sqId >= ccSnd->sqNum) {
        return;
    }
    if (sqStatus[sqId] == 1 || sqStatus[sqId] == 3) {
        return;
    }

    hdport = ccSnd->sqtbl[sqId].hdPort;
    midiport = ccSnd->sqtbl[sqId].midiPort;

    if (vol > ccSnd->sqtbl[sqId].vol) {
        vol = ccSnd->sqtbl[sqId].vol;
    }

    hdSynPortVol[hdport] = vol;
    ccPortVolSet(hdport, hdSynPortVol[hdport]);
    ccSndCmd3(midiport + 0x110, 0);
    sqStatus[sqId] = 1;
}

void ccSqStop(int sqId)
{
    int midiport;

    if (sqId < ccSnd->sqNum) {
        midiport = ccSnd->sqtbl[sqId].midiPort;

        if (sqStatus[sqId] == 1 || sqStatus[sqId] == 3) {
            ccSndCmd3(midiport + 0x20, 0);
            ccSnd->fade[midiport].fadeSw = 0;
            sqStatus[sqId] = 0;
        }
    }
}

void ccSqFade(int sqId, unsigned short per, int t, unsigned char sw)
{
    int nowVol;
    int endVol;
    int hdport;
    int midiport;

    if (sqId < ccSnd->sqNum) {
        hdport = ccSnd->sqtbl[sqId].hdPort;
        midiport = ccSnd->sqtbl[sqId].midiPort;

        ccSnd->fade[midiport].fadeSw = sw;

        ccSnd->fade[midiport].time = t;
        nowVol = hdSynPortVol[hdport] << 8;
        endVol = (ccSnd->sqtbl[sqId].vol * per) & 0x1FF00;

        ccSnd->fade[midiport].rate = (nowVol - endVol) / t;
        ccSnd->fade[midiport].volume = nowVol;
        ccSnd->fade[midiport].endVol = endVol >> 8;
    }
}

// Fades a sequence in from silence
void ccSqPlayFade(int sqId, unsigned short per, int t)
{
    if (sqId < 3) {
        ccSqPlayVol(sqId, 0);
        ccSqFade(sqId, per, t, 1);
    }
}

void ccSqCrossFade(int out, int in, int t)
{
    ccSqFade(out, 0, t, 3);
    if (in < 3) {
        ccSqPlayVol(in, 0);
        ccSqFade(in, 256, t, 1);
    }
}

void ccSeOn(int code)
{
    SETBL* se = &seData[code];

    if (se->progNo < 0) {
        return;
    }

    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | (((char)se->progNo & 0x7F) << 8)) == 0
        ? sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0x90) & 0xFF) | ((se->note & 0x7F) << 8) | ((se->velocity & 0x7F) << 16))
        : 0;
}

void ccSeOnNote(int code, char note)
{
    SETBL* se;

    if (note < 0) {
        note = 0;
    }
    se = &seData[code];
    if (se->progNo < 0) {
        return;
    }

    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | (((char)se->progNo & 0x7F) << 8)) == 0
        ? sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0x90) & 0xFF) | ((note & 0x7F) << 8) | ((se->velocity & 0x7F) << 16))
        : 0;
}

void ccSeOn3D(int code, float* pos)
{
    sceMSInHsMsg hsMsg;
    SETBL* se;
    int velocity;
    int panpot;
    unsigned short cdeg;

    se = &seData[code];
    if (se->progNo < 0) {
        return;
    }

    velocity = calcVel(pos, se);

    if (velocity > se->velocity) {
        velocity = se->velocity;
    }

    ccSnd->testVelocity = velocity;
    if (velocity < 0) {
        return;
    }

    panpot = calcPan(pos);
    cdeg = panpot;

    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | ((se->progNo & 0x7F) << 8));

    sceMSIn_MakeHsPrePanpot(&hsMsg, se->ch, panpot >> 16);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    if (cdeg > 0x4000 && cdeg < 0xC000) {
        sceMSIn_MakeHsPrePitchBend(&hsMsg, se->ch, 120, 63);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    }
    sceMSIn_MakeHsNoteOn(&hsMsg, se->ch, se->note, 0, velocity);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
}

void ccSeOn3DNote(int code, float* pos, char note)
{
    sceMSInHsMsg hsMsg;
    SETBL* se;
    int velocity;
    int panpot;
    unsigned short cdeg;

    se = &seData[code];
    if (se->progNo < 0) {
        return;
    }
    if (note < 0) {
        return;
    }

    velocity = calcVel(pos, se);
    if (velocity > se->velocity) {
        velocity = se->velocity;
    }
    if (velocity < 0) {
        return;
    }

    panpot = calcPan(pos);
    cdeg = panpot;

    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | ((se->progNo & 0x7F) << 8));

    sceMSIn_MakeHsPrePanpot(&hsMsg, se->ch, panpot >> 16);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    if (cdeg > 0x4000 && cdeg < 0xC000) {
        sceMSIn_MakeHsPrePitchBend(&hsMsg, se->ch, 120, 63);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    }

    sceMSIn_MakeHsNoteOn(&hsMsg, se->ch, note, 0, velocity);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
}

int ccSeOn3DLoop(int code, float* pos)
{
    sceMSInHsMsg hsMsg;
    SETBL* se;
    int velocity;
    int panpot;
    unsigned short cdeg;
    int id;
    int i;

    se = &seData[code];
    if (se->progNo < 0) {
        return -1;
    }

    velocity = calcVel(pos, se);
    if (velocity == -1) {
        return -1;
    }

    panpot = calcPan(pos);
    cdeg = panpot;

    for (i = 0; i < std::ssize(ccSnd->loopID); i++) {
        if (ccSnd->loopID[i] == -1) {
            ccSnd->loopID[i] = i;
            id = i;
            break;
        }
        if (i == 7) {
            return -1;
        }
    }
    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | ((se->progNo & 0x7F) << 8));

    sceMSIn_MakeHsPrePanpot(&hsMsg, se->ch, panpot >> 16);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    if (cdeg > 0x4000 && cdeg < 0xC000) {
        sceMSIn_MakeHsPrePitchBend(&hsMsg, se->ch, 120, 63);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    }

    sceMSIn_MakeHsNoteOn(&hsMsg, se->ch, se->note, id, velocity);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);

    return id;
}

static int calcVel(float* pos, SETBL* se)
{
    sceVu0FVECTOR cpos;
    float dist;
    float x;
    float y;
    float z;
    int velocity;
    float per;
    float decay;

    if ((spointer)activeCamPtr <= 0) {
        return 127;
    }

    sceVu0CopyVector(cpos, activeCamPtr->pos);
    x = pos[0] - cpos[0];
    y = pos[1] - cpos[1];
    z = pos[2] - cpos[2];
    dist = sqrtf(x * x + y * y + z * z);
    dist = 5500.0f * se->decay / 256.0f - dist;
    decay = dist;
    if (decay < 0.0f) {
        decay = 0.0f;
    }

    per = decay / 10.0f;
    velocity = se->velocity * per / 100.0f;
    if (velocity <= 0) {
        return -1;
    }

    if (velocity > 127) {
        velocity = 127;
    }

    return velocity;
}

static int calcPan(float* pos)
{
    sceVu0FVECTOR cpos;
    sceVu0FVECTOR viewPos;
    float deg;
    short deg2;
    float x;
    float y;
    unsigned short cdeg;
    float degCam;
    short degCam2;
    float pandeg;
    int panpot;
    int param;
    if ((spointer)activeCamPtr <= 0) {
        return 0x3F0000;
    }

    sceVu0CopyVector(cpos, activeCamPtr->pos);
    sceVu0CopyVector(viewPos, activeCamPtr->view);

    deg = atan2f(pos[1] - cpos[1], pos[0] - cpos[0]);
    if (deg == 0.0f && checkCameraType() == 1) {
        return 0x3F0000;
    }

    deg2 = RAD2DEG(deg);

    x = viewPos[0] - cpos[0];
    y = viewPos[1] - cpos[1]; // Unused
    degCam = atan2f(y, x);
    degCam2 = RAD2DEG(degCam);
    cdeg = deg2 - degCam2;

    pandeg = DEG2RAD(cdeg);
    panpot = 63.0f - 63.0f * sinf(pandeg);
    param = (panpot << 16) + cdeg;
    return param;
}

void ccSeOffLoop(int code, int id)
{
    sceMSInHsMsg hsMsg;
    SETBL* se;

    se = &seData[code];
    if (se->progNo < 0) {
        return;
    }

    sceMSIn_MakeHsNoteOff(&hsMsg, se->ch, se->note, id);
    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    ccSnd->loopID[id] = -1;
}

void ccSeOnPCStep(ccChar* pc)
{
    int code;
    int name;
    char note;
    sceVu0FVECTOR pos;
    ccCharBaseParam* bp;
    int hitAttr;
    // Unused
    hitAttr = pc->GetHitAttribute();
    sceVu0CopyVector(pos, pc->pos);

    bp = pc->base;

    name = bp->id;

    code = seHitAttr(hitAttr);
    if (code == 202) {
        return;
    }

    switch (name) {
    case 0:
        note = 60;
        break;
    case 1:
        note = 62;
        break;
    case 2:
    case 8:
    case 3:
        note = 58;
        break;
    case 6:
        note = 64;
        break;
    case 10:
        note = 61;
        break;
    case 15:
        note = 63;
        break;
    default:
        note = 61;
        break;
    }
    ccSeOn3DNote(code, pos, note);
}

static int seHitAttr(int hitAttr)
{
    int code;

    code = hitAttr & 0xF0F0F0;
    switch (code) {
    case 0xC000:
        code = 0x15;
        break;
    case 0x606060:
        code = 0x16;
        break;

    case 0x505050:
        code = 0x17;
        break;
    case 0x404040:
        code = 0x17;
        break;
    case 0xE0E0E0:
        code = 0x1C;
        break;
    case 0xD0D0D0:
        code = 0x16;
        break;
    case 0xC0C0C0:
        code = 0x1C;
        break;
    case 0x70C0E0:
        code = 0x19;
        break;
    case 0x60B0D0:
        code = 0x1A;
        break;
    case 0x4080:
    case 0x6040:
    case 0x5030:
        code = 0x18;
        break;
    case 0x3060:
        code = 0x18;
        break;
    case 0x2040:
        code = 0x18;
        break;
    case 0x90B0C0:
        code = 0x1B;
        break;
    case 0x20F0:
        code = 0x18;
        break;
    case 0x405060:
        code = 0x18;
        break;
    case 0x304050:
        code = 0x18;
        break;
    case 0xC0D000:
        code = 0x37;
        break;
    case 0xB06010:
        code = 0x31;
        break;
    case 0x8080F0:
        code = 0x32;
        break;

    default:
        code = 0xCA;
        break;
    }
    return code;
}

void ccSeSetParamSPC(unsigned int param, ccChar* ch)
{
    ccCharBaseParam* bp = ch->GetBaseParam();
    SE_NT* setbl;
    sceVu0FVECTOR pos;
    sceVu0CopyVector(pos, ch->pos);

    setbl = spcSeTbl[bp->id];

    if (setbl) {
        setbl += param;

        if (setbl->code >= 0) {
            if (param == 0) {
                ccSeOnPCStep(ch);
            }

            else if (setbl->note) {
                ccSeOn3DNote(setbl->code, pos, setbl->note);
            }
            else {
                ccSeOn3D(setbl->code, pos);
            }
        }
    }
}

inline char SeStepNote(int ccstype)
{
    switch (ccstype) {
    case 0:
        return 60;
    case 1:
        return 65;
    case 2:
        return 58;
    default:
        return 61;
    }
}

void ccSeSetParamPC(unsigned int param, ccChar* ch, int ccstype)
{
    sceVu0FVECTOR pos;
    int hitAttr;
    int code;
    char note;

    if (param == 0) {
        hitAttr = ch->GetHitAttribute();
        sceVu0CopyVector(pos, ch->pos);
        code = seHitAttr(hitAttr);
        if (code == 202) {
            return;
        }

        note = SeStepNote(ccstype);
        ccSeOn3DNote(code, pos, note);
    }
}

void ccSeSetParamEnemy(unsigned int param, ccChar* ch, int category)
{
    SE_NT* setbl;
    sceVu0FVECTOR pos;

    sceVu0CopyVector(pos, ch->pos);

    setbl = enemySeTbl[category];

    if (setbl) {
        setbl += param;

        if (setbl->code >= 0) {
            if (setbl->note) {
                ccSeOn3DNote(setbl->code, pos, setbl->note);
            }
            else {
                ccSeOn3D(setbl->code, pos);
            }
        }
    }
}

void ccSeSetParamInu(unsigned int param, ccChar* ch)
{
    SE_NT* setbl;
    sceVu0FVECTOR pos;

    sceVu0CopyVector(pos, ch->pos);

    setbl = &inuSeData[param];

    if (setbl->code >= 0) {
        if (param < 2) {
            ccSeSetParamPC(0, ch, 0);
            return;
        }
        if (setbl->note) {
            ccSeOn3DNote(setbl->code, pos, setbl->note);
        }
        else {
            ccSeOn3D(setbl->code, pos);
        }
    }
}

void ccPortVolSet(int port, unsigned short vol)
{
    int portParam;
    int volume = 0;

    portParam = port + 0xB0;

    switch (port) {
    case 0:
        volume = (256 * ccSnd->seVol) >> 8;
        break;
    case 1:
    case 2:
    case 3:
        volume = (vol * BgmVolOf(ccSnd)) >> 8;
        break;
    }

    hdSynPortVol[port] = volume;

    ccSndCmd(portParam, volume);
}

void ccAllSoundOff()
{
    if (ccSnd->stageParam != 2) {
        ccSnd->fade[0].fadeSw = 0;
        ccSnd->fade[1].fadeSw = 0;
        ccSnd->soundOffFlag = 1;

        ccEvVoiceStop();
    }
}

void ccSoundFadeOut()
{
    ccSqFade(0, 0, 8, 3);
    ccSqFade(1, 0, 8, 3);
    ccSqFade(2, 0, 8, 3);
}

void ccSndBgmCtrl()
{
    switch (ccSnd->sqLoadParam) {
    case 2:
        switch (worldman->GetTownType()) {
        case 0:
            ccSnd->stageParam = 1;
            ccSnd->waterFlag = 0;
            if (saveData->GetCrisis() == 1) {
                ccSqPlay(2);
            }
            break;
        case 2:
            if (saveData->GetCrisis() == 1) {
                ccSqPlay(2);
            }
            break;
        case 1:
        case 3:
            ccSqPlay(2);
            break;
        case 4:
            break;
        }

        ccSqPlay(0);
        break;
    case 6:
    case 7:
        break;
    case 4:
        if (!game->CheckSceneReplace()) {
            ccSnd->sqReadyFlag = 1;
            return;
        }
        [[fallthrough]];
    case 3:
    case 5:
        if (ccSnd->staffRollFlag == 1) {
            ccSnd->staffRollFlag = 0;
        }
        else {
            switch (ccSnd->playtype) {
            case 0:
                ccSqPlay(0);
                break;
            case 1:
                ccSqPlay(0);
                ccSqPlay(2);
                break;
            case 2:
                ccSqPlay(2);
                break;
            case 3:
                break;
            }
        }
        break;
    case 1:

        if (ccSnd->staffRollFlag == 1) {
            ccSnd->staffRollFlag = 0;
        }
        else {
            switch (saveData->dtBgm) {
            case 7:
            case 27:
            case 47:
                ccSqPlay(1);
                break;
            default:
                ccSqPlay(0);
                break;
            }
        }
        break;
    default:

        ccSqPlay(0);
        break;
    }

    ccSnd->sqReadyFlag = 1;
}

void waterTest()
{
    sceMSInHsMsg hsMsg;
    SETBL* se;
    sceVu0FVECTOR pos1;
    sceVu0FVECTOR pos2;
    float dist;
    int velocity;
    unsigned short vol;
    int i;
    int id;
    float per;
    float decay;
    float xpos;

    int areaFlag = 0;
    ROOTTOWN01* rt;

    rt = (ROOTTOWN01*)worldman->roottown;
    if (rt) {
        if (worldman->GetTownType() == 0) {
            if ((spointer)activeCamPtr > 0) {
                pos1[0] = 0.0f;
                pos1[1] = 0.0f;
                pos1[2] = 0.0f;
                pos1[2] = 1.0f;
                sceVu0CopyVector(pos2, activeCamPtr->pos);
                xpos = pos2[0];
                pos2[0] = 0.0f;

                pos2[2] = 0.0f;

                se = &seData[42];

                decay = 3000.0f * se->decay / 256.0f;

                dist = ccGetDist(pos1, pos2);
                if (dist < 1700.0f) {
                    dist = 0.0f;
                    areaFlag = 1;
                }
                else {
                    dist -= 1700.0f;
                }

                dist = decay - dist;
                if (dist < 0.0f) {
                    dist = 0.0f;
                }

                per = dist / 10.0f;
                velocity = se->velocity * per / 100.0f;
                if (velocity <= 0) {
                    velocity = 0;
                }
                if (velocity > 127) {
                    velocity = 127;
                }
                if (xpos < -3000.0f && areaFlag == 0 && velocity < 48) {
                    velocity = 48;
                }

                if (pos2[1] < -6300.0f && xpos < 0.0f && areaFlag == 0) {
                    velocity = 48;
                }
                if (velocity > se->velocity) {
                    velocity = se->velocity;
                }
                vol = velocity;

                if (!ccSnd->waterFlag) {
                    for (i = 0; i < std::ssize(ccSnd->loopID); i++) {
                        if (ccSnd->loopID[i] == -1) {
                            ccSnd->loopID[i] = i;
                            id = i;
                            break;
                        }
                        if (i == 7) {
                            return;
                        }
                    }

                    sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | ((se->progNo & 0x7F) << 8));

                    sceMSIn_MakeHsNoteOn(&hsMsg, se->ch, se->note, id, 127);
                    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
                    sceMSIn_MakeHsExpression(&hsMsg, se->ch, se->note, id, 0);
                    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
                    ccSnd->waterFlag = 1;
                    looptest = id;
                }
                else {
                    se = &seData[42];
                    sceMSIn_MakeHsPanpot(&hsMsg, se->ch, se->note, looptest, 60);
                    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);

                    sceMSIn_MakeHsExpression(&hsMsg, se->ch, se->note, looptest, vol);
                    sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
                }
            }
        }
    }
}

void tobjSeLoopStart(float*)
{
    sceMSInHsMsg hsMsg;
    SETBL* se;
    int i;
    int id;

    if (!ccSnd->tobjFlag) {
        se = &seData[44];

        for (i = 0; i < std::ssize(ccSnd->loopID); i++) {
            if (ccSnd->loopID[i] == -1) {
                ccSnd->loopID[i] = i;
                id = i;
                break;
            }
            if (i == 7) {
                return;
            }
        }

        sceMSIn_PutMsg(msinCtxPtr, se->port, ((se->ch | 0xC0) & 0xFF) | ((se->progNo & 0x7F) << 8));

        sceMSIn_MakeHsNoteOn(&hsMsg, se->ch, se->note, id, 127);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
        sceMSIn_MakeHsExpression(&hsMsg, se->ch, se->note, id, 0);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
        looptest = id;
        if (id > -1) {
            ccSnd->tobjFlag = 1;
        }
    }
}

void tobjSeLoop(float* pos, float alpha)
{
    sceMSInHsMsg hsMsg;
    sceVu0FVECTOR cpos;
    float dist;
    float x, y, z;
    int velocity;
    float per;
    float decay;
    SETBL* se;
    int panpot;
    unsigned short cdeg;

    if (ccSnd->tobjFlag) {
        if (looptest > -1) {
            ccSnd->tobjFlag = 1;
        }

        se = &seData[44];

        sceVu0CopyVector(cpos, activeCamPtr->pos);
        x = pos[0] - cpos[0];
        y = pos[1] - cpos[1];
        z = pos[2] - cpos[2];
        dist = sqrtf(x * x + y * y + z * z);
        dist = 15000.0f * se->decay / 256.0f - dist;
        decay = dist;
        if (decay < 0.0f) {
            decay = 0.0f;
        }
        per = decay / 10.0f;
        velocity = se->velocity * per / 100.0f;
        if (velocity <= 0) {
            velocity = 0;
        }
        if (velocity > 127) {
            velocity = 127;
        }

        velocity = velocity * alpha;

        panpot = calcPan(pos);
        cdeg = panpot;

        sceMSIn_MakeHsPanpot(&hsMsg, se->ch, se->note, looptest, panpot >> 16);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
        if (cdeg > 0x4000 && cdeg < 0xC000) {
            sceMSIn_MakeHsPitchBend(&hsMsg, se->ch, se->note, looptest, 120, 63);
            sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
        }

        sceMSIn_MakeHsExpression(&hsMsg, se->ch, se->note, looptest, velocity);
        sceMSIn_PutHsMsg(msinCtxPtr, se->port, &hsMsg);
    }
}

void bgmChurch()
{
    sceVu0FVECTOR pos1;
    sceVu0FVECTOR pos2;
    float dist;
    unsigned short vol;
    float per;
    float xpos;
    int block;
    int volume;

    block = game->GetBlock();

    if (ccSnd->free[0] == 0) {
        ccSqPlayVol(0, 0);
        ccSnd->free[0] = 1;
        ccSnd->free[1] = block;
        ccSndCmd3(0x300, 0);
    }
    if (ccSnd->free[1] != block) {
        if (block == 1) {
            hdSynPortVol[2] = 256;
            ccPortVolSet(2, hdSynPortVol[2]);
            ccSndCmd3(0x130, 0);
            sqStatus[1] = 1;

            ccSqFade(0, 0, 30, 3);
        }
        else {
            ccSndCmd3(0x130, 0);
            sqStatus[0] = 1;

            ccSqFade(1, 0, 30, 3);
        }
    }

    if (block != 1) {
        pos1[0] = 0.0f;
        pos1[1] = 3500.0f;
        pos1[2] = 0.0f;
        sceVu0CopyVector(pos2, activeCamPtr->pos);

        pos2[0] = 0.0f;

        pos2[2] = 0.0f;
        xpos = ccGetDist(pos1, pos2);
        per = 3500.0f - xpos;
        if (per < 0.0f) {
            per = 0.0f;
        }
        dist = per / 35.0f;
        vol = 2.56f * dist;
        volume = (vol * ccSnd->bgmVol) >> 8;
        if (hdSynPortVol[1] != volume) {
            ccPortVolSet(1, vol);
        }
    }
    ccSnd->free[1] = block;
}

void bgmBreed()
{
    sceVu0FVECTOR ppos;
    float dist;
    ccDummyPosRotChunk* dmy;
    if (ccSnd->pgBgmFlag) {
        return;
    }
#ifdef PC_PORT
    // The sound thread runs on while the scene changes: no player (logging out) or no town reads
    // through null pointers, which the PS2 survived (logged for upstream)
    if (!plw.pw || !worldman || !worldman->roottown || !worldman->roottown->ccs) {
        return;
    }
#endif
    if (ccSnd->free[3] == 0) {
        dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF("DMY_merchant6", 0);
#ifdef PC_PORT
        if (!dmy) {
            return;
        }
#endif
        sceVu0CopyVector(ccSnd->freeVec, dmy->pos);
        ccSnd->free[3] = 1;
    }
    sceVu0CopyVector(ppos, plw.pw->pos);

    dist = ccGetDist(ccSnd->freeVec, ppos);

    if (ccSnd->free[0] == 0) {
        if (dist < 1000.0f) {
            ccSqCrossFade(0, 1, 30);
            ccSnd->free[0] = 1;
        }
    }

    else if (!(dist <= 1200.0f)) {
        ccSqCrossFade(1, 0, 30);
        ccSnd->free[0] = 0;
    }
}

void ccSndStreamSE(ccAnmNote* note)
{
    if (!ccSnd->moviePlayerFlag) {
        switch (note->event) {
        case 1:
        case 2:
        case 3:
            break;

        case 4:
            if (ccSnd->strsndtbl.strbgm) {
                ccSndStreamBGM(note->param);
            }
            break;
        }
    }
}

static inline void SqFadeIn(int sqId, unsigned short per, int t)
{
    if (sqId < 3) {
        ccSqPlayVol(sqId, 0);
        ccSqFade(sqId, per, t, 1);
    }
}

static void ccSndStreamBGM(int)
{
    CCSND_STR_BGM* bgm = ccSnd->strsndtbl.strbgm;
    if (bgm->bgm1 < 0) {
        if (bgm->param != 5) {
            ccSnd->strsndtbl.strbgm++;
            return;
        }
        return;
    }

    switch (bgm->param) {
    case 0:
        ccSqPlay(bgm->bgm1);
        break;
    case 1:
        ccSqStop(bgm->bgm1);
        if (bgm->vol1 != -1) {
            ccPortVolSet(bgm->bgm1 + 1, bgm->vol1);
        }
        if (bgm->bgm2 != -1) {
            ccSqStop(bgm->bgm2);
        }
        break;
    case 2:
        SqFadeIn(bgm->bgm1, bgm->vol1, bgm->fadeTime);
        break;
    case 3:
        ccSqFade(bgm->bgm1, bgm->vol1, bgm->fadeTime, 3);
        break;
    case 4:
        ccSqCrossFade(bgm->bgm1, bgm->bgm2, bgm->fadeTime);
        break;
    }

    ccSnd->strsndtbl.strbgm++;
}

void ccSndStreamCtrl(int code, STREAMDATA* sdata, int param)
{
    int sflag = sdata->size;
    int i;

    if (!ccSnd->moviePlayerFlag) {
        strPtr->strcode = code;
        if (param == 0) {
            if (sflag & 1) {
                switch (code) {
                case 0x8:
                case 0x3A:
                case 0x7F:
                case 0x80:
                case 0x81:
                case 0x82:
                    ccSnd->stageParam = 0;
                    hdSynPortVol[2] = 256;
                    ccPortVolSet(2, hdSynPortVol[2]);
                    ccSndCmd3(0x130, 0);
                    sqStatus[1] = 1;
                    ccSqFade(0, 0, 30, 3);
                    break;
                case 0x19:
                case 0x1A:
                    ccSqFade(0, 0, 30, 1);
                    break;
                case 0x38:
                    ccSnd->battleField = 0;
                    ccSndCmd3(0x130, 0);
                    ccSqFade(0, 0, 30, 3);
                    ccSqFade(1, 256, 30, 1);
                    break;
                case 0x39:
                    ccSqFade(1, 0, 30, 3);
                    break;
                case 0x57:
                    ccSqFade(0, 0, 30, 3);
                    break;
                case 0x7E:
                    if (!ccSnd->bgmChangeFlag) {
                        ccSqFade(0, 0, 30, 3);
                    }
                    else {
                        ccSqFade(1, 0, 30, 3);
                    }
                    break;
                case 0x83:
                    if (!ccSnd->bgmChangeFlag) {
                        ccSqFade(0, 0, 30, 3);
                    }
                    else {
                        ccSqFade(1, 0, 30, 3);
                    }
                    ccSnd->battleField = 0;
                    break;
                case 0x84:
                    ccSqFade(1, 0, 30, 3);
                    break;
                case 0x85:
                    ccSnd->battleField = 0;
                    ccSndCmd3(0x130, 0);
                    ccSqFade(0, 0, 30, 3);
                    ccSqFade(1, 256, 30, 1);
                    sqStatus[1] = 1;
                    break;
                case 0x86:
                    ccSqFade(0, 0, 30, 3);
                    break;
                case 0x76:
                case 0x77:
                case 0x78:
                case 0x79:
                case 0x7A:
                case 0x7B:
                case 0x7C:
                case 0x7D:
                    ccSqFade(0, 128, 30, 1);
                    break;
                }
            }
        }
        else if ((sflag & 2) && game->GetStatus() != 7) {
            switch (code) {
            case 0x3:
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 30, 1);
                break;
            case 0x8:
                ccSqStop(0);
                ccSqStop(1);
                break;
            case 0x9:
                break;
            case 0xC:
                ccSqPlay(1);
                break;
            case 0xD:
                ccSnd->stageParam = 0;
                for (i = 0; i < std::ssize(ccSnd->loopID); i++) {
                    if (ccSnd->loopID[i] != -1) {
                        ccSeOffLoop(42, ccSnd->loopID[i]);
                        break;
                    }
                }
                break;
            case 0x19:
            case 0x1A:
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 30, 1);
                break;
            case 0x57:
                ccSqPlayVol(1, 0);
                ccSqFade(1, 256, 30, 1);
                break;
            case 0x83:
                ccSqPlayVol(1, 0);
                ccSqFade(1, 256, 30, 1);
                break;
            case 0x84:
                ccSnd->battleField = 1;
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 30, 1);
                break;
            case 0x85:
                ccSnd->battleField = 1;
                ccSqStop(1);
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 30, 1);
                break;
            case 0x86:
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 30, 1);
                break;
            case 0x87:
                break;
            case 0x71:
                if (game->field == 16) {
                    ccSqPlay(0);
                    ccSqPlay(2);
                }
                break;
            case 0x76:
            case 0x77:
            case 0x78:
            case 0x79:
            case 0x7A:
            case 0x7B:
            case 0x7C:
            case 0x7D:
                ccSqFade(0, 256, 30, 1);
                break;
            }
        }
    }
}

void ccSndEvRequest(int cmd, int param1, int param2, int param3)
{
    switch (cmd) {
    case 0:
        ccSqPlay(param1);
        break;
    case 1:
        break;
    case 2:
        ccSqFade(param1, param2, param3, 3);
        break;
    case 3:
        break;
    case 4:
        if (param2 == -1) {
            ccSeOn(param1);
        }
        else {
            ccSeOnNote(param1, param2);
        }
        break;

    case 7:
        ccEvVoiceStop();
        break;
    case 8:
        ccPortVolSet(param1, param2);
        break;

    case 10:
        ccSnd->staffRollFlag = 1;
        break;
    }
}

int ccWordsPlay(int code, ccChar* cp)
{
    ccCharBaseParam* bp;

    if (ccSnd->wordsOffFlag) {
        return -1;
    }
    if (eventMng->puppetShow) {
        return -1;
    }

    if (!((bp = cp->GetBaseParam())->type & 5)) {
        return -1;
    }
    if (code >= ccGetSkillCount()) {
        return -1;
    }

    ccSnd->selWordsBuf[ccSnd->skillVoiceNum].charType = bp->id;
    ccSnd->selWordsBuf[ccSnd->skillVoiceNum].skillID = code;
    ccSnd->skillVoiceNum++;
    if (ccSnd->skillVoiceNum > 3) {
        ccSnd->skillVoiceNum = 3;
    }

    return 0;
}

static VOICE_DATA* voiceData[] = {
    voiceKiteTbl,    voiceMiaTbl,   voiceOrkaTbl, voiceMerlawTbl, voiceSunaTbl,   voiceUsagiTbl,   voiceValTbl,
    voiceGettyouTbl, voicePiroTbl,  voiceWaizTbl, voiceElkuTbl,   voiceNatumeTbl, voiceReichelTbl, voiceGaruTbl,
    voiceRyoukoTbl,  voiceBlackTbl, voiceMistTbl, voiceHerubaTbl, voiceSpc18Tbl,  voiceSpc19Tbl,   voiceSpc20Tbl,
};
static_assert(std::size(voiceData) == imoq::kTotalCharacterCount);

static const char* spcVoiceData[] = {
    "cdrom0:\\VOICE2\\SPC00.BIN", "cdrom0:\\VOICE2\\SPC01.BIN", "cdrom0:\\VOICE2\\SPC02.BIN", "cdrom0:\\VOICE2\\SPC03.BIN", "cdrom0:\\VOICE2\\SPC04.BIN",
    "cdrom0:\\VOICE2\\SPC05.BIN", "cdrom0:\\VOICE2\\SPC06.BIN", "cdrom0:\\VOICE2\\SPC07.BIN", "cdrom0:\\VOICE2\\SPC08.BIN", "cdrom0:\\VOICE2\\SPC09.BIN",
    "cdrom0:\\VOICE2\\SPC10.BIN", "cdrom0:\\VOICE2\\SPC11.BIN", "cdrom0:\\VOICE2\\SPC12.BIN", "cdrom0:\\VOICE2\\SPC13.BIN", "cdrom0:\\VOICE2\\SPC14.BIN",
    "cdrom0:\\VOICE2\\SPC15.BIN", "cdrom0:\\VOICE2\\SPC16.BIN", "cdrom0:\\VOICE2\\SPC17.BIN", "cdrom0:\\VOICE2\\SPC18.BIN", "cdrom0:\\VOICE2\\SPC19.BIN",
    "cdrom0:\\VOICE2\\SPC20.BIN",
};
static_assert(std::size(spcVoiceData) == imoq::kTotalCharacterCount);

static VOICE_DATA* voiceDataE[] = {
    voiceKiteTblE,    voiceMiaTblE,   voiceOrkaTblE, voiceMerlawTblE, voiceSunaTblE,   voiceUsagiTblE,   voiceValTblE,
    voiceGettyouTblE, voicePiroTblE,  voiceWaizTblE, voiceElkuTblE,   voiceNatumeTblE, voiceReichelTblE, voiceGaruTblE,
    voiceRyoukoTblE,  voiceBlackTblE, voiceMistTblE, voiceHerubaTblE, voiceSpc18TblE,  voiceSpc19TblE,   voiceSpc20TblE,
};
static_assert(std::size(voiceDataE) == imoq::kTotalCharacterCount);

static const char* spcVoiceDataE[] = {
    "cdrom0:\\VOICE2_E\\SPC00_E.BIN", "cdrom0:\\VOICE2_E\\SPC01_E.BIN", "cdrom0:\\VOICE2_E\\SPC02_E.BIN", "cdrom0:\\VOICE2_E\\SPC03_E.BIN",
    "cdrom0:\\VOICE2_E\\SPC04_E.BIN", "cdrom0:\\VOICE2_E\\SPC05_E.BIN", "cdrom0:\\VOICE2_E\\SPC06_E.BIN", "cdrom0:\\VOICE2_E\\SPC07_E.BIN",
    "cdrom0:\\VOICE2_E\\SPC08_E.BIN", "cdrom0:\\VOICE2_E\\SPC09_E.BIN", "cdrom0:\\VOICE2_E\\SPC10_E.BIN", "cdrom0:\\VOICE2_E\\SPC11_E.BIN",
    "cdrom0:\\VOICE2_E\\SPC12_E.BIN", "cdrom0:\\VOICE2_E\\SPC13_E.BIN", "cdrom0:\\VOICE2_E\\SPC14_E.BIN", "cdrom0:\\VOICE2_E\\SPC15_E.BIN",
    "cdrom0:\\VOICE2_E\\SPC16_E.BIN", "cdrom0:\\VOICE2_E\\SPC17_E.BIN", "cdrom0:\\VOICE2_E\\SPC18_E.BIN", "cdrom0:\\VOICE2_E\\SPC19_E.BIN",
    "cdrom0:\\VOICE2_E\\SPC20_E.BIN",
};
static_assert(std::size(spcVoiceDataE) == imoq::kTotalCharacterCount);

void skillVoicePlay()
{
    int playFlag = 0;
    int i;
    const char* openfile;
    int selNum;
    VOICE_DATA* vdata;
    int skillNum;
    unsigned char skillType;
    SELECTSE choice;

    if (ccSnd->skillVoiceNum) {
        for (i = 0; i < std::ssize(ccSnd->selWordsBuf); i++) {
            if (ccSnd->selWordsBuf[i].charType != -1) {
                playFlag = 1;
                selNum = i;
                break;
            }
        }
        if (playFlag) {
            choice = *ccSnd->GetSelWordsBuf(selNum);
            if (saveData->voice == 0) {
                openfile = spcVoiceData[choice.charType];
            }
            else {
                openfile = spcVoiceDataE[choice.charType];
            }
            if (openfile) {
                imoq::CopyText(vBank.fName, openfile);

                if (saveData->voice == 0) {
                    vdata = voiceData[choice.charType];
                }
                else {
                    vdata = voiceDataE[choice.charType];
                }

                if (ccGetSkillParam(choice.skillID)->type & 1) {
                    skillType = 0;
                }
                else {
                    skillType = 1;
                }

                switch (choice.charType) {
                case 0:
                case 7:
                case 11:
                    if (!skillType) {
                        skillNum = choice.skillID - 6;
                    }
                    else {
                        skillNum = choice.skillID - 123;
                    }
                    break;
                case 1:
                case 2:
                case 3:
                case 6:
                case 12:
                    if (!skillType) {
                        skillNum = choice.skillID - 33;
                    }
                    else {
                        skillNum = choice.skillID - 123;
                    }
                    break;
                case 5:
                case 13:
                    if (!skillType) {
                        skillNum = choice.skillID - 123;
                    }
                    else {
                        skillNum = choice.skillID - 123;
                    }
                    break;
                case 8:
                case 14:
                    if (!skillType) {
                        skillNum = choice.skillID - 96;
                    }
                    else {
                        skillNum = choice.skillID - 123;
                    }
                    break;
                case 4:
                case 15:
                    if (!skillType) {
                        skillNum = choice.skillID - 60;
                    }
                    else {
                        skillNum = choice.skillID - 114;
                    }
                    break;
                case 9:
                case 10:
                case 16:
                case 17:
                    if (!skillType) {
                        skillNum = 0;
                    }
                    else {
                        skillNum = choice.skillID - 150;
                    }
                    break;
                case 18:
                    if (saveData->voice == 0) {
                        if (!skillType) {
                            skillNum = 0;
                        }
                        else {
                            skillNum = 1;
                        }
                    }
                    else {
                        if (!skillType) {
                            skillNum = 0;
                        }
                        else {
                            skillNum = choice.skillID - 150;
                        }
                    }
                    break;
                case 19:
                    if (saveData->voice == 0) {
                        if (!skillType) {
                            skillNum = 0;
                        }
                        else {
                            skillNum = 1;
                        }
                    }
                    else {
                        if (!skillType) {
                            skillNum = choice.skillID - 96;
                        }
                        else {
                            skillNum = choice.skillID - 123;
                        }
                    }
                    break;
                case 20:
                    if (saveData->voice == 0) {
                        if (!skillType) {
                            skillNum = 0;
                        }
                        else {
                            skillNum = 1;
                        }
                    }
                    else {
                        if (!skillType) {
                            skillNum = choice.skillID - 6;
                        }
                        else {
                            skillNum = choice.skillID - 123;
                        }
                    }
                    break;
                default:
                    skillNum = choice.skillID - 6;
                    break;
                }

                vdata = &vdata[skillNum];

                if (vdata->ofs != -1) {
                    vBank.ofs = vdata->ofs;
                    vBank.siz = vdata->siz;
                    vBank.vol = 0x6FFF6FFF;

                    sewordCmd(0x80E0, (spointer)&vBank);

                    for (i = 0; i < std::ssize(ccSnd->selWordsBuf); i++) {
                        ccSnd->selWordsBuf[i].charType = -1;
                        ccSnd->selWordsBuf[i].skillID = -1;
                    }
                    ccSnd->skillVoiceNum = 0;
                }
            }
        }
    }
}

static int bgmWavCmd;

void ccBgmPlay(int code)
{
    if (ccSnd->bgmWavFlag != 1) {
        ccSnd->wavCode = code;
        ccSnd->bgmWavFlag = 1;
        bgmWavCmd = 0x8020;
    }
}

void ccBgmStop()
{
    if (ccSnd->bgmWavFlag != 1) {
        ccSnd->bgmWavFlag = 1;
        bgmWavCmd = 0x120;
    }
}

static int bgmParam[8][2] = {
    { 2, 0x7FFF7FFF }, { 0, 0x7FFF7FFF }, { 0, 0x7FFF7FFF }, { 0, 0x7FFF7FFF }, { 0, 0x7FFF7FFF }, { 2, 0x7FFF7FFF }, { 0, 0x7FFF7FFF }, { 2, 0x7FFF7FFF },
};

void wavPlay()
{
    VOICE_DATA* vdata;
    int volL;
    int volR;
    int volume;

    switch (bgmWavCmd) {
    case 0x8020:
        vdata = &bgmWavTbl[ccSnd->wavCode];
        vBank.ofs = vdata->ofs;
        vBank.siz = vdata->siz;
        vBank.mode = bgmParam[ccSnd->wavCode][0];
        if (ccSnd->outputMode) {
            if (ccSnd->wavCode == 7) {
                vBank.mode = vBank.mode;
            }
        }
        else if (ccSnd->wavCode == 7) {
            vBank.mode = vBank.mode;
        }
        volume = bgmParam[ccSnd->wavCode][1];
        volL = volume >> 16;
        volR = volume & 0x7FFF;
        volL = (volL * ccSnd->bgmVol) >> 8;
        volR = (volR * ccSnd->bgmVol) >> 8;
        vBank.vol = (volL << 16) + volR;

        imoq::CopyText(vBank.fName, "cdrom0:\\VOICE\\");

        imoq::AppendText(vBank.fName, "BGM.BIN");

        sewordCmd(0x80F0, (spointer)&vBank);

        break;
    case 0x120:
        sewordCmd(0x120, 0);
        break;
    }

    ccSnd->bgmWavFlag = 0;
}

void ccEvVoiceRequest(int evNum, int mesNum)
{
    int volNum;

    if (evNum < -1) {
        ccVoiceRequest(evNum, mesNum);
        return;
    }
    volNum = evNum / 100 + 1;

    switch (volNum) {
    case 1:
        if (evNum < 50) {
            if (saveData->parodyFlag == 0) {
                if (saveData->voice == 0) {
                    vdRequest = evVoiceDataVol1M[evNum];
                }
                else {
                    vdRequest = evVoiceDataVol1ME[evNum];
                }
                voiceFile = 6;
            }
            else {
                return;
            }
        }
        else {
            if (saveData->voice == 0) {
                vdRequest = evVoiceDataVol1S[evNum - 50];
            }
            else {
                vdRequest = evVoiceDataVol1SE[evNum - 50];
            }
            voiceFile = 7;
        }
        if (vdRequest) {
            vdRequest = &vdRequest[mesNum];
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case 2:
        if (evNum < 150) {
            if (saveData->parodyFlag == 0) {
                if (saveData->voice == 0) {
                    vdRequest = evVoiceDataVol2M[evNum - 100];
                }
                else {
                    vdRequest = evVoiceDataVol2ME[evNum - 100];
                }
                voiceFile = 9;
            }
            else {
                return;
            }
        }
        else {
            if (saveData->voice == 0) {
                vdRequest = evVoiceDataVol2S[evNum - 150];
            }
            else {
                vdRequest = evVoiceDataVol2SE[evNum - 150];
            }
            voiceFile = 10;
        }
        if (vdRequest) {
            vdRequest = &vdRequest[mesNum];
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case 3:
        if (evNum < 250) {
            if (saveData->parodyFlag == 0) {
                if (saveData->voice == 0) {
                    vdRequest = evVoiceDataVol3M[evNum - 200];
                }
                else {
                    vdRequest = evVoiceDataVol3ME[evNum - 200];
                }
                voiceFile = 12;
            }
            else {
                return;
            }
        }
        else {
            if (saveData->voice == 0) {
                vdRequest = evVoiceDataVol3S[evNum - 250];
            }
            else {
                vdRequest = evVoiceDataVol3SE[evNum - 250];
            }
            voiceFile = 13;
        }
        if (vdRequest) {
            vdRequest = &vdRequest[mesNum];
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case 4:
        if (evNum < 350) {
            if (saveData->parodyFlag == 0) {
                if (saveData->voice == 0) {
                    vdRequest = evVoiceDataVol4M[evNum - 300];
                }
                else {
                    vdRequest = evVoiceDataVol4ME[evNum - 300];
                }
                voiceFile = 15;
            }
            else {
                return;
            }
        }
        else {
            if (saveData->voice == 0) {
                vdRequest = evVoiceDataVol4S[evNum - 350];
            }
            else {
                vdRequest = evVoiceDataVol4SE[evNum - 350];
            }
            voiceFile = 16;
        }
        if (vdRequest) {
            vdRequest = &vdRequest[mesNum];
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    }
}

void ccMesVoicePlay()
{
    int i;

    ccSnd->evVoiceFlag = 1;

    for (i = 0; i < std::ssize(ccSnd->voiceCmdBuf); i++) {
        if (ccSnd->voiceCmdBuf[i] == -1) {
            ccSnd->voiceCmdBuf[i] = 0x80E0;
            break;
        }
    }
}

static const char* evVoiceFile[20] = {
    "cdrom0:\\VOICE\\PGUSO.BIN",   "cdrom0:\\VOICE\\FOUNTAIN.BIN", "cdrom0:\\VOICE\\PARTY.BIN",   "cdrom0:\\VOICE\\SPCTALK.BIN", "cdrom0:\\VOICE\\PRESENT.BIN",
    "cdrom0:\\VOICE\\INU.BIN",     "cdrom0:\\VOICE\\EVVOL1.BIN",   "cdrom0:\\VOICE\\EVVOL1S.BIN", "cdrom0:\\VOICE\\EVVOL1P.BIN", "cdrom0:\\VOICE\\EVVOL2.BIN",
    "cdrom0:\\VOICE\\EVVOL2S.BIN", "cdrom0:\\VOICE\\EVVOL2P.BIN",  "cdrom0:\\VOICE\\EVVOL3.BIN",  "cdrom0:\\VOICE\\EVVOL3S.BIN", "cdrom0:\\VOICE\\EVVOL3P.BIN",
    "cdrom0:\\VOICE\\EVVOL4.BIN",  "cdrom0:\\VOICE\\EVVOL4S.BIN",  "cdrom0:\\VOICE\\EVVOL4P.BIN", "cdrom0:\\VOICE\\FOOD.BIN",    "cdrom0:\\VOICE\\BOSSTALK.BIN",
};

static const char* evVoiceFileE[21] = {
    "cdrom0:\\VOICE_E\\PGUSO_E.BIN",  "cdrom0:\\VOICE_E\\FOUNT_E.BIN",  "cdrom0:\\VOICE_E\\PARTY_E.BIN",  "cdrom0:\\VOICE_E\\SPCTALKE.BIN",
    "cdrom0:\\VOICE_E\\PRESENTE.BIN", "cdrom0:\\VOICE_E\\INU_E.BIN",    "cdrom0:\\VOICE_E\\EVVOL1_E.BIN", "cdrom0:\\VOICE_E\\EVVOL1SE.BIN",
    "cdrom0:\\VOICE_E\\EVVOL1P.BIN",  "cdrom0:\\VOICE_E\\EVVOL2_E.BIN", "cdrom0:\\VOICE_E\\EVVOL2SE.BIN", "cdrom0:\\VOICE_E\\EVVOL2P.BIN",
    "cdrom0:\\VOICE_E\\EVVOL3_E.BIN", "cdrom0:\\VOICE_E\\EVVOL3SE.BIN", "cdrom0:\\VOICE_E\\EVVOL3P.BIN",  "cdrom0:\\VOICE_E\\EVVOL4_E.BIN",
    "cdrom0:\\VOICE_E\\EVVOL4SE.BIN", "cdrom0:\\VOICE_E\\EVVOL4P.BIN",  "cdrom0:\\VOICE_E\\FOOD_E.BIN",   "cdrom0:\\VOICE_E\\BSTALK_E.BIN",
    "cdrom0:\\VOICE_E\\MIAE.BIN",
};

void evVoicePlay()
{
    int i;

    if (!ccSnd->evVoiceFlag) {
        return;
    }

    for (i = 0; i < std::ssize(ccSnd->voiceCmdBuf); i++) {
        switch (ccSnd->voiceCmdBuf[i]) {
        case 0x80E0:
            vBank.ofs = vdRequest->ofs;
            vBank.siz = vdRequest->siz;
            vBank.mode = 0;
            vBank.vol = 0x6FFF6FFF;

            if (saveData->voice == 0) {
                imoq::CopyText(vBank.fName, evVoiceFile[voiceFile]);
            }
            else {
                imoq::CopyText(vBank.fName, evVoiceFileE[voiceFile]);
            }

            sewordCmd(0x80E0, (spointer)&vBank);
            ccSnd->evVoiceFlag = 0;
            ccSnd->voiceCmdBuf[i] = -1;
            break;
        case 0x120:
            sewordCmd(0x120, 0);
            ccSnd->evVoiceFlag = 0;
            ccSnd->voiceCmdBuf[i] = -1;
            break;
        case -1:
            break;
        }
    }
}

void ccEvVoiceStop()
{
    int i;

    if (ccSnd->pgBgmFlag) {
        return;
    }
    ccSnd->evVoiceFlag = 1;

    for (i = 0; i < std::ssize(ccSnd->voiceCmdBuf); i++) {
        if (ccSnd->voiceCmdBuf[i] == -1) {
            ccSnd->voiceCmdBuf[i] = 0x120;
            break;
        }
    }
}

void ccVoiceRequest(int id, int mesNum)
{
    if (ccSnd->wordsOffFlag) {
        return;
    }
    switch (id) {
    case -2:

        if (saveData->voice == 0) {
            vdRequest = &chibigusoTbl[mesNum];
        }
        else {
            vdRequest = &chibigusoTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -3:
        if (saveData->voice == 0) {
            vdRequest = &gusoponTbl[mesNum];
        }
        else {
            vdRequest = &gusoponTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -4:
        if (saveData->voice == 0) {
            vdRequest = &kizokuTbl[mesNum];
        }
        else {
            vdRequest = &kizokuTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -5:
        if (saveData->voice == 0) {
            vdRequest = &ironTbl[mesNum];
        }
        else {
            vdRequest = &ironTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -6:
        if (saveData->voice == 0) {
            vdRequest = &poisonTbl[mesNum];
        }
        else {
            vdRequest = &poisonTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -7:
        if (saveData->voice == 0) {
            vdRequest = &boneTbl[mesNum];
        }
        else {
            vdRequest = &boneTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -8:
        if (saveData->voice == 0) {
            vdRequest = &suneTbl[mesNum];
        }
        else {
            vdRequest = &suneTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -9:
        if (saveData->voice == 0) {
            vdRequest = &aquaTbl[mesNum];
        }
        else {
            vdRequest = &aquaTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -10:
        if (saveData->voice == 0) {
            vdRequest = &milkTbl[mesNum];
        }
        else {
            vdRequest = &milkTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -11:
        if (saveData->voice == 0) {
            vdRequest = &rockerTbl[mesNum];
        }
        else {
            vdRequest = &rockerTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -12:
        if (saveData->voice == 0) {
            vdRequest = &woodTbl[mesNum];
        }
        else {
            vdRequest = &woodTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0;
                ccMesVoicePlay();
            }
        }
        break;
    case -13:

        if (saveData->voice == 0) {
            vdRequest = &inu0VoiceTbl[mesNum];
        }
        else {
            vdRequest = &inu0VoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 5;
                ccMesVoicePlay();
            }
        }
        break;
    case -14:
        if (saveData->voice == 0) {
            vdRequest = &inu1VoiceTbl[mesNum];
        }
        else {
            vdRequest = &inu1VoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 5;
                ccMesVoicePlay();
            }
        }
        break;
    case -15:
        if (saveData->voice == 0) {
            vdRequest = &inu2VoiceTbl[mesNum];
        }
        else {
            vdRequest = &inu2VoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 5;
                ccMesVoicePlay();
            }
        }
        break;
    case -16:
        if (saveData->voice == 0) {
            vdRequest = &inu3VoiceTbl[mesNum];
        }
        else {
            vdRequest = &inu3VoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 5;
                ccMesVoicePlay();
            }
        }
        break;
    case -20:

        if (saveData->voice == 0) {
            vdRequest = &fountainVoiceTbl[mesNum];
        }
        else {
            vdRequest = &fountainVoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 1;
                ccMesVoicePlay();
            }
        }
        break;
    case -30:

        if (saveData->voice == 0) {
            vdRequest = &partyInOutVoiceTbl[mesNum];
            voiceFile = 2;
        }
        else if (mesNum >= 3 && mesNum < 6 && saveData->GetTalkNum(1)) {
            vdRequest = &miaVoiceTblE[mesNum - 3];
            voiceFile = 20;
        }
        else {
            vdRequest = &partyInOutVoiceTblE[mesNum];
            voiceFile = 2;
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case -31:
        if (saveData->voice == 0) {
            vdRequest = &spcTalkVoiceTbl[mesNum];
            voiceFile = 3;
        }
        else if (mesNum >= 2 && mesNum < 4 && saveData->GetTalkNum(1)) {
            vdRequest = &miaVoiceTblE[mesNum + 1];
            voiceFile = 20;
        }
        else {
            vdRequest = &spcTalkVoiceTblE[mesNum];
            voiceFile = 3;
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case -32:
        if (saveData->voice == 0) {
            vdRequest = &presentVoiceTbl[mesNum];
            voiceFile = 4;
        }
        else if (mesNum >= 5 && mesNum < 10 && saveData->GetTalkNum(1)) {
            vdRequest = &miaVoiceTblE[mesNum];
            voiceFile = 20;
        }
        else {
            vdRequest = &presentVoiceTblE[mesNum];
            voiceFile = 4;
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                ccMesVoicePlay();
            }
        }
        break;
    case -40:

        if (saveData->voice == 0) {
            vdRequest = &fidhellVoiceTbl[mesNum];
        }
        else {
            vdRequest = &fidhellVoiceTblE[mesNum];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 0x13;
                ccMesVoicePlay();
            }
        }
        break;
    }
}

int ccCheckVoiceGrp(int id)
{
    switch (id) {
    case 0x9A:
    case 0x9B:
        return -2;
    case 0x9C:
    case 0x9D:
        return -3;
    case 0x91:
        return -4;
    case 0x92:
        return -5;
    case 0x93:
        return -6;
    case 0x94:
        return -7;
    case 0x95:
        return -8;
    case 0x96:
        return -9;
    case 0x97:
        return -0xA;
    case 0x98:
        return -0xB;
    case 0x99:
        return -0xC;
    case 0x8D:
        return -0xD;
    case 0x8E:
        return -0xE;
    case 0x8F:
        return -0xF;
    case 0x90:
        return -0x10;
    default:

        return -1;
    }
}

void ccVoicePgFood(int id)
{
    if (game->inBattle == 0) {
        if (saveData->voice == 0) {
            vdRequest = &voiceFoodTbl[id];
        }
        else {
            vdRequest = &voiceFoodTblE[id];
        }
        if (vdRequest) {
            if (vdRequest->ofs != -1) {
                voiceFile = 18;
                ccMesVoicePlay();
            }
        }
    }
}

void ccPgBgmInit()
{
    if (game->area == 1) {
        ccEvVoiceStop();
        ccSqFade(0, 0, 8, 3);
        ccSqFade(1, 0, 8, 3);
    }
    else if (game->area == 0) {
        ccSqFade(0, 0, 8, 3);
        ccSqFade(1, 0, 8, 3);
        ccSnd->pgBgmFlag = 1;
    }
}

void ccPgBgmEnd(int param)
{
    if (ccSnd->pgBgmFlag) {
        ccSnd->pgBgmFlag = 0;
        return;
    }
    ccBgmStop();

    if (param == 0) {
        if (ccSnd->playtype != 3 && ccSnd->playtype != 2) {
            switch (ccSnd->playtype) {
            case 0:
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 10, 1);
                break;
            case 1:
                ccSqPlayVol(0, 0);
                ccSqFade(0, 256, 10, 1);
                break;
            }
        }
    }

    ccSnd->bgmChangeFlag = 0;
}

void ccSndGameOver()
{
    ccSnd->gameInterrupt();

    ccSqFade(0, 0, 20, 3);
    ccSqFade(1, 0, 20, 3);
    ccSqFade(2, 0, 20, 3);
}

void ccSndGateHack(int sw)
{
    switch (sw) {
    case 0:
        ccSnd->gateHackFlag = 1;

        ccSqFade(0, 0, 20, 3);
        ccSqFade(2, 0, 20, 3);
        break;

    case 1:
        ccSnd->gateHackFlag = 2;
        break;
    case 2:
        ccSnd->gateHackFlag = 0;
        break;
    }
}

void ccSndGateHackCtrl()
{
    switch (ccSnd->gateHackFlag) {
    case 0:
        break;
    case 1:
        ccSnd->ccSceneFade();
        break;
    case 2:
        ccSqPlayVol(0, 0);
        ccSqFade(0, 256, 20, 1);
        ccSqPlayVol(2, 0);
        ccSqFade(2, 256, 20, 1);
        ccSnd->gateHackFlag++;
        break;
    case 3:
        ccSnd->ccSceneFade();
        break;
    }
}

void ccSndMoviePlayer(int sw, int playNum)
{
    if (sw == 0) {
        switch (playNum) {
        case 7:
        case 27:
        case 47:
            ccSqStop(1);
            break;
        default:
            ccSqStop(0);
            break;
        }
        ccSnd->moviePlayerFlag = 1;
        return;
    }
    switch (playNum) {
    case 7:
    case 27:
    case 47:
        ccSqPlay(1);
        break;
    default:
        ccSqPlay(0);
        break;
    }
    ccSnd->moviePlayerFlag = 0;
}

// Plays BGM.BIN wave 7 over silenced sequences until it ends or is cancelled
void ccSndWavInterlude(int playNum)
{
    int wait;

    switch (playNum) {
    case 7:
    case 27:
    case 47:
        ccSqFade(1, 0, 10, 1);
        ccBreathThread(10);
        ccPortVolSet(2, 0);
        break;
    default:
        ccSqFade(0, 0, 10, 1);
        ccBreathThread(10);
        ccPortVolSet(1, 0);
        break;
    }
    ccBgmPlay(7);
    wait = 60;
    while (wait--) {
        ccBreathThread(1);
    }
    while (1) {
        ccBreathThread(1);
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            break;
        }
    }
    ccBgmStop();
    switch (playNum) {
    case 7:
    case 27:
    case 47:
        ccSqFade(1, 256, 10, 1);
        break;
    default:
        ccSqFade(0, 256, 10, 1);
        break;
    }
    ccBreathThread(10);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/sndlib_registry.inc" // (the asset tools' text and tables)
#endif

#ifdef PC_PORT
// port/assets/voice.cpp (the voice banks as one WAV per line): which bank file each voice table's
// lines are in, as the game picks them: the party's (voiceData), the four volumes' event scenes
// (evVoiceDataVol*: main, sub, parody; Japanese and English), and evVoiceFile by index for the rest.
extern "C" void PC_VoiceBanksVol1(void (*each)(const void*, const char*, void*), void* ctx);
extern "C" void PC_VoiceBanksVol2(void (*each)(const void*, const char*, void*), void* ctx);
extern "C" void PC_VoiceBanksVol3(void (*each)(const void*, const char*, void*), void* ctx);
extern "C" void PC_VoiceBanksVol4(void (*each)(const void*, const char*, void*), void* ctx);
extern "C" void PC_VoiceBanks(void (*each)(const void* table, const char* path, void* ctx), void* ctx)
{
    for (int i = 0; i < std::ssize(voiceData); i++) {
        each(voiceData[i], spcVoiceData[i], ctx);
        each(voiceDataE[i], spcVoiceDataE[i], ctx);
    }
    // The volumes' event scenes: each evWav file lists its own (PC_VoiceBanksVol)
    PC_VoiceBanksVol1(each, ctx);
    PC_VoiceBanksVol2(each, ctx);
    PC_VoiceBanksVol3(each, ctx);
    PC_VoiceBanksVol4(each, ctx);
}

extern "C" const char* PC_VoiceFile(int index, int english)
{
    if (index < 0 || index >= (english ? (int)std::size(evVoiceFileE) : (int)std::size(evVoiceFile))) {
        return 0;
    }
    return english ? evVoiceFileE[index] : evVoiceFile[index];
}
#endif
