// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1198 after 242
#pragma name_counter 1294 after 335
#pragma name_counter 2303 after 1311
#pragma name_counter 3484 after 2301

#include "cchalt.h"
#include "math.h"
#include <stdlib.h>
#include <string.h>
#include "system/anmctrl.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysblt.h"
#include "system/sysframe.h"
#include "system/syslayer.h"
#include "system/libhit.h"
#include "system/shadow.h"
#include "system/sysview.h"
#include "system/sysmem.h"
#include "system/system.h"
#include "system/syspcm.h"

extern const ulong alphaBlendTbl[];

#pragma optimization_level 4

// Unused; retail's link dropped them
int __monum;
int __model;

class ccObj2Chunk : public ccChunkBasis {
public:
    /* 0x08 */ ccChunkIndex* modifierIndex;
    /* 0x0C */ ccChunkIndex* layerIndex;
    /* 0x10 */ ccChunkIndex* slayerIndex;
    /* 0x14 */ unsigned int succession;
}; /* size 0x18 */

class SLightWork {
public:
    sceVu0FVECTOR trans;
    sceVu0FMATRIX rot;
    sceVu0FVECTOR color;
    sceVu0FVECTOR dirc;
    float inten;
    float fards;
    float farde;
    float hotsp;
    float falof;
};

class ccsVertex {
public:
    short x;
    short y;
    short z;
}; /* size 0x6 */

inline ulong FogPrim(ulong prim, ulong sw)
{
    return (prim & ~0x20) | ((sw & 0xFFFF) << 5);
}

// VU1 skinned-model entry points, from ccInitDL.dsm
extern unsigned int mc03b_DrawModel0[];
extern unsigned int mc03b_DrawModel1[];
extern unsigned int mc03m_DrawModel0[];
extern unsigned int mc03m_DrawModel1[];

extern void (*funcDefaultNoteProcess)(ccAnmNote*);

void ccSetHitData(HIT_POLYGON* hit, sceVu0FVECTOR* vt, int, unsigned int attlibute)
{
    sceVu0FVECTOR t;
    unsigned short d;
    unsigned int nd;





    sceVu0CopyVector(hit->vp1, vt[0]);
    sceVu0CopyVector(hit->vp2, vt[1]);
    sceVu0CopyVector(hit->vp3, vt[2]);
    hit->vp3[3] = 1.0f;
    hit->vp2[3] = 1.0f;
    hit->vp1[3] = 1.0f;


    hit->xmin = hit->vp1[0];
    if (hit->vp2[0] < hit->xmin) {
        hit->xmin = hit->vp2[0];
    }
    if (hit->vp3[0] < hit->xmin) {
        hit->xmin = hit->vp3[0];
    }
    hit->ymin = hit->vp1[1];
    if (hit->vp2[1] < hit->ymin) {
        hit->ymin = hit->vp2[1];
    }
    if (hit->vp3[1] < hit->ymin) {
        hit->ymin = hit->vp3[1];
    }
    hit->zmin = hit->vp1[2];
    if (hit->vp2[2] < hit->zmin) {
        hit->zmin = hit->vp2[2];
    }
    if (hit->vp3[2] < hit->zmin) {
        hit->zmin = hit->vp3[2];
    }
    hit->xmax = hit->vp1[0];
    if (!(hit->vp2[0] <= hit->xmax)) {
        hit->xmax = hit->vp2[0];
    }
    if (!(hit->vp3[0] <= hit->xmax)) {
        hit->xmax = hit->vp3[0];
    }
    hit->ymax = hit->vp1[1];
    if (!(hit->vp2[1] <= hit->ymax)) {
        hit->ymax = hit->vp2[1];
    }
    if (!(hit->vp3[1] <= hit->ymax)) {
        hit->ymax = hit->vp3[1];
    }
    hit->zmax = hit->vp1[2];
    if (!(hit->vp2[2] <= hit->zmax)) {
        hit->zmax = hit->vp2[2];
    }
    if (!(hit->vp3[2] <= hit->zmax)) {
        hit->zmax = hit->vp3[2];
    }

    makeNormal(hit->vp1, hit->vp2, hit->vp3, hit->nv);


    sceVu0CopyVector(t, hit->nv);
    t[2] = 0.0f;
    d = static_cast<unsigned int>((32768.0f * (3.1415927f + atan2f(hit->nv[2], sqrtf(sceVu0InnerProduct(t, t))))) / 3.1415927f - 32768.0f);


    if (d > 0x1C00 && d < 0x6400) {
        nd = 0x20000000;
    }
    else if (d > 0xA000 && d < 0xE000) {
        nd = 0x80000000;
    }
    else {
        nd = 0x40000000;
    }
    hit->attlibute = (attlibute & 0x1FFFFFFF) | nd;


    sceVu0SubVector(hit->dv1, hit->vp2, hit->vp1);
    hit->dv1[3] = 1.0f;
    hit->dvs[0] = sqrtf(sceVu0InnerProduct(hit->dv1, hit->dv1));
    sceVu0Normalize(hit->dv1, hit->dv1);

    sceVu0SubVector(hit->dv2, hit->vp3, hit->vp2);
    hit->dv2[3] = 1.0f;
    hit->dvs[1] = sqrtf(sceVu0InnerProduct(hit->dv2, hit->dv2));
    sceVu0Normalize(hit->dv2, hit->dv2);

    sceVu0SubVector(hit->dv3, hit->vp1, hit->vp3);
    hit->dv3[3] = 1.0f;
    hit->dvs[2] = sqrtf(sceVu0InnerProduct(hit->dv3, hit->dv3));
    sceVu0Normalize(hit->dv3, hit->dv3);


    hit->d = -1.0f * sceVu0InnerProduct(hit->nv, hit->vp1);
}

static inline u_long128* TextureDataOf(ccTexChunk* chunk, int j)
{
    return chunk->bltData ? chunk->bltData[j].dataAdrs : 0;
}

static inline void* SubstOf(ccStream* stream, unsigned int id)
{
    return stream->anmIndex ? stream->anmIndex[id].subst : 0;
}

static inline ccChunkIndex* OptionalChunkIndexOf(ccStream* stream, unsigned int id)
{
    return id ? &stream->chunkIndex[id] : 0;
}

// FAKEMATCH
static int DroppedCount()
{
    return ccSys->count;
}

void ccStream::DecodeHeaderSection()
{
    int i;

    readBuff->ReadStruct(ccsName, sizeof(ccsName));


    version = readBuff->ReadU16();
    readBuff->ReadPadding(4);

    if (version < 0x90) {






        ccHalt();
    }










    frameMax = readBuff->ReadU32();

    sceneNum = readBuff->ReadU32();
    if (sceneNum) {
        sceneSizeTbl = (unsigned int*)ccMalloc(sceneNum * sizeof(unsigned int));
        for (i = 0; i < sceneNum; i++) {
            sceneSizeTbl[i] = readBuff->ReadU32();
        }
    }
    else {
        sceneSizeTbl = 0;
    }

    state |= 1;
}

void ccStream::DecodeIndexSection()
{
    unsigned int l_cpathIndexNum;
    unsigned int l_chunkIndexNum;
    ccCpathIndex* l_cpathIndex;
    ccChunkIndex* l_chunkIndex;
    int i;
    int n;
    l_cpathIndexNum = readBuff->ReadU32();
    l_chunkIndexNum = readBuff->ReadU32();
    l_cpathIndex = (ccCpathIndex*)ccMalloc(l_cpathIndexNum * sizeof(ccCpathIndex));
    l_chunkIndex = (ccChunkIndex*)ccMalloc(l_chunkIndexNum * sizeof(ccChunkIndex));






    for (i = 0; i < l_cpathIndexNum; i++) {
        int j;
        readBuff->ReadStruct(l_cpathIndex[i].name, 32);

        for (j = 0; j < 32; j++) {
            if (!l_cpathIndex[i].name[j]) {
                break;
            }
        }
        for (; j < 32; j++) {
            l_cpathIndex[i].name[j] = 0;
        }
    }


    for (i = 0; i < l_chunkIndexNum; i++) {
        int j;


        l_chunkIndex[i].chunk = (ccChunkBasis*)4;
        l_chunkIndex[i].subst = 0;
        l_chunkIndex[i].anmIndex = 0;
        l_chunkIndex[i].ccstag = 0;
        readBuff->ReadStruct(l_chunkIndex[i].name, 30);
        n = readBuff->ReadU16();
        l_chunkIndex[i].path = l_cpathIndex[n].name;
        // Zero-fills the whole 32-byte slot, past the 30-byte name
#ifdef PC_PORT
        char* slot = (char*)l_chunkIndex[i].name; // (the slot's bytes: the name and the padding after it)
        for (j = 0; j < 32; j++) {
            if (!slot[j]) {
                break;
            }
        }
        for (; j < 32; j++) {
            slot[j] = 0;
        }
#else
        for (j = 0; j < 32; j++) {
            if (!l_chunkIndex[i].name[j]) {
                break;
            }
        }
        for (; j < 32; j++) {
            l_chunkIndex[i].name[j] = 0;
        }
#endif
    }


    l_chunkIndex[0].name[0] = 0;
    l_chunkIndex[0].chunk = 0;

















    cpathIndex = l_cpathIndex;
    chunkIndex = l_chunkIndex;
    cpathIndexNum = l_cpathIndexNum;
    chunkIndexNum = l_chunkIndexNum;
}

void ccStream::DecodeSetupSection()
{
    upointer dp;
    unsigned short ccstag;


    section = 1;

    while (section == 1) {







        dp = (upointer)readBuff->GetReadPointer();
        ccstag = readBuff->ReadU16();
        readBuff->ReadU16();
        readBuff->ReadU32();
        switch (ccstag) {
        case 0x2200:
            Decode_Pcm();
            break;
        case 0x1000:

            Decode_BltGrp();
            break;
        case 0x1800:

            Decode_Shadow();
            break;
        case 0x1900:

            Decode_Morpher();
            break;
        case 0x1700:

            Decode_Layer();
            break;
        case 0x1200:

            Decode_FBPage();
            break;
        case 0x1100:

            Decode_FBRect();
            break;
        case 0x3:

            Decode_Setup();
            break;
        case 0x700:

            Decode_Anime();
            break;
        case 0xC00:

            Decode_Bbox();
            break;
        case 0xD00:

            Decode_Particle();
            break;
        case 0x100:

            Decode_Obj();
            break;
        case 0x2000:

            Decode_Obj2();
            break;
        case 0xA00:

            Decode_ExtObj();
            break;
        case 0xE00:

            Decode_Eff();
            break;
        case 0xB00:

            Decode_Hit();
            break;
        case 0x800:

            Decode_Model();
            break;
        case 0x900:

            Decode_Clump();
            break;
        case 0x500:

            Decode_Camera();
            break;
        case 0x200:

            Decode_Material();
            break;
        case 0x600:

            Decode_Light();
            break;
        case 0x1300:

            Decode_DummyPos();
            break;
        case 0x1400:

            Decode_DummyPosRot();
            break;
        case 0x300:

            Decode_Texture();
            break;
        case 0x400:

            Decode_Clut();
            break;
        case 5:

            Decode_Frame();
            if (readBuff->buffType == 2 || readBuff->buffType == 1) {

                frameDataStart = (unsigned int*)dp;
            }
            CompleteDecodeSetup();
            section = 2;
            state |= 2;
            return;
        default:





            ccHalt();
            break;
        }
    }
}

void ccStream::Decode_Setup()
{
}

void ccStream::Decode_FBPage()
{
    CCSTRM_FB_PAGE s0[1];
    CCSTRM_FB_PAGE_INFO s1[1];
    int i;








    readBuff->ReadStruct(s0, sizeof(s0));



    GetChunkIndex(s0->myID)->ccstag = 0x1200;

    for (i = 0; i < s0->infoNum; i++) {
        readBuff->ReadStruct(s1, sizeof(s1));
    }
}

void ccStream::Decode_FBRect()
{
    CCSTRM_FB_RECT s0[1];









    readBuff->ReadStruct(s0, sizeof(s0));



    GetChunkIndex(s0->myID)->ccstag = 0x1100;
}

void ccStream::Decode_BltGrp()
{
    CCSTRM_BLT_GRP s0[1];
    int i;
    ccChunkIndex* index;







    readBuff->ReadStruct(s0, sizeof(s0));


    index = GetChunkIndex(s0->myID);
    index->ccstag = 0x1000;
    index->chunk = 0;


    for (i = 0; i < s0->texNum; i++) {
        readBuff->ReadU32();
    }
}

void ccStream::Decode_Bbox()
{
    CCSTRM_BBOX s[1];
    ccBboxChunk* chunk;
    ccChunkIndex* index;
    ccChunkIndex* model;






    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);
    model = GetChunkIndex(s->modelID);









    if (!index->chunk || index->chunk == (ccChunkBasis*)4) {







        chunk = (ccBboxChunk*)ccMalloc(sizeof(ccBboxChunk));
        index->chunk = chunk;
        index->ccstag = 0xC00;



        chunk->next = bboxChunkRoot;
        bboxChunkRoot = chunk;


        chunk->index = index;
        chunk->modelIndex = model;
        chunk->bbox.vertex[0][0] = s->minX;
        chunk->bbox.vertex[1][0] = s->maxX;
        chunk->bbox.vertex[0][1] = s->minY;
        chunk->bbox.vertex[1][1] = s->maxY;
        chunk->bbox.vertex[0][2] = s->minZ;
        chunk->bbox.vertex[1][2] = s->maxZ;
        chunk->bbox.vertex[0][3] = chunk->bbox.vertex[1][3] = 1.0f;


        chunk->bbox.center[0] = (s->minX + s->maxX) / 2.0f;
        chunk->bbox.center[1] = (s->minY + s->maxY) / 2.0f;
        chunk->bbox.center[2] = (s->minZ + s->maxZ) / 2.0f;
        chunk->bbox.center[3] = 1.0f;
    }
}

// In words, for n vertices
static inline int ccMmatPacketSize(int n)
{
    return n == 0 ? 0 : n + 6 + (n + 1 + (n * 3 + 12));
}

// A word command follows the packed halfword vertex weights.
static inline unsigned int* ccMmatAlignWords(unsigned short* data)
{
    if (reinterpret_cast<upointer>(data) & 2) {
        *data++ = 0;
    }

    return reinterpret_cast<unsigned int*>(data);
}

