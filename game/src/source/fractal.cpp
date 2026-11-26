// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1453 after 542
#include "source/fractal.h"

#include "source/calc.h"
#include "source/camera.h"
#include "source/player.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"

#include "math.h"
#include "string.h"

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

void NSPLINE::PreCalc()
{
    int i;
    int step;
    float* localVal;
    float r0;
    float r1;
    float r2;
    float r3;
    step = size / (keyNum - 1);
    localVal = new float[keyNum + 2];

    nowFrame = 0;
    nowKey = 0;

    for (i = 0; i < keyNum; i++) {
        localVal[i] = path[i].val;
    }
    localVal[keyNum] = path[keyNum - 1].val;
    localVal[keyNum + 1] = path[keyNum - 1].val;

    for (i = 0; i < keyNum; i++) {
        path[i].frameno = step * i;
        if (i == 0) {
            path[i].frameno = 0;
        }
        if (i == keyNum - 1) {
            path[i].frameno = size;
        }
    }

    for (i = 0; i < keyNum; i++) {


        if (i < keyNum - 1) {
            path[i].framespan = path[i + 1].frameno - path[i].frameno;
        }
        else {

            path[i].framespan = 10.0f;
        }
    }


    for (i = 0; i < keyNum; i++) {

        r0 = localVal[i];
        r1 = localVal[i + 1];
        if (i == 0) {
            r2 = localVal[i + 1] - localVal[i];
        }
        else {
            r2 = (path[i].framespan * (localVal[i] - localVal[i - 1]) + path[i - 1].framespan * (localVal[i + 1] - localVal[i]))
                / (path[i - 1].framespan + path[i].framespan);
        }
        if (i == keyNum - 1) {
            r3 = localVal[i + 2] - localVal[i + 1];
        }
        else {
            r3 = (path[i].framespan * (localVal[i + 2] - localVal[i + 1]) + path[i + 1].framespan * (localVal[i + 1] - localVal[i]))
                / (path[i].framespan + path[i + 1].framespan);
        }

        path[i].a = 2.0f * r0 - 2.0f * r1 + r2 + r3;
        path[i].b = -3.0f * r0 + 3.0f * r1 - 2.0f * r2 - r3;
        path[i].c = r2;
        path[i].d = r0;
    }

    delete[] localVal;
}

FIREFLY::FIREFLY()
{
    int i;

    t = 0.0f;

    flag = 0;

    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;

    anum = fieldrand(100);

    eff = 0;

    for (i = 0; i < 3; spark[i++] = 0) {
    }
    for (i = 0; i < 16; blur[i++] = 0) {
        pcBlurPat[i] = 0xFF; // not rolled yet
    }
    sparkNum = 0;

    blurNum = 0;

    hack = 0;

    step = 1;
    sleep = 1;

    blurMax = 8;
}

FIREFLY::~FIREFLY()
{
    int i;

    delete eff;
    for (i = 0; i < 3; i++) {
        delete spark[i];
    }
    for (i = 0; i < 16; i++) {
        delete blur[i];
    }
    delete pathX1;
    delete pathY1;
    delete pathZ1;
}

void FIREFLY::SetBasePosition(float* p)
{
    sceVu0CopyVector(base, p);
    base[2] += fieldrand(200) + 100;

    sceVu0CopyVector(oldPos, base);
}

