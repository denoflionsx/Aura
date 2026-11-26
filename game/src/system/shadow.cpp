#include "system/ringbuff.h"
#include "system/shadow.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/syshelper.h"
#include "system/libcc3d.h"
#include "system/sysmem.h"
#include "system/system.h"
#include "system/sysdebug.h"

class gss_Gif00 {
public:
    /* 0x00 */ sceGsFrame frame;
    /* 0x08 */ ulong framea;
    /* 0x10 */ sceGsZbuf zbuf;
    /* 0x18 */ ulong zbufa;
    /* 0x20 */ sceGsFba fba;
    /* 0x28 */ ulong fbaa;
    /* 0x30 */ sceGsXyoffset xyoffset;
    /* 0x38 */ ulong xyoffseta;
    /* 0x40 */ sceGsTest test;
    /* 0x48 */ ulong testa;
    /* 0x50 */ sceGsRgbaq rgbaq;
    /* 0x58 */ ulong rgbaqa;
    /* 0x60 */ sceGsScissor scissor;
    /* 0x68 */ ulong scissora;
}; /* size 0x70 */

class gss_Gif0 {
public:
    /* 0x00 */ sceGifTag g0Tag;
    /* 0x10 */ gss_Gif00 g0;
}; /* size 0x80 */

// GS setup for drawing into the shadow buffer
class gss_Packet {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ gss_Gif0 gif0;
}; /* size 0xa0 */

class tfb_Gif00 {
public:
    /* 0x00 */ sceGsFrame frame;
    /* 0x08 */ ulong framea;
    /* 0x10 */ sceGsZbuf zbuf;
    /* 0x18 */ ulong zbufa;
    /* 0x20 */ sceGsFba fba;
    /* 0x28 */ ulong fbaa;
    /* 0x30 */ sceGsXyoffset xyoffset;
    /* 0x38 */ ulong xyoffseta;
    /* 0x40 */ sceGsTex1 tex1;
    /* 0x48 */ ulong tex1a;
    /* 0x50 */ sceGsClamp clamp;
    /* 0x58 */ ulong clampa;
    /* 0x60 */ sceGsTest test;
    /* 0x68 */ ulong testa;
    /* 0x70 */ sceGsRgbaq rgbaq;
    /* 0x78 */ ulong rgbaqa;
}; /* size 0x80 */

class tfb_Gif01 {
public:
    /* 0x00 */ sceGsTexflush texflush;
    /* 0x08 */ ulong texflusha;
    /* 0x10 */ sceGsTex0 tex0;
    /* 0x18 */ ulong tex0a;
    /* 0x20 */ sceGsScissor scissor;
    /* 0x28 */ ulong scissora;
    /* 0x30 */ sceGsUv uv0;
    /* 0x38 */ ulong uv0a;
    /* 0x40 */ sceGsXyz xyz0;
    /* 0x48 */ ulong xyz0a;
    /* 0x50 */ sceGsUv uv1;
    /* 0x58 */ ulong uv1a;
    /* 0x60 */ sceGsXyz xyz1;
    /* 0x68 */ ulong xyz1a;
}; /* size 0x70 */

class tfb_Gif0 {
public:
    /* 0x00 */ sceGifTag g0Tag;
    /* 0x10 */ tfb_Gif00 g0;
    /* 0x90 */ tfb_Gif01 g1[];
}; /* size 0x90 */

// Copies the frame buffer into the shadow buffer
class tfb_Packet {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ tfb_Gif0 gif0;
}; /* size 0xb0 */

class ftb_00 {
public:
    /* 0x00 */ sceGsFrame frame;
    /* 0x08 */ ulong framea;
    /* 0x10 */ sceGsXyoffset xyoffset;
    /* 0x18 */ ulong xyoffseta;
    /* 0x20 */ sceGsFba fba;
    /* 0x28 */ ulong fbaa;
    /* 0x30 */ sceGsTest test;
    /* 0x38 */ ulong testa;
    /* 0x40 */ sceGsZbuf zbuf;
    /* 0x48 */ ulong zbufa;
    /* 0x50 */ sceGsAlpha alpha;
    /* 0x58 */ ulong alphaa;
    /* 0x60 */ sceGsRgbaq rgbaq;
    /* 0x68 */ ulong rgbaqa;
    /* 0x70 */ sceGsScissor scissor;
    /* 0x78 */ ulong scissora;
    /* 0x80 */ sceGsXyz xyz0;
    /* 0x88 */ ulong xyz0a;
    /* 0x90 */ sceGsXyz xyz1;
    /* 0x98 */ ulong xyz1a;
}; /* size 0xa0 */

class ftb_0 {
public:
    /* 0x00 */ sceGifTag g0Tag;
    /* 0x10 */ ftb_00 g0;
}; /* size 0xb0 */

// Fills the shadow buffer with a sprite
class ftb_Packet {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ ftb_0 gif0;
}; /* size 0xd0 */

class fsb_Gif00_Sprite {
public:
    /* 0x00 */ sceGsUv uv0;
    /* 0x08 */ ulong uv0a;
    /* 0x10 */ sceGsXyz xyz0;
    /* 0x18 */ ulong xyz0a;
    /* 0x20 */ sceGsUv uv1;
    /* 0x28 */ ulong uv1a;
    /* 0x30 */ sceGsXyz xyz1;
    /* 0x38 */ ulong xyz1a;
}; /* size 0x40 */

class fsb_Gif00 {
public:
    /* 0x00 */ sceGsFrame frame;
    /* 0x08 */ ulong framea;
    /* 0x10 */ sceGsZbuf zbuf;
    /* 0x18 */ ulong zbufa;
    /* 0x20 */ sceGsXyoffset xyoffset;
    /* 0x28 */ ulong xyoffseta;
    /* 0x30 */ sceGsScissor scissor;
    /* 0x38 */ ulong scissora;
    /* 0x40 */ sceGsFba fba;
    /* 0x48 */ ulong fbaa;
    /* 0x50 */ sceGsTexflush texflush;
    /* 0x58 */ ulong texflusha;
    /* 0x60 */ sceGsTexa texa;
    /* 0x68 */ ulong texaa;
    /* 0x70 */ sceGsTex0 tex0;
    /* 0x78 */ ulong tex0a;
    /* 0x80 */ sceGsTex1 tex1;
    /* 0x88 */ ulong tex1a;
    /* 0x90 */ sceGsTest test;
    /* 0x98 */ ulong testa;
    /* 0xA0 */ sceGsClamp alpha;
    /* 0xA8 */ ulong alphaa;
    /* 0xB0 */ sceGsRgbaq rgbaq;
    /* 0xB8 */ ulong rgbaqa;
    /* 0xC0 */ fsb_Gif00_Sprite sp[];
}; /* size 0xc0 */

class fsb_Gif0 {
public:
    /* 0x00 */ sceGifTag f1Tag;
    /* 0x10 */ fsb_Gif00 f1;
}; /* size 0xd0 */

// Clears the shadow buffer to one alpha level
class fsb_Packet {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ fsb_Gif0 gif0;
}; /* size 0xf0 */

class ccShortVector3 {
public:
    /* 0x0 */ signed short x;
    /* 0x2 */ signed short y;
    /* 0x4 */ signed short z;
}; /* size 0x6 */

class ccShadowVertWork {
public:
    /* 0x0 */ ccShortVector3 vec;
    /* 0x6 */ signed short nid;
}; /* size 0x8 */

class ccShadowWork {
public:
    /* 0x00 */ signed short flag;
    /* 0x04 */ signed int id1;
    /* 0x08 */ signed int id2;
    /* 0x0C */ signed int idn1;
    /* 0x10 */ signed int idn2;
}; /* size 0x14 */

class sdnVif0 {
public:
    /* 0x00 */ unsigned int vif[4];
}; /* size 0x10 */

class sdpVif0 {
public:
    /* 0x00 */ unsigned int vif[12];
}; /* size 0x30 */

class sdpVif1 {
public:
    /* 0x00 */ unsigned int vif[8];
}; /* size 0x20 */

class sdpVif2 {
public:
    /* 0x00 */ unsigned int vif[4];
}; /* size 0x10 */

class ccShadowDmaPoly {
public:
    /* 0x00 */ ccShortVector3 v1;
    /* 0x06 */ signed short nid;
    /* 0x08 */ ccShortVector3 v2;
    /* 0x0E */ signed short d1;
    /* 0x10 */ ccShortVector3 v3;
    /* 0x16 */ signed short d2;
}; /* size 0x18 */

class sdsVif0 {
public:
    /* 0x00 */ unsigned int vif[4];
}; /* size 0x10 */

class sdsVif1 {
public:
    /* 0x00 */ unsigned int vif[8];
}; /* size 0x20 */

class sdsVif2 {
public:
    /* 0x00 */ unsigned int vif[4];
}; /* size 0x10 */

class ccShadowDmaSide {
public:
    /* 0x00 */ ccShortVector3 v1;
    /* 0x06 */ signed short idn1;
    /* 0x08 */ ccShortVector3 v2;
    /* 0x0E */ signed short idn2;
}; /* size 0x10 */

