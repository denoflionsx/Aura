// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 971 after 22
#pragma name_counter 1066 after 83
#pragma name_counter 1087 after 98
#include "stdlib.h"
#include "source/calc.h"
#include "string.h"
#include "source/ccSaveData.h"
#include "source/filelib.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "source/srdata.h"
#include "source/world_man.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
void PC_RefreshLayerScreens();
#endif

class ccThStaffRollCtrl;

static void ccTransCode2Name(unsigned char* outBuffer, unsigned char* inBuffer, int bufferSize);

class LINKELEMENT_T {
public:
    /* 0x000 */ ccSRData* data;
    /* 0x004 */ LINKELEMENT_T* next;
    /* 0x008 */ ccKanji kanji;
    /* 0x0F0 */ ccKanji kanjiBack;
    /* 0x1D8 */ int x;
    /* 0x1DC */ int y;
    /* 0x1E0 */ char convertBuffer[45];

    LINKELEMENT_T* Next()
    {
        return next;
    }
}; /* size 0x210 */
#ifdef __MWERKS__
typedef char check_size_LINKELEMENT_T[sizeof(LINKELEMENT_T) == 0x210 ? 1 : -1];
#endif

inline void SetKanjiTransp(ccSprite* k, float t)
{
    k->transp = t;
}

class ccThStaffRollLine {
public:
    /* 0x000 */ ccKanji* m_kanji;
    /* 0x004 */ ccLayer* m_setLayer;
    /* 0x008 */ ccThStaffRollCtrl* m_setCtrl;
    /* 0x00C */ char m_viewBuffer[45];
    /* 0x039 */ char m_strBuild[45];
    /* 0x066 */ char m_strStop[45];
    /* 0x093 */ char m_stopFlgTbl[44];
    /* 0x0BF */ char m_strFix[45];
    /* 0x0EC */ int m_lineIndex;
    /* 0x0F0 */ float m_transparency;
    /* 0x0F4 */ float m_backShadowAlpha;
    /* 0x0F8 */ int m_x;
    /* 0x0FC */ int m_y;
    /* 0x100 */ LINKELEMENT_T* m_linkRoot;

    ccThStaffRollLine();
    ~ccThStaffRollLine();
    void Draw(const char* str);
    void Init();
    void SetLink(ccSRData* data);
    void ClearLink();
    void StopChar(int n);
    void Build();
    void DrawFix();
    void Except();
    void DrawBackShadow(ccMask*);

    char* ViewBuffer()
    {
        return m_viewBuffer;
    }

    char* StrBuild()
    {
        return m_strBuild;
    }

    char* StrStop()
    {
        return m_strStop;
    }

    char* StopFlgTbl()
    {
        return m_stopFlgTbl;
    }

    LINKELEMENT_T* LinkRoot()
    {
        return m_linkRoot;
    }

    float BackShadowAlpha()
    {
        return m_backShadowAlpha;
    }

    ccLayer* Layer()
    {
        return m_setLayer;
    }

    void SetLayer(ccLayer* l)
    {
        if (!l) {
            l = &sysLayer;
        }

        m_kanji->SetDrawLayer(l);
        m_setLayer = l;
    }

    void SetKt(short kt)
    {
        SetKanjiKt(m_kanji, kt);
    }

    unsigned char IsAllStop()
    {
        char* tbl = m_stopFlgTbl;
        int n = 44;

        while (n--) {
            if (*tbl == 0) {
                return 0;
            }

            tbl++;
        }

        return 1;
    }
}; /* size 0x104 */
#ifndef PC_PORT
typedef char check_size_ccThStaffRollLine[sizeof(ccThStaffRollLine) == 0x104 ? 1 : -1];
#endif

class ccThStaffRollCtrl {
public:
    /* 0x0000 */ ccThStaffRollLine m_lineTbl[19];
    /* 0x134C */ ccKanji* m_kDataTbl;
    /* 0x1350 */ ccLayer* m_layer;
    /* 0x1354 */ ccMask* m_maskBG;
    /* 0x1358 */ ccMask* m_maskBackShadow;
    /* 0x135C */ char m_lineBuffer[45];
    /* 0x138C */ ccBufferSampling* m_bs;
    /* 0x1390 */ int m_status;
    /* 0x1394 */ int m_count;
    /* 0x1398 */ int m_prevCount;
    /* 0x139C */ int m_proccess;
    /* 0x13A0 */ int m_pageIndex;
    /* 0x13A4 */ int m_pageNum;