void ccStream::Decode_Mmat02(ccModelChunk* model, ccMmatChunk* mmat, unsigned short, ccVertexMinMum& vmm)
{
    unsigned int* d32;
    unsigned int* vd32;
    unsigned int size;
    int i;
    int k;












    mmat->dmaTagData = 0;
    mmat->vertexData = 0;
    mmat->normalData = 0;
    mmat->colorData = 0;
    mmat->stData = 0;
    mmat->offsetTbl = 0;
    mmat->boneData = 0;
    mmat->bone2Id = 0;

    if (mmat->offsetNum) {
        static const int transAdrs[3] = { 0x118, 0x210, 0x308 };


















        class S {
        public:
            ccBoneData ofs[128];
            short onumTbl[2048];
            short vnumTbl[2048];
            sceVu0FVECTOR v0;
            sceVu0IVECTOR vi0;
            unsigned int* data;
            unsigned int offsetNum;
            unsigned int transNum;
            unsigned int tvnum;
            unsigned int tonum;
            ccDma gtag;
            float sc;
            int calAdrs;
        }* s = new S;
        unsigned int ofsNum;
        unsigned short* d16;
        short ocnt;













        s->sc = model->vertexScale / 256.0f;






        size = mmat->vertexNum + 13 + (mmat->offsetNum + 1 + ((mmat->offsetNum * 3 + 1) / 2 + 6 + mmat->offsetNum * 3));
        size += ((mmat->offsetNum * 3 + 1 + mmat->vertexNum * 3) / 248 + 1) * 20;
        size = size * 11 / 10;
        size = (size + 3) & ~3;


        s->data = (unsigned int*)ccMalloc(size * 4);
        mmat->csBoneData = s->data;
        mmat->csBoneSize = size / 4;





        s->offsetNum = mmat->offsetNum;
        s->transNum = -1;
        s->tvnum = 0;
        s->tonum = 0;
        vd32 = s->data;
        ofsNum = 0;
        for (k = 0; k < s->transNum; k++) {
            for (;;) {






                if (!ofsNum) {

                    do {
                        readBuff->ReadStruct(&s->ofs[s->tonum], sizeof(ccBoneData));
                        s->offsetNum--;
                        ofsNum++;
                    } while (!s->ofs[s->tonum++].flag);
                }
                else {
                    for (i = 0; i < ofsNum; i++) {
                        s->ofs[i] = s->ofs[s->tonum + i];
                    }
                    s->tvnum = 0;
                    s->tonum = ofsNum;
                }


                if (s->tonum * 3 + 1 + s->tvnum * 3 > 248) {
                    s->tonum -= ofsNum;

                    break;
                }
                if (!s->offsetNum) {

                    s->tvnum++;
                    s->transNum = k + 1;
                    ofsNum = 0;
                    break;
                }


                s->tvnum++;
                ofsNum = 0;
            }

            s->vnumTbl[k] = s->tvnum;
            s->onumTbl[k] = s->tonum;



            d32 = vd32;
            vd32 += s->tvnum + 13 + (s->tonum + 1 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3));










            *d32++ = 0x03000000 | transAdrs[k % 3];
            *d32++ = 0x02000000;
            *d32++ = 0x01000103;
            *d32++ = 0x05000000;
            *d32++ = 0x6900C001 | (s->tonum << 16);
            d16 = (unsigned short*)d32;
            ocnt = 0;
            for (i = 0; i < s->tonum; i++) {
                *d16++ = s->ofs[i].pow * 16;
                *d16++ = s->ofs[i].id * 4 + 20;
                if (!s->ofs[i].flag) {
                    ocnt++;
                }
                else {
                    d16[-3 * ocnt] = ocnt + 1;
                    ocnt = 0;
                }
                *d16++ = 1;
            }
            d32 = ccMmatAlignWords(d16);



            *d32++ = 0x68008002 | (s->tonum << 16);
            for (i = 0; i < s->tonum; i++) {

                if (vmm.minx > s->ofs[i].x) {
                    vmm.minx = s->ofs[i].x;
                }
                else if (s->ofs[i].x > vmm.maxx) {
                    vmm.maxx = s->ofs[i].x;
                }
                if (vmm.miny > s->ofs[i].y) {
                    vmm.miny = s->ofs[i].y;
                }
                else if (s->ofs[i].y > vmm.maxy) {
                    vmm.maxy = s->ofs[i].y;
                }
                if (vmm.minz > s->ofs[i].z) {
                    vmm.minz = s->ofs[i].z;
                }
                else if (s->ofs[i].z > vmm.maxz) {
                    vmm.maxz = s->ofs[i].z;
                }

                s->vi0[0] = s->ofs[i].x;
                s->vi0[1] = s->ofs[i].y;
                s->vi0[2] = s->ofs[i].z;
                sceVu0ITOF4Vector(s->v0, s->vi0);
                sceVu0ScaleVector(s->v0, s->v0, s->sc);
                *d32++ = *(unsigned int*)&s->v0[0];
                *d32++ = *(unsigned int*)&s->v0[1];
                *d32++ = *(unsigned int*)&s->v0[2];
            }
        }



        vd32 = s->data;
        for (k = 0; k < s->transNum; k++) {




            s->tvnum = s->vnumTbl[k];
            s->tonum = s->onumTbl[k];
            d32 = vd32 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3);

            vd32 += s->tvnum + 13 + (s->tonum + 1 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3));


            *d32++ = 0x6E008003 | (s->tonum << 16);
            for (i = 0; i < s->tonum; i++) {
                *d32++ = readBuff->ReadU32();
            }
        }



        vd32 = s->data;
        for (k = 0; k < s->transNum; k++) {




            s->tvnum = s->vnumTbl[k];
            s->tonum = s->onumTbl[k];
            d32 = vd32 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3) + (s->tonum + 1);


            vd32 += s->tvnum + 13 + (s->tonum + 1 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3));


            *d32++ = 0x01000404;
            *d32++ = 0x05000001;
            *d32++ = 0x20000000;
            *d32++ = 0x50505050;
            *d32++ = (s->tvnum << 16) | ((s->tonum * 3 + 1) | 0xC000) | 0x75000000;

            for (i = 0; i < s->tvnum; i++) {
                *d32++ = (readBuff->ReadU32() & 0x0FFF0FFF) * 16;
            }
        }



        vd32 = s->data;
        for (k = 0; k < s->transNum; k++) {


            s->tvnum = s->vnumTbl[k];
            s->tonum = s->onumTbl[k];
            d32 = vd32 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3) + (s->tonum + 1) + (s->tvnum + 5);



            vd32 += s->tvnum + 13 + (s->tonum + 1 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3));


            *d32++ = 0x05000000;
            *d32++ = 0x6C01C000;

            s->gtag.ul64[0] = (ulong)s->tvnum | 0x3000000000008000UL;
            s->gtag.ul64[1] = 0x512;
            *d32++ = s->gtag.ul32[0];
            *d32++ = s->gtag.ul32[1];
            *d32++ = s->gtag.ul32[2];
            *d32++ = s->tonum * 3 + 1;
        }



        vd32 = s->data;
        s->calAdrs = (spointer)mc03b_DrawModel0 >> 3;
        for (k = 0; k < s->transNum; k++) {


            s->tvnum = s->vnumTbl[k];
            s->tonum = s->onumTbl[k];
            d32 = vd32 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3) + (s->tonum + 1) + (s->tvnum + 5) + 6;




            vd32 += s->tvnum + 13 + (s->tonum + 1 + ((s->tonum * 3 + 1) / 2 + 6 + s->tonum * 3));



            *d32++ = 0x11000000;
            *d32++ = 0x14000000 | s->calAdrs;


            s->calAdrs = (spointer)mc03b_DrawModel1 >> 3;
        }




        while ((upointer)d32 & 15) {
            *d32++ = 0;
        }


        mmat->csBoneSize = ((char*)d32 - (char*)mmat->csBoneData) >> 4;


        if (size / 4 < mmat->csBoneSize) {
            ccHalt();
        }





































































































        delete s;
    }
    else {
        static const int transAdrs[3] = { 0x118, 0x210, 0x308 };

        class S {
        public:
            sceVu0FVECTOR v0;
            sceVu0IVECTOR vi0;
            ccDma gtag;
            unsigned int* data;
            ccsVertex vert;
            float sc;
            int vertexNum;
            int matrixAdrs;
            int calAdrs;
        } s[1];
        int i;
        int k;
        int vcnt;





























        s->vertexNum = mmat->vertexNum;
        s->sc = model->vertexScale / 256.0f;


        size = 1;
        size += s->vertexNum / 82 * 429;
        size += ccMmatPacketSize(s->vertexNum % 82);
        size = (size + 3) & ~3;

        s->data = (unsigned int*)ccMalloc(size * 4);
        *(u_long128*)&s->data[size - 4] = 0;




        mmat->csBoneData = s->data;
        mmat->csBoneSize = size / 4;


        s->matrixAdrs = readBuff->ReadU32();
        s->matrixAdrs = s->matrixAdrs * 4 + 20;













        *s->data = 0x01000103;
        s->data++;



        vd32 = s->data;
        k = 0;
        vcnt = s->vertexNum;
        while (vcnt > 0) {
            d32 = vd32;

            i = vcnt > 82 ? 82 : vcnt;
            vd32 += ccMmatPacketSize(i);
            vcnt -= i;









            *d32++ = 0x03000000 | transAdrs[k++ % 3];
            *d32++ = 0x02000000;
            *d32++ = 0x05000000;
            *d32++ = 0x6C01C000;

            s->gtag.ul64[0] = (ulong)i | 0x3000000000008000UL;
            s->gtag.ul64[1] = 0x512;
            *d32++ = s->gtag.ul32[0];
            *d32++ = s->gtag.ul32[1];
            *d32++ = s->gtag.ul32[2];
            *d32++ = s->matrixAdrs;
        }



        vd32 = s->data;
        vcnt = s->vertexNum;
        while (vcnt > 0) {




            k = vcnt > 82 ? 82 : vcnt;
            d32 = vd32 + 8;
            vd32 += ccMmatPacketSize(k);
            vcnt -= k;



            *d32++ = 0x05000000;
            *d32++ = 0x20000000;
            *d32++ = 0x40404040;
            *d32++ = 0x7800C001 | (k << 16);

            for (i = 0; i < k; i++) {
                s->vi0[0] = readBuff->ReadS16();
                s->vi0[1] = readBuff->ReadS16();
                s->vi0[2] = readBuff->ReadS16();


                if (vmm.minx > s->vi0[0]) {
                    vmm.minx = s->vi0[0];
                }
                else if (s->vi0[0] > vmm.maxx) {
                    vmm.maxx = s->vi0[0];
                }
                if (vmm.miny > s->vi0[1]) {
                    vmm.miny = s->vi0[1];
                }
                else if (s->vi0[1] > vmm.maxy) {
                    vmm.maxy = s->vi0[1];
                }
                if (vmm.minz > s->vi0[2]) {
                    vmm.minz = s->vi0[2];
                }
                else if (s->vi0[2] > vmm.maxz) {
                    vmm.maxz = s->vi0[2];
                }

                sceVu0ITOF4Vector(s->v0, s->vi0);
                sceVu0ScaleVector(s->v0, s->v0, s->sc);











                *d32++ = *(unsigned int*)&s->v0[0];
                *d32++ = *(unsigned int*)&s->v0[1];
                *d32++ = *(unsigned int*)&s->v0[2];
            }
        }
        readBuff->ReadPadding(4);



        vd32 = s->data;
        vcnt = s->vertexNum;
        while (vcnt > 0) {




            k = vcnt > 82 ? 82 : vcnt;
            d32 = vd32 + 8 + (k * 3 + 4);

            vd32 += ccMmatPacketSize(k);
            vcnt -= k;




            *d32++ = 0x6E008002 | (k << 16);
            for (i = 0; i < k; i++) {
                *d32++ = readBuff->ReadU32();
            }
        }



        vd32 = s->data;
        vcnt = s->vertexNum;
        while (vcnt > 0) {




            k = vcnt > 82 ? 82 : vcnt;
            d32 = vd32 + 8 + (k * 3 + 4) + (k + 1);


            vd32 += ccMmatPacketSize(k);
            vcnt -= k;


            *d32++ = 0x05000001;
            *d32++ = 0x20000000;
            *d32++ = 0x50505050;
            *d32++ = 0x7500C003 | (k << 16);

            for (i = 0; i < k; i++) {


                *d32++ = (readBuff->ReadU32() & 0x0FFF0FFF) * 16;
            }
        }



        s->calAdrs = (spointer)mc03m_DrawModel0 >> 3;
        vd32 = s->data;
        vcnt = s->vertexNum;
        while (vcnt > 0) {

            k = vcnt > 82 ? 82 : vcnt;
            d32 = vd32 + 8 + (k * 3 + 4) + (k + 1) + (k + 4);



            vd32 += ccMmatPacketSize(k);
            vcnt -= k;


            *d32++ = 0x11000000;
            *d32++ = 0x14000000 | s->calAdrs;
            s->calAdrs = (spointer)mc03m_DrawModel1 >> 3;
        }
    }
}

void ccStream::Decode_Mmat01(ccModelChunk*, ccMmatChunk* mmat, unsigned short type, ccVertexMinMum& vmm)
{
    unsigned int size;
    int i;

    if (type & 2) {
        ccHalt();
    }
    else {
        mmat->boneData = 0;
        mmat->offsetTbl = 0;
        mmat->bone2Id = 0;
    }

    mmat->stData = 0;
    if (!(type & 0x400)) {
        size = ccModelDmaST_GetUseSize(mmat->vertexNum);
        mmat->stData = static_cast<ccModelDmaST*>(ccMemalign(128, size));
        reinterpret_cast<u_long128*>(mmat->stData)[size / 16 - 1] = 0;
    }

    mmat->colorData = 0;
    if (!(type & 0x200)) {
        size = ccModelDmaColor_GetUseSize(mmat->vertexNum);
        mmat->colorData = static_cast<ccModelDmaColor*>(ccMemalign(128, size));
        reinterpret_cast<u_long128*>(mmat->colorData)[size / 16 - 1] = 0;
    }

    mmat->normalData = 0;
    if (!(type & 0x40)) {
        size = ccModelDmaNormal_GetUseSize(mmat->vertexNum);
        mmat->normalData = static_cast<ccModelDmaNormal*>(ccMemalign(128, size));
        reinterpret_cast<u_long128*>(mmat->normalData)[size / 16 - 1] = 0;
    }

    if (type & 2) {
        mmat->dmaTagSize = ccModelDmaTag_GetUseSize(mmat->vertexNum, type);
        mmat->dmaTagData = 0;
        mmat->vertexData = 0;
    }
    else {
        size = ccModelDmaVertex_GetUseSize(mmat->vertexNum);
        mmat->vertexData = static_cast<ccModelDmaVertex*>(ccMemalign(128, size));
        reinterpret_cast<u_long128*>(mmat->vertexData)[size / 16 - 1] = 0;
        size = ccModelDmaTag_GetUseSize(mmat->vertexNum, type);
        mmat->dmaTagSize = size;
        mmat->dmaTagData = static_cast<_sceDmaTag*>(ccMemalign(128, size));
        ccModelDmaTag_SetTag(mmat->dmaTagData, mmat->vertexNum, type);
        ccModelDmaTag_SetVertex(mmat->dmaTagData, mmat->vertexNum, type, mmat->vertexData);
        ccModelDmaTag_SetNormal(mmat->dmaTagData, mmat->vertexNum, type, mmat->normalData);
        ccModelDmaTag_SetColor(mmat->dmaTagData, mmat->vertexNum, type, mmat->colorData);
        ccModelDmaTag_SetST(mmat->dmaTagData, mmat->vertexNum, type, mmat->stData);
        for (i = 0; i < mmat->vertexNum; i++) {
            mmat->vertexData[i].x = readBuff->ReadS16();
            mmat->vertexData[i].y = readBuff->ReadS16();
            mmat->vertexData[i].z = readBuff->ReadS16();
            if (vmm.minx > mmat->vertexData[i].x) {
                vmm.minx = mmat->vertexData[i].x;
            }
            else if (mmat->vertexData[i].x > vmm.maxx) {
                vmm.maxx = mmat->vertexData[i].x;
            }

            if (vmm.miny > mmat->vertexData[i].y) {
                vmm.miny = mmat->vertexData[i].y;
            }
            else if (mmat->vertexData[i].y > vmm.maxy) {
                vmm.maxy = mmat->vertexData[i].y;
            }

            if (vmm.minz > mmat->vertexData[i].z) {
                vmm.minz = mmat->vertexData[i].z;
            }
            else if (mmat->vertexData[i].z > vmm.maxz) {
                vmm.maxz = mmat->vertexData[i].z;
            }
        }

        readBuff->ReadPadding(4);
    }

    if (!(type & 0x40)) {
        for (i = 0; i < mmat->vertexNum; i++) {
            reinterpret_cast<unsigned int*>(mmat->normalData)[i] = readBuff->ReadU32();
        }
    }

    if (!(type & 0x200)) {
        if (!(type & 1)) {
            for (i = 0; i < mmat->vertexNum; i++) {
                reinterpret_cast<unsigned int*>(mmat->colorData)[i] = readBuff->ReadU32();
            }
        }
        else {
            for (i = 0; i < mmat->vertexNum; i++) {
                readBuff->ReadU32();
            }
        }
    }

    if (!(type & 0x400)) {
        for (i = 0; i < mmat->vertexNum; i++) {
            reinterpret_cast<unsigned int*>(mmat->stData)[i] = readBuff->ReadU32();
        }
    }
}

void ccStream::Decode_Model()
{
    float vertexScale;
    unsigned short mtype;
    unsigned short flag;
    unsigned short mmatNum;
    short zoffs;
    ccModelChunk* chunk;
    ccMmatChunk* mmat;
    ccVertexMinMum vmm;
    ccChunkIndex* mmatIndex;
    int c;
    ccChunkIndex* index;

    index = GetChunkIndex(readBuff->ReadU32());
    vertexScale = readBuff->ReadFloat();
    mtype = readBuff->ReadU16();
    mmatNum = readBuff->ReadU16();
    flag = readBuff->ReadU16();
    zoffs = readBuff->ReadS16();
    readBuff->ReadU8();
    readBuff->ReadPadding(4);
    if (version < 0x100) {
        mtype &= 0xFF;
    }

    index->ccstag = 0x800;
    if (mmatNum == 0) {
        index->chunk = 0;
        return;
    }

    if (index->chunk && index->chunk != reinterpret_cast<ccChunkBasis*>(4)) {
        ccHalt();
    }

    chunk = static_cast<ccModelChunk*>(ccMalloc(sizeof(ccModelChunk) + mmatNum * sizeof(ccMmatChunk)));
    index->chunk = chunk;
    chunk->next = modelChunkRoot;
    modelChunkRoot = chunk;
    chunk->index = index;
    chunk->mmatNum = mmatNum;
    chunk->vertexScale = vertexScale;
    chunk->type = mtype;
    chunk->blendType = flag & 3;
    chunk->zoffs = zoffs;
    chunk->hitIndex = 0;
    chunk->objIndexTbl = 0;
    chunk->objIndexNum = 0;
    vmm.minx = vmm.miny = vmm.minz = 0x10000;
    vmm.maxx = vmm.maxy = vmm.maxz = -0x10000;
    for (mmat = chunk->mmat; mmat < chunk->mmat + mmatNum; mmat++) {
        if (chunk->type & 2) {
            mmatIndex = &chunkIndex[readBuff->ReadU32()];
            mmat->materialIndex = &chunkIndex[readBuff->ReadU32()];
            mmat->vertexNum = readBuff->ReadU32();
            mmat->boneNum = readBuff->ReadU32();
            mmat->offsetNum = readBuff->ReadU32();
            mmat->csBoneData = 0;
            mmat->csBoneSize = 0;
        }
        else if (chunk->type & 4) {
            mmatIndex = 0;
            mmat->materialIndex = &chunkIndex[readBuff->ReadU32()];
            mmat->vertexNum = readBuff->ReadU32();
            mmat->offsetNum = readBuff->ReadU32();
            mmat->boneNum = 0;
        }
        else {
            mmat->boneNum = 0;
            mmat->offsetNum = 0;
            mmat->csBoneData = 0;
            mmat->csBoneSize = 0;
            if (chunk->type & 8) {
                mmatIndex = 0;
                mmat->materialIndex = chunkIndex;
                mmat->vertexNum = 0;
            }
            else {
                mmatIndex = &chunkIndex[readBuff->ReadU32()];
                mmat->materialIndex = &chunkIndex[readBuff->ReadU32()];
                mmat->vertexNum = readBuff->ReadU32();
            }
        }

        if (mmatIndex) {
            mmatIndex->ccstag = 0;
            mmatIndex->chunk = 0;
        }

        if (mtype & 4) {
            Decode_Mmat02(chunk, mmat, chunk->type, vmm);
        }
        else if (chunk->type & 8) {
            DecodeShadowModel(mmat, index, readBuff, vmm);
        }
        else {
            Decode_Mmat01(chunk, mmat, chunk->type, vmm);
        }
    }

    if (mtype & 6) {
#ifdef PC_PORT
        // Doubled (a left shift of a negative value is undefined in C++; the EE shifts its bits)
        c = -((vmm.maxx - vmm.minx) >> 1);
        vmm.minx = vmm.minx * 2 + c;
        vmm.maxx = vmm.maxx * 2 + c;
        c = -((vmm.maxy - vmm.miny) >> 1);
        vmm.miny = vmm.miny * 2 + c;
        vmm.maxy = vmm.maxy * 2 + c;
        c = -((vmm.maxz - vmm.minz) >> 1);
        vmm.minz = vmm.minz * 2 + c;
        vmm.maxz = vmm.maxz * 2 + c;
#else
        c = -((vmm.maxx - vmm.minx) >> 1);
        vmm.minx = (vmm.minx << 1) + c;
        vmm.maxx = (vmm.maxx << 1) + c;
        c = -((vmm.maxy - vmm.miny) >> 1);
        vmm.miny = (vmm.miny << 1) + c;
        vmm.maxy = (vmm.maxy << 1) + c;
        c = -((vmm.maxz - vmm.minz) >> 1);
        vmm.minz = (vmm.minz << 1) + c;
        vmm.maxz = (vmm.maxz << 1) + c;
#endif
    }

    ccBbox_SetBox(&chunk->bbox, &vmm, chunk->vertexScale);
}

void ccStream::Decode_Anime()
{
    ccAnmChunk* chunk;
    unsigned int size;
    unsigned int frameMax;
    unsigned int* data;
    ccChunkIndex* index;







    index = GetChunkIndex(readBuff->ReadU32());
    frameMax = readBuff->ReadU32();
    size = readBuff->ReadU32();








    chunk = (ccAnmChunk*)ccMalloc(sizeof(ccAnmChunk) + size * 4);










    index->ccstag = 0x700;
    index->chunk = chunk;
    index->subst = 0;


    chunk->next = anmChunkRoot;
    anmChunkRoot = chunk;


    chunk->index = index;
    chunk->indexTbl = 0;
    chunk->indexNum = 0;
    chunk->parentTbl = 0;
    chunk->flag = 0;
    chunk->frameMax = frameMax;
    chunk->size = size;
    chunk->data = data = (unsigned int*)(chunk + 1);
    chunk->stream = this;
    chunk->ambient = 0x80000000;



    MakeAnimeIndex(chunk);
}

void ccStream::Decode_Clump()
{
    ccClumpChunk* chunk;
    unsigned int objNum;
    int i;
    ccChunkIndex* index;







    index = GetChunkIndex(readBuff->ReadU32());
    objNum = readBuff->ReadU16();
    readBuff->ReadPadding(4);




    chunk = (ccClumpChunk*)ccMalloc(sizeof(ccClumpChunk) + objNum * sizeof(ccChunkIndex*));












    chunk->index = index;
    chunk->parentTbl = 0;
    chunk->objNum = objNum;
    chunk->objIndexTbl = (ccChunkIndex**)(chunk + 1);
    chunk->shadowCheckFlag = 1;
    for (i = 0; i < objNum; i++) {
        chunk->objIndexTbl[i] = &chunkIndex[readBuff->ReadU32()];
    }


    index->ccstag = 0x900;
    index->chunk = chunk;
    index->subst = 0;



    if (chunk->objIndexTbl[0]->ccstag == 0xE00) {
        chunk->index->chunk = 0;
        DelClumpChunk(chunk);
        return;
    }
    chunk->next = clumpChunkRoot;
    clumpChunkRoot = chunk;
}

void ccStream::Decode_Particle()
{
    CCSTRM_PARTICLE s[1];
    ccChunkIndex* index;
    ccChunkIndex* parent;





    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);
    parent = GetChunkIndex(s->parentID);

    ccPartChunk* chunk;





    if (!index->chunk || (spointer)index->chunk == 4) {








        chunk = (ccPartChunk*)ccMalloc(sizeof(ccPartChunk));



        chunk->next = partChunkRoot;
        partChunkRoot = chunk;


        chunk->index = index;
        chunk->parentIndex = parent;


        index->chunk = chunk;
        index->ccstag = 0xD00;
    }
}

void ccStream::Decode_Shadow()
{
    class S {
    public:
        CCSTRM_SHADOW shd;
    } s[1];
    ccShadowChunk* chunk;
    ccChunkIndex* index;






    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->shd.myID);












    if (s->shd.myID) {
        if (index->chunk && reinterpret_cast<upointer>(index->chunk) != 4) {
            chunk = static_cast<ccShadowChunk*>(index->chunk);
        }
        else {
            chunk = static_cast<ccShadowChunk*>(ccMalloc(sizeof(*chunk)));


            chunk->index = index;


            index->ccstag = 0x1800;
            index->chunk = chunk;
            chunk->pri = 0;
        }
    }
    else {
        if (!layerChunkTbl) {

            CC_HALT();
        }
        chunk = layerChunkTbl->defaultShadowChunk;
    }
    chunk->buffx = s->shd.buffx;
    chunk->buffy = s->shd.buffy;
    chunk->buffw = s->shd.buffw;
    chunk->buffh = s->shd.buffh;
    chunk->zbuffx = s->shd.zbuffx;
    chunk->zbuffy = s->shd.zbuffy;
    chunk->multi = s->shd.multi;
    chunk->shift = s->shd.shift;
    chunk->length = s->shd.length;
}

