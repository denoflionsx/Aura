// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1094 after 260
#pragma name_counter 1229 after 281
#pragma name_counter 1399 after 408
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/dfcomplete.h"
#include "source/entctrl.h"
#include "source/gamectrl.h"
#include "source/gimmick.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/vector.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/thread.h"

#include "libvu0.h"
#include "math.h"

typedef u128 u_long128;

class ccMcPart {
public:
    /* 0x00 */ unsigned char anmFlag : 1;
    /* 0x04 */ int status;
    /* 0x10 */ sceVu0FMATRIX mat;
    /* 0x50 */ float speed;
    /* 0x54 */ float radCnt;
    /* 0x58 */ signed short mcActCnt;
    /* 0x5A */ unsigned short effAnmPat;
    /* 0x5C */ signed short cnt;
    /* 0x5E */ signed short life;
    /* 0x60 */ float transparency;
    /* 0x64 */ float rnd;
    /* 0x68 */ ccEff* eff;

    ccMcPart()
    {
        status = 0;
    }

    void Start(int type, float (*m)[4], int act)
    {
        status = type;
        anmFlag = 0;
        radCnt = 0.0f;
        cnt = 0;
        effAnmPat = 0;
        transparency = 1.0f;
        sceVu0CopyMatrix(mat, m);
        mcActCnt = act;
        ZERO_VECTOR(eff->pos);
        eff->rotate = 0.0f;
        eff->color = 0x808080;
    }

    void Create(ccStream*& s);
    void Delete()
    {
        delete eff;
    }

    void Move()
    {
        if (status) {
            main();
        }
    }

    void fade();
    void main();
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccMcPart[sizeof(ccMcPart) == 0x70 ? 1 : -1];
#endif

class ccMagicCircle : public ccGimmick {
public:
    /* 0x1E0 */ unsigned char partFlag : 1;
    /* 0x1E4 */ int partTop;
    /* 0x1F0 */ ccMcPart mcpart[128];

    ccMagicCircle(ccEntry* ent);

    void DeletePart()
    {
        int i;

        if (partFlag) {
            for (i = 0; i < 128; i++) {
                mcpart[i].Delete();
            }

            partFlag = 0;
        }
    }

    void InitPart();
    void MovePart()
    {
        int i;

        for (i = 0; i < 128; i++) {
            mcpart[i].Move();
        }
    }