void FIREFLY::Init(ccStream* c, char* name, char* name2, int l)
{
    int i;
    float scale;
    scale = 0.6f;

    ccs = c;

    eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF(name, 0), 1);
    eff->SetPrim(eff->GetPrim() & ~(ulong)0x20);
    for (i = 0; i < 16; i++) {
        blur[i] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF(name2, 0), 1);
        blur[i]->scaleX = scale;
        blur[i]->scaleY = scale;
        blur[i]->SetPrim(blur[i]->GetPrim() & ~0x20);
        scale -= 0.04f;
    }



    pathX1 = new NSPLINE;
    pathX1->SetKeyNum(5);
    pathX1->SetSize(l);

    if (fieldrand(100) > 50) {
        pathX1->SetKey(0, 0.0f);
        pathX1->SetKey(1, 600.0f);
        pathX1->SetKey(2, 1200.0f);
        pathX1->SetKey(3, 600.0f);
        pathX1->SetKey(4, 0.0f);
    }
    else {
        pathX1->SetKey(0, 1200.0f);
        pathX1->SetKey(1, 600.0f);
        pathX1->SetKey(2, 0.0f);
        pathX1->SetKey(3, 600.0f);
        pathX1->SetKey(4, 1200.0f);
    }


    pathY1 = new NSPLINE;
    pathY1->SetSize(l);
    for (i = 0; i < pathY1->keyNum; i++) {
        pathY1->SetKey(i, fieldrand(1200));
    }

    pathZ1 = new NSPLINE;
    pathZ1->SetSize(l);
    for (i = 0; i < pathZ1->keyNum; i++) {
        pathZ1->SetKey(i, fieldrand(350));
    }

    pathY1->SetKey(pathY1->keyNum - 1, pathY1->path[0].val);
    pathZ1->SetKey(pathZ1->keyNum - 1, pathZ1->path[0].val);

    pathX1->PreCalc();
    pathY1->PreCalc();
    pathZ1->PreCalc();
}

void FIREFLY::Init(ccStream* c, int l)
{
    int i;
    float scale;
    float tp; // Unused
    scale = 0.6f;
    tp = 1.0f;

    hack = 1;

    ccs = c;

    eff = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfzdigi0", 0), 1);
    eff->SetPrim(eff->GetPrim() & ~(ulong)0x20);

    eff->scaleX = 2.4f;
    eff->scaleY = 2.4f;

    sleep = 6;

    for (i = 0; i < 16; i++) {
        blur[i] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF("EFF_sfzdigi1", 0), 1);
        blur[i]->scaleX = 2.4f;
        blur[i]->scaleY = 2.4f;
        blur[i]->SetPrim(blur[i]->GetPrim() & ~0x20);

        tp -= 0.04f;
    }



    pathX1 = new NSPLINE;
    pathX1->SetKeyNum(5);
    pathX1->SetSize(l);

    if (fieldrand(100) > 50) {
        pathX1->SetKey(0, 0.0f);
        pathX1->SetKey(1, 600.0f);
        pathX1->SetKey(2, 1200.0f);
        pathX1->SetKey(3, 600.0f);
        pathX1->SetKey(4, 0.0f);
    }
    else {
        pathX1->SetKey(0, 1200.0f);
        pathX1->SetKey(1, 600.0f);
        pathX1->SetKey(2, 0.0f);
        pathX1->SetKey(3, 600.0f);
        pathX1->SetKey(4, 1200.0f);
    }


    pathY1 = new NSPLINE;
    pathY1->SetSize(l);
    for (i = 0; i < pathY1->keyNum; i++) {
        tp = fieldrand(1200);
        pathY1->SetKey(i, tp);
    }

    pathZ1 = new NSPLINE;
    pathZ1->SetSize(l);
    for (i = 0; i < pathZ1->keyNum; i++) {
        tp = fieldrand(350);
        pathZ1->SetKey(i, tp);
    }

    pathY1->SetKey(pathY1->keyNum - 1, pathY1->path[0].val);
    pathZ1->SetKey(pathZ1->keyNum - 1, pathZ1->path[0].val);

    pathX1->PreCalc();
    pathY1->PreCalc();
    pathZ1->PreCalc();

    alpha = 0;
    dirc = 0;

    step = 6;

    blurMax = 16;
}

