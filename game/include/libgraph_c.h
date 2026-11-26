#ifndef LIBGRAPH_C_H
#define LIBGRAPH_C_H

#include "types.h"

#include "eetypes.h"
#include "eeregs.h"

// For C SDK calls; unused bitfields stay opaque
typedef struct {
    /* 0x00 */ tGS_PMODE pmode;
    /* 0x08 */ tGS_SMODE2 smode2;
    /* 0x10 */ tGS_DISPFB2 dispfb;
    /* 0x18 */ tGS_DISPLAY2 display;
    /* 0x20 */ tGS_BGCOLOR bgcolor;
} sceGsDispEnv; /* size 0x28 */

typedef struct {
    short sceGsInterMode;
    short sceGsOutMode;
    short sceGsFFMode;
    short sceGsVersion;
    volatile int (*sceGsVSCfunc)(int);
    int sceGsVSCid;
} sceGsGParam __attribute__((aligned(16))); /* size 0x10 */

typedef struct {
    /* 0x00 bit 0 */ ulong NLOOP : 15;
    /* 0x00 bit 15 */ ulong EOP : 1;
    /* 0x00 bit 16 */ ulong pad16 : 16;
    /* 0x00 bit 32 */ ulong id : 14;
    /* 0x00 bit 46 */ ulong PRE : 1;
    /* 0x00 bit 47 */ ulong PRIM : 11;
    /* 0x00 bit 58 */ ulong FLG : 2;
    /* 0x00 bit 60 */ ulong NREG : 4;
    /* 0x08 bit 0 */ ulong REGS0 : 4;
    /* 0x08 bit 4 */ ulong REGS1 : 4;
    /* 0x08 bit 8 */ ulong REGS2 : 4;
    /* 0x08 bit 12 */ ulong REGS3 : 4;
    /* 0x08 bit 16 */ ulong REGS4 : 4;
    /* 0x08 bit 20 */ ulong REGS5 : 4;
    /* 0x08 bit 24 */ ulong REGS6 : 4;
    /* 0x08 bit 28 */ ulong REGS7 : 4;
    /* 0x08 bit 32 */ ulong REGS8 : 4;
    /* 0x08 bit 36 */ ulong REGS9 : 4;
    /* 0x08 bit 40 */ ulong REGS10 : 4;
    /* 0x08 bit 44 */ ulong REGS11 : 4;
    /* 0x08 bit 48 */ ulong REGS12 : 4;
    /* 0x08 bit 52 */ ulong REGS13 : 4;
    /* 0x08 bit 56 */ ulong REGS14 : 4;
    /* 0x08 bit 60 */ ulong REGS15 : 4;
} sceGifTag; /* size 0x10 */

typedef union {
    ulong value;
    struct {
        /* 0x00 bit 0 */ ulong FBP : 9;
        /* 0x00 bit 9 */ ulong pad09 : 7;
        /* 0x00 bit 16 */ ulong FBW : 6;
        /* 0x00 bit 22 */ ulong pad22 : 2;
        /* 0x00 bit 24 */ ulong PSM : 6;
        /* 0x00 bit 30 */ ulong pad30 : 2;
        /* 0x00 bit 32 */ ulong FBMSK : 32;
    } bits;
} sceGsFrame; /* size 0x8 */
typedef struct {
    ulong value;
} sceGsZbuf;
typedef struct {
    /* 0x00 bit 0 */ ulong AC : 1;
    /* 0x00 bit 1 */ ulong pad01 : 63;
} sceGsPrmodecont; /* size 0x8 */
typedef struct {
    /* 0x00 bit 0 */ ulong CLAMP : 1;
    /* 0x00 bit 1 */ ulong pad01 : 63;
} sceGsColclamp; /* size 0x8 */
typedef struct {
    /* 0x00 bit 0 */ ulong DTHE : 1;
    /* 0x00 bit 1 */ ulong pad01 : 63;
} sceGsDthe; /* size 0x8 */
typedef struct {
    ulong value;
} sceGsTest;

typedef struct {
    /* 0x00 bit 0 */ ulong OFX : 16;
    /* 0x00 bit 16 */ ulong pad16 : 16;
    /* 0x00 bit 32 */ ulong OFY : 16;
    /* 0x00 bit 48 */ ulong pad48 : 16;
} sceGsXyoffset; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ ulong SCAX0 : 11;
    /* 0x00 bit 11 */ ulong pad11 : 5;
    /* 0x00 bit 16 */ ulong SCAX1 : 11;
    /* 0x00 bit 27 */ ulong pad27 : 5;
    /* 0x00 bit 32 */ ulong SCAY0 : 11;
    /* 0x00 bit 43 */ ulong pad43 : 5;
    /* 0x00 bit 48 */ ulong SCAY1 : 11;
    /* 0x00 bit 59 */ ulong pad59 : 5;
} sceGsScissor; /* size 0x8 */

