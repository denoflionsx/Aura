#include "source/testhook.h"
#include "libvu0.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/menuwin.h"
#include "source/message.h"
#include "source/party.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/system.h"
#include "imoq/text.h"
#include <iterator>

ccMessage* ccMsg;

#ifdef PC_PORT
#include "pc_input.h"
#include "pc_hud.h"
extern "C" int imoq_ui_dialog_take(void); // port/ps2/ui_state.cpp: a UI mod's dialog.next / dialog.choose
// port/game/ui_state.cpp: the message window drawn this frame, its kind (type 5 a character's
// message, 6 a notice; a yes/no question; narration: words with no window), where (fractions of
// the picture; 0 when nothing was drawn) and its words, for game.dialog.
void PC_UiDialogShown(ccMessage* m, const float* box, int narration);
void PC_UiBubbleOpened(int slot); // port/game/ui_state.cpp: a speech bubble opened in slot (game.bubbles, on("bubble"))
void PC_UiBubbleBox(int slot, const float* box); // ... and where it was drawn (fractions of the picture)
#endif

static inline void CopyMessageString(ccMessage* message, int line, const char* source)
{
    imoq::CopyText(message->msgStr[line], source);
    message->msg.str[line] = message->msgStr[line];
}

// Ticks this call stands for: a fixed fiber or fixed-dt scope already runs once per tick.
static inline int PcMsgTicks()
{
    return PC_InFixedDtScope() ? 1 : PC_FixedTicks();
}

ccMessage::ccMessage()
{
    int i;
    window = new ccMenuWindow;
    window->SetPrim(0x40, 0);

    for (i = 0; i < std::ssize(kanji); i++) {
        kanji[i] = ccInitKanji(16, 2);
        sf[i] = 0;
    }
    mode = 7;
    kanjiStatus = 0;
    windowStatus = 0;
    kanjiAlpha = 0;
    windowAlpha = 0;

    cursol = 0;
    data = 0;
    layer = 0;
    strCnt = 0;
    strLine = 0;
    select = 0;
    waitCnt = 0;
    waitCloseCnt = 0;
}

ccMessage::~ccMessage()
{
    int i;
    for (i = 0; i < std::ssize(kanji); i++) {
        delete kanji[i];
    }
    delete window;
}