ccLayerChunkTbl::~ccLayerChunkTbl()
{
    if (defaultLayerChunk) {
        delete defaultLayerChunk;
    }
    if (defaultShadowChunk) {
        delete defaultShadowChunk;
    }
}

void ccStream::Decode_Morpher()
{
    ccMorpherChunk* chunk;
    ccChunkIndex* index;
    ccChunkIndex* model;



    index = GetChunkIndex(readBuff->ReadU32());
    model = OptionalChunkIndexOf(this, readBuff->ReadU32());







    chunk = (ccMorpherChunk*)ccMalloc(sizeof(ccMorpherChunk));

    index->ccstag = 0x1900;
    index->chunk = chunk;


    chunk->index = index;
    chunk->modelIndex = model;
}

void ccStream::Decode_Layer()
{
    unsigned short layerNum;

    class StreamLayer {
    public:
        /* 0x00 */ unsigned char layerType;
        /* 0x04 */ ccChunkIndex* layerIndex;
    }* sltbl; /* size 0x8 */
    unsigned int lnum;
    unsigned int dlnum;
    unsigned int snum;
    unsigned int dsnum;
    unsigned int i;
    int pri;
    ccLayerChunk* layerChunk;
    ccShadowChunk* shadowChunk;

    if (layerChunkTbl) {
        ccHalt();
    }

    layerNum = readBuff->ReadU16();
    readBuff->ReadPadding(4);
    sltbl = new StreamLayer[layerNum];
    lnum = 0;
    dlnum = 0;
    snum = 0;
    dsnum = 0;
    for (i = 0; i < layerNum; i++) {
        sltbl[i].layerType = readBuff->ReadU8();
        readBuff->ReadPadding(4);
        sltbl[i].layerIndex = OptionalChunkIndexOf(this, readBuff->ReadU32());
        switch (sltbl[i].layerType) {
        case 0:
            if (!sltbl[i].layerIndex) {
                dlnum++;
            }

            lnum++;
            break;
        case 1:
            if (!sltbl[i].layerIndex) {
                dsnum++;
            }

            snum++;
            break;
        }
    }

    ccLayerChunkTbl* tbl = new ccLayerChunkTbl(lnum + 1 - dlnum, snum + 1 - dsnum);
    pri = 0;
    if (!dlnum) {
        tbl->defaultLayerChunk = new ccLayerChunk;
        tbl->defaultLayerChunk->pri = pri++;
    }

    if (!dsnum) {
        tbl->defaultShadowChunk = new ccShadowChunk;
        tbl->defaultShadowChunk->pri = pri++;
    }

    for (i = 0; i < layerNum; i++) {
        switch (sltbl[i].layerType) {
        case 0:
            if (sltbl[i].layerIndex) {
                layerChunk = new ccLayerChunk;
                sltbl[i].layerIndex->ccstag = 0x1700;
                sltbl[i].layerIndex->chunk = layerChunk;
            }
            else {
                layerChunk = new ccLayerChunk;
                tbl->defaultLayerChunk = layerChunk;
            }

            layerChunk->pri = pri;
            break;
        case 1:
            if (sltbl[i].layerIndex) {
                shadowChunk = (ccShadowChunk*)sltbl[i].layerIndex->chunk;

                // 4: chunk not decoded yet
                switch (reinterpret_cast<upointer>(shadowChunk)) {
                case 4:
                case 0:
                    shadowChunk = new ccShadowChunk;
                    sltbl[i].layerIndex->ccstag = 0x1800;
                    sltbl[i].layerIndex->chunk = reinterpret_cast<ccChunkBasis*>(shadowChunk);
                    break;
                }
            }
            else {
                shadowChunk = new ccShadowChunk;
                tbl->defaultShadowChunk = shadowChunk;
            }

            shadowChunk->pri = pri;
            break;
        }

        pri++;
    }

    layerChunkTbl = tbl;
    delete[] sltbl;
}

void ccStream::Decode_Obj2()
{
    unsigned int succession;
    ccChunkIndex* index;
    ccChunkIndex* modifierIndex;
    ccChunkIndex* layerIndex;
    ccChunkIndex* slayerIndex;

    index = GetChunkIndex(readBuff->ReadU32());
    succession = readBuff->ReadU32();
    modifierIndex = OptionalChunkIndexOf(this, readBuff->ReadU32());
    layerIndex = OptionalChunkIndexOf(this, readBuff->ReadU32());
    slayerIndex = OptionalChunkIndexOf(this, readBuff->ReadU32());










    if (index->ccstag == 0x100) {
        ccObjChunk* chunk = (ccObjChunk*)index->chunk;

        chunk->succession = succession;
        chunk->modifierIndex = modifierIndex;
        chunk->layerIndex = layerIndex;
        chunk->slayerIndex = slayerIndex;
    }
    else if (index->ccstag == 0xE00) {
        ccEffChunk* chunk = (ccEffChunk*)index->chunk;

        chunk->succession = succession;
        chunk->layerIndex = layerIndex;
    }
    else if (index->ccstag == 0xA00) {
        ccExtObjChunk* chunk = (ccExtObjChunk*)index->chunk;

        chunk->succession = succession;
        chunk->modifierIndex = modifierIndex;
        chunk->layerIndex = layerIndex;
        chunk->slayerIndex = slayerIndex;
    }
    else {
        ccObj2Chunk* chunk = new ccObj2Chunk;
        chunk->succession = succession;
        chunk->modifierIndex = modifierIndex;
        chunk->layerIndex = layerIndex;
        chunk->slayerIndex = slayerIndex;
        index->ccstag = 0x2000;
        index->chunk = chunk;
    }
}

void ccStream::Decode_Obj()
{
    ccChunkIndex* shadowIndex;
    unsigned int succession;
    ccChunkIndex* modifierIndex;
    ccChunkIndex* layerIndex;
    ccChunkIndex* slayerIndex;
    ccObj2Chunk* obj2chunk;
    ccObjChunk* chunk;
    ccChunkIndex* index;
    ccChunkIndex* parentIndex;
    ccChunkIndex* objectIndex;
    index = GetChunkIndex(readBuff->ReadU32());
    parentIndex = GetChunkIndex(readBuff->ReadU32());
    objectIndex = GetChunkIndex(readBuff->ReadU32());
    shadowIndex = 0;

    if (version >= 0x96) {
        shadowIndex = OptionalChunkIndexOf(this, readBuff->ReadU32());
    }










    succession = 0;
    modifierIndex = 0;
    layerIndex = 0;
    slayerIndex = 0;
    if (index->ccstag == 0x2000) {

        obj2chunk = (ccObj2Chunk*)index->chunk;
        succession = obj2chunk->succession;
        modifierIndex = obj2chunk->modifierIndex;
        layerIndex = obj2chunk->layerIndex;
        slayerIndex = obj2chunk->slayerIndex;
        delete obj2chunk;
    }



    chunk = (ccObjChunk*)ccMalloc(sizeof(ccObjChunk));



    chunk->next = objChunkRoot;
    objChunkRoot = chunk;


    index->ccstag = 0x100;
    index->chunk = chunk;


    chunk->index = index;
    chunk->succession = succession;
    chunk->modifierIndex = modifierIndex;
    chunk->layerIndex = layerIndex;
    chunk->slayerIndex = slayerIndex;
    chunk->parentIndex = parentIndex;
    chunk->modelIndex = objectIndex;
    chunk->shadowIndex = shadowIndex;
}

void ccStream::Decode_ExtObj()
{
    unsigned int succession;
    ccChunkIndex* modifierIndex;
    ccChunkIndex* layerIndex;
    ccChunkIndex* slayerIndex;
    ccObj2Chunk* obj2chunk;
    ccExtObjChunk* chunk;
    ccChunkIndex* index;
    index = GetChunkIndex(readBuff->ReadU32());
    ccChunkIndex* parentIndex = GetChunkIndex(readBuff->ReadU32());
    ccChunkIndex* objectIndex = GetChunkIndex(readBuff->ReadU32());







    succession = 0;
    modifierIndex = 0;
    layerIndex = 0;
    slayerIndex = 0;
    if (index->ccstag == 0x2000) {

        obj2chunk = (ccObj2Chunk*)index->chunk;
        succession = obj2chunk->succession;
        modifierIndex = obj2chunk->modifierIndex;
        layerIndex = obj2chunk->layerIndex;
        slayerIndex = obj2chunk->slayerIndex;
        delete obj2chunk;
    }




    chunk = (ccExtObjChunk*)ccMalloc(sizeof(ccExtObjChunk));



    chunk->next = extObjChunkRoot;
    extObjChunkRoot = chunk;


    index->ccstag = 0xA00;
    index->chunk = chunk;


    index->name[0] = 'E';
    index->name[1] = 'X';
    index->name[2] = 'T';


    chunk->index = index;
    chunk->succession = succession;
    chunk->modifierIndex = modifierIndex;
    chunk->layerIndex = layerIndex;
    chunk->slayerIndex = slayerIndex;
    chunk->parentIndex = parentIndex;
    chunk->objIndex = objectIndex;
}

void ccStream::Decode_Eff()
{
    CCSTRM_EFF s[1];
    unsigned int succession;
    ccChunkIndex* layerIndex;
    ccObj2Chunk* obj2chunk;
    ccEffChunk* chunk;
    int i;
    ccChunkIndex* index;
    ccChunkIndex* texIndex;
    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);
    texIndex = GetChunkIndex(s->texID);











    succession = 0;
    layerIndex = 0;
    if (index->ccstag == 0x2000) {

        obj2chunk = (ccObj2Chunk*)index->chunk;
        succession = obj2chunk->succession;
        layerIndex = obj2chunk->layerIndex;
        delete obj2chunk;
    }






    chunk = (ccEffChunk*)ccMalloc(sizeof(ccEffChunk) + s->patNum * sizeof(ccEffUVPat));



    chunk->next = effChunkRoot;
    effChunkRoot = chunk;


    index->ccstag = 0xE00;
    index->chunk = chunk;


    chunk->index = index;
    chunk->succession = succession;
    chunk->layerIndex = layerIndex;
    chunk->texIndex = texIndex;
    chunk->flag = s->flag;
    chunk->zoffs = s->zoffs;
    chunk->patNum = s->patNum;
    chunk->x0 = s->x0;
    chunk->x1 = s->x1;
    chunk->y0 = s->y0;
    chunk->y1 = s->y1;
    chunk->wh = s->w + (s->h << 16);
    chunk->pat = (ccEffUVPat*)(chunk + 1);
    for (i = 0; i < s->patNum; i++) {
        chunk->pat[i].u = readBuff->ReadU16();
        chunk->pat[i].v = readBuff->ReadU16();
        chunk->pat[i].transparency = readBuff->ReadU16();

        readBuff->ReadPadding(4);
    }
}

void ccStream::Decode_Hit()
{
    CCSTRM_HIT s[1];
    class H {
    public:
        sceVu0FVECTOR v[3];
        float xmin;
        float ymin;
        float zmin;
        unsigned int color;
        float xmax;
        float ymax;
        float zmax;
    } h[1];
    unsigned int vertexNum;
    ccHitChunk* chunk;
    HIT_MODEL* hitModel;
    HIT_OBJECT* hitObject;
    HIT_POLYGON* hitPolygon;
    int i;
    ccChunkIndex* index;
    ccChunkIndex* modelIndex;
    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);
    modelIndex = GetChunkIndex(s->parentID);








    if (s->hmatNum) {
















        chunk = static_cast<ccHitChunk*>(ccMalloc(sizeof(ccHitChunk)));



        chunk->next = hitChunkRoot;
        hitChunkRoot = chunk;


        chunk->index = index;
        chunk->modelIndex = modelIndex;


        index->ccstag = 0xB00;
        index->chunk = chunk;


        h->v[0][3] = 0.0f;
        h->v[1][3] = 0.0f;
        h->v[2][3] = 0.0f;
        h->xmin = h->ymin = h->zmin = 16777216.0f;


        h->xmax = h->ymax = h->zmax = -16777216.0f;


        s->totalVertexNum /= 3;







        hitModel = static_cast<HIT_MODEL*>(ccMalloc(sizeof(HIT_MODEL) + sizeof(HIT_OBJECT) + s->totalVertexNum * sizeof(HIT_POLYGON)));
        hitObject = reinterpret_cast<HIT_OBJECT*>(hitModel + 1);
        hitPolygon = reinterpret_cast<HIT_POLYGON*>(hitObject + 1);







        for (i = 0; i < s->hmatNum; i++) {

            vertexNum = readBuff->ReadU32();
            h->color = readBuff->ReadU32();
            vertexNum /= 3;








            for (int j = 0; j < vertexNum; j++) {
                h->v[0][0] = readBuff->ReadFloat();
                h->v[0][1] = readBuff->ReadFloat();
                h->v[0][2] = readBuff->ReadFloat();
                h->v[1][0] = readBuff->ReadFloat();

                h->v[1][1] = readBuff->ReadFloat();
                h->v[1][2] = readBuff->ReadFloat();
                h->v[2][0] = readBuff->ReadFloat();
                h->v[2][1] = readBuff->ReadFloat();
                h->v[2][2] = readBuff->ReadFloat();


                ccSetHitData(&hitPolygon[j], h->v, 3, h->color);


                if (!(h->xmin <= hitPolygon[j].xmin)) {
                    h->xmin = hitPolygon[j].xmin;
                }
                if (!(h->ymin <= hitPolygon[j].ymin)) {
                    h->ymin = hitPolygon[j].ymin;
                }
                if (!(h->zmin <= hitPolygon[j].zmin)) {
                    h->zmin = hitPolygon[j].zmin;
                }
                if (h->xmax < hitPolygon[j].xmax) {
                    h->xmax = hitPolygon[j].xmax;
                }
                if (h->ymax < hitPolygon[j].ymax) {
                    h->ymax = hitPolygon[j].ymax;
                }
                if (h->zmax < hitPolygon[j].zmax) {
                    h->zmax = hitPolygon[j].zmax;
                }
            }


            for (int j = 0; j < vertexNum; j++) {
                h->v[0][0] = readBuff->ReadFloat();
                h->v[0][1] = readBuff->ReadFloat();
                h->v[0][2] = readBuff->ReadFloat();
                h->v[1][0] = readBuff->ReadFloat();
                h->v[1][1] = readBuff->ReadFloat();
                h->v[1][2] = readBuff->ReadFloat();
                h->v[2][0] = readBuff->ReadFloat();
                h->v[2][1] = readBuff->ReadFloat();
                h->v[2][2] = readBuff->ReadFloat();
            }
            hitPolygon += vertexNum;
        }
        chunk->hitModel = hitModel;


        hitObject->xmin = h->xmin;
        hitObject->ymin = h->ymin;
        hitObject->zmin = h->zmin;
        hitObject->dummy = 0.0f;
        hitObject->xmax = h->xmax;
        hitObject->ymax = h->ymax;
        hitObject->zmax = h->zmax;
        hitObject->polygonNum = s->totalVertexNum;


        hitModel->xmin = h->xmin;
        hitModel->ymin = h->ymin;
        hitModel->zmin = h->zmin;
        hitModel->dummy = 0.0f;
        hitModel->xmax = h->xmax;
        hitModel->ymax = h->ymax;
        hitModel->zmax = h->zmax;
        hitModel->objectNum = 1;
    }
}

void ccStream::Decode_Material()
{
    float transparency;
    unsigned short cropU;
    unsigned short cropV;
    ccMaterialChunk* chunk;
    ccChunkIndex* index;
    ccChunkIndex* tex;






    index = GetChunkIndex(readBuff->ReadU32());
    tex = GetChunkIndex(readBuff->ReadU32());
    transparency = readBuff->ReadFloat();
    cropU = readBuff->ReadU16();
    cropV = readBuff->ReadU16();









    if (!index->chunk || index->chunk == (ccChunkBasis*)4) {








        chunk = (ccMaterialChunk*)ccMalloc(sizeof(ccMaterialChunk));



        chunk->next = materialChunkRoot;
        materialChunkRoot = chunk;


        chunk->index = index;
        chunk->texIndex = tex;
        chunk->transparency = transparency;
        chunk->cropU = cropU;
        chunk->cropV = cropV;


        index->ccstag = 0x200;
        index->chunk = chunk;
    }
}

void ccStream::Decode_Camera()
{
    ccChunkIndex* index;
    ccCamChunk* chunk;





    index = GetChunkIndex(readBuff->ReadU32());






    chunk = (ccCamChunk*)ccMalloc(sizeof(ccCamChunk));


    chunk->next = camChunkRoot;
    camChunkRoot = chunk;


    chunk->index = index;


    index->ccstag = 0x500;
    index->chunk = chunk;
}

void ccStream::Decode_Light()
{
    short type;
    ccLightChunk* chunk;
    ccChunkIndex* index;






    index = GetChunkIndex(readBuff->ReadU32());
    type = readBuff->ReadS16();
    readBuff->ReadPadding(4);

















    chunk = (ccLightChunk*)ccMalloc(sizeof(ccLightChunk));



    chunk->next = lightChunkRoot;
    lightChunkRoot = chunk;


    chunk->index = index;
    chunk->type = type;


    index->chunk = chunk;
    index->ccstag = 0x600;
}

void ccStream::Decode_DummyPos()
{
    ccChunkIndex* index;
    CCSTRM_DUMMY_POS s[1];
    ccDummyPosChunk* chunk;






    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);







    if (!index->chunk || (spointer)index->chunk == 4) {








        chunk = (ccDummyPosChunk*)ccMalloc(sizeof(ccDummyPosChunk));



        chunk->next = dummyPointChunkRoot;
        dummyPointChunkRoot = chunk;


        chunk->index = index;
        chunk->pos[0] = s->x;
        chunk->pos[1] = s->y;
        chunk->pos[2] = s->z;
        chunk->pos[3] = 1.0f;


        index->ccstag = 0x1300;
        index->chunk = chunk;
    }
}

void ccStream::Decode_DummyPosRot()
{
    ccChunkIndex* index;
    CCSTRM_DUMMY_POSROT s[1];
    ccDummyPosRotChunk* chunk;





    readBuff->ReadStruct(s, sizeof(s));
    index = GetChunkIndex(s->myID);










    if (!index->chunk || (spointer)index->chunk == 4) {







        chunk = (ccDummyPosRotChunk*)ccMalloc(sizeof(ccDummyPosRotChunk));


        chunk->next = dummyPosRotChunkRoot;
        dummyPosRotChunkRoot = chunk;


        chunk->index = index;
        chunk->pos[0] = s->tx;
        chunk->pos[1] = s->ty;
        chunk->pos[2] = s->tz;
        chunk->pos[3] = 1.0f;
        chunk->rot[0] = 3.1415927f * s->rx / 180.0f;
        chunk->rot[1] = 3.1415927f * s->ry / 180.0f;
        chunk->rot[2] = 3.1415927f * s->rz / 180.0f;
        chunk->rot[3] = 0.0f;


        index->chunk = chunk;
        index->ccstag = 0x1400;
    }
}

// 8-bit GS CLUTs swap the middle two groups of 8 per 32 colours
static unsigned char clut256Tbl[256] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x18, 0x19,
    0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x28, 0x29, 0x2A, 0x2B,
    0x2C, 0x2D, 0x2E, 0x2F, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55,
    0x56, 0x57, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F, 0x80, 0x81,
    0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F, 0x98, 0x99, 0x9A, 0x9B,
    0x9C, 0x9D, 0x9E, 0x9F, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD,
    0xAE, 0xAF, 0xB8, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7,
    0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF, 0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xF0, 0xF1,
    0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
};

