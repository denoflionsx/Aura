#ifndef PLAYER_H
#define PLAYER_H

#include "libvu0.h"
#include "source/spcchar.h"

class ccSpcChar;

class ccAnm;

class ccPlayer : public ccSpcChar {
public:
    /* 0x200 bit 0 */ unsigned char cameraFlag : 1;
    /* 0x200 bit 1 */ unsigned char inactiveSW : 1;
    /* 0x200 bit 2 */ unsigned char installSW : 1;
    /* 0x204 */ int ctrlType;
    /* 0x208 */ int progCtrlFlag;
    /* 0x20C */ float angleL;
    /* 0x210 */ float speedZ;
    /* 0x214 */ float speedRate2;
    /* 0x218 */ float camRotX;
    /* 0x21C */ float camRotZ;
    /* 0x220 */ float camDist;
    /* 0x224 */ float camOfsZ;
    /* 0x228 */ int camStep;
    /* 0x22C */ int camRotSpeedX;
    /* 0x230 */ int camRotSpeedZ;
    /* 0x234 */ float camDistSpeed;
    /* 0x238 */ int distTg;
    /* 0x23C */ float dircTg;
    /* 0x240 */ sceVu0FVECTOR posView;
    /* 0x250 */ sceVu0FVECTOR posCam;
    /* 0x260 */ sceVu0FVECTOR posEye;
    /* 0x270 */ sceVu0FVECTOR angle;
    /* 0x280 */ sceVu0FVECTOR* posTarget;
    /* 0x290 */ sceVu0FVECTOR movePos;
    /* 0x2A0 */ sceVu0FVECTOR startPos;
    /* 0x2B0 */ sceVu0FVECTOR goalPos;
    /* 0x2C0 */ sceVu0FVECTOR offsetPos;
    /* 0x2D0 */ sceVu0FVECTOR diskOffset;
    /* 0x2E0 */ ccAnm* skillAnm;
    /* 0x2E4 */ signed short targetCount;
    /* 0x2E6 */ signed short actOneTwoCnt;
    /* 0x2E8 */ signed short stressMeter;

    ccPlayer(int listNum);
    ~ccPlayer();
    void Main();
    int ControlMove();
    float PadLeverPower(float p);
    void AnimCtrl();
    void SetTargetDirc();
    void SetTargetDist();
    void CollisionTest();
    void MapLoopAdjustPos();
    int W2MPos(float* mp, float* wp);
    int W2PPos(float* pp, float* wp);
    int P2WPos(float* wp, float* pp);
    void CameraPosCalc();
    void CameraPosSet();
    void GateHackingOut();
    void ResultOfConditions();
    void CheckNote(ccAnmNote* note);
    int Attack(ccChar* tp, int);
    void DamageActuate(int dmg);
    void AttackCancel();
    void BreakSomething(ccChar* tp);
}; /* size 0x2f0 */
#ifndef PC_PORT
typedef char check_size_ccPlayer[sizeof(ccPlayer) == 0x2f0 ? 1 : -1];
#endif

class PLWORK {
public:
    /* 0x00 bit 0 */ unsigned char pauseSW : 1;
    /* 0x04 */ int skill;
    /* 0x08 */ int attack;
    /* 0x10 */ sceVu0FVECTOR camPos;
    /* 0x20 */ ccPlayer* pw;
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_PLWORK[sizeof(PLWORK) == 0x30 ? 1 : -1];
#endif

extern PLWORK plw;
#ifdef PC_PORT
// Kite while he exists: set as his ccPlayer is made, cleared as it goes. plw.pw isn't cleared
// when he's deleted, and ccParty::InitParty copies it into memberChar[0] at the next log-in's
// setup, so after a game over (or a return to the title) both point at the freed Kite until the
// new one is made. The port's readers (the UI mods' snapshot, the map) check against this.
extern ccPlayer* pcLivePlayer;
#endif
extern sceVu0FVECTOR scp;
extern sceVu0FVECTOR spp;
extern int dneFlag;
extern int pgRideFlag;

int ccTransPosW2M(float* m, float* w);
float ccSetGroundHeight(float x, float y);
int ccTransPosW2P(float* p, float* w);
int ccTransPosFW2LW(float* lw, float* fw);
int ccTransPosP2W(float* w, float* p);
int ccCheckGtHackAnm();

ccSpcChar* ccPlayerStart(int listNum, int cmd);
int ccPlayerMenuCheck();

void ccPlayerCheckNote(ccAnmNote* note);
void ccThPlayerDelete(void*);

#endif