void ccMessage::Disp()
{
    int wf;
    int kf;
    int line;
    int i;
    float x;
    float y;
    int ofs;
    int iy;
    wf = 0;
    kf = 0;
    line = 0;

    x = dx;
    y = dy;

    window->SetDrawLayer(layer);
    int ft = PcMsgTicks();
    switch (mode) {
    case 8:
        // Not tick-gated: DispMsg/DispInfo set mode 8 again every rendered frame and must find 9, or they reopen.
        mode = 9;
        break;
    case 9:
        if (ft > 0) {
            Close();
        }
        break;
    }

    switch (windowStatus) {
    case 0:
        wf = 0;
        break;
    case 1:
        wf = 1;
        for (int t = 0; t < ft && windowStatus == 1; t++) {
            windowAlpha += 24;
            if (windowAlpha >= 128) {
                windowAlpha = 128;
                windowStatus = 2;
            }
        }
        break;
    case 2:
        wf = 1;
        break;
    case 4:
        wf = 1;
        for (int t = 0; t < ft && windowStatus == 4; t++) {
            windowAlpha -= 28;
            if (windowAlpha <= 0) {
                wf = 0;
                windowAlpha = 0;
                windowStatus = 0;
            }
        }
        break;
    }

    switch (kanjiStatus) {
    case 0:
        kf = 0;
        break;
    case 1:
        kf = 1;
        for (int t = 0; t < ft && kanjiStatus == 1; t++) {
            kanjiAlpha += 24;
            if (kanjiAlpha >= 128) {
                kanjiAlpha = 128;
                kanjiStatus = 2;
            }
        }
        break;
    case 2:
        kf = 1;
        for (int t = 0; t < ft; t++) {
            kanjiAlpha += 24;
            if (kanjiAlpha < 0) {
                kanjiAlpha = 0;
            }
            else if (kanjiAlpha >= 128) {
                kanjiAlpha = 128;
            }
        }

        break;
    case 4:
        kf = 1;
        for (int t = 0; t < ft && kanjiStatus == 4; t++) {
            kanjiAlpha -= 28;
            if (kanjiAlpha <= 0) {
                kf = 0;
                kanjiAlpha = 0;
                kanjiStatus = 0;
            }
        }
        break;
    }

#ifdef PC_PORT
    // UI mods' hud.hide("message_window"): drawn clear (its box still found for game.dialog), the
    // text and cursors not at all; it runs on as ever.
    const bool pcHidden = imoq_hud_hidden(PC_HUD_MESSAGE_WINDOW) != 0;
    const int drawWindowAlpha = pcHidden ? 0 : PC_DrawAlpha(windowAlpha);
    const int drawKanjiAlpha = pcHidden ? 0 : PC_DrawAlpha(kanjiAlpha);
#else
    const int drawWindowAlpha = PC_DrawAlpha(windowAlpha);
    const int drawKanjiAlpha = PC_DrawAlpha(kanjiAlpha);
#endif

    if (wf) {
#ifdef PC_PORT
        PC_HitBoxBegin();
#endif
        window->SetType(1);
        window->SetAlpha(drawWindowAlpha);
        if (type == 5) {
            if (msg.str[0]) {
                window->SetPos(x, y);
                window->DispSquareName(0x1D, 3);
            }
            else {
                window->SetPos(x, 8.0f + (16.0f + y));
                window->DispSquare(0x1D, 3, 0);
            }
        }
        else {
            window->SetPos(x, y - 32.0f - ln * 20);
            window->DispSquare(0x1D, ln, 0);
        }
#ifdef PC_PORT
        {
            float box[4];
            if (PC_HitBoxEnd(box)) {
                PC_UiDialogShown(this, box, 0);
            }
        }
#endif
    }
#ifdef PC_PORT
    // Words with no window (Kite's thoughts over black): game.dialog reports them too, where their
    // text is drawn (request 44).
    const bool pcNarration = kf && !wf;
    if (pcNarration) {
        PC_HitBoxBegin();
    }
#endif
    if (kf) {
        if (type == 5) {
            if (!(msg.emode & 0x100)) {
                for (int t = 0; t < ft; t++) {
                    if (strLine >= 4) {
                        strLine = 4;
                        break;
                    }
                    else if (strClm[strLine] < 0) {
                        strCnt = 0;
                        strLine++;
                    }
                    else {
                        strCnt++;

                        if (strCnt >= ((msg.emode & 0x200) ? 1 : 1)) {
                            strCnt = 0;
                            strClm[strLine]++;
                            if (strClm[strLine] >= sf[strLine]) {
                                strClm[strLine] = sf[strLine];
                                strLine++;
                            }
                        }
                    }
                }
            }

            line = (strLine < 4) ? strLine : 3;

            for (i = 0; i <= line; i++) {
                if (sf[i] && strClm[i]) {
                    kanji[i]->layer = layer;
                    if (drawKanjiAlpha) {
                        if (msg.emode & 0x400) {
                            SetKanjiKt(kanji[i], 0);
                        }
                        else {
                            SetKanjiKt(kanji[i], 2);
                        }
                        ofs = 6;
                        if (i != 0) {
                            ofs = 14;
                        }

                        if (!(msg.emode & 0x1000)) {
                            kanji[i]->SetPos(28.0f + x, ofs + (y + i * 21));
                        }
                        else {
                            kanji[i]->SetPos(4.0f + x, ofs + (y + i * 21));
                        }

                        if (cursol == 4 && select + 2 == i) {
                            kanji[i]->SetColor(22);
                        }
                        else {
                            kanji[i]->SetColor(7);
                        }

                        kanji[i]->SetAlpha(drawKanjiAlpha);
                        kanji[i]->Disp(msg.str[i], strClm[i], 1.0f, 1.0f);
                    }
                }
            }
        }
        else {
            iy = (int)y - 32 - ln * 20;
            for (i = 0; i < ln; i++) {
                if (sf[i]) {
                    kanji[i]->layer = layer;
                    if (drawKanjiAlpha) {
                        if (msg.emode & 0x400) {
                            SetKanjiKt(kanji[i], 0);

                            kanji[i]->SetDrawPos(256 - sf[i] * 4, iy + 12 + i * 21);
                        }
                        else {
                            SetKanjiKt(kanji[i], 2);

                            kanji[i]->SetDrawPos(256 - ccKanjiStrWidth(msgStr[i], 2) / 2, iy + 12 + i * 21);
                        }
                        kanji[i]->SetColor(7);
                        kanji[i]->SetAlpha(drawKanjiAlpha);
                        kanji[i]->Disp(msg.str[i], -1, 1.0f, 1.0f);
                    }
                }
            }
        }
    }

#ifdef PC_PORT
    if (pcNarration) {
        float box[4];
        PC_UiDialogShown(this, PC_HitBoxEnd(box) ? box : 0, 1); // (none drawn: hidden by a mod)
    }
    if (pcHidden) {
        // (no cursors)
    }
    else
#endif
        if (cursol == 1 || cursol == 2) {
        if (type == 5) {
            window->SetPos(256.0f, 92.0f + y);
        }
        else {
            window->SetPos(256.0f, y - 20.0f);
        }
        window->DispPageCursol(0);
    }
    else if (cursol == 3) {
        if (drawWindowAlpha) {
            if (type == 5) {
                window->SetPos(256.0f, 108.0f + y);
            }
            else {
                window->SetPos(256.0f, y - 4.0f);
            }
            window->DispPageCursol(1);
        }
    }
    else if (cursol == 4) {
        window->SetColor(7);
        window->SetAlpha(drawKanjiAlpha);
        window->DispSelectCursol(22.0f + x, (16.0f + y) + (select + 2) * 21, 0x1A, select, drawKanjiAlpha, 3);
    }
    else {
        window->InitCursol(0);
    }

    window->SendPacket();
}

