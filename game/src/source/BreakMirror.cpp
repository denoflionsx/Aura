// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1037 after 64
#pragma name_counter 1124 after 149
#include "math.h"
#include "portability.h"
#include "stdlib.h"
#include "source/BreakMirror.h"
#include "source/boss02.h"
#include "source/calc.h"
#include "source/hit.h"
#include "source/bosscam.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "source/vector.h"

// Unused; retail's link dropped them
ccParticleGeneratorParam MirrorGenerator;
ccParticleForceFieldParam MirrorForceField[1];

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

void BreakMirror::MainMirror()
{

    if (f == 0) {
        SetData();
    }


    if (f == 1) {
        Mbreak();
    }



    if (f == 2) {
        EndData();
    }
}

void BreakMirror::SetStream(ccStream* Setccs, int ID)
{
    int n;
    int i;
    n = 0;

    ccsc = Setccs;

    switch (ID) {
    case 0:
        CluName[0] = "CMP_ex21ef01";
        CluName[1] = "CMP_ex21ef02";
        CluName[2] = "CMP_ex21ef03";
        CluName[3] = "CMP_ex21ef04";
        CluName[4] = "CMP_ex21ef05";
        break;
    case 1:

        CluName[0] = "CMP_ex21ef11";
        CluName[1] = "CMP_ex21ef12";
        CluName[2] = "CMP_ex21ef13";
        CluName[3] = "CMP_ex21ef14";
        CluName[4] = "CMP_ex21ef15";
        break;
    case 2:

        CluName[0] = "CMP_ex21ef21";
        CluName[1] = "CMP_ex21ef22";
        CluName[2] = "CMP_ex21ef23";
        CluName[3] = "CMP_ex21ef24";
        CluName[4] = "CMP_ex21ef25";
        break;
    }



    for (i = 0; i < 60; i++) {
        if (n > 4) {
            n = 0;
        }
        Mirclump[i] = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF(CluName[n], 0));

        n++;
    }
}

BreakMirror::BreakMirror()
{
    int i;

    for (i = 0; i < 60; i++) {
        Mirclump[i] = 0;
    }



    g = 9.8f;

    dt = 0.6f;


    AX = 0.0f;
    AZ = -g;


    bound = 0.8f;

    f = 0;
}

BreakMirror::~BreakMirror()
{
    int i;
    for (i = 0; i < 60; i++) {
        if (Mirclump[i]) {
            delete Mirclump[i];
        }
    }
}

void BreakMirror::SetData()
{
    float subT;
    SetPointFlg = 1;
    int i;





    for (i = 0; i < 60; i++) {
        ZERO_VECTOR(m_pos[i]);
        ZERO_VECTOR(m_rot[i]);
    }


    float SubV0;
    for (i = 0; i < 60; i++) {

        SubV0 = ccRand() % 6 * 10;
        SubV0 = abs((int)SubV0);
        V0[i] = 80.0f + SubV0;
    }



    for (i = 0; i < 60; i++) {
        spin[i][0] = ccRandF(0.4f);
        spin[i][1] = ccRandF(0.6f);
        spin[i][2] = ccRandF(0.5f);
    }



    for (i = 0; i < 60; i++) {
        subT = rand() % 1 * 10;
        subT += 55.0f;
        theta[i] = 3.1415927f * subT / 180.0f;
    }


    for (i = 0; i < 60; i++) {

        Zrot[i] = ccRandF(3.14f);
    }

    for (i = 0; i < 60; i++) {
        VX[i] = V0[i] * cos(theta[i]);
        VZ[i] = V0[i] * sin(theta[i]);
    }


    for (i = 0; i < 60; i++) {
        Z[i] = X[i] = 0.0f;
    }









    f = 1;
}

void BreakMirror::Mbreak()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR tes;
    sceVu0FMATRIX Mat;



    sceVu0UnitMatrix(Mat);
    ZERO_VECTOR(pos);
    ZERO_VECTOR(tes);

    unsigned char Flg[60] = { 0 };
    unsigned char check;
    int i;
    float hi;

    if (SetPointFlg) {
        SlaveMaster->GetPosRot(&Nut_Pos, &Nut_Rot);
        SetPointFlg = 0;
    }

    for (i = 0; i < 60; i++) {

        ZERO_VECTOR(m_pos[i]);





        VX[i] = VX[i] + AX * dt;
        VZ[i] = VZ[i] + AZ * dt;

        X[i] += VX[i] * dt;
        Z[i] += VZ[i] * dt;


        m_pos[i][0] = X[i];
        m_pos[i][1] = 0.0f;
        m_pos[i][2] = Z[i];



        m_rot[i][0] += spin[i][0];

        m_rot[i][2] += spin[i][2];


        if (m_rot[i][0] > 3.1415927f) {
            m_rot[i][0] -= 6.2831855f;
        }
        if (m_rot[i][1] > 3.1415927f) {
            m_rot[i][1] -= 6.2831855f;
        }
        if (m_rot[i][2] > 3.1415927f) {
            m_rot[i][2] -= 6.2831855f;
        }

        if (m_rot[i][0] < -3.1415927f) {
            m_rot[i][0] += 6.2831855f;
        }
        if (m_rot[i][1] < -3.1415927f) {
            m_rot[i][1] += 6.2831855f;
        }
        if (m_rot[i][2] < -3.1415927f) {
            m_rot[i][2] += 6.2831855f;
        }







        sceVu0RotMatrixZ(Mat, Mat, -1.5707964f);

        sceVu0RotMatrixZ(Mat, Mat, Zrot[i]);

        sceVu0ApplyMatrix(tes, Mat, m_pos[i]);



        sceVu0AddVector(tes, tes, Nut_Pos);





        if (tes[2] < 5.0f && VZ[i] < 0.0f) {

            hi = ccLandHitCheck(tes, 0x20000000);

            if (tes[2] < hi) {


                VX[i] = 0.7 * VX[i];
                VZ[i] = -bound * VZ[i];
                tes[2] = hi;
            }
        }



        Mirclump[i]->SetMatrix_PosRotZYX(tes, m_rot[i]);


        if ((unsigned char)(20.0f > VX[i]) | (unsigned char)(tes[2] < -300.0f)) {
            Flg[i] = 0;
        }
        else {
            Flg[i] = 1;
        }

        pcDrawn[i] = Flg[i];
        if (Flg[i] == 1) {
            SlaveMaster->DrawPartsClump(Mirclump[i]);
        }
    }

    for (i = 0; i < 60; i++) {
        check = Flg[i];
        if (check) {
            check = 0;
            break;
        } // FAKEMATCH
        if (i == 59 && check == 0) {
            f = 2;
        }
    }
}

void BreakMirror::EndData()
{
    int i;

    SetData();
    f = 2;

    for (i = 0; i < 60; i++) {
        delete Mirclump[i];
        Mirclump[i] = 0;
    }
}

// Redraws the shards between ticks, as the last tick left them.
void BreakMirror::PcRedraw()
{
    if (f != 1) {
        return;
    }

    for (int i = 0; i < 60; i++) {
        if (pcDrawn[i] && Mirclump[i]) {
            SlaveMaster->DrawPartsClump(Mirclump[i]);
        }
    }
}

unsigned char BreakMirror::CheckAnmEnd()
{
    if (f == 2) {
        f = 0;
        return 1;
    }

    return 0;
}
