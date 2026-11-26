#include "system/libcc3d.h"
#include "system/sysaxis.h"

static inline float ccAnmCtrlKeyFrac(unsigned int time, unsigned int keyTime)
{
    return keyTime ? ((float)time / (float)keyTime) : 0.0f;
}

unsigned int ccAnmCtrlColor_GetSize(unsigned int flag)
{
    switch (flag) {
    case 1:
        return sizeof(ccAnmCtrlColorFixWork);
    case 2:
        return sizeof(ccAnmCtrlColorLinerWork);
    }
    return 0;
}

static void ccAnmCtrlColorFix_Init(ccAnmCtrlColorFixWork* w, ccAnmCtrlColorFix* fix)
{
    w->val = fix->val;
}

static void ccAnmCtrlColorLiner_Init(ccAnmCtrlColorLinerWork* w, ccAnmCtrlColorLiner* liner)
{
    w->val = liner->keyTbl[0].val;
    w->key = &liner->keyTbl[1];
    w->fcnt = 0;
}

void ccAnmCtrlColor_Init(char*& work, void* ctrl, unsigned int flag)
{
    switch (flag) {
    case 1:
        ccAnmCtrlColorFix_Init((ccAnmCtrlColorFixWork*)work, (ccAnmCtrlColorFix*)ctrl);
        work += sizeof(ccAnmCtrlColorFixWork);
        break;
    case 2:
        ccAnmCtrlColorLiner_Init((ccAnmCtrlColorLinerWork*)work, (ccAnmCtrlColorLiner*)ctrl);
        work += sizeof(ccAnmCtrlColorLinerWork);
        break;
    }
}

static inline void ccAnmCtrlColorFix_Set(float* val, ccAnmCtrlColorFixWork* w)
{
#pragma stale_hascall(1)
    ccSetColor(val, w->val, 1.0f);
}

static inline void ccAnmCtrlColorLiner_Set(float* val, ccAnmCtrlColorLinerWork* w, unsigned int time)
{
    ccAnmCtrlColorLinerKey* key;

    time += w->fcnt;
    key = w->key;
    while (time > key->time) {
        w->val = key->val;
        time -= key->time;
        key++;
        w->key = key;
    }

    w->fcnt = time;
    ccSetBlendColor(val, w->val, key->val, ccAnmCtrlKeyFrac(time, key->time));
}

void ccAnmCtrlColor_Set(float* val, char*& work, unsigned int time, unsigned int flag)
{
    switch (flag) {

    case 0:
        break;
    case 1:
        ccAnmCtrlColorFix_Set(val, (ccAnmCtrlColorFixWork*)work);
        work += sizeof(ccAnmCtrlColorFixWork);
        break;
    case 2:
        ccAnmCtrlColorLiner_Set(val, (ccAnmCtrlColorLinerWork*)work, time);
        work += sizeof(ccAnmCtrlColorLinerWork);
        break;
    }
}

// Keys are absolute; rest keys repeat the neighboring color
void* ccAnmCtrlColor_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax)
{
    unsigned int i;
    void* fix;
    unsigned int time;
    unsigned int val;
    unsigned int tf;
    ccAnmCtrlColorLiner* liner;
    ccAnmCtrlColorLinerKey* key;
    switch (flag & 7) {
    case 1:
        fix = dataPtr;

        *((unsigned int*&)dataPtr)++ = val = readPtr->ReadU32();
        return fix;
    case 2: {
        ccAnmCtrlColorLiner inputHeader;
        ccAnmCtrlColorLiner outputHeader;









        inputHeader.keyNum = readPtr->ReadU32();
        time = readPtr->ReadU32() << 8;
        val = readPtr->ReadU32();
        tf = time ? 1 : 0;
        liner = (ccAnmCtrlColorLiner*)ccMalloc((inputHeader.keyNum + tf + 1) * sizeof(ccAnmCtrlColorLinerKey) + sizeof(unsigned int));




        key = liner->keyTbl;
        outputHeader.keyNum = inputHeader.keyNum + tf;
        liner->keyTbl[0].time = 0;
        liner->keyTbl[0].val = val;
        key++;

        if (tf) {
            key->time = time;
            key->val = val;
            key++;
        }

        for (i = 1; i < inputHeader.keyNum; i++) {
            time += key->time = (readPtr->ReadU32() << 8) - time;
            key->val = val = readPtr->ReadU32();
            key++;
        }

        liner->keyNum = outputHeader.keyNum + (time < frameMax << 8 ? 1 : 0);
        key->time = (frameMax << 8) - time;
        key->val = val;
        return liner;
    }
    }
    return 0;
}