void ccMessage::Close()
{
    if (windowStatus == 1 || windowStatus == 2) {
        mode = 7;
        windowStatus = 4;
    }
    kanjiStatus = 4;
}

void ccMessage::CloseInstant()
{
    mode = 7;
    kanjiStatus = 0;
    windowStatus = 0;
}

void ccMessage::SetMsg(ccMsgData* m, const char* n)
{
    signed short clm;
    int i;
    const char** sp;
    strCnt = 0;
    if (m->emode & 0x100) {
        clm = -1;
        strLine = 4;
    }
    else {
        clm = 0;
        if (n || m->str[0]) {
            strLine = 1;
        }
        else {
            strLine = 0;
        }
    }

    data = m;
    msg.emode = m->emode;
    msg.chain = m->chain;
    sp = &name;
    *sp = n;
    for (i = 0; i < std::ssize(m->str); i++) {
        if (m->str[i]) {
            sp = &m->str[i];
            sf[i] = ccKanjiStrlen(m->str[i]);
            strClm[i] = clm;

            if (sf[i] < 73) {
                CopyMessageString(this, i, *sp);
            }
            else {
                sf[i] = 0;
                msg.str[i] = 0;
            }
        }
        else if (i == 0 && name) {
            sf[i] = ccKanjiStrlen(name);
            strClm[i] = -1;

            if (sf[i] < 73) {
                CopyMessageString(this, i, name);
            }
            else {
                sf[i] = 0;
                msg.str[i] = 0;
            }
        }
        else {
            sf[i] = 0;
            strClm[i] = 0;
            msg.str[i] = 0;
        }
    }

    cursol = 0;
}

void ccMessage::Open(ccMsgData* m, const char* n, int grp, int msgnum)
{
    if (m) {
        grpNum = grp;
        msgNum = msgnum;
        if (grp != -1) {
            ccEvVoiceRequest(grp, msgnum);
        }
        mode = 7;
        type = 5;

        windowStatus = 1;
        windowAlpha = 0;

        kanjiStatus = 1;
        kanjiAlpha = 0;

        waitCnt = 10;
        waitCloseCnt = 0;

        SetMsg(m, n);

        SetDispPos(39.0f, 328.0f);
    }
}

void ccMessage::Change(ccMsgData* m, const char* n, int grp, int msgnum)
{
    if (m) {
        grpNum = grp;
        msgNum = msgnum;
        if (grp != -1) {
            ccEvVoiceRequest(grp, msgnum);
        }
        if (type != 5 || windowStatus != 2) {
            type = 5;

            windowStatus = 1;
            windowAlpha = -24;
        }

        kanjiStatus = 1;
        kanjiAlpha = -24;

        waitCnt = 10;
        waitCloseCnt = 0;

        SetMsg(m, n);

        SetDispPos(39.0f, 328.0f);
    }
}

