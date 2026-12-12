#include "source/testhook.h"
#include "source/toppage.h"

#include "source/bbs.h"
#include "source/bbsmsg.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/filelib.h"
#include "source/mother.h"
#include "source/sndlib.h"

#include "system/fade.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/sysview.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include <iterator>

#include "pc_exec_assets.h"
#include "pc_input.h"

extern "C" float PC_WidescreenScale(void); // port/ps2/display_opts.cpp: the 3D's horizontal scale (3/4 in 16:9)

// The World's top page with the mouse: its three commands (Log in, Board, Quit) are one picture, so
// their places are fixed (measured in 4:3; widescreen draws the scene narrower about the centre).
// The one under the pointer is the command, a click chooses it.
static int PC_TopCommandAt(float x, float y)
{
    float w = PC_WidescreenScale();
    float b[4] = { 0.5f + (0.80f - 0.5f) * w, 0.0f, 0.5f + (0.99f - 0.5f) * w, 0.0f };
    for (int k = 0; k < 3; k++) {
        b[1] = 0.585f + k * 0.0714f;
        b[3] = b[1] + 0.0714f;
        if (PC_InBox(b, x, y)) {
            return k;
        }
    }
    return -1;
}

static ccFileList toppageFileList[2] = {
    { 4, "XDTTOPEN0.CCS" },
    { -1, 0 },
};

void ccAddRequestFileListToppage()
{
    ccAddFileList(toppageFileList);
}

void ccThToppageDelete(void* data)
{
    delete (ccThToppageCtrl*)data;
}

void ccThToppage(void* data)
{
    ccTscb* tsm;
    ccThToppageCtrl* tc;

    tsm = (ccTscb*)data;
    tsm->name = "TOPPAGE";

    ccLayer::active = &sysLayer;

    tc = new ccThToppageCtrl;
    SetDeleteFunc(tsm, ccThToppageDelete, tc);

    ccSys->SetClearColor(0);
    do {
        tsm->Breath(1);

        tc->Main();
    } while (!tc->m_exit);

    for (;;) {
        tsm->Breath(1);
    }
}

ccThToppageCtrl::ccThToppageCtrl()
{
    m_anmEnter = new ccAnm;
    m_anmNeutral = new ccAnm;
    m_anmLogin = new ccAnm;
    m_anmBBS = new ccAnm;
    m_anmQuit = new ccAnm;
    m_anmCamera = new ccAnm;
    m_anmCommand = 0;
    m_anmBBSNew = new ccAnm;
    m_anmNew = new ccAnm;

    m_bc = new ccThBBSCtrl;

    m_bc->Init(this);

    m_exit = 0;
    Init();
    _ChangeMode(0);
    _SetCommand(0);
}

ccThToppageCtrl::~ccThToppageCtrl()
{
    delete m_anmEnter;
    delete m_anmNeutral;
    delete m_anmLogin;
    delete m_anmBBS;
    delete m_anmQuit;
    delete m_anmCamera;
    delete m_anmBBSNew;
    delete m_anmNew;
    delete m_bc;
}

// After the constructor so it is not inlined there
int PC_WorldEnter(); // port/game/net_saves.cpp: a server's character in place of the card's
void PC_WorldLeft();  // ... and the card's back at the desktop

void ccThToppageCtrl::Init()
{
    ccStream* ccsc;

    PC_WorldLeft();

    ccsc = ccStream::GetCCSAdrs("xdttopen0");

    m_anmEnter->SetAnm(ccsc, "ANM_xdttopst", 0);
    m_anmNeutral->SetAnm(ccsc, "ANM_xdttop1a", 0);
    m_anmLogin->SetAnm(ccsc, "ANM_xdtlog1a", 0);
    m_anmBBS->SetAnm(ccsc, "ANM_xdtbbs1a", 0);
    m_anmBBSNew->SetAnm(ccsc, "ANM_xdtbbs2a", 0);
    m_anmNew->SetAnm(ccsc, "ANM_xdtnew1a", 0);
    m_anmQuit->SetAnm(ccsc, "ANM_xdtqui1a", 0);
    m_anmCamera->SetAnm(ccsc, "ANM_xdtcame0", 0);

    m_anmCamera->AnimateForward();
}

