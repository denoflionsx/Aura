#ifndef LIBCC3D_H
#define LIBCC3D_H

#include "libdma.h"
#include "libgraph.h"
#include "libvu0.h"
#include "system/libhit.h"
#include "system/renderstate.h"
#include "system/syshelper.h"

class _sceDmaTag;
class ccBbox;
class ccBltData;
class ccBltGrpChunk;
class ccBltGrpClutList;
class ccBltGrpTexList;
class ccBoneData;
class ccChunkIndex;
class ccClumpChunk;
class ccClutChunk;
class ccCoord;
class ccDrawEnv;
class ccDrawModelParam;
class ccDummyPosChunk;
class ccEffChunk;
class ccEffUVPat;
class ccLayer;
class ccLight;
class ccLightChunk;
class ccLightGrp;
class ccMaterial;
class ccMaterialChunk;
class ccMmat;
class ccModel;
class ccModelChunk;
class ccModelDmaColor;
class ccModelDmaNormal;
class ccModelDmaST;
class ccModelDmaVertex;
class ccModelHit;
class ccObjChunk;
class ccPartChunk;
class ccShadowModel;
class ccShadowPacket;
class ccStream;
class ccSubstSearchResult;
class ccTexChunk;
class ccVertexMinMum;
class ccView;

class ccModifier {
public:
    /* 0x00 */ ccModifier* next;
    /* 0x04 */ ccModifier* back;
    /* 0x08 */ unsigned short type;

    virtual ~ccModifier()
    {
    }

    virtual void Modify(ccDrawModelParam* param);
}; /* size 0x10 */

class ccCoord {
public:
    /* 0x00 */ sceVu0FMATRIX lwMatrix;
    /* 0x40 */ sceVu0FMATRIX matrix;
    /* 0x80 */ ccCoord* parent;
    /* 0x84 */ float worldtp;
    /* 0x88 */ float localtp;
    /* 0x8C */ unsigned char flag;
    /* 0x8D */ unsigned char matCalcSW;
    /* 0x8E */ unsigned short ccstag;

    ccCoord();
    void SetMatrix_Pos(float* pos);
    void SetMatrix_PosRotZYX(float* pos, float* rot);
    void SetMatrix_PosRotXYZ(float* pos, float* rot);
    void SetMatrix_PosRotZYXScale(float* pos, float* rot, float* scale);
    void SetMatrix_PosRotXYZScale(float* pos, float* rot, float* scale);
    void SetMatrix_RotZYX(float* rot);
    void _SetLWMatrix();
    float _GetTransparency();
    ccCoord(ccCoord& orig);
    void SetTransparency(float t);

    void UpdateLWMatrix()
    {
        if (parent == 0) {
            sceVu0CopyMatrix(lwMatrix, matrix);
            matCalcSW = 0;
        }
        else {
            _SetLWMatrix();
        }
    }

    void SetLocalTp(float tp)
    {
        localtp = tp;
    }

    void GetWorldPos(float* p)
    {
        UpdateLWMatrix();
        sceVu0CopyVector(p, lwMatrix[3]);
    }

    void SetTransMatrix(float* p)
    {
        sceVu0UnitMatrix(matrix);
        sceVu0TransMatrix(matrix, matrix, p);
        matCalcSW = 1;
    }
}; /* size 0x90 */
#ifndef PC_PORT
typedef char check_size_ccCoord[sizeof(ccCoord) == 0x90 ? 1 : -1];
#endif

class ccClump : public ccCoord {
public:
    /* 0x90 */ ccChunkIndex* index;
    /* 0x94 */ ccCoord** objTbl;
    /* 0x98 */ unsigned short objNum;
    /* 0x9A bit 0 */ unsigned short dupObj : 1;

    ccClump()
    {
    }

    ccClump(ccClumpChunk* chunk);
    ccClump(ccStream* ccsc, const char* name);
    ~ccClump();
    void Init(ccClumpChunk* chunk);
    void SetFogSw(int sw);
    void Draw();
    ccCoord* GetObjAdrsF(const char* name, int f, ccSubstSearchResult* result);

    void Duplicate(unsigned int dup);
    void ChangeClut(ccClutChunk* clut, ccMaterialChunk* mater);
    void ChangeTex(ccTexChunk* tex, ccMaterialChunk* mater);
    void SetTransparency(float t);
    void SetHitMatrix(ccCoord* coord);
    void HitEnable();
    void HitDisable();
    void SetParent();
    void ChangeClut(ccClutChunk* clutChunk, ccClutChunk* check);
    void HitEnable(int type);
    void SetHitMatrix(sceVu0FMATRIX m);
    void SetShadowSw(int sw);
}; /* size 0xa0 */
#ifndef PC_PORT
typedef char check_size_ccClump[sizeof(ccClump) == 0xa0 ? 1 : -1];
#endif

class ccLightGrp {
public:
    /* 0x00 */ ccLight* begin;
    /* 0x04 */ ccLight* end;