unsigned int ccAnmCtrlFloat_GetSize(unsigned int flag)
{
    switch (flag) {
    case 1:
        return sizeof(ccAnmCtrlFloatFixWork);
    case 2:
        return sizeof(ccAnmCtrlFloatLinerWork);
    }
    return 0;
}

static void ccAnmCtrlFloatFix_Init(ccAnmCtrlFloatFixWork* w, ccAnmCtrlFloatFix* fix)
{
    w->val = fix->val;
}

static void ccAnmCtrlFloatLiner_Init(ccAnmCtrlFloatLinerWork* w, ccAnmCtrlFloatLiner* liner)
{
    w->val = liner->keyTbl[0].val;
    w->key = &liner->keyTbl[1];
    w->fcnt = 0;
}

void ccAnmCtrlFloat_Init(char*& work, void* ctrl, unsigned int flag)
{
    switch (flag) {
    case 1:
        ccAnmCtrlFloatFix_Init((ccAnmCtrlFloatFixWork*)work, (ccAnmCtrlFloatFix*)ctrl);
        work += sizeof(ccAnmCtrlFloatFixWork);
        break;
    case 2:
        ccAnmCtrlFloatLiner_Init((ccAnmCtrlFloatLinerWork*)work, (ccAnmCtrlFloatLiner*)ctrl);
        work += sizeof(ccAnmCtrlFloatLinerWork);
        break;
    }
}

static inline void ccAnmCtrlFloatFix_Set(float& val, ccAnmCtrlFloatFixWork* w)
{
    val = w->val;
}

static inline void ccAnmCtrlFloatLiner_Set(float& val, ccAnmCtrlFloatLinerWork* w, unsigned int time, int holdJump)
{
    ccAnmCtrlFloatLinerKey* key;

    time += w->fcnt;
    key = w->key;
    while (time > key->time) {
        w->val += key->val;
        time -= key->time;
        key++;
        w->key = key;
    }

    w->fcnt = time;
    if (key->time == 0) {
        val = w->val;
    }
    else if (holdJump && key->time <= 256 && (key->val >= 0.05f || key->val <= -0.05f)) {
        // 1-frame flipbook tile jump or wrap reset: hold current tile until target frame.
        val = (time >= key->time) ? (w->val + key->val) : w->val;
    }
    else {
        val = w->val + key->val * ((float)time / (float)key->time);
    }
}

static inline void ccAnmCtrlFloat_SetImpl(float& val, char*& work, unsigned int time, unsigned int flag, float defval, int holdJump)
{
    switch (flag) {
    case 0:
        val = defval;
        break;
    case 1:
        ccAnmCtrlFloatFix_Set(val, (ccAnmCtrlFloatFixWork*)work);
        work += sizeof(ccAnmCtrlFloatFixWork);
        break;
    case 2:
        ccAnmCtrlFloatLiner_Set(val, (ccAnmCtrlFloatLinerWork*)work, time, holdJump);
        work += sizeof(ccAnmCtrlFloatLinerWork);
        break;
    }
}

void ccAnmCtrlFloat_Set(float& val, char*& work, unsigned int time, unsigned int flag, float defval)
{
    ccAnmCtrlFloat_SetImpl(val, work, time, flag, defval, 0);
}

