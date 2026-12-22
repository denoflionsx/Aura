#include "string.h"
#include "pc_language.h"
#include "source/loaddisp.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/stream.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "imoq/text.h"

class ccLoadDisp {
public:
    /* 0x000 */ ccLayer* loadLayer;
    /* 0x004 */ ccLayer* backLayer;
    /* 0x008 */ ccKanji* kanji[5];
    /* 0x01C */ ccAnm* backAnm;
    /* 0x020 */ ccStream* back;
    /* 0x024 */ ccStream* waku;
    /* 0x028 */ ccMask* wakuMask;
    /* 0x02C */ char dest1[64];
    /* 0x06C */ char dest2[64];
    /* 0x0AC */ char dest3[64];
    /* 0x0EC */ char svname1[64];
    /* 0x12C */ char svname2[64];
    /* 0x16C */ int strcode;
    /* 0x170 */ int loadType;
    /* 0x174 */ int dispFlag;
    /* 0x178 */ int alpha;
    /* 0x17C */ float sx;
    /* 0x180 */ float sy;
    /* 0x184 */ float x1;
    /* 0x188 */ float y1;
    /* 0x18C */ float x2;
    /* 0x190 */ float y2;
    /* 0x194 */ float x3;
    /* 0x198 */ float y3;
    /* 0x19C */ int loadDispFlag;

    ccLoadDisp();

    ~ccLoadDisp();
    void setupInit();
    void townSetup();
    void serverSetup();
    void fieldSetup();
    void allDisp(int sw);
    void townDisp();
    void fieldDisp();
    void serverDisp();

    void DrawBack()
    {
        worldman->SetActiveLayer(0);
        backAnm->AnimateForward();
        backAnm->Draw();
    }
}; /* size 0x1a0 */

inline void SetKt(ccKanji* k, int kt)
{
    k->kt = kt;
}

#include "source/loaddisp_text.inc"
#include <iterator>

static ccLoadDisp* ld;

ccLoadDisp::ccLoadDisp()
{
    loadLayer = new ccLayer(0xFF, 0);
    backLayer = new ccLayer(0xFF, 0);
    back = ccStream::GetCCSAdrs("xdl_load");
    backAnm = new ccAnm;
    backAnm->SetAnm((ccAnmChunk*)back->GetChunkAdrsF("ANM_xdl_lod1", 0), 0);
    backAnm->SetFogSw(0);
    alpha = 0;
    loadDispFlag = 1;
}

ccLoadDisp::~ccLoadDisp()
{
    switch (loadType) {
    case 0:
        delete kanji[0];
        delete kanji[1];

        delete kanji[3];
        delete kanji[4];
        delete wakuMask;
        break;
    case 1:
        delete kanji[0];
        delete kanji[1];
        delete kanji[2];

        delete kanji[3];
        delete kanji[4];
        delete wakuMask;
        break;
    case 2:
        break;
    }

    delete loadLayer;
    delete backLayer;

    delete backAnm;

    loadDispFlag = 0;
}

ccTscb* ccLoadDispInit()
{
    if (game != 0) {
        switch (game->area) {
        case 0:
            ld = new ccLoadDisp;
            ld->loadType = 0;
            ld->setupInit();
            ld->townSetup();
            ld->serverSetup();
            break;
        case 1:
            if (game->areaPrev == 0) {
                if (strPtr) {
                    return 0;
                }
                if (game->field == 8) {
                    return 0;
                }
                ld = new ccLoadDisp;
                ld->loadType = 1;
                ld->setupInit();
                ld->fieldSetup();
                ld->serverSetup();
            }
            else if (game->areaPrev == 2) {
                ld = new ccLoadDisp;
                ld->loadType = 2;
            }
            else {
                return 0;
            }
            break;
        case 2:
            if (game->areaPrev == 0 && worldman->GetFieldType() == 4 && game->dungeon == 0) {
                if (strPtr) {
                    return 0;
                }
                ld = new ccLoadDisp;
                ld->loadType = 1;
                ld->setupInit();
                ld->fieldSetup();
                ld->serverSetup();
            }
            else {
                ld = new ccLoadDisp;
                ld->loadType = 2;
            }
            break;
        default:
            return 0;
        }

        return ccStartThread(ccLoadDispTh, 0x11, 0x1000);
    }

    return 0;
}

