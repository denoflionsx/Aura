#include "portability.h"
#ifndef LIBCCS_H
#define LIBCCS_H

#include "system/libcc3d.h"
#include "system/shadow.h"
#include "system/syshelper.h"

class ccChunkBasis;

class ccAnm;
class ccAnmChunk;
class ccAnmIndex;
class ccAnmModifyMatAll;
class ccAnmNote;
class ccBboxChunk;
class ccCam;
class ccCamChunk;
class ccChunkIndex;
class ccChunkSearchResult;
class ccClumpChunk;
class ccClutChunk;
class ccCpathIndex;
class ccDrawEnv;
class ccDummyPosChunk;
class ccDummyPosRotChunk;
class ccEffChunk;
class ccExtObjChunk;
class ccHitChunk;
class ccLayer;
class ccLayerChunk;
class ccLayerChunkTbl;
class ccLightChunk;
class ccMaterialChunk;
class ccModelChunk;
class ccObj;
class ccObjChunk;
class ccPartChunk;
class ccStreamDrawLayer;
class ccStreamDrawLayerList;
class ccStreamReader;
class ccStreamShadow;
class ccTexChunk;
class ccTscb;
class ccMmatChunk;
class ccVertexMinMum;
#ifdef PC_PORT
struct ccStreamInterp;
#endif

class CCS_DEBUG_CAM {
public:
    /* 0x00 */ sceVu0FMATRIX mat;
    /* 0x40 */ float spd;
}; /* size 0x50 */

class ccAnmIndex {
public:
    /* 0x00 */ void* work;
    /* 0x04 */ void* subst;
    /* 0x08 */ unsigned short ccstag;
    /* 0x0A */ unsigned char flag;
}; /* size 0xc */

class ccAnmModifyMat {
public:
    /* 0x00 */ ccMaterial** substTbl;
    /* 0x04 */ signed short substNum;
    /* 0x08 */ char (*name)[30];
}; /* size 0xC */

class ccAnmModifyMatAll {
public:
    /* 0x00 */ ccMaterial** substTbl;
    /* 0x04 */ short modifyMatNum;
    /* 0x06 */ short matNum;
    /* 0x08 */ ccAnmModifyMat modifyMatTbl[0];
}; /* size 0x8 */

class ccBboxChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccBboxChunk* next;
    /* 0x0C */ ccChunkIndex* modelIndex;
    /* 0x10 */ ccBbox bbox;
}; /* size 0x40 */

class ccHitChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccHitChunk* next;
    /* 0x0C */ ccChunkIndex* modelIndex;
    /* 0x10 */ HIT_MODEL* hitModel;
}; /* size 0x14 */

class ccLayerChunkTbl {
public:
    /* 0x00 */ unsigned short chunkNum;
    /* 0x02 */ unsigned short layerChunkNum;
    /* 0x04 */ unsigned short shadowChunkNum;
    /* 0x08 */ ccShadowChunk* defaultShadowChunk;
    /* 0x0C */ ccLayerChunk* defaultLayerChunk;

    ccLayerChunkTbl(unsigned int lnum, unsigned int snum)
    {
        chunkNum = lnum + snum;
        layerChunkNum = lnum;
        shadowChunkNum = snum;
        defaultLayerChunk = 0;
        defaultShadowChunk = 0;
    }

    ~ccLayerChunkTbl();
}; /* size 0x10 */

class ccStreamDrawObj {
public:
    /* 0x00 */ ccStreamDrawObj* next;
    /* 0x04 */ ccCoord* coord;
    /* 0x08 */ ccStreamShadow* shadow;

    ccStreamDrawObj(ccCoord* c, ccStreamShadow* s)
    {
        next = 0;
        coord = c;
        shadow = s;
    }
}; /* size 0xc */

class ccStreamDrawLayer {
public:
    /* 0x00 */ ccStreamDrawLayer* next;
    /* 0x04 */ ccLayer* layer;
    /* 0x08 */ ccStreamDrawObj* root;

    ccStreamDrawLayer(ccLayer* l)
    {
        next = 0;
        layer = l;
        root = 0;
    }

    ~ccStreamDrawLayer()
    {
        ccStreamDrawObj* nxt;
        ccStreamDrawObj* now;

        for (now = root; now; now = nxt) {
            nxt = now->next;
            delete now;
        }

        root = 0;
    }
}; /* size 0xc */

class ccStreamDrawLayerList {
public:
    /* 0x00 */ ccStreamDrawLayer* root;

    ccStreamDrawLayerList()
    {
        root = 0;
    }

    ~ccStreamDrawLayerList();
    void Draw();
    void SetTransparency(float t);
    void OffFlip();
    void OnFlip();
}; /* size 0x4 */