    void DrawCircle();
    void setPart(int ptype, float (*lmat)[4], int num);
    void createPart();
    virtual unsigned char main();
}; /* size 0x39f0 */
#ifndef PC_PORT
typedef char check_size_ccMagicCircle[sizeof(ccMagicCircle) == 0x39f0 ? 1 : -1];
#endif

static void ccDestMagicCircle(ccEntryObj* obj);

void ccMcPart::fade()
{
    unsigned int lcol;
    unsigned int r;
    unsigned int g;
    unsigned int b;
    unsigned int a;

    lcol = eff->color;

    r = lcol & 0xFF;
    g = (lcol >> 8) & 0xFF;
    b = (lcol >> 16) & 0xFF;
    a = (lcol >> 24) & 0xFF;


    if ((cnt & 3) == 0) {
        if (r) {
            r--;
        }
        if (g) {
            g--;
        }
        if (b) {
            b--;
        }
    }

    if (a++ > 0xFF) {
        a = 0xFF;
    }

    lcol = (a << 24) | (b << 16) | (g << 8) | r;

    eff->color = lcol;
}

void ccMcPart::main()
{
    sceVu0FVECTOR lvec;
    sceVu0FVECTOR lpos;
    sceVu0FMATRIX lmat;
    signed short deg;



    ccTransPosFW2LW(eff->pos, eff->pos);

    switch (status) {
    case 1:




        if (cnt == 0) {
            life = 120;



            eff->scaleX = eff->scaleY = 5.0f;


            sceVu0CopyMatrix(lmat, mat);
            lpos[0] = lmat[3][0];
            lpos[1] = lmat[3][1];
            lpos[2] = lmat[3][2];
            lpos[3] = 1.0f;

            sceVu0CopyVector(eff->pos, lpos);


            sceVu0UnitMatrix(lmat);

            sceVu0RotMatrixX(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixY(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixZ(lmat, lmat, DEG2RAD((unsigned short)ccRand()));


            sceVu0CopyMatrix(mat, lmat);


            rnd = ccRandF(0.2f);
            if (rnd < 0.0f) {
                rnd *= -1.0f;
            }
        }
        else {
            deg = RAD2DEG(radCnt);
            deg += 0x346;

            radCnt = DEG2RAD(deg);




            speed = 6.0f * sinf(radCnt);

            ZERO_VECTOR(lvec);
            lvec[0] = speed;

            sceVu0CopyMatrix(lmat, mat);
            sceVu0ApplyMatrix(lvec, lmat, lvec);
            sceVu0AddVector(eff->pos, eff->pos, lvec);



            *(u_long128*)lvec = 0;









            lvec[2] = 6.0f * sinf(DEG2RAD(cnt * 0x567));





            sceVu0AddVector(eff->pos, eff->pos, lvec);


            if (eff->scaleX > 1.0f) {
                eff->scaleX -= 0.04f;
            }
            if (eff->scaleY > 1.0f) {
                eff->scaleY -= 0.04f;
            }
        }


        break;
    case 2:



        if (cnt == 0) {
            life = 10;


            eff->scaleX = eff->scaleY = 5.0f;


            sceVu0CopyMatrix(lmat, mat);
            lpos[0] = lmat[3][0];
            lpos[1] = lmat[3][1];
            lpos[2] = lmat[3][2];
            lpos[3] = 1.0f;


            sceVu0UnitMatrix(lmat);

            sceVu0RotMatrixX(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixY(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixZ(lmat, lmat, DEG2RAD((unsigned short)ccRand()));



            ZERO_VECTOR(lvec);
            lvec[0] = 400.0f - 6.0f * mcActCnt + ccRandF(20.0f);

            sceVu0ApplyMatrix(lvec, lmat, lvec);
            sceVu0AddVector(lpos, lpos, lvec);


            sceVu0CopyVector(eff->pos, lpos);

            sceVu0CopyMatrix(mat, lmat);
        }
        else {

            deg = RAD2DEG(radCnt);



            deg += 0x666;


            radCnt = DEG2RAD(deg);








            speed = 20.0f * (0.9f * sinf(radCnt));

            ZERO_VECTOR(lvec);
            lvec[0] = speed;



            lvec[0] = -speed;


            sceVu0CopyMatrix(lmat, mat);










            speed = 0.072f * cosf(radCnt);



            if (speed > 3.1415927f) {
                speed -= 6.2831855f;
            }
            if (speed < -3.1415927f) {
                speed += 6.2831855f;
            }

            sceVu0RotMatrixX(lmat, lmat, speed);
            sceVu0RotMatrixY(lmat, lmat, speed);
            sceVu0RotMatrixZ(lmat, lmat, speed);


            sceVu0CopyMatrix(mat, lmat);

            sceVu0ApplyMatrix(lvec, lmat, lvec);
            sceVu0AddVector(eff->pos, eff->pos, lvec);


            if (eff->scaleX > 1.0f) {
                eff->scaleX -= 0.28f;
            }
            if (eff->scaleY > 1.0f) {
                eff->scaleY -= 0.28f;
            }
        }


        break;
    case 3:



        if (cnt == 0) {
            life = 30;


            eff->scaleX = eff->scaleY = 5.0f;

            speed = 30.0f;


            sceVu0CopyMatrix(lmat, mat);
            lpos[0] = lmat[3][0];
            lpos[1] = lmat[3][1];
            lpos[2] = lmat[3][2];
            lpos[3] = 1.0f;

            sceVu0CopyVector(eff->pos, lpos);


            sceVu0UnitMatrix(lmat);

            sceVu0RotMatrixX(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixY(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixZ(lmat, lmat, DEG2RAD((unsigned short)ccRand()));

            sceVu0CopyMatrix(mat, lmat);
        }
        else {
            deg = RAD2DEG(radCnt);
            deg += 0x246;

            radCnt = DEG2RAD(deg);

            speed -= sinf(radCnt);



            *(u_long128*)lvec = 0;
            lvec[0] = speed;

            sceVu0CopyMatrix(lmat, mat);
            sceVu0ApplyMatrix(lvec, lmat, lvec);
            sceVu0AddVector(eff->pos, eff->pos, lvec);


            *(u_long128*)lvec = 0;
            lvec[2] = -4.0f;
            sceVu0AddVector(eff->pos, eff->pos, lvec);


            if (eff->scaleX > 2.0f) {
                eff->scaleX -= 0.06f;
            }
            if (eff->scaleY > 2.0f) {
                eff->scaleY -= 0.06f;
            }
        }

        break;
    case 4:




        if (cnt == 0) {
            life = 120;

            eff->scaleX = 5.0f;
            eff->scaleY = 5.0f;

            sceVu0CopyMatrix(lmat, mat);
            lpos[0] = lmat[3][0];
            lpos[1] = lmat[3][1];
            lpos[2] = lmat[3][2];
            lpos[3] = 1.0f;
            sceVu0CopyVector(eff->pos, lpos);

            sceVu0UnitMatrix(lmat);

            sceVu0RotMatrixX(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixY(lmat, lmat, DEG2RAD((unsigned short)ccRand()));
            sceVu0RotMatrixZ(lmat, lmat, DEG2RAD((unsigned short)ccRand()));

            sceVu0CopyMatrix(mat, lmat);
        }
        else {
            deg = RAD2DEG(radCnt);
            deg += 0x2F6;
            radCnt = DEG2RAD(deg);
            speed = 8.0f * sinf(radCnt);

            ZERO_VECTOR(lvec);
            lvec[0] = speed;




            lvec[2] = ccRandF(1.2f);

            sceVu0CopyMatrix(lmat, mat);
            sceVu0ApplyMatrix(lvec, lmat, lvec);






            sceVu0AddVector(eff->pos, eff->pos, lvec);


            if (eff->scaleX > 1.0f) {
                eff->scaleX -= 0.03f;
            }
            if (eff->scaleY > 1.0f) {
                eff->scaleY -= 0.03f;
            }
        }
        break;
    }



    fade();



    if (cnt++ > life) {
        anmFlag = 1;
    }



    effAnmPat++;

    if (effAnmPat >= eff->patNum) {
        effAnmPat = 0;
    }




    if (anmFlag == 1) {
        status = 0;
    }
}

inline void ccMcPart::Create(ccStream*& s)
{
    status = 0;
    eff = new ccEff((ccEffChunk*)s->GetChunkAdrsF("EFF_xmagpat1", 0), 0);
}

void ccMagicCircle::setPart(int ptype, sceVu0FVECTOR* lmat, int num)
{
    ccMcPart* pa;
    int i;
    int j;
    int k;
    for (j = 0; j < num;) {


        for (i = 0; i < 128; i++) {


            k = partTop + i;
            if (k >= 128) {
                k -= 128;
            }


            pa = &mcpart[k];
            if (pa->status == 0) {


                pa->Start(ptype, lmat, actCnt);

                goto next;
            }
        }




        pa = &mcpart[partTop];


        pa->Start(ptype, lmat, actCnt);


        partTop++;
        if (partTop >= 128) {
            partTop -= 128;
        }



    next:
        j++;
    }
}

void ccMagicCircle::createPart()
{
    sceVu0FMATRIX lmat;


    sceVu0UnitMatrix(lmat);
    lmat[3][0] = pos[0];
    lmat[3][1] = pos[1];
    lmat[3][2] = pos[2];
    lmat[3][3] = pos[3];


    switch (actNum) {
    case 0:
        setPart(1, lmat, 3);

        break;

    case 1:
        setPart(2, lmat, (actCnt >> 2) + 1);

        break;



    case 2:
        setPart(4, lmat, 8);
        break;

    case 3:
        if (actCnt < 16) {

            setPart(3, lmat, 2);
        }
        break;
    }
}

ccChar* ccEntryGimCircle(ccEntry* ent)
{

    ccMagicCircle* gw;

    gw = new ccMagicCircle(ent);
    return gw;
}

static void ccDestMagicCircle(ccEntryObj* obj)
{
    ccMagicCircle* gw;

    gw = (ccMagicCircle*)obj;

    gw->DeletePart();
}

// Must stay before the constructor (string order)
void ccMagicCircle::InitPart()
{
    int i;

    for (i = 0; i < 128; i++) {
        mcpart[i].Create(ccsc);
    }

    partFlag = 1;
    partTop = 0;
}

ccMagicCircle::ccMagicCircle(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lposp;



    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);



    sceVu0CopyVector(pos, lep->pos);
    ccTransPosW2P(lposp, lep->pos);
    sceVu0CopyVector(posP, lposp);
    sceVu0CopyVector(dirc, lep->dirc);



    actNum = 0;
    actCnt = 0;


    gimId = lep->id;




    SetBaseParam(ccGetGimmickParam(gimId));



    ccsc = ent->ccsc;

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_xmagcir0", 0));




    clump->SetFogSw(0);


    ccEntryChangeCLUT(ent, clump);


    anm = new ccAnm;
    anm->ApplyClump(clump, ccsc);
    anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmagcir1", 0), 0);



    partFlag = 0;



    destFunc = ccDestMagicCircle;




    deleteCmnd(1);
}

inline void CountCircle(ccSaveData* sd)
{
    sd->circleCount++;
    if (sd->circleCount > 10000) {
        sd->circleCount = 10000;
    }
}

inline void CountFieldComplete(ccSaveData* sd)
{
    ++sd->circleCompleteFieldCount;
    if (sd->circleCompleteFieldCount > 10000) {
        sd->circleCompleteFieldCount = 10000;
    }
}

inline void CountDungeonComplete(ccSaveData* sd)
{
    sd->circleCompleteDungeonCount++;
    if (sd->circleCompleteDungeonCount > 10000) {
        sd->circleCompleteDungeonCount = 10000;
    }
}

inline void ccMagicCircle::DrawCircle()
{
    float rate;
    int i;
    ccMcPart* pa;

    if (PC_DynamicTimestepActive()) {
        anmFlag |= anm->AnimateForward();
    }
    else {
        anmFlag = anm->AnimateForward();
    }
    if (dispSW) {
        dispSW = ccCheckCameraDeg(pos, 0x3000) != 0;
        if (dispSW) {
#pragma stale_hascall(0, 1, 0, 1)
            rate = ccGetCameraTransparency(pos, 0.0f, 0.0f, 7000.0f, 600.0f);
            rate *= setTransparency;
            anm->localtp = rate;
            worldman->SetActiveLayer(3);
            anm->SetMatrix_PosRotZYX(pos, dirc);
            anm->Draw();
            for (i = 0; i < 128; i++) {
                pa = &mcpart[i];
                if (pa->status) {
                    rate *= pa->transparency;
                    if (rate > 1.0f) {
                        rate = 1.0f;
                    }

                    if (rate < 0.0f) {
                        rate = 0.0f;
                    }

                    pa->eff->transparency = rate;
                    pa->eff->Draw(pa->effAnmPat);
                }
            }

            worldman->SetActiveLayer(0);
        }
    }
}

unsigned char ccMagicCircle::main()
{







    if (actNum == 0 && freezeFlag) {

        DeletePart();

        return 0;
    }

    if (!partFlag) {
        InitPart();
    }




    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);
    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        switch (actNum) {
        case 0:
            if (ccCheckTarget(plw.pw) && plDist <= 3000.0f) {
                ccSeOn3D(0xD8, pos);
                ccSeOn3D(0xD9, pos);
                actNum = 1;
                actCnt = 0;
            }
            break;
        case 1:
            if (actCnt++ > 30) {
                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xmagcir2", 0), 0);
                anmFlag = 0;
                actNum = 2;
                actCnt = 0;
                destFlag = 1;
            }
            break;
        case 2:
            if (actCnt++ > 20) {
                ccSeOn3D(0xD7, pos);
                g_entCtrl->entryCircleObject(this);
                actNum = 3;
                actCnt = 0;
            }
            break;
        case 3:
            actCnt++;
            if (anmFlag) {
                anmFlag = 0;
                actNum = 4;
                actCnt = 0;
            }
            break;
        case 4:
            if (actCnt++ > 64) {
                if (entParam.entRoot) {
                    CountCircle(saveData);
                    if (g_entCtrl->mcNum == 1) {
                        ccStartThread(ccThDfComp, 0x21, 0x1000);
                        switch (game->GetArea()) {
                        case 1:
                            CountFieldComplete(saveData);
                            break;
                        case 2:
                            if (worldman->GetFieldType() == 4 && game->dungeon == 0) {
                                CountFieldComplete(saveData);
                            }
                            else {
                                CountDungeonComplete(saveData);
                            }
                            break;
                        }
                    }
                }

                return 1;
            }
            break;
        }

        createPart();
        MovePart();
    }
    if (actNum != 0 || plDist < 7000.0f) {
        DrawCircle();
    }


    return 0;
}