typedef struct {
    /* 0x00 */ sceGsFrame frame1;
    /* 0x08 */ ulong frame1addr;
    /* 0x10 */ sceGsZbuf zbuf1;
    /* 0x18 */ slong zbuf1addr;
    /* 0x20 */ sceGsXyoffset xyoffset1;
    /* 0x28 */ slong xyoffset1addr;
    /* 0x30 */ sceGsScissor scissor1;
    /* 0x38 */ slong scissor1addr;
    /* 0x40 */ sceGsPrmodecont prmodecont;
    /* 0x48 */ slong prmodecontaddr;
    /* 0x50 */ sceGsColclamp colclamp;
    /* 0x58 */ slong colclampaddr;
    /* 0x60 */ sceGsDthe dthe;
    /* 0x68 */ slong dtheaddr;
    /* 0x70 */ sceGsTest test1;
    /* 0x78 */ slong test1addr;
} sceGsDrawEnv1; /* size 0x80 */

typedef struct {
    /* 0x00 bit 0 */ ulong PRIM : 3;
    /* 0x00 bit 3 */ ulong IIP : 1;
    /* 0x00 bit 4 */ ulong TME : 1;
    /* 0x00 bit 5 */ ulong FGE : 1;
    /* 0x00 bit 6 */ ulong ABE : 1;
    /* 0x00 bit 7 */ ulong AA1 : 1;
    /* 0x00 bit 8 */ ulong FST : 1;
    /* 0x00 bit 9 */ ulong CTXT : 1;
    /* 0x00 bit 10 */ ulong FIX : 1;
    /* 0x00 bit 11 */ ulong pad11 : 53;
} sceGsPrim; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ unsigned int R : 8;
    /* 0x00 bit 8 */ unsigned int G : 8;
    /* 0x00 bit 16 */ unsigned int B : 8;
    /* 0x00 bit 24 */ unsigned int A : 8;
    /* 0x04 */ float Q;
} sceGsRgbaq; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ ulong X : 16;
    /* 0x00 bit 16 */ ulong Y : 16;
    /* 0x00 bit 32 */ ulong Z : 32;
} sceGsXyz; /* size 0x8 */

typedef struct {
    /* 0x00 */ sceGsTest testa;
    /* 0x08 */ slong testaaddr;
    /* 0x10 */ sceGsPrim prim;
    /* 0x18 */ slong primaddr;
    /* 0x20 */ sceGsRgbaq rgbaq;
    /* 0x28 */ slong rgbaqaddr;
    /* 0x30 */ sceGsXyz xyz2a;
    /* 0x38 */ slong xyz2aaddr;
    /* 0x40 */ sceGsXyz xyz2b;
    /* 0x48 */ slong xyz2baddr;
    /* 0x50 */ sceGsTest testb;
    /* 0x58 */ slong testbaddr;
} sceGsClear __attribute__((aligned(16))); /* size 0x60 */

typedef struct {
    /* 0x000 */ sceGsDispEnv disp[2];
    /* 0x050 */ sceGifTag giftag0;
    /* 0x060 */ sceGsDrawEnv1 draw0;
    /* 0x0E0 */ sceGsClear clear0;
    /* 0x140 */ sceGifTag giftag1;
    /* 0x150 */ sceGsDrawEnv1 draw1;
    /* 0x1D0 */ sceGsClear clear1;
} sceGsDBuff; /* size 0x230 */

typedef struct {
    /* 0x00 bit 0 */ ulong SBP : 14;
    /* 0x00 bit 14 */ ulong pad14 : 2;
    /* 0x00 bit 16 */ ulong SBW : 6;
    /* 0x00 bit 22 */ ulong pad22 : 2;
    /* 0x00 bit 24 */ ulong SPSM : 6;
    /* 0x00 bit 30 */ ulong pad30 : 2;
    /* 0x00 bit 32 */ ulong DBP : 14;
    /* 0x00 bit 46 */ ulong pad46 : 2;
    /* 0x00 bit 48 */ ulong DBW : 6;
    /* 0x00 bit 54 */ ulong pad54 : 2;
    /* 0x00 bit 56 */ ulong DPSM : 6;
    /* 0x00 bit 62 */ ulong pad62 : 2;
} sceGsBitbltbuf; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ ulong RRW : 12;
    /* 0x00 bit 12 */ ulong pad12 : 20;
    /* 0x00 bit 32 */ ulong RRH : 12;
    /* 0x00 bit 44 */ ulong pad44 : 20;
} sceGsTrxreg; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ ulong SSAX : 11;
    /* 0x00 bit 11 */ ulong pad11 : 5;
    /* 0x00 bit 16 */ ulong SSAY : 11;
    /* 0x00 bit 27 */ ulong pad27 : 5;
    /* 0x00 bit 32 */ ulong DSAX : 11;
    /* 0x00 bit 43 */ ulong pad43 : 5;
    /* 0x00 bit 48 */ ulong DSAY : 11;
    /* 0x00 bit 59 */ ulong DIR : 2;
    /* 0x00 bit 61 */ ulong pad61 : 3;
} sceGsTrxpos; /* size 0x8 */