    void AddNext(ccLight* prev, ccLight* light);
    void AddGrp(ccLight* light);
    void DelGrp(ccLight* light);
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_ccLightGrp[sizeof(ccLightGrp) == 0x8 ? 1 : -1];
#endif

class ccDrawModelParam {
public:
    /* 0x00 */ sceVu0FMATRIX local_screen;
    /* 0x40 */ sceVu0FMATRIX m0;
    /* 0x80 */ sceVu0FVECTOR center;
    /* 0x90 */ sceVu0FMATRIX* local_world;
    /* 0xA0 */ sceVu0FMATRIX lightNormal;
    /* 0xE0 */ sceVu0FMATRIX lightColor;
    /* 0x120 */ float transparency;
    /* 0x124 */ float t;
    /* 0x128 */ ulong prim;
    /* 0x130 */ ulong prim2;
    /* 0x138 */ ulong alpha;
    /* 0x140 */ ulong test;
    /* 0x148 */ ulong tex1;
    /* 0x150 */ int microCode;
    /* 0x154 */ ccDrawEnv* env;
    /* 0x158 */ ccView* view;
    /* 0x15C */ ccLayer* layer;
    /* 0x160 */ ccModifier* modifier;
    /* 0x164 */ ccModel* model;
    /* 0x168 */ unsigned short flag;
    /* 0x16A */ unsigned short type;
    /* 0x16C */ float vertexScale;
    /* 0x170 */ ccMmat* mmat;
    /* 0x174 */ unsigned short mmatNum;
    /* 0x176 */ unsigned short rwflag;
    /* 0x178 */ unsigned short dmaTagSize;
    /* 0x17C */ _sceDmaTag* dmaTagData;
    /* 0x180 */ unsigned int vertexNum;
    /* 0x184 */ ccModelDmaVertex* vertexData;
    /* 0x188 */ ccModelDmaNormal* normalData;
    /* 0x18C */ ccModelDmaColor* colorData;
    /* 0x190 */ ccModelDmaST* stData;
    /* 0x194 */ ccMaterial* material;
    /* 0x198 */ ccTexChunk* texChunk;
    /* 0x19C */ ccBoneData* bone2Buff;
}; /* size 0x1a0 */
#ifndef PC_PORT
typedef char check_size_ccDrawModelParam[sizeof(ccDrawModelParam) == 0x1a0 ? 1 : -1];
#endif

class ccDrawEnv {
public:
    /* 0x00 */ sceVu0FMATRIX lightColor;
    /* 0x40 */ sceVu0FMATRIX lightNormal;
    /* 0x80 */ ccLightGrp lightGrp;
    /* 0x88 */ ccLightGrp* localLightGrp;
    /* 0x8C */ ccShadowPacket* shadowPacket;
    /* 0x90 */ sceVu0FVECTOR shadowVector;
    /* 0xA0 */ float shadowLength;
    /* 0xA4 */ unsigned char shadowAlpha;
    /* 0xA8 */ sceGsTex1 tex1;
    /* 0xB0 */ float blendRate;
    /* 0xB4 */ unsigned int blendColor;
    /* 0xB8 */ float fogNear;
    /* 0xBC */ float fogFar;
    /* 0xC0 */ float nearRate;
    /* 0xC4 */ float farRate;
    /* 0xC8 */ float fMin;
    /* 0xCC */ float fMax;
    /* 0xD0 */ float fogA;
    /* 0xD4 */ float fogB;
    /* 0xD8 */ unsigned int fogColor;

    ccDrawEnv();
    static ccDrawEnv* active;
    void Reset();
    void SetMipmap(int k, int l);
    void SetMipmapMode(int mmag, int mmin);
    void SetLightNormal(float* n1, float* n2, float* n3);
    void SetLightColor(float* c1, float* c2, float* c3, float* ambient);
    void SetAmbient(float* ambient);
    void SetAmbient(unsigned int amb);
    unsigned int GetAmbient();
    void GetAmbient(float* amb);
    void SetShadowPacket(ccShadowPacket* packet)
    {
        shadowPacket = packet;
    }

    void SetFogBlend(float rate, unsigned int color);
    void ResetFogBlend();
    void SetFog(float fogNear, float fogFar, float fogMin, float fogMax, unsigned int color);
    void SetFog(float fogNear, float fogFar, unsigned int color);
    void SetLightMatrix(float (*lightNormal)[4], float (*lightColor)[4], float* checkPos);

    void SetShadowAlpha(float a)
    {
        shadowAlpha = ((int)(256.0f * a) + 1) >> 1;
    }

    void ResetShadowAlpha(int a)
    {
        shadowAlpha = a;
    }

    void AddLightGrp(ccLight* l)
    {
        lightGrp.AddGrp(l);
    }

    void DelLightGrp(ccLight* l)
    {
        lightGrp.DelGrp(l);
    }
}; /* size 0xe0 */
#ifndef PC_PORT
typedef char check_size_ccDrawEnv[sizeof(ccDrawEnv) == 0xe0 ? 1 : -1];
#endif

class ccLightSetInfo {
public:
    /* 0x00 */ sceVu0FVECTOR color;
    /* 0x10 */ sceVu0FVECTOR normal;
    /* 0x20 */ float intensity;
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_ccLightSetInfo[sizeof(ccLightSetInfo) == 0x30 ? 1 : -1];
#endif

class ccLight : public ccCoord {
public:
    /* 0x90 */ ccLightChunk* chunk;
    /* 0x94 */ signed short type;
    /* 0x96 */ signed char priority;
    /* 0x98 */ ccLight* next;
    /* 0x9C */ ccLight* before;
    /* 0xA0 */ ccLightGrp* grpRoot;

    ccLight* GetNext()
    {
        return next;
    }

    ccLight(short typ, signed char pri);
    ccLight(ccLightChunk* c, signed char pri);
    virtual ~ccLight();
    virtual int CheckRange(ccLightSetInfo*, float*)
    {
        return 0;
    }
    /* 0xA4: vtable pointer */
}; /* size 0xb0 */
#ifdef __MWERKS__
typedef char check_size_ccLight[sizeof(ccLight) == 0xb0 ? 1 : -1];
#endif

class ccDistantLight : public ccLight {
public:
    /* 0xB0 */ float intensity;
    /* 0xC0 */ sceVu0FVECTOR color;
    /* 0xD0 */ sceVu0FVECTOR dirc;

    ccDistantLight();
    ~ccDistantLight()
    {
    }

    void Init(ccLightChunk* c);
    void GetDirc(float* d);
    ccDistantLight(ccLightChunk* c)
        : ccLight(c, -1)
    {
        Init(c);
    }