void ccAnmCtrlFloatUV_Set(float& val, char*& work, unsigned int time, unsigned int flag, float defval)
{
    // Held only under the dynamic timestep; classic interpolates between frames.
    ccAnmCtrlFloat_SetImpl(val, work, time, flag, defval, PC_DynamicTimestepActive());
}

// Keys become deltas in 24.8 frames, rest-padded at both ends
void* ccAnmCtrlFloat_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax)
{
    unsigned int i;
    void* fix;
    ccAnmCtrlFloatLiner* liner;
    unsigned int time;
    unsigned int tf;
    float val;
    ccAnmCtrlFloatLinerKey* key;
    switch (flag & 7) {
    case 1:
        fix = dataPtr;

        *((float*&)dataPtr)++ = val = readPtr->ReadFloat();
        return fix;
    case 2: {
        ccAnmCtrlFloatLiner inputHeader;









        inputHeader.keyNum = readPtr->ReadU32();
        ccAnmCtrlFloatLiner outputHeader;
        time = readPtr->ReadU32() << 8;
        val = readPtr->ReadFloat();
        tf = time ? 1 : 0;
        liner = (ccAnmCtrlFloatLiner*)ccMalloc((inputHeader.keyNum + tf + 1) * sizeof(ccAnmCtrlFloatLinerKey) + sizeof(unsigned int));



        key = liner->keyTbl;
        outputHeader.keyNum = inputHeader.keyNum + tf;
        liner->keyTbl[0].time = 0;
        liner->keyTbl[0].val = val;
        key++;

        if (tf) {
            key->time = time;
            key->val = 0.0f;
            key++;
        }
        for (i = 1; i < inputHeader.keyNum; i++) {
            time += key->time = (readPtr->ReadU32() << 8) - time;
            val += key->val = readPtr->ReadFloat() - val;
            key++;
        }

        liner->keyNum = outputHeader.keyNum + (time < frameMax << 8 ? 1 : 0);
        key->time = (frameMax << 8) - time;
        key->val = 0.0f;
        return liner;
    }
    }
    return 0;
}

unsigned int ccAnmCtrlFVec3_GetSize(unsigned int flag)
{
    switch (flag) {
    case 1:
        return sizeof(ccAnmCtrlFVec3FixWork);
    case 2:
        return sizeof(ccAnmCtrlFVec3LinerWork);
    }
    return 0;
}

static void ccAnmCtrlFVec3Fix_Init(ccAnmCtrlFVec3FixWork* w, ccAnmCtrlFVec3Fix* fix)
{
    w->fix = fix;
}

static void ccAnmCtrlFVec3Liner_Init(ccAnmCtrlFVec3LinerWork* w, ccAnmCtrlFVec3Liner* liner)
{
    w->x = liner->keyTbl[0].x;
    w->y = liner->keyTbl[0].y;
    w->z = liner->keyTbl[0].z;
    w->key = &liner->keyTbl[1];
    w->fcnt = 0;
}

void ccAnmCtrlFVec3_Init(char*& work, void* ctrl, unsigned int flag)
{
    switch (flag) {
    case 1:
        ccAnmCtrlFVec3Fix_Init((ccAnmCtrlFVec3FixWork*)work, (ccAnmCtrlFVec3Fix*)ctrl);
        work += sizeof(ccAnmCtrlFVec3FixWork);
        break;
    case 2:
        ccAnmCtrlFVec3Liner_Init((ccAnmCtrlFVec3LinerWork*)work, (ccAnmCtrlFVec3Liner*)ctrl);
        work += sizeof(ccAnmCtrlFVec3LinerWork);
        break;
    }
}

static inline void ccAnmCtrlFVec3Fix_Set(float* vec, ccAnmCtrlFVec3Fix* fix)
{
    vec[0] = fix->x;
    vec[1] = fix->y;
    vec[2] = fix->z;
}