typedef struct {
    /* 0x00 bit 0 */ ulong XDR : 2;
    /* 0x00 bit 2 */ ulong pad02 : 62;
} sceGsTrxdir; /* size 0x8 */

typedef struct {
    /* 0x00 */ sceGifTag giftag0;
    /* 0x10 */ sceGsBitbltbuf bitbltbuf;
    /* 0x18 */ slong bitbltbufaddr;
    /* 0x20 */ sceGsTrxpos trxpos;
    /* 0x28 */ slong trxposaddr;
    /* 0x30 */ sceGsTrxreg trxreg;
    /* 0x38 */ slong trxregaddr;
    /* 0x40 */ sceGsTrxdir trxdir;
    /* 0x48 */ slong trxdiraddr;
    /* 0x50 */ sceGifTag giftag1;
} sceGsLoadImage; /* size 0x60 */

sceGsGParam* sceGsGetGParam(void);
void sceGsResetGraph(short mode, short inter, short omode, short ffmode);
short sceGszbufaddr(short psm, short width, short height);
int sceGsSetDefDrawEnv(sceGsDrawEnv1* dp, short psm, short w, short h, short ztest, short zpsm);
void sceGsPutDispEnv(sceGsDispEnv* env);
int sceGsPutDrawEnv(sceGifTag* env);
int sceGsExecLoadImage(sceGsLoadImage* lp, u_long128* srcaddr);
int sceGsSetDefLoadImage(sceGsLoadImage* lp, short dbp, short dbw, short dpsm, short x, short y, short w, short h);
int sceGsSyncV(int mode);
int (*sceGsSyncVCallback(int (*func)(int)))(int);
int sceGsSwapDBuff(sceGsDBuff* db, int id);
int sceGsSetDefClear(sceGsClear* cp, short ztest, short x, short y, short w, short h, unsigned char r, unsigned char g, unsigned char b, unsigned char a, unsigned int z);
void sceGsSetHalfOffset(sceGsDrawEnv1* draw, short centerx, short centery, short halfoff);

#define SCE_GS_SET_FRAME(fbp, fbw, psm, fbmask) ((u_long)(fbp) | ((u_long)(fbw) << 16) | ((u_long)(psm) << 24) | ((u_long)(fbmask) << 32))
#define SCE_GS_SET_SCISSOR(scax0, scax1, scay0, scay1) ((u_long)(scax0) | ((u_long)(scax1) << 16) | ((u_long)(scay0) << 32) | ((u_long)(scay1) << 48))
#define SCE_GS_SET_TEST(ate, atst, aref, afail, date, datm, zte, ztst)                                                                                                   \
    ((u_long)(ate) | ((u_long)(atst) << 1) | ((u_long)(aref) << 4) | ((u_long)(afail) << 12) | ((u_long)(date) << 14) | ((u_long)(datm) << 15) | ((u_long)(zte) << 16)   \
     | ((u_long)(ztst) << 17))
#define SCE_GS_SET_ZBUF(zbp, psm, zmsk) ((u_long)(zbp) | ((u_long)(psm) << 24) | ((u_long)(zmsk) << 32))

#define SCE_GS_SET_BITBLTBUF(sbp, sbw, spsm, dbp, dbw, dpsm)                                                                                                             \
    ((u_long)(sbp) | ((u_long)(sbw) << 16) | ((u_long)(spsm) << 24) | ((u_long)(dbp) << 32) | ((u_long)(dbw) << 48) | ((u_long)(dpsm) << 56))
#define SCE_GS_SET_TRXPOS(ssax, ssay, dsax, dsay, dir) ((u_long)(ssax) | ((u_long)(ssay) << 16) | ((u_long)(dsax) << 32) | ((u_long)(dsay) << 48) | ((u_long)(dir) << 59))
#define SCE_GS_SET_TRXREG(rrw, rrh) ((u_long)(rrw) | ((u_long)(rrh) << 32))

#define SCE_GS_SET_RGBAQ(r, g, b, a, q) ((u_long)(r) | ((u_long)(g) << 8) | ((u_long)(b) << 16) | ((u_long)(a) << 24) | ((u_long)(q) << 32))
#define SCE_GS_SET_XYZ(x, y, z) ((u_long)(x) | ((u_long)(y) << 16) | ((u_long)(z) << 32))
#define SCE_GS_SET_XYOFFSET(ofx, ofy) ((u_long)(ofx) | ((u_long)(ofy) << 32))

#endif