    int PageNum()
    {
        return m_pageNum;
    }

    /* 0x13A8 */ int m_exit;
    /* 0x13AC */ float m_scale;
    /* 0x13B0 */ float m_rot;
    /* 0x13B4 */ float m_rad;
    /* 0x13B8 */ unsigned int m_abgr;
    /* 0x13BC */ float m_w;
    /* 0x13C0 */ float m_h;
    /* 0x13C4 */ float m_cx;
    /* 0x13C8 */ float m_cy;
    /* 0x13CC */ float m_ax;
    /* 0x13D0 */ float m_ay;
    /* 0x13D4 */ float m_transparency;
    /* 0x13D8 */ float m_bgTransparency;
    /* 0x13DC */ int m_stopTimeRate;
    /* 0x13E0 */ int m_stopNumRate;

    ccThStaffRollCtrl();
    ~ccThStaffRollCtrl();
    void Main();
    void ChangeStatus(int s);
    void ChangePage(int n);
    void BuildPage(int page);
    void _Random();
    void _Fix();
    void _End();
    void _BGOnly();

    char* LineBuffer()
    {
        return m_lineBuffer;
    }

    ccThStaffRollLine* LineTbl()
    {
        return m_lineTbl;
    }
}; /* size 0x13e4 */
#ifndef PC_PORT
typedef char check_size_ccThStaffRollCtrl[sizeof(ccThStaffRollCtrl) == 0x13e4 ? 1 : -1];
#endif

static int SR_RND_FADEIN_TIME = 66;
static int SR_RND_FADEOUT_TIME = 50;
static int SR_BG_FIX_TIME = 110;
static int SR_BG_FADEIN_TIME = 50;
static int SR_BG_FADEOUT_TIME = 30;
static int SR_ONLYBG_FADEIN_TIME = 60;
static int SR_ONLYBG_FADEOUT_TIME = 96;
static int SR_ONLYBG_FIX_TIME = 90;
static char* SR_CCS_NAME;

static ccFileList stfRollFileList[4] = {
    { 3, "stfroll1" },
    { 3, "stfroll2" },
    { 3, "stfroll3" },
    { 3, "stfroll4" },
};

// FAKEMATCH
static int DroppedVolume()
{
    return volumeNum;
}

static void ccTransCode2Name(unsigned char* outBuffer, unsigned char* inBuffer, int bufferSize)
{
    int writeIndex;
    char* playerName;
    char* playerRealName;
    int i;
    writeIndex = 0;





    for (i = 0; i < (int)(bufferSize & 0xFFFFFFFE) || writeIndex < (int)(bufferSize & 0xFFFFFFFE); i++) {

        if (inBuffer[i] == 0) {
            break;
        }
        if (inBuffer[i] == '#') {

            if (inBuffer[i + 1] == '0') {
                int readIndex = 0;
                playerName = PlName();
                for (;;) {
                    if (writeIndex >= (bufferSize & ~1) || playerName[readIndex] == 0) {
                        break;
                    }

                    outBuffer[writeIndex] = playerName[readIndex];
                    readIndex++;
                    writeIndex++;
                }
                i++;
            }

            else if (inBuffer[i + 1] == '1') {
                int readIndex = 0;
                playerRealName = PlRealName();
                for (;;) {
                    if (writeIndex >= (bufferSize & ~1) || playerRealName[readIndex] == 0) {
                        break;
                    }

                    outBuffer[writeIndex] = playerRealName[readIndex];
                    readIndex++;
                    writeIndex++;
                }
                i++;
            }
            else {

                outBuffer[writeIndex] = inBuffer[i];
                writeIndex++;
            }
        }
        else {

            outBuffer[writeIndex] = inBuffer[i];
            writeIndex++;
        }
    }
}

void ccThStaffRollDelete(void* data)
{
    delete (ccThStaffRollCtrl*)data;
    ccFileListDeleteOne(&stfRollFileList[volumeNum - 1]);
}

