// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 985 after 22
#pragma name_counter 1556 after 228
#pragma name_counter 1786 after 434
#pragma name_counter 1844 after 488
#pragma name_counter 2002 after 635
#include "source/namemsg.h"
#include "msl_vector.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/filelib.h"
#include "source/htmltbl.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "source/webnews.h"

#ifdef PC_PORT
#include "pc_input.h"

// The news list with the mouse: the item under the pointer is the cursor, a click opens it (MoveCur).
static PcHitItems<16> pc_news_rows;
#endif

inline void SetViewFrame(ccLayer* l, float x, float y, float w, float h, float ay)
{
    l->view->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, ay);
}

inline void SetViewFrameAx(ccLayer* l, float x, float y, float w, float h, float ax, float ay)
{
    l->view->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, ax, ay);
}

inline float Div(float a, float b)
{
    return a / b;
}

inline void SetNewsState(ccSaveData* s, int no, int state)
{
    s->webnewsList[no] = state;
}

int Web_control::MainWebNews()
{
    switch (Webmode) {



    case 0:
        if (htmllist.size() == 0) {
            if (ccSys->pad[0].push & saveData->assignPADcancel) {
                Webmode = 4;
            }
            return 0;
        }
        WebDataSet();

        break;



    case 1:
        Html = WebList();
        break;



    case 2:
        HtmlDataSet();



    case 3:
        if (Webmode == 3) {

            DrawPage();
        }
        break;



    case 4:
        if (KillFlg == 0) {
            if (htmllist.size()) {
                SetLength();
            }
            KillFlg++;
            break;
        }

        ResetWebNews();

        return -1;
    }




    return Webmode;
}

Web_control::Web_control()
{

    ChangeFlg = 0;
    HtmlProccess = 0;
    htmlnumber = 0;
    kanji = 0;
    WebMask = 0;
    mask = 0;
    WebScrmask = 0;
    PageBack = 0;
    pushflg = 0;
    pushcnt = 0;
    delflg = 0;
    MinMax = 0;
    MovePoint = 6;
    shiftRemit = 8;
    UpRemit = 3;

    laysize.x = 116.0f;
    laysize.y = 140.0f;
    laysize.hi = 180.0f;
    laysize.wid = 364.0f;

    scrsize.x = 0.0f;
    scrsize.y = 12.0f;
    scrsize.hi = 181.0f;
    scrsize.wid = 7.0f;


    websize.x = 118.0f;
    websize.y = 140.0f;
    websize.hi = 206.0f;
    websize.wid = 376.0f;


    WebFlg = 0;
    NewWebNum = 0;



    scrweb.x = 358.0f;
    scrweb.y = 12.0f;
    scrweb.hi = laysize.hi;
    scrweb.wid = 5.0f;
    RepeatCount = 30;

    ResetWebNews();
}

Web_control::~Web_control()
{

    if (kanji) {




        delete[] kanji;
        kanji = 0;
    }

    if (mask) {




        delete mask;
    }

    if (PageBack) {
        delete PageBack;
    }



    if (WebMask) {
        delete WebMask;
    }
    if (WebScrmask) {
        delete WebScrmask;
    }
}

void Web_control::AddHtmlList()
{
    int Flg;
    int checkListNo;

    checkListNo = 0;
#ifdef PC_PORT
    // As the mail (mailer.cpp, AddMailList): the read marks are game-long memory, so start from
    // the table's own; the save's states put back what this character has read (issue #11).
    static int orig[128];
    static bool kept;
#endif
    for (;;) {


        if (strncmp(HtmlTbl[checkListNo].title, "NULL", 5) == 0) {
            break;
        }
#ifdef PC_PORT
        if (checkListNo < 128) {
            if (!kept) {
                orig[checkListNo] = HtmlTbl[checkListNo].flg;
            }
            HtmlTbl[checkListNo].flg = orig[checkListNo];
        }
#endif

        Flg = saveData->webnewsList[checkListNo];






        if (Flg) {
            switch (Flg) {
            case 3:

                HtmlTbl[checkListNo].flg = 3;

                break;

            default:
                WebFlg = 1;
                NewWebNum++;
                break;
            }
            htmllist.push_back(&HtmlTbl[checkListNo]);
            htmlnumber = htmllist.size();
        }

        checkListNo++;
    }
#ifdef PC_PORT
    kept = true;
#endif
}