class ccStreamShadow : public ccShadowPacket {
public:
    /* 0x160 */ sceVu0FVECTOR dirc;
    /* 0x170 */ float length;
    /* 0x174 */ float alpha;

    ccStreamShadow(ccShadowChunk* chunk, ccView* view)
        : ccShadowPacket(chunk, view)
    {
        alpha = 0.0f;
        length = chunk->length;
        VU_STORE_VF0(dirc);
    }
}; /* size 0x180 */

class ccStream {
public:
    /* 0x00 */ ccStream* next;
    /* 0x04 */ ccStream* grpNext;
    /* 0x08 */ char ccsName[32];
    /* 0x28 bit 0 */ unsigned int chunkFlag : 1;
    /* 0x28 bit 1 */ unsigned int shadowChunkFlag : 1;
    /* 0x2C */ ccCpathIndex* cpathIndex;
    /* 0x30 */ ccChunkIndex* chunkIndex;
    /* 0x34 */ unsigned int cpathIndexNum;
    /* 0x38 */ unsigned int chunkIndexNum;
    /* 0x3C */ unsigned int* sceneSizeTbl;
    /* 0x40 */ unsigned int* sceneTbl;
    /* 0x44 */ unsigned int sceneNum;
#ifdef PC_PORT
    /* 0x48 */ upointer* frameOffsetTbl;
#else
    /* 0x48 */ unsigned int* frameOffsetTbl;
#endif
    /* 0x4C */ ccTscb* sceneTscb;
    /* 0x50 */ ccObj* cnoObjRoot;
    /* 0x54 */ void* cnoCameraRoot;
    /* 0x58 */ ccBboxChunk* bboxChunkRoot;
    /* 0x5C */ ccClumpChunk* clumpChunkRoot;
    /* 0x60 */ ccTexChunk* texChunkRoot;
    /* 0x64 */ ccLightChunk* lightChunkRoot;
    /* 0x68 */ ccMaterialChunk* materialChunkRoot;
    /* 0x6C */ ccObjChunk* objChunkRoot;
    /* 0x70 */ ccExtObjChunk* extObjChunkRoot;
    /* 0x74 */ ccModelChunk* modelChunkRoot;
    /* 0x78 */ ccCamChunk* camChunkRoot;
    /* 0x7C */ ccClutChunk* clutChunkRoot;
    /* 0x80 */ ccEffChunk* effChunkRoot;
    /* 0x84 */ ccHitChunk* hitChunkRoot;
    /* 0x88 */ ccAnmChunk* anmChunkRoot;
    /* 0x8C */ ccPartChunk* partChunkRoot;
    /* 0x90 */ ccDummyPosChunk* dummyPointChunkRoot;
    /* 0x94 */ ccDummyPosRotChunk* dummyPosRotChunkRoot;
    /* 0x98 */ ccLayerChunkTbl* layerChunkTbl;
    /* 0x9C */ ccAnmIndex* anmIndex;
    /* 0xA0 */ ccAnm* anm;
    /* 0xA4 */ ccStreamReader* readBuff;
    /* 0xA8 */ void (*funcNoteProcess)(ccAnmNote*);
    /* 0xAC */ ccStreamDrawLayerList* drawLayerList;
    /* 0xB0 */ ccAnmModifyMatAll* modifyMat;
    /* 0xB4 */ ccAnmNote* noteRoot;
    /* 0xB8 */ ccStreamReader* reader;
    /* 0xC0 */ CCS_DEBUG_CAM debugCam;
    /* 0x110 */ sceVu0FVECTOR camRot;
    /* 0x120 */ sceVu0FVECTOR camPos;
    /* 0x130 */ ccCam* cptr;
    /* 0x140 */ sceVu0FVECTOR ambient;
    /* 0x150 */ ccStreamShadow* defaultShadow;
    /* 0x154 */ ccLayer* defaultLayer;
    /* 0x158 */ ccDrawEnv* drawEnv;
    /* 0x15C */ void* loadData;
    /* 0x160 */ void* dataTop;
    /* 0x164 */ unsigned int frameNow;
    /* 0x168 */ unsigned int frameEnd;
    /* 0x16C */ unsigned int frameMax;
    /* 0x170 */ signed short frameSpd;
    /* 0x172 */ signed short frameCnt;
    /* 0x174 */ unsigned int* setupDataStart;
    /* 0x178 */ unsigned int* frameDataStart;
    /* 0x17C */ unsigned short ctrl;
    /* 0x17E */ unsigned short state;
    /* 0x180 */ unsigned short error;
    /* 0x182 */ unsigned short section;
    /* 0x184 */ unsigned short version;
    /* 0x186 */ unsigned short dupFlag;
    /* 0x188 */ unsigned short overCheck;
#ifdef PC_PORT
    ccStreamInterp* interp;
    float interpAlpha;
#endif