    int CheckRange(ccLightSetInfo* info, float* pos);
    void CalcDirc();
    void SetIntensity(float value)
    {
        intensity = value;
    }

    float* GetColor()
    {
        return color;
    }
}; /* size 0xe0 */
#ifndef PC_PORT
typedef char check_size_ccDistantLight[sizeof(ccDistantLight) == 0xe0 ? 1 : -1];
#endif

extern ccDistantLight defaultDistantLight;

class ccOmniLight : public ccLight {
public:
    /* 0xB0 */ sceVu0FVECTOR color;
    /* 0xC0 */ float intensity;
    /* 0xC4 */ float farDownStart;
    /* 0xC8 */ float farDownEnd;
    /* 0xCC */ float farDownEnd2;

    ccOmniLight()
        : ccLight(4, 1)
    {
        Init(chunk);
    }

    ccOmniLight(ccLightChunk* c)
        : ccLight(c, 0)
    {
        Init(c);
    }

    ~ccOmniLight()
    {
    }

    void Init(ccLightChunk* c);
    int CheckRange(ccLightSetInfo* info, float* pos);
    void SetFar(float e, float e2);
    void SetColor(unsigned int col, float rate);
}; /* size 0xd0 */
#ifdef __MWERKS__
typedef char check_size_ccOmniLight[sizeof(ccOmniLight) == 0xd0 ? 1 : -1];
#endif

class ccLightChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccLightChunk* next;
    /* 0x0C */ signed short type;
}; /* size 0x10 */

class ccDirectLight : public ccLight {
public:
    ccDirectLight(ccLightChunk* c)
        : ccLight(c, 0)
    {
        Init(c);
    }

    /* 0xB0 */ sceVu0FMATRIX matrix;
    /* 0xF0 */ sceVu0FMATRIX invertMatrix;
    /* 0x130 */ sceVu0FVECTOR color;
    /* 0x140 */ float intensity;
    /* 0x144 */ float farDownStart;
    /* 0x148 */ float farDownEnd;
    /* 0x14C */ float hotSpot;
    /* 0x150 */ float fallOff;
    /* 0x154 */ float fallOff2;

    ~ccDirectLight()
    {
    }

    void Init(ccLightChunk* c);
    int CheckRange(ccLightSetInfo* info, float* pos);
}; /* size 0x160 */

class ccSpotLight : public ccLight {
public:
    ccSpotLight(ccLightChunk* c)
        : ccLight(c, 0)
    {
        Init(c);
    }

    /* 0xB0 */ sceVu0FMATRIX matrix;
    /* 0xF0 */ sceVu0FMATRIX invertMatrix;
    /* 0x130 */ sceVu0FVECTOR color;
    /* 0x140 */ float intensity;
    /* 0x144 */ float farDownStart;
    /* 0x148 */ float farDownEnd;
    /* 0x14C */ float hotSpot;
    /* 0x150 */ float fallOff;
    /* 0x154 */ float hotSpotTan;
    /* 0x158 */ float fallOffTan;

    ~ccSpotLight()
    {
    }

    void Init(ccLightChunk* c);
    int CheckRange(ccLightSetInfo* info, float* pos);
}; /* size 0x160 */

extern float lightVector[4];

inline void ccDistantLight::CalcDirc()
{
    if (matCalcSW) {
        if (matCalcSW) {
            matCalcSW = 1;
            if (parent == 0) {
                sceVu0CopyMatrix(lwMatrix, matrix);
            }
            else {
                _SetLWMatrix();
            }
        }

        sceVu0ApplyMatrix(dirc, lwMatrix, lightVector);
        matCalcSW = 0;
    }
}

class ccBbox {
public:
    /* 0x00 */ sceVu0FVECTOR vertex[2];
    /* 0x20 */ sceVu0FVECTOR center;
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_ccBbox[sizeof(ccBbox) == 0x30 ? 1 : -1];
#endif

class ccModelDmaVertex {
public:
    /* 0x00 */ signed short x;
    /* 0x02 */ signed short y;
    /* 0x04 */ signed short z;
}; /* size 0x6 */
#ifndef PC_PORT
typedef char check_size_ccModelDmaVertex[sizeof(ccModelDmaVertex) == 0x6 ? 1 : -1];
#endif

class ccModelDmaNormal {
public:
    /* 0x00 */ signed char x;
    /* 0x01 */ signed char y;
    /* 0x02 */ signed char z;
    /* 0x03 */ signed char s;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccModelDmaNormal[sizeof(ccModelDmaNormal) == 0x4 ? 1 : -1];
#endif

class ccModelDmaColor {
public:
    /* 0x00 */ unsigned char r;
    /* 0x01 */ unsigned char g;
    /* 0x02 */ unsigned char b;
    /* 0x03 */ unsigned char a;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccModelDmaColor[sizeof(ccModelDmaColor) == 0x4 ? 1 : -1];
#endif

class ccModelDmaST {
public:
    /* 0x00 */ unsigned short s;
    /* 0x02 */ unsigned short t;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccModelDmaST[sizeof(ccModelDmaST) == 0x4 ? 1 : -1];
#endif

class ccMmat {
public:
    /* 0x00 */ ccMaterial* material;
    /* 0x04 */ unsigned int vertexNum;
    /* 0x08 */ unsigned short dupFlag;
    /* 0x0A */ unsigned short dmaTagSize;
    /* 0x0C */ _sceDmaTag* dmaTagData;
    /* 0x10 */ ccModelDmaVertex* vertexData;
    /* 0x14 */ ccModelDmaNormal* normalData;
    /* 0x18 */ ccModelDmaColor* colorData;
    /* 0x1C */ ccModelDmaST* stData;
    /* 0x20 */ unsigned int boneNum;
    /* 0x24 */ ccBoneData* offsetTbl;
    /* 0x28 */ unsigned int offsetNum;
    /* 0x2C */ ccBoneData** bone2Id;
    /* 0x30 */ void* csBoneData;
    /* 0x34 */ unsigned int csBoneSize;
    ccMmat()
    {
    }