void Web_control::ResetWebNews()
{

    if (kanji) {





        delete[] kanji;
        kanji = 0;
    }

    if (PageBack) {
        delete PageBack;
        PageBack = 0;
    }

    if (mask) {




        delete mask;
        mask = 0;
    }


    Webmode = 0;
    PreMode = 0;
    Numremit = 12;
    listNO = 0;
    Hi = 0;
    MinMax = 0;
    KillFlg = 0;
}

#pragma stale_hascall(1)
void Web_control::SetData(ccStream* ccsc, ccLayer* layer)
{
    Layer = layer;
    SetViewFrameAx(Layer, laysize.x, laysize.y, laysize.wid, laysize.hi, 1.0f, 0.85714287f);

    PageBack = new ccAnm;



    PageBack->SetAnm(ccsc, "ANM_xddwebn0", 0);
    PageBack->AnimateForward();
}

void Web_control::WebDataSet()
{
    int m;
    Webmode = 1;
    subkill = 0;
    if (htmlnumber) {





        kanji = new ccKanji[htmlnumber];
    }





    mask = new ccMask(20, 0);
    mask->SetDrawLayer(Layer);
    mask->SetTex("xddesk01", "TEX_xddcurs1", 1);
    mask->SetTexPos(0, 55, 1);
    mask->SetSize(9, 25);






    for (m = 0; m < htmlnumber; m++) {
        kanji[m].SetDrawLayer(Layer);



        kanji[m].SetColor(7);

        kanji[m].OffCtrl(0x10);
    }
}

HtmlData* Web_control::WebList()
{
    HtmlData* tempHtml = 0;



    MoveCur();


    SetLength();


    WriteList();



    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        Webmode = 4;
    }
    else if ((ccSys->pad[0].push & saveData->assignPADok) && dtMenu->CheckMenuType() == -1 && dtMenu->openReqNum < 0) {
        ccSeOn(4);
        tempHtml = htmllist.at(listNO);
        Webmode = 2;
        game->enableReset = 0;
    }

    return tempHtml;
}

void Web_control::HtmlDataSet()
{
    int Flg;

    SetLength();


    WriteList();



    Flg = setPage();
    if (Flg == 1) {





        Webmode = 3;
        pushcnt = pushflg = 0;
        game->enableReset = 1;
    }
}

void Web_control::DrawBack()
{

    if (Webmode == 3) {

        if (WebMask) {
            WebMask->SendPacket();
            WebScrmask->SendPacket();
        }
    }

    if (mask) {
        mask->SendPacket();
    }
}

void Web_control::MoveCur()
{
    int Listremit;
    int SW;
    SW = 0;
#ifdef PC_PORT
    if (dtMenu->CheckMenuType() == -1) {
        int row = -1;
        int r = PC_ListPointer(pc_news_rows, &row);
        if (r && row + MinMax < htmlnumber && row + MinMax != listNO) {
            listNO = row + MinMax;
            ccSeOn(6);
        }
        if (r == 2) {
            PC_PadPress(saveData->assignPADok);
        }
    }
#endif
    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
        RepeatCount = 30;
    }



    if (KeyRepeat(0x1000)) {

        ccSeOn(6);
        listNO--;
        SW = 2;

        if (listNO < 0) {
            listNO = htmlnumber - 1;
            MinMax = listNO - Numremit + 1;
            if (MinMax < 0) {
                MinMax = 0;
            }
        }
    }
    else if (KeyRepeat(0x4000)) {

        listNO++;
        ccSeOn(6);
        SW = 1;

        if (listNO > htmlnumber - 1) {
            listNO = 0;
            MinMax = 0;
        }
    }




































































    Listremit = htmlnumber - (MinMax + Numremit);
    if (shiftRemit < listNO - MinMax) {
        if (SW == 1 && Listremit > 0) {
            MinMax++;
        }
    }











    if (SW == 2 && MinMax > 0) {
        if (listNO - UpRemit < MinMax) {
            MinMax--;
        }
    }
}