void FIREFLY::Move()
{
    int i;
    int j;
    int r;
    float l;
    float x;
    float y;
    sceVu0FVECTOR lp;
    sceVu0FVECTOR vec;

    if (!PC_IsFixedTick()) { // called with every Draw; a step is a tick's
        return;
    }

    if (t < 1.0f) {
        t += 0.1f;
    }











    pos[0] = base[0] + pathX1->GetValue(1.0f);
    pos[1] = base[1] + pathY1->GetValue(1.0f);
    pos[2] = base[2] + pathZ1->GetValue(1.0f);


    sleep--;
    if (sleep == 0) {
        for (i = blurMax - 1; i > 0; i--) {
            sceVu0CopyVector(blurPos[i], blurPos[i - 1]);
        }
        sceVu0CopyVector(blurPos[0], oldPos);
        if (blurNum < blurMax) {
            blurNum++;
        }
        sleep = step;
    }

    sceVu0SubVector(vec, oldPos, pos);
    sceVu0CopyVector(oldPos, pos);

    anum++;
    if (anum >= 100) {
        anum = 0;
    }
    ccTransPosW2P(lp, pos);

    x = lp[0] * lp[0];
    y = lp[1] * lp[1];
    l = sqrt(x + y);

    if (l > 3000.0f) {
        t = 0.0f;
        base[0] = fieldrand(5000);
        base[1] = fieldrand(5000);
        base[0] -= 2500.0f;
        base[1] -= 2500.0f;

        ccTransPosP2W(base, base);

        if (worldman->GetFieldType() != 4) {
            base[2] = worldman->GetHeight(base[0], base[1]);
        }
        else {
            base[2] = 0.0f;
        }
    }

    if (hack == 0) {
        if (sparkNum < 3) {

            if (fieldrand(100) > 80) {
                for (i = 0; i < 3; i++) {
                    if (!spark[i]) {
                        break;
                    }
                }

                sparkNum++;
                spark[i] = new FIREFLY2;

                if (fieldrand(100) > 40) {
                    sceVu0Normalize(vec, vec);
                    r = fieldrand(100);
                    l = (float)r / 100.0f;
                    l -= 0.5f;
                    vec[0] += l;
                    r = fieldrand(100);
                    l = (float)r / 100.0f;
                    l -= 0.5f;
                    vec[1] += l;
                    r = fieldrand(100);
                    l = (float)r / 100.0f;
                    l -= 0.5f;
                    vec[2] += l;
                    if (worldman->GetFieldType() == 9) {
                        spark[i]->Init(ccs, "EFF_sfzfir1", pos, vec);
                    }
                    else {
                        spark[i]->Init(ccs, "EFF_sfpfir_1", pos, vec);
                    }
                    spark[i]->speed = 1.5f;
                    spark[i]->eff[0]->scaleX = 0.5f;
                    spark[i]->eff[0]->scaleY = 0.5f;
                }
                else {
                    for (j = 0; j < 3; j++) {
                        r = fieldrand(200);
                        l = (float)r / 100.0f;
                        l -= 1.0f;
                        vec[j] = l;
                    }
                    if (worldman->GetFieldType() == 9) {
                        spark[i]->Init(ccs, "EFF_sfzfir1", pos, vec, fieldrand(5) + 15);
                    }
                    else {
                        spark[i]->Init(ccs, "EFF_sfpfir_1", pos, vec, fieldrand(5) + 15);
                    }
                    spark[i]->speed = 5.0f;
                    spark[i]->eff[0]->scaleX = 0.7f;
                    spark[i]->eff[0]->scaleY = 0.7f;
                }
            }
        }


        if (sparkNum) {
            for (i = 0; i < 3; i++) {
                if (spark[i]) {

                    spark[i]->Move();
                    if (spark[i]->eff[0]->scaleX == 0.7f) {
                        sceVu0AddVector(spark[i]->pos[0], pos, spark[i]->ofs);
                    }
                    if (spark[i]->life == 0) {
                        delete spark[i];
                        spark[i] = 0;
                        sparkNum--;
                    }
                }
            }
        }
    }
}