class Spad01 {
public:
    /* 0x000 */ sceVu0FMATRIX cs;
    /* 0x040 */ sceVu0FMATRIX lc;
    /* 0x080 */ sceVu0FMATRIX ls;
    /* 0x0C0 */ sceVu0FMATRIX m0;
    /* 0x100 */ sceVu0FMATRIX m1;
    /* 0x140 */ sceVu0FVECTOR ln;
    /* 0x150 */ sceVu0FVECTOR bbox[3];
    /* 0x180 */ sceVu0FVECTOR sv;
    /* 0x190 */ sceVu0FVECTOR n;
    /* 0x1A0 */ sceVu0FVECTOR clipXY;
    /* 0x1B0 */ sceVu0FVECTOR clipZ;
    /* 0x1C0 */ ulong alpha0;
    /* 0x1C8 */ ulong alpha1;
    /* 0x1D0 */ ulong alpha2;
    /* 0x1D8 */ ulong color0;
    /* 0x1E0 */ ulong color1;
    /* 0x1E8 */ ulong color2;
    /* 0x1F0 */ ccShadowPacket* shd;
    /* 0x200 */ sceVu0FVECTOR spos;
    /* 0x210 */ unsigned char nchk[494];
}; /* size 0x400 */
typedef char check_size_Spad01[sizeof(Spad01) == 0x400 ? 1 : -1];

class shdTransUp0 {
public:
    /* 0x00 */ sceVu0FVECTOR clipXY0;
    /* 0x10 */ sceVu0FVECTOR clipXY1;
    /* 0x20 */ sceVu0FVECTOR clipZ;
    /* 0x30 */ sceVu0FVECTOR clipMin;
    /* 0x40 */ sceVu0FVECTOR clipMax;
    /* 0x50 */ sceVu0FMATRIX local_screen;
    /* 0x90 */ ulong gtag0[2];
    /* 0xA0 */ ulong gtag1[2];
    /* 0xB0 */ ulong color0;
    /* 0xB8 */ ulong color0a;
    /* 0xC0 */ ulong color1;
    /* 0xC8 */ ulong color1a;
    /* 0xD0 */ ulong alpha0;
    /* 0xD8 */ ulong alpha0a;
    /* 0xE0 */ ulong alpha1;
    /* 0xE8 */ ulong alpha1a;
    /* 0xF0 */ sceVu0FVECTOR lightNormal;
    /* 0x100 */ sceVu0FVECTOR shadowVector;
}; /* size 0x110 */

class shdTransDma0 {
public:
    /* 0x00 */ sceDmaTag dmaTag;
    /* 0x10 */ unsigned int vifTag0[4];
    /* 0x20 */ shdTransUp0 up;
    /* 0x130 */ unsigned int vifTag1[4];
}; /* size 0x140 */

class shdTransDma1 {
public:
    /* 0x00 */ sceDmaTag dmaTag;
}; /* size 0x10 */

class shdTransDma4 {
public:
    /* 0x00 */ sceDmaTag dmaTag;
}; /* size 0x10 */

class shdTransPacket {
public:
    /* 0x000 */ shdTransDma0 d0;
    /* 0x140 */ shdTransDma1 d1;
    /* 0x150 */ shdTransDma4 d2;
}; /* size 0x160 */
typedef char check_size_shdTransPacket[sizeof(shdTransPacket) == 0x160 ? 1 : -1];

class BuffTransShdGif00_Sprite {
public:
    /* 0x00 */ sceGsClamp clamp;
    /* 0x08 */ ulong clampa;
    /* 0x10 */ sceGsUv uv0;
    /* 0x18 */ ulong uv0a;
    /* 0x20 */ sceGsXyz xyz0;
    /* 0x28 */ ulong xyz0a;
    /* 0x30 */ sceGsUv uv1;
    /* 0x38 */ ulong uv1a;
    /* 0x40 */ sceGsXyz xyz1;
    /* 0x48 */ ulong xyz1a;
}; /* size 0x50 */

class BuffTransShdGif00 {
public:
    /* 0x00 */ sceGsTexflush texflush;
    /* 0x08 */ ulong texflusha;
    /* 0x10 */ sceGsTexa texa;
    /* 0x18 */ ulong texaa;
    /* 0x20 */ sceGsTex0 tex0;
    /* 0x28 */ ulong tex0a;
    /* 0x30 */ sceGsTex1 tex1;
    /* 0x38 */ ulong tex1a;
    /* 0x40 */ sceGsTest test;
    /* 0x48 */ ulong testa;
    /* 0x50 */ sceGsClamp alpha;
    /* 0x58 */ ulong alphaa;
    /* 0x60 */ sceGsRgbaq rgbaq;
    /* 0x68 */ ulong rgbaqa;
    /* 0x70 */ sceGsZbuf zbuf;
    /* 0x78 */ ulong zbufa;
    /* 0x80 */ BuffTransShdGif00_Sprite sp[];
}; /* size 0x80 */

class BuffTransShdGif0 {
public:
    /* 0x00 */ sceGifTag f1Tag;
    /* 0x10 */ BuffTransShdGif00 f1;
}; /* size 0x90 */

// Shadow buffer over the frame, once per blur copy
class BuffTransShdPacket {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ BuffTransShdGif0 gif0;
}; /* size 0xb0 */

static void FillTexBuffer(ccLayer* layer, short tbp0, short tpsm, unsigned char tw, unsigned char th, unsigned int color, int alpha, unsigned int mask);

class ccShadowPolyWork {
public:
    /* 0x0 */ signed short id1;
    /* 0x2 */ signed short id2;
    /* 0x4 */ signed short id3;
    /* 0x6 */ signed short nid;
}; /* size 0x8 */

// Mesh edge: its two vertices and adjoining polygon normals

class Spad00 {
public:
    /* 0x00 */ sceVu0FVECTOR min;
    /* 0x10 */ sceVu0FVECTOR max;
    /* 0x20 */ sceVu0FVECTOR rv1;
    /* 0x30 */ sceVu0FVECTOR rv2;
    /* 0x40 */ sceVu0FVECTOR rv3;
    /* 0x50 */ sceVu0FVECTOR v1;
    /* 0x60 */ sceVu0FVECTOR v2;
    /* 0x70 */ sceVu0FVECTOR v3;
    /* 0x80 */ sceVu0FVECTOR n;
    /* 0x90 */ sceVu0FVECTOR n1;
    /* 0xA0 */ sceVu0FVECTOR* nTbl;
    /* 0xB0 */ sceVu0IVECTOR iv1;
    /* 0xC0 */ sceVu0IVECTOR iv2;
    /* 0xD0 */ sceVu0IVECTOR iv3;
    /* 0xE0 */ sceVu0IVECTOR in;
    /* 0xF0 */ sceVu0IVECTOR in1;
    /* 0x100 */ sceVu0IVECTOR* inTbl;
    /* 0x104 */ ccShadowPolyWork* pTbl;
    /* 0x108 */ ccShadowVertWork* vTbl;
    /* 0x10C */ ccShadowWork* wTbl;
    /* 0x110 */ int id1;
    /* 0x114 */ int id2;
    /* 0x118 */ int id3;
    /* 0x11C */ int idx;
    /* 0x120 */ int idmax;
    /* 0x124 */ short error;
    /* 0x126 */ short nNum;
    /* 0x128 */ int vNum;
    /* 0x12C */ int wNum;
    /* 0x130 */ int iNum;
    /* 0x134 */ int nf0;
    /* 0x138 */ int nf1;
    /* 0x13C */ int nf2;
}; /* size 0x140 */
#ifndef PC_PORT
typedef char check_size_Spad00[sizeof(Spad00) == 0x140 ? 1 : -1];
#endif

class ccBoneData;
class ccModelDmaColor;
class ccModelDmaNormal;
class ccModelDmaST;
class ccModelDmaVertex;

// Shadow-volume VIF blocks: normals, polygon and edge batches (24 max)

// VU1 entry points for the polygon and edge batches
extern unsigned int mc_DrawShadow2[];
extern unsigned int mc_DrawShadow3[];

// VU0 bounding-box and VU1 shadow entry points, from ccInitDL.dsm
extern unsigned int mc0_CheckBoundingBoxShadow[];
extern unsigned int mc_DrawShadow1[];

static inline void SetDmaTag(sceDmaTag* t, int id, int qwc)
{
    *(u_long128*)t = 0;
    t->id = id;
    t->qwc = qwc;
}

static inline void SetRefTag(sceDmaTag* t, void* data, unsigned int size)
{
    *(u_long128*)t = 0;
    t->id = 0x30;
    t->qwc = size >> 4;
    t->next = (sceDmaTag*)data;
}

inline void CopyIVector(int* dst, int* src)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