void Web_control::WebMove()
{

    if (ccSys->pad[0].push & saveData->assignPADcancel) {
        pushflg = 0;
        pushcnt = 0;
    }


    if (ccSys->pad[0].direct & 0x1000) {
        pushflg = -1;
    }
    else if (ccSys->pad[0].direct & 0x4000) {
        pushflg = 1;
    }

    if (pushflg == -1 && !(ccSys->pad[0].direct & 0x1000)) {
        pushflg = 0;
        pushcnt = 0;
    }
    else if (pushflg == 1 && !(ccSys->pad[0].direct & 0x4000)) {
        pushflg = 0;
        pushcnt = 0;
    }

    if (PC_IsFixedTick()) {
        if (pushflg == -1) {
            pushcnt++;
            if (pushcnt >= 4) {
                pushcnt = 2;
                Hi -= MovePoint;
            }
            else if (pushcnt == 1) {
                Hi -= MovePoint;
            }

            if (0 > Hi) {
                Hi = 0;
            }
        }

        if (pushflg == 1) {
            pushcnt++;
            if (pushcnt >= 4) {
                pushcnt = 2;
                Hi += MovePoint;
            }
            else if (pushcnt == 1) {
                Hi += MovePoint;
            }

            if (Hi >= Html->hight - websize.hi) {
                Hi = Html->hight - websize.hi;
            }
        }
    }

#ifdef PC_PORT
    while (PC_WheelStep(-1)) { // (the mouse wheel: three steps a notch)
        Hi -= 3 * MovePoint;
    }
    while (PC_WheelStep(1)) {
        Hi += 3 * MovePoint;
    }
    if (Hi >= Html->hight - websize.hi) {
        Hi = Html->hight - websize.hi;
    }
    if (Hi < 0) {
        Hi = 0;
    }
#endif
    if (Html->hight <= websize.hi) {
        Hi = 0;
    }
}

void Web_control::WriteList()
{
    int counter;
    int n = counter = 0;
    char colortitle[34] = "";
    char colorfrom[20] = "";
    HtmlData* Temphtml;
    int csr;
    HtmlData** theIterator;
    float kh;
    strcpy(colortitle, "#G");
    strcpy(colorfrom, "#G");






    for (theIterator = htmllist.begin() + MinMax; theIterator != htmllist.end(); theIterator++) {

        Temphtml = *theIterator;




























        kh = 16.5f * n;
#ifdef PC_PORT
        pc_news_rows.Begin();
#endif
        if (listNO == n + MinMax) {


            strcat(colortitle, Temphtml->title);
            kanji[n].OffCtrl(0x10);
            kanji[n].SetPos(44.0f, kh + 5.0f);
            kanji[n].Disp(colortitle, -1, 1.0f, 1.0f);

            csr = kh + 5.0f;
        }
        else {


            kanji[n].SetPos(44.0f, kh + 5.0f);
            kanji[n].Disp(Temphtml->title, -1, 1.0f, 1.0f);
        }
#ifdef PC_PORT
        pc_news_rows.End(n);
#endif

        if (Temphtml->flg == 0) {
            mask->SetTexPos(0, 55, 1);
            mask->SetSize(25, 9);
            mask->SetPos(12.0f, kh + 7.0f);
            mask->MakePacket(0, 1);
        }





        n++;
        if (n == Numremit) {
            break;
        }
    }







    TimeAlphaCurDraw(0, csr + 3, 0, 0);
}

void Web_control::TimeAlphaCurDraw(int x, int y, int Modeflg, ccMask* MaskData)
{
    int TmpAlpha;
    int tp0;
    int tp1;
    int Sw;
    ccMask* TempMask;


    if (MaskData) {
        TempMask = MaskData;
    }
    else {
        TempMask = mask;
    }


    if ((Sw = ccSys->GetFrameRate()) == 2) {
        TmpAlpha = ccSys->count & 0x7F;
        tp0 = 0x40;
        tp1 = 0x80;
    }
    else {
        TmpAlpha = (ccSys->count * 5) % 0xA0;
        tp0 = 0x50;
        tp1 = 0xA0;
    }


    if (TmpAlpha >= tp0) {
        TmpAlpha = tp1 - TmpAlpha;
    }

    if (Modeflg) {



        TempMask->SetAlpha((int)(48.0f + TmpAlpha));
        TempMask->SetTexPos(0, 0, 1);
        TempMask->SetSize(13, 10);
    }
    else {



        TempMask->SetAlpha((int)(48.0f + TmpAlpha));
        TempMask->SetTexPos(13, 0, 1);
        TempMask->SetSize(14, 11);
    }
    TempMask->SetPos(x, y);
    TempMask->MakePacket(0, 1);
    TempMask->SendPacket();

    TempMask->SetAlpha(0x80);
}

