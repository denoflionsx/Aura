#ifndef OPENING_H
#define OPENING_H

#include "libvu0.h"

class BootMem_Control;
class DataLoad_Control;
class NextDataLoad_Control;
class ccAnm;
class ccCoord;
class ccDirectLight;
class ccDistantLight;
class ccLayer;
class ccMask;
class ccOmniLight;
class ccSpotLight;
class ccStream;

class ccOpening_Control {
public:
    /* 0x00 */ ccStream* m_ccsc;
    /* 0x04 */ int m_Mask;
    /* 0x08 */ signed short m_NowVol;
    /* 0x0A */ signed short m_Pushflg;
    /* 0x0C */ signed short m_Pushcnt;
    /* 0x0E */ signed short m_RepeatCount;
    /* 0x10 */ int m_NewGameSW;
    /* 0x14 */ int m_DemoCount;
    /* 0x18 */ int m_FlashCount;
    /* 0x1C */ float m_Alpha;
    /* 0x20 */ float m_Transparency;
    /* 0x24 */ float m_Transparency_ico;
    /* 0x28 */ float m_Transparency_win;
    /* 0x2C */ char* m_ico_D[5];
    /* 0x40 */ char* m_ico[5];
    /* 0x54 */ char* m_menu_D[5];
    /* 0x68 */ char* m_menu[5];
    /* 0x7C */ char* m_menu_Sel[5];
    /* 0x90 */ char* m_back[5];
    /* 0xA4 */ char* m_window[5];
    /* 0xB8 */ ccCoord* m_coord[5];
    /* 0xCC */ ccCoord* m_APP_coord[5];
    /* 0xE0 */ sceVu0FVECTOR m_ico_Dvec[5];
    /* 0x130 */ sceVu0FVECTOR m_app_Dvec[5];
    /* 0x180 */ ccLayer* m_Layer;
    /* 0x190 */ sceVu0FVECTOR m_Rot_ICO;
    /* 0x1A0 */ sceVu0FVECTOR testPOS;
    /* 0x1B0 */ ccOmniLight* m_O_light;
    /* 0x1B4 */ ccDistantLight* m_D_light;
    /* 0x1B8 */ ccDirectLight* m_Drec_light;
    /* 0x1BC */ ccSpotLight* m_Spot_light;
    /* 0x1C0 */ ccAnm* m_Camera;
    /* 0x1C4 */ ccAnm* m_A_ICO;
    /* 0x1C8 */ ccAnm* m_A_ICO_D;
    /* 0x1CC */ ccAnm* m_A_APP;
    /* 0x1D0 */ ccAnm* m_A_APP_D;
    /* 0x1D4 */ ccAnm* m_A_WIN;
    /* 0x1D8 */ ccAnm* m_A_BACK;
    /* 0x1DC */ ccAnm* m_A_BOOT;
    /* 0x1E0 */ ccMask* m_Cur;
    /* 0x1E4 */ int m_LogoAct;
    /* 0x1E8 */ int m_MainAct;
    /* 0x1EC */ int m_OpenAct;
    /* 0x1F0 */ int m_NutAct;
    /* 0x1F4 */ int m_DatAct;
    /* 0x1F8 */ int m_OptAct;
    /* 0x1FC */ int m_NextAct;
    /* 0x200 */ int m_BootAct;
    /* 0x204 */ int m_ErrFlg;
    /* 0x208 */ int m_ClFlg;
    /* 0x20C */ unsigned char m_ParoFLG;
    /* 0x20D */ unsigned char m_NutLock;
    /* 0x210 */ int m_Nut_CurNo;
    /* 0x214 */ int m_Ne_SW;
    /* 0x218 */ int m_Dat_SW;
    /* 0x21C */ int m_NextSW;
    /* 0x220 */ unsigned char m_LoadSW;
    /* 0x224 */ int m_OptSW;
    /* 0x228 */ int m_Trans_Wait;
    /* 0x22C */ int m_Max_CurNO;
    /* 0x230 */ unsigned char m_FlashFlg;
    /* 0x234 */ int m_StartMode;
    /* 0x238 */ DataLoad_Control* m_APP_DataLoad;
    /* 0x23C */ BootMem_Control* m_APP_BootMem;
    /* 0x240 */ NextDataLoad_Control* m_APP_NextDataLoad;

    int Main();
    int LogoMain();
    void MOVEcount();
    void AllAnimate();
    void AllTransparency();
    void AllDraw();
    void ChangeMainAct(int mode);
    void SetVolCcs();
    void Init();
    void Delete();
    ccOpening_Control();
    ~ccOpening_Control();
    void PlayOpeningStream();
    int PlayBootMemCard();
    void PlayNeutral();
    void PlayNewGame();
    void PlayParodyGame();
    void PlayDataLoad();
    void PlayOption();
    void PlayNextData();
    void MoveCurNut();
    void SwitchCur(int cur);
    void EndDataLoad();
    void SetStream(ccStream* ccs);
    void SetBootMemCard();
    void SetNeutral();
    void SetNewGame();
    void SetDataLoad();
    void SetOption(int mode);
    void SetNextData(int mode);
    void SetParodyGame();
}; /* size 0x250 */
#ifndef PC_PORT
typedef char check_size_ccOpening_Control[sizeof(ccOpening_Control) == 0x250 ? 1 : -1];
#endif

#endif