inline void OuterProductIVector(int* dst, int* a, int* b)
{
    slong x = (slong)a[1] * (slong)b[2] - (slong)a[2] * (slong)b[1];
    slong y = (slong)a[2] * (slong)b[0] - (slong)a[0] * (slong)b[2];
    slong z = (slong)a[0] * (slong)b[1] - (slong)a[1] * (slong)b[0];

    dst[0] = x;
    dst[1] = y;
    dst[2] = z;
}

// 12-bit fixed point, so the product is shifted back
inline void OuterProductIVector12(int* dst, int* a, int* b)
{
    slong x = (slong)a[1] * (slong)b[2] - (slong)a[2] * (slong)b[1];
    slong y = (slong)a[2] * (slong)b[0] - (slong)a[0] * (slong)b[2];
    slong z = (slong)a[0] * (slong)b[1] - (slong)a[1] * (slong)b[0];

    dst[0] = x >> 12;
    dst[1] = y >> 12;
    dst[2] = z >> 12;
}

inline void ShortToIVector(int* dst, ccShortVector3* v)
{
    dst[0] = v->x;
    dst[1] = v->y;
    dst[2] = v->z;
    dst[3] = 1;
}

static int SetShadowNormal2(Spad00* s)
{
    int i;
    float f;



    s->iv2[0] = s->iv2[0] - s->iv1[0];
    s->iv2[1] = s->iv2[1] - s->iv1[1];
    s->iv2[2] = s->iv2[2] - s->iv1[2];
    s->iv2[3] = s->iv2[3] - s->iv1[3];
    s->iv3[0] = s->iv3[0] - s->iv1[0];
    s->iv3[1] = s->iv3[1] - s->iv1[1];
    s->iv3[2] = s->iv3[2] - s->iv1[2];
    s->iv3[3] = s->iv3[3] - s->iv1[3];
    s->in[0] = s->iv2[0] - s->iv3[0];
    s->in[1] = s->iv2[1] - s->iv3[1];
    s->in[2] = s->iv2[2] - s->iv3[2];
    s->in[3] = s->iv2[3] - s->iv3[3];

    OuterProductIVector(s->in, s->in, s->iv3);
    s->in[3] = 1;





    sceVu0ITOF0Vector(s->v1, s->in);
    sceVu0Normalize(s->v1, s->v1);
    for (i = 0; i < s->nNum; i++) {
        sceVu0ITOF0Vector(s->v2, s->inTbl[i]);
        sceVu0Normalize(s->v2, s->v2);
        f = sceVu0InnerProduct(s->v1, s->v2); // Reuse nearly parallel normals
        if (f > 0.99609375f) {


            return i;
        }
    }

    CopyIVector(s->inTbl[s->nNum], s->in);
#ifdef PC_PORT
    s->n[0] = s->in[0] / 4096.0f;
    s->n[1] = s->in[1] / 4096.0f;
    s->n[2] = s->in[2] / 4096.0f;
    s->n[3] = s->in[3] / 4096.0f;
#else
    __asm__ volatile("lqc2 $vf4, 0(%1); vitof12.xyzw $vf5, $vf4; sqc2 $vf5, 0(%0)" : : "r"(s->n), "r"(s->in) : "memory");
#endif
    sceVu0DivVector(s->nTbl[s->nNum], s->n, 4096.0f);
    s->nTbl[s->nNum][3] = 0.0f;
    return s->nNum++;
}

static void SetShadowWork2(Spad00* s, int nNum, ccChunkIndex*)
{
    int i;
    ShortToIVector(s->iv1, &s->vTbl[s->id1].vec);
    ShortToIVector(s->iv2, &s->vTbl[s->id2].vec);
    ShortToIVector(s->iv3, &s->vTbl[s->id3].vec);
    s->iv2[0] = s->iv2[0] - s->iv1[0];
    s->iv2[1] = s->iv2[1] - s->iv1[1];
    s->iv2[2] = s->iv2[2] - s->iv1[2];
    s->iv2[3] = s->iv2[3] - s->iv1[3];
    s->iv3[0] = s->iv3[0] - s->iv1[0];
    s->iv3[1] = s->iv3[1] - s->iv1[1];
    s->iv3[2] = s->iv3[2] - s->iv1[2];
    s->iv3[3] = s->iv3[3] - s->iv1[3];

    for (i = 0; i < s->wNum; i++) {













        if (s->wTbl[i].flag == 0 && s->id1 == s->wTbl[i].id2 && s->id2 == s->wTbl[i].id1) {






            if (nNum == s->wTbl[i].idn1) {







                s->nf2++;













                if (i == s->wNum - 1) {
                    s->wNum--;
                }
                else {
                    s->wNum--;
                    s->wTbl[i] = s->wTbl[s->wNum];
                }

                return;
            }


            CopyIVector(s->in1, s->inTbl[s->wTbl[i].idn1]);


            if ((slong)s->in1[0] * (slong)s->iv3[0] + (slong)s->in1[1] * (slong)s->iv3[1] + (slong)s->in1[2] * (slong)s->iv3[2] < 0) {
                s->nf0++;



                OuterProductIVector12(s->in1, s->in1, s->in);
                s->in1[3] = 1;


                s->wTbl[i].idn2 = s->wTbl[i].idn1;
                s->wTbl[i].idn1 = nNum;

































                return;
            }
            else {
                s->nf1++;



                OuterProductIVector12(s->in1, s->in, s->in1);
                s->in1[3] = 1;



                s->wTbl[i].idn2 = s->wTbl[i].idn1;
                s->wTbl[i].idn1 = nNum;
































                return;
            }
        }
    }


    s->wTbl[s->wNum].flag = 0;
    s->wTbl[s->wNum].id1 = s->id1;
    s->wTbl[s->wNum].id2 = s->id2;
    s->wTbl[s->wNum].idn1 = nNum;
    s->wTbl[s->wNum].idn2 = -1 - nNum;
    s->wNum++;
}

