// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 940 after 37
#pragma name_counter 1039 after 114
#pragma name_counter 1085 after 154
#include "eetypes.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/message.h"
#include "source/mother.h"
#include "source/sobj.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "source/camera.h"

#include "source/area03.h"
#include "source/menuwin.h"
#include "source/msgtbl.h"

inline int GetGateMark(ccSaveData* sd, int server)
{
    return sd->gateListMark[server][1];
}

STATIC_MODEL_INFO EA_MODELTABLE03[2] = {
    { 0, "MDL_se2_1fl1", 0, 0, 100000.0f },
    { 0, "MDL_se2_1ba1", 0, 0, 100000.0f },
};

LIGHT_INFO eventarea03Light[1] = {
    { 0, "LGT_se2_1lig1" },
};

EVENTAREA03::EVENTAREA03()
{
    int i;
    int r;
    int g;
    int b;
    sceVu0FVECTOR amb;
    ccDistantLight* dist;
    ccOmniLight* omni;
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };

    cnt = 0;

    flag = GetGateMark(saveData, game->server) & 0x800;




    ccs = ccStream::GetCCSAdrs("se2_1");
    r = 30;
    g = 30;
    b = 30;
#pragma stale_hascall(0, 0, 0, 0, 1)



    unsigned int fogcolor = r | (g << 8) | (b << 16);
    cc3d->SetFog(150.0f, 4000.0f, 0.0f, 80.0f, fogcolor);
    ccSys->SetClearColor(fogcolor);




    for (i = 0; i < 50; i++) {
        modelArray[i] = 0;
    }
    for (i = 0; i < 25; i++) {
        anmArray[i] = 0;
    }
    for (i = 0; i < 5; i++) {
        bg[i] = 0;
    }

    modelNum = 2;
    anmNum = 0;

    for (i = 0; i < modelNum; i++) {
        modelArray[i] = new STATICMODEL(ccs, &EA_MODELTABLE03[i]);
    }




    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);

    lgtAnm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF("ANM_se2_1_1a", 0), 0);
    GetSubst(lgtAnm, eventarea03Light[0].lightName);
    lgtAnm->AnimateForward();

    lightNum = 0;

    lgtAnm->GetAmbient(amb);
    cc3d->SetAmbient(amb);

    for (i = 0; i < sizeof(eventarea03Light) / sizeof(LIGHT_INFO); i++) {
        switch (eventarea03Light[i].type) {
        case 0:
            dist = (ccDistantLight*)GetSubst(lgtAnm, eventarea03Light[i].lightName);
            cc3d->lightGrp.AddGrp(dist);
            worldman->SetLightDirection(dist);
            lightList[lightNum] = dist;
            lightNum++;
            break;
        case 1:
            omni = (ccOmniLight*)GetSubst(lgtAnm, eventarea03Light[i].lightName);
            cc3d->lightGrp.AddGrp(omni);
            lightList[lightNum] = omni;
            lightNum++;
            break;
        }
    }




    bgTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_bg", 0);
    objTexGrp = 0;
    floorTexGrp = (ccBltGrpChunk*)ccs->GetChunkAdrsF("BLT_floor", 0);





    sceVu0FVECTOR tpos = { 0.0f, 0.0f, 0.0f, 1.0f };
    worldman->SetStartPos(tpos);
}

EVENTAREA03::~EVENTAREA03()
{
}

void EVENTAREA03::DrawBG()
{
    sceVu0FVECTOR pos = { 0.0f, 0.0f, 0.0f, 1.0f };
    sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 1.0f };

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    ccLayer::active = worldman->bgLayer[0];
    bg[0]->SetMatrix_PosRotZYX(pos, rot);

    bg[0]->Draw();
}

void EVENTAREA03::DrawObj()
{
}

void EVENTAREA03::DrawObj2()
{
}

void EVENTAREA03::DrawFloor()
{
    int i;

    // Type 1 models draw from the floor texture group on the active layer.
    floorTexGrp->LockBlt();
    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 1) {
            modelArray[i]->Draw();
        }
    }

    floorTexGrp->UnlockBlt();
    floorTexGrp->MakePacketLoadData(ccLayer::active);
    return;
}

void EVENTAREA03::Draw()
{
    int i;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR area03CamViewStart = { 1322.0f, -1128.0f, 1014.0f, 0.0f };
    sceVu0FVECTOR area03CamPosStart = { 1678.0f, -1433.0f, 1188.0f, 0.0f };
    sceVu0FVECTOR area03CamViewEnd = { -210.0f, 167.0f, 36.0f, 0.0f };
    sceVu0FVECTOR area03CamPosEnd = { 162.0f, -133.0f, 178.0f, 0.0f };
    sceVu0FVECTOR view;
    sceVu0FVECTOR pos;
    float time;

    if (!flag) {
        if (cnt == 0) {

            changeCamera(3);
            cameraSetView(area03CamViewStart, camID);
            cameraSetPos(area03CamPosStart, camID);
            cameraGetRot(dirc, camID);
            cameraSetRot(dirc, camID);

            eventMng->MenuBan();
        }
        if (cnt < 140) {
            // cnt counts ticks and is one ahead between them; the phase keeps the move smooth.
            time = ((cnt > 0 && !PC_IsFixedTick() ? cnt - 1 : cnt) + PC_TickPhase()) / 120.0f;
            if (time > 1.0f) {
                time = 1.0f;
            }

            view[0] = area03CamViewStart[0] + time * (area03CamViewEnd[0] - area03CamViewStart[0]);
            view[1] = area03CamViewStart[1] + time * (area03CamViewEnd[1] - area03CamViewStart[1]);
            view[2] = area03CamViewStart[2] + time * (area03CamViewEnd[2] - area03CamViewStart[2]);
            pos[0] = area03CamPosStart[0] + time * (area03CamPosEnd[0] - area03CamPosStart[0]);
            pos[1] = area03CamPosStart[1] + time * (area03CamPosEnd[1] - area03CamPosStart[1]);
            pos[2] = area03CamPosStart[2] + time * (area03CamPosEnd[2] - area03CamPosStart[2]);

            cameraSetView(view, camID);
            cameraSetPos(pos, camID);
            cameraGetRot(dirc, camID);
            cameraSetRot(dirc, camID);
            if (cnt == 0 || PC_IsFixedTick()) { // the first call always counts: the set-up above is one-shot
                cnt++;
            }
        }

        if (cnt == 140) {
            ccMsg->Open(kiteSelfTalk, 0, -1, -1);
            cnt++;
        }
        if (cnt == 141) {
            if (ccMsg->Check(0)) {

                eventMng->MenuClr();
                changeCamera(1);
                game->ChangeArea(0, 1);
            }
        }
    }

    worldman->SetActiveLayer(1);
    DrawFloor();

    for (i = 0; i < modelNum; i++) {
        if (modelArray[i]->type == 0) {
            modelArray[i]->Draw();
        }
    }
}
