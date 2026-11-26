// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 819 after 147
#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/player.h"
#include "source/vector.h"
#include "system/system.h"

void ccBossCam::CamMain()
{
    sceVu0FVECTOR tempPos;
    sceVu0FVECTOR TtempPos;
    sceVu0FVECTOR rot;
    sceVu0FVECTOR Temprot;
    sceVu0FVECTOR n;
    sceVu0FMATRIX Mat;
    float TempXrot;
    float TempZrot;
    float Renp;
    float ren;
    sceVu0FVECTOR Qpos;
    sceVu0FVECTOR Qview;
    if (lock != 1) {









        ZERO_VECTOR(rot);
        ZERO_VECTOR(Temprot);
        ZERO_VECTOR(tempPos);
        ZERO_VECTOR(TtempPos);

        sceVu0UnitMatrix(Mat);
        sceVu0CopyVector(CamView, *PView);


        SetTransfer();
        GetPosViewDirc(n);
        sceVu0CopyVector(Temprot, n);




        sceVu0RotMatrixZ(Mat, Mat, ZrotCont);
        sceVu0ApplyMatrix(CamRot, Mat, CamRot);
        sceVu0UnitMatrix(Mat);












        memDircZ = RAD2DEG(Temprot[2]);
        deg = RAD2DEG(CamRot[2]);




        CamRot[2] = CamZRotDeg2Dad(memDircZ, deg);

        sceVu0RotMatrixZ(Mat, Mat, CamRot[2]);




        if (ResetFlg == 0 || ResetFlg == 1 || ResetFlg == 2 || ResetFlg == 4 || ResetFlg == 3) {




            Renp = 0.0f;
            ren = transfer[1] + MaxRenge - MoveTransfer[1];
            if (ren >= 0.0f) {
                Renp = ren / MaxRenge;
            }


            if (Renp <= 0.0f) {
                Renp = 0.0f;
            }

            if (RenXrotFlg == 0) {
                TempXrot = Xrot;
            }
            else {
                TempXrot = Xrot * (BasisRot + Renp * LimitRot);
            }




            TempZrot = ZrotCont;













            sceVu0UnitMatrix(Mat);
            sceVu0RotMatrixZ(Mat, Mat, CamRot[2]);



            sceVu0RotMatrixZ(Mat, Mat, TempZrot);
            sceVu0ApplyMatrix(tempPos, Mat, MoveTransfer);
            sceVu0AddVector(CamPos, CamPos, tempPos);

            ZERO_VECTOR(TtempPos);


            TtempPos[1] = -1000.0f;
            sceVu0UnitMatrix(Mat);
            sceVu0RotMatrixX(Mat, Mat, TempXrot);
            sceVu0RotMatrixZ(Mat, Mat, CamRot[2]);
            sceVu0RotMatrixZ(Mat, Mat, TempZrot);
            sceVu0ApplyMatrix(TtempPos, Mat, TtempPos);
        }
        else {


            TtempPos[1] = -1000.0f;





            sceVu0ApplyMatrix(tempPos, Mat, MoveTransfer);
            sceVu0AddVector(CamPos, CamPos, tempPos);


            sceVu0ApplyMatrix(TtempPos, Mat, TtempPos);
        }



        sceVu0AddVector(CamView, CamPos, TtempPos);
    }

    // A quake is asked for on ticks (a boss's Think): its offset is held until the next tick, and shown at least once.
    if (QuakeFlg && pcQuakeShown && pcQuakeTick != PC_FixedTickCount()) {
        QuakeFlg = 0;
    }

    if (QuakeFlg) {

        sceVu0AddVector(Qpos, CamPos, Quakevector);
        sceVu0AddVector(Qview, CamView, Quakevector);
        cameraSetPos(Qpos, 2);
        cameraSetView(Qview, 2);
    }
    else {
        cameraSetPos(CamPos, 2);
        cameraSetView(CamView, 2);
    }

    if (QuakeFlg && PC_DynamicTimestepActive()) {
        pcQuakeShown = 1;
        return;
    }

    ZERO_VECTOR(Quakevector);
    QuakeFlg = 0;
}