int DecodeShadowModel(ccMmatChunk* mmat, ccChunkIndex* index, ccStreamReader* readBuff, ccVertexMinMum& vmm)
{
    int vNum;
    int iNum;
    Spad00* s;
    int i;
    int pNum;
    int size;
    __int128* data;
    short x;
    short y;
    short z;
    int id1;
    int id2;
    int id3;
    int nid;
    int cnt;
    int j;
    void* dp;
    sdnVif0* nv0;

    sceVu0FVECTOR* nd;

    mmat->vertexData = 0;
    mmat->normalData = 0;
    mmat->colorData = 0;
    mmat->stData = 0;
    mmat->offsetTbl = 0;
    mmat->boneData = 0;
    mmat->bone2Id = 0;
    mmat->dmaTagData = 0;
    vNum = readBuff->ReadS32();
    iNum = readBuff->ReadS32();
    if (vNum == 0) {
        return 1;
    }

    s = new Spad00;
    s->error = 0;
    s->idmax = 0;
    s->iNum = iNum;
    s->vNum = vNum;
    s->wNum = 0;
    s->nNum = 0;
    pNum = cnt = iNum / 3;
    size = iNum * 32;
    data = new __int128[size / 16];
    s->pTbl = new ccShadowPolyWork[pNum];
    s->nTbl = new float[pNum][4];
    s->vTbl = new ccShadowVertWork[vNum];
    s->wTbl = new ccShadowWork[vNum * 3];
    s->inTbl = new int[pNum][4];
    for (i = 0; i < s->vNum; i++) {
        x = readBuff->ReadS16();
        s->vTbl[i].vec.x = x;
        y = readBuff->ReadS16();
        s->vTbl[i].vec.y = y;
        z = readBuff->ReadS16();
        s->vTbl[i].vec.z = z;
        if (x < vmm.minx) {
            vmm.minx = x;
        }
        else if (x > vmm.maxx) {
            vmm.maxx = x;
        }

        if (y < vmm.miny) {
            vmm.miny = y;
        }
        else if (y > vmm.maxy) {
            vmm.maxy = y;
        }

        if (z < vmm.minz) {
            vmm.minz = z;
        }
        else if (z > vmm.maxz) {
            vmm.maxz = z;
        }
    }

    readBuff->ReadPadding(4);
    s->nf0 = 0;
    s->nf1 = 0;
    s->nf2 = 0;
    for (i = 0; i < cnt; i++) {
        id1 = readBuff->ReadS32();
        id2 = readBuff->ReadS32();
        id3 = readBuff->ReadS32();
        ShortToIVector(s->iv1, &s->vTbl[id1].vec);
        ShortToIVector(s->iv2, &s->vTbl[id2].vec);
        ShortToIVector(s->iv3, &s->vTbl[id3].vec);
        nid = SetShadowNormal2(s);
        s->pTbl[i].id1 = id1;
        s->pTbl[i].id2 = id2;
        s->pTbl[i].id3 = id3;
        s->pTbl[i].nid = nid;
        s->id1 = id1;
        s->id2 = id2;
        s->id3 = id3;
        SetShadowWork2(s, nid, index);
        s->id1 = id2;
        s->id2 = id3;
        s->id3 = id1;
        SetShadowWork2(s, nid, index);
        s->id1 = id3;
        s->id2 = id1;
        s->id3 = id2;
        SetShadowWork2(s, nid, index);
    }

    delete[] s->inTbl;
    if (s->nf1 > s->nf0) {
        s->error = 1;
    }

    if (s->nNum > 494) {
        s->error = 1;
    }

    if (s->wNum == 0) {
        s->error = 1;
    }

    if (s->error) {
        ccPrtChunkName(index);
        delete[] data;
        delete[] s->wTbl;
        delete[] s->vTbl;
        delete[] s->nTbl;
        delete[] s->pTbl;
        mmat->csBoneData = 0;
        mmat->csBoneSize = 0;
        delete s;
        return 1;
    }

    delete[] data;
    size = sizeof(sdnVif0) + s->nNum * sizeof(sceVu0FVECTOR);
    size += sizeof(sdpVif0) + (pNum + 23) / 24 * sizeof(sdpVif1) + pNum * sizeof(ccShadowDmaPoly) + (pNum + 23) / 24 * sizeof(sdpVif2);
    size += sizeof(sdsVif0) + (s->wNum + 23) / 24 * sizeof(sdsVif1) + s->wNum * sizeof(ccShadowDmaSide) + (s->wNum + 23) / 24 * sizeof(sdsVif2);
    dp = ccMalloc(size);
    mmat->csBoneData = dp;
    mmat->csBoneSize = size;
    mmat->dmaTagSize = s->nNum;
    nv0 = (sdnVif0*)dp;
    nv0->vif[0] = 0;
    nv0->vif[1] = 0;
    nv0->vif[2] = 0;
    nv0->vif[3] = (s->nNum << 16) | 0x6C000212;
    nd = (float (*)[4])(nv0 + 1);
    for (i = 0; i < s->nNum; i++) {
        ARRAY_ASSIGN(nd[i], s->nTbl[i]);
    }

    {
        sdpVif0* v0;
        int unum;
        sdpVif1* v1;
        ccShadowDmaPoly* pd;
        sdpVif2* v2;
        sdsVif0* sv0;

        v0 = (sdpVif0*)&nd[i];
        v0->vif[0] = 0x10000000;
        v0->vif[1] = 0x17000000;
        v0->vif[2] = 0x3000000;
        v0->vif[3] = 0x20000C2;
        v0->vif[4] = 0x30000000;
        v0->vif[5] = 0;
        v0->vif[6] = 0;
        v0->vif[7] = 0;
        v0->vif[8] = 0x3F800000;
        v0->vif[9] = 0x20000000;
        v0->vif[10] = 0x404000;
        v0->vif[11] = 0x1000303;
        v1 = (sdpVif1*)(v0 + 1);
        for (i = 0; i < pNum;) {
            unum = pNum - i;
            if (unum > 24) {
                unum = 24;
            }

            v1->vif[0] = 0x11000000;
            v1->vif[1] = 0x6C01C000;
            *(ulong*)&v1->vif[2] = unum | 0x5121C00000008000;
            *(ulong*)&v1->vif[4] = 0x555EE;
            v1->vif[6] = 0;
            v1->vif[7] = ((unum * 3) << 16) | 0x7D008001;
            pd = (ccShadowDmaPoly*)(v1 + 1);
            for (j = 0; j < unum; j++) {
                pd->v1 = s->vTbl[s->pTbl[i].id1].vec;
                pd->v2 = s->vTbl[s->pTbl[i].id2].vec;
                pd->v3 = s->vTbl[s->pTbl[i].id3].vec;
                pd->nid = s->pTbl[i].nid + 0x212;
                pd->d1 = 0;
                pd->d2 = 0;
                pd++;
                i++;
            }

            v2 = (sdpVif2*)pd;
            v2->vif[0] = 0x10000000;
            v2->vif[1] = 0x14000000 | ((spointer)mc_DrawShadow2 >> 3);
            v2->vif[2] = 0;
            v2->vif[3] = 0;
            v1 = (sdpVif1*)(v2 + 1);
        }

        sv0 = static_cast<sdsVif0*>(dp = v1);
        {
            int unum;
            sdsVif1* sv1;
            ccShadowDmaSide* sd;
            sdsVif2* sv2;

            i = 0;
            sv1 = static_cast<sdsVif1*>(dp = static_cast<sdsVif0*>(dp) + 1);
            sv0->vif[0] = 0x11000000;
            sv0->vif[1] = 0x1000404;
            sv0->vif[2] = 0x3000000;
            sv0->vif[3] = 0x20000C2;
            for (; i < s->wNum;) {
                unum = s->wNum - i;
                if (unum > 24) {
                    unum = 24;
                }

                sv1->vif[0] = 0x11000000;
                sv1->vif[1] = 0x6C01C000;
                *(ulong*)&sv1->vif[2] = unum | 0x6122400000008000;
                *(ulong*)&sv1->vif[4] = 0x5555EE;
                sv1->vif[6] = 0;
                sv1->vif[7] = ((unum * 2) << 16) | 0x6D008001;
                sd = (ccShadowDmaSide*)(sv1 + 1);
                for (j = 0; j < unum; j++) {
                    sd->v1 = s->vTbl[s->wTbl[i].id1].vec;
                    sd->v2 = s->vTbl[s->wTbl[i].id2].vec;
                    sd->idn1 = s->wTbl[i].idn1 + 0x212;
                    sd->idn2 = s->wTbl[i].idn2 + 0x212;
                    sd++;
                    i++;
                }

                sv2 = (sdsVif2*)sd;
                sv2->vif[0] = 0x10000000;
                sv2->vif[1] = 0x14000000 | ((spointer)mc_DrawShadow3 >> 3);
                sv2->vif[2] = 0;
                sv2->vif[3] = 0;
                sv1 = static_cast<sdsVif1*>(dp = sv2 + 1);
            }
        }
    }

    delete[] s->wTbl;
    delete[] s->vTbl;
    delete[] s->nTbl;
    delete[] s->pTbl;
    delete s;
    return 0;
}

#ifdef PC_PORT
#include "pc_vk_render.h"
extern void* g_pc_vk_cur_obj;
struct PcVkShadowPacket {
    sceDmaTag tag;
    void* call[2];
    PcVkShadowVolume vol;
};
struct PcVkShadowEndPacket {
    sceDmaTag tag;
    void* call[2];
    PcVkPostFx fx;
};
#endif

static inline ccShadowPacket* GetShadowPacket(const ccDrawEnv* env)
{
    return env->shadowPacket;
}

static inline ccView* GetShadowView(const ccShadowPacket* packet)
{
    return packet->layer.view;
}

static inline shdTransPacket* AllocShadowTransferPacket(ccLayer* layer)
{
    return static_cast<shdTransPacket*>(layer->packetCtrl.GetWork(sizeof(shdTransPacket)));
}

static inline float GetBoundingBoxNearClip(const ccView* view)
{
    return view->bboxClipMin[3];
}