void ccMessage::SetMsg(ccEvMsgData* m, const char* n)
{
    signed short clm;
    const char* str;
    int i;
    strCnt = 0;
    if (m->emode & 0x100) {
        clm = -1;
        strLine = 4;
    }
    else {
        clm = 0;
        if (n || *m->str) {
            strLine = 1;
        }
        else {
            strLine = 0;
        }
    }

    data = m;
    msg.emode = m->emode;
    msg.chain = 0;
    if ((name = n) != nullptr) {
        sf[0] = ccKanjiStrlen(name);
        strClm[0] = -1;

        if (sf[0] < 73) {
            CopyMessageString(this, 0, name);
        }
        else {
            sf[0] = 0;
            msg.str[0] = 0;
        }
    }
    else {
        sf[0] = 0;
        strClm[0] = 0;
        msg.str[0] = 0;
    }

    for (i = 1; i < 4; i++) {
        str = ccKanjiStrSeparate(m->str, i - 1);
        if (*str) {
            sf[i] = ccKanjiStrlen(str);
            strClm[i] = clm;

            if (sf[i] < 73) {
                CopyMessageString(this, i, str);
            }
            else {
                sf[i] = 0;
                msg.str[i] = 0;
            }
        }
        else {
            sf[i] = 0;
            strClm[i] = 0;
            msg.str[i] = 0;
        }
    }

    cursol = 0;
}

static const ccEvMsgData errorData = {
    0x100,
    "#R\x82\x64\x82\x71\x82\x71\x82\x6E\x82\x71#W",
    "#R\x83\x81\x83\x62\x83\x5A\x81\x5B\x83\x57\x83\x66\x81\x5B\x83\x5E\x82\xAA\x82\xA0\x82\xE8\x82\xDC\x82\xB9\x82\xF1#W",
};

void ccMessage::Open(ccEvMsgData* m, const char* n, int grp, int msgnum)
{
    if (!m || !m->str) {
        m = (ccEvMsgData*)&errorData;
    }

    grpNum = grp;
    msgNum = msgnum;
    if (grp != -1) {
        ccEvVoiceRequest(grp, msgnum);
    }

    mode = 7;
    type = 5;

    windowStatus = 1;
    windowAlpha = 0;

    kanjiStatus = 1;
    kanjiAlpha = 0;

    waitCnt = 10;
    waitCloseCnt = 0;

    SetMsg(m, n);

    SetDispPos(39.0f, 328.0f);
}

void ccMessage::Change(ccEvMsgData* m, const char* n, int grp, int msgnum)
{
    if (!m || !m->str) {
        m = (ccEvMsgData*)&errorData;
    }

    grpNum = grp;
    msgNum = msgnum;
    if (grp != -1) {
        ccEvVoiceRequest(grp, msgnum);
    }

    if (type != 5 || windowStatus != 2) {
        type = 5;

        windowStatus = 1;
        windowAlpha = -24;
    }

    kanjiStatus = 1;
    kanjiAlpha = -24;

    waitCnt = 10;
    waitCloseCnt = 0;

    SetMsg(m, n);

    SetDispPos(39.0f, 328.0f);
}