void ccThStaffRoll(void* data)
{

    char* ccsNameTbl[4] = { "stfroll1", "stfroll2", "stfroll3", "stfroll4" };
    ccTscb* tsm;
    ccThStaffRollCtrl* sr;
    tsm = (ccTscb*)data;
    SR_CCS_NAME = ccsNameTbl[volumeNum - 1];



    ccLoadFLAddOne(&stfRollFileList[volumeNum - 1]);


    sr = new ccThStaffRollCtrl;

    ((ccTscb*)data)->name = "STAFF ROLL";
    ((ccTscb*)data)->func = ccThStaffRollDelete;
    ((ccTscb*)data)->tmng = sr;

    ccBgmPlay(1);
    ((ccTscb*)data)->Breath(2);
    do {

        ((ccTscb*)data)->Breath(1);

        sr->Main();

    } while (sr->m_exit == 0);
#ifdef PC_PORT
    PC_SetStaffRollFixedAspect(0);
    PC_RefreshLayerScreens();
#endif
    ccBgmStop();

    for (((ccTscb*)data)->param[0] = 1;;) {
        ((ccTscb*)data)->Breath(1);
    }
}

static inline char* CcsName()
{
    return SR_CCS_NAME;
}

ccThStaffRollCtrl::ccThStaffRollCtrl()
{
#ifdef PC_PORT
    PC_SetStaffRollFixedAspect(1);
    PC_RefreshLayerScreens();
#endif
    int i;
    ccThStaffRollLine* lineTbl;
    int x, y;
    ccSRDataGrp* grp;
    srand(ccSys->count);



    lineTbl = LineTbl();





    m_layer = new ccLayer(0xC8, 0);
    m_layer->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);
    for (i = 0; i < 19; i++) {
        lineTbl->SetLayer(m_layer);
        lineTbl->m_setCtrl = this;
        lineTbl->m_lineIndex = i;
        x = -262;
        lineTbl->m_x = x;
        y = i * 20 - 192;
        lineTbl->m_y = y;
        lineTbl++;
    }



    grp = g_srDataGrp;
    m_pageNum = 0;
    m_pageIndex = 0;
    while (1) {
        if (!grp->data && !grp->dataNum && !grp->bgName) {
            break;
        }
        m_pageNum++;
        grp++;
    }



    m_bs = new ccBufferSampling;
    m_scale = 0.0f;
    m_rot = 0.0f;
    m_abgr = 0x40808080;
    m_rad = 0.0f;


    m_maskBG = new ccMask(1, 0);
    m_maskBG->layer = m_layer;


    m_maskBackShadow = 0;






    ChangeStatus(3);
    ChangePage(0);
    m_exit = 0;


    m_stopNumRate = 44 / SR_RND_FADEIN_TIME;
    if (m_stopNumRate == 0) {
        m_stopNumRate = 1;
    }
    m_stopTimeRate = SR_RND_FADEIN_TIME / 44;
}

ccThStaffRollCtrl::~ccThStaffRollCtrl()
{
#ifdef PC_PORT
    PC_SetStaffRollFixedAspect(0);
    PC_RefreshLayerScreens();
#endif
    delete m_bs;
    delete m_maskBG;
    delete m_layer;






    if (m_maskBackShadow) {
        delete m_maskBackShadow;
    }
}

void ccThStaffRollCtrl::Main()
{









    if (m_pageNum > m_pageIndex) {

        ccLayer::active = m_layer;

        switch (m_status) {
        case 0:
            _Random();
            break;

        case 1:
            _Fix();
            break;

        case 2:
            _End();
            break;

        case 3:
            _BGOnly();
            break;




        default:
            ChangeStatus(0);
            break;
        }



        worldman->SetActiveLayer(0);
    }
}

void ccThStaffRollCtrl::ChangeStatus(int s)
{
    m_status = s;
    m_count = 0;
    m_prevCount = 0;
    m_proccess = 0;
}