static inline void ccAnmCtrlFVec3Liner_Set(float* vec, ccAnmCtrlFVec3LinerWork* w, unsigned int time)
{
    ccAnmCtrlFVec3LinerKey* key;
    float t;

    time += w->fcnt;
    key = w->key;
    while (time > key->time) {
        w->x += key->x;
        w->y += key->y;
        w->z += key->z;
        time -= key->time;
        key++;
        w->key = key;
    }

    w->fcnt = time;
    t = ccAnmCtrlKeyFrac(time, key->time);
    vec[0] = w->x + key->x * t;
    vec[1] = w->y + key->y * t;
    vec[2] = w->z + key->z * t;
}

void ccAnmCtrlFVec3_Set(float* vec, char*& work, unsigned int time, unsigned int flag)
{
    switch (flag) {
    case 0:
        vec[0] = vec[1] = vec[2] = 0.0f;


        break;
    case 1:
        ccAnmCtrlFVec3Fix_Set(vec, ((ccAnmCtrlFVec3FixWork*)work)->fix);
        work += sizeof(ccAnmCtrlFVec3FixWork);
        break;
    case 2:
        ccAnmCtrlFVec3Liner_Set(vec, (ccAnmCtrlFVec3LinerWork*)work, time);
        work += sizeof(ccAnmCtrlFVec3LinerWork);
        break;
    }
}

// Matrix overloads: the vector becomes a diagonal scale
static inline void ccAnmCtrlFVec3Fix_Set(float (*m1)[4], ccAnmCtrlFVec3Fix* fix)
{
    m1[0][0] = fix->x;
    m1[1][1] = fix->y;
    m1[2][2] = fix->z;
}

static inline void ccAnmCtrlFVec3Liner_Set(float (*m1)[4], ccAnmCtrlFVec3LinerWork* w, unsigned int time)
{
    ccAnmCtrlFVec3LinerKey* key;
    float t;

    time += w->fcnt;
    key = w->key;
    while (time > key->time) {
        w->x += key->x;
        w->y += key->y;
        w->z += key->z;
        time -= key->time;
        key++;
        w->key = key;
    }

    w->fcnt = time;
    t = ccAnmCtrlKeyFrac(time, key->time);
    m1[0][0] = w->x + key->x * t;
    m1[1][1] = w->y + key->y * t;
    m1[2][2] = w->z + key->z * t;
}

void ccAnmCtrlFVec3_Set(sceVu0FVECTOR* m1, char*& work, unsigned int time, unsigned int flag)
{
    sceVu0UnitMatrix(m1);
    switch (flag) {
    case 0:
        break;
    case 1:
        ccAnmCtrlFVec3Fix_Set(m1, ((ccAnmCtrlFVec3FixWork*)work)->fix);
        work += sizeof(ccAnmCtrlFVec3FixWork);
        break;
    case 2:
        ccAnmCtrlFVec3Liner_Set(m1, (ccAnmCtrlFVec3LinerWork*)work, time);
        work += sizeof(ccAnmCtrlFVec3LinerWork);
        break;
    }
}

void* ccAnmCtrlFVec3_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax)
{
    unsigned int i;
    void* fix;
    ccAnmCtrlFVec3Liner* liner;
    unsigned int time;
    unsigned int tf;
    ccAnmCtrlFVec3Fix value;
    ccAnmCtrlFVec3LinerKey* key;
    switch (flag & 7) {
    case 1:
        fix = dataPtr;

        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        return fix;
    case 2: {
        ccAnmCtrlFVec3Liner inputHeader;











        inputHeader.keyNum = readPtr->ReadU32();
        ccAnmCtrlFVec3Liner outputHeader;
        time = readPtr->ReadU32() << 8;
        value.x = readPtr->ReadFloat();
        value.y = readPtr->ReadFloat();
        value.z = readPtr->ReadFloat();
        tf = time ? 1 : 0;
        liner = (ccAnmCtrlFVec3Liner*)ccMalloc((inputHeader.keyNum + tf + 1) * sizeof(ccAnmCtrlFVec3LinerKey) + sizeof(unsigned int));



        key = liner->keyTbl;
        outputHeader.keyNum = inputHeader.keyNum + tf;
        liner->keyTbl[0].time = 0;
        liner->keyTbl[0].x = value.x;
        liner->keyTbl[0].y = value.y;
        liner->keyTbl[0].z = value.z;
        key++;

        if (tf) {
            key->time = time;
            key->x = key->y = key->z = 0.0f;


            key++;
        }

        for (i = 1; i < inputHeader.keyNum; i++) {
            time += key->time = (readPtr->ReadU32() << 8) - time;
            value.x += key->x = readPtr->ReadFloat() - value.x;
            value.y += key->y = readPtr->ReadFloat() - value.y;
            value.z += key->z = readPtr->ReadFloat() - value.z;
            key++;
        }

        liner->keyNum = outputHeader.keyNum + (time < frameMax << 8 ? 1 : 0);
        key->time = (frameMax << 8) - time;
        key->x = key->y = key->z = 0.0f;



        return liner;
    }
    }
    return 0;
}

