// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 959 after 63
#pragma name_counter 1066 after 157
#include "source/dfcomplete.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/world_man.h"
#include "system/sprite.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

static void ccThDfCompDelete(void* data)
{
    ccDfComp* deldata = (ccDfComp*)data;
    if (deldata) {
        deldata->Delete();
        delete deldata;
    }
}

void ccThDfComp(ccTscb* tscb)
{
    int flg = 1;








    tscb->name = "DF_COMP";

    ccDfComp* dfcomp = new ccDfComp;




    SetDeleteFunc(tscb, ccThDfCompDelete, dfcomp);

    while (flg) {
        tscb->Breath(1);
        flg = dfcomp->Main();
    }



    ccDeleteThread(tscb);
}

int ccDfComp::Main()
{
    int EndCou;
    int cou0;
    int cou1;
    float xs;
    float xo;
    int i;
    cou1 = m_n2;
    EndCou = cou1 - 15;


    if ((cou0 = m_n0) > 5) {
        if (m_n0 > EndCou) {
            m_n1 = (m_n2 - m_n0) * 96 / 15;
        }
        else if (m_n0 > 15) {
            m_n1 = 96;
        }
        else {
            m_n1 = (m_n0 - 5) * 96 / 10;
        }

        xs = 0.0f;
        xo = 0.0f;
        if (m_n0 > EndCou) {
            xs = 0.5f;
            for (i = 0; i < m_n0 - EndCou; i++) {
                xs += xs / 2.75f;
                xo += xs;
            }
        }

        m_dfInfo->SetColor(6);
        m_dfInfo->SetAlpha(m_n1);















        if (m_n0 < 15) {
            m_scale += 0.06f * PC_DtScale();
            m_Y += 0.5f * PC_DtScale();
        }

        m_dfInfo->SetSize(128, 16);
        m_dfInfo->SetTexPos(0, m_Sy, 1);
        m_dfInfo->SetCenter(-64.0f, -9.0f);
        m_dfInfo->Scale(m_scale);
        m_dfInfo->SetPos(252.0f - xo + m_Sx, 110.0f - m_Y);
        m_dfInfo->MakePacket(0, 1);

        m_dfInfo->SetTexPos(0, m_Sy + 16, 1);
        m_dfInfo->SetSize(128, 15);
        m_dfInfo->SetCenter(-64.0f, -9.0f);
        m_dfInfo->Scale(m_scale);
        m_dfInfo->SetPos(260.0f + xo, 147.0f + m_Y);
        m_dfInfo->MakePacket(0, 1);
    }


    else if (cou0 == 0) {
        m_n0 = cou1;
        m_scale = 2.0f;
        m_Y = 0.0f;
        return 0;
    }

    m_n0 -= PC_IsFixedTick(); // the banner's 90 frames are ticks

    m_dfInfo->SendPacket();

    return 1;
}

void ccDfComp::Clear()
{

    m_n0 = 0;
    m_n1 = 0;
    m_n2 = 0;
    m_Y = 0.0f;
    m_X = 0.0f;
    m_dfInfo = 0;
    m_scale = 0.0f;
    m_Mode = 0;
    m_Sy = 0;
    Init();
}

void ccDfComp::Init()
{
    m_n2 = 90;
    m_n0 = m_n2;
    ccLayer* m_layer = ccMenu->GetMenuLayer();
    m_scale = 2.0f;

    m_Mode = game->GetArea();

    m_dfInfo = new ccSprite;
    m_dfInfo->SetPrim(0x14, 0);
    m_dfInfo->SetTex("xwindow", "TEX_xwindo01", 1);
    m_dfInfo->layer = m_layer;

    switch (m_Mode) {
    case 1:
        m_Sy = 0x21;
        m_Sx = 0;
        break;
    case 2:
        m_Sy = 0;
        m_Sx = 5;


        if (worldman->GetFieldType() == 4 && game->dungeon == 0) {
            m_Sy = 0x21;
            m_Sx = 0;
        }
        break;
    }
}

void ccDfComp::Delete()
{

    delete m_dfInfo;
}