void ccLoadDisp::setupInit()
{
    switch (loadType) {
    case 0:
    case 1:
        waku = ccStream::GetCCSAdrs("xdl_tit");
        wakuMask = new ccMask(0x40, 0x40);
        wakuMask->SetDrawLayer(loadLayer);
        wakuMask->SetTex("xdl_tit", "TEX_xdl_tit", 1);
        break;
    case 2:
        break;
    }
}

void ccLoadDisp::townSetup()
{
    int i;
    int towntype;

    for (i = 0; i < 2; i++) {
        kanji[i] = new ccKanji(3, 10);
        kanji[i]->SetDrawLayer(loadLayer);
        SetKt(kanji[i], 2);
    }
    towntype = worldman->GetTownType() * 3;
    imoq::CopyText(dest1, townNameTbl[towntype]);
    imoq::CopyText(dest2, townNameTbl[towntype + 1]);

    x1 = 256.0f - ccKanjiStrWidth(dest1, 2) / 2.0f;
    y1 = SCREEN_H / 2.0f - 24.0f;
    x2 = 256.0f - ccKanjiStrWidth(dest2, 2) / 2.0f;
    y2 = SCREEN_H / 2.0f + 4.0f;

    loadType = 0;
}

void ccLoadDisp::serverSetup()
{
    int i;

    for (i = 3; i < 5; i++) {
        kanji[i] = new ccKanji(3, 10);
        kanji[i]->SetDrawLayer(loadLayer);
        SetKt(kanji[i], 2);
    }
    imoq::CopyText(svname1, serverNameTbl[game->server]);

    const char* server = PC_Text("server");
    imoq::CopyText(svname2, server ? server : "Server");
    sx = 364.0f;
    sy = 40.0f;
}

void ccLoadDisp::fieldSetup()
{
    int i;
    WORDPARAM* paramA;
    const char* strA;
    WORDPARAM* paramB;
    const char* strB;
    WORDPARAM* paramC;
    const char* strC;
    for (i = 0; i < 3; i++) {
        kanji[i] = new ccKanji(3, 10);
        kanji[i]->SetDrawLayer(loadLayer);
        SetKt(kanji[i], 2);
    }
    paramA = worldman->GetWordParamPtr(worldman->A);
    strA = paramA->word;
    paramB = worldman->GetWordParamPtr(worldman->B);
    strB = paramB->word;
    paramC = worldman->GetWordParamPtr(worldman->C);
    strC = paramC->word;

    imoq::CopyText(dest1, strA);
    imoq::AppendText(dest1, " ");
    imoq::AppendText(dest1, strB);
    imoq::AppendText(dest1, " ");
    imoq::AppendText(dest1, strC);
    x1 = SCREEN_W / 2.0f - ccKanjiStrWidth(dest1, 2) / 2.0f;

    y1 = SCREEN_H / 2.0f - 10.0f;

    loadType = 1;
}

void ccLoadDisp::allDisp(int sw)
{
    if (PC_IsFixedTick()) {
        switch (sw) {
        case 0:
            alpha += 8;
            if (alpha > 128) {
                alpha = 128;
            }
            break;
        case 1:
            alpha = 128;
            break;
        case 2:
            ld->alpha -= 8;
            if (ld->alpha < 0) {
                ld->alpha = 0;
            }
            break;
        }
    }

    switch (loadType) {
    case 0:
        townDisp();
        serverDisp();
        break;
    case 1:
        if (ccGetStreamCode() != 0x71) {
            fieldDisp();
            serverDisp();
        }
        break;
    }

    if (loadType < 2 && ccGetStreamCode() != 0x71) {
        wakuMask->SetTexPos(0, 0, 1);
        wakuMask->SetDrawSize(256.0f, 128.0f);
        wakuMask->SetTexelSize(0x100, 0x80);
        wakuMask->SetPos(SCREEN_W / 2.0f, SCREEN_H / 2.0f);
        wakuMask->SetCenter(-200.0f, -64.0f);
        wakuMask->Scale(1.2f, 1.0f);
        wakuMask->SetAlpha(alpha);
        wakuMask->MakePacket(0, 1);

        wakuMask->SetTexPos(0, 0x80, 1);
        wakuMask->SetDrawSize(144.0f, 128.0f);
        wakuMask->SetTexelSize(0x90, 0x80);
        wakuMask->SetPos(SCREEN_W / 2.0f, SCREEN_H / 2.0f);
        wakuMask->SetCenter(56.0f, -64.0f);
        wakuMask->Scale(1.2f, 1.0f);
        wakuMask->SetAlpha(alpha);
        wakuMask->MakePacket(0, 1);

        wakuMask->SendPacketS();
    }
}