void ccShadowModel::Draw(ccDrawModelParam* param)
{
    ccShadowPacket* shd;
    int alpha;
    Spad01* s;
    ccView* view;
    int bf;
    float w;
    float h;
    float nc;
    float f;
    ccLayer* layer;
    shdTransPacket* pk;








    if (!(shd = GetShadowPacket(ccDrawEnv::active))) {
        return;
    }

    if (!shd->type) {
        return;
    }
    if (!mmat->csBoneSize) {
        return;
    }
    alpha = ccDrawEnv::active->shadowAlpha;

    if (alpha <= 0) {
        return;
    }
    if (alpha > 0x80) {




        alpha = 0x80;
    }


































    s = static_cast<Spad01*>(ccSpadAlloc(sizeof(Spad01)));






    sceVu0UnitMatrix(s->m0);
    s->m0[0][0] = s->m0[1][1] = s->m0[2][2] = 1.0f / vertexScale;


    sceVu0InversMatrix(s->m1, *param->local_world);
    s->m1[3][0] = s->m1[3][1] = s->m1[3][2] = 0.0f;




    sceVu0CopyVector(s->sv, ccDrawEnv::active->shadowVector);
    sceVu0ApplyMatrix(s->ln, s->m1, s->sv);
    sceVu0MulMatrix(s->m1, s->m1, s->m0);
    sceVu0ApplyMatrix(s->sv, s->m1, s->sv);
    if (shd->type == 3) {
        ClearVector(s->sv);
    }
    else {
        sceVu0ScaleVector(s->sv, s->sv, ccDrawEnv::active->shadowLength);
    }
    s->sv[3] = 0.0f;



    view = GetShadowView(shd);
    sceVu0MulMatrix(s->ls, view->world_screen, *param->local_world);


    sceVu0CopyVector(s->bbox[0], bbox->vertex[0]);
    sceVu0CopyVector(s->bbox[1], bbox->vertex[1]);
    sceVu0ScaleVector(s->bbox[2], s->ln, ccDrawEnv::active->shadowLength);
    bf = _ccCheckBoundingBoxEx(s->bbox, view, s->ls, (spointer)mc0_CheckBoundingBoxShadow >> 3);
    if (bf) {
#ifdef PC_PORT
        if (PC_VkActive()) {
            layer = &shd->layer;
            PcVkShadowPacket* vpk = (PcVkShadowPacket*)layer->packetCtrl.GetWork(sizeof(PcVkShadowPacket));
            if (vpk) {
                *(u_long128*)&vpk->tag = 0;
                vpk->tag.id = 0x20;
                vpk->tag.qwc = 1;
                vpk->tag.p[0] = 0;
                vpk->tag.p[1] = 0x0F000000;
                vpk->call[0] = (void*)PC_VkExecShadowVolume;
                vpk->call[1] = &vpk->vol;
                vpk->vol.instanceId = (unsigned long long)(upointer)(g_pc_vk_cur_obj ? g_pc_vk_cur_obj : (void*)this);
                vpk->vol.cameraId = (unsigned long long)(upointer)view;
                vpk->vol.meshKey = (unsigned long long)(upointer)mmat->csBoneData;
                sceVu0CopyMatrix(vpk->vol.localWorld, *param->local_world);
                sceVu0CopyMatrix(vpk->vol.worldView, view->world_view);
                sceVu0CopyMatrix(vpk->vol.viewScreen, view->view_screen);
                sceVu0CopyVector(vpk->vol.lightNormal, s->ln);
                sceVu0CopyVector(vpk->vol.shadowVector, s->sv);
                vpk->vol.vertexScale = vertexScale;
                vpk->vol.shadowType = shd->type;
                {
                    int combinedAlpha = (alpha * (int)shd->alpha) >> 6;
                    if (combinedAlpha > 255) {
                        combinedAlpha = 255;
                    }
                    vpk->vol.shadowAlpha = combinedAlpha;
                }
                vpk->vol.normalCount = mmat->dmaTagSize;
                vpk->vol.csBoneData = mmat->csBoneData;
                vpk->vol.csBoneSize = mmat->csBoneSize;
                vpk->vol.scissor[0] = view->scissor.SCAX0;
                vpk->vol.scissor[1] = view->scissor.SCAY0;
                vpk->vol.scissor[2] = view->scissor.SCAX1 + 1;
                vpk->vol.scissor[3] = view->scissor.SCAY1 + 1;
                shd->AddPacket(alpha, &vpk->tag, &vpk->tag);
            }
            ccSys->spadAdrs = (upointer)s;
            return;
        }
#endif
        sceVu0UnitMatrix(s->m0);
        s->m0[0][0] = s->m0[1][1] = s->m0[2][2] = vertexScale;


        sceVu0MulMatrix(s->ls, s->ls, s->m0);










        view->GetScreenClip(s->spos);
        w = (short)(1 << shd->buffTw);
        h = (short)(1 << shd->buffTh);
        sceVu0UnitMatrix(s->m0);
        sceVu0UnitMatrix(s->m1);
        s->m0[3][0] = -s->spos[0];
        s->m0[3][1] = -s->spos[1];
        s->m1[0][0] = w / (s->spos[2] - s->spos[0]);
        s->m1[1][1] = h / (s->spos[3] - s->spos[1]);
        s->m1[3][0] = (4096.0f - w) / 2.0f;
        s->m1[3][1] = (4096.0f - h) / 2.0f;
        sceVu0MulMatrix(s->m0, s->m1, s->m0);
        sceVu0MulMatrix(s->ls, s->m0, s->ls);



        sceVu0CopyMatrix(s->lc, s->ls);
        sceVu0UnitMatrix(s->cs);




        nc = GetBoundingBoxNearClip(view);
        if (nc < 8.0f) {
            nc = 8.0f;
        }






        s->clipXY[0] = 0.5f * (4096.0f - w);
        s->clipXY[1] = 0.5f * (4096.0f - h);
        s->clipXY[2] = 0.5f * (4096.0f + w);
        s->clipXY[3] = 0.5f * (4096.0f + h);
        s->clipZ[0] = 0.0f;
        s->clipZ[1] = 0.0f;
        s->clipZ[2] = nc;
        s->clipZ[3] = 1.0f;
        sceVu0MulMatrix(s->m1, s->m0, view->view_screen);
        sceVu0ApplyMatrix(s->clipZ, s->m1, s->clipZ);




        s->shd = shd;
        switch (shd->type) {
        case 1:
            s->color0 = (ulong)0x80000001;
            s->color1 = (ulong)0x80000001;
            s->alpha0 = alphaBlendTbl[1];
            s->alpha1 = alphaBlendTbl[2];
            break;
        case 2:
            s->color0 = (ulong)0x80000040;
            s->color1 = (ulong)0x80004000;
            s->alpha0 = alphaBlendTbl[1];
            s->alpha1 = alphaBlendTbl[1];
            break;
        case 3:
            s->color0 = (ulong)0x800000FF;
            s->color1 = (ulong)0x80000000;
            s->alpha0 = alphaBlendTbl[0];
            s->alpha1 = alphaBlendTbl[1];
            break;
        }









        sceVu0OuterProduct(s->n, (*param->local_world)[0], (*param->local_world)[1]);
        f = sceVu0InnerProduct(s->n, (*param->local_world)[2]);
        if (f < 0.0f) {

            s->color2 = s->color0;
            s->color0 = s->color1;
            s->color1 = s->color2;
            s->alpha2 = s->alpha0;
            s->alpha0 = s->alpha1;
            s->alpha1 = s->alpha2;
        }


















































































        layer = &shd->layer;


        if ((pk = AllocShadowTransferPacket(layer))) {


            SetDmaTag(&pk->d0.dmaTag, 0x10, 0x13);
            pk->d0.dmaTag.p[0] = 0x13000000;
            pk->d0.dmaTag.p[1] = 0x05000000;
            pk->d0.vifTag0[0] = 0x01000404;
            pk->d0.vifTag0[1] = 0;
            pk->d0.vifTag0[2] = 0;
            pk->d0.vifTag0[3] = 0x6C114184;










            pk->d0.up.clipXY0[0] = -1.0f * s->clipXY[0];
            pk->d0.up.clipXY0[1] = -1.0f * s->clipXY[1];
            pk->d0.up.clipXY0[2] = 0.0f;
            pk->d0.up.clipXY0[3] = -1.0f;
            pk->d0.up.clipXY1[0] = s->clipXY[2];
            pk->d0.up.clipXY1[1] = s->clipXY[3];
            pk->d0.up.clipXY1[2] = 0.0f;
            pk->d0.up.clipXY1[3] = 1.0f;


            sceVu0CopyVector(pk->d0.up.clipZ, s->clipZ);




            pk->d0.up.clipMin[0] = 0.0f;
            pk->d0.up.clipMin[1] = 0.0f;
            pk->d0.up.clipMin[2] = 0.0f;
            pk->d0.up.clipMin[3] = GetBoundingBoxNearClip(view);
            pk->d0.up.clipMax[0] = 4095.75f;
            pk->d0.up.clipMax[1] = 4095.75f;
            pk->d0.up.clipMax[2] = 0.0f;
            pk->d0.up.clipMax[3] = view->bboxClipMax[3];











            sceVu0CopyMatrix(pk->d0.up.local_screen, s->ls);
            pk->d0.up.gtag0[0] = 0x8002 | ((ulong)0x1122C000 << 32);
            pk->d0.up.gtag0[1] = 0xEEEEEEEEEEEEEEEE;
            pk->d0.up.gtag1[0] = (int)mmat->dmaTagSize | ((ulong)0x10000000 << 32);
            pk->d0.up.gtag1[1] = 5;
            pk->d0.up.color0 = s->color0;
            pk->d0.up.color1 = s->color1;
            pk->d0.up.color0a = pk->d0.up.color1a = 1;

            pk->d0.up.alpha0 = s->alpha0;
            pk->d0.up.alpha1 = s->alpha1;
            pk->d0.up.alpha0a = pk->d0.up.alpha1a = 0x43;

            sceVu0CopyVector(pk->d0.up.lightNormal, s->ln);
            sceVu0CopyVector(pk->d0.up.shadowVector, s->sv);

            pk->d0.vifTag1[0] = 0x14000000 | ((spointer)mc_DrawShadow1 >> 3);
            pk->d0.vifTag1[1] = 0;
            pk->d0.vifTag1[2] = 0;
            pk->d0.vifTag1[3] = 0;


            SetRefTag(&pk->d1.dmaTag, mmat->csBoneData, mmat->csBoneSize);


            SetDmaTag(&pk->d2.dmaTag, 0x20, 0);


            shd->AddPacket(alpha, pk, &pk->d2);
        }
    }












    ccSys->spadAdrs = (upointer)s;
}

static inline void PrependShadowPacket(ccDrawPacketCtrl* ctrl, sceDmaTag* tag, ulong value)
{
    *reinterpret_cast<ulong*>(tag) = value;
    AddPacketFront(ctrl, tag, tag);
}

ccShadowPacket* ccShadowPacket::root;