void ccStream::Decode_Clut()
{
    class S {
    public:
        ccBltData* bltData;
        ccClutChunkDesc desc;
        unsigned short w;
        unsigned short h;
        unsigned int dataSize;
        unsigned int* dataAdrs;
    } s[1];
    ccChunkIndex* bltIndex;
    unsigned int i;
    int f;
    unsigned int d;
    unsigned int alpha;
    ccChunkIndex* index;
    ccClutChunk* chunk;

    bltIndex = 0;



    s->desc.pos.x = s->desc.pos.y = 0;




    index = GetChunkIndex(readBuff->ReadU32());
    if (version >= 0x92) {
        bltIndex = &chunkIndex[readBuff->ReadU32()];
    }

    if (version >= 0x90) {

        s->desc.flag = readBuff->ReadU8();
        s->desc.cpsm = readBuff->ReadU8();
        readBuff->ReadU8();
        readBuff->ReadU8();
        s->desc.pos.x = readBuff->ReadU16();
        s->desc.pos.y = readBuff->ReadU16();
        s->dataSize = readBuff->ReadU32();
    }
    if (s->dataSize > 16) {
        s->desc.psm = 0x13;
        s->w = 16;
        s->h = 16;
    }
    else {
        s->desc.psm = 0x14;
        s->w = 8;
        s->h = 2;
    }

    f = 0;
















    if (!(s->desc.pos.x | s->desc.pos.y)) {
        f = 1;
    }
    else if (s->desc.pos.x < 0x300) {



        f = 1;
    }

    if (f) {

        s->desc.pos.x = 0x380;
        s->desc.pos.y = 0x3E0;
        s->desc.flag |= 1;
    }











    if (index->chunk && index->chunk != (ccChunkBasis*)4) {





        for (i = 0; i < s->dataSize; i++) {
            readBuff->ReadU32();
        }

        return;
    }




    chunk = new ccClutChunk(index, &s->desc);



    chunk->next = clutChunkRoot;
    clutChunkRoot = chunk;


    index->chunk = chunk;
    index->ccstag = 0x400;
    alpha = 0;



    s->dataAdrs = chunk->bltData ? (unsigned int*)chunk->bltData->dataAdrs : 0;
    if (s->desc.psm == 0x13) {
        for (i = 0; i < s->dataSize; i++) {
            d = readBuff->ReadU32();
            s->dataAdrs[clut256Tbl[i]] = d;
            alpha |= d & 0xFF000000;
        }
    }
    else {
        for (i = 0; i < s->dataSize; i++) {
            d = readBuff->ReadU32();
            s->dataAdrs[i] = d;
            alpha |= d & 0xFF000000;
        }
    }
    s->desc.flag |= (alpha & 0x7F000000) == 0 ? 0 : 4;




    if (!(s->desc.flag & 1)) {

        chunk->bltData->LoadData();

        chunk->DelBltData();
    }
    chunk->flag = s->desc.flag;



    if (bltIndex && bltIndex->name[0]) {

        chunk->AddBltGrp(bltIndex);
    }
}

void ccStream::Decode_Texture()
{
    class S {
    public:
        ccTexChunkDesc desc;
        ccBltData* bltData;
        u_long128* dataAdrs;
        unsigned int dataSize;
        unsigned short w;
        unsigned short h;
    } s[1];
    ccChunkIndex* bltIndex;
    unsigned int i;
    unsigned short w;
    unsigned short h;
    unsigned int dataSize;
    unsigned int alpha;
    int j;
    unsigned int size;
    unsigned int* dp;
    int f;
    static const short warnPos[4][2] = { { 0x380, 0 }, { 0x3C0, 0 }, { 0x3C0, 0x200 }, { 0x3C0, 0x300 } };
    ccChunkIndex* index;
    ccChunkIndex* clutIndex;
    ccTexChunk* chunk;

    bltIndex = 0;
    index = GetChunkIndex(readBuff->ReadU32());
    clutIndex = GetChunkIndex(readBuff->ReadU32());
    if (version >= 0x92) {
        bltIndex = &chunkIndex[(readBuff->ReadU32())];
    }

    s->desc.flag = readBuff->ReadU8();
    s->desc.psm = readBuff->ReadU8();
    if (version >= 0x90) {
        s->desc.mipmap = readBuff->ReadU8();
        s->desc.aref = readBuff->ReadU8();
        s->desc.tw = readBuff->ReadU8();
        s->desc.th = readBuff->ReadU8();
        readBuff->ReadPadding(4);
    }

    w = 1 << s->desc.tw;
    h = 1 << s->desc.th;
    s->dataSize = 0;
    for (i = 0; i <= s->desc.mipmap; i++) {
        s->desc.pos[i].x = 0;
        s->desc.pos[i].y = 0;
        dataSize = ccGetTexTransSize(s->desc.psm, w, h) * 4;
        s->dataSize += dataSize;
    }

    if (index->chunk && index->chunk != reinterpret_cast<ccChunkBasis*>(4)) {
        for (i = 0; i < s->dataSize; i++) {
            readBuff->ReadU32();
        }

        return;
    }

    chunk = new ccTexChunk(index, clutIndex, &s->desc);
    chunk->next = texChunkRoot;
    texChunkRoot = chunk;
    index->chunk = chunk;
    index->ccstag = 0x300;
    alpha = 0;
    for (j = 0; j <= s->desc.mipmap; j++) {
        dp = reinterpret_cast<unsigned int*>(TextureDataOf(chunk, j));
        s->desc.pos[j].x = readBuff->ReadU16();
        s->desc.pos[j].y = readBuff->ReadU16();
        size = readBuff->ReadU32();
        if (size) {
            do {
                dataSize = readBuff->ReadU32();
                *dp++ = dataSize;
                size--;
                alpha |= dataSize >> 24;
            } while (size);
        }
#ifdef PC_PORT
        if (chunk->bltData) {
            PC_VkInvalidateTex(&chunk->bltData[j]);
        }
#endif
    }

    if (!clutIndex) {
        if (!(alpha & 0x7F)) {
            s->desc.flag |= 4;
        }
    }

    for (i = 0; i <= s->desc.mipmap; i++) {
        f = 0;
        if (!(s->desc.pos[i].x | s->desc.pos[i].y)) {
            f = 1;
        }
        else if (s->desc.pos[i].x < 0x300) {
            f = 1;
        }

        if (f) {
            s->desc.pos[i].x = warnPos[i][0];
            s->desc.pos[i].y = warnPos[i][1];
            s->desc.flag |= 1;
            chunk->SetBuffAdrs(s->desc.pos);
        }
    }

    chunk->SetBuffAdrs(s->desc.pos);
    j = 0;
    if (!(s->desc.flag & 1)) {
        for (; j <= chunk->mipmap; j++) {
            chunk->bltData[j].LoadData();
        }

        chunk->DelBltData();
    }

    chunk->flag = s->desc.flag;
    if (bltIndex && bltIndex->name[0]) {
        chunk->AddBltGrp(bltIndex);
    }
}

void ccStream::Decode_Pcm()
{
    class S {
    public:
        CCSTRM_PCM setPcm;
    } s;
    int i;
    int j;
    unsigned int* adrs;
    ccPcmSound* pcm;

    readBuff->ReadStruct(&s, sizeof(s));











    state |= 0x80;
    pcm = ccPcmSound::GetActive();


    if (pcm) {
        pcm->NextData();
        pcmTransStream = this;
    }



    for (i = 0; i < s.setPcm.dataNum; i++) {
        adrs = 0;



        if (pcm) {
            adrs = (unsigned int*)pcm->GetWriteBlock();
        }
        if (adrs) {

            for (j = 0; j < s.setPcm.dataSize; j++) {
                *adrs++ = readBuff->ReadU32();
            }
            pcm->SetWriteBlock();
        }
        else {
            for (j = 0; j < s.setPcm.dataSize; j++) {
                readBuff->ReadU32();
            }
        }
    }
}
template <typename T> struct ccStreamPool {
    T* data;
    int num;
    int cap;
    void Destroy()
    {
        free(data);
        data = 0;
        num = cap = 0;
    }
    void Reset()
    {
        for (int i = 0; i < num; i++) {
            data[i].hasPrev = 0;
            data[i].hasCurr = 0;
        }
    }
    void BeginFrame()
    {
        for (int i = 0; i < num; i++) {
            if (data[i].hasCurr) {
                data[i].prev = data[i].curr;
                data[i].hasPrev = 1;
            }
        }
    }
    T* Alloc()
    {
        if (num >= cap) {
            int ncap = cap ? cap * 2 : 32;
            T* np = static_cast<T*>(realloc(data, static_cast<size_t>(ncap) * sizeof(T)));
            if (!np) {
                return 0;
            }
            data = np;
            cap = ncap;
        }
        T* s = &data[num++];
        memset(s, 0, sizeof(T));
        return s;
    }
    T* SlotForId(int* idMap, unsigned int idMapNum, unsigned int myID)
    {
        if (myID >= idMapNum) {
            return 0;
        }
        int idx = idMap[myID];
        if (idx < 0) {
            if (!Alloc()) {
                return 0;
            }
            idx = num - 1;
            idMap[myID] = idx;
        }
        return &data[idx];
    }
};
struct ccStreamObjPose {
    float pos[3], quat[4], scale[3];
    float transp, rotZ;
    unsigned char dispSW;
};
struct ccStreamObjSlot {
    ccCoord* coord;
    ccStreamObjPose prev, curr;
    unsigned char hasPrev, hasCurr;
    unsigned char kind; // 0 = ccObj, 1 = ccEffObj, 2 = ccPart
};
struct ccStreamMatPose {
    float u, v;
};
struct ccStreamMatSlot {
    ccAnmModifyMat* mma;
    ccStreamMatPose prev, curr;
    unsigned char hasPrev, hasCurr;
};
struct ccStreamMorphPose {
    unsigned short num;
    ccMorphTarget tbl[16];
};
struct ccStreamMorphSlot {
    ccMorpher* morpher;
    ccStreamMorphPose prev, curr;
    unsigned char hasPrev, hasCurr;
};
struct ccStreamShadowPose {
    float dirc[3];
    float alpha;
};
struct ccStreamShadowSlot {
    ccStreamShadow* shadow;
    ccStreamShadowPose prev, curr;
    unsigned char hasPrev, hasCurr;
};
struct ccStreamLightPose {
    float pos[3], quat[4], color[4];
    float intensity, farDownStart, farDownEnd, hotSpot, fallOff;
};
struct ccStreamLightSlot {
    ccLight* light;
    unsigned short kind; // 0x602, 0x604, 0x606, 0x608
    ccStreamLightPose prev, curr;
    unsigned char hasPrev, hasCurr;
};
struct ccStreamCamPose {
    ccCam* cam;
    float pos[3], quat[4];
    float fov;
};
struct ccStreamInterp {
    int* idMap;
    unsigned int idMapNum;
    ccStreamPool<ccStreamObjSlot> objs;
    ccStreamPool<ccStreamMatSlot> mats;
    ccStreamPool<ccStreamMorphSlot> morphs;
    ccStreamPool<ccStreamShadowSlot> shadows;
    ccStreamPool<ccStreamLightSlot> lights;
    float prevAmb[3], currAmb[3];
    unsigned char hasPrevAmb, hasCurrAmb;
    ccStreamCamPose camPrev, camCurr;
    unsigned char camHasPrev, camHasCurr, camCut;
    float prevCamStepDist;
};
static inline float ccLerp(float a, float b, float t)
{
    return a + (b - a) * t;
}
static inline void ccLerpN(float* out, const float* a, const float* b, float t, int n)
{
    for (int i = 0; i < n; i++) {
        out[i] = a[i] + (b[i] - a[i]) * t;
    }
}
static inline float ccDistSq3(const float a[3], const float b[3])
{
    float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    return dx * dx + dy * dy + dz * dz;
}
static inline int ccCanRecord(const ccStream* s)
{
    return !s->anm && s->interp && PC_DynamicTimestepActive();
}
static void ccQuatMul(float out[4], const float a[4], const float b[4])
{
    float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}