#ifdef PC_PORT
int PC_DebugAutoText(); // port/game/debug_tools.cpp: --debug-auto-text confirms message boxes
int PC_UiActConfirm(); // port/game/ui_actions.cpp: a UI mod's menu.act running: its notices confirmed after a moment
#endif
int ccMessage::Check(int chk)
{
    int ret;
    ret = 0;
    for (int t = 0, ft = PcMsgTicks(); t < ft && !ret; t++) {
        if (waitCnt) {
            waitCnt--;
            if (waitCnt > 10) {
                waitCnt = 10;
            }
            if (waitCnt <= 0) {
                waitCnt = 0;
            }
        }

        if (waitCloseCnt) {
            waitCloseCnt--;
            if (waitCloseCnt > 2) {
                waitCloseCnt = 2;
            }
            if (waitCloseCnt <= 0) {
                waitCloseCnt = -1;
                cursol = 0;
                switch ((unsigned char)msg.emode) {
                case 0:
                    ccSeOn(0x12);
                    Close();
                    ret = 1;
                    break;
                case 1:
                    ccSeOn(0x12);
                    if (grpNum != -1) {
                        msgNum++;
                    }
                    if (chk == 0) {
                        Change((ccMsgData*)data + 1, name, grpNum, msgNum);
                    }
                    else {
                        Change((ccEvMsgData*)data + 1, name, grpNum, msgNum);
                    }
                    break;
                case 2:

                    ccSeOn(0x12);
                    ret = 1;
                    break;
                case 3:
                    ccSeOn(0x12);
                    Close();
                    ret = select + 1;
                    select = 0;
                    break;
                }
            }
        }
    }

    // Outside the tick loop: non-fixed fibers (menus) check OK on every rendered frame so taps aren't lost.
    if (!waitCnt && !waitCloseCnt) {
        unsigned int okPush = PC_InFixedDtScope() ? PC_PadFixedPush(0) : ccSys->pad[0].push;
#ifdef PC_PORT
        // A UI mod's dialog.next (OK) or dialog.choose (a question's choice, as the cursor there and
        // OK: shown at once if it was still typing).
        int pcAsk = imoq_ui_dialog_take();
        if (pcAsk >= 2 && (unsigned char)msg.emode == 3) {
            select = (pcAsk - 2) ? 1 : 0;
            if (cursol == 0) {
                ccEvVoiceStop();
                strClm[0] = -1;
                strClm[1] = -1;
                strClm[2] = -1;
                strClm[3] = -1;
                cursol = 4;
            }
            ccEvVoiceStop();
            waitCloseCnt = 2;
            return ret;
        }
        // Test boots advance every message as if OK were pressed
        if ((okPush & saveData->assignPADok) || pcAsk || PC_DebugAutoText() || PC_UiActConfirm() || ccTestBootActive()) {
#else
        // Test boots advance every message as if OK were pressed
        if ((ccSys->pad[0].push & saveData->assignPADok) || ccTestBootActive()) {
#endif
            if (cursol == 0) {
                ccEvVoiceStop();
                strClm[0] = -1;
                strClm[1] = -1;
                strClm[2] = -1;
                strClm[3] = -1;
                switch ((unsigned char)msg.emode) {
                case 0:
                    cursol = 2;
                    break;
                case 1:
                    cursol = 1;
                    break;
                case 2:

                    cursol = 1;
                    break;
                case 3:
                    cursol = 4;
                    break;
                }
            }
            else {
                ccEvVoiceStop();
                waitCloseCnt = 2;
            }
        }
        else if (strLine >= 4) {
            switch ((unsigned char)msg.emode) {
            case 0:
                cursol = 2;
                break;
            case 1:
                cursol = 1;
                break;
            case 2:

                cursol = 1;
                break;
            case 3:
                cursol = 4;
                {
                    unsigned int rep = ccSys->pad[0].repeat | (PC_InFixedDtScope() ? PC_PadFixedPush(0) : 0);
                    if (rep & 0x1000) {
                        ccSeOn(0x11);
                        select--;
                        if (select < 0) {
                            select = 1;
                        }
                    }

                    if (rep & 0x4000) {
                        ccSeOn(0x11);
                        select++;
                        if (select > 1) {
                            select = 0;
                        }
                    }
                }
                break;
            }
        }
    }
    return ret;
}

void ccMessage::DispMsg(ccMsgData* m, const char* n)
{
    if (mode != 9) {
        Open(m, n, -1, -1);
    }
    else {
        SetMsg(m, n);
    }
    mode = 8;
    SetDispPos(39.0f, 328.0f);
}

void ccMessage::DispMsg(ccEvMsgData* m, const char* n)
{
    if (mode != 9) {
        Open(m, n, -1, -1);
    }
    else {
        SetMsg(m, n);
    }
    mode = 8;
    SetDispPos(39.0f, 328.0f);
}

void ccMessage::SetInfo(const char** mc)
{
    int i;
    data = 0;
    msg.emode = 0;
    strLine = 4;
    ln = 0;
    for (i = 0; i < 4; i++) {
        if (mc[i]) {
            sf[i] = ccKanjiStrlen(mc[i]);
            CopyMessageString(this, i, mc[i]);
            ln = i + 1;
        }
        else {
            sf[i] = 0;
            msg.str[i] = 0;
        }
    }
}

void ccMessage::OpenInfo(const char* m0, const char* m1, const char* m2, const char* m3, int grp, int msgnum)
{
    const char* mc[4];
    mc[0] = m0;
    mc[1] = m1;
    mc[2] = m2;
    mc[3] = m3;

    mode = 7;
    type = 6;

    windowStatus = 1;
    windowAlpha = 0;

    kanjiStatus = 1;
    kanjiAlpha = 0;

    grpNum = grp;
    msgNum = msgnum;
    if (grp != -1) {
        ccEvVoiceRequest(grp, msgnum);
    }

    waitCnt = 10;
    waitCloseCnt = 0;

    SetInfo(mc);
    SetDispPos(39.0f, 240.0f);
}

void ccMessage::ChangeInfo(const char* m0, const char* m1, const char* m2, char* m3, int grp, int msgnum)
{
    const char* mc[4];
    mc[0] = m0;
    mc[1] = m1;
    mc[2] = m2;
    mc[3] = m3;

    if (type != 6 || (windowStatus != 1 && windowStatus != 2)) {
        type = 6;

        windowStatus = 1;
        windowAlpha = -24;
    }

    kanjiStatus = 1;
    kanjiAlpha = -24;

    grpNum = grp;
    msgNum = msgnum;
    if (grp != -1) {
        ccEvVoiceRequest(grp, msgnum);
    }

    waitCnt = 10;
    waitCloseCnt = 0;

    SetInfo(mc);
    SetDispPos(39.0f, 240.0f);
}

void ccMessage::DispInfo(const char* m0, const char* m1, const char* m2, const char* m3)
{
    const char* mc[4];
    if (mode != 9) {
        OpenInfo(m0, m1, m2, m3, -1, -1);
    }
    else {
        mc[0] = m0;
        mc[1] = m1;
        mc[2] = m2;
        mc[3] = m3;
        SetInfo(mc);
    }
    mode = 8;
    SetDispPos(39.0f, 240.0f);
}

ccChatMsg* ccChat;

ccChatMsg::ccChatMsg()
{
    window = new ccSprite;
    window->SetPrim(0x30, 0);
    window->SetTexelSize(14, 16);
    window->SetTexPos(0, 0x150, 4);
    window->SetAlpha(0x60);
    int i;
    for (i = 0; i < std::ssize(chat); i++) {
        chat[i] = ccInitKanji(16, 0);
        cf[i] = 0;
        chatChar[i] = 0;
        scope[i][3] = 30;
    }

    layer = 0;
}

ccChatMsg::~ccChatMsg()
{
    int i;
    for (i = 0; i < std::ssize(chat); i++) {
        delete chat[i];
    }
    delete window;
}

template <class T> static inline ccCharBaseParam* BaseOf(T* c)
{
    return c->base;
}

void ccChatMsg::Disp(int t)
{
    sceVu0IVECTOR hv;
    sceVu0FVECTOR pos;
    unsigned int df;
    sceVu0CopyVector(pos, FZeroVector);

    window->SetDrawLayer(layer);

    df = 0;
    for (int i = 0; i < 4; i++) {
        if (cf[i] > 0) {
            if (!t) {
                int ft = PcMsgTicks();
                cf[i] = (cf[i] > ft) ? (cf[i] - ft) : 0;
            }
        }
        if (cf[i] > 0) {
            if (ccCheckTarget(chatChar[i])) {
                pos[2] = 0.9f * BaseOf(chatChar[i])->height;
                if (ccCalcTagPosChar(chatChar[i], hv, pos, 0)) {
                    scope[i][0] = hv[0] - cn[i] / 3;
                    scope[i][1] = hv[1] - 16;
                    scope[i][2] = cn[i];

                    df |= 1 << i;
                }
            }
            else {
                cf[i] = 0;
            }
        }
    }

    CheckScope();

    for (int i = 0, col, a; i < 4; i++) {
        if (df & (1 << i)) {
            if (chatChar[i] == ccPartyManager.GetMemberChar(0)) {
                col = 0x12;
            }
            else {
                col = 1;
            }

            a = 72;
            if (cf[i] < 10) {
                a = cf[i] * 72 / 10;
            }
#ifdef PC_PORT
            // UI mods: where it is (game.bubbles); hud.hide("speech_bubbles") draws it clear (its
            // place still found), its text not at all; it still counts down.
            const bool pcHidden = imoq_hud_hidden(PC_HUD_SPEECH_BUBBLES) != 0;
            {
                float box[4];
                PC_HitBoxBegin();
                DrawWindow(scope[i][0], scope[i][1], cn[i], col, pcHidden ? 0 : a);
                if (PC_HitBoxEnd(box)) {
                    PC_UiBubbleBox(i, box);
                }
            }
            if (pcHidden) {
                continue;
            }
#else
            DrawWindow(scope[i][0], scope[i][1], cn[i], col, a);
#endif

            chat[i]->SetDrawLayer(layer);
            chat[i]->SetDrawPos(scope[i][0], scope[i][1]);
            chat[i]->SetColor(7);
            chat[i]->SetAlpha(a * 128 / 72);

            chat[i]->Disp(data[i], -1, 1.0f, 1.0f);
        }
    }
    window->SendPacket();
}

void ccChatMsg::CheckScope()
{
    int ymin;
    int ymax;
    int i;
    int y0;
    int y2;
    int y1;
    int flg;
    int j;

    ymin = 9999;
    ymax = -9999;

    for (i = 0; i < std::ssize(cf); i++) {
        if (cf[i] > 0) {
            y0 = scope[i][1];
            y2 = scope[i][3];
            y1 = y0 + y2;
            if (y0 < ymax && ymin < y1) {
                do {
                    flg = 0;
                    for (j = 0; j < i; j++) {
                        if (cf[j] > 0 && i != j) {
                            if (scope[j][1] < y1 && y0 < scope[j][1] + scope[j][3]) {
                                y1 = scope[j][1];
                                y0 = scope[j][1] - y2;
                                flg = 1;
                                break;
                            }
                        }
                    }
                } while (flg);

                scope[i][1] = y0;
            }
            if (y0 < ymin) {
                ymin = y0;
            }
            if (ymax < y1) {
                ymax = y1;
            }
        }
    }
}

#ifdef PC_PORT
void PC_FaceSay(ccChar* c, const char* m); // port/game/face.cpp: its mouth moves while it talks
#endif
int ccChatMsg::OpenChat(ccChar* c, const char* m)
{
    int ret;

#ifdef PC_PORT
    PC_FaceSay(c, m);
#endif
    ret = -1;
    {
        int i;
        for (i = 0; i < std::ssize(chatChar); i++) {
            if (c == chatChar[i]) {
                cf[i] = 0;
                break;
            }
        }
    }
    {
        int i;
        for (i = 0; i < std::ssize(cf); i++) {
            if (cf[i] == 0) {
                imoq::CopyText(data[i], m);
                cf[i] = 120;

                cn[i] = ccKanjiStrWidth(m, 0);

                chatChar[i] = c;
#ifdef PC_PORT
                PC_UiBubbleOpened(i);
#endif
                break;
            }
        }
    }
    return ret;
}

void ccChatMsg::CloseChat()
{
    int i;

    for (i = 0; i < std::ssize(cf); i++) {
        cf[i] = 0;
    }
}

void ccChatMsg::DrawWindow(int h, int v, int n, int col, int a)
{
    window->SetColor(col);
    window->SetAlpha(a);

    window->SetDrawSize(14.0f, 16.0f);
    window->SetDrawPos(h - 14, v - 8);
    window->MakePacket(0, 1);

    window->SetDrawSize(n, 16.0f);
    window->SetDrawPos(h, v - 8);
    window->MakePacket(1, 1);

    window->SetDrawSize(14.0f, 16.0f);
    window->SetDrawPos(h + n, v - 8);
    window->MakePacket(2, 1);

    window->SetDrawSize(14.0f, 16.0f);
    window->SetDrawPos(h - 14, v + 8);
    window->MakePacket(8, 1);

    window->SetDrawSize(n, 16.0f);
    window->SetDrawPos(h, v + 8);
    window->MakePacket(9, 1);

    window->SetDrawSize(14.0f, 16.0f);
    window->SetDrawPos(h + n, v + 8);
    window->MakePacket(10, 1);

    window->SetDrawSize(14.0f, 16.0f);
    window->SetDrawPos(h + n / 3, v + 24);
    window->MakePacket(7, 1);
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/message_registry.inc" // (the asset tools' text and tables)
#endif
