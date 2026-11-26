// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 988 after 158
#include "source/camera.h"
#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "stdlib.h"
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/event.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "source/vector.h"
#include "system/libhit.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/spc.h"
#ifdef PC_PORT
void PC_MouseCamera(short* yaw, short* pitch, float* dist, int mode); // port/game/mouse_camera.cpp
#endif

class camShockForce {
public:
    /* 0x00 */ int power : 4;
    /* 0x00 */ int cycle : 4;
    /* 0x01 */ int rot : 4;
    /* 0x02 */ signed short time;
    /* 0x04 */ signed short dirc;
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_camShockForce[sizeof(camShockForce) == 0x8 ? 1 : -1];
#endif

static const float camResetDist = 970.0f;

CAMERA tcam;
CAMERA bcam;
CAMERA ecam;

CAMERA* activeCamPtr;
short memDircZ;
short camResetFlag;
short camTypeLock;
short camID;
int camCtrlType = 1;
int camRevLR = 1;
int camRevUD;
int cameraControlType;
int camDResetZ;
int camDResetX;
int camDResetD;
camShockForce sfList[8];
short vibrateCycle;
float vibrateForce;
sceVu0FVECTOR vibrateOffset;
sceVu0FMATRIX vibrateMatrix;
int vibrateRotate;
short oscillator;

static const float shakePowerTbl[3] = { 10.0f, 20.0f, 30.0f };
static const unsigned short shakeCycleTbl[3] = { 8, 6, 4 };

CAMERA* cameraList[4] = { &tcam, &tcam, &bcam, &ecam };

static void SetSysView(ccLayer* layer, ccCam* c)
{
    layer->view->SetView(*c, 0);
}

#pragma opt_propagation off
void ccThCamera(void* data)
{
    int i;
    int area;
    ccTscb* tsm;

    tsm = (ccTscb*)data;
    tsm->name = "CAMERA";

    tcam.cptr = new ccCam;
    changeCamera(1);


    camResetFlag = 0;
    camTypeLock = 0;


    for (i = 0; i < 8; i++) {
        sfList[(int)i].power = -1; // FAKEMATCH
        sfList[i].cycle = 0;
        sfList[i].time = 0;
        sfList[i].dirc = 0;
    }

    vibrateForce = 0.0f;
    *(u_long128*)vibrateOffset = 0;


    tcam.cptr->viewRange = 45.0f;













    area = game->GetArea(); // never read
    cameraInit(0);



    tcam.resetFlag = 0;
    bcam = ecam = tcam;
























































    SetDeleteFunc(tsm, ccThCameraDelete, 0);
    while (1) {

        tsm->Breath(1);
        cameraMain();
    }
}
#pragma opt_propagation reset

void ccThCameraDelete(void*)
{

    delete tcam.cptr;
}

#pragma global_optimizer off
void cameraInit(int type)
{
    sceVu0FVECTOR t;
    float dd;
    float df;
    int allResetFlag;
    allResetFlag = 1;



    if (game->GetArea() == 2 && game->GetDungeon() == game->GetDungeonPrev() && game->GetFloor() == game->GetFloorPrev()) {
        allResetFlag = 0;
    }

    switch (type) {
    case 0:



        if (saveData->cameraMode) {
            tcam.type = saveData->cameraMode;
        }
        else {
            tcam.type = 3;
        }
    case 1:




        sceVu0CopyVector(t, StartPos[0].pos);
        t[2] += 120.0f;
        sceVu0CopyVector(tcam.view, t);

        sceVu0CopyVector(t, StartPos[0].dirc);


        if (camDResetZ || allResetFlag) {
            tcam.deg[0] = RAD2DEG(t[2]);
        }

        tcam.rot[2] = DEG2RAD(tcam.deg[0]);


        if (camDResetX || allResetFlag) {
            tcam.deg[1] = 0x5E8;
        }

        tcam.rot[0] = DEG2RAD(tcam.deg[1]);


        if (camDResetD || allResetFlag) {
            tcam.dist = camResetDist;
        }

        *(u_long128*)tcam.rot2 = 0;
        *(u_long128*)tcam.rot3 = 0;


        df = tcam.rot[0];
        t[2] = tcam.dist * sinf(df);

        dd = tcam.dist * cosf(df);
        df = DEG2RAD(RAD2DEG(tcam.rot[2]) + 0x7FFF + 1);
        t[0] = dd * sinf(df);
        t[1] = -1.0f * dd * cosf(df);
        t[3] = 0.0f;


        sceVu0AddVector(tcam.pos, tcam.view, t);
        break;
    }
}
#pragma global_optimizer reset

int checkCameraID()
{
    return camID;
}

int checkCameraType()
{
    return activeCamPtr->type;
}
static inline short ccScaleShort(float val, float* rem)
{
    return (short)(PC_DynamicTimestepActive() ? PC_StepFrac(val * PC_DtScale(), rem) : (int)val);
}

void cameraMain()
{
    sceVu0FVECTOR t;
    short dv;
    int check;






















    if (checkPartyAnnihilation()) {
        if (camID != 1 || activeCamPtr->type != 1) {
            goto reset;
        }
        activeCamPtr->type = 3;
    }









    if (ccSys->pad[0].push & 1) {


        if (ccMenu->CheckMenuType() == -1 && camID == 1 && !eventMng->puppetShow && !camResetFlag && !camTypeLock) {




            switch (activeCamPtr->type) {
            case 1:

                activeCamPtr->type = 3;


                saveData->cameraMode = activeCamPtr->type;

                break;
            case 3:

                tcam.rot2[0] = 0.0f;
                tcam.rot2[2] = 0.0f;
                activeCamPtr->type = 1;


                saveData->cameraMode = activeCamPtr->type;
                break;
            }


            activeCamPtr->resetFlag = 0;
        }
    }



    if ((camCtrlType == 0 && (ccSys->pad[0].push & 4)) || (camCtrlType == 1 && (ccSys->pad[0].push & 2))) {
        check = 1;
    }
    else {
        check = 0;
    }
    if (check) {
        if (camID != 3 && camID != 2 && activeCamPtr->type == 3 && !camResetFlag) {









            if (plw.pw) {
                sceVu0CopyVector(t, plw.pw->dirc);
                memDircZ = RAD2DEG(t[2]);
                camResetFlag = 1;
                if (ccSys->pad[0].powL != 0.0f) {
                    activeCamPtr->resetFlag = 1;
                    activeCamPtr->resetDirc = ccSys->pad[0].dircL;
                }
            }
        }
    }
reset:




























    if (activeCamPtr->type == 3 && camResetFlag == 1) {
        float damp = PC_DampFactor(0.25f, PC_DtScale());
        dv = memDircZ - tcam.deg[0];




        if (abs(dv) > 0x5000) {
            if (dv > 0) {
                dv = 0x5000;
            }
            else {
                dv = -0x5000;
            }
        }
        if (abs(dv) <= 127) {
            if (dv > 0) {
                dv = 0x80;
            }
            else {
                dv = -0x80;
            }
        }
        ccDampShort(tcam.deg[0], dv, damp);
        if (abs(memDircZ - tcam.deg[0]) <= 32) {
            tcam.deg[0] = memDircZ;
        }
        if (abs(0x5E8 - tcam.deg[1]) <= 127) {
            tcam.deg[1] = 0x5E8;
        }
        ccDampShort(tcam.deg[1], (short)(0x5E8 - tcam.deg[1]), damp);

        tcam.rot[2] = DEG2RAD(tcam.deg[0]);
        tcam.rot[0] = DEG2RAD(tcam.deg[1]);
        if (fabs(camResetDist - tcam.dist) < 4.0) {
            tcam.dist = camResetDist;
        }
        tcam.dist += damp * (camResetDist - tcam.dist);

        if (tcam.deg[0] == memDircZ && tcam.deg[1] == 0x5E8 && camResetDist == tcam.dist) {

            camResetFlag = 0;
        }
    }

















    cameraShockAbsorber();
}

void setCameraCtrlType(int n)
{
    switch (n) {
    case 0:
        camCtrlType = 1;
        camRevLR = 1;
        camRevUD = 0;
        break;
    case 1:

        camCtrlType = 1;
        camRevLR = 0;
        camRevUD = 0;
        break;
    case 2:

        camCtrlType = 0;
        camRevLR = 1;
        camRevUD = 0;
        break;
    case 3:

        camCtrlType = 0;
        camRevLR = 0;
        camRevUD = 0;
        break;
    default:

        camCtrlType = 1;
        camRevLR = 1;
        camRevUD = 0;
        n = 0;
        break;
    }

    cameraControlType = n;
}

int checkCameraCtrlType()
{
    return cameraControlType;
}

void cameraSet()
{
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR vo;
    sceVu0FVECTOR vd;
    sceVu0FMATRIX mm;
    float dz;
    float dd;
    if (camID == 1) {
        sceVu0SubVector(vo, activeCamPtr->view, activeCamPtr->pos);
        vo[2] = 0.0f;
        dz = atan2(vo[0], -1.0f * vo[1]);

        sceVu0UnitMatrix(mm);
        sceVu0RotMatrixZ(mm, mm, dz);
        sceVu0MulMatrix(mm, mm, vibrateMatrix);
        sceVu0ApplyMatrix(vo, mm, vibrateOffset);
        sceVu0ScaleVector(vo, vo, 0.5f);


















        sceVu0SubVector(vd, activeCamPtr->view, activeCamPtr->pos);
        dd = sqrtf(sceVu0InnerProduct(vd, vd));
        if (dd < 280.0f) {
            dd = dd / 280.0f;
        }
        else {
            dd = 1.0f;
        }
        sceVu0AddVector(cp, activeCamPtr->pos, vo);
        sceVu0AddVector(vp, activeCamPtr->view, vo);
        sceVu0ScaleVector(vo, vo, dd);
        sceVu0AddVector(vp, vp, vo);
    }
    else {
        sceVu0CopyVector(cp, activeCamPtr->pos);
        sceVu0CopyVector(vp, activeCamPtr->view);
    }

    if (plw.pw) {
        ccTransPosFW2LW(cp, cp);
        ccTransPosFW2LW(vp, vp);
    }

    activeCamPtr->cptr->SetMatrix_PosTarget(cp, vp);
    SetSysView(&sysLayer, activeCamPtr->cptr);
    ccLayer::active = &sysLayer;
}

void cameraSetPos(float* pos, int id)
{
    sceVu0CopyVector(cameraList[id]->pos, pos);
}

void cameraSetView(float* view, int id)
{
    sceVu0CopyVector(cameraList[id]->view, view);
}

void cameraSetRot(float* rot, int id)
{
    sceVu0CopyVector(cameraList[id]->rot, rot);
}

void cameraGetPos(float* pos, int id)
{
    sceVu0CopyVector(pos, cameraList[id]->pos);
}

void cameraGetView(float* pos, int id)
{
    sceVu0CopyVector(pos, cameraList[id]->view);
}

void cameraGetRot(float* rot, int id)
{
    sceVu0FVECTOR t;
    CAMERA* cam;
    if (id == 1) {
        sceVu0CopyVector(rot, cameraList[1]->rot);
    }
    else {


        cam = cameraList[id];
        sceVu0SubVector(t, cam->view, cam->pos);
        t[2] = 0.0f;
        rot[0] = atan2f(cam->pos[2] - cam->view[2], sqrtf(sceVu0InnerProduct(t, t)));
        rot[2] = atan2f(cam->view[0] - cam->pos[0], -1.0f * (cam->view[1] - cam->pos[1]));
    }
}

void cameraGetRot2(float* rot, int id)
{
    sceVu0FVECTOR t;
    CAMERA* cam;
    if (id == 1) {
        sceVu0CopyVector(rot, cameraList[1]->rot3);
    }
    else {


        cam = cameraList[id];
        sceVu0SubVector(t, cam->view, cam->pos);
        t[2] = 0.0f;
        rot[0] = atan2f(cam->pos[2] - cam->view[2], sqrtf(sceVu0InnerProduct(t, t)));
        rot[2] = atan2f(cam->view[0] - cam->pos[0], -1.0f * (cam->view[1] - cam->pos[1]));
    }
}

void changeCamera(int id)
{
    camID = id;
    activeCamPtr = cameraList[id];
}

void cameraSetManual(float* target)
{























    if (camID == 1 && activeCamPtr->type == 3) {
        cameraPosCalc(target, &tcam);
    }
}

static void avoidObstacle(float* np, float* tp, float* cp, CAMERA* cam);

#pragma global_optimizer off
void cameraPosCalc(float* target, CAMERA* cam)
{
    sceVu0FVECTOR dist;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR ap;
    sceVu0FVECTOR bp;
    float dd;
    float df;
    float dm;
    float cofst;
    sceVu0FVECTOR temp;
    float deg0;
    float deg1;
    if (!checkPartyAnnihilation()) {


        if (camResetFlag != 1) {


            if (activeCamPtr->type == 2) {
                ccTransPosW2P(cp, cam->pos);
                ccTransPosP2W(cam->pos, cp);







                sceVu0SubVector(temp, cam->pos, target);
                temp[3] = 1.0f;
                cam->dist = sqrtf(sceVu0InnerProduct(temp, temp));


                deg1 = temp[2];
                temp[2] = 0.0f;
                dm = sqrtf(sceVu0InnerProduct(temp, temp));
                cam->rot[0] = atan2f(deg1, dm);
                deg0 = atan2f(temp[0], -1.0f * temp[1]);
                cam->rot[2] = DEG2RAD(RAD2DEG(deg0) + 0x7FFF + 1);


                cam->deg[1] = RAD2DEG(cam->rot[0]);
                cam->deg[0] = RAD2DEG(cam->rot[2]);

                goto end;
            }



            cam->dist += checkCameraDistModValue();













































            if (cam->dist < 280.0f) {
                cam->dist = 280.0f;
            }
            if (cam->dist > 1950.0f) {
                cam->dist = 1950.0f;
            }


            if (!(ccSys->pad[0].direct & 0xF000) && !ccSys->pad[0].powL) {
                activeCamPtr->resetFlag = 0;
            }
            static float s_cam_rem0 = 0.0f, s_cam_rem1 = 0.0f;

            if (camCtrlType) {
                short pow;




                pow = 2.0f * sinf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;

                if (pow) {
                    if (!camRevLR) {
                        pow = -pow;
                    }
                }
                else {
                    if (ccSys->pad[0].direct & 8) {

                        if (ccSys->pad[0].pow[9] > 10) {
                            pow = (ccSys->pad[0].pow[9] - 10) * 2 + 0x180;
                        }
                        else if (!ccSys->pad[0].pow[9]) {
                            pow = 500;
                        }
                    }

                    if (ccSys->pad[0].direct & 4) {
                        if (ccSys->pad[0].pow[8] > 10) {
                            pow = -0x180 - (ccSys->pad[0].pow[8] - 10) * 2;
                        }
                        else if (!ccSys->pad[0].pow[8]) {
                            pow = -500;
                        }
                    }

                    if (camRevLR) {
                        pow = -pow;
                    }
                }

                cam->deg[0] += ccScaleShort(pow, &s_cam_rem0);


                cam->deg[1] = 0x5E8;
            }
            else {
                short pow;
                pow = 2.0f * sinf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;
                if (camRevLR) {
                    pow = -pow;
                }
                cam->deg[0] -= ccScaleShort(pow, &s_cam_rem0);
                pow = 2.0f * cosf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;
                if (camRevUD) {
                    pow = -pow;
                }
                cam->deg[1] -= ccScaleShort(pow, &s_cam_rem1);
            }
#ifdef PC_PORT
            PC_MouseCamera(&cam->deg[0], &cam->deg[1], &cam->dist, camCtrlType ? 1 : 0); // mouse look, as the right stick
#endif


            if (cam->deg[1] < 0x7FFF && cam->deg[1] > 0x1FFF) {
                cam->deg[1] = 0x1FFF;
            }
            dd = 1950.0f;
            df = (dd - cam->dist) / (dd - 280.0f);
            if (cam->deg[1] < (cofst = 896.0f - 896.0f * df)) {
                cam->deg[1] = cofst;
            }
            cam->rot[2] = DEG2RAD(cam->deg[0]);
            cam->rot[0] = DEG2RAD(cam->deg[1]);
        }
    }


    df = cam->rot[0];
    dist[2] = cam->dist * sinf(df);

    dd = cam->dist * cosf(df);
    df = DEG2RAD(RAD2DEG(cam->rot[2]) + 0x7FFF + 1);
    dist[0] = dd * sinf(df);
    dist[1] = -1.0f * dd * cosf(df);
    dist[3] = 0.0f;


    sceVu0AddVector(cp, target, dist);


    if (game->area == 1) {
        avoidObstacle(cp, target, cp, cam);
    }

    sceVu0CopyVector(ap, target);
    sceVu0CopyVector(bp, cp);
    dm = ccHitCheckLM(ap, bp, 4);
    if (dm != -1.0f) {
        sceVu0SubVector(ap, bp, target);
        sceVu0Normalize(ap, ap);
        cofst = hitResultNearest.dist - 10.0f;
        if (cofst < 0.1f) {
            cofst = 0.1f;
        }
        sceVu0ScaleVector(ap, ap, cofst);
        sceVu0AddVector(cp, target, ap);
    }


    if (game->area == 0) {
        sceVu0FVECTOR mp;
        sceVu0FVECTOR pp;
        *(u_long128*)mp = 0;
        sceVu0CopyVector(pp, cp);

        if (ccModelHitCheckQZ(mp, pp, 25.0f, 1, 0) != -1.0f) {
            sceVu0AddVector(cp, cp, mp);
            cp[3] = 1.0f;
        }
    }














    sceVu0CopyVector(cam->pos, cp);
end:


    sceVu0CopyVector(cam->view, target);
}
#pragma global_optimizer reset

#pragma global_optimizer off
void cameraSetEyeLevel(float* pos, float* rot)
{
    sceVu0FVECTOR view;
    float dd;
    float r0;
    float r2;
    float rateUD;
    short deg[4];
    short pow;
    if (camID == 1) {















        if (!eventMng->puppetShow) {

            deg[0] = RAD2DEG(rot[2]);
            deg[1] = RAD2DEG(rot[0]);












            pow = 2.5f * sinf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;



            if (!pow) {


                if (ccSys->pad[0].direct & 8) {

                    if (ccSys->pad[0].pow[9] > 10) {
                        pow = -384.0 - 1.5 * (ccSys->pad[0].pow[9] - 10);
                    }
                    else if (!ccSys->pad[0].pow[9]) {
                        pow = -500;
                    }
                }

                if (ccSys->pad[0].direct & 4) {
                    if (ccSys->pad[0].pow[8] > 10) {
                        pow = 384.0 + 1.5 * (ccSys->pad[0].pow[8] - 10);
                    }
                    else if (!ccSys->pad[0].pow[8]) {
                        pow = 500;
                    }
                }
            }

            static float s_fp_rem0 = 0.0f, s_fp_rem1 = 0.0f;
            deg[0] += ccScaleShort(pow, &s_fp_rem0);











            rateUD = 1.0f;

            deg[1] += ccScaleShort(rateUD * cosf(ccSys->pad[0].dircR) * ccSys->pad[0].powR, &s_fp_rem1);
#ifdef PC_PORT
            PC_MouseCamera(&deg[0], &deg[1], 0, 2); // mouse look, first person
#endif



            if (deg[1] < 0x7FFF && deg[1] > 0x1F00) {
                deg[1] = 0x1F00;
            }
            if (deg[1] > -0x7FFF && deg[1] < -0x1F00) {
                deg[1] = -0x1F00;
            }






            rot[2] = DEG2RAD(deg[0]);
            rot[0] = DEG2RAD(deg[1]);
            rot[1] = 0.0f;
        }





        sceVu0CopyVector(view, pos);









        r0 = rot[0];
        r2 = rot[2];

        *(u_long128*)tcam.rot3 = 0;
        tcam.rot3[0] = r0;
        tcam.rot3[2] = r2;

        *(u_long128*)tcam.rot = 0;
        tcam.rot[0] = r0;
        tcam.rot[2] = r2;

        tcam.rot2[2] = r2;
        tcam.deg[0] = deg[0];
        tcam.deg[1] = 0x5E8;
        tcam.dist = camResetDist;


        view[2] += 280.0f * sinf(r0);
        dd = 280.0f * cosf(r0);

        view[0] += dd * sinf(r2);
        view[1] -= dd * cosf(r2);


        sceVu0CopyVector(tcam.pos, pos);
        sceVu0CopyVector(tcam.view, view);
    }
}
#pragma global_optimizer reset

static void avoidObstacle(float* np, float* tp, float* cp, CAMERA* cam)
{
    int i;
    int n;
    unsigned short deg;
    float angle;
    float step;
    float stepXY;
    float dist;
    float distXY;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR check;
    sceVu0FVECTOR mp;































    deg = cam->deg[0];
    if (deg >= 0x8000) {
        deg += 0x7FFF + 1;
    }
    if (deg > 0x4000) {
        deg = deg - 0x4000;
    }
    if (deg > 0x2000) {
        deg = 0x4000 - deg;
    }
    angle = DEG2RAD(deg);



    stepXY = 300.0f / cosf(angle);


    sceVu0SubVector(offset, cp, tp);
    offset[3] = 1.0f;
    dist = sqrtf(sceVu0InnerProduct(offset, offset));
    offset[2] = 0.0f;
    distXY = sqrtf(sceVu0InnerProduct(offset, offset));
    sceVu0Normalize(offset, offset);


    if (distXY < stepXY) {
        stepXY = 300.0f / cosf(angle);
        stepXY = stepXY / 4.0f;
    }









    sceVu0ScaleVector(offset, offset, stepXY);


    offset[2] = stepXY * tanf(cam->rot[0]);
    offset[3] = 1.0f;















    step = sqrtf(sceVu0InnerProduct(offset, offset));


    n = dist / step;








    if (fmodf(dist, step) < step / 4.0f) {
        n--;
    }
    sceVu0AddVector(check, tp, offset);
    check[3] = 1.0f;


    if (n) {
        for (i = 0; i < n; i++) {
            ccTransPosW2M(mp, check);
            mp[2] = ccSetGroundHeight(mp[0], mp[1]);








            if (mp[2] > check[2] - 50.0f) {
                check[2] = 50.0f + mp[2];








                goto hit;
            }

            sceVu0AddVector(check, check, offset);
            check[3] = 1.0f;
        }

        sceVu0CopyVector(check, cp);
        check[3] = 1.0f;
        ccTransPosW2M(mp, check);
        mp[2] = ccSetGroundHeight(mp[0], mp[1]);








        if (mp[2] > check[2] - 50.0f) {
            check[2] = 50.0f + mp[2];
            goto hit;
        }
    }
    else {
        sceVu0CopyVector(check, cp);
        check[3] = 1.0f;
        ccTransPosW2M(mp, check);
        mp[2] = ccSetGroundHeight(mp[0], mp[1]);








        if (mp[2] > check[2] - 50.0f) {
            check[2] = 50.0f + mp[2];
            goto hit;
        }
    }

    sceVu0CopyVector(np, cp);
    return;
hit:

    sceVu0CopyVector(np, check);
}

static inline void SetCamAngle(CAMERA* c, float dist, short d0, short d1)
{
    c->deg[0] = d0;
    c->deg[1] = d1;
    c->rot[2] = DEG2RAD(d0);
    c->rot[0] = DEG2RAD(d1);
    c->dist = dist;
}

void cameraParamChange(float* view, float* pos)
{
    sceVu0FVECTOR temp;
    float dist;
    float deg0;
    float deg1;

    sceVu0SubVector(temp, view, pos);
    temp[3] = 1.0f;
    dist = sqrtf(sceVu0InnerProduct(temp, temp));


    deg1 = temp[2];
    temp[2] = 0.0f;
    deg0 = sqrtf(sceVu0InnerProduct(temp, temp));
    deg1 = atan2f(deg0, -1.0f * deg1);
    deg0 = atan2f(temp[0], temp[1]);

    SetCamAngle(activeCamPtr, dist, RAD2DEG(deg0), RAD2DEG(deg1) - 0x4000);
}

void cameraShockAbsorber()
{
    int i;
    int p;
    int t;
    int c;
    int mp;
    int d;
    int r;
    short os;
    p = -1;
    t = -1;
    r = -1;






    for (i = 0; i < 8; i++) {
        if (sfList[i].power != -1) {
            if (sfList[i].power > p && sfList[i].time > t) {
                p = sfList[i].power;
                c = sfList[i].cycle;
                d = sfList[i].dirc;
                r = sfList[i].rot;
                mp = i;
            }
        }
    }


    if (p != -1 && vibrateForce < shakePowerTbl[p]) {
        vibrateForce = shakePowerTbl[p];
        vibrateCycle = shakeCycleTbl[c];
        vibrateRotate = r ? mp : -1;
        sceVu0UnitMatrix(vibrateMatrix);
        sceVu0RotMatrixY(vibrateMatrix, vibrateMatrix, DEG2RAD(d));
    }
    static float s_osc_rem = 0.0f, s_rot_rem = 0.0f;

    if (vibrateRotate != -1) {
        sfList[vibrateRotate].dirc += ccScaleShort(4096.0f, &s_rot_rem);
        sceVu0UnitMatrix(vibrateMatrix);
        sceVu0RotMatrixY(vibrateMatrix, vibrateMatrix, DEG2RAD(sfList[vibrateRotate].dirc));
    }


    os = oscillator;
    if (PC_DynamicTimestepActive()) {
        float step = vibrateCycle != 0 ? (65536.0f / (float)vibrateCycle) : 0.0f;
        oscillator = (short)(os + PC_StepFrac(step * PC_DtScale(), &s_osc_rem));
    }
    else {
        oscillator = os + (short)PS2_DIV(0x10000, vibrateCycle); // (by zero with no shake set up)
    }


    ZeroVector(vibrateOffset);
    vibrateOffset[2] = vibrateForce * sinf(DEG2RAD(oscillator));


    if ((os >= 0 && oscillator < 0) || (os < 0 && oscillator >= 0)) {

        vibrateForce *= 0.2f;
    }


    if (vibrateForce < 1.0f) {
        vibrateForce = 0.0f;
        oscillator = 0;
    }
    if (PC_IsFixedTick()) {


        for (i = 0; i < 8; i++) {
            if (sfList[i].time > 0) {
                if (--sfList[i].time <= 0) {
                    sfList[i].time = 0;
                    sfList[i].power = -1;
                }
            }
        }
    }
}

void cameraShake(int power, int cycle, int time, int dirc)
{
    int i;



    for (i = 0; i < 8; i++) {
        if (sfList[i].power != -1) {


            if (power < sfList[i].power && sfList[i].time > time) {
                return;
            }
            if (sfList[i].power <= power && sfList[i].time <= time) {
                goto set;
            }
        }
    }


    for (i = 0; i < 8; i++) {
        if (sfList[i].power == -1) {
            goto set;
        }
    }

    return;

set:
    sfList[i].power = (char)power;
    sfList[i].cycle = (char)cycle;
    sfList[i].time = time;
    switch (dirc) {
    case 1:
        sfList[i].dirc = 0x4000;
        sfList[i].rot = 0;
        break;

    case 0:
        sfList[i].dirc = 0;
        sfList[i].rot = 0;
        break;

    case 2:
        sfList[i].dirc = (rand() << 7) & 0xF800;
        sfList[i].rot = 1;
        break;
    }
}

unsigned char checkCameraShakeRange(float* pos)
{
    sceVu0FVECTOR tv;

    float dist;

    if (ccCheckCameraDeg(pos, 0x3000)) {
        sceVu0SubVector(tv, pos, activeCamPtr->pos);
        dist = sqrtf(sceVu0InnerProduct(tv, tv));
        if (dist < 2000.0f) {
            return 1;
        }
    }
    return 0;
}

float checkCameraDistModValue()
{
    float value;
    value = 0.0f;



    if (!camCtrlType) {
        if (ccSys->pad[0].direct & 8) {
            float pow;
            pow = 30.0f;

            if (ccSys->pad[0].pow[9] > 128) {
                pow += 0.75f * (ccSys->pad[0].pow[9] - 128);
            }
            else if (!ccSys->pad[0].pow[9]) {
                pow += 95.25f;
            }
            value = -pow;
        }

        if (ccSys->pad[0].direct & 2) {
            float pow;
            pow = 30.0f;

            if (ccSys->pad[0].pow[11] > 128) {
                pow += 0.75f * (ccSys->pad[0].pow[11] - 128);
            }
            else if (!ccSys->pad[0].pow[11]) {
                pow += 95.25f;
            }

            value = pow;
        }
    }
    else {
        float powUD;
        powUD = cosf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;


        if (fabs(powUD) > 64.0) {
            if (powUD > 0.0f) {
                powUD -= 32.0f;
            }
            else {
                powUD += 32.0f;
            }

            powUD *= 0.4f;
            if (camRevUD) {
                powUD = -powUD;
            }
            value = powUD;
        }
    }

    return value * PC_DtScale();
}

void cameraSoftReset()
{
    sceVu0FVECTOR t;

    sceVu0CopyVector(t, plw.pw->dirc);
    cameraSoftResetParam(RAD2DEG(t[2]), 0x5E8, camResetDist);
}

void cameraSoftResetParam(short dz, short dx, float dist)
{
    CAMERA* cp;
    float dd;
    float df;


    if (dist == -1.0f) {
        dist = camResetDist;
    }


    if (dist < 280.0f) {
        dist = 280.0f;
    }
    if (dist > 1950.0f) {
        dist = 1950.0f;
    }


    if (camCtrlType) {


        dx = 0x5E8;
    }
    else {

        if (dx < 0x7FFF && dx > 0x1FFF) {
            dx = 0x1FFF;
        }

        df = 1950.0f;
        df = (df - dist) / 1670.0f;
        if (dx < (dd = 896.0f - 896.0f * df)) {
            dx = dd;
        }
    }


    cp = &tcam;
    tcam.rot[2] = DEG2RAD(dz);
    tcam.rot[0] = DEG2RAD(dx);
    tcam.deg[0] = dz;
    tcam.deg[1] = dx;
    tcam.dist = dist;
}

void ccTransPosW2CZW(float* np, float* bp, float dist)
{
    sceVu0FVECTOR tp;

    sceVu0SubVector(tp, bp, activeCamPtr->pos);
    sceVu0Normalize(tp, tp);
    sceVu0ScaleVector(tp, tp, dist);
    sceVu0AddVector(np, tp, activeCamPtr->pos);
    np[3] = 1.0f;
}

// FAKEMATCH
static void DroppedCamPos(float* p)
{
    sceVu0CopyVector(scp, p);
    sceVu0CopyVector(spp, p);
}