void ccShadowPacket::SetShadowGSReg(ccLayer* layer, short tbp0, short zbp0, short tpsm, unsigned char tw, unsigned char th)
{
    gss_Packet* pk;
    short h;
    short tbw0;









































    pk = (gss_Packet*)layer->packetCtrl.GetWork(sizeof(gss_Packet));

    if (!pk) {
        return;
    }

    PrependShadowPacket(&layer->packetCtrl, reinterpret_cast<sceDmaTag*>(pk), 0x20000009);


    pk->nextTag.p[0] = 0;
    pk->nextTag.p[1] = 0;


    pk->vif0Tag[0] = 0;
    pk->vif0Tag[1] = 0;
    pk->vif0Tag[2] = 0x13000000;
    pk->vif0Tag[3] = 0x51000008;



    h = 1 << th;
    tbw0 = (short)(1 << tw) < 64 ? 1 : (short)(1 << tw) / 64;


    ((ulong*)&pk->gif0.g0Tag)[1] = 0xEEEEEEEEEEEEEEEE;
    ((ulong*)&pk->gif0.g0Tag)[0] = 0x8007 | ((ulong)0x10000000 << 32);








    if (type == 2 || type == 3) {

        *(ulong*)&pk->gif0.g0.frame = (slong)(tbp0 / 32) | ((slong)tbw0 << 16) | ((slong)tpsm << 24);
    }
    else {
        *(ulong*)&pk->gif0.g0.frame = (slong)(tbp0 / 32) | ((slong)tbw0 << 16) | ((slong)tpsm << 24) | ((ulong)0xFF000000 << 32);
    }

    pk->gif0.g0.framea = 0x4D;
    *(ulong*)&pk->gif0.g0.zbuf = (slong)(zbp0 / 32) | (0x30000000 | ((slong)1 << 32));
    pk->gif0.g0.zbufa = 0x4F;
    *(ulong*)&pk->gif0.g0.fba = 0;
    pk->gif0.g0.fbaa = 0x4B;
    *(ulong*)&pk->gif0.g0.xyoffset = (slong)(0x8000 - (short)(1 << tw) * 8) | ((slong)(0x8000 - h * 8) << 32);
    pk->gif0.g0.xyoffseta = 0x19;
    *(ulong*)&pk->gif0.g0.scissor = ((slong)((short)(1 << tw) - 1) << 16) | ((slong)(h - 1) << 48);
    pk->gif0.g0.scissora = 0x41;
    *(ulong*)&pk->gif0.g0.rgbaq = ((ulong)0x8000 << 16) | 0x10 | ((ulong)0x3F800000 << 32);
    pk->gif0.g0.rgbaqa = 1;
    *(ulong*)&pk->gif0.g0.test = 0x70000;
    pk->gif0.g0.testa = 0x48;
}

static void TransFrameBuffer(ccLayer* layer, short tbp0, short tpsm, unsigned char tw, unsigned char th, unsigned int flag, unsigned int mask)
{
    tfb_Packet* pk;
    sceVu0IVECTOR wpos;
    sceVu0IVECTOR spos;
    short sbp0;
    short spsm;
    short sbw0;
    short h;
    short tbw0;


























































    pk = (tfb_Packet*)zzGetWork(&layer->packetCtrl, sizeof(tfb_Packet) + sizeof(tfb_Gif01));

    if (!pk) {
        return;
    }
    PrependShadowPacket(&layer->packetCtrl, reinterpret_cast<sceDmaTag*>(pk), 0x20000011);


    pk->nextTag.p[0] = 0;
    pk->nextTag.p[1] = 0;


    pk->vif0Tag[0] = 0;
    pk->vif0Tag[1] = 0;
    pk->vif0Tag[2] = 0x13000000;
    pk->vif0Tag[3] = 0x51000010;










    if (!flag) {
        sbp0 = ccSys->fbuffAdrs[(ccSys->page + 1) & 1];
        spsm = ccSys->fbuffType;
    }
    else {
        sbp0 = ccSys->zbuffAdrs;
        spsm = ccSys->zbuffType;
    }
    sbw0 = ccSys->screenW < 64 ? 1 : ccSys->screenW / 64;
    layer->view->GetScreenClip(spos);
    layer->view->GetWindowPos(wpos);




    h = 1 << th;
    tbw0 = (short)(1 << tw) < 64 ? 1 : (short)(1 << tw) / 64;



    ((ulong*)&pk->gif0.g0Tag)[1] = 0xEEEEEEEEEEEEEEEE;
    ((ulong*)&pk->gif0.g0Tag)[0] = 0x800F | ((ulong)0x118B4000 << 32);









    *(ulong*)&pk->gif0.g0.frame = (slong)(tbp0 / 32) | ((slong)tbw0 << 16) | ((slong)tpsm << 24) | ((ulong)mask << 32);
    pk->gif0.g0.framea = 0x4D;
    *(ulong*)&pk->gif0.g0.zbuf = (slong)1 << 32;
    pk->gif0.g0.zbufa = 0x4F;
    *(ulong*)&pk->gif0.g0.fba = 0;
    pk->gif0.g0.fbaa = 0x4B;
    *(ulong*)&pk->gif0.g0.xyoffset = 0;
    pk->gif0.g0.xyoffseta = 0x19;


    *(ulong*)&pk->gif0.g0.tex1 = 0;
    pk->gif0.g0.tex1a = 0x15;
    *(ulong*)&pk->gif0.g0.clamp = 5;
    pk->gif0.g0.clampa = 9;
    *(ulong*)&pk->gif0.g0.rgbaq = 0x80808080 | ((ulong)0x3F800000 << 32);
    pk->gif0.g0.rgbaqa = 1;
    *(ulong*)&pk->gif0.g0.test = 0x30000;
    pk->gif0.g0.testa = 0x48;

    *(ulong*)&pk->gif0.g1[0].texflush = 0;
    pk->gif0.g1[0].texflusha = 0x3F;
    *(ulong*)&pk->gif0.g1[0].tex0 = ((slong)sbp0 | ((slong)sbw0 << 14) | ((slong)spsm << 20)) | (0x64000000 | ((slong)6 << 32));
    pk->gif0.g1[0].tex0a = 7;
    *(ulong*)&pk->gif0.g1[0].scissor = ((slong)((short)(1 << tw) - 1) << 16) | ((slong)(h - 1) << 48);
    pk->gif0.g1[0].scissora = 0x41;
    *(ulong*)&pk->gif0.g1[0].uv0 = wpos[0] | ((slong)wpos[1] << 16);
    pk->gif0.g1[0].uv0a = 3;
    *(ulong*)&pk->gif0.g1[0].xyz0 = 0;
    pk->gif0.g1[0].xyz0a = 0xD;
    *(ulong*)&pk->gif0.g1[0].uv1 = wpos[2] | ((slong)wpos[3] << 16);
    pk->gif0.g1[0].uv1a = 3;
    *(ulong*)&pk->gif0.g1[0].xyz1 = ((short)(1 << tw) << 4) | ((slong)(h << 4) << 16);
    pk->gif0.g1[0].xyz1a = 5;
}

static inline void SetFillTag(sceGifTag* tag, int alpha)
{
    ((ulong*)tag)[1] = 0xEEEEEEEEEEEEEEEE;
    if (alpha == -1) {
        *(ulong*)tag = 0x800A | ((ulong)0x11034000 << 32);
    }
    else {
        *(ulong*)tag = 0x800A | ((ulong)0x11234000 << 32);
    }
}

static void FillTexBuffer(ccLayer* layer, short tbp0, short tpsm, unsigned char tw, unsigned char th, unsigned int color, int alpha, unsigned int mask)
{
    ftb_Packet* pk;
    short h;
    short tbw0;

    pk = (ftb_Packet*)layer->packetCtrl.GetWork(sizeof(ftb_Packet));
    if (!pk) {
        return;
    }

    *(ulong*)&pk->nextTag = 0x2000000C;
    AddPacketFront(&layer->packetCtrl, (sceDmaTag*)pk, (sceDmaTag*)pk);
    pk->nextTag.p[0] = 0;
    pk->nextTag.p[1] = 0;
    pk->vif0Tag[0] = 0;
    pk->vif0Tag[1] = 0;
    pk->vif0Tag[2] = 0x13000000;
    pk->vif0Tag[3] = 0x5100000B;
    h = 1 << th;
    tbw0 = (short)(1 << tw) < 64 ? 1 : (short)(1 << tw) >> 6;
    SetFillTag(&pk->gif0.g0Tag, alpha);
    *(ulong*)&pk->gif0.g0.frame = (slong)(tbp0 / 32) | ((slong)tbw0 << 16) | ((slong)tpsm << 24) | ((ulong)mask << 32);
    pk->gif0.g0.framea = 0x4D;
    *(ulong*)&pk->gif0.g0.xyoffset = 0;
    pk->gif0.g0.xyoffseta = 0x19;
    *(ulong*)&pk->gif0.g0.fba = 0;
    pk->gif0.g0.fbaa = 0x4B;
    *(ulong*)&pk->gif0.g0.test = 0x30000;
    pk->gif0.g0.testa = 0x48;
    *(ulong*)&pk->gif0.g0.zbuf = (slong)1 << 32;
    pk->gif0.g0.zbufa = 0x4F;
    *(ulong*)&pk->gif0.g0.alpha = alpha == -1 ? 0 : alphaBlendTbl[alpha];
    pk->gif0.g0.alphaa = 0x43;
    *(ulong*)&pk->gif0.g0.rgbaq = color | ((ulong)0x3F800000 << 32);
    pk->gif0.g0.rgbaqa = 1;
    *(ulong*)&pk->gif0.g0.scissor = ((slong)((short)(1 << tw) - 1) << 16) | ((slong)(h - 1) << 48);
    pk->gif0.g0.scissora = 0x41;
    *(ulong*)&pk->gif0.g0.xyz0 = 0;
    pk->gif0.g0.xyz0a = 0xD;
    *(ulong*)&pk->gif0.g0.xyz1 = ((short)(1 << tw) << 4) | ((slong)(h << 4) << 16);
    pk->gif0.g0.xyz1a = 5;
}