void ccLoadDisp::townDisp()
{
    kanji[0]->SetColor(7);
    kanji[0]->SetAlpha(alpha);
    kanji[0]->SetPos(x1, y1);
    kanji[0]->Disp(dest1, -1, 1.0f, 1.0f);
    kanji[1]->SetColor(7);
    kanji[1]->SetAlpha(alpha);
    kanji[1]->SetPos(x2, y2);
    kanji[1]->Disp(dest2, -1, 1.0f, 1.0f);
}

void ccLoadDisp::fieldDisp()
{
    kanji[0]->SetColor(7);
    kanji[0]->SetAlpha(alpha);
    kanji[0]->SetPos(x1, y1);
    kanji[0]->Disp(dest1, -1, 1.0f, 1.0f);
}

void ccLoadDisp::serverDisp()
{
    switch (game->server) {
    case 0:
        kanji[3]->SetColor(2);
        kanji[4]->SetColor(2);
        break;
    case 1:
        kanji[3]->SetColor(1);
        kanji[4]->SetColor(1);
        break;
    case 2:
        kanji[3]->SetColor(4);
        kanji[4]->SetColor(4);
        break;
    case 3:
        kanji[3]->SetColor(6);
        kanji[4]->SetColor(6);
        break;
    case 4:
    case 5:
        kanji[3]->SetColor(5);
        kanji[4]->SetColor(5);
        break;
    }
    kanji[3]->SetAlpha(alpha);
    kanji[3]->SetPos(PC_Loc(0.0f, 84.0f, 0.0f, 72.0f, 84.0f) + sx, sy); // (some put the word for it first)
    kanji[3]->Disp(svname1, -1, 1.0f, 1.0f);
    kanji[4]->SetAlpha(alpha);
    kanji[4]->SetPos(PC_Loc(24.0f, 0.0f, 24.0f, 0.0f, 0.0f) + sx, sy);
    kanji[4]->Disp(svname2, -1, 1.0f, 1.0f);
}

void ccLoadDispThDel(void*)
{
    delete ld;
    ld = 0;
}

void ccLoadDispTh(void* data)
{
    ccTscb* tsm;
    int i;

    tsm = (ccTscb*)data;
    tsm->name = "LOAD DISP";
    tsm->mask |= 2;
    SetDeleteFunc(tsm, ccLoadDispThDel, 0);

    while (ccSnd->gameStart == 0) {
        ccBreathThread(1);
        ld->allDisp(0);
        if (ccGetStreamCode() != 0x71) {
            ld->DrawBack();
        }
    }
    if (ld->loadType < 2) {
        for (i = 0; i < 30; i += PC_IsFixedTick()) {
            ccBreathThread(1);
            ld->allDisp(1);
        }

        for (i = 0; i < 17; i += PC_IsFixedTick()) {
            ccBreathThread(1);
            ld->allDisp(2);
        }
    }

    ccBreathThread(2);
    delete ld;
    ld = 0;

    ccDeleteThread(tsm);
}

int ccLoadDispCheck()
{
    if (ld) {
        return ld->loadDispFlag;
    }

    return 0;
}

// Where Kite is, as these screens name it: the server's letter, then the town or the area's keywords
// (port/game/presence.cpp). 0: not known yet.
int PC_PlaceName(char* out, int size)
{
    const char* part[4] = { "", 0, 0, 0 };
    if (!worldman || game->server < 0 || game->server >= 6) {
        return 0;
    }
    part[0] = serverNameTbl[game->server];
    if (game->area == 0) {
        int town = worldman->GetTownType();
        if (town < 0 || town >= 6) {
            return 0;
        }
        part[1] = townNameTbl[town * 3 + 1];
    }
    else {
        const int ids[3] = { worldman->A, worldman->B, worldman->C };
        for (int i = 0; i < 3; i++) {
            WORDPARAM* w = worldman->wordparam && ids[i] >= 0 && ids[i] < 480 ? worldman->GetWordParamPtr(ids[i]) : 0;
            if (!w || !w->word) {
                return 0;
            }
            part[i + 1] = w->word;
        }
    }
    int n = 0;
    for (int i = 0; i < 4 && part[i]; i++) {
        if (i && n < size - 1) {
            out[n++] = ' ';
        }
        for (const char* s = part[i]; *s && n < size - 1; s++) {
            out[n++] = *s;
        }
    }
    out[n] = 0;
    return 1;
}

#include "pc_text.h"
#include "source/loaddisp_registry.inc" // (the asset overlay's text patching)