    ~ccMmat();
    void Init(class ccMmatChunk* chunk);
    void Copy(const ccMmat& orig);
    void Duplicate(unsigned int dup, unsigned short type);
    ccMaterial* GetMaterial()
    {
        return material;
    }
} __attribute__((aligned(16))); /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccMmat[sizeof(ccMmat) == 0x40 ? 1 : -1];
#endif

class ccModel {
public:
    /* 0x00 */ ccChunkIndex* index;
    /* 0x04 */ ccBbox* bbox;
    /* 0x08 */ ccMmat* mmat;
    /* 0x0C */ float vertexScale;
    /* 0x10 */ ccCoord** objTbl;
    /* 0x14 */ unsigned int objNum;
    /* 0x18 */ unsigned char flag;
    /* 0x19 */ unsigned char boneFlag;
    /* 0x1C */ float zoffs;
    /* 0x20 */ unsigned short type;
    /* 0x22 */ unsigned short mmatNum;
    /* 0x24 */ unsigned short dupFlag;
    /* 0x28 */ sceGsAlpha alpha;
    /* 0x30 */ unsigned int test;
    /* 0x34 */ signed short useMatNum;
    /* 0x38 */ ccMaterial** useMatTbl;
    /* 0x3C */ ccModelHit* hit;