void FIREFLY::Draw()
{
    int i;

    if (base[2] != -500.0f) {
        eff->transparency = t;

        ccTransPosW2P(pos, pos);
        ccTransPosP2W(pos, pos);

        if (hack == 1) {
            eff->Draw(pos, 0);
        }
        else {
            eff->Draw(pos, anum);
        }
        for (i = 0; i < blurNum; i++) {
            ccTransPosW2P(blurPos[i], blurPos[i]);
            ccTransPosP2W(blurPos[i], blurPos[i]);
            if (hack == 1) {
                if (PC_IsFixedTick() || pcBlurPat[i] >= 15) { // a new pattern each tick (>= 15: not rolled yet)
                    pcBlurPat[i] = (unsigned char)fieldrand(15);
                }

                blur[i]->Draw(blurPos[i], pcBlurPat[i]);
            }
            else {
                blur[i]->Draw(blurPos[i], anum);
            }
        }

        if (sparkNum) {
            for (i = 0; i < 3; i++) {
                if (spark[i]) {
                    spark[i]->Draw();
                }
            }
        }
    }
}

FRACTAL2::FRACTAL2(int len)
{
    size = len;
    keyNum = 5;
    min = 128;
    max = 768;
    height = new float[size * size];
    splineData = new tagNSPLINEDATA[keyNum];
}

FRACTAL2::~FRACTAL2()
{
    delete[] height;
    delete[] splineData;
}

float FRACTAL2::getHeight(int x, int y)
{
    return height[x + y * size];
}

void FRACTAL2::InitNaturalSpline(tagNSPLINEDATA* data)
{
    int i;
    int step;
    float* localVal;
    float r0;
    float r1;
    float r2;
    float r3;
    step = size / (keyNum - 1);
    localVal = new float[keyNum + 2];

    nowFrame = 0;
    nowKey = 0;

    for (i = 0; i < keyNum; i++) {
        localVal[i] = data[i].val;
    }
    localVal[keyNum] = data[keyNum - 1].val;
    localVal[keyNum + 1] = data[keyNum - 1].val;

    for (i = 0; i < keyNum; i++) {
        data[i].frameno = step * i;
        if (i == 0) {
            data[i].frameno = 0;
        }
        if (i == keyNum - 1) {
            data[i].frameno = size;
        }
    }

    for (i = 0; i < keyNum; i++) {


        if (i < keyNum - 1) {
            data[i].framespan = data[i + 1].frameno - data[i].frameno;
        }
        else {

            data[i].framespan = 10.0f;
        }
    }


    for (i = 0; i < keyNum; i++) {

        r0 = localVal[i];
        r1 = localVal[i + 1];
        if (i == 0) {
            r2 = localVal[i + 1] - localVal[i];
        }
        else {
            r2 = (data[i].framespan * (localVal[i] - localVal[i - 1]) + data[i - 1].framespan * (localVal[i + 1] - localVal[i]))
                / (data[i - 1].framespan + data[i].framespan);
        }
        if (i == keyNum - 1) {
            r3 = localVal[i + 2] - localVal[i + 1];
        }
        else {
            r3 = (data[i].framespan * (localVal[i + 2] - localVal[i + 1]) + data[i + 1].framespan * (localVal[i + 1] - localVal[i]))
                / (data[i].framespan + data[i + 1].framespan);
        }

        data[i].a = 2.0f * r0 - 2.0f * r1 + r2 + r3;
        data[i].b = -3.0f * r0 + 3.0f * r1 - 2.0f * r2 - r3;
        data[i].c = r2;
        data[i].d = r0;
    }

    delete[] localVal;
}

static inline void UpdateKey(FRACTAL2* f, tagNSPLINEDATA* data)
{
    if (!(f->nowFrame < data[f->nowKey].frameno + data[f->nowKey].framespan)) {
        f->nowKey++;
    }
}