// xyzOrder=0 matches sceVu0RotMatrix (Rx*Ry*Rz); xyzOrder=1 matches ccCam::SetMatrix_PosRotXYZDebug (Rz*Ry*Rx).
static void ccQuatFromEuler(float q[4], float rx, float ry, float rz, int xyzOrder)
{
    float qx[4] = { sinf(0.5f * rx), 0.0f, 0.0f, cosf(0.5f * rx) };
    float qy[4] = { 0.0f, sinf(0.5f * ry), 0.0f, cosf(0.5f * ry) };
    float qz[4] = { 0.0f, 0.0f, sinf(0.5f * rz), cosf(0.5f * rz) };
    float tmp[4];
    if (xyzOrder) {
        ccQuatMul(tmp, qy, qx);
        ccQuatMul(q, qz, tmp);
    }
    else {
        ccQuatMul(tmp, qy, qz);
        ccQuatMul(q, qx, tmp);
    }
}
static void ccQuatSlerp(float out[4], const float a[4], const float b[4], float t)
{
    float bx = b[0], by = b[1], bz = b[2], bw = b[3];
    float dot = a[0] * bx + a[1] * by + a[2] * bz + a[3] * bw;
    if (dot < 0.0f) {
        dot = -dot;
        bx = -bx;
        by = -by;
        bz = -bz;
        bw = -bw;
    }
    float s0, s1;
    if (dot > 0.9995f) {
        s0 = 1.0f - t;
        s1 = t;
    }
    else {
        float omega = acosf(dot);
        float sinO = sinf(omega);
        s0 = sinf((1.0f - t) * omega) / sinO;
        s1 = sinf(t * omega) / sinO;
    }
    out[0] = s0 * a[0] + s1 * bx;
    out[1] = s0 * a[1] + s1 * by;
    out[2] = s0 * a[2] + s1 * bz;
    out[3] = s0 * a[3] + s1 * bw;
    float len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        for (int i = 0; i < 4; i++) {
            out[i] *= inv;
        }
    }
    else {
        out[0] = out[1] = out[2] = 0.0f;
        out[3] = 1.0f;
    }
}
static void ccQuatToMat(sceVu0FMATRIX m, const float q[4])
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, yz = y * z;
    float wx = w * x, wy = w * y, wz = w * z;
    m[0][0] = 1.0f - 2.0f * (yy + zz);
    m[0][1] = 2.0f * (xy + wz);
    m[0][2] = 2.0f * (xz - wy);
    m[0][3] = 0.0f;
    m[1][0] = 2.0f * (xy - wz);
    m[1][1] = 1.0f - 2.0f * (xx + zz);
    m[1][2] = 2.0f * (yz + wx);
    m[1][3] = 0.0f;
    m[2][0] = 2.0f * (xz + wy);
    m[2][1] = 2.0f * (yz - wx);
    m[2][2] = 1.0f - 2.0f * (xx + yy);
    m[2][3] = 0.0f;
    m[3][0] = 0.0f;
    m[3][1] = 0.0f;
    m[3][2] = 0.0f;
    m[3][3] = 1.0f;
}
static void ccSetCoordMatPosQuatScale(ccCoord* c, const float pos[3], const float q[4], const float scale[3])
{
    ccQuatToMat(c->matrix, q);
    if (scale) {
        for (int r = 0; r < 3; r++) {
            c->matrix[0][r] *= scale[0];
            c->matrix[1][r] *= scale[1];
            c->matrix[2][r] *= scale[2];
        }
    }
    if (pos) {
        c->matrix[3][0] = pos[0];
        c->matrix[3][1] = pos[1];
        c->matrix[3][2] = pos[2];
    }
    c->matCalcSW = 1;
}
static void ccApplyObjPose(ccCoord* c, const ccStreamObjPose& prev, const ccStreamObjPose& curr, int lerp, float st)
{
    if (!lerp) {
        ccSetCoordMatPosQuatScale(c, curr.pos, curr.quat, curr.scale);
        return;
    }
    float pos[3], sc[3], q[4];
    ccLerpN(pos, prev.pos, curr.pos, st, 3);
    ccLerpN(sc, prev.scale, curr.scale, st, 3);
    ccQuatSlerp(q, prev.quat, curr.quat, st);
    ccSetCoordMatPosQuatScale(c, pos, q, sc);
}
void ccStream::InterpInit()
{
    InterpDestroy();
    interp = static_cast<ccStreamInterp*>(calloc(1, sizeof(ccStreamInterp)));
    if (!interp || chunkIndexNum == 0) {
        return;
    }
    interp->idMap = static_cast<int*>(malloc(chunkIndexNum * sizeof(int)));
    if (interp->idMap) {
        interp->idMapNum = chunkIndexNum;
        for (unsigned int i = 0; i < chunkIndexNum; i++) {
            interp->idMap[i] = -1;
        }
    }
}
void ccStream::InterpDestroy()
{
    if (!interp) {
        return;
    }
    free(interp->idMap);
    interp->objs.Destroy();
    interp->mats.Destroy();
    interp->morphs.Destroy();
    interp->shadows.Destroy();
    interp->lights.Destroy();
    free(interp);
    interp = 0;
}
void ccStream::InterpReset()
{
    if (!interp) {
        return;
    }
    interp->objs.Reset();
    interp->mats.Reset();
    interp->morphs.Reset();
    interp->shadows.Reset();
    interp->lights.Reset();
    interp->hasPrevAmb = interp->hasCurrAmb = 0;
    interp->camHasPrev = interp->camHasCurr = interp->camCut = 0;
    interp->prevCamStepDist = 0.0f;
}
void ccStream::InterpBeginFrame()
{
    if (!interp) {
        return;
    }
    // Back to the last decoded state: the decoder reads some of it back (an effect's transparency for its
    // restart, the camera's fov and a light's values when a frame leaves them out).
    InterpApply(1.0f);
    interp->objs.BeginFrame();
    interp->mats.BeginFrame();
    interp->morphs.BeginFrame();
    interp->shadows.BeginFrame();
    interp->lights.BeginFrame();
    if (interp->hasCurrAmb) {
        memcpy(interp->prevAmb, interp->currAmb, sizeof(interp->prevAmb));
        interp->hasPrevAmb = 1;
    }
    if (interp->camHasCurr) {
        interp->camPrev = interp->camCurr;
        interp->camHasPrev = 1;
    }
}
void ccStream::InterpEndFrame()
{
    if (!interp) {
        return;
    }
    if (interp->camHasPrev && interp->camHasCurr) {
        float dist = sqrtf(ccDistSq3(interp->camPrev.pos, interp->camCurr.pos));
        float dfov = fabsf(interp->camCurr.fov - interp->camPrev.fov);
        float qdot = fabsf(
            interp->camPrev.quat[0] * interp->camCurr.quat[0] + interp->camPrev.quat[1] * interp->camCurr.quat[1] + interp->camPrev.quat[2] * interp->camCurr.quat[2]
            + interp->camPrev.quat[3] * interp->camCurr.quat[3]
        );
        // Camera cut: camera swap, FOV jump > 5 deg, rotation jump > 15 deg,
        // or discontinuous position teleport (> 400 units and > 3x prior frame step + 150).
        int cut = (interp->camCurr.cam != interp->camPrev.cam) || (dfov > 5.0f) || (qdot < 0.9914f) || (dist > 400.0f && dist > interp->prevCamStepDist * 3.0f + 150.0f);
        interp->camCut = (unsigned char)cut;
        interp->prevCamStepDist = cut ? 0.0f : dist;
    }
    else {
        interp->camCut = 0;
        interp->prevCamStepDist = 0.0f;
    }
}
static void ccStreamRecordObj(
    ccStream* st,
    unsigned int myID,
    ccCoord* coord,
    unsigned char kind,
    const float pos[3],
    const float rot[3],
    const float scale[3],
    float transp,
    unsigned char dispSW
)
{
    if (!ccCanRecord(st)) {
        return;
    }
    ccStreamInterp* ip = st->interp;
    ccStreamObjSlot* s = ip->objs.SlotForId(ip->idMap, ip->idMapNum, myID);
    if (!s) {
        return;
    }
    s->coord = coord;
    s->kind = kind;
    memcpy(s->curr.pos, pos, sizeof(s->curr.pos));
    if (kind == 1) {
        s->curr.rotZ = rot[2];
    }
    else {
        ccQuatFromEuler(s->curr.quat, rot[0], rot[1], rot[2], 0);
    }
    memcpy(s->curr.scale, scale, sizeof(s->curr.scale));
    s->curr.transp = transp;
    s->curr.dispSW = dispSW;
    s->hasCurr = 1;
}
static void ccStreamRecordMat(ccStream* st, unsigned int myID, ccAnmModifyMat* mma, float uf, float vf)
{
    if (!ccCanRecord(st)) {
        return;
    }
    ccStreamInterp* ip = st->interp;
    ccStreamMatSlot* s = ip->mats.SlotForId(ip->idMap, ip->idMapNum, myID);
    if (!s) {
        return;
    }
    s->mma = mma;
    s->curr.u = uf;
    s->curr.v = vf;
    s->hasCurr = 1;
}
static void ccStreamRecordMorph(ccStream* st, unsigned int myID, ccMorpher* morpher)
{
    if (!ccCanRecord(st)) {
        return;
    }
    ccStreamInterp* ip = st->interp;
    ccStreamMorphSlot* s = ip->morphs.SlotForId(ip->idMap, ip->idMapNum, myID);
    if (!s) {
        return;
    }
    s->morpher = morpher;
    s->curr.num = morpher->targetNum <= 16 ? morpher->targetNum : 16;
    for (int i = 0; i < s->curr.num; i++) {
        s->curr.tbl[i] = morpher->targetTbl[i];
    }
    s->hasCurr = 1;
}
static void ccStreamRecordShadow(ccStream* st, ccStreamShadow* shadow)
{
    if (!ccCanRecord(st)) {
        return;
    }
    ccStreamInterp* ip = st->interp;
    ccStreamShadowSlot* s = 0;
    for (int i = 0; i < ip->shadows.num; i++) {
        if (ip->shadows.data[i].shadow == shadow) {
            s = &ip->shadows.data[i];
            break;
        }
    }
    if (!s) {
        s = ip->shadows.Alloc();
        if (!s) {
            return;
        }
        s->shadow = shadow;
    }
    memcpy(s->curr.dirc, shadow->dirc, sizeof(s->curr.dirc));
    s->curr.alpha = shadow->alpha;
    s->hasCurr = 1;
}
static void ccStreamRecordLight(
    ccStream* st,
    unsigned int myID,
    ccLight* light,
    unsigned short kind,
    const float pos[3],
    const float rot[3],
    const float color[4],
    float intensity,
    float farDownStart,
    float farDownEnd,
    float hotSpot,
    float fallOff
)
{
    if (!ccCanRecord(st)) {
        return;
    }
    ccStreamInterp* ip = st->interp;
    ccStreamLightSlot* s = ip->lights.SlotForId(ip->idMap, ip->idMapNum, myID);
    if (!s) {
        return;
    }
    s->light = light;
    s->kind = kind;
    if (pos) {
        memcpy(s->curr.pos, pos, sizeof(s->curr.pos));
    }
    if (rot) {
        ccQuatFromEuler(s->curr.quat, rot[0], rot[1], rot[2], 0);
    }
    else {
        s->curr.quat[0] = s->curr.quat[1] = s->curr.quat[2] = 0.0f;
        s->curr.quat[3] = 1.0f;
    }
    memcpy(s->curr.color, color, sizeof(s->curr.color));
    s->curr.intensity = intensity;
    s->curr.farDownStart = farDownStart;
    s->curr.farDownEnd = farDownEnd;
    s->curr.hotSpot = hotSpot;
    s->curr.fallOff = fallOff;
    s->hasCurr = 1;
}
int ccStream::InterpApply(float t)
{
    if (!interp) {
        return 0;
    }
    if (t < 0.0f) {
        t = 0.0f;
    }
    else if (t > 1.0f) {
        t = 1.0f;
    }
    // Across a camera cut everything snaps to the new shot.
    float st = interp->camCut ? 1.0f : t;
    for (int i = 0; i < interp->objs.num; i++) {
        ccStreamObjSlot& s = interp->objs.data[i];
        if (!s.hasCurr || !s.coord) {
            continue;
        }
        const int canLerp = (st < 1.0f && s.hasPrev);
        // Shown again far from where it was hidden: the pose jumps, it does not glide.
        const int lerpPose = canLerp && !(s.prev.transp == 0.0f && s.curr.transp > 0.0f && ccDistSq3(s.prev.pos, s.curr.pos) > 250000.0f);
        const float transp = canLerp ? ccLerp(s.prev.transp, s.curr.transp, st) : s.curr.transp;
        if (s.kind == 0) {
            ccObj* obj = static_cast<ccObj*>(s.coord);
            if (canLerp && s.prev.dispSW != s.curr.dispSW) {
                // Hold previous visibility & pose until frame boundary so pop-in props don't glide from origin.
                obj->dispSW = s.prev.dispSW;
                ccSetCoordMatPosQuatScale(obj, s.prev.pos, s.prev.quat, s.prev.scale);
                obj->SetTransparency(s.prev.transp);
            }
            else {
                obj->dispSW = s.curr.dispSW;
                ccApplyObjPose(obj, s.prev, s.curr, lerpPose, st);
                obj->SetTransparency(transp);
            }
        }
        else if (s.kind == 1) {
            ccEffObj* eff = static_cast<ccEffObj*>(s.coord);
            sceVu0FVECTOR pos = { s.curr.pos[0], s.curr.pos[1], s.curr.pos[2], 1.0f };
            float rz = s.curr.rotZ, sx = s.curr.scale[0], sy = s.curr.scale[1];
            if (lerpPose) {
                ccLerpN(pos, s.prev.pos, s.curr.pos, st, 3);
                float dr = s.curr.rotZ - s.prev.rotZ;
                while (dr > 3.1415927f) {
                    dr -= 6.2831855f;
                }
                while (dr < -3.1415927f) {
                    dr += 6.2831855f;
                }
                rz = s.prev.rotZ + dr * st;
                sx = ccLerp(s.prev.scale[0], s.curr.scale[0], st);
                sy = ccLerp(s.prev.scale[1], s.curr.scale[1], st);
            }
            sceVu0UnitMatrix(eff->matrix);
            sceVu0TransMatrix(eff->matrix, eff->matrix, pos);
            eff->matCalcSW = 1;
            eff->SetTransparency(transp);
            eff->eff.rotate = rz;
            eff->eff.scaleX = sx;
            eff->eff.scaleY = sy;
        }
        else {
            ccApplyObjPose(s.coord, s.prev, s.curr, canLerp, st);
        }
    }
    for (int i = 0; i < interp->mats.num; i++) {
        ccStreamMatSlot& s = interp->mats.data[i];
        if (!s.hasCurr || !s.mma) {
            continue;
        }
        float uf = s.curr.u, vf = s.curr.v;
        if (st < 1.0f && s.hasPrev) {
            uf = fabsf(s.curr.u - s.prev.u) < 0.05f ? ccLerp(s.prev.u, s.curr.u, st) : s.prev.u;
            vf = fabsf(s.curr.v - s.prev.v) < 0.05f ? ccLerp(s.prev.v, s.curr.v, st) : s.prev.v;
        }
        short su = static_cast<short>(static_cast<int>(4096.0f * uf));
        short sv = static_cast<short>(static_cast<int>(4096.0f * vf));
        for (int j = 0; j < s.mma->substNum; j++) {
            ccMaterial* mat = s.mma->substTbl[j];
            mat->u = su - mat->chunk->cropU;
            mat->v = sv - mat->chunk->cropV;
        }
    }
    for (int i = 0; i < interp->morphs.num; i++) {
        ccStreamMorphSlot& s = interp->morphs.data[i];
        if (!s.hasCurr || !s.morpher) {
            continue;
        }
        if (st >= 1.0f || !s.hasPrev) {
            for (int j = 0; j < s.curr.num; j++) {
                s.morpher->SetTarget(s.curr.tbl[j].targetModel, s.curr.tbl[j].rate, j);
            }
            s.morpher->SetTargetNum(s.curr.num);
            continue;
        }
        int outNum = 0;
        for (int j = 0; j < s.curr.num && outNum < 16; j++) {
            float r0 = 0.0f;
            for (int k = 0; k < s.prev.num; k++) {
                if (s.prev.tbl[k].targetModel == s.curr.tbl[j].targetModel) {
                    r0 = s.prev.tbl[k].rate;
                    break;
                }
            }
            s.morpher->SetTarget(s.curr.tbl[j].targetModel, ccLerp(r0, s.curr.tbl[j].rate, st), outNum++);
        }
        for (int k = 0; k < s.prev.num && outNum < 16; k++) {
            int found = 0;
            for (int j = 0; j < s.curr.num; j++) {
                if (s.curr.tbl[j].targetModel == s.prev.tbl[k].targetModel) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                float r = s.prev.tbl[k].rate * (1.0f - st);
                if (r > 0.0001f) {
                    s.morpher->SetTarget(s.prev.tbl[k].targetModel, r, outNum++);
                }
            }
        }
        s.morpher->SetTargetNum(outNum);
    }
    for (int i = 0; i < interp->shadows.num; i++) {
        ccStreamShadowSlot& s = interp->shadows.data[i];
        if (!s.hasCurr || !s.shadow) {
            continue;
        }
        if (st >= 1.0f || !s.hasPrev) {
            memcpy(s.shadow->dirc, s.curr.dirc, sizeof(s.curr.dirc));
            s.shadow->alpha = s.curr.alpha;
        }
        else {
            float d[3];
            ccLerpN(d, s.prev.dirc, s.curr.dirc, st, 3);
            float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (len > 1e-5f) {
                float inv = 1.0f / len;
                for (int c = 0; c < 3; c++) {
                    s.shadow->dirc[c] = d[c] * inv;
                }
            }
            else {
                memcpy(s.shadow->dirc, s.curr.dirc, sizeof(s.curr.dirc));
            }
            s.shadow->alpha = ccLerp(s.prev.alpha, s.curr.alpha, st);
        }
    }
    if (interp->hasCurrAmb) {
        if (st >= 1.0f || !interp->hasPrevAmb) {
            memcpy(ambient, interp->currAmb, sizeof(interp->currAmb));
        }
        else {
            ccLerpN(ambient, interp->prevAmb, interp->currAmb, st, 3);
        }
    }
    for (int i = 0; i < interp->lights.num; i++) {
        ccStreamLightSlot& s = interp->lights.data[i];
        if (!s.hasCurr || !s.light) {
            continue;
        }
        ccStreamLightPose lp = s.curr;
        if (st < 1.0f && s.hasPrev) {
            ccLerpN(lp.pos, s.prev.pos, s.curr.pos, st, 3);
            ccQuatSlerp(lp.quat, s.prev.quat, s.curr.quat, st);
            ccLerpN(lp.color, s.prev.color, s.curr.color, st, 4);
            lp.intensity = ccLerp(s.prev.intensity, s.curr.intensity, st);
            lp.farDownStart = ccLerp(s.prev.farDownStart, s.curr.farDownStart, st);
            lp.farDownEnd = ccLerp(s.prev.farDownEnd, s.curr.farDownEnd, st);
            lp.hotSpot = ccLerp(s.prev.hotSpot, s.curr.hotSpot, st);
            lp.fallOff = ccLerp(s.prev.fallOff, s.curr.fallOff, st);
        }
        switch (s.kind) {
        case 0x602: {
            ccDistantLight* dl = static_cast<ccDistantLight*>(s.light);
            ccSetCoordMatPosQuatScale(s.light, 0, lp.quat, 0);
            sceVu0CopyVector(dl->color, lp.color);
            dl->intensity = lp.intensity;
            break;
        }
        case 0x604: {
            ccDirectLight* dl = static_cast<ccDirectLight*>(s.light);
            ccSetCoordMatPosQuatScale(s.light, lp.pos, lp.quat, 0);
            sceVu0CopyVector(dl->color, lp.color);
            dl->intensity = lp.intensity;
            dl->farDownStart = lp.farDownStart;
            dl->farDownEnd = lp.farDownEnd;
            dl->hotSpot = lp.hotSpot;
            dl->fallOff = lp.fallOff;
            dl->fallOff2 = lp.fallOff * lp.fallOff;
            break;
        }
        case 0x606: {
            ccSpotLight* sl = static_cast<ccSpotLight*>(s.light);
            ccSetCoordMatPosQuatScale(s.light, lp.pos, lp.quat, 0);
            sceVu0CopyVector(sl->color, lp.color);
            sl->intensity = lp.intensity;
            sl->hotSpot = lp.hotSpot;
            sl->hotSpotTan = tanf(lp.hotSpot);
            sl->fallOff = lp.fallOff;
            sl->fallOffTan = tanf(lp.fallOff);
            sl->farDownStart = lp.farDownStart;
            sl->farDownEnd = lp.farDownEnd;
            break;
        }
        case 0x608: {
            ccOmniLight* ol = static_cast<ccOmniLight*>(s.light);
            sceVu0FVECTOR tv = { lp.pos[0], lp.pos[1], lp.pos[2], 1.0f };
            sceVu0UnitMatrix(s.light->matrix);
            sceVu0TransMatrix(s.light->matrix, s.light->matrix, tv);
            s.light->matCalcSW = 1;
            sceVu0CopyVector(ol->color, lp.color);
            ol->intensity = lp.intensity;
            ol->farDownStart = lp.farDownStart;
            ol->farDownEnd = lp.farDownEnd;
            ol->farDownEnd2 = lp.farDownEnd * lp.farDownEnd;
            break;
        }
        }
    }
    if (!interp->camHasCurr || !interp->camCurr.cam) {
        return 0;
    }
    cptr = interp->camCurr.cam;
    sceVu0FVECTOR pos = { interp->camCurr.pos[0], interp->camCurr.pos[1], interp->camCurr.pos[2], 1.0f };
    float q[4];
    float fov = interp->camCurr.fov;
    if (st >= 1.0f || !interp->camHasPrev) {
        memcpy(q, interp->camCurr.quat, sizeof(q));
    }
    else {
        ccLerpN(pos, interp->camPrev.pos, interp->camCurr.pos, st, 3);
        ccQuatSlerp(q, interp->camPrev.quat, interp->camCurr.quat, st);
        fov = ccLerp(interp->camPrev.fov, interp->camCurr.fov, st);
    }
    cptr->viewRange = fov;
    sceVu0FMATRIX m0, rMat;
    sceVu0UnitMatrix(m0);
    sceVu0RotMatrixX(m0, m0, 3.1415927f);
    sceVu0MulMatrix(m0, m0, debugCam.mat);
    ccQuatToMat(rMat, q);
    sceVu0MulMatrix(m0, rMat, m0);
    sceVu0TransMatrix(m0, m0, pos);
    sceVu0InversMatrix(cptr->matrix, m0);
    return 1;
}

void ccStream::DecodeFrameSection()
{
    unsigned int nowf;
    unsigned int decf;
    int add;
#ifdef PC_PORT
    if (noteRoot) { // (DelAll on none does nothing; a member call through null is undefined in C++)




















        noteRoot->DelAll();
    }
#else
    noteRoot->DelAll();
#endif
    noteRoot = 0;



    switch (ctrl & 0x20) {
    default: {
        ctrl &= ~0x20;
        if (frameOffsetTbl) {
            readBuff->SetReadPointer(reinterpret_cast<void*>(frameOffsetTbl[0]));


            if (frameSpd != 256) {
                drawLayerList->SetTransparency(0.0f);
            }
            if (PC_DynamicTimestepActive()) {
                anm = 0;
                InterpReset();
            }

            frameNow = 1;
            DecodeFrameChunk(0, 1, 0);
            if (PC_DynamicTimestepActive()) {
                InterpEndFrame();
            }
        }

        return;
    }
    case 0: {

        nowf = decf = frameNow;

        add = 0;
        if (ctrl & 4) {

            ctrl &= ~4;
            goto advance;
        }
        if (~ctrl & 1) {
        advance:

            frameCnt += frameSpd;
            add = frameCnt >> 8;
            frameCnt = static_cast<signed char>(frameCnt);
        }


        if (add >= 0) {

            decf += add;
            if (decf > frameEnd) {
                ctrl |= 1;
                decf = frameEnd;
            }


            if (decf != nowf) {


                if (frameOffsetTbl) {
                    unsigned int i;
                    for (i = decf; i > nowf; i--) {
                        if (frameOffsetTbl[i]) {
                            readBuff->SetReadPointer(reinterpret_cast<void*>(frameOffsetTbl[i]));
                            break;
                        }
                    }
                }


                if (frameSpd != 256) {
                    drawLayerList->SetTransparency(0.0f);
                }
                if (PC_DynamicTimestepActive()) {
                    anm = 0;
                    InterpBeginFrame();
                }

                frameNow = decf;
                decf = DecodeFrameChunk(nowf, decf, 0);

                if (decf == static_cast<unsigned int>(-1)) {
                    state |= 4;
                    state |= 0x10;
                }

                else if (decf == static_cast<unsigned int>(-2)) {
                    state |= 4;
                    state |= 0x10;
                    ResetScene();
                }
                else if (PC_DynamicTimestepActive()) {
                    InterpEndFrame();
                }
            }
        }
        else {
            if (decf < static_cast<unsigned int>(1 - add)) {
                ctrl |= 1;
                decf = 1;
            }
            else {
                decf += add;
            }


            if (decf < nowf) {


                if (frameOffsetTbl) {
                    unsigned int i;
                    for (i = decf;; i--) {
                        if (frameOffsetTbl[i]) {
                            readBuff->SetReadPointer(reinterpret_cast<void*>(frameOffsetTbl[i]));



                            if (frameSpd != 256) {
                                drawLayerList->SetTransparency(0.0f);
                            }
                            if (PC_DynamicTimestepActive()) {
                                anm = 0;
                                InterpReset();
                            }

                            frameNow = decf;
                            DecodeFrameChunk(i, decf, 0);
                            if (PC_DynamicTimestepActive()) {
                                InterpEndFrame();
                            }
                            break;
                        }
                    }
                }
            }
        }
        break;
    }
    }
}

unsigned int ccStream::DecodeFrameChunk(unsigned int nowf, unsigned int decf, int over)
{
    int oberCheckSave;
    upointer dp;
    unsigned short fchunk;
    oberCheckSave = overCheck;
    overCheck = over;
    if (readBuff) {
        readBuff->overCheck = over;
    }
    while (nowf <= decf) {







        dp = (upointer)readBuff->GetReadPointer();
        fchunk = readBuff->ReadU16();
        readBuff->ReadPadding(4);
        readBuff->ReadU32();
        switch (fchunk) {
        case 0x1901:
            DecodeF_Morpher();
            break;
        case 0x201:

            DecodeF_Material();
            break;
        case 0x1801:

            DecodeF_Shadow();
            break;
        case 0x101:

            DecodeF_Obj();
            break;
        case 0x802:

            DecodeF_ModelVertex();
            break;
        case 0x803:

            DecodeF_ModelNormal();
            break;
        case 0x502:

            DecodeF_Camera();
            break;
        case 0x601:

            DecodeF_Ambient();
            break;
        case 0x602:

            DecodeF_DistantLight();
            break;
        case 0x604:

            DecodeF_DirectLight();
            break;
        case 0x606:

            DecodeF_SpotLight();
            break;
        case 0x608:

            DecodeF_OmniLight();
            break;
        case 0x108:

            DecodeF_Note(nowf);
            break;

        case 0xFF01: {
            nowf = DecodeF_Top();
            if (frameOffsetTbl && nowf < frameMax) {

                frameOffsetTbl[nowf] = dp;
            }
            break;
        }
        case 5:
            Decode_Frame();
            break;
        case 0x2201:

            DecodeF_Pcm();
            break;
        default:




            ccHalt();
            break;
        }
    }


    overCheck = oberCheckSave;
    if (readBuff) {
        readBuff->overCheck = oberCheckSave;
    }
    return nowf;
}

void ccStream::Decode_Frame()
{


    frameEnd = readBuff->ReadU32() - 1;
}

unsigned int ccStream::DecodeF_Top()
{
    unsigned int frame;

    frame = readBuff->ReadU32();
    return frame;
}

