#ifndef DESKTOP_H
#define DESKTOP_H

#include "libvu0.h"

class Acces_control;
class Audio_control;
class MailList_control;
class SaveData_control;
class WallData;
class Web_control;
class ccAnm;
class ccLayer;
class ccMask;
class ccStream;

class Desktop_control {
public:
    /* 0x00 */ ccStream* ccsc;
    /* 0x04 */ ccStream* Backccsc;
    /* 0x08 */ char* BackAnm[5];
    /* 0x1C */ char* IconAnm[6];
    /* 0x34 */ char* IconAnm_ON[6];
    /* 0x4C */ char* PageTitleAnm_R_O[6];
    /* 0x64 */ char* PageTitleAnm_L_O[6];
    /* 0x7C */ char* PageTitleAnm_R_I[6];
    /* 0x94 */ char* PageTitleAnm_L_I[6];
    /* 0xAC */ char* TitleLogo[6];
    /* 0xC4 */ char* LogoAnm[6];
    /* 0xDC */ char* OpenAnm[2];
    /* 0xE4 */ char* MailviewAnm[2];
    /* 0xEC */ char* WebnewsAnm;
    /* 0xF0 */ char* AccesAnm;
    /* 0xF4 */ char* AudioAnm;
    /* 0xF8 */ char* DataAnm[4];
    /* 0x108 */ ccAnm* BackBar;
    /* 0x10C */ ccAnm* Title;
    /* 0x110 */ ccAnm* ScrBack;
    /* 0x114 */ ccAnm* Back;
    /* 0x118 */ ccAnm* Icon;
    /* 0x11C */ ccAnm* PageTitle;
    /* 0x120 */ ccAnm* PageTitle_IN;
    /* 0x124 */ ccAnm* PageTitle_OUT;
    /* 0x128 */ ccAnm* Logo;
    /* 0x12C */ ccAnm* Opening;
    /* 0x130 */ ccAnm* Mailview;
    /* 0x134 */ ccAnm* Webnews;
    /* 0x138 */ ccAnm* Acces;
    /* 0x13C */ ccAnm* Audio;
    /* 0x140 */ ccAnm* Data;
    /* 0x144 */ ccAnm* NewIcon;
    /* 0x148 */ ccMask* mask;
    /* 0x14C */ WallData* tempWall;
    /* 0x150 */ int TmpCou;
    /* 0x154 */ int fl;
    /* 0x160 */ sceVu0FVECTOR IconPos[2];
    /* 0x180 */ float IconY;
    /* 0x184 */ float tmpIrot;
    /* 0x188 */ ccLayer* backlayer;
    /* 0x18C */ ccLayer* kanjilayer;
    /* 0x190 */ int dsel;
    /* 0x194 */ int LRflg;
    /* 0x198 */ int App;
    /* 0x19C */ int check;
    /* 0x1A0 */ int flg;
    /* 0x1A4 */ int NewMail;
    /* 0x1A8 */ int infoFlg;
    /* 0x1AC */ int DrawFlg;
    /* 0x1B0 */ int alpha;
    /* 0x1B4 */ unsigned char StartFlg;
    /* 0x1B5 */ unsigned char OpenFlg;
    /* 0x1B6 */ unsigned char Lock;
    /* 0x1B8 */ MailList_control* Mailer;
    /* 0x1BC */ Web_control* weber;
    /* 0x1C0 */ Acces_control* acces;
    /* 0x1C4 */ Audio_control* audio;
    /* 0x1C8 */ SaveData_control* save;

    Desktop_control();
    ~Desktop_control();
    void SetStream(ccStream* ccsc1);
    void SetWall();
    void PlayOpening();
    void AddAllList();
    void SelectMode();
    void ChooseMode();
    void NewIconDraw();
    void DrawBack();
    int DrawLogo();
    void DrawMailer();
    void DrawWebnews(int);
    void DrawAccess();
    void DrawAudio();
    void DrawData();
}; /* size 0x1d0 */
#ifndef PC_PORT
typedef char check_size_Desktop_control[sizeof(Desktop_control) == 0x1d0 ? 1 : -1];
#endif

extern unsigned char DESKTOP_FLG; // Set while the desktop thread runs

void ccThDesktopDelete(void* data);
void ccAddRequestFileListDesktop();
void ccThDesktop(void* data);

#endif