static inline float NextValue(FRACTAL2* f, tagNSPLINEDATA* data)
{
    float t;
    float t2;
    float t3;

    f->nowFrame++;
    UpdateKey(f, data);
    t = (f->nowFrame - data[f->nowKey].frameno) / data[f->nowKey].framespan;
    t2 = t * t;
    t3 = t2 * t;
    return t3 * data[f->nowKey].a + t2 * data[f->nowKey].b + t * data[f->nowKey].c + data[f->nowKey].d;
}

void FRACTAL2::Generate()
{
    int i;
    int j;
    float* val;
    float vv;
    val = new float[size * keyNum]; // vv tracks the lowest clamped height; never read
    vv = 100.0f;



    for (j = 0; j < keyNum; j++) {
        for (i = 0; i < keyNum; i++) {
            if (i == 0 || i == keyNum - 1 || j == 0 || j == keyNum - 1) {
                splineData[i].val = fieldrand(min);
            }
            else {
                splineData[i].val = fieldrand(max);
            }
        }
        InitNaturalSpline(splineData);
        for (i = 0; i < size; i++) {
            val[i + j * size] = NextValue(this, splineData);
        }
    }


    for (j = 0; j < size; j++) {
        for (i = 0; i < keyNum; i++) {
            splineData[i].val = val[j + i * size];
        }
        InitNaturalSpline(splineData);
        UpdateKey(this, splineData);
        for (i = 0; i < size; i++) {
            height[i + j * size] = NextValue(this, splineData);
            if (height[i + j * size] < 0.0f) {
                if (vv > height[i + j * size]) {
                    vv = height[i + j * size];
                }
                height[i + j * size] = 0.0f;
            }
        }
    }




    delete[] val;
}

FIREFLY2::FIREFLY2()
{
    int i;

    type = 0;

    t = 0.0f;

    flag = 0;

    range = 15.0f;
    cnt = fieldrand(20) + 10;

    pos[0][0] = 0.0f;
    pos[0][1] = 0.0f;
    pos[0][2] = 0.0f;

    anum = fieldrand(100);

    sparkNum = 0;
    eff[0] = 0;
    for (i = 0; i < 3; spark[i++] = 0) {
    }

    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = 1.0f;

    isSpark = 0;

    speed = 1.0f;
}

FIREFLY2::~FIREFLY2()
{
    int i;
    delete eff[0];
    for (i = 0; i < 3; i++) {
        delete spark[i];
    }
}

void FIREFLY2::SetBasePosition(float* b)
{
    int r;


    sceVu0CopyVector(base, b);

    if (type == 0) {
        r = fieldrand(500);

        pos[0][0] = r - 250;
        r = fieldrand(500);

        pos[0][1] = r - 250;
    }
    else {
        r = fieldrand(3000);

        pos[0][0] = r - 1500;
        r = fieldrand(3000);

        pos[0][1] = r - 1500;
    }


    sceVu0AddVector(pos[0], pos[0], base);

    pos[0][2] = fieldrand(100);
    if (type == 1) {
        pos[0][2] = worldman->GetHeight(pos[0][0], pos[0][1]) + fieldrand(300);
    }

    pos[0][3] = 1.0f;
}

void FIREFLY2::SetBasePosition2(float* b)
{
    int r;
    sceVu0FVECTOR camDirc;
    sceVu0FMATRIX m;


    sceVu0CopyVector(base, b);

    if (type == 0) {
        r = fieldrand(500);

        pos[0][0] = r - 250;
        r = fieldrand(500);

        pos[0][1] = r - 250;
    }
    else {
        if (checkCameraType() == 1) {
            cameraGetRot2(camDirc, 1);
        }
        else {
            cameraGetRot(camDirc, 1);
        }

        r = fieldrand(3000);

        pos[0][0] = r - 1500;
        r = fieldrand(3000);

        pos[0][1] = r - 1500;
        r = fieldrand(300);
        pos[0][2] = r;

        camDirc[0] = 0.0f;
        camDirc[1] = 0.0f;

        sceVu0UnitMatrix(m);
        sceVu0RotMatrix(m, m, camDirc);

        sceVu0ApplyMatrix(pos[0], m, pos[0]);

        pos[0][2] = worldman->GetHeight(pos[0][0], pos[0][1]);
    }

    sceVu0AddVector(pos[0], pos[0], base);

    pos[0][3] = 1.0f;
}