void ccBossCam::QuakeCam(float* vec)
{
    Quakevector[0] = ccRandF(vec[0]);
    Quakevector[1] = ccRandF(vec[1]);
    Quakevector[2] = ccRandF(vec[2]);
    QuakeFlg = 1;
    pcQuakeTick = PC_FixedTickCount();
    pcQuakeShown = 0;
}

void ccBossCam::SetRotXLimit(float rot)
{
    BasisRot = rot;
    LimitRot = 1.0f - rot;
}

void ccBossCam::GetPosViewDirc(float* SetRot)
{
    sceVu0FVECTOR PosP;
    sceVu0FVECTOR TPosP;
    sceVu0FVECTOR Rot;
    ZERO_VECTOR(PosP);
    ZERO_VECTOR(TPosP);
    ZERO_VECTOR(Rot);




    sceVu0CopyVector(CamPos, tempChar->pos);
















    Rot[2] = ccGetDirc(CamPos, *PView);


    sceVu0CopyVector(SetRot, Rot);
}

void ccBossCam::SetMode(int mode, float SetRenge, float* SetHi, ccChar* tmpchar)
{

    ResetFlg = mode;
    Range = SetRenge;
    if (SetHi) {
        HiRange = SetHi[2];
    }
    switch (mode) {
    case 0:
    case 1:
    case 2:
        break;








    case 3:
        ExLock |= 0x10;

        break;

    case 4:
        ExLock &= 1;
        break;


    case 5:
        ExLock |= 1;

        lock = 1;
        sceVu0CopyVector(TempCamView, CamView);
        sceVu0CopyVector(TempCamPos, CamPos);
        sceVu0CopyVector(TempCamRot, CamRot);
        break;


    case 6:
        ExLock &= 0x10;


        lock = 0;
        sceVu0CopyVector(CamView, TempCamView);
        sceVu0CopyVector(CamPos, TempCamPos);

        cameraSetPos(CamPos, 2);
        cameraSetView(CamView, 2);
        ResetFlg = 0;

        break;


    case 7:
        tempChar = tmpchar;
        break;

    case 8:
        ResetFlg = 0;
        tempChar = plw.pw;
        break;

    case 9:
        tempChar = tmpchar;
        break;

    case 10:
        ResetFlg = 0;
        tempChar = plw.pw;
        break;
    }
}

void ccBossCam::SetFreeCamPosView(float* pos, float* view)
{
    if (ResetFlg == 5) {
        sceVu0CopyVector(CamView, view);
        sceVu0CopyVector(CamPos, pos);
    }
}