    ccModel(ccModelChunk* chunk);
    ccModel(ccModelChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
    {
        Init(chunk, boneObjTbl, boneObjNum);
    }

    ccModel(const ccModel& orig)
    {
        Copy(orig);
    }

    ~ccModel();
    void Init(ccModelChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum);
    void Copy(const ccModel& orig);
    void Draw(ccDrawModelParam* param);
    void DrawBoneType(ccDrawModelParam* param);
    void Duplicate(unsigned int dup);
    void ChangeClut(ccClutChunk* clutChunk, ccClutChunk* check);
    void ChangeClut(ccClutChunk* clutChunk, ccMaterialChunk* check);
    void ChangeTex(ccTexChunk* texChunk, ccTexChunk* check);
    void ChangeTex(ccTexChunk* texChunk, ccMaterialChunk* check);
    void SetUV(int u, int v, ccMaterialChunk* check, int mask);
    void SetUseMaterialTbl();
    void SetRenderState(CC_RENDER_STATE_TYPE state, int value);
    void SetBlendType(int type);
    void SetBoneObjTbl(ccCoord** boneObjTbl, unsigned int boneObjNum);
    int CheckBoundingBox(sceVu0FMATRIX lw);
    void HitEnable(int type);
    void SetHitMatrix(ccCoord* coord);
    void SetHitMatrix(float m[4][4]);
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccModel[sizeof(ccModel) == 0x40 ? 1 : -1];
#endif

class ccShadowModel : public ccModel {
public:
    /* 0x40 */ ccCoord* coord;

    void Draw(ccDrawModelParam* param);
    ccShadowModel(ccModelChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
        : ccModel(chunk, boneObjTbl, boneObjNum)
    {
    }

    ccShadowModel(const ccShadowModel& orig)
        : ccModel(orig)
    {
        coord = orig.coord;
    }
} __attribute__((aligned(16))); /* size 0x50 */

class ccObj : public ccCoord {
public:
    /* 0x90 */ ccChunkIndex* index;
    /* 0x94 */ ccModel* model;
    /* 0x98 */ ccModifier* modifier;
    /* 0x9C */ ccShadowModel* shadow;
    /* 0xA0 bit 0 */ unsigned short dupModel : 1;
    /* 0xA0 bit 1 */ unsigned short dupShadow : 1;
    /* 0xA0 bit 2 */ unsigned short shadowSW : 1;
    /* 0xA0 bit 3 */ unsigned short fogSW : 1;
    /* 0xA0 bit 4 */ unsigned short aa1SW : 1;
    /* 0xA0 bit 5 */ unsigned short transTex : 1;
    /* 0xA1 */ unsigned char partFlag;
    /* 0xA2 */ unsigned char dispSW;

    int CheckBoundingBox();
    ~ccObj();
    void Init(ccObjChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum);
    void Draw(float t);
    ccObj()
    {
    }

    ccObj(ccStream* ccsc, const char* name);
    ccObj(ccObjChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
    {
        Init(chunk, boneObjTbl, boneObjNum);
    }

    ccObj(ccCoordChunk* coord, ccObjChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum);
    ccObj(ccObj& orig);
    void SetBoneObjTbl(ccCoord** boneObjTbl, unsigned int boneObjNum);
    void Duplicate(unsigned int dup);
    void SetModel(ccModel* model);
    void SetRenderState(CC_RENDER_STATE_TYPE state, int value);
    void SetHitMatrix()
    {
        if (model) {
            UpdateLWMatrix();
            model->SetHitMatrix(this);
        }
    }
}; /* size 0xb0 */
#ifndef PC_PORT
typedef char check_size_ccObj[sizeof(ccObj) == 0xb0 ? 1 : -1];
#endif

extern ccDrawEnv* cc3d;

void ccBbox_SetBox(ccBbox* bbox, ccVertexMinMum* vmm, float scale);
ccLight* ccCreateLight(ccLightChunk* chunk);
void ccSetColor(float* vec, unsigned int col, float rate);
void ccSetBlendColor(float* color, unsigned int col1, unsigned int col2, float rate);
unsigned int ccModelDmaTag_GetUseSize(unsigned int vertexNum, unsigned short type);
unsigned int ccModelDmaVertex_GetUseSize(unsigned int vertexNum);
unsigned int ccModelDmaNormal_GetUseSize(unsigned int vertexNum);
unsigned int ccModelDmaColor_GetUseSize(unsigned int vertexNum);
unsigned int ccModelDmaST_GetUseSize(unsigned int vertexNum);
void ccModelDmaTag_SetTag(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type);
void ccModelDmaTag_SetVertex(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaVertex* vertexData);
void ccModelDmaTag_SetNormal(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaNormal* normalData);
void ccModelDmaTag_SetColor(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaColor* colorData);
void ccModelDmaTag_SetST(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaST* stData);
int _ccCheckBoundingBoxEx(sceVu0FVECTOR* vec, ccView* view, sceVu0FMATRIX localScreen, int func);

// VRAM pixel position
class ccBuffPos {
public:
    /* 0x00 */ signed short x;
    /* 0x02 */ signed short y;
}; /* size 0x4 */
typedef char check_size_ccBuffPos[sizeof(ccBuffPos) == 0x4 ? 1 : -1];

class ccClutChunkDesc {
public:
    /* 0x00 */ unsigned short flag;
    /* 0x02 */ unsigned char cpsm;
    /* 0x03 */ unsigned char psm;
    /* 0x04 */ ccBuffPos pos;
}; /* size 0x8 */
typedef char check_size_ccClutChunkDesc[sizeof(ccClutChunkDesc) == 0x8 ? 1 : -1];

class ccTexChunkDesc {
public:
    /* 0x00 */ unsigned short flag;
    /* 0x02 */ unsigned char psm;
    /* 0x03 */ unsigned char tw;
    /* 0x04 */ unsigned char th;
    /* 0x05 */ unsigned char mipmap;
    /* 0x06 */ unsigned char aref;
    /* 0x08 */ ccBuffPos pos[4];
}; /* size 0x18 */
typedef char check_size_ccTexChunkDesc[sizeof(ccTexChunkDesc) == 0x18 ? 1 : -1];

class ccClutChunk : public ccChunkBasis {
public:
    /* 0x08 */ sceGsTex0 tex0;
    /* 0x10 */ ccBltData* bltData;
    /* 0x14 */ unsigned short flag;
    /* 0x18 */ ccClutChunk* next;
    /* 0x1C */ ccBltGrpChunk* bltGrpChunk;
    /* 0x20 */ unsigned short w;
    /* 0x22 */ unsigned short h;
    /* 0x24 */ unsigned char cpsm;
    /* 0x25 */ unsigned char psm;
    /* 0x26 bit 0 */ unsigned char dupBltData : 1;
    /* 0x26 bit 1 */ unsigned char dupGrpChunk : 1;

    void Init(ccChunkIndex* index, ccClutChunkDesc* desc);
    ccClutChunk(ccChunkIndex* index, ccClutChunkDesc* desc)
    {
        Init(index, desc);
    }

    ~ccClutChunk();
    void AddBltGrp(ccChunkIndex* index);
    void SetBltData(ccClutChunkDesc* desc);
    void DelBltData();
    void SetBuffAdrs(short fx, short fy);
    void SetBuffAdrs(short adrs);
}; /* size 0x28 */
#ifndef PC_PORT
typedef char check_size_ccClutChunk[sizeof(ccClutChunk) == 0x28 ? 1 : -1];
#endif

class ccClutRoll {
public:
    /* 0x00 */ unsigned int* data;
    /* 0x04 */ ccClutChunk* clutChunk;
    /* 0x08 */ signed int cnt;
    /* 0x0C */ signed short start;
    /* 0x0E */ signed short end;

    ~ccClutRoll();
    void ClearRollRange();
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_ccClutRoll[sizeof(ccClutRoll) == 0x10 ? 1 : -1];
#endif

class ccTexChunk : public ccChunkBasis {
public:
    /* 0x08 */ sceGsTex0 tex0;
    /* 0x10 */ sceGsTex1 tex1;
    /* 0x18 */ sceGsMiptbp1 miptbp1;
    /* 0x20 */ sceGsClamp clamp;
    /* 0x28 */ ccBltData* bltData;
    /* 0x2C */ unsigned short flag;
    /* 0x30 */ ccChunkIndex* clutIndex;
    /* 0x34 */ ccTexChunk* next;
    /* 0x38 */ ccBltGrpChunk* bltGrpChunk;
    /* 0x3C */ unsigned short w;
    /* 0x3E */ unsigned short h;
    /* 0x40 */ unsigned char mipmap;
    /* 0x41 */ unsigned char psm;
    /* 0x42 */ unsigned char aref;
    /* 0x43 */ unsigned char tw;
    /* 0x44 */ unsigned char th;
    /* 0x45 bit 0 */ unsigned char dupBltData : 1;
    /* 0x45 bit 1 */ unsigned char dupGrpChunk : 1;

    void Init(ccChunkIndex* index, ccChunkIndex* clutIndex, ccTexChunkDesc* desc);
    ccTexChunk(ccChunkIndex* index, ccChunkIndex* clutIndex, ccTexChunkDesc* desc)
    {
        Init(index, clutIndex, desc);
    }

    ~ccTexChunk();
    void AddBltGrp(ccChunkIndex* index);
    void SetBltData(ccTexChunkDesc* desc);
    void DelBltData();
    void SetBuffAdrs(short* buffAdrs);
    void SetBuffAdrs(ccBuffPos* pos);
}; /* size 0x48 */
#ifndef PC_PORT
typedef char check_size_ccTexChunk[sizeof(ccTexChunk) == 0x48 ? 1 : -1];
#endif

class ccEffUVPat {
public:
    /* 0x0 */ unsigned short u;
    /* 0x2 */ unsigned short v;
    /* 0x4 */ unsigned short transparency;
    /* 0x6 */ signed short pad0;
}; /* size 0x8 */

class ccEffChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccEffChunk* next;
    /* 0x0C */ ccChunkIndex* texIndex;
    /* 0x10 */ unsigned int succession;
    /* 0x14 */ ccChunkIndex* layerIndex;
    /* 0x18 */ unsigned short flag;
    /* 0x1A */ signed short zoffs;
    /* 0x1C */ unsigned short patNum;
    /* 0x1E */ unsigned char blendType;
    /* 0x20 */ float x0;
    /* 0x24 */ float y0;
    /* 0x28 */ float x1;
    /* 0x2C */ float y1;
    /* 0x30 */ unsigned int wh;
    /* 0x34 */ ccEffUVPat* pat;
}; /* size 0x38 */

class ccTex {
public:
    /* 0x0 */ ccTexChunk* texChunk;
    /* 0x4 */ ccClutChunk* clutChunk;
    /* 0x8 */ unsigned int dupFlag;

    ccTexChunk* GetTexChunk()
    {
        return texChunk;
    }

    // Sets texture and its CLUT
    void Set(ccTexChunk* t);
    // Keeps the old CLUT if the texture has none
    void Change(ccTexChunk* t);
    // Queues the texture and CLUT uploads ahead of tag
    void MakePacketLoadData(ccLayer* layer, _sceDmaTag* tag);
}; /* size 0xc */
#ifndef PC_PORT
typedef char check_size_ccTex[sizeof(ccTex) == 0xc ? 1 : -1];
#endif

class ccMaterialChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccMaterialChunk* next;
    /* 0x0C */ ccChunkIndex* texIndex;
    /* 0x10 */ float transparency;
    /* 0x14 */ unsigned short cropU;
    /* 0x16 */ unsigned short cropV;
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_ccMaterialChunk[sizeof(ccMaterialChunk) == 0x18 ? 1 : -1];
#endif

class ccMaterial {
public:
    /* 0x00 */ ccTex tex;
    /* 0x0C */ ccMaterialChunk* chunk;
    /* 0x10 */ float transparency;
    /* 0x14 */ unsigned short u;
    /* 0x16 */ unsigned short v;

    void Init(ccMaterialChunk* chunk);

    ccMaterial()
    {
    }

    // Copy shares chunks; owns nothing
    ccMaterial(const ccMaterial& m)
    {
        tex.texChunk = m.tex.texChunk;
        tex.clutChunk = m.tex.clutChunk;
        tex.dupFlag = 0;
        chunk = m.chunk;
        transparency = m.transparency;
        u = m.u;
        v = m.v;
    }

    ccMaterial(ccMaterialChunk* chunk)
    {
        Init(chunk);
    }
}; /* size 0x18 */
#ifndef PC_PORT
typedef char check_size_ccMaterial[sizeof(ccMaterial) == 0x18 ? 1 : -1];
#endif

class ccEff {
public:
    /* 0x00 */ float x0;
    /* 0x04 */ float y0;
    /* 0x08 */ float x1;
    /* 0x0C */ float y1;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ float scaleX;
    /* 0x24 */ float scaleY;
    /* 0x28 */ float rotate;
    /* 0x2C */ unsigned int color;
    /* 0x30 */ unsigned short patNum;
    /* 0x32 */ signed short zoffs;
    /* 0x34 */ float transparency;
    /* 0x38 */ ccTex tex;
    /* 0x44 */ ccChunkIndex* index;
    /* 0x48 */ ccEffUVPat* pat;
    /* 0x4C */ unsigned int wh;
    /* 0x50 */ sceGsAlpha alpha;
    /* 0x58 */ ulong test;
    /* 0x60 */ unsigned short flag;
    /* 0x62 */ unsigned short prim;

    ccEff(ccEffChunk* chunk, int n)
    {
        Init(chunk, n);
    }

    ccEff(class ccStream* stream, const char* name, int n);
    void Init(ccEffChunk* chunk, int n);
    int GetPrim()
    {
        return prim;
    }

    void SetPrim(int value)
    {
        prim = value;
    }

    void Draw(float* pos, unsigned short frame);
    void Draw(unsigned short frame);
    void SetRenderState(CC_RENDER_STATE_TYPE type, int value);
    ccEff()
    {
    }

    void ChangeClut(ccClutChunk* clutChunk, ccClutChunk* check);
    void SetBlendType(int type);
    int GetPatNum()
    {
        return patNum;
    }
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccEff[sizeof(ccEff) == 0x70 ? 1 : -1];
#endif

class ccBltGrpTexList {
public:
    /* 0x00 */ ccBltGrpTexList* next;
    /* 0x04 */ class ccTexChunk* texChunk;
}; /* size 0x8 */

class ccBltGrpClutList {
public:
    /* 0x00 */ ccBltGrpClutList* next;
    /* 0x04 */ class ccClutChunk* clutChunk;
}; /* size 0x8 */

class ccBltGrpChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccChunkName name CHUNKNAME_ALIGN;
    /* 0x28 */ ccBltGrpTexList* texRoot;
    /* 0x2C */ ccBltGrpClutList* clutRoot;
    /* 0x30 */ ccBltGrpChunk* next;

    static ccBltGrpChunk* root;

    ccBltGrpChunk(ccChunkIndex* index)
    {
        texRoot = 0;
        clutRoot = 0;
        name[0] = index->name[0];
        next = root;
        root = this;
    }

    int IsEmpty()
    {
        if (texRoot == 0 && clutRoot == 0) {
            return 1;
        }

        return 0;
    }

    ~ccBltGrpChunk();
    static ccBltGrpChunk* SearchChunk(ccChunkIndex* index);
    void AddChunk(class ccTexChunk* chunk);
    void AddChunk(class ccClutChunk* chunk);
    void DelChunk(class ccTexChunk* chunk);
    void DelChunk(class ccClutChunk* chunk);
    void LockBlt();
    void UnlockBlt();
    void MakePacketLoadData(ccLayer* layer);
}; /* size 0x38 */
#ifndef PC_PORT
typedef char check_size_ccBltGrpChunk[sizeof(ccBltGrpChunk) == 0x38 ? 1 : -1];
#endif

class ccMmatChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccChunkIndex* materialIndex;
    /* 0x0C */ unsigned int vertexNum;
    /* 0x10 */ unsigned short dmaTagSize;
    /* 0x14 */ _sceDmaTag* dmaTagData;
    /* 0x18 */ ccModelDmaVertex* vertexData;
    /* 0x1C */ ccModelDmaNormal* normalData;
    /* 0x20 */ ccModelDmaColor* colorData;
    /* 0x24 */ ccModelDmaST* stData;
    /* 0x28 */ ccChunkIndex** boneData;
    /* 0x2C */ unsigned int boneNum;
    /* 0x30 */ ccBoneData* offsetTbl;
    /* 0x34 */ unsigned int offsetNum;
    /* 0x38 */ ccBoneData** bone2Id;
    /* 0x3C */ unsigned short matrixNum;
    /* 0x40 */ void* csBoneData;
    /* 0x44 */ unsigned int csBoneSize;
} __attribute__((aligned(16))); /* size 0x50 */

class ccModelChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccModelChunk* next;
    /* 0x0C */ ccChunkIndex* hitIndex;
    /* 0x10 */ ccBbox bbox;
    /* 0x40 */ float vertexScale;
    /* 0x44 */ ccChunkIndex** objIndexTbl;
    /* 0x48 */ signed int objIndexNum;
    /* 0x4C */ unsigned char blendType;
    /* 0x4E */ signed short zoffs;
    /* 0x50 */ unsigned short type;
    /* 0x52 */ unsigned short mmatNum;
    /* 0x60 */ ccMmatChunk mmat[0];
}; /* size 0x60 */

class ccMorphTarget {
public:
    /* 0x00 */ ccModel* targetModel;
    /* 0x04 */ float rate;
}; /* size 0x8 */

class ccCamChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccCamChunk* next;
}; /* size 0x10 */

class ccVertexMinMum {
public:
    /* 0x00 */ signed int minx;
    /* 0x04 */ signed int maxx;
    /* 0x08 */ signed int miny;
    /* 0x0C */ signed int maxy;
    /* 0x10 */ signed int minz;
    /* 0x14 */ signed int maxz;
}; /* size 0x18 */

class ccEffObj : public ccCoord {
public:
    /* 0x090 */ ccEff eff;
    /* 0x100 */ ccChunkIndex* index;
    /* 0x104 */ unsigned char partFlag;
    /* 0x106 */ unsigned short pat;