void ccStream::DecodeF_Pcm()
{
    class S {
    public:
        CCSTRM_FSET_PCM fsetPcm;
    } s;
    int i;
    int j;
    unsigned int* adrs;
    ccPcmSound* pcm;

    readBuff->ReadStruct(&s, sizeof(s));








    pcm = ccPcmSound::GetActive();

    for (i = 0; i < s.fsetPcm.dataNum; i++) {
        adrs = 0;


        if (!pcmTransStream || pcmTransStream == this) {

            if (pcm) {
                adrs = (unsigned int*)pcm->GetWriteBlock();
            }
        }
        if (adrs) {

            for (j = 0; j < s.fsetPcm.dataSize; j++) {
                *adrs++ = readBuff->ReadU32();
            }
            pcm->SetWriteBlock();
        }
        else {
            for (j = 0; j < s.fsetPcm.dataSize; j++) {
                readBuff->ReadU32();
            }
        }
    }
}

void ccStream::DecodeF_Material()
{
    ccAnmModifyMat* mma;
    ccMaterial* material;
    unsigned int myID;
    unsigned int flag;
    int i;
    S1 s;












    myID = readBuff->ReadU32();
    flag = readBuff->ReadU32();


    if (!(flag & 2)) {
        s.uf = readBuff->ReadFloat();
    }
    if (!(flag & 2)) {
        s.vf = readBuff->ReadFloat();
    } // 12 fractional bits; wraps as signed 16-bit
    s.u = static_cast<int>(4096.0f * s.uf);
    s.v = static_cast<int>(4096.0f * s.vf);








    mma = (ccAnmModifyMat*)SubstOf(this, myID);
    if (mma) {
        for (i = 0; i < mma->substNum; i++) {
            material = mma->substTbl[i];
            material->u = static_cast<short>(s.u) - material->chunk->cropU;
            material->v = static_cast<short>(s.v) - material->chunk->cropV;
        }
        if (!(flag & 2)) {
            ccStreamRecordMat(this, myID, mma, s.uf, s.vf);
        }
    }
}

void ccStream::DecodeF_Morpher()
{
    class S {
    public:
        CCSTRM_FSET_MORPHER f;
        CCSTRM_FSET_MORPHER_TBL t;
    } s[1];
    int i;
    int tnum;
    ccMorpher* morpher;
    int num;
    ccModel* targetModel;



    readBuff->ReadStruct(&s->f, sizeof(s->f));
    tnum = s->f.targetNum;









    morpher = (ccMorpher*)SubstOf(this, s->f.myID);
    if (morpher) {

        num = 0;
        for (i = 0; i < tnum; i++) {
            readBuff->ReadStruct(&s->t, sizeof(s->t));
            targetModel = (ccModel*)SubstOf(this, s->t.targetID);
            if (targetModel) {
                morpher->SetTarget(targetModel, s->t.blendRate, num++);
            }
        }
        morpher->SetTargetNum(num);
        ccStreamRecordMorph(this, s->f.myID, morpher);
    }
    else {
        for (i = 0; i < tnum; i++) {
            readBuff->ReadStruct(&s->t, sizeof(s->t));
        }
    }
}

void ccStream::DecodeF_Shadow()
{
    class S {
    public:
        CCSTRM_FSET_SHADOW f;
        sceVu0FMATRIX m;
        sceVu0FVECTOR rot;
        sceVu0FVECTOR vec;
        float tp;
    } s[1];
    ccStreamShadow* shadow;







    readBuff->ReadStruct(&s->f, sizeof(s->f));









    shadow = static_cast<ccStreamShadow*>(SubstOf(this, s->f.myID));
    if (!shadow) {
        shadow = defaultShadow;
    }

    if (shadow) {
        s->rot[0] = (3.1415927f * s->f.rx) / 180.0f;
        s->rot[1] = (3.1415927f * s->f.ry) / 180.0f;
        s->rot[2] = (3.1415927f * s->f.rz) / 180.0f;
        s->vec[0] = 0.0f;

        s->vec[2] = -1.0f;
        s->vec[1] = 0.0f;
        sceVu0UnitMatrix(s->m);
        sceVu0RotMatrix(s->m, s->m, s->rot);
        sceVu0ApplyMatrix(shadow->dirc, s->m, s->vec);
        shadow->alpha = s->f.transparency;
        ccStreamRecordShadow(this, shadow);
    }
}

void ccStream::DecodeF_Obj()
{
    class S2 {
    public:
        sceVu0FVECTOR pos;
        sceVu0FVECTOR rot;
        sceVu0FVECTOR scale;
    } s2[1];
    CCSTRM_FSET_OBJ s[1];
    ccCoord* coord;
    ccObj* obj;
    ccEffObj* eff;

    readBuff->ReadStruct(s, sizeof(s));
    coord = (ccCoord*)SubstOf(this, s->myID);
    if (coord) {
        s2->pos[0] = s->tx;
        s2->pos[1] = s->ty;
        s2->pos[2] = s->tz;
        s2->pos[3] = 1.0f;
        s2->rot[0] = (3.1415927f * s->rx) / 180.0f;
        s2->rot[1] = (3.1415927f * s->ry) / 180.0f;
        s2->rot[2] = (3.1415927f * s->rz) / 180.0f;
        s2->rot[3] = 0.0f;
        s2->scale[0] = s->sx;
        s2->scale[1] = s->sy;
        s2->scale[3] = 1.0f;
        s2->scale[2] = s->sz;
        if (s->transparency < 0.0f) {
            s->transparency = 0.0f;
        }
        else if (!(s->transparency <= 1.0f)) {
            s->transparency = 1.0f;
        }

        switch (coord->ccstag) {
        case 0x100:
            obj = (ccObj*)coord;
            if (obj->partFlag & 1) {
                if (s2->pos[0] != 0.0f || s2->pos[1] != 0.0f || s2->pos[2] != 0.0f) {
                    obj->dispSW = (s->dispSW & 1) | 2;
                }
                else {
                    obj->dispSW = s->dispSW & 1;
                }
            }
            else {
                obj->dispSW = (s->dispSW & 1) | 2;
            }

            obj->SetMatrix_PosRotZYXScale(s2->pos, s2->rot, s2->scale);
            obj->SetTransparency(s->transparency);
            ccStreamRecordObj(this, s->myID, coord, 0, s2->pos, s2->rot, s2->scale, s->transparency, obj->dispSW);
            break;
        case 0xE00:
            eff = (ccEffObj*)coord;
            if ((eff->partFlag & 1) && !eff->CheckAnimate()) {
                if (s2->pos[0] != 0.0f || s2->pos[1] != 0.0f || s2->pos[2] != 0.0f) {
                    eff->StartAnm();
                }
            }
            else if (eff->localtp == 0.0f && s->transparency != 0.0f) {
                eff->StartAnm();
            }

            eff->Animate(1);
            eff->SetTransMatrix(s2->pos);
            eff->SetTransparency(s->transparency);
            eff->eff.rotate = s2->rot[2];
            eff->eff.scaleX = s2->scale[0];
            eff->eff.scaleY = s2->scale[1];
            ccStreamRecordObj(this, s->myID, coord, 1, s2->pos, s2->rot, s2->scale, s->transparency, 0);
            break;
        case 0xD00:
            coord->SetMatrix_PosRotZYXScale(s2->pos, s2->rot, s2->scale);
            ccStreamRecordObj(this, s->myID, coord, 2, s2->pos, s2->rot, s2->scale, 1.0f, 0);
            break;
        }
    }
}

void ccStream::DecodeF_Camera()
{
    ccCam* cam;
    unsigned int myID;
    unsigned int flag;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;





    myID = readBuff->ReadU32();
    flag = readBuff->ReadU32();


    cam = (ccCam*)SubstOf(this, myID);
    if (cam) {
        if (!(flag & 1)) {


            if (!(flag & 2)) {
                pos[0] = readBuff->ReadFloat();
            }
            if (!(flag & 4)) {
                pos[1] = readBuff->ReadFloat();
            }
            if (!(flag & 8)) {
                pos[2] = readBuff->ReadFloat();
            }
            if (!(flag & 16)) {
                rot[0] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
            }
            if (!(flag & 32)) {
                rot[1] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
            }
            if (!(flag & 64)) {
                rot[2] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
            }
            if (!(flag & 0x80)) {
                rot[3] = readBuff->ReadFloat();
            }
            if (!(flag & 0x100)) {
                cam->viewRange = readBuff->ReadFloat();
            }
            cptr = cam;
            cam->SetMatrix_PosRotXYZ(pos, rot);
            sceVu0CopyVector(camPos, pos);
            sceVu0CopyVector(camRot, rot);
            if (ccCanRecord(this)) {
                interp->camCurr.cam = cam;
                memcpy(interp->camCurr.pos, camPos, sizeof(interp->camCurr.pos));
                ccQuatFromEuler(interp->camCurr.quat, camRot[0], camRot[1], camRot[2], 1);
                interp->camCurr.fov = cam->viewRange;
                interp->camHasCurr = 1;
            }
        }
    }
    else {
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
    }
}

void ccStream::DecodeF_Ambient()
{
    struct S {
        sceVu0IVECTOR ivec;
        sceVu0FVECTOR fvec;
        unsigned int rgb;
    };
    S s[1];







    s->rgb = readBuff->ReadU32();
    s->ivec[0] = s->rgb & 0xFF;
    s->ivec[1] = (s->rgb >> 8) & 0xFF;
    s->ivec[2] = (s->rgb >> 16) & 0xFF;
    s->ivec[3] = 0;
    sceVu0ITOF0Vector(s->fvec, s->ivec);
    sceVu0MulVector(ambient, s->fvec, col255to1Vector);
    if (ccCanRecord(this)) {
        memcpy(interp->currAmb, ambient, sizeof(interp->currAmb));
        interp->hasCurrAmb = 1;
    }
}

void ccStream::DecodeF_DistantLight()
{
    class S {
    public:
        unsigned int myID;
        unsigned int flag;
        sceVu0FVECTOR rot;
        unsigned int color;
        float intensity;
    } s[1];
    ccDistantLight* light;








    s->myID = readBuff->ReadU32();
    s->flag = readBuff->ReadU32();

    light = (ccDistantLight*)SubstOf(this, s->myID);
    if (light) {






        s->rot[0] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[1] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[2] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->color = readBuff->ReadU32();
        light->SetMatrix_RotZYX(s->rot);
        ccSetColor(light->color, s->color, 1.0f);
        if (s->flag & 0x20) {
            s->intensity = readBuff->ReadFloat();
            light->intensity = s->intensity;
        }
        ccStreamRecordLight(this, s->myID, light, 0x602, 0, s->rot, light->color, light->intensity, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    else {
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadU32();
        if (s->flag & 0x20) {
            readBuff->ReadFloat();
        }
    }
}

void ccStream::DecodeF_DirectLight()
{
    class S {
    public:
        unsigned int myID;
        unsigned int flag;
        sceVu0FVECTOR trans;
        sceVu0FVECTOR rot;
        unsigned int color;
        float intensity;
        float farDownStart;
        float farDownEnd;
        float hotSpot;
        float fallOff;
    } s[1];
    ccDirectLight* light;







    s->myID = readBuff->ReadU32();
    s->flag = readBuff->ReadU32();

    light = (ccDirectLight*)SubstOf(this, s->myID);
    if (light) {







        s->trans[0] = readBuff->ReadFloat();
        s->trans[1] = readBuff->ReadFloat();
        s->trans[2] = readBuff->ReadFloat();
        s->trans[3] = 1.0f;
        s->rot[0] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[1] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[2] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->color = readBuff->ReadU32();
        s->intensity = readBuff->ReadFloat();
        s->hotSpot = readBuff->ReadFloat();
        s->fallOff = readBuff->ReadFloat();
        s->farDownStart = readBuff->ReadFloat();
        s->farDownEnd = readBuff->ReadFloat();
        ccSetColor(light->color, s->color, 1.0f);
        light->intensity = s->intensity;
        light->SetMatrix_PosRotZYX(s->trans, s->rot);
        light->farDownStart = s->farDownStart;
        light->farDownEnd = s->farDownEnd;
        light->hotSpot = s->hotSpot;
        light->fallOff = s->fallOff;
        light->fallOff2 = light->fallOff * light->fallOff;
        ccStreamRecordLight(
            this,
            s->myID,
            light,
            0x604,
            s->trans,
            s->rot,
            light->color,
            light->intensity,
            light->farDownStart,
            light->farDownEnd,
            light->hotSpot,
            light->fallOff
        );
    }
    else {
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadU32();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
    }
}

void ccStream::DecodeF_SpotLight()
{
    class S {
    public:
        unsigned int myID;
        unsigned int flag;
        sceVu0FVECTOR trans;
        sceVu0FVECTOR rot;
        unsigned int color;
        float intensity;
        float farDownStart;
        float farDownEnd;
        float hotSpot;
        float fallOff;
    } s[1];
    ccSpotLight* light;






    s->myID = readBuff->ReadU32();
    s->flag = readBuff->ReadU32();

    light = (ccSpotLight*)SubstOf(this, s->myID);
    if (light) {







        s->trans[0] = readBuff->ReadFloat();
        s->trans[1] = readBuff->ReadFloat();
        s->trans[2] = readBuff->ReadFloat();
        s->trans[3] = 1.0f;
        s->rot[0] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[1] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->rot[2] = (3.1415927f * readBuff->ReadFloat()) / 180.0f;
        s->color = readBuff->ReadU32();
        s->intensity = readBuff->ReadFloat();
        s->hotSpot = ((3.1415927f * readBuff->ReadFloat()) / 180.0f) / 2.0f;
        s->fallOff = ((3.1415927f * readBuff->ReadFloat()) / 180.0f) / 2.0f;
        s->farDownStart = readBuff->ReadFloat();
        s->farDownEnd = readBuff->ReadFloat();
        light->SetMatrix_PosRotZYX(s->trans, s->rot);
        ccSetColor(light->color, s->color, 1.0f);
        light->intensity = s->intensity;
        light->hotSpot = s->hotSpot;
        light->hotSpotTan = tanf(light->hotSpot);
        light->fallOff = s->fallOff;
        light->fallOffTan = tanf(light->fallOff);
        light->farDownStart = s->farDownStart;
        light->farDownEnd = s->farDownEnd;
        ccStreamRecordLight(
            this,
            s->myID,
            light,
            0x606,
            s->trans,
            s->rot,
            light->color,
            light->intensity,
            light->farDownStart,
            light->farDownEnd,
            light->hotSpot,
            light->fallOff
        );
    }
    else {
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadU32();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
    }
}

void ccStream::DecodeF_OmniLight()
{
    class S {
    public:
        unsigned int myID;
        unsigned int flag;
        sceVu0FVECTOR trans;
        unsigned int color;
        float intensity;
        float farDownStart;
        float farDownEnd;
    } s[1];
    ccOmniLight* light;






    s->myID = readBuff->ReadU32();
    s->flag = readBuff->ReadU32();

    light = (ccOmniLight*)SubstOf(this, s->myID);
    if (light) {







        s->trans[0] = readBuff->ReadFloat();
        s->trans[1] = readBuff->ReadFloat();
        s->trans[2] = readBuff->ReadFloat();
        s->trans[3] = 1.0f;
        s->color = readBuff->ReadU32();
        s->intensity = readBuff->ReadFloat();
        s->farDownStart = readBuff->ReadFloat();
        s->farDownEnd = readBuff->ReadFloat();
        light->SetTransMatrix(s->trans);
        ccSetColor(light->color, s->color, 1.0f);
        light->intensity = s->intensity;
        light->farDownStart = s->farDownStart;
        light->farDownEnd = s->farDownEnd;
        light->farDownEnd2 = light->farDownEnd * light->farDownEnd;
        ccStreamRecordLight(this, s->myID, light, 0x608, s->trans, 0, light->color, light->intensity, light->farDownStart, light->farDownEnd, 0.0f, 0.0f);
    }
    else {
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadU32();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
        readBuff->ReadFloat();
    }
}

void ccStream::DecodeF_Note(unsigned int time)
{
    ccAnmNote* note;
    struct FrameNote {
        unsigned int index;
        unsigned int event;
        unsigned int param;
    } frame;




    frame.index = readBuff->ReadU32();
    frame.event = readBuff->ReadU32();
    frame.param = readBuff->ReadU32();







    note = new ccAnmNote;
    note->event = frame.event;
    note->param = frame.param;
    note->coord = anmIndex ? (ccCoord*)anmIndex[frame.index].subst : 0;
    note->ccstag = anmIndex ? anmIndex[frame.index].ccstag : 0;
    note->time = time;

    if (anm) {
        note->next = anm->noteRoot;
        anm->noteRoot = note;
    }
    else {
        note->next = noteRoot;
        noteRoot = note;
    }
}

void ccStream::DecodeF_ModelVertex()
{
    unsigned int myID;
    unsigned int mmatNum;
    unsigned int vertexNum;
    unsigned int i;
    unsigned int j;
    ccCoord* coord;
    ccModel* model;
    ccMmat* mmat;

    myID = readBuff->ReadU32();
    mmatNum = readBuff->ReadU32();






    coord = (ccCoord*)SubstOf(this, myID);
    if (!coord) {
        goto skip;
    }
    switch (coord->ccstag) {
    case 0x100:
        model = static_cast<ccObj*>(coord)->model;


        if (model) {
            for (mmat = model->mmat; mmat < model->mmat + model->mmatNum; mmat++) {
                vertexNum = readBuff->ReadU32();
                for (j = 0; j < vertexNum; j++) {
                    mmat->vertexData[j].x = readBuff->ReadS16();
                    mmat->vertexData[j].y = readBuff->ReadS16();
                    mmat->vertexData[j].z = readBuff->ReadS16();
                }
                readBuff->ReadPadding(4);
            }
            break;
        }

        // Fall through
    default:
    skip:


        for (i = 0; i < mmatNum; i++) {
            vertexNum = readBuff->ReadU32();
            for (j = 0; j < vertexNum; j++) {
                readBuff->ReadS16();
                readBuff->ReadS16();
                readBuff->ReadS16();
            }
            readBuff->ReadPadding(4);
        }
        break;
    }
}

void ccStream::DecodeF_ModelNormal()
{
    unsigned int myID;
    unsigned int mmatNum;
    unsigned int vertexNum;
    unsigned int i;
    unsigned int j;
    ccCoord* coord;
    ccModel* model;
    ccMmat* mmat;

    myID = readBuff->ReadU32();
    mmatNum = readBuff->ReadU32();






    coord = (ccCoord*)SubstOf(this, myID);
    if (!coord) {
        goto skip;
    }
    switch (coord->ccstag) {
    case 0x100:
        model = static_cast<ccObj*>(coord)->model;


        if (model) {
            for (mmat = model->mmat; mmat < model->mmat + model->mmatNum; mmat++) {
                vertexNum = readBuff->ReadU32();
                for (j = 0; j < vertexNum; j++) {
                    reinterpret_cast<int*>(mmat->normalData)[j] = readBuff->ReadS32();
                }
            }
            break;
        }

        // Fall through


    default:
    skip:
        for (i = 0; i < mmatNum; i++) {
            vertexNum = readBuff->ReadU32();
            for (j = 0; j < vertexNum; j++) {
                readBuff->ReadS32();
            }
        }
        break;
    }
}

ccAnm::ccAnm()
{
    lightGrp.begin = 0;
    lightGrp.end = 0;
    clumpListRoot = 0;
    frameSpd = 256;
    anmIndex = 0;
    anmChunk = 0;
    noteRoot = 0;
    cam = 0;
    modifyMat = 0;
    workRoot = 0;
    optFlag = 0;
    PcResetStep();


    funcNoteProcess = funcDefaultNoteProcess;
}
// Back to the first frame's data and controller state.
static inline void RewindAnm(ccAnm* anm)
{
    for (ccAnmCtrlWork* now = anm->workRoot; now; now = now->next) {
        anm->ResetAnmCtrlWork(now);
    }
    anm->reader.SetDataAdrs(anm->anmChunk->data);
}

static inline void FreeCtrlWork(ccAnm* anm)
{
    if (anm->workRoot) {
        ccAnmCtrlWork* next;
        ccAnmCtrlWork* now;

        now = anm->workRoot;
        while (now) {
            next = now->next;
            ccFree(now);
            now = next;
        }

        anm->workRoot = 0;
    }
}

ccAnm::~ccAnm()
{
    ccAnmClumpList* now;
    ccAnmClumpList* next;

    if (anmChunk) {
        HitDisable();
    }

    now = clumpListRoot;
    if (now) {
        do {
            next = now->next;
            ccFree(now);
            now = next;
        } while (now);
    }

    FreeCtrlWork(this);
    if (anmIndex) {
        DeleteAnmIndex();
    }

    if (modifyMat) {
        ccFree(modifyMat);
    }

    if (noteRoot) {
        noteRoot->DelAll();
        noteRoot = 0;
    }
}

void ccAnm::DeleteAnmIndex()
{
    ccAnmIndex* l_anmIndex;
    unsigned int l_indexNum;
    unsigned int i;
    l_anmIndex = anmIndex;
    l_indexNum = anmChunk->indexNum;

    for (i = 0; i < l_indexNum; i++) {
        if (l_anmIndex[i].flag & 1) {
            switch (anmIndex[i].ccstag) {
            case 0x100:
                delete (ccObj*)l_anmIndex[i].subst;
                break;
            case 0xD00:
                delete (ccPart*)l_anmIndex[i].subst;
                break;
            case 0xE00:
                delete (ccEffObj*)l_anmIndex[i].subst;
                break;
            case 0x500:
                delete (ccCam*)l_anmIndex[i].subst;
                break;
            case 0x600:
                delete (ccLight*)l_anmIndex[i].subst;
                break;
            case 0x800:
                delete (ccModel*)l_anmIndex[i].subst;
                break;
            case 0x1900:
                delete (ccMorpher*)l_anmIndex[i].subst;
                break;
            }
        }
    }
    ccFree(anmIndex);
}

void ccAnm::ApplyClump(ccClump* clump, ccStream*)
{
    ccAnmClumpList* cl;



    cl = (ccAnmClumpList*)ccMalloc(sizeof(ccAnmClumpList));
    cl->clump = clump;

    cl->next = clumpListRoot;
    clumpListRoot = cl;
}

void ccAnm::ResetAnmCtrlWork(ccAnmCtrlWork* wp)
{
    char* work;
    work = (char*)(wp + 1);
    switch (wp->ctrl->ccstag) {
    case 0x102: {
        ccAnmObjCtrl* ctrl = (ccAnmObjCtrl*)wp->ctrl;

        ccAnmCtrlFVec3_Init(work, ctrl->trans, ctrl->flag.trans);
        ccAnmCtrlRot_Init(work, ctrl->rot, ctrl->flag.rot);
        ccAnmCtrlFVec3_Init(work, ctrl->scale, ctrl->flag.scale);
        ccAnmCtrlFloat_Init(work, ctrl->tp, ctrl->flag.tp);

        break;
    }
    case 0x202: {
        ccAnmMatCtrl* ctrl = (ccAnmMatCtrl*)wp->ctrl;

        ccAnmCtrlFloat_Init(work, ctrl->upos, ctrl->flag.upos);
        ccAnmCtrlFloat_Init(work, ctrl->vpos, ctrl->flag.vpos);

        break;
    }
    case 0x603: {
        ccAnmDistantLightCtrl* ctrl = (ccAnmDistantLightCtrl*)wp->ctrl;

        ccAnmCtrlRot_Init(work, ctrl->rot, ctrl->flag.rot);
        ccAnmCtrlColor_Init(work, ctrl->color, ctrl->flag.color);
        ccAnmCtrlFloat_Init(work, ctrl->intensity, ctrl->flag.intensity);

        break;
    }
    case 0x605: {
        ccAnmDirectLightCtrl* ctrl = (ccAnmDirectLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Init(work, ctrl->trans, ctrl->flag.trans);
        ccAnmCtrlRot_Init(work, ctrl->rot, ctrl->flag.rot);
        ccAnmCtrlColor_Init(work, ctrl->color, ctrl->flag.color);
        ccAnmCtrlFloat_Init(work, ctrl->intensity, ctrl->flag.intensity);
        ccAnmCtrlFloat_Init(work, ctrl->farDownStart, ctrl->flag.farDownStart);
        ccAnmCtrlFloat_Init(work, ctrl->farDownEnd, ctrl->flag.farDownEnd);
        ccAnmCtrlFloat_Init(work, ctrl->hotSpot, ctrl->flag.hotSpot);
        ccAnmCtrlFloat_Init(work, ctrl->fallOff, ctrl->flag.fallOff);

        break;
    }
    case 0x607: {
        ccAnmSpotLightCtrl* ctrl = (ccAnmSpotLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Init(work, ctrl->trans, ctrl->flag.trans);
        ccAnmCtrlRot_Init(work, ctrl->rot, ctrl->flag.rot);
        ccAnmCtrlColor_Init(work, ctrl->color, ctrl->flag.color);
        ccAnmCtrlFloat_Init(work, ctrl->intensity, ctrl->flag.intensity);
        ccAnmCtrlFloat_Init(work, ctrl->farDownStart, ctrl->flag.farDownStart);
        ccAnmCtrlFloat_Init(work, ctrl->farDownEnd, ctrl->flag.farDownEnd);
        ccAnmCtrlFloat_Init(work, ctrl->hotSpot, ctrl->flag.hotSpot);
        ccAnmCtrlFloat_Init(work, ctrl->fallOff, ctrl->flag.fallOff);

        break;
    }
    case 0x609: {
        ccAnmOmniLightCtrl* ctrl = (ccAnmOmniLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Init(work, ctrl->trans, ctrl->flag.trans);
        ccAnmCtrlColor_Init(work, ctrl->color, ctrl->flag.color);
        ccAnmCtrlFloat_Init(work, ctrl->intensity, ctrl->flag.intensity);
        ccAnmCtrlFloat_Init(work, ctrl->farDownStart, ctrl->flag.farDownStart);
        ccAnmCtrlFloat_Init(work, ctrl->farDownEnd, ctrl->flag.farDownEnd);
        break;
    }
    }
}

void ccAnm::InitAnmCtrlWork(ccAnmCtrl* c, ccAnmIndex* anmIndex)
{
    unsigned int size;

    size = sizeof(ccAnmCtrlWork);
    switch (c->ccstag) {
    case 0x102: {
        ccAnmObjCtrl* ctrl = (ccAnmObjCtrl*)c;

        size += ccAnmCtrlFVec3_GetSize(ctrl->flag.trans);
        size += ccAnmCtrlRot_GetSize(ctrl->flag.rot);
        size += ccAnmCtrlFVec3_GetSize(ctrl->flag.scale);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.tp);

        break;
    }
    case 0x202: {
        ccAnmMatCtrl* ctrl = (ccAnmMatCtrl*)c;

        size += ccAnmCtrlFloat_GetSize(ctrl->flag.upos);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.vpos);

        break;
    }
    case 0x603: {
        ccAnmDistantLightCtrl* ctrl = (ccAnmDistantLightCtrl*)c;
        size += ccAnmCtrlRot_GetSize(ctrl->flag.rot);
        size += ccAnmCtrlColor_GetSize(ctrl->flag.color);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.intensity);

        break;
    }
    case 0x605: {
        ccAnmDirectLightCtrl* ctrl = (ccAnmDirectLightCtrl*)c;
        size += ccAnmCtrlFVec3_GetSize(ctrl->flag.trans);
        size += ccAnmCtrlRot_GetSize(ctrl->flag.rot);
        size += ccAnmCtrlColor_GetSize(ctrl->flag.color);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.intensity);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownStart);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownEnd);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.hotSpot);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.fallOff);

        break;
    }
    case 0x607: {
        ccAnmSpotLightCtrl* ctrl = (ccAnmSpotLightCtrl*)c;
        size += ccAnmCtrlFVec3_GetSize(ctrl->flag.trans);
        size += ccAnmCtrlRot_GetSize(ctrl->flag.rot);
        size += ccAnmCtrlColor_GetSize(ctrl->flag.color);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.intensity);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownStart);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownEnd);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.hotSpot);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.fallOff);

        break;
    }
    case 0x609: {
        ccAnmOmniLightCtrl* ctrl = (ccAnmOmniLightCtrl*)c;
        size += ccAnmCtrlFVec3_GetSize(ctrl->flag.trans);
        size += ccAnmCtrlColor_GetSize(ctrl->flag.color);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.intensity);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownStart);
        size += ccAnmCtrlFloat_GetSize(ctrl->flag.farDownEnd);
        break;
    }
    }

    ccAnmCtrlWork* wp;

    wp = (ccAnmCtrlWork*)ccMalloc(size);

    wp->next = workRoot;
    workRoot = wp;

    wp->ctrl = c;
    wp->anmIndex = anmIndex;

    ResetAnmCtrlWork(wp);
}