void ccBossCam::Pad_Control()
{
    char ExLockFlg;
    int PadMoveFlg;
    float DircR;
    float pow;
    PadMoveFlg = -1;
    ExLockFlg = (char)((ExLock >> 4) | (ExLock & 1));
    ExLockFlg = ExLockFlg ^ 1;

    DircR = ccSys->pad[0].dircR;

    CameraType = checkCameraCtrlType();

    switch (CameraType) {
    case 1:
    case 0:



        if (ExLockFlg) {


            if (ccSys->pad[0].powR > 1) {

                if (DircR > 2.3561945f) {
                    PadMoveFlg = 0;
                }
                else if (DircR < -2.3561945f) {
                    PadMoveFlg = 0;
                }
                if (DircR < 0.7853982f && DircR > -0.7853982f) {
                    PadMoveFlg = 1;
                }

                switch (PadMoveFlg) {
                case 1:
                    MoveTransfer[1] += checkCameraDistModValue();
                    if (transfer[1] + MaxRenge < MoveTransfer[1]) {
                        MoveTransfer[1] = transfer[1] + MaxRenge;
                    }
                    break;
                case 0:
                    MoveTransfer[1] += checkCameraDistModValue();
                    if (transfer[1] > MoveTransfer[1]) {
                        MoveTransfer[1] = transfer[1];
                    }
                    break;
                }
            }
            if (ccSys->pad[0].direct & 2) {
                ResetFlg = 1;
            }
            else if (ccSys->pad[0].direct & 1) {
                ResetFlg = 2;
            }

            if (ZrotControlFlg) {

                pow = 0.015f;
                {
                    float powUD;
                    float dt = PC_DtScale();

                    powUD = ccSys->pad[0].powR * sinf(ccSys->pad[0].dircR);

                    if (fabs(powUD) > 1.0) {
                        powUD *= 0.00023f * dt;
                        if (CameraType == 0) {
                            ZrotCont += powUD;
                        }
                        else {
                            ZrotCont -= powUD;
                        }
                    }


                    else if (ccSys->pad[0].direct & 4) {

                        if (ccSys->pad[0].pow[8] > 0x9B) {
                            pow += 0.0008f * (ccSys->pad[0].pow[8] - 0x9B);
                        }
                        else if (ccSys->pad[0].pow[8] == 0) {

                            pow += 0.08f;
                        }

                        pow *= dt;
                        if (CameraType == 0) {
                            ZrotCont += pow;
                        }
                        else {
                            ZrotCont -= pow;
                        }
                    }
                    else if (ccSys->pad[0].direct & 8) {

                        if (ccSys->pad[0].pow[9] > 0x9B) {
                            pow += 0.0008f * (ccSys->pad[0].pow[9] - 0x9B);
                        }
                        else if (ccSys->pad[0].pow[9] == 0) {

                            pow += 0.08f;
                        }

                        pow *= dt;
                        if (CameraType == 0) {
                            ZrotCont -= pow;
                        }
                        else {
                            ZrotCont += pow;
                        }
                    }
                }

                if (ZrotCont > 0.5f) {
                    ZrotCont = 0.5f;
                }
                if (ZrotCont < -0.5f) {
                    ZrotCont = -0.5f;
                }
            }
        }

        break;
    case 3:
    case 2:


        if (ExLockFlg) {
            if (ccSys->pad[0].direct & 2) {
                MoveTransfer[1] += checkCameraDistModValue();
                if (transfer[1] + MaxRenge < MoveTransfer[1]) {
                    MoveTransfer[1] = transfer[1] + MaxRenge;
                }
            }

            if (ccSys->pad[0].direct & 8) {
                MoveTransfer[1] += checkCameraDistModValue();
                if (transfer[1] > MoveTransfer[1]) {
                    MoveTransfer[1] = transfer[1];
                }
            }

            if (ccSys->pad[0].direct & 4) {
                ResetFlg = 1;
            }

            if (ccSys->pad[0].direct & 1) {
                ResetFlg = 2;
            }

            if (ZrotControlFlg) {
                {
                    float powUD;
                    powUD = ccSys->pad[0].powR * sinf(ccSys->pad[0].dircR);


                    if (fabs(powUD) > 1.0) {
                        powUD *= 0.00023f * PC_DtScale();
                        if (CameraType == 2) {
                            ZrotCont += powUD;
                        }
                        else {
                            ZrotCont -= powUD;
                        }
                    }
                }
                if (ZrotCont > 0.5f) {
                    ZrotCont = 0.5f;
                }
                if (ZrotCont < -0.5f) {
                    ZrotCont = -0.5f;
                }
            }
        }
        break;
    }
}

void ccBossCam::SetTransfer()
{
    float Len;
    float HiLen;
    int tr;
    sceVu0FVECTOR temp;
    int TempRan;
    const float damp = PC_DampFactor(0.25f, PC_DtScale());

    switch (ResetFlg) {
    case 0:


        Pad_Control();
        break;
    case 1:


        HiLen = MoveTransfer[1] - transfer[1];
        MoveTransfer[1] -= (MoveTransfer[1] - transfer[1]) * damp;
        if (HiLen < 8.0f) {
            MoveTransfer[1] = transfer[1];
            ResetFlg = 0;
        }


        break;
    case 2:



        HiLen = transfer[1] + MaxRenge - MoveTransfer[1];
        MoveTransfer[1] += (transfer[1] + MaxRenge - MoveTransfer[1]) * damp;
        if (HiLen < 8.0f) {
            MoveTransfer[1] = transfer[1] + MaxRenge;
            ResetFlg = 0;
        }

        break;
    case 4:
    case 3:






        if (ExFlg == 0) {


            if (ResetFlg == 3) {
                sceVu0SubVector(temp, CamPos, CamView);

                TempRan = fabs(temp[1]);
                tr = fabs(TempRan - Range);

                if (fabs(CamPos[1]) < Range) {
                    Range = MoveTransfer[1] + tr;
                }
                else {
                    Range = MoveTransfer[1] - tr;
                }
                ExTransfer = MoveTransfer[1];
            }
            else {

                if (ExTransfer) {
                    Range = ExTransfer;
                }
                ExTransfer = 0.0f;
            }

            ExFlg = 1;
        }





        else if (MoveTransfer[1] > Range) {


            Len = MoveTransfer[1] - Range;
            MoveTransfer[1] -= (MoveTransfer[1] - Range) * damp;
            if (Len < 8.0f) {

                MoveTransfer[1] = Range;
                ResetFlg = 0;
                ExFlg = 0;
            }
        }
        else {


            Len = Range - MoveTransfer[1];
            MoveTransfer[1] += (Range - MoveTransfer[1]) * damp;
            if (Len < 8.0f) {

                MoveTransfer[1] = Range;
                ResetFlg = 0;
                ExFlg = 0;
            }
        }
        break;
    }
}