void ccThStaffRollCtrl::ChangePage(int n)
{
    int pn;
    ccSRDataGrp* grp;
    char* bgName;
    m_scale = 0.0f;
    m_rot = 0.0f;
    m_abgr = 0xC0808080;


    m_w = 512.0f;
    m_h = 384.0f;
    m_cx = 256.0f;
    m_cy = 192.0f;


    if (n == 0 || n == m_pageNum - 1) {
        m_ax = 1.0f;
        m_ay = 1.0f;
    }
    else {
        m_ax = 5.0f;
        m_ay = 5.0f;
    }

    m_layer->SetFrame(0.0f, 0.0f, m_w, m_h, m_cx, m_cy, m_ax, m_ay);
    m_layer->view->SetLayerCenter(m_cx, m_cy);
    m_transparency = 0.0f;

    pn = PageNum();

    if (pn <= n) {



        m_exit = 1;
        return;
    }
    grp = g_srDataGrp;



    bgName = grp[n].bgName;






    m_maskBG->SetTex(CcsName(), bgName, 1);
    m_bgTransparency = 0.0f;

    m_pageIndex = n;


    if (grp[n].data) {

        ChangeStatus(0);

        BuildPage(n);
    }
    else {
        ChangeStatus(3);
    }
}

void ccThStaffRollCtrl::BuildPage(int page)
{
    ccThStaffRollLine* lineTbl;
    int tblNum;
    ccSRDataGrp* grp;
    ccSRData* dataTbl;
    int dataNum;
    int lineIndex;


    lineTbl = m_lineTbl;
    tblNum = 19;
    while (tblNum--) {
        lineTbl->Init();
        lineTbl++;
    }


    grp = g_srDataGrp;
    dataTbl = grp[page].data;
    dataNum = grp[page].dataNum;










    lineTbl = m_lineTbl;
    while (dataNum--) {
        lineIndex = dataTbl->y;
        if (lineIndex == -1) {
            lineIndex = 9;
        }
        else if (lineIndex == -2) {
            lineIndex = 18;
        }








        m_lineTbl[lineIndex].SetLink(dataTbl);

        dataTbl++;
    }


    tblNum = 19;
    while (tblNum--) {
        lineTbl->Build();
        lineTbl++;
    }
}

// Avoids the # and % escapes
inline void SetRandomStr(char* buffer)
{
    int j;

    for (j = 0; j < 44; j++) {
        buffer[j] = abs(ccRand()) % 94 + 33;
        if ((unsigned char)buffer[j] == '#') {
            buffer[j] = '$';
        }

        if ((unsigned char)buffer[j] == '%') {
            buffer[j] = '&';
        }
    }
}

void ccThStaffRollCtrl::_Random()
{
    ccThStaffRollLine* line;
    int i;
    char* lineBuffer;
    float t, w, h, cx, cy, ax, ay;
    int stopNum, allStop;
    line = m_lineTbl;

    lineBuffer = LineBuffer();
    t = m_transparency;
    float dt = PC_DtScale();

    w = m_w;
    h = m_h;
    cx = m_cx;
    cy = m_cy;
    ax = m_ax;
    ay = m_ay;
    ax -= (5.0f / SR_RND_FADEIN_TIME) * dt;
    ay -= (5.0f / SR_RND_FADEIN_TIME) * dt;
    if (ax < 1.0f) {
        ax = 1.0f;
    }
    if (ay < 1.0f) {
        ay = 1.0f;
    }
    m_ax = ax;
    m_ay = ay;
    t += (1.0f / SR_RND_FADEIN_TIME) * dt;
    if (!(t <= 1.0f)) {
        t = 1.0f;
    }
    m_transparency = t;

    m_layer->SetFrame(0.0f, 0.0f, w, h, cx, cy, ax, ay);

    for (i = 0; i < 19; i++) {
        SetRandomStr(lineBuffer);
        lineBuffer[44] = 0;
        line->m_transparency = t;
        line->Draw(lineBuffer);
        line++;
    }


    stopNum = m_stopNumRate;
    allStop = 1;
    if (!PC_IsFixedTick()) {
        return;
    }

    if (m_stopTimeRate == m_count - m_prevCount) {
        m_prevCount = m_count;

        line = m_lineTbl;
        for (i = 0; i < 19; i++) {
            if (line->IsAllStop() == 0) {
                allStop = 0;

                line->StopChar(stopNum);
            }
            line++;
        }
    }
    else if (m_count + m_stopTimeRate > SR_RND_FADEIN_TIME) {
        line = m_lineTbl;
        for (i = 0; i < 19; i++) {
            if (line->IsAllStop() == 0) {

                line->StopChar(44);
            }
            line++;
        }

        allStop = 1;
    }
    m_count++;


    if (allStop && t == 1.0f) {
        ChangeStatus(1);


        line = m_lineTbl;
        for (i = 0; i < 19; i++) {
            line->Except();
            line++;
        }
    }
}