void ccThToppageCtrl::_ChangeMode(int mode)
{
    m_mode = mode;
    m_actProccess = 0;
    m_actCount = 0;

    const char* nameTbl[4] = { "ANM_xdttop1a", "ANM_xdttop2a", "ANM_xdttop3a", "ANM_xdttop4a" };

    m_anmNeutral->SetAnm(ccStream::GetCCSAdrs("xdttopen0"), nameTbl[volumeNum - 1], 0);
    int cmnd = 0;

    if (mode == 1) {
        if (m_bc->CheckNewMessage()) {
            m_bBBSNew = 1;
        }
        else {
            m_bBBSNew = 0;
        }
    }

    else if (mode == 2) {
        cmnd = m_cmd;
        if (cmnd != 1) {
            ccSoundFadeOut();
        }
        scFadeDef->EntryFlash2(30, 1, 0x80000000);
    }
}

inline int ccThToppageCtrl::_GetCommand()
{
    return m_cmd;
}

// After the constructor so it is not inlined there
void ccThToppageCtrl::_SetCommand(int cmd)
{
    m_cmd = cmd;
    switch (cmd) {
    case 0:
        m_anmCommand = m_anmLogin;
        break;
    case 1:

        if (m_bBBSNew) {
            m_anmCommand = m_anmBBSNew;
        }
        else {
            m_anmCommand = m_anmBBS;
        }
        break;
    case 2:

        m_anmCommand = m_anmQuit;
        break;
    }
}

void ccThToppageCtrl::Main()
{
    ccAnm* anm;
    anm = m_anmCamera;
    SetActiveView(*anm->cam);

    ccTestHook.toppageMode = m_mode + 1;
    ccTestHook.toppageCursor = _GetCommand();
    ccTestHook.bbsReady = m_mode == 3 && m_bc && m_bc->m_initialized;
    ccTestHook.padOk = saveData->assignPADok;

    switch (m_mode) {
    case 0:
        _Enter();

        break;

    case 1:
        _Normal();

        break;

    case 2:
        _Exit();

        break;

    case 3:
        _BBS();
        break;
    }
}

void ccThToppageCtrl::_Enter()
{
    int anmEnd;
    unsigned int prevCnt;
    unsigned int cnt;

    prevCnt = m_anmEnter->frameNow;
    anmEnd = m_anmEnter->AnimateForward();

    // Only the international intro draws the year suffix alongside the copyright.
    const auto& assets = PC_Executable_Assets();
    ccMmat* suffix = nullptr;
    if (assets.JapaneseArtwork && !assets.JapaneseOnly) {
        auto* label = static_cast<ccObj*>(m_anmEnter->GetSubstAdrsF("OBJ_xdtcc0", true));
        if (label && label->model && label->model->mmatNum == 1 && label->model->mmat->vertexNum == 8) {
            suffix = label->model->mmat;
            suffix->vertexNum = 4;
        }
    }
    m_anmEnter->Draw();
    if (suffix) {
        suffix->vertexNum = 8;
    }
    if (assets.JapaneseOnly && !assets.JapaneseArtwork) {
        auto* label = static_cast<ccObj*>(m_anmNeutral->GetSubstAdrsF("OBJ_xdnihon", true));
        if (label) {
            m_anmNeutral->_AnimateFrame(0);
            label->Draw(1.0f);
        }
    }
    cnt = m_anmEnter->frameNow;
    if (cnt == 1 && prevCnt != 1) {
        ccSeOn(9);
    }
    else if (cnt == 60 && prevCnt != 60) {
        ccSeOn(10);
    }

    else if (anmEnd || (ccSys->pad[0].push & saveData->assignPADcancel)) {
        scFadeDef->EntryFlash(30, 0x80E0FFFF);
        _ChangeMode(1);
    }
}