// Offset is relative to the material's crop origin
static inline void SetMaterialUV(ccMaterial* material, int u, int v)
{
    material->u = u - material->chunk->cropU;
    material->v = v - material->chunk->cropV;
}

void ccAnm::SetAnmCtrlWork(ccAnmCtrlWork* wp, int time)
{
    char* work;
    work = (char*)(wp + 1);
    switch (wp->ctrl->ccstag) {
    case 0x102: {








        class S0 {
        public:
            sceVu0FVECTOR tr;
            sceVu0FMATRIX m0;
            sceVu0FMATRIX m1;
            sceVu0FMATRIX m2;
            float tp;
        }* s = (S0*)ccSpadAlloc(sizeof(S0));
        ccAnmObjCtrl* ctrl = (ccAnmObjCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Set(s->tr, work, time, ctrl->flag.trans);
        ccAnmCtrlRot_Set(s->m2, work, time, ctrl->flag.rot);
        ccAnmCtrlFVec3_Set(s->m1, work, time, ctrl->flag.scale);
        ccAnmCtrlFloat_Set(s->tp, work, time, ctrl->flag.tp, 1.0f);

        sceVu0MulMatrix(s->m0, s->m2, s->m1);
        sceVu0TransMatrix(s->m0, s->m0, s->tr);
        switch (wp->anmIndex->ccstag) {
        case 0x100: {
            ccObj* obj = (ccObj*)wp->anmIndex->subst;
            sceVu0CopyMatrix(obj->matrix, s->m0);
            obj->matCalcSW = 1;
            obj->SetTransparency(s->tp);
            break;
        }
        case 0xE00: {
            ccEffObj* eff = (ccEffObj*)wp->anmIndex->subst;

            if ((eff->partFlag & 1) && !eff->CheckAnimate()) {

                if (s->tr[0] != 0.0f || s->tr[1] != 0.0f || s->tr[2] != 0.0f) {


                    eff->StartAnm();
                }
            }
            else if (eff->localtp == 0.0f && s->tp != 0.0f) {


                eff->StartAnm();
            }

            sceVu0CopyMatrix(eff->matrix, s->m0);
            eff->matCalcSW = 1;
            eff->SetTransparency(s->tp);


            eff->eff.scaleX = s->m1[0][0];
            eff->eff.scaleY = s->m1[1][1];
            break;
        }
        case 0xD00: {
            ccPart* part = (ccPart*)wp->anmIndex->subst;
            sceVu0CopyMatrix(part->matrix, s->m0);
            part->matCalcSW = 1;
            break;
        }
        }
        ccSys->spadAdrs = (upointer)s;

        break;
    }
    case 0x202: {




        S1* s = (S1*)ccSpadAlloc(sizeof(S1));
        ccAnmMatCtrl* ctrl = (ccAnmMatCtrl*)wp->ctrl;
        ccAnmModifyMat* mma;
        ccMaterial* material;
        int i;
        ccAnmCtrlFloatUV_Set(s->uf, work, time, ctrl->flag.upos, 0.0f);
        ccAnmCtrlFloatUV_Set(s->vf, work, time, ctrl->flag.vpos, 0.0f);

        s->u = (int)(4096.0f * s->uf);
        s->v = (int)(4096.0f * s->vf);


        mma = (ccAnmModifyMat*)wp->anmIndex->subst;
        for (i = 0; i < mma->substNum; i++) {
            material = mma->substTbl[i];
            SetMaterialUV(material, s->u, s->v);
        }
        ccSys->spadAdrs = (upointer)s;

        break;
    }
    case 0x603: {












        SLightWork* s0 = (SLightWork*)ccSpadAlloc(sizeof(*s0));
        ccDistantLight* light0 = (ccDistantLight*)wp->anmIndex->subst;
        ccAnmDistantLightCtrl* ctrl0 = (ccAnmDistantLightCtrl*)wp->ctrl;
        ccAnmCtrlRot_Set(s0->rot, work, time, ctrl0->flag.rot);
        ccAnmCtrlColor_Set(s0->color, work, time, ctrl0->flag.color);
        ccAnmCtrlFloat_Set(s0->inten, work, time, ctrl0->flag.intensity, 1.0f);
        sceVu0CopyMatrix(light0->ccCoord::matrix, s0->rot);
        light0->matCalcSW = 1;
        sceVu0CopyVector(light0->color, s0->color);
        light0->intensity = s0->inten;
        ccSys->spadAdrs = (upointer)s0;
#pragma stale_hascall(0, 0, 1)
        break;
    }
    case 0x605: {
        SLightWork* s1 = (SLightWork*)ccSpadAlloc(sizeof(*s1));
        ccDirectLight* light1 = (ccDirectLight*)wp->anmIndex->subst;
        ccAnmDirectLightCtrl* ctrl1 = (ccAnmDirectLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Set(s1->trans, work, time, ctrl1->flag.trans);
        ccAnmCtrlRot_Set(s1->rot, work, time, ctrl1->flag.rot);
        ccAnmCtrlColor_Set(&s1->color[0], work, time, ctrl1->flag.color);
        ccAnmCtrlFloat_Set(s1->inten, work, time, ctrl1->flag.intensity, 1.0f);
        ccAnmCtrlFloat_Set(s1->fards, work, time, ctrl1->flag.farDownStart, 0.0f);
        ccAnmCtrlFloat_Set(s1->farde, work, time, ctrl1->flag.farDownEnd, 0.0f);
        ccAnmCtrlFloat_Set(s1->hotsp, work, time, ctrl1->flag.hotSpot, 0.0f);
        ccAnmCtrlFloat_Set(s1->falof, work, time, ctrl1->flag.fallOff, 0.0f);
        sceVu0TransMatrix(s1->rot, s1->rot, s1->trans);
        sceVu0CopyMatrix(light1->ccCoord::matrix, s1->rot);
        light1->matCalcSW = 1;
        sceVu0CopyVector(light1->color, s1->color);
        light1->intensity = s1->inten;
        light1->farDownStart = s1->fards;
        light1->farDownEnd = s1->farde;
        light1->hotSpot = s1->hotsp;
        light1->fallOff = s1->falof;
        light1->fallOff2 = light1->fallOff * light1->fallOff;
        ccSys->spadAdrs = (upointer)s1;
#pragma stale_hascall(0, 1)
        break;
    }
    case 0x607: {
        SLightWork* s2 = (SLightWork*)ccSpadAlloc(sizeof(SLightWork));
        ccSpotLight* light2 = (ccSpotLight*)wp->anmIndex->subst;
        ccAnmSpotLightCtrl* ctrl2 = (ccAnmSpotLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Set(s2->trans, work, time, ctrl2->flag.trans);
        ccAnmCtrlRot_Set(s2->rot, work, time, ctrl2->flag.rot);
        ccAnmCtrlColor_Set(s2->color, work, time, ctrl2->flag.color);
        ccAnmCtrlFloat_Set(s2->inten, work, time, ctrl2->flag.intensity, 1.0f);
        ccAnmCtrlFloat_Set(s2->fards, work, time, ctrl2->flag.farDownStart, 0.0f);
        ccAnmCtrlFloat_Set(s2->farde, work, time, ctrl2->flag.farDownEnd, 0.0f);
        ccAnmCtrlFloat_Set(s2->hotsp, work, time, ctrl2->flag.hotSpot, 0.0f);
        ccAnmCtrlFloat_Set(s2->falof, work, time, ctrl2->flag.fallOff, 0.0f);
        sceVu0TransMatrix(s2->rot, s2->rot, s2->trans);
        sceVu0CopyMatrix(light2->ccCoord::matrix, s2->rot);
        light2->matCalcSW = 1;
        sceVu0CopyVector(light2->color, s2->color);
        light2->intensity = s2->inten;
        light2->farDownStart = s2->fards;
        light2->farDownEnd = s2->farde;
        light2->hotSpot = ((3.1415927f * s2->hotsp) / 180.0f) / 2.0f;
        light2->hotSpotTan = tanf(light2->hotSpot);
        light2->fallOff = ((3.1415927f * s2->falof) / 180.0f) / 2.0f;
        light2->fallOffTan = tanf(light2->fallOff);
        ccSys->spadAdrs = (upointer)s2;

        break;
    }
    case 0x609: {
        SLightWork* s3 = (SLightWork*)ccSpadAlloc(sizeof(SLightWork));
        ccOmniLight* light3 = (ccOmniLight*)wp->anmIndex->subst;
        ccAnmOmniLightCtrl* ctrl3 = (ccAnmOmniLightCtrl*)wp->ctrl;
        ccAnmCtrlFVec3_Set(s3->trans, work, time, ctrl3->flag.trans);
        ccAnmCtrlColor_Set(s3->color, work, time, ctrl3->flag.color);
        ccAnmCtrlFloat_Set(s3->inten, work, time, ctrl3->flag.intensity, 1.0f);
        ccAnmCtrlFloat_Set(s3->fards, work, time, ctrl3->flag.farDownStart, 0.0f);
        ccAnmCtrlFloat_Set(s3->farde, work, time, ctrl3->flag.farDownEnd, 0.0f);
        light3->SetTransMatrix(s3->trans);
        sceVu0CopyVector(light3->color, s3->color);
        light3->intensity = s3->inten;
        light3->farDownStart = s3->fards;
        light3->farDownEnd = s3->farde;
        light3->farDownEnd2 = light3->farDownEnd * light3->farDownEnd;
        ccSys->spadAdrs = (upointer)s3;
        break;
    }
    }
}

static inline void AddModifyMatName(ccAnmModifyMatAll* mma, char (*name)[30])
{
    mma->modifyMatTbl[mma->matNum++].name = name;
}

// matNum entries, 16 substitutes each
static inline ccAnmModifyMatAll* NewModifyMatAll(int matNum)
{
    ccAnmModifyMatAll* mma;
    unsigned int i;

    mma = (ccAnmModifyMatAll*)ccMalloc(matNum * (sizeof(ccAnmModifyMat) + 16 * sizeof(ccMaterial*)) + sizeof(ccAnmModifyMatAll));
    mma->modifyMatNum = matNum;
    mma->matNum = 0;
    mma->substTbl = (ccMaterial**)&mma->modifyMatTbl[matNum];
    for (i = 0; i < matNum; i++) {
        mma->modifyMatTbl[i].substTbl = &mma->substTbl[i * 16];
        mma->modifyMatTbl[i].substNum = 0;
    }

    return mma;
}

void ccAnm::SetAnm(ccAnmChunk* l_anmChunk, unsigned int)
{
    unsigned int i;
    unsigned int j;
    unsigned int matNo;
    ccAnmClumpList* cl;
    ccObj* obj;
    ccModel* model;
    ccChunkIndex* index;
    unsigned int l_indexNum;
    ccAnmIndexTbl* l_anmIndexTbl;
    ccChunkIndex** l_indexTbl;
    ccAnmIndex* l_anmIndex;
    ccCoord* coord;
    ccModel** modelTblP0;
    ccLight* light;
    ccModel** modelTblP1;
    ccModelChunk* modelChunk;
    static ccModel* modelTbl[64];

    if (anmIndex) {
        DeleteAnmIndex();
    }

    FreeCtrlWork(this);
    cam = 0;
    reader.SetDataAdrs(l_anmChunk->data);
    stream = l_anmChunk->stream;
    stream->readBuff = &reader;
    frameNow = 0;
    frameCnt = 0;
    PcResetStep();
    anmChunk = l_anmChunk;
    l_indexNum = l_anmChunk->indexNum;
    l_anmIndexTbl = l_anmChunk->indexTbl;
    l_indexTbl = (ccChunkIndex**)ccMalloc(l_indexNum * sizeof(ccChunkIndex*));
    for (i = 0; i < l_indexNum; i++) {
        index = ccGetExternalIndex(l_anmIndexTbl[i].index);
        l_indexTbl[i] = index;
    }

    l_anmIndex = anmIndex = (ccAnmIndex*)ccMalloc(l_indexNum * sizeof(ccAnmIndex));
    for (i = 0; i < l_indexNum; i++) {
        l_anmIndex[i].subst = 0;
        l_anmIndex[i].flag = 1;
        l_anmIndex[i].ccstag = l_indexTbl[i]->ccstag;
        l_indexTbl[i]->anmIndex = &l_anmIndex[i];
        if (l_anmIndexTbl[i].ctrl) {
            InitAnmCtrlWork(l_anmIndexTbl[i].ctrl, &l_anmIndex[i]);
        }
    }

    if (modifyMat) {
        ccFree(modifyMat);
        modifyMat = 0;
    }

    if (l_anmChunk->matNum) {
        modifyMat = NewModifyMatAll(l_anmChunk->matNum);
        for (i = 0; i < l_indexNum; i++) {
            index = l_anmIndexTbl[i].index;
            if (index->ccstag == 0x200) {
                AddModifyMatName(modifyMat, (char (*)[30])index->name);
            }
        }
    }

    for (cl = clumpListRoot; cl; cl = cl->next) {
        for (i = 0; i < cl->clump->objNum; i++) {
            coord = cl->clump->objTbl[i];
            switch (coord->ccstag) {
            case 0x100:
                obj = (ccObj*)coord;
                index = ccGetExternalIndex(obj->index);
                obj->modifier = 0;
                if (index->anmIndex) {
                    index->anmIndex->subst = obj;
                    index->anmIndex->flag = 6;
                }

                model = obj->model;
                if (model) {
                    if (model->index->anmIndex) {
                        model->index->anmIndex->subst = model;
                        model->index->anmIndex->flag = 0;
                    }

                    if (modifyMat) {
                        for (j = 0; j < model->useMatNum; j++) {
                            AddSubstMaterial(modifyMat, model->useMatTbl[j]);
                        }
                    }
                }
                break;
            case 0xE00:
            case 0xD00:
                ccHalt();
                break;
            }
        }
    }

    modelTblP0 = modelTbl;
    matNo = 0;
    for (i = 0; i < l_indexNum; i++) {
        if (l_anmIndex[i].flag & 1) {
            index = l_indexTbl[i];
            switch (index->ccstag) {
            case 0x100:
                obj = new ccObj((ccObjChunk*)index->chunk, 0, 0);
                obj->index = l_anmIndexTbl[i].index;
                l_anmIndex[i].subst = obj;
                l_anmIndex[i].flag |= 6;
                if (obj->model) {
                    if (obj->model->type & 6) {
                        *modelTblP0++ = obj->model;
                    }

                    if (modifyMat) {
                        for (j = 0; j < obj->model->useMatNum; j++) {
                            AddSubstMaterial(modifyMat, obj->model->useMatTbl[j]);
                        }
                    }
                }
                break;
            case 0xE00:
                l_anmIndex[i].subst = new ccEffObj((ccEffChunk*)index->chunk);
                l_anmIndex[i].flag |= 6;
                break;
            case 0xD00:
                l_anmIndex[i].subst = new ccPart((ccPartChunk*)index->chunk);
                l_anmIndex[i].flag |= 2;
                break;
            case 0x800:
                l_anmIndex[i].subst = new ccModel((ccModelChunk*)index->chunk, 0, 0);
                l_anmIndex[i].flag = 1;
                break;
            case 0x1900:
                l_anmIndex[i].subst = new ccMorpher;
                l_anmIndex[i].flag = 1;
                break;
            case 0x500:
                cam = new ccCam((ccCamChunk*)index->chunk);
                l_anmIndex[i].subst = cam;
                break;
            case 0x600:
                light = ccCreateLight((ccLightChunk*)index->chunk);
                light->parent = this;
                l_anmIndex[i].subst = light;
                if (optFlag & 1) {
                    ccDrawEnv::active->lightGrp.AddGrp(light);
                }
                else {
                    lightGrp.AddGrp(light);
                }
                break;
            case 0x200:
                l_anmIndex[i].subst = &modifyMat->modifyMatTbl[matNo++];
                break;
            }
        }
    }

    for (modelTblP1 = modelTbl; modelTblP1 < modelTblP0; modelTblP1++) {
        model = *modelTblP1;
        modelChunk = (ccModelChunk*)model->index->chunk;
        model->dupFlag |= 0x40;
        model->objNum = modelChunk->objIndexNum;
        model->objTbl = (ccCoord**)ccMalloc(model->objNum * sizeof(ccCoord*));
        for (i = 0; i < model->objNum; i++) {
            if (modelChunk->objIndexTbl[i]->anmIndex) {
                model->objTbl[i] = (ccCoord*)modelChunk->objIndexTbl[i]->anmIndex->subst;
            }
            else {
                model->objTbl[i] = 0;
            }
        }
    }

    for (i = 0; i < l_indexNum; i++) {
        if (l_anmIndex[i].flag & 2) {
            if (l_anmChunk->parentTbl[i] != -1) {
                ((ccCoord*)l_anmIndex[i].subst)->parent = (ccCoord*)l_anmIndex[l_anmChunk->parentTbl[i]].subst;
            }
            else {
                ((ccCoord*)l_anmIndex[i].subst)->parent = this;
            }
        }
    }

    for (i = 0; i < l_indexNum; i++) {
        switch (l_indexTbl[i]->ccstag) {
        case 0x100:
            index = l_anmIndexTbl[i].index;
            if (index->ccstag == 0x100) {
                ccObjChunk* chunk = (ccObjChunk*)index->chunk;

                if (chunk && chunk->modifierIndex) {
                    ((ccObj*)l_anmIndex[i].subst)->modifier = (ccModifier*)chunk->modifierIndex->anmIndex->subst;
                }
            }
            else {
                ccExtObjChunk* chunk = (ccExtObjChunk*)index->chunk;

                if (chunk && chunk->modifierIndex) {
                    ((ccObj*)l_anmIndex[i].subst)->modifier = (ccModifier*)chunk->modifierIndex->anmIndex->subst;
                }
            }
            break;
        }
    }

    for (i = 0; i < l_indexNum; i++) {
        index = l_indexTbl[i];
        index->anmIndex = 0;
    }

    ccFree(l_indexTbl);
}

void ccAnm::SetAnm(ccStream* ccsc, char* name, unsigned int chgframe)
{

    SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0), chgframe);
}

void ccAnm::SetLightEnv(ccAnmOption opt)
{
    optFlag = (optFlag & ~1) | (opt & 1);
}

void ccAnm::GetSubstAdrs(const char* name, ccSubstSearchResult* result)
{
    ccSearchChunkName tmp;
    int i;
    ccSetSearchChunkName(tmp, name);

    // A wildcard can select several entries. SetTbl keeps each substitute address once.
    for (i = 0; i < anmChunk->indexNum; i++) {
        if (ccMatchIndex(tmp, anmChunk->indexTbl[i].index)) {
            result->SetTbl(anmIndex[i].subst, anmIndex[i].ccstag);
        }
    }
}

void* ccAnm::GetSubstAdrsF(const char* name, bool f)
{
    ccSearchChunkName tmp;
    int i;
    ccSetSearchChunkName(tmp, name);

    // Index order determines which substitute a wildcard returns.
    for (i = 0; i < anmChunk->indexNum; i++) {
        if (ccMatchIndex(tmp, anmChunk->indexTbl[i].index)) {
            return anmIndex[i].subst;
        }
    }

    if (f == false) {
        // Required lookups halt when no substitute matches.
        ccHalt();
    }
    return 0;
}

void ccAnm::HitEnable()
{
    for (int i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x800:
            if (((ccModel*)anmIndex[i].subst)->hit) {
                ((ccModel*)anmIndex[i].subst)->hit->HitEnable(0);
            }
            break;
        case 0x100:
            if (((ccObj*)anmIndex[i].subst)->model && ((ccObj*)anmIndex[i].subst)->model->hit) {
                ((ccObj*)anmIndex[i].subst)->model->hit->HitEnable(0);
            }
            break;
        }
    }
}