void ccThStaffRollCtrl::_Fix()
{
    ccThStaffRollLine* line;
    int i;
    int allOut;
    float t;
    float bgt;
    line = m_lineTbl;


    t = m_transparency;


    bgt = m_bgTransparency;
    allOut = 0;


    for (i = 0; i < 19; i++) {
        line->m_transparency = 1.0f;
        line->DrawFix();
        line->m_transparency = t;
        line->Draw(0);
        line++;
    }
    {
        int i;
        ccMask* maskBG;
        line = m_lineTbl;
        for (i = 0; i < 19; i++) {
            line->m_backShadowAlpha = m_bgTransparency;
            line->DrawBackShadow(m_maskBackShadow);
            line++;
        }

























        maskBG = m_maskBG;
        maskBG->transp = m_bgTransparency;
        maskBG->SetTexPos(0, 0, 1);
        maskBG->SetDrawSize(512.0f, 384.0f);
        maskBG->SetTexelSize(512, 512);
        maskBG->SetPos(-256.0f, -192.0f);
        maskBG->MakePacket(0, 1);
        maskBG->SendPacket();
    }

    if (t == 0.0f && bgt == 1.0f) {
        ChangeStatus(2);
        m_transparency = 1.0f;
    }
    else {
        float dt = PC_DtScale();

        t -= (1.0f / SR_RND_FADEOUT_TIME) * dt;
        if (t < 0.0f) {
            t = 0.0f;
        }
        m_transparency = t;
        bgt += (1.0f / SR_BG_FADEIN_TIME) * dt;
        if (bgt > 1.0f) {
            bgt = 1.0f;
        }
        m_bgTransparency = bgt;
    }
}

void ccThStaffRollCtrl::_End()
{
    ccThStaffRollLine* line;
    int tblNum;
    float t, bgt;
    int i;
    ccMask* maskBG;
    tblNum = 19;
    t = m_transparency;
    bgt = m_bgTransparency;

    switch (m_proccess) {
    case 0:




















        m_layer->SetFrame(0.0f, 0.0f, m_w, m_h, m_cx, m_cy, m_ax, m_ay);
        if ((PC_IsFixedTick() ? m_count++ : m_count) >= SR_BG_FIX_TIME) {
            float dt = PC_DtScale();

            m_ax -= (1.0f / SR_BG_FADEOUT_TIME) * dt;
            m_ay -= (1.0f / SR_BG_FADEOUT_TIME) * dt;
            if (m_ax < 0.0f) {
                m_ax = 0.0f;
            }
            if (m_ay < 0.0f) {
                m_ay = 0.0f;
            }

            t -= (1.0f / SR_BG_FADEOUT_TIME) * dt;
            if (t < 0.0f) {

                ChangePage(m_pageIndex + 1);
                return;
            }
            m_transparency = t;
            bgt -= (1.0f / SR_BG_FADEOUT_TIME) * dt;
            if (bgt < 0.0f) {
                bgt = 0.0f;
            }
            m_bgTransparency = bgt;
        }
        break;
    }





    line = m_lineTbl;
    while (tblNum--) {
        line->m_transparency = t;
        line->DrawFix();
        line++;
    }

    line = m_lineTbl;
    for (i = 0; i < 19; i++) {
        line->m_backShadowAlpha = m_bgTransparency;
        line->DrawBackShadow(m_maskBackShadow);
        line++;
    }























    maskBG = m_maskBG;
    maskBG->transp = m_bgTransparency;
    maskBG->SetTexPos(0, 0, 1);
    maskBG->SetDrawSize(512.0f, 384.0f);
    maskBG->SetTexelSize(512, 512);
    maskBG->SetPos(-256.0f, -192.0f);
    maskBG->MakePacket(0, 1);
    maskBG->SendPacket();
}