void ccShadowPacket::TransShadowTex(int flag)
{
    static int zureTbl[10][2] = {
        { 0, 0 }, { 16, 16 }, { -16, -16 }, { 0, 14 }, { -14, -8 }, { 14, -8 }, { 16, 16 }, { -16, 16 }, { 16, -16 }, { -16, -16 },
    };
    int ctrl;
    BuffTransShdPacket* pk;
    short w;
    short h;
    short tw;
    short th;
    short tbp0;
    short tbw0;
    sceVu0IVECTOR spos;
    int i;
    int zurex;
    int zurey;
    int num;
    num = type < 2 ? multi : 1;
    ctrl = shift;























































    pk = (BuffTransShdPacket*)zzGetWork(&layer.packetCtrl, num * sizeof(BuffTransShdGif00_Sprite) + 0xB0);
    if (!pk) {
        return;
    }
    PrependShadowPacket(&layer.packetCtrl, reinterpret_cast<sceDmaTag*>(pk), (unsigned int)(((num * sizeof(BuffTransShdGif00_Sprite) + 0xBF) >> 4) + 0x1FFFFFFF));


    pk->nextTag.p[0] = 0;
    pk->nextTag.p[1] = 0;


    pk->vif0Tag[0] = 0;
    pk->vif0Tag[1] = 0;
    pk->vif0Tag[2] = 0x13000000;
    pk->vif0Tag[3] = ((num * sizeof(BuffTransShdGif00_Sprite) + 0x90) >> 4) | 0x51000000;







    w = 1 << buffTw;
    h = 1 << buffTh;
    tw = buffTw;
    th = buffTh;

    tbw0 = w < 64 ? 1 : w >> 6;
    tbp0 = buffAdrs;
    layer.view->GetScreenClip(spos);



















    ((ulong*)&pk->gif0.f1Tag)[0] = ((num * sizeof(BuffTransShdGif00_Sprite) + 0x80) >> 4) | (0x8000 | ((ulong)0x10AB4000 << 32));






    ((ulong*)&pk->gif0.f1Tag)[1] = 0xEEEEEEEEEEEEEEEE;


    pk->gif0.f1.texflusha = 0x3F;
    pk->gif0.f1.texaa = 0x3B;
    pk->gif0.f1.tex0a = 6;
    pk->gif0.f1.tex1a = 0x14;





    pk->gif0.f1.testa = 0x47;
    pk->gif0.f1.zbufa = 0x4E;


    pk->gif0.f1.alphaa = 0x42;
    pk->gif0.f1.rgbaqa = 1;


    *(ulong*)&pk->gif0.f1.texflush = 0;
    *(ulong*)&pk->gif0.f1.texa = SCE_GS_SET_TEXA(alpha, 1, 0);
    if (type == 2 || type == 3) {
        *(ulong*)&pk->gif0.f1.tex0 = SCE_GS_SET_TEX0(tbp0, tbw0, 1, tw, th, 1, 0, 0, 0, 0, 0, 0);
        *(ulong*)&pk->gif0.f1.rgbaq = SCE_GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000);
    }
    else if (!flag) {

        *(ulong*)&pk->gif0.f1.tex0 = SCE_GS_SET_TEX0(tbp0, tbw0, 1, tw, th, 1, 0, 0, 0, 0, 0, 0);
        *(ulong*)&pk->gif0.f1.rgbaq = SCE_GS_SET_RGBAQ(0, 0, 0, 0x80, 0x3F800000);
    }
    else {
        *(ulong*)&pk->gif0.f1.tex0 = SCE_GS_SET_TEX0(tbp0, tbw0, 0, tw, th, 1, 0, 0, 0, 0, 0, 0);
        *(ulong*)&pk->gif0.f1.rgbaq = SCE_GS_SET_RGBAQ(0, 0, 0, alpha, 0x3F800000);
    }
    *(ulong*)&pk->gif0.f1.tex1 = SCE_GS_SET_TEX1(0, 0, 1, 0, 0, 0, 0);





    *(ulong*)&pk->gif0.f1.test = SCE_GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1);
    *(ulong*)&pk->gif0.f1.zbuf = SCE_GS_SET_ZBUF(0, 0, 1);


    *(ulong*)&pk->gif0.f1.alpha = alphaBlendTbl[0];


    for (i = 0; i < num; i++) {
        pk->gif0.f1.sp[i].clampa = 8;
        pk->gif0.f1.sp[i].uv0a = 3;
        pk->gif0.f1.sp[i].xyz0a = 0xD;
        pk->gif0.f1.sp[i].uv1a = 3;
        pk->gif0.f1.sp[i].xyz1a = 5;








        zurex = zureTbl[i + num * (num - 1) / 2][0] * ctrl >> 4;
        zurey = zureTbl[i + num * (num - 1) / 2][1] * ctrl >> 4;
        *(ulong*)&pk->gif0.f1.sp[i].clamp = SCE_GS_SET_CLAMP(1, 1, 0, 0, 0, 0);
        *(ulong*)&pk->gif0.f1.sp[i].xyz0 = SCE_GS_SET_XYZ(spos[0] + zurex, spos[1] + zurex, 0);
        *(ulong*)&pk->gif0.f1.sp[i].xyz1 = SCE_GS_SET_XYZ(spos[2] + zurey, spos[3] + zurey, 0);
        *(ulong*)&pk->gif0.f1.sp[i].uv0 = SCE_GS_SET_UV(0, 0);
        *(ulong*)&pk->gif0.f1.sp[i].uv1 = SCE_GS_SET_UV(w << 4, h << 4);
    }
}

void ccShadowPacket::FillShadowBuff(unsigned char alpha)
{
    fsb_Packet* pk;
    short w;
    short h;
    short tw;
    short th;
    short tbp0;
    int i;
    short tbw0;




















































    pk = (fsb_Packet*)layer.packetCtrl.GetWork(sizeof(fsb_Packet) + sizeof(fsb_Gif00_Sprite));
    if (!pk) {
        return;
    }

    PrependShadowPacket(&layer.packetCtrl, reinterpret_cast<sceDmaTag*>(pk), 0x20000012);


    pk->nextTag.p[0] = 0;
    pk->nextTag.p[1] = 0;


    pk->vif0Tag[0] = 0;
    pk->vif0Tag[1] = 0;
    pk->vif0Tag[2] = 0x13000000;
    pk->vif0Tag[3] = 0x51000011;








    w = 1 << buffTw;
    h = 1 << buffTh;
    tw = buffTw;
    th = buffTh;
    tbw0 = w < 64 ? 1 : w >> 6;
    tbp0 = buffAdrs;



















    ((ulong*)&pk->gif0.f1Tag)[1] = 0xEEEEEEEEEEEEEEEE;
    ((ulong*)&pk->gif0.f1Tag)[0] = 0x8010 | ((ulong)0x118B4000 << 32);








    pk->gif0.f1.framea = 0x4D;
    pk->gif0.f1.zbufa = 0x4F;
    pk->gif0.f1.xyoffseta = 0x19;
    pk->gif0.f1.fbaa = 0x4B;
    pk->gif0.f1.scissora = 0x41;
    pk->gif0.f1.texflusha = 0x3F;
    pk->gif0.f1.texaa = 0x3B;
    pk->gif0.f1.tex0a = 7;
    pk->gif0.f1.tex1a = 0x15;
    pk->gif0.f1.testa = 0x48;
    pk->gif0.f1.alphaa = 0x43;
    pk->gif0.f1.rgbaqa = 1;


    *(ulong*)&pk->gif0.f1.frame = SCE_GS_SET_FRAME(tbp0 >> 5, tbw0, 0, 0);
    *(ulong*)&pk->gif0.f1.zbuf = SCE_GS_SET_ZBUF(0, 0x30, 1);
    *(ulong*)&pk->gif0.f1.xyoffset = SCE_GS_SET_XYOFFSET(0, 0);
    *(ulong*)&pk->gif0.f1.fba = SCE_GS_SET_FBA(0);
    *(ulong*)&pk->gif0.f1.scissor = SCE_GS_SET_SCISSOR(0, w - 1, 0, h - 1);
    *(ulong*)&pk->gif0.f1.texflush = 0;
    *(ulong*)&pk->gif0.f1.texa = SCE_GS_SET_TEXA(alpha, 1, 0);
    *(ulong*)&pk->gif0.f1.tex0 = SCE_GS_SET_TEX0(tbp0, tbw0, 1, tw, th, 1, 0, 0, 0, 0, 0, 0);
    *(ulong*)&pk->gif0.f1.tex1 = SCE_GS_SET_TEX1(0, 0, 0, 0, 0, 0, 0);





    *(ulong*)&pk->gif0.f1.test = SCE_GS_SET_TEST(1, 5, alpha, 0, 0, 0, 1, 1);


    *(ulong*)&pk->gif0.f1.alpha = alphaBlendTbl[0];
    *(ulong*)&pk->gif0.f1.rgbaq = SCE_GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000);


    for (i = 0; i < 1; i++) {
        pk->gif0.f1.sp[i].uv0a = 3;
        pk->gif0.f1.sp[i].xyz0a = 0xD;
        pk->gif0.f1.sp[i].uv1a = 3;
        pk->gif0.f1.sp[i].xyz1a = 5;
        *(ulong*)&pk->gif0.f1.sp[i].xyz0 = SCE_GS_SET_XYZ(0, 0, 0);
        *(ulong*)&pk->gif0.f1.sp[i].xyz1 = SCE_GS_SET_XYZ(w << 4, h << 4, 0);
        *(ulong*)&pk->gif0.f1.sp[i].uv0 = SCE_GS_SET_UV(0, 0);
        *(ulong*)&pk->gif0.f1.sp[i].uv1 = SCE_GS_SET_UV(w << 4, h << 4);
    }
}