unsigned int ccAnmCtrlRot_GetSize(unsigned int flag)
{
    switch (flag) {
    case 1:
        return sizeof(ccAnmCtrlRotFixWork);
    case 2:
        return sizeof(ccAnmCtrlRotLinerWork);
    }
    return 0;
}

static void ccAnmCtrlRotFix_Init(ccAnmCtrlRotFixWork* w, ccAnmCtrlRotFix* fix)
{
    sceVu0FVECTOR rot;

    rot[0] = 3.1415927f * fix->vec[0] / 180.0f;
    rot[1] = 3.1415927f * fix->vec[1] / 180.0f;
    rot[2] = 3.1415927f * fix->vec[2] / 180.0f;
    rot[3] = 1.0f;
    sceVu0UnitMatrix(w->mat);
    sceVu0RotMatrix(w->mat, w->mat, rot);
}

static inline void ccAnmCtrlRotLiner_Init(ccAnmCtrlRotLinerWork* w, ccAnmCtrlRotLiner* liner)
{
    sceVu0CopyMatrix(w->mat, liner->mat);
    w->key = liner->keyTbl;
    w->fcnt = 0;
}

void ccAnmCtrlRot_Init(char*& work, void* ctrl, unsigned int flag)
{
    switch (flag) {
    case 1:
        ccAnmCtrlRotFix_Init((ccAnmCtrlRotFixWork*)work, (ccAnmCtrlRotFix*)ctrl);
        work += sizeof(ccAnmCtrlRotFixWork);
        break;
    case 2:
        ccAnmCtrlRotLiner_Init((ccAnmCtrlRotLinerWork*)work, (ccAnmCtrlRotLiner*)ctrl);
        work += sizeof(ccAnmCtrlRotLinerWork);
        break;
    }
}

// Keys are axis-angle steps accumulated into the work matrix
static inline void ccAnmCtrlRotFix_Set(float (*m0)[4], ccAnmCtrlRotFixWork* w)
{
    sceVu0CopyMatrix(m0, w->mat);
}

static inline void ccAnmCtrlRotLiner_Set(float (*m0)[4], ccAnmCtrlRotLinerWork* w, unsigned int time)
{
    ccAnmCtrlRotLinerKey* key;
    sceVu0FVECTOR axis;
    float rate;

    time += w->fcnt;
    key = w->key;
    while (time > key->time) {
        a2m(m0, key->axis);
        sceVu0MulMatrix(w->mat, m0, w->mat);
        time -= key->time;
        key++;
        w->key = key;
    }

    w->fcnt = time;
    rate = ccAnmCtrlKeyFrac(time, key->time);
    axis[0] = key->axis[0];
    axis[1] = key->axis[1];
    axis[2] = key->axis[2];
    axis[3] = key->axis[3] * rate;
    a2m(m0, axis);
    sceVu0MulMatrix(m0, m0, w->mat);
}