void ccThStaffRollCtrl::_BGOnly()
{
    float t;
    ccMask* maskBG;

    float dt = PC_DtScale();

    t = m_bgTransparency;

    switch (m_proccess) {
    case 0:
        t += (1.0f / SR_ONLYBG_FADEIN_TIME) * dt;
        if (t > 1.0f) {
            t = 1.0f;
            m_proccess++;
        }
        break;
    case 1:
        if (PC_IsFixedTick() && m_count++ == SR_ONLYBG_FIX_TIME) {
            m_proccess++;
        }
        break;
    case 2:
        t -= (1.0f / SR_ONLYBG_FADEOUT_TIME) * dt;
        if (t < 0.0f) {

            ChangePage(m_pageIndex + 1);
            return;
        }
        break;
    }



    maskBG = m_maskBG;
    maskBG->transp = m_bgTransparency;
    maskBG->SetTexPos(0, 0, 1);

    if (m_pageIndex == PageNum() - 1) {
        maskBG->SetTexelSize(512, 20);
        maskBG->SetPos(-256.0f, -7.0f);
        maskBG->SetDrawSize(512.0f, 20.0f);
    }
    else {
        maskBG->SetTexelSize(512, 512);
        maskBG->SetPos(-256.0f, -192.0f);
        maskBG->SetDrawSize(512.0f, 384.0f);
    }
    maskBG->MakePacket(0, 1);
    maskBG->SendPacket();


    m_bgTransparency = t;
}

ccThStaffRollLine::ccThStaffRollLine()
{
    m_y = m_x = 0;
    m_linkRoot = 0;
    m_kanji = new ccKanji;



    SetKt(3);

    SetLayer(&sysLayer);
    Init();
    m_setCtrl = 0;
    m_lineIndex = 0;
    m_backShadowAlpha = 0.0f;
}

ccThStaffRollLine::~ccThStaffRollLine()
{
    delete m_kanji;
    ClearLink();
}

void ccThStaffRollLine::Draw(const char* str)
{
    ccKanji* kanji;
    char* stopFlgTbl;
    char* stopStrBuffer;
    char* viewBuffer;
    int i;
    kanji = m_kanji;
    stopFlgTbl = StopFlgTbl();
    stopStrBuffer = StrStop();
    viewBuffer = ViewBuffer();




    if (str) {
        memcpy(viewBuffer, str, 45);




        for (i = 0; i < 44; i++) {
            if (stopFlgTbl[i]) {

                if (stopStrBuffer[i] != 0 && stopStrBuffer[i] != ' ') {


                    viewBuffer[i] = stopStrBuffer[i];
                }
                else {
                    stopStrBuffer[i] = str[i];
                    viewBuffer[i] = stopStrBuffer[i];
                }
            }
        }
    }

    kanji->SetDrawPos(m_x, m_y);
    kanji->transp = m_transparency;
    kanji->Disp(viewBuffer, -1, 1.0f, 1.0f);
    kanji->SetColor(7);
}

void ccThStaffRollLine::Init()
{

    m_transparency = 1.0f;
    SetKanjiTransp(m_kanji, 1.0f);


    ClearLink();

    memset(m_viewBuffer, 0, 45);
    memset(m_strBuild, 0, 45);
    memset(m_strStop, 0, 45);
    memset(m_stopFlgTbl, 0, 44);
    memset(m_strFix, 0, 45);
}

void ccThStaffRollLine::SetLink(ccSRData* data)
{
    LINKELEMENT_T* newElm;
    LINKELEMENT_T* last;
    newElm = new LINKELEMENT_T;
    newElm->data = data;
    newElm->next = 0;
    newElm->kanji.SetDrawLayer(Layer());





    newElm->kanji.kt = 3;
    newElm->kanjiBack.SetDrawLayer(Layer());
    newElm->kanjiBack.kt = 3;





    last = m_linkRoot;
    while (last && last->next) {
        last = last->next;
    }


    if (last) {
        last->next = newElm;
    }
    else {
        m_linkRoot = newElm;
    }
}