void ccShadowPacket::SetShadowPacket()
{
    Spad01* s;
    ccShadowPacketList* pl;
    int flag;
    if (!plistRoot) {
        return;
    }

#ifdef PC_PORT
    if (PC_VkActive()) {
        PcVkShadowEndPacket* epk = (PcVkShadowEndPacket*)layer.packetCtrl.GetWork(sizeof(PcVkShadowEndPacket));
        if (epk) {
            *(u_long128*)&epk->tag = 0;
            epk->tag.id = 0x20;
            epk->tag.qwc = 1;
            epk->tag.p[0] = 0;
            epk->tag.p[1] = 0x0F000000;
            epk->call[0] = (void*)PC_VkExecPostFx;
            epk->call[1] = &epk->fx;
            {
                PcVkPostFx zeroFx = {};
                epk->fx = zeroFx;
            }
            epk->fx.kind = PC_VK_POSTFX_SHADOW_END;
            epk->fx.blendType = 0;
            epk->fx.color = (unsigned int)alpha;
            if (layer.view) {
                epk->fx.scissor[0] = layer.view->scissor.SCAX0;
                epk->fx.scissor[1] = layer.view->scissor.SCAY0;
                epk->fx.scissor[2] = layer.view->scissor.SCAX1 + 1;
                epk->fx.scissor[3] = layer.view->scissor.SCAY1 + 1;
            }
            AddPacketFront(&layer.packetCtrl, &epk->tag, &epk->tag);
        }
        for (pl = plistRoot; pl; pl = pl->next) {
            AddPacketFront(&layer.packetCtrl, pl->tags, pl->tage);
        }
        plistRoot = 0;
        plistNum = 0;
        return;
    }
#endif

    s = (Spad01*)ccSpadAlloc(sizeof(Spad01));







    if (type == 2 || type == 3) {

        TransShadowTex(0);


        for (pl = plistRoot; pl; pl = pl->next) {
            AddPacketFront(&layer.packetCtrl, pl->tags, pl->tage);
        }


        SetShadowGSReg(&layer, buffAdrs, zbuffAdrs, 0, buffTw, buffTh);


        FillTexBuffer(&layer, buffAdrs, 0, buffTw, buffTh, 0, -1, 0);


        TransFrameBuffer(&layer, zbuffAdrs, 0x30, buffTw, buffTh, 1, 0);
        plistRoot = 0;
    }
    else {


        flag = plistNum < 2 && plistRoot->alpha == 0x80 ? 0 : 1;



        TransShadowTex(flag);

        for (pl = plistRoot; pl; pl = pl->next) {
            if (flag) {

                FillShadowBuff(pl->alpha);


                FillTexBuffer(&layer, buffAdrs, 0, buffTw, buffTh, 0x80808080, 2, 0xFF000000);
            }
            else {
                FillTexBuffer(&layer, buffAdrs, 0, buffTw, buffTh, 0x80808080, 2, 0);
            }


            AddPacketFront(&layer.packetCtrl, pl->tags, pl->tage);


            SetShadowGSReg(&layer, buffAdrs, zbuffAdrs, 0, buffTw, buffTh);


            if (!pl->next) {
                FillTexBuffer(&layer, buffAdrs, 0, buffTw, buffTh, 0x808080, -1, 0);
            }
            else {
                FillTexBuffer(&layer, buffAdrs, 0, buffTw, buffTh, 0x80808080, -1, 0xFF000000);
            }
        }



        TransFrameBuffer(&layer, zbuffAdrs, 0x30, buffTw, buffTh, 1, 0);



        plistRoot = 0;
    }
    plistNum = 0;
    ccSys->spadAdrs = (upointer)s;
}

void ccShadowPacket::SetShadowPacketAll()
{
    ccShadowPacket* shd;






























    for (shd = root; shd; shd = shd->next) {
        shd->SetShadowPacket();
    }
}

ccShadowPacketList* ccShadowPacket::GetPacketList(int alpha)
{
    ccShadowPacketList* ptbl;
    ccShadowPacketList* ptbl2;

    ptbl2 = 0;
    for (ptbl = plistRoot; ptbl; ptbl = ptbl->next) {
        if (ptbl->alpha == alpha) {

            return ptbl;
        }
        if (alpha < ptbl->alpha) {

            ptbl2 = ptbl;
        }
    }

    if (plistNum < 15) {

        plistTbl[plistNum].alpha = alpha;
        plistTbl[plistNum].tage = 0;
        if (!ptbl2) {

            plistTbl[plistNum].next = plistRoot;
            plistRoot = &plistTbl[plistNum];
        }
        else {
            plistTbl[plistNum].next = ptbl2->next;
            ptbl2->next = &plistTbl[plistNum];
        }
        return &plistTbl[plistNum++];
    }


    if (!ptbl2) {

        return plistRoot;
    }

    if (ptbl2->next) {

        if (ptbl2->next->alpha - alpha > alpha - ptbl2->alpha) {
            return ptbl2->next;
        }
    }
    return ptbl2;
}

void ccShadowPacket::AddPacket(int alpha, void* tag1, void* tag2)
{
    ccShadowPacketList* plist;
    plist = GetPacketList(alpha);
    if (plist->tage) {
        AddPacketAfter((sceDmaTag*)tag1, (sceDmaTag*)tag2, plist->tage);
        plist->tage = (sceDmaTag*)tag2;
    }
    else {
        plist->tags = (sceDmaTag*)tag1;
        plist->tage = (sceDmaTag*)tag2;
    }
}

ccShadowPacket::ccShadowPacket(short pri, ccView* view)
    : layer(pri, view)
{
    next = root;
    root = this;

    plistNum = 0;
    plistRoot = 0;
    type = 1;
    buffTw = 0;
    buffTh = 0;
    buffAdrs = 0;
    zbuffAdrs = 0;
    multi = 1;
    shift = 0;
    alpha = 0x20;
}

ccShadowPacket::ccShadowPacket(ccShadowChunk* chunk, ccView* view)
    : layer(chunk->pri, view)
{
    next = root;
    root = this;

    plistNum = 0;
    plistRoot = 0;
    type = 1;
    alpha = 0x20;
    multi = chunk->multi;
    shift = chunk->shift;
    SetBuffer(chunk->buffx, chunk->buffy, chunk->buffw, chunk->buffh);
    zbuffAdrs = ccGetPageAdrs(0x30, chunk->zbuffx, chunk->zbuffy) << 5;
}

ccShadowPacket::~ccShadowPacket()
{
    ccShadowPacket* old;
    ccShadowPacket* shd;
    old = 0;
    for (shd = root; shd; old = shd, shd = shd->next) {
        if (shd == this) {
            if (old) {
                old->next = shd->next;
            }
            else {
                root = shd->next;
            }
            break;
        }
    }
}

void ccShadowPacket::SetBuffer(int x, int y, int w, int h)
{
    buffAdrs = ccGetBuffAdrs(0, x, y);
    int tw, th;
    for (tw = 0; (w >> tw) >= 2; tw++) {
    }
    for (th = 0; (h >> th) >= 2; th++) {
    }
    buffTw = tw;
    buffTh = th;
}