void Web_control::SetLength()
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float moveY;
    float Len;
    Len = static_cast<float>(htmlnumber << 4);
    T = static_cast<float>(Numremit << 4) / Len;

    h = scrsize.hi * T;
    Temp = h;
    if (h > scrsize.hi) {
        Temp = scrsize.hi;
    }

    mask->SetTexPos(0, 23, 1);
    mask->SetTexelSize(7, 7);
    mask->SetDrawSize(scrsize.wid, Temp);

    x = laysize.wid - scrsize.wid - 1.0f;
    moveY = static_cast<float>(htmlnumber - Numremit);
    Len = (scrsize.hi - Temp) / moveY;
    if (listNO == htmlnumber - 1) {
        y = scrsize.y + (scrsize.hi - Temp);
    }
    else {
        y = scrsize.y + Len * MinMax;
    }

    mask->SetPos(x, y);

    mask->MakePacket(0, 1);
}

void Web_control::DrawPage()
{


    switch (PreMode) {

    case 0:
        SetWeb();

    case 1:
        if (ccSys->pad[0].push & saveData->assignPADcancel) {
            PreMode = 3;
            ccSeOn(7);
        }



        WebMove();


        PreviwWeb();

        SetWebLength();

        break;


    case 3:
        if (subkill == 0) {
            subkill++;
            break;
        }






        DeleteWeb();
        break;
    }
}

void Web_control::SetWebLength()
{
    float h;
    float T;
    float Temp;
    float x;
    float y;
    float Len;
    float breakRemit;
    int moveY;
    breakRemit = Len = 0.0f;

    Len = Html->hight / MovePoint * MovePoint;
    T = Div(MovePoint * (websize.hi / MovePoint), Len);

    h = scrweb.hi;
    Temp = scrweb.hi * T;


    if (Html->hight <= websize.hi) {
        Temp = scrweb.hi;
    }

    WebScrmask->SetTexPos(0, 23, 1);
    WebScrmask->SetTexelSize(7, 7);
    WebScrmask->SetDrawSize(scrweb.wid, Temp);

    x = scrweb.x - 1.0f;
    moveY = (Html->hight - websize.hi) / MovePoint;
    Len = (scrweb.hi - Temp) / moveY;

    if (Hi) {
        breakRemit = Hi / MovePoint;
    }

    if (Hi && Hi >= Html->hight - websize.hi) {
        y = scrweb.y + (scrweb.hi - Temp);
    }
    else {
        y = scrweb.y + Len * breakRemit;
    }


    WebScrmask->SetPos(x, y);

    WebScrmask->MakePacket(0, 1);
}

void Web_control::SetWeb()
{
    if (delflg) {
        delete WebMask;
        delete WebScrmask;

        WebMask = 0;
        WebScrmask = 0;

        delflg = 0;
    }


    PreMode = 1;
}

int Web_control::setPage()
{
    switch (HtmlProccess) {


    case 0:
        WebMask = new ccMask(1, 0);
        WebScrmask = new ccMask(1, 0);







        tscb = ccStartThread(LoadHtml, 2, 0x800);
        tscb->param[0] = 0;
        tscb->SetParam(1, (spointer)Html->html);

        WebScrmask->SetDrawLayer(Layer);
        WebScrmask->SetTex("xddesk01", "TEX_xddcurs1", 1);
        HtmlProccess++;

        break;

    case 1:
        if (tscb->param[0]) {







            ccDeleteThread(tscb);
            WebMask->SetDrawLayer(Layer);
            WebMask->SetTex(Html->ccsName, Html->chunk, 1);
            HtmlProccess = 0;
            return 1;
        }
        break;
    }
    return 0;
}

void Web_control::LoadHtml(ccTscb* tscb)
{
    ccTscb* tsm;
    tsm = (ccTscb*)tscb;

    tsm->name = "PAGE LOAD";
    ccLoadFLAddOne((ccFileList*)tsm->param[1]);
    tsm->param[0] = 1;
    for (;;) {
        tsm->Breath(1);
    }
}

void Web_control::DeleteWeb()
{

    if (Html->flg == 0) {
        NewWebNum--;
    }

    Html->flg = 1;


    SetNewsState(saveData, Html->No, 3);

    Webmode = 1;
    PreMode = 0;
    SetViewFrame(Layer, laysize.x, laysize.y, laysize.wid, laysize.hi, 0.85714287f);


    ccFileListDeleteOne(Html->html);

    delete WebMask;
    delete WebScrmask;


    WebMask = 0;
    WebScrmask = 0;

    subkill = 0;
    Hi = 0;
}

void Web_control::PreviwWeb()
{

    WebMask->SetTexPos(0, Hi, 1);
    WebMask->SetDrawSize(websize.wid - 23.0f, websize.hi);
    WebMask->SetTexelSize(websize.wid - 23.0f, websize.hi);

    WebMask->SetPos(0.0f, 0.0f);
    WebMask->MakePacket(0, 1);
}