    ccEffObj(ccEffChunk* chunk)
    {
        Init(chunk);
    }

    ccEffObj(ccEffChunk* chunk, ccCoordChunk* coord);
    void Init(ccEffChunk* chunk);
    void ChangeClut(ccClutChunk* clutChunk, ccClutChunk* chunk);
    void SetRenderState(CC_RENDER_STATE_TYPE state, int value);
    void DrawNoAnm();
    int Animate(int frame);
    void StartAnm();
    void EndAnm();
    int CheckAnimate();
    void SetTransparency(float t);
}; /* size 0x110 */

class ccPart : public ccCoord {
public:
    /* 0x90 */ ccChunkIndex* index;

    ccPart(ccPartChunk* chunk)
    {
        Init(chunk);
    }

    ccPart(ccPartChunk* chunk, ccCoordChunk* coord)
    {
        Init(chunk);
        index = coord->index;
    }

    void Init(ccPartChunk* chunk);
}; /* size 0xa0 */

class ccMorpher : public ccModifier {
public:
    /* 0x10 */ unsigned short targetNum;
    /* 0x14 */ ccMorphTarget targetTbl[16];

    ccMorpher()
    {
        type = 1;
        targetNum = 0;
    }

    void SetTarget(ccModel* model, float rate, int num);
    void SetTargetNum(int num);
    void Modify(ccDrawModelParam* param);
}; /* size 0x94 */

// Derived world transparency waits for the next recalculation
inline void ccCoord::SetTransparency(float t)
{
    localtp = t;
    if (flag & 1) {
        flag |= 4;
    }
    else {
        worldtp = t;
    }
}

inline void ccEffObj::SetTransparency(float t)
{
    ccCoord::SetTransparency(t);
    eff.transparency = t;
}

inline ccClump::ccClump(ccClumpChunk* chunk)
{
    Init(chunk);
}

inline ccModel::ccModel(ccModelChunk* chunk)
{
    Init(chunk, 0, 0);
}

inline void ccModel::HitEnable(int type)
{
    if (hit) {
        hit->HitEnable(0);
        hit->type = type;
    }
}

inline void ccModel::SetHitMatrix(ccCoord* coord)
{
    if (hit) {
        coord->UpdateLWMatrix();
        sceVu0CopyMatrix(hit->rm, coord->lwMatrix);
        sceVu0InversMatrix(hit->im, coord->lwMatrix);
    }
}

inline void ccModel::SetHitMatrix(float m[4][4])
{
    if (hit) {
        sceVu0CopyMatrix(hit->rm, m);
        sceVu0InversMatrix(hit->im, m);
    }
}

inline void ccOmniLight::SetColor(unsigned int col, float rate)
{
    ccSetColor(color, col, rate);
}

inline ccDistantLight::ccDistantLight()
    : ccLight(1, 0)
{
    Init(0);
}

void ccModelDmaData_SetDmaTag(ccMmat* mmat, unsigned short type);
void sceVu0InversMatrix2(sceVu0FMATRIX m0, sceVu0FMATRIX m2);

inline void RemoveLight(ccLight* l)
{
    ccLight* p = l;

    cc3d->lightGrp.DelGrp(p);
}

inline void SetFrameMatrix(ccCoord* c, sceVu0FMATRIX m)
{
    sceVu0CopyMatrix(c->matrix, m);
    c->matCalcSW = 1;
}

// Derived frames defer the world value
inline void SetFrameTransparency(ccCoord* c, float t)
{
    c->localtp = t;
    if (c->flag & 1) {
        c->flag |= 4;
    }
    else {
        c->worldtp = t;
    }
}

inline void ChangeTexOf(ccObj* o, ccTexChunk* t, ccTexChunk* c)
{
    if (o->model) {
        o->model->ChangeTex(t, c);
    }
}

#ifdef LIBCC3D_IMPL
class ccModel_ModelD0 {
public:
    /* 0x00 */ sceDmaTag callTag;
    /* 0x10 */ unsigned int vif0[8];
}; /* size 0x30 */

class ccModel_ModelD1 {
public:
    /* 0x00 */ sceDmaTag nextTag;
}; /* size 0x10 */

class ccModel_ModelPacket {
public:
    /* 0x00 */ ccModel_ModelD0 d0;
    /* 0x30 */ ccModel_ModelD1 d1;
}; /* size 0x40 */

class ccModel_MaterialPacket {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ ulong gtag0[2];
    /* 0x20 */ ulong gtagData[8][2];
    /* 0xA0 */ unsigned int vtag0[12];
}; /* size 0xd0 */

class ccModel_MatrixD0 {
public:
    /* 0x000 */ sceDmaTag nextTag;
    /* 0x010 */ ulong gtag0[2];
    /* 0x020 */ ulong gtagData[1][2];
    /* 0x030 */ unsigned int vtag0[4];
    /* 0x040 */ sceVu0FMATRIX localScreen;
    /* 0x080 */ sceVu0FMATRIX lightColor;
    /* 0x0C0 */ sceVu0FMATRIX localLight;
    /* 0x100 */ sceVu0FVECTOR clipMin;
    /* 0x110 */ sceVu0FVECTOR clipMax;
    /* 0x120 */ float fogMin;
    /* 0x124 */ float fogMax;
    /* 0x128 */ float fogB;
    /* 0x12C */ float fogA;
    /* 0x130 */ sceVu0FVECTOR scissorMin;
    /* 0x140 */ sceVu0FVECTOR scissorMax;
    /* 0x150 */ unsigned int vtag1[4];
}; /* size 0x160 */

class ccModel_MatrixD1 {
public:
    /* 0x00 */ sceDmaTag nextTag;
}; /* size 0x10 */

class ccModel_MatrixPacket {
public:
    /* 0x000 */ ccModel_MatrixD0 d0;
    /* 0x160 */ ccModel_MatrixD1 d1;
}; /* size 0x170 */

class ccEffPac0 {
public:
    /* 0x000 */ sceDmaTag nextTag1;
    /* 0x010 */ sceDmaTag nextTag2;
    /* 0x020 */ unsigned int vif0[4];
    /* 0x030 */ sceVu0FMATRIX matrix;
    /* 0x070 */ float scaleX;
    /* 0x074 */ float scaleY;
    /* 0x078 */ float rotsin;
    /* 0x07C */ float rotcos;
    /* 0x080 */ sceVu0FVECTOR fogInfo;
    /* 0x090 */ sceGifTag gtag0;
    /* 0x0A0 */ sceGsAlpha alpha;
    /* 0x0A8 */ ulong alphaAdrs;
    /* 0x0B0 */ sceGsTest test;
    /* 0x0B8 */ ulong testAdrs;
    /* 0x0C0 */ sceGsTexflush texflush;
    /* 0x0C8 */ ulong texflushAdrs;
    /* 0x0D0 */ sceGsTex0 tex0;
    /* 0x0D8 */ ulong tex0Adrs;
    /* 0x0E0 */ sceGsTex1 tex1;
    /* 0x0E8 */ ulong tex1Adrs;
    /* 0x0F0 */ sceGsMiptbp1 miptbp1;
    /* 0x0F8 */ ulong miptbp1Adrs;
    /* 0x100 */ sceGsClamp clamp;
    /* 0x108 */ ulong clampAdrs;
    /* 0x110 */ sceGsRgbaq rgbaq;
    /* 0x118 */ ulong rgbaqAdrs;
    /* 0x120 */ sceGsFogcol fogcol;
    /* 0x128 */ ulong fogcolAdrs;
    /* 0x130 */ sceGsZbuf zbuf;
    /* 0x138 */ ulong zbufAdrs;
    /* 0x140 */ sceGifTag gtag1;
    /* 0x150 */ unsigned int vif1[8];
    /* 0x170 */ unsigned int uv0;
    /* 0x174 */ unsigned int uv1;
    /* 0x178 */ unsigned int uv2;
    /* 0x17C */ unsigned int uv3;
    /* 0x180 */ unsigned int vif2[2];
    /* 0x188 */ float x0;
    /* 0x18C */ float y0;
    /* 0x190 */ float x1;
    /* 0x194 */ float y1;
    /* 0x198 */ float x2;
    /* 0x19C */ float y2;
    /* 0x1A0 */ float x3;
    /* 0x1A4 */ float y3;
    /* 0x1A8 */ unsigned int vif3[2];
}; /* size 0x1B0 */
#endif

#endif