void ccThToppageCtrl::_Normal()
{
    int tsel;
    ccAnm* anm;
    anm = m_anmNeutral;

    anm->AnimateForward();
    anm->Draw();

    tsel = _GetCommand();
    {
        float x, y;
        int n = PC_PointerMoved(&x, &y) ? PC_TopCommandAt(x, y) : -1;
        if (PC_PointerClicked(&x, &y) && PC_TopCommandAt(x, y) >= 0) {
            n = PC_TopCommandAt(x, y);
            PC_PadPress(saveData->assignPADok);
        }
        if (n >= 0 && n != tsel) {
            tsel = n;
            ccSeOn(6);
        }
    }
    if (ccIsKeyRepeat(0x1000, 6)) {
        ccSeOn(6);
        tsel--;
    }
    if (ccIsKeyRepeat(0x4000, 6)) {
        ccSeOn(6);
        tsel++;
    }
    if (tsel < 0) {
        tsel = 2;
    }
    else if (tsel > 2) {
        tsel = 0;
    }

    _SetCommand(tsel);

    if (ccSys->pad[0].push & saveData->assignPADok) {
        if (eventMng->CheckOperate(tsel + 6, 0) && eventMng->CheckOperate(tsel + 25, 0)) {
            if (tsel == 0) {
                ccSeOn(13);
            }
            else {
                ccSeOn(4);
            }
            _ChangeMode(2);

            if (tsel == 0 || tsel == 2) {
                game->enableReset = 0;
            }
        }
    }

    m_anmCommand->AnimateForward();
    m_anmCommand->Draw();

    if (m_bBBSNew) {
        m_anmNew->AnimateForward();
        m_anmNew->Draw();
    }
}

void ccThToppageCtrl::_Exit()
{
    m_anmNeutral->AnimateForward();
    m_anmNeutral->Draw();

    m_anmCommand->AnimateForward();
    m_anmCommand->Draw();

    if (m_bBBSNew) {
        m_anmNew->AnimateForward();
        m_anmNew->Draw();
    }

    if (PC_IsFixedTick() && m_actCount++ >= 30) {
        switch (m_cmd) {
        case 0:
            if (PC_WorldEnter()) { // (the server's character not here yet: wait for it)
                m_actCount = 30;
                break;
            }
            game->ChangeRequest(5, 8);
            game->ChangeArea(0, saveData->lastTown);
            break;

        case 2:
            game->ChangeRequest(3, 7);
            break;

        case 1:
            _ChangeMode(3);

            m_bc->Init(this);
            break;
        }
    }
}

void ccThToppageCtrl::_BBS()
{
    if (m_bc && m_bc->m_initialized) {
        m_bc->DrawBBS();
        if (m_bc->m_exit) {
            Init();
            _ChangeMode(1);
            scFadeDef->EntryFlash(30, 0x80E0FFFF);
        }
    }
}

static int g_TP_pushFlag;
static int g_TP_pushCntr;

unsigned char ccIsKeyRepeat(unsigned int key, unsigned int interval)
{
    if ((key == 0x1000 && PC_WheelStep(-1)) || (key == 0x4000 && PC_WheelStep(1))) {
        return 1; // (the mouse wheel: a step, pc_input.h)
    }
    if (ccSys->pad[0].push & key) {
        g_TP_pushFlag = 1;
        return 1;
    }
    else if (ccSys->pad[0].unpush & key) {
        g_TP_pushFlag = 0;
        return 0;
    }
    else if ((ccSys->pad[0].repeat & key) && PC_IsFixedTick()) {
        g_TP_pushCntr++;
        if (g_TP_pushCntr == static_cast<int>(interval)) {
            g_TP_pushCntr = 0;
            return 1;
        }
    }

    return 0;
}

#include "pc_text.h"
#include "source/toppage_registry.inc"