void FIREFLY2::Init(ccStream* c, char* name)
{


    ofs[0] = ofs[1] = ofs[2] = 0.0f;

    ccs = c;
    life = fieldrand(200) + 220;

    eff[0] = new ccEff((ccEffChunk*)ccs->GetChunkAdrsF(name, 0), 1);

    eff[0]->scaleX = 1.5f;
    eff[0]->scaleY = 1.5f;

    strcpy(effname, name);
}

void FIREFLY2::Init(ccStream* c, char* name, float* p, float* d)
{


    ofs[0] = ofs[1] = ofs[2] = 0.0f;

    ccs = c;
    life = fieldrand(30) + 60;
    isSpark = 1;
    sceVu0CopyVector(pos[0], p);
    sceVu0CopyVector(vec, d);
    eff[0] = new ccEff(ccs, name, 1);
    eff[0]->scaleX = 0.75f;
    eff[0]->scaleY = 0.75f;

    strcpy(effname, name);
}

void FIREFLY2::Init(ccStream* c, char* name, float* p, float* d, int l)
{


    ofs[0] = ofs[1] = ofs[2] = 0.0f;

    speed = 2.0f;

    ccs = c;
    life = l;
    isSpark = 1;
    sceVu0CopyVector(pos[0], p);
    sceVu0CopyVector(base, p);
    sceVu0CopyVector(vec, d);
    eff[0] = new ccEff(ccs, name, 1);
    eff[0]->scaleX = 1.2f;
    eff[0]->scaleY = 1.2f;

    strcpy(effname, name);
}

void FIREFLY2::SetDirc(float* v)
{
    type = 1;

    speed = 2.0f;
    sceVu0CopyVector(vec, v);
}