void ccAnm::HitEnable(int type)
{
    for (int i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x800:
            ((ccModel*)anmIndex[i].subst)->HitEnable(type);
            break;
        case 0x100:

            if (((ccObj*)anmIndex[i].subst)->model) {
                ((ccObj*)anmIndex[i].subst)->model->HitEnable(type);
            }
            break;
        }
    }
}

void ccAnm::HitDisable()
{
    for (int i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x800:
            if (((ccModel*)anmIndex[i].subst)->hit) {
                ((ccModel*)anmIndex[i].subst)->hit->HitDisable();
            }
            break;
        case 0x100:
            if (((ccObj*)anmIndex[i].subst)->model && ((ccObj*)anmIndex[i].subst)->model->hit) {
                ((ccObj*)anmIndex[i].subst)->model->hit->HitDisable();
            }
            break;
        }
    }
}

void ccAnm::SetHitMatrix()
{
    int i;
    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            ((ccObj*)anmIndex[i].subst)->SetHitMatrix();
            break;
        }
    }
}

void ccAnm::NoteProcess()
{
    ccAnmNote* note;
    if (funcNoteProcess) {
        if ((note = noteRoot) != 0) {
            do {
                funcNoteProcess(note);
            } while ((note = note->next) != 0);
        }
    }
}

int ccAnm::_AnimateForward(unsigned int addframe)
{
    unsigned int fnow;
    unsigned int fdec;
    unsigned int fmax;
    unsigned int overshoot;
    int flg;
    ccAnmCtrlWork* now;
#ifdef PC_PORT
    if (noteRoot) { // (DelAll on none does nothing; a member call through null is undefined in C++)
        noteRoot->DelAll();
    }
#else
    noteRoot->DelAll();
#endif
    noteRoot = 0;
    if (loopPending && !PC_DynamicTimestepActive()) {
        // The dynamic timestep went off mid-loop: wrap here, as the classic step would have at the mark.
        loopPending = 0;
        RewindAnm(this);
        frameNow = 0;
        frameCnt = 0;
    }


    fnow = frameNow;
    fdec = addframe + ((fnow << 8) + frameCnt);
    fmax = (anmChunk->frameMax - 1) << 8;
    overshoot = 0;
    flg = 0;


    if (fdec > fmax) {
        overshoot = fdec - fmax;
        addframe -= overshoot;
        fdec = fmax;
        flg = 1;
    }



    if (addframe) {
        for (now = workRoot; now; now = now->next) {
            SetAnmCtrlWork(now, addframe);
        }
    }



    stream->readBuff = &reader;
    frameCnt = fdec & 0xFF;
    frameNow = (fdec >>= 8);
    if (fnow != fdec && !loopPending) {


        stream->anm = this;
        stream->anmIndex = anmIndex;
        flg = 0;

        fnow = stream->DecodeFrameChunk(fnow, fdec, 0);


        if (fnow == static_cast<unsigned int>(-2)) {

            if (PC_DynamicTimestepActive()) {
                loopPending = 1; // wrap at fmax (below), not at the mark, so sub-frame stepping never snaps back early
            }
            else {
                RewindAnm(this);
                frameNow = 0;
                frameCnt = 0;
            }
        }
        else if (fnow == static_cast<unsigned int>(-1)) {
            flg = 1;
        }
        primed = 1;
    }
    if (loopPending && ((frameNow << 8) + frameCnt) >= fmax) {
        loopPending = 0;
        flg = 0;
        RewindAnm(this);
        overshoot = fmax ? (overshoot % fmax) : 0;
        for (now = workRoot; now; now = now->next) {
            SetAnmCtrlWork(now, overshoot);
        }
        frameCnt = overshoot & 0xFF;
        frameNow = overshoot >> 8;
        if (frameNow > 0) {
            stream->anm = this;
            stream->anmIndex = anmIndex;
            stream->DecodeFrameChunk(0, frameNow, 0);
        }
    }
    return flg;
}
// AnimateForward under the dynamic timestep: frameSpd per tick, spread over the tick's rendered frames.
// The step is read off game time (tick count + phase), not summed per animation, so the animation stands on a
// whole number of steps at every tick and tick code that tests frameNow sees each frame exactly once.
int ccAnm::PcAnimateForward()
{
    const unsigned int spd = frameSpd;
    const unsigned int tick = PC_FixedTickCount();
    const unsigned int frame = PC_RenderFrameCount();
    unsigned int add;
    if (PC_InFixedDtScope()) {
        // A tick's own step: all of frameSpd, less what a render-rate step has taken of this tick.
        add = (primed && !pcStepFixed && pcStepTick == tick && pcStepSub < spd) ? spd - pcStepSub : spd;
        pcStepSub = spd; // a later render-rate step in this tick adds nothing
        pcFirstLive = 0;
        pcStepFixed = 1;
        if (spd > 0) {
            primed = 1;
        }
    }
    else {
        const float phase = PC_TickPhase();
        unsigned int sub = 0;
        if (!primed) {
            // The first step after SetAnm is one whole frameSpd, as retail's.
            add = spd;
            if (spd > 0) {
                primed = 1;
                pcFirstTick = tick;
                pcFirstPhase = phase;
                pcFirstLive = 1;
            }
        }
        else {
            if (pcFirstLive && tick == pcFirstTick) {
                // The rest of that tick is spread up to the next, to land on the tick grid.
                const float left = 1.0f - pcFirstPhase;
                float t = left > 0.001f ? (phase - pcFirstPhase) / left : 0.0f;
                if (t < 0.0f) {
                    t = 0.0f;
                }
                else if (t > 0.999999f) {
                    t = 0.999999f;
                }
                sub = (unsigned int)((float)spd * t);
            }
            else {
                pcFirstLive = 0;
                sub = (unsigned int)((float)spd * phase);
            }
            unsigned int ticks = tick - pcStepTick;
            if (ticks > 1 && frame - pcStepFrame > 1) {
                // Not stepped last frame: one step, not one per tick sat out.
                ticks = 1;
            }
            const int d = (int)(spd * ticks + sub) - (int)pcStepSub;
            add = d > 0 ? (unsigned int)d : 0;
            if (ticks == 0 && sub < pcStepSub) {
                sub = pcStepSub; // this tick has had more already
            }
        }
        pcStepSub = sub;
        pcStepFixed = 0;
    }
    pcStepTick = tick;
    pcStepFrame = frame;
    if (add == 0 && spd > 0 && !loopPending && ((frameNow << 8) + frameCnt) >= ((anmChunk->frameMax - 1) << 8)) {
        // Resting on the last frame: ended, with no notes.
        if (noteRoot) {
            noteRoot->DelAll();
        }
        noteRoot = 0;
        return 1;
    }
    return _AnimateForward(add);
}

int ccAnm::_AnimateFrame(unsigned int frame)
{
    unsigned int fn;
    unsigned int f;
    void (*funcSave)(ccAnmNote*);
    ccAnmCtrlWork* now;
    if (!anmIndex) {
        return 0;
    }
    loopPending = 0;
    f = (frameNow << 8) + frameCnt;
    if (frame == f) {
#ifdef PC_PORT
        if (noteRoot) { // (as above)


            noteRoot->DelAll();
        }
#else
        noteRoot->DelAll();
#endif
        noteRoot = 0;
        return 0;
    }





    if (frame < f) {



        for (now = workRoot; now; now = now->next) {
            ResetAnmCtrlWork(now);
        }
        frameNow = 0;
        frameCnt = 0;
        f = 0;
        primed = 0;
    }



    funcSave = funcNoteProcess;
    funcNoteProcess = 0;

    fn = _AnimateForward(frame - f);

    funcNoteProcess = funcSave;
    return fn;
}

static inline ccView* ActiveViewOf()
{
    return ccLayer::active->view;
}

void ccAnm::Draw()
{
    int i;
    ccView* saveView;
    ccView* localView;
    unsigned int saveAmbient;

    if (cam) {

        saveView = ActiveViewOf();

        localView = (ccView*)ccMalloc(sizeof(ccView));
        *localView = *saveView;

        ccLayer::active->view = localView;
        ccLayer::active->view->SetView(*cam, 0);
    }


    ccDrawEnv::active->localLightGrp = &lightGrp;



    if (anmChunk->ambient != 0x80000000) {
        saveAmbient = ccDrawEnv::active->GetAmbient();
        ccDrawEnv::active->SetAmbient(anmChunk->ambient);
    }


    for (i = 0; i < anmChunk->indexNum; i++) {
        if (anmIndex[i].flag & 4) {
            switch (anmIndex[i].ccstag) {
            case 0x100:
                ((ccObj*)anmIndex[i].subst)->Draw(localtp);
                break;

            case 0xE00:
                ((ccEffObj*)anmIndex[i].subst)->DrawNoAnm();
                break;
            }
        }
    }


    if (cam) {
        ccFree(localView);
        ccLayer::active->view = saveView;
    }


    if (anmChunk->ambient != 0x80000000) {
        ccDrawEnv::active->SetAmbient(saveAmbient);
    }

    ccDrawEnv::active->localLightGrp = 0;
}

void ccAnm::GetAmbient(float* amb)
{
    amb[0] = (float)(anmChunk->ambient & 0xFF) / 255.0f;
    amb[1] = (float)((anmChunk->ambient >> 8) & 0xFF) / 255.0f;
    amb[2] = (float)((anmChunk->ambient >> 16) & 0xFF) / 255.0f;
}

void ccAnm::SetShadowSw(int sw)
{
    int i;

    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            ((ccObj*)anmIndex[i].subst)->shadowSW = sw;
            break;
        }
    }
}

static inline void SetEffectFog(ccEffObj* object, int sw)
{
    object->eff.SetPrim(FogPrim(object->eff.GetPrim(), sw));
}

void ccAnm::SetFogSw(int sw)
{
    int i;

    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            ((ccObj*)anmIndex[i].subst)->fogSW = sw;
            break;
        case 0xE00:
            SetEffectFog(static_cast<ccEffObj*>(anmIndex[i].subst), sw);
            break;
        }
    }
}

void ccAnm::SetRenderState(CC_RENDER_STATE_TYPE state, int value)
{
    for (int i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            ((ccObj*)anmIndex[i].subst)->SetRenderState(state, value);
            break;
        case 0xE00:
            ((ccEffObj*)anmIndex[i].subst)->SetRenderState(state, value);
            break;
        }
    }
}

inline void ccModel::SetBlendType(int type)
{
    *(ulong*)&alpha = alphaBlendTbl[type];
    if (!type) {
        SetRenderState(CCRS_ZWRITEENABLE, 1);
        flag &= ~0x20;
    }
    else {
        SetRenderState(CCRS_ZWRITEENABLE, 0);
        flag |= 0x20;
    }
}

void ccAnm::SetBlendType(unsigned char type)
{
    int i;
    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            if (((ccObj*)anmIndex[i].subst)->model) {
                ((ccObj*)anmIndex[i].subst)->model->SetBlendType(type);
            }
            break;
        case 0xE00:
            ((ccEffObj*)anmIndex[i].subst)->eff.SetBlendType(type);
            break;
        }
    }
}

void ccAnm::ChangeClut(ccClutChunk* clut1, ccClutChunk* clut2)
{
    int i;

    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            if (((ccObj*)anmIndex[i].subst)->model) {
                ((ccObj*)anmIndex[i].subst)->model->ChangeClut(clut1, clut2);
            }
            break;
        case 0xE00:
            ((ccEffObj*)anmIndex[i].subst)->ChangeClut(clut1, clut2);
            break;
        }
    }
}

void ccAnm::SetUV(int u, int v, ccMaterialChunk* check, int mask)
{
    int i;

    for (i = 0; i < anmChunk->indexNum; i++) {
        switch (anmIndex[i].ccstag) {
        case 0x100:
            if (((ccObj*)anmIndex[i].subst)->model) {
                ((ccObj*)anmIndex[i].subst)->model->SetUV(u, v, check, mask);
            }
            break;
        }
    }
}

// FAKEMATCH
static void DroppedBones(ccBoneData* bd)
{
    struct S {
        ccBoneData sv[10];
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->sv[0] = *bd;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH: locals of dropped code; retail keeps their array types
static void DroppedArrays()
{
    short a0[64];

    SyncDCache(a0, a0);
}