    ccStream(ccStreamReader* rb);
    ~ccStream();
    void DecodeSetup();
    void EndScene();
    void InitScene(ccLayer* layer, ccDrawEnv* env);
    ccTscb* PlayScene(unsigned int pri, void* func, unsigned int flag);
    static ccStream* GetCCSAdrs(const char* name);
    ccChunkBasis* GetChunkAdrsF(const char* name, int f);
    void* GetSubstAdrsF(const char* name, int f);
    void Init(ccStreamReader* reader);
    static ccStream* GetCCSAdrsNE(const char* name);
    static ccStream* GetCCSAdrs(ccStream* check);
    void DelBboxChunk(ccBboxChunk* chunk);
    void DelModelChunk(ccModelChunk* chunk);
    void DelClumpChunk(ccClumpChunk* chunk);
    void DelPartChunk(ccPartChunk* chunk);
    void DelObjChunk(ccObjChunk* chunk);
    void DelEffChunk(ccEffChunk* chunk);
    void DelHitChunk(ccHitChunk* chunk);
    void DelMaterialChunk(ccMaterialChunk* chunk);
    void DelCamChunk(ccCamChunk* chunk);
    void DelLightChunk(void* chunk);
    void GetChunkAdrs(const char* name, ccChunkSearchResult* result);
    void PlaySceneMain(ccTscb* tscb, void* func, unsigned int flag);
    void NoteProcess();
    void DrawScene();
    void ResetScene();
    void CompleteIndexChunkAdrs();
    void CompleteChunkAdrs();
    void CompleteChunk();
    void CompleteSubst();
    void CompleteDecodeSetup();
    void DecodeHeaderSection();
    void DecodeIndexSection();
    void DecodeSetupSection();
    void DeleteAnmIndex();
    void DelSceneObject();
    void PrtDebugStatus(int lx, int ly);
    void MakeAnimeIndex(ccAnmChunk* anmChunk);
    void DecodeFrameSection();
    void Decode_Setup();
    void Decode_FBPage();
    void Decode_FBRect();
    void Decode_BltGrp();
    void Decode_Bbox();
    void Decode_Mmat02(ccModelChunk*, ccMmatChunk*, unsigned short, ccVertexMinMum&);
    void Decode_Mmat01(ccModelChunk*, ccMmatChunk*, unsigned short, ccVertexMinMum&);
    void Decode_Model();
    void Decode_Anime();
    void Decode_Clump();
    void Decode_Particle();
    void Decode_Shadow();
    void Decode_Morpher();
    void Decode_Layer();
    void Decode_Obj2();
    void Decode_Obj();
    void Decode_ExtObj();
    void Decode_Eff();
    void Decode_Hit();
    void Decode_Material();
    void Decode_Camera();
    void Decode_Light();
    void Decode_DummyPos();
    void Decode_DummyPosRot();
    void Decode_Clut();
    void Decode_Texture();
    void Decode_Pcm();
    unsigned int DecodeFrameChunk(unsigned int, unsigned int, int);
    void Decode_Frame();
    unsigned int DecodeF_Top();
    void DecodeF_Pcm();
    void DecodeF_Material();
    void DecodeF_Morpher();
    void DecodeF_Shadow();
    void DecodeF_Obj();
    void DecodeF_Camera();
    void DecodeF_Ambient();
    void DecodeF_DistantLight();
    void DecodeF_DirectLight();
    void DecodeF_SpotLight();
    void DecodeF_OmniLight();
    void DecodeF_Note(unsigned int);
    void DecodeF_ModelVertex();
    void DecodeF_ModelNormal();
#ifdef PC_PORT
    void InterpInit();
    void InterpDestroy();
    void InterpReset();
    void InterpBeginFrame();
    void InterpEndFrame();
    int InterpApply(float t);
#endif
    ccChunkIndex* GetChunkIndex(unsigned int id)
    {
        return &chunkIndex[id];
    }
}; /* size 0x190 */
#ifndef PC_PORT
typedef char check_size_ccStream[sizeof(ccStream) == 0x190 ? 1 : -1];
#endif

inline ccClump::ccClump(ccStream* ccsc, const char* name)
{
    Init(static_cast<ccClumpChunk*>(ccsc->GetChunkAdrsF(name, 0)));
}

inline ccObj::ccObj(ccStream* ccsc, const char* name)
{
    Init((ccObjChunk*)ccsc->GetChunkAdrsF(name, 0), 0, 0);
}

inline ccEff::ccEff(ccStream* stream, const char* name, int n)
{
    Init((ccEffChunk*)stream->GetChunkAdrsF(name, 0), n);
}

inline void* GetChunk(ccStream* s, char* name)
{
    return s->GetChunkAdrsF(name, 0);
}

#endif