int ccBossCam::CheckMoveCamera()
{
    int FLG;
    signed short cou;

    FLG = 0xFFFF;


    cou = count;

    FLG &= count;
    return FLG;
}

ccBossCam::ccBossCam(float* pos, sceVu0FVECTOR* view)
{
    sceVu0FVECTOR tempPos;
    sceVu0FMATRIX Mat;

    ZERO_VECTOR(tempPos);
    sceVu0UnitMatrix(Mat);


    count = 0;
    lock = 0;
    ResetFlg = 0;
    Pushcount = 0;
    ExFlg = 0;
    ExLock = 0;
    Xrot = 0.0f;
    RemitRotMax = 0x500;
    RemitRot = 0x500;
    MaxRenge = 1000.0f;
    ExTransfer = 0.0f;
    QuakeFlg = 0;
    pcQuakeTick = 0;
    pcQuakeShown = 0;
    InitLock = 1;
    tempChar = plw.pw;
    RenXrotFlg = 1;
    ZrotCont = 0.0f;
    CameraType = 0;
    BasisRot = 0.0f;
    LimitRot = 1.0f;
    ZERO_VECTOR(Quakevector);

    ZrotControlFlg = 0;




    PView = view;


    ZERO_VECTOR(MoveTransfer);
    sceVu0CopyVector(transfer, pos);
    sceVu0CopyVector(MoveTransfer, transfer);
    changeCamera(2);
    activeCamPtr->type = 3;

    ZERO_VECTOR(CamRot);
    sceVu0CopyVector(CamPos, tempChar->pos);



    sceVu0RotMatrixZ(Mat, Mat, CamRot[2]);

    sceVu0ApplyMatrix(tempPos, Mat, transfer);
    sceVu0AddVector(CamPos, CamPos, tempPos);


    GetPosViewDirc(RotZ);



    switch (checkCameraCtrlType()) {


    case 0:
    case 1:
        CameraType = 0;
        break;


    case 2:
    case 3:
        CameraType = 1;
        break;
    }
}

float ccBossCam::CamZRotDeg2Dad(short memDircZ, short deg)
{
    float rot;
    short dv;
    short Checkdv;

    dv = memDircZ - deg;






    Checkdv = abs(dv);


    if (InitLock == 0) {
        if (Checkdv > RemitRotMax) {
            if (dv > 0) {
                dv = RemitRotMax;
            }
            else {
                dv = -RemitRotMax;
            }
            count += PC_IsFixedTick();
        }
    }


    if (count > 20) {
        dv = dv * 2;
    }


    if (Checkdv < 0x80 && Checkdv > 0x70) {
        if (dv > 0) {
            dv = 0x80;
        }
        else {
            dv = -0x80;
        }
        count = 2;
    }



    if (Checkdv < 0x70) {
        dv = 0;
        count = 0;
    }




    if (!InitLock && dv) {
        ccDampShort(deg, dv, PC_DampFactor(0.25f, PC_DtScale()));
    }
    else {
        deg = memDircZ;
        InitLock = 0;
    }


    if (abs(memDircZ - deg) <= 0x80) {
        deg = memDircZ;
        count = 0;
        RemitRotMax = RemitRot;
    }

    rot = DEG2RAD(deg);
    return rot;
}

ccBossCam::~ccBossCam()
{
    changeCamera(1);
}