void ccThStaffRollLine::ClearLink()
{
    LINKELEMENT_T* elm;
    LINKELEMENT_T* next;
    elm = m_linkRoot;
    while (elm) {
        next = elm->next;
        delete elm;
        elm = next;
    }
    m_linkRoot = 0;
}

void ccThStaffRollLine::StopChar(int n)
{
    char* tbl;
    int tblNum;
    int index;
    int exitNum;






    while (n--) {
        tblNum = 44;
        exitNum = tblNum;
        tbl = StopFlgTbl();
        while (1) {

            if (exitNum--) {

                index = abs(rand() % 44);
                if (tbl[index] == 1) {
                    continue;
                }
            }
            else {
                for (index = 0; index < 44; index++) {
                    if (tbl[index] == 0) {
                        break;
                    }
                }
            }
            break;
        }
        tbl[index] = 1;
    }
}

void ccThStaffRollLine::Build()
{
    char* buffer;
    LINKELEMENT_T* link;
    ccSRData* data;
    int len, x, bytes, index;
    char tmpBuffer[46];
    buffer = StrBuild();
    link = LinkRoot();








    memset(buffer, 0, 45);
    if (!link) {
        return;
    }
    {
        while (link) {


            memset(tmpBuffer, 0, 46);

            data = link->data;

            index = data->x;


            ccTransCode2Name((unsigned char*)tmpBuffer, (unsigned char*)data->str, 44);
            tmpBuffer[44] = 0;
            memset(link->convertBuffer, 0, 45);




            len = strlen(tmpBuffer);


            if (index == -1) {
                index = (41 - len) / 2;
            }
            else if (index == -2) {
                index = 42 - len;
            }
            else if (index <= 0) {
                index = 1;
            }
            else if (index >= 42) {
                goto skip;
            }
            bytes = len;
            if (index + bytes > 42) {
                bytes = 42 - index;
            }







            memcpy(buffer + index, tmpBuffer, bytes);


            memcpy(link->convertBuffer, tmpBuffer, bytes);

        skip:
            x = index * 12;
            link->x = x;
            link->y = m_y;


            link = link->Next();
        }

        buffer[44] = 0;


        memcpy(m_strStop, buffer, 45);
    }
}

void ccThStaffRollLine::DrawFix()
{
    LINKELEMENT_T* link;
    int x;
    int y;






    link = LinkRoot();


    while (link) {
        x = link->x - 262;
        y = link->y;
        link->kanji.SetPos(x, y);
        link->kanji.transp = m_transparency;
        link->kanji.Disp(link->convertBuffer, -1, 1.0f, 1.0f);
        link->kanji.SetColor(7);

        link = link->Next();
    }
}

void ccThStaffRollLine::Except()
{
    char* viewBuffer;
    LINKELEMENT_T* link;
    ccSRData* data;
    int index, bytes, i;
    char* orgnStrBuffer;
    unsigned char* a;
    viewBuffer = ViewBuffer();
    link = LinkRoot();






    orgnStrBuffer = m_strBuild;

    while (link) {
        data = link->data;


        if (link->x > 0 && link->x < 42) {


            index = link->x / 12;
            bytes = strlen(data->str);



            if (index + bytes > 44) {
                bytes = 44 - index;
            }



            for (i = index; i < index + bytes; i++) {

                a = (unsigned char*)&orgnStrBuffer[i];
                if (*a != ' ') {
                    viewBuffer[i] = ' ';
                }
            }
        }

        link = link->Next();
    }
}

void ccThStaffRollLine::DrawBackShadow(ccMask*)
{
    LINKELEMENT_T* link;
    ccKanji* kanji;
    int x, y;
    float t;
    link = LinkRoot();


    t = 0.5f * BackShadowAlpha();

    while (link) {
        x = link->x;
        y = link->y;
        kanji = &link->kanjiBack;

        kanji->SetDrawPos(x - 261, y + 1);
        kanji->transp = t;
        kanji->Disp(link->convertBuffer, -1, 1.0f, 1.0f);
        kanji->SetColor(15);

        link = link->Next();
    }
}