void ccAnmCtrlRot_Set(sceVu0FVECTOR* m0, char*& work, unsigned int time, unsigned int flag)
{
    sceVu0UnitMatrix(m0);
    switch (flag) {
    case 1:
        ccAnmCtrlRotFix_Set(m0, (ccAnmCtrlRotFixWork*)work);
        work += sizeof(ccAnmCtrlRotFixWork);
        break;
    case 2:
        ccAnmCtrlRotLiner_Set(m0, (ccAnmCtrlRotLinerWork*)work, time);
        work += sizeof(ccAnmCtrlRotLinerWork);
        break;
    }
}

// Quantize to a 16-bit angle
// FAKEMATCH
static inline float AngleRad(float deg)
{
    volatile signed short t;

#ifdef PC_PORT
    t = (signed short)(int)(182.04445f * deg); // 180 degrees is 32768: as the EE's store gives it (a float to short past its range is undefined)
#else
    t = 182.04445f * deg;
#endif
    return 9.58738e-05f * t;
}

// Keys store the axis-angle step to the next key
void* ccAnmCtrlRot_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax)
{
    unsigned int i;
    unsigned int keyNum;
    void* fix;
    unsigned int t0;
    unsigned int t1;
    unsigned int tf;
    ccAnmCtrlRotLiner* liner;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m0;
    sceVu0FMATRIX m1;
    sceVu0FMATRIX md;
    sceVu0FVECTOR a;
    switch (flag & 7) {
    case 1:
        fix = dataPtr;

        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
        return fix;
    case 2: {















        keyNum = readPtr->ReadU32() - 1;
        t1 = readPtr->ReadU32() << 8;
        tf = t1 ? 1 : 0;
        liner = (ccAnmCtrlRotLiner*)ccMalloc((keyNum + tf + 1) * sizeof(ccAnmCtrlRotLinerKey) + sizeof(ccAnmCtrlRotLiner));



        if (tf) {
            liner->keyTbl[0].time = t1;
            liner->keyTbl[0].axis[0] = 0.0f;
            liner->keyTbl[0].axis[1] = 0.0f;
            liner->keyTbl[0].axis[2] = 0.0f;
            liner->keyTbl[0].axis[3] = 0.0f;
        }

        rot[0] = AngleRad(readPtr->ReadFloat());
        rot[1] = AngleRad(readPtr->ReadFloat());
        rot[2] = AngleRad(readPtr->ReadFloat());
        rot[3] = 0.0f;

        sceVu0UnitMatrix(m0);
        sceVu0RotMatrix(m0, m0, rot);
        liner->keyNum = keyNum;

        sceVu0CopyMatrix(liner->mat, m0);

        for (i = tf; i < keyNum + tf; i++) {
            t0 = t1;
            t1 = readPtr->ReadU32() << 8;
            rot[0] = AngleRad(readPtr->ReadFloat());
            rot[1] = AngleRad(readPtr->ReadFloat());
            rot[2] = AngleRad(readPtr->ReadFloat());

            sceVu0UnitMatrix(m1);
            sceVu0RotMatrix(m1, m1, rot);

            sceVu0TransposeMatrix(md, m0);
            sceVu0MulMatrix(md, m1, md);
            m2a(a, md);

            liner->keyTbl[i].time = t1 - t0;
            liner->keyTbl[i].axis[0] = a[0];
            liner->keyTbl[i].axis[1] = a[1];
            liner->keyTbl[i].axis[2] = a[2];
            liner->keyTbl[i].axis[3] = a[3];

            sceVu0CopyMatrix(m0, m1);
        }

        if (t1 < frameMax << 8) {
            liner->keyNum++;
            liner->keyTbl[i].time = t1 - (frameMax << 8);
            liner->keyTbl[i].axis[0] = a[0];
            liner->keyTbl[i].axis[1] = a[1];
            liner->keyTbl[i].axis[2] = a[2];
            liner->keyTbl[i].axis[3] = a[3];
        }
        return liner;
    }
    }
    return 0;
}