void FIREFLY2::Move()
{
    int i;
    int j;
    int r;
    float l;
    float x;
    float y;
    sceVu0FVECTOR lp;
    sceVu0FVECTOR iVec;

    if (!PC_IsFixedTick()) {
        return;
    }

    cameraGetPos(lp, camID);
    l = ccGetDist(lp, pos[0]);
    switch (type) {
    case 0:
        ccTransPosW2P(lp, pos[0]);
        x = lp[0] * lp[0];
        y = lp[1] * lp[1];
        l = sqrt(x + y);
        if (l > 1000.0f) {
            return;
        }
        break;
    case 1:
        if (l > 2000.0f) {
            t = 0.0f;
            sceVu0CopyVector(lp, plw.pw->pos);
            SetBasePosition2(lp);
            j = fieldrand(2000) - 1000;
            vec[0] = j / 1000.0f;
            j = fieldrand(2000) - 1000;
            vec[1] = j / 1000.0f;
            j = fieldrand(2000) - 1000;
            vec[2] = j / 1000.0f;
        }
        break;
    }

    if (isSpark == 0) {
        if (life > 100) {
            if (t < 1.0f) {
                t += 0.1f;
                if (t > 1.0f) {
                    t = 1.0f;
                }
            }
        }

        if (life < 100) {
            t = (float)life / 100.0f;
        }
    }
    else {
        if (t < 1.0f) {
            t += 0.1f;
            if (t > 1.0f) {
                t = 1.0f;
            }
        }
    }

    life--;
    pos[0][0] += vec[0] * speed;
    pos[0][1] += vec[1] * speed;
    pos[0][2] += vec[2] * speed;
    ofs[0] += vec[0] * speed;
    ofs[1] += vec[1] * speed;
    ofs[2] += vec[2] * speed;
    anum++;
    if (anum >= 100) {
        anum = 0;
    }

    if (isSpark == 0 && sparkNum < 3) {
        if (fieldrand(100) > 60) {
            for (i = 0; i < 3; i++) {
                if (!spark[i]) {
                    break;
                }
            }

            sparkNum++;
            spark[i] = new FIREFLY2;
            if (fieldrand(100) > 60) {
                r = fieldrand(100);
                l = (float)r / 100.0f;
                l -= 0.5f;
                iVec[0] = -1.0f * vec[0];
                iVec[1] = -1.0f * vec[1];
                iVec[2] = -1.0f * vec[2];
                iVec[0] += l;
                r = fieldrand(100);
                l = (float)r / 100.0f;
                l -= 0.5f;
                iVec[1] += l;
                r = fieldrand(100);
                l = (float)r / 100.0f;
                l -= 0.5f;
                iVec[2] += l;
                spark[i]->Init(ccs, effname, pos[0], iVec);
            }
            else {
                for (j = 0; j < 3; j++) {
                    r = fieldrand(200);
                    l = (float)r / 100.0f;
                    l -= 1.0f;
                    iVec[j] = l;
                }

                spark[i]->Init(ccs, effname, pos[0], iVec, fieldrand(5) + 5);
            }

            if (type == 1) {
                spark[i]->type = 1;
            }

            spark[i]->t = 0.2f;
        }
    }

    if (sparkNum) {
        for (i = 0; i < 3; i++) {
            if (spark[i]) {
                spark[i]->Move();
                if (spark[i]->life == 0) {
                    delete spark[i];
                    spark[i] = 0;
                    sparkNum--;
                }
            }
        }
    }

    if (isSpark == 0) {
        cnt--;
        if (cnt == 0) {
            if (type == 0) {
                cnt = fieldrand(20) + 10;
                l = fieldrand((int)range);
                l -= range / 2.0f;
                vec[0] = l / 10.0f;
                l = fieldrand((int)range);
                vec[1] = (l - range / 2.0f) / 10.0f;
            }
            else {
                cnt = fieldrand(60) + 60;
                j = fieldrand(2000) - 1000;
                vec[0] = j / 1000.0f;
                j = fieldrand(2000) - 1000;
                vec[1] = j / 1000.0f;
                j = fieldrand(2000) - 1000;
                vec[2] = j / 1000.0f;
            }
        }

        if (life == 0) {
            if (type == 0) {
                SetBasePosition(lp);
            }
            else {
                SetBasePosition2(lp);
            }

            life = fieldrand(200) + 220;
        }
    }
}

void FIREFLY2::Draw()
{
    int i;
    sceVu0FVECTOR lp;
    sceVu0FVECTOR wp;
    float x;
    float y;
    float l;
    if (isSpark == 0) {
        if (life < 100) {
            t = 0.1f * life;
        }
    }

    eff[0]->transparency = t;
    ccTransPosW2P(lp, pos[0]);


    x = lp[0] * lp[0];
    y = lp[1] * lp[1];
    l = sqrt(x + y);

    if (l > 1000.0f) {
        return;
    }
    ccTransPosP2W(wp, lp);
    eff[0]->Draw(wp, anum);

    if (sparkNum) {
        for (i = 0; i < 3; i++) {
            if (spark[i]) {
                spark[i]->Draw();
            }
        }
    }
}

class FRACTAL {
public:
    /* 0x0000 */ float xy[33][33];
    /* 0x1104 */ float K[3];
}; /* size 0x1110 */

// FAKEMATCH
static void DroppedFractal(FRACTAL* f, float h)
{
    f->xy[0][0] = h;
    f->K[0] = h;
}

// FAKEMATCH: locals of dropped code; retail keeps their array types
static void DroppedArrays()
{
    int a0[3];
    int a1[3];
    int a2[3];
    int a3[3];
    float a4[3];
    float a5[3];

    SyncDCache(a0, a0);
    SyncDCache(a1, a1);
    SyncDCache(a2, a2);
    SyncDCache(a3, a3);
    SyncDCache(a4, a4);
    SyncDCache(a5, a5);
}
