#ifndef SOURCE_WEBNEWS_H
#define SOURCE_WEBNEWS_H

#include "msl_vector.h"
#include "source/rect.h"
#include "system/system.h"

#ifdef PC_PORT
#include "pc_input.h"
#endif

class HtmlData;
class ccLayer;
class ccKanji;
class ccMask;
class ccAnm;
class ccTscb;
class ccStream;

class Web_control {
public:
    /* 0x00 */ std::vector<HtmlData*> htmllist;
    /* 0x0C */ int Webmode;
    /* 0x10 */ int htmlnumber;
    /* 0x14 */ int Numremit;
    /* 0x18 */ int pushflg;
    /* 0x1C */ int pushcnt;
    /* 0x20 */ int listNO;
    /* 0x24 */ int Hi;
    /* 0x28 */ int PreMode;
    /* 0x2C */ int delflg;
    /* 0x30 */ int HtmlProccess;
    /* 0x34 */ int ChangeFlg;
    /* 0x38 */ int MinMax;
    /* 0x3C */ unsigned char WebFlg;
    /* 0x40 */ int MovePoint;
    /* 0x44 */ char KillFlg;
    /* 0x45 */ char subkill;
    /* 0x48 */ int NewWebNum;
    /* 0x4C */ ccLayer* Layer;
    /* 0x50 */ ccKanji* kanji;
    /* 0x54 */ ccMask* mask;
    /* 0x58 */ ccMask* WebMask;
    /* 0x5C */ ccMask* WebScrmask;
    /* 0x60 */ HtmlData* Html;
    /* 0x64 */ RECT scrsize;
    /* 0x74 */ RECT laysize;
    /* 0x84 */ RECT scrweb;
    /* 0x94 */ RECT websize;
    /* 0xA4 */ ccAnm* PageBack;
    /* 0xA8 */ ccTscb* tscb;
    /* 0xAC */ signed short RepeatCount;
    /* 0xB0 */ int shiftRemit;
    /* 0xB4 */ int UpRemit;

    int MainWebNews();
    Web_control();
    ~Web_control();
    void AddHtmlList();
    void ResetWebNews();
    void SetData(ccStream* ccsc, ccLayer* layer);
    void WebDataSet();
    HtmlData* WebList();
    void HtmlDataSet();
    void DrawBack();
    void MoveCur();
    void WebMove();
    void WriteList();
    void TimeAlphaCurDraw(int x, int y, int Modeflg, ccMask* MaskData);
    void SetLength();
    void DrawPage();
    void SetWebLength();
    void SetWeb();
    int setPage();
    static void LoadHtml(ccTscb* tscb);
    void DeleteWeb();
    void PreviwWeb();

    unsigned char KeyRepeat(unsigned int key)
    {
#ifdef PC_PORT
        if ((key == 0x1000 && PC_WheelStep(-1)) || (key == 0x4000 && PC_WheelStep(1))) {
            return 1; // (the mouse wheel: a step, pc_input.h)
        }
#endif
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
}; /* size 0xb8 */
#ifndef PC_PORT
typedef char check_size_Web_control[sizeof(Web_control) == 0xb8 ? 1 : -1];
#endif

#endif
