#include "source/boss.h"
#include "source/ccSaveData.h"
#include "source/effect.h"
#include "source/menuwin.h"
#include "source/message.h"
#include "source/mother.h"
#include "source/particle.h"
#include "source/sndlib.h"
#include "source/strmsg.h"
#include "source/vector.h"

#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/thread.h"

#include "cchalt.h"
#include "math.h"
#include "stdlib.h"
#include "string.h"
#include <iterator>
#include "imoq/text.h"

namespace {

struct StrObjPartCreateScratch {
    sceVu0FMATRIX m0;
    sceVu0FVECTOR v0;
    sceVu0FVECTOR v1;
    sceVu0FVECTOR v2;
};

struct StrEffPartCreateScratch {
    sceVu0FMATRIX m0;
    sceVu0FVECTOR v0;
};

} // namespace

static inline spointer GetParam(ccTscb* t, int i)
{
    return t->param[i];
}

static inline unsigned int FrameNow(ccStream* ccs)
{
    return ccs->frameNow;
}

static inline unsigned int FrameEnd(ccStream* ccs)
{
    return ccs->frameEnd;
}

static inline int StrRand(int num)
{
    if (num) {
        return rand() % num;
    }

    return 0;
}

static inline float StrRandF(float sc)
{
    return sc * rand() / RAND_MAX;
}

class BossSkillName;
class ccBufferShade_sc;

class ccRasterNoizeSD : public ccRasterNoize {
public:
    /* 0x54 */ int moveY;
    /* 0x58 */ int offsY;
    /* 0x5C */ int posY;
    /* 0x60 */ int time;

    ccRasterNoizeSD()
    {
    }

    void Init(ccLayer* layer)
    {
        ccRasterNoize::Init(layer);
        moveY = 0;
        offsY = 0;
        posY = 0;
    }

    int Ctrl()
    {
        SetNoize(20);
        offsY += moveY;
        SetY(posY + (offsY >> 4));
        if (--time <= 0) {
            return 1;
        }

        return 0;
    }

    void Setup(int py, int ph)
    {
        offsY = 0;
        posY = py;
        moveY = rand() % 32 - 16;
        time = rand() % 15 + 5;
        SetYH(py, ph);
    }
}; /* size 0x64 */

class ccRasterNoizeSDM {
public:
    /* 0x00 */ ccRasterNoizeSD noize[8];

    void Init(ccLayer* layer)
    {
        int i;

        for (i = 0; i < std::ssize(noize); i++) {
            noize[i].Init(layer);
        }
    }

    void SetTex(unsigned int fx, unsigned int fy)
    {
        int i;

        for (i = 0; i < std::ssize(noize); i++) {
            noize[i].SetTex(fx, fy);
        }
    }

    void Setup()
    {
        int i;
        int py;
        int ph;

        for (i = 0; i < std::ssize(noize); i++) {
            py = rand() % 50;
            py += i * 48;
            ph = rand() % 11 + 2;
            noize[i].Setup(py, ph);
        }
    }

    void Move()
    {
        int i;
        int py;
        int ph;

        for (i = 0; i < std::ssize(noize); i++) {
            if (noize[i].Ctrl()) {
                py = rand() % 50;
                py += i * 48;
                ph = rand() % 11 + 2;
                noize[i].Setup(py, ph);
            }
        }
    }

    void MakePacket()
    {
        int i;

        for (i = 0; i < std::ssize(noize); i++) {
            noize[i].MakePacket();
        }
    }
}; /* size 0x320 */

class ccRasterNoizeSDM_sc : public ccRasterNoizeSDM {
public:
    /* 0x320 */ ccStream* ccs;
    /* 0x324 */ unsigned char flag;

    void SetFlag(int f)
    {
        flag = f;
    }

    ccRasterNoizeSDM_sc(ccStream* stream, ccLayer* layer)
    {
        Init(layer);
        ccs = stream;
        flag = 0;
        SetTex(896, 0);
    }

    void Ctrl()
    {
        if (flag) {
            if (!(ccs->ctrl & 1)) {
                for (int t = 0, ft = PC_FixedTicks(); t < ft; t++) {
                    Move();
                }
            }

            MakePacket();
        }
    }

    void Enable()
    {
        Setup();
        flag = 1;
    }
}; /* size 0x328 */

class ccBufferReverce_sc : public ccBufferReverce {
public:
    /* 0x00 */ ccStream* ccs;
    /* 0x04 */ ccLayer* layer;
    /* 0x08 */ unsigned char flag;

    void SetFlag(int f)
    {
        flag = f;
    }

    ccBufferReverce_sc(ccStream* stream, ccLayer* l_layer)
    {
        ccs = stream;
        layer = l_layer;
        flag = 0;
    }

    void Ctrl()
    {
        if (flag) {
            ccLayer::active = layer;
            MakePacket();
        }
    }
}; /* size 0xC */

class ccBufferSampling_sc : public ccBufferSampling {
public:
    /* 0x38 */ ccStream* ccs;
    /* 0x3C */ ccLayer* layer;
    /* 0x40 */ int execTime;
    /* 0x44 */ int fadeTime;
    /* 0x48 */ int fadeAlpha1;
    /* 0x4C */ signed short fadeAlpha0;
    /* 0x4E */ unsigned char flag;

    ccLayer* GetLayer()
    {
        return layer;
    }

    void SetFlag(int f)
    {
        flag = f;
    }

    ccBufferSampling_sc(ccStream* stream, ccLayer* l_layer)
    {
        ccs = stream;
        layer = l_layer;
        flag = 0;
        execTime = 0;
        fadeTime = 0;
        fadeAlpha0 = 0;
        fadeAlpha1 = 0;
    }

    void Ctrl()
    {
        int a;

        switch (flag) {
        case 1:
            MakePacket(GetLayer());
            if (!(ccs->ctrl & 1)) {
                for (int t = 0, ft = PC_FixedTicks(); t < ft && flag == 1; t++) {
                    if (execTime) {
                        execTime--;
                        if (!execTime) {
                            flag = 2;
                        }
                    }
                }
            }
            break;
        case 2:
            if (!(ccs->ctrl & 1)) {
                for (int t = 0, ft = PC_FixedTicks(); t < ft && flag == 2; t++) {
                    fadeTime--;
                    if (!fadeTime) {
                        flag = 0;
                        execTime = 0;
                        fadeTime = 0;
                        if (fadeAlpha0) {
                            flag = 1;
                        }
                    }
                }
            }

            a = fadeAlpha0 + ((fadeTime * fadeAlpha1) >> 12);
            if (a > 255) {
                a = 255;
            }

            if (a < 0) {
                a = 0;
            }

            color = (color & 0xFFFFFF) + (a << 24);
            MakePacket(GetLayer());
            break;
        }
    }

    void Enable(float scale, float r, unsigned int abgr)
    {
        SetReflex(scale, r, abgr);
        flag = 1;
        execTime = 0;
        fadeTime = 0;
        fadeAlpha0 = 0;
        fadeAlpha1 = 0;
    }

    void FadeIn(int t)
    {
        int a = (signed char)(color >> 24);

        fadeAlpha0 = 0;
        fadeAlpha1 = (a << 12) / t;
        fadeTime = t;
    }

    void FadeIn(int t, int a0)
    {
        int a = (signed char)(color >> 24);

        fadeAlpha0 = a0;
        fadeAlpha1 = ((a - a0) << 12) / t;
        fadeTime = t;
    }
}; /* size 0x50 */

class ccScFade_sc : public ccScFade {
public:
    /* 0x98 */ ccStream* ccs;
    /* 0x9C */ ccLayer* layer;
    /* 0xA0 */ unsigned char flag;
    /* 0xA4 */ int fdpn;

    ccScFade_sc(ccStream* stream, ccLayer* l_layer)
    {
        ccs = stream;
        layer = l_layer;
        flag = 0;
        fdpn = -1;
    }

    void Ctrl()
    {
        if (flag) {
            ccLayer::active = layer;
            SendPacket();
        }
    }

    void Clear()
    {
        if (fdpn != -1) {
            DeleteFade(fdpn);
            fdpn = -1;
        }

        flag = 0;
    }

    void Entry(unsigned int t, int c0, int c1)
    {
        float x;
        float y;
        float w;
        float h;

        Clear();
        flag = 1;
        x = layer->view->x;
        y = layer->view->y;
        w = layer->view->w;
        h = layer->view->h;
        fdpn = EntryFade(t ? t : 1, c0, c1, x, y, w, h);
    }
}; /* size 0xA8 */

class ccBufferShade_sc {
public:
    /* 0x00 */ ccBufferSampling bs[4];
    /* 0xE0 */ ccStream* ccs;
    /* 0xE4 */ ccLayer* layer;
    /* 0xE8 */ unsigned char flag;
    /* 0xEA */ signed short alpha;
    /* 0xEC */ signed short alphaFadeTime;
    /* 0xEE */ signed short alphaFadeEnd;
    /* 0xF0 */ int alphaFadeAdd;

    ccBufferShade_sc(ccStream* stream, ccLayer* l_layer)
    {
        ccs = stream;
        layer = l_layer;
        flag = 0;
        alphaFadeTime = 0;
    }

    void Enable()
    {
        float ofs = -0.0041f;
        int block = 2;
        int i;

        for (i = 0; i < 2; i++) {
            bs[i].SetShade(block, 1000.0f, ((4 - i) << 28) + 0x808080);
            bs[i].ox = ofs;
            bs[i].oy = ofs;
            bs[i].sx = 1.0f;
            bs[i].sy = 1.0f;
            ofs *= 2.0f;
            block *= 2;
        }

        flag = 2;
    }

    // Num depth shades of alpha a from zpos, each zscale times farther and one size smaller
    void EnableDepth(int num, int size, float zpos, float zscale, int a)
    {
        int tw;
        int th = size;
        tw = th;
        int i;

        alpha = a;
        for (i = 0; i < num; i++) {
            bs[i].SetShade(0, 896, 0, tw, th, zpos, (a << 24) + 0x808080);
            bs[i].sx = 1.0f;
            bs[i].sy = 1.0f;
            zpos *= zscale;
            tw--;
            th--;
        }

        flag = num;
    }

    void EnableDepth(int num, int tw, int th, float zpos, float zscale, int a)
    {
        int i;

        alpha = a;
        for (i = 0; i < num; i++) {
            bs[i].SetShade(0, 896, 0, tw, th, zpos, (a << 24) + 0x808080);
            bs[i].sx = 1.0f;
            bs[i].sy = 1.0f;
            zpos *= zscale;
            tw--;
            th--;
        }

        flag = num;
    }

    // Fades alpha to a over t frames
    void FadeAlpha(int a, int t)
    {
        alphaFadeTime = t;
        alphaFadeAdd = ((alpha - a) << 16) / t;
        alphaFadeEnd = a;
    }

    void Ctrl()
    {
        int i;

        if (alphaFadeTime) {
            alpha = alphaFadeEnd + ((alphaFadeAdd * alphaFadeTime) >> 16);
            for (i = flag - 1; i >= 0; i--) {
                bs[i].color = (alpha << 24) + (bs[i].color & 0xFFFFFF);
            }

            if (PC_IsFixedTick()) {
                alphaFadeTime--;
            }
        }

        for (i = flag - 1; i >= 0; i--) {
            bs[i].MakePacket(layer);
        }
    }
}; /* size 0xF8 */

static inline void SetSpriteTransp(ccSprite* s, float t)
{
    s->transp = t;
}

class BossSkillNameTbl {
public:
    /* 0x00 */ const char* ccsName;
    /* 0x04 */ const char* texName;
    /* 0x08 */ int index;
}; /* size 0xC */

static inline void SetLayer(ccSprite* s, ccLayer* l)
{
    s->layer = l;
}

class BossSkillName {
public:
    /* 0x00 */ ccMask* mask;
    /* 0x04 */ ccLayer* layer;
    /* 0x08 */ signed short index;

    BossSkillName(const BossSkillNameTbl* p)
    {
        const BossSkillNameTbl* tbl = p;

        // Retail jumps back into the null block
        if (!game) {
        none:
            layer = 0;
            mask = 0;
        }
        else {
            if (game->status == 2 || game->status == 7) {
                goto none;
            }

            layer = new ccLayer(101, 0);
            mask = new ccMask(128, 0);
            SetLayer(mask, layer);
            mask->SetTex(tbl->ccsName, tbl->texName, 1);
            index = tbl->index;
        }
    }

    ~BossSkillName()
    {
        delete mask;
        delete layer;
    }

    void Ctrl()
    {
        if (mask) {
            mask->SendPacket();
            SetSpriteTransp(mask, 1.0f);
            mask->SetTexPos(0, index * 20, 1);
            mask->SetDrawSize(256.0f, 20.0f);
            mask->SetTexelSize(256, 20);
            mask->SetPos(128.0f, 10.0f);
            mask->MakePacket(0, 1);
            mask->SendPacket();
        }
    }
}; /* size 0xC */

class ccStrEffectCtrl {
public:
    /* 0x00 */ ccStream* ccs;
    /* 0x04 */ ccLayer* layer;
    /* 0x08 */ ccRasterNoizeSDM_sc* rn;
    /* 0x0C */ ccScFade_sc* fd;
    /* 0x10 */ ccBufferSampling_sc* bs;
    /* 0x14 */ ccBufferReverce_sc* br;
    /* 0x18 */ ccBufferShade_sc* sd;
    /* 0x1C */ BossSkillName* bsn;

    ccStrEffectCtrl(ccStream* stream);

    ~ccStrEffectCtrl()
    {
        delete bsn;
        delete sd;
        delete rn;
        delete fd;
        delete br;
        delete bs;
        delete layer;
    }

    void CtrlRn()
    {
        rn->Ctrl();
    }

    // shallower than the shade, which gives retail's saved registers
    void CtrlPre()
    {
        bs->Ctrl();
        fd->Ctrl();
        CtrlRn();
    }

    void CtrlPost()
    {
        sd->Ctrl();
        if (bsn) {
            bsn->Ctrl();
        }
    }

    void Ctrl();
}; /* size 0x20 */

class ccEventObjTbl {
public:
    /* 0x00 */ unsigned int eventNum;
    /* 0x04 */ const char* name;
    /* 0x08 */ unsigned int type;
    /* 0x0C */ void* param;
}; /* size 0x10 */

class ccEventObj {
public:
    /* 0x00 */ ccStream* ccs;
    /* 0x04 */ ccCoord* coord;
    /* 0x08 */ const ccEventObjTbl* tbl;

    ccEventObj(ccStream* stream, const ccEventObjTbl* table)
    {
        Init(stream, table);
    }

    ccCoord* FindCoord(const ccEventObjTbl* table)
    {
        return table->name ? (ccCoord*)ccs->GetSubstAdrsF(table->name, 1) : nullptr;
    }

    void Init(ccStream* stream, const ccEventObjTbl* table)
    {
        ccs = stream;
        tbl = table;
        coord = FindCoord(table);
    }

    ccCoord* SetObj(unsigned int eventNum);
    ccCoord* GetCoord()
    {
        return coord;
    }

    void* GetObjParam()
    {
        return tbl->param;
    }
}; /* size 0xC */

static inline void DisableSceneFog(ccStream* ccs, const char** names)
{
    int i;
    ccObj* obj;

    for (i = 0; names[i][0]; i++) {
        obj = (ccObj*)ccs->GetSubstAdrsF(names[i], 0);
        if (obj) {
            obj->fogSW = 0;
        }
    }
}

class ccPartList {
public:
    /* 0x00 */ ccPartList* back;
    /* 0x04 */ ccPartList* next;

    ccPartList()
    {
        back = this;
        next = this;
    }

    // Inserts after root
    void Link(ccPartList* root)
    {
        next = root->next;
        back = root;
        root->next->back = this;
        root->next = this;
    }

    ~ccPartList()
    {
        back->next = next;
        next->back = back;
    }
}; /* size 0x8 */

class ccStrPart : public ccPartList {
public:
    virtual ~ccStrPart()
    {
    }
    virtual int Ctrl()
    {
        return 1;
    }
}; /* size 0xC */

// Derives from ccPartList (as ccStrPart does) so ccStrPartGrp's casts from its list links adjust for
// the vptr GCC places at offset 0; a list member here would be read as the object.
class ccPartCreate : public ccPartList {
public:
    /* 0x08 */ int time;
    /* 0x0C */ int timeEnd;
    /* 0x10 */ int birthNum1;
    /* 0x14 */ int birthNum2;
    /* 0x18 */ int birthCnt1;
    /* 0x1C */ int birthCnt2;
    /* 0x20 */ int numCnt;
    /* 0x24 */ int NumCnt;
    /* 0x28 */ int maxNum;

    virtual ~ccPartCreate()
    {
    }
    virtual int Ctrl()
    {
        return 1;
    }

    // Advances the fixed-point birth counters; returns how many to create
    int Birth()
    {
        birthCnt1 = birthNum1 + (birthCnt1 & 0xFFF);
        birthCnt2 = birthNum2 + (birthCnt2 & 0xFFF);
        return (birthCnt1 >> 12) + StrRand(birthCnt2 >> 12);
    }
}; /* size 0x30 */

// The creators' list links each one's ccPartList base, which a cast takes back to the creator (on
// PC the vtable comes before it)
#define PART_CREATOR(pt) static_cast<ccPartCreate*>(pt)

class ccStrPartGrp {
public:
    /* 0x00 */ ccPartList createrRoot;
    /* 0x08 */ ccPartList root;

    ~ccStrPartGrp()
    {
        ccPartList* pt;
        ccPartList* next;

        for (pt = createrRoot.next; pt != &createrRoot; pt = next) {
            next = pt->next;
            delete (ccPartCreate*)pt;
        }

        for (pt = root.next; pt != &root; pt = next) {
            next = pt->next;
            delete (ccStrPart*)pt;
        }
    }

    // Deletes every creator and part, as the destructor does
    void Clear()
    {
        ccPartList* pt;
        ccPartList* next;

        for (pt = createrRoot.next; pt != &createrRoot; pt = next) {
            next = pt->next;
            delete PART_CREATOR(pt);
        }

        for (pt = root.next; pt != &root; pt = next) {
            next = pt->next;
            delete (ccStrPart*)pt;
        }
    }

    void Ctrl()
    {
        ccPartList* pt;
        ccPartList* next;

        for (pt = createrRoot.next; pt != &createrRoot; pt = next) {
            next = pt->next;
            if (PART_CREATOR(pt)->Ctrl()) {
                delete PART_CREATOR(pt);
            }
        }

        for (pt = root.next; pt != &root; pt = next) {
            next = pt->next;
            if (((ccStrPart*)pt)->Ctrl()) {
                delete (ccStrPart*)pt;
            }
        }
    }
}; /* size 0x10 */

class ccEffPartParam0580 {
public:
    /* 0x00 */ sceVu0FVECTOR spd;
    /* 0x10 */ sceVu0FVECTOR acl;
    /* 0x20 */ float xscale;
    /* 0x24 */ float yscale;
    /* 0x28 */ float xscaleSpd;
    /* 0x2C */ float yscaleSpd;
    /* 0x30 */ float tr;
    /* 0x34 */ float trSpd;
    /* 0x38 */ float offsetPosA;
    /* 0x3C */ float offsetPosR;
    /* 0x40 */ float offsetPosZ;
    /* 0x44 */ float offsetPosZ2;
    /* 0x48 */ int birthNum;
    /* 0x4C */ int birthNum2;
    /* 0x50 */ unsigned int color;
}; /* size 0x60 */
class ccPartCreateParam {
public:
    /* 0x00 */ int birthNum1;
    /* 0x04 */ int birthNum2;
    /* 0x08 */ int timeEnd;
}; /* size 0xC */

class ccObjPartParam0580 {
public:
    /* 0x00 */ float xyspd;
    /* 0x04 */ float xyacl;
    /* 0x08 */ float zspd;
    /* 0x0C */ float zspd2;
    /* 0x10 */ float zacl;
    /* 0x14 */ float offsetPosR;
    /* 0x18 */ float yrot;
    /* 0x1C */ float yrot2;
    /* 0x20 */ float zrot;
    /* 0x24 */ float zrot2;
    /* 0x28 */ ccPartCreateParam create;
}; /* size 0x34 */

class ccPartParam0580 {
public:
    /* 0x00 */ ccEffPartParam0580* param0;
    /* 0x04 */ ccObjPartParam0580* param1;
}; /* size 0x8 */

class ccObjPart0580 : public ccStrPart {
public:
    /* 0x10 */ ccObj obj;
    /* 0xC0 */ sceVu0FVECTOR pos;
    /* 0xD0 */ sceVu0FVECTOR spd;
    /* 0xE0 */ sceVu0FVECTOR acl;
    /* 0xF0 */ sceVu0FVECTOR rot;
    /* 0x100 */ sceVu0FVECTOR rotspd;
    /* 0x110 */ sceVu0FVECTOR scale;

    virtual ~ccObjPart0580()
    {
    }

    virtual int Ctrl();
}; /* size 0x120 */

class ccEffPart0580 : public ccStrPart {
public:
    /* 0x10 */ ccEff eff;
    /* 0x80 */ sceVu0FVECTOR pos;
    /* 0x90 */ sceVu0FVECTOR spd;
    /* 0xA0 */ sceVu0FVECTOR acl;
    /* 0xB0 */ float xscale;
    /* 0xB4 */ float yscale;
    /* 0xB8 */ float xscaleSpd;
    /* 0xBC */ float yscaleSpd;
    /* 0xC0 */ float tr;
    /* 0xC4 */ float trSpd;
    /* 0xC8 */ signed short patNum;
    /* 0xCA */ signed short patNow;

    ccEffPart0580()
    {
        ClearVector(pos);
        ClearVector(spd);
        ZeroVector(acl);
        patNow = 0;
        patNum = 0;
        xscale = 1.0f;
        yscale = 1.0f;
        tr = 1.0f;
        xscaleSpd = 0.0f;
        yscaleSpd = 0.0f;
        trSpd = 0.0f;
    }

    static void Create(ccStrPartGrp* grp, ccEffChunk* chunk, ccCoord* coord, ccEffPartParam0580* param);
    virtual ~ccEffPart0580()
    {
    }

    virtual int Ctrl();
}; /* size 0xD0 */

class ccObjPartCreate0580 : public ccPartCreate {
public:
    /* 0x30 */ ccStrPartGrp* grp;
    /* 0x34 */ ccObjChunk** chunk;
    /* 0x38 */ ccCoord* coord;
    /* 0x3C */ ccObjPartParam0580* param;
    /* 0x40 */ ccObj* obj;

    static void Create(ccStrPartGrp* grp, ccObjChunk** chunk, ccCoord* coord, ccObjPartParam0580* param)
    {
        ccObjPartCreate0580* pt;

        pt = new ccObjPartCreate0580;
        pt->grp = grp;
        pt->chunk = chunk;
        pt->coord = coord;
        pt->param = param;
        pt->Link(&grp->createrRoot);
        pt->time = 0;
        pt->birthCnt1 = 0;
        pt->birthCnt2 = 0;
        pt->birthNum1 = param->create.birthNum1;
        pt->birthNum2 = param->create.birthNum2;
        pt->timeEnd = param->create.timeEnd;
    }

    virtual ~ccObjPartCreate0580()
    {
    }

    virtual int Ctrl();
}; /* size 0x44 */

class demoFuncTbl {
public:
    /* 0x00 */ const char* ccsName;
    /* 0x04 */ void (*func)(ccTscb*);
}; /* size 0x8 */

static void Func_str7100(ccTscb* tscb);
static void Func_str8000(ccTscb* tscb);
static void Func_str8800(ccTscb* tscb);
static void Func_str0001(ccTscb* tscb);
static void Func_str0090(ccTscb* tscb);
static void Func_str0110(ccTscb* tscb);
static void Func_str0120(ccTscb* tscb);
static void Func_str0130(ccTscb* tscb);
static void Func_str0150(ccTscb* tscb);
static void Func_str0240(ccTscb* tscb);
static void Func_str0250(ccTscb* tscb);
static void Func_str0300(ccTscb* tscb);
static void Func_str0301(ccTscb* tscb);
static void Func_str0305(ccTscb* tscb);
static void Func_str0350(ccTscb* tscb);
static void Func_str0570(ccTscb* tscb);
static void Func_str0580(ccTscb* tscb);
static void Func_str0581(ccTscb* tscb);
static void Func_str0610(ccTscb* tscb);
static void Func_str9001(ccTscb* tscb);
static void Func_str9000(ccTscb* tscb);
static void Func_str9203(ccTscb* tscb);
static void Func_str0710(ccTscb* tscb);
static void Func_str0770(ccTscb* tscb);
static void Func_str0780(ccTscb* tscb);
static void Func_str0820(ccTscb* tscb);
static void Func_str0821(ccTscb* tscb);
static void Func_str0880(ccTscb* tscb);
static void Func_str0932(ccTscb* tscb);
static void Func_str1040(ccTscb* tscb);
static void Func_str1041(ccTscb* tscb);
static void Func_str1050(ccTscb* tscb);
static void Func_str1070(ccTscb* tscb);
static void Func_str1090(ccTscb* tscb);
static void Func_str9204(ccTscb* tscb);
static void Func_str3010(ccTscb* tscb);
static void Func_str9902(ccTscb* tscb);
static void Func_str9903(ccTscb* tscb);

static const float charHeightTbl[18] = { 160.0f, 190.0f, 190.0f, 190.0f, 185.0f, 220.0f, 180.0f, 180.0f, 210.0f,
                                         190.0f, 150.0f, 170.0f, 170.0f, 175.0f, 170.0f, 165.0f, 160.0f, 210.0f };
ccLayer* strEffLayer;
extern const float strViewHeight;
extern const float strViewWidth;
static sceVu0FVECTOR vecWork[8];
static int vecWorkCnt;

class ccStrMsgLine {
public:
    /* 0x00 */ ccKanji* kanji;
    /* 0x04 */ int state;
    /* 0x08 */ int mesNum;
    /* 0x0C */ char mes[41];
    /* 0x38 */ int xpos;
    /* 0x3C */ int ypos;

    ccStrMsgLine();
    ~ccStrMsgLine();
}; /* size 0x40 */

class ccStrMsg {
public:
    /* 0x000 */ ccStrMsgLine ml[10];
    /* 0x280 */ float alpha;
    /* 0x284 */ float alphaAdd;
    /* 0x288 */ float alphaEnd;
    /* 0x28C */ int lineNum;
    /* 0x290 */ int fontDx;
    /* 0x294 */ int fontDy;

    ccStrMsg()
    {
        int i;

        for (i = 0; i < std::ssize(ml); i++) {
            ml[i].mes[0] = 0;
        }

        lineNum = 0;
        alpha = 1.0f;
        alphaAdd = 0.0f;
        alphaEnd = 0.0f;
        SetAlpha(1.0f);
        SetType(2);
        fontDx = 20;
        fontDy = 24;
    }

    void Fade();
    void SetMes(char* str);
    void SetMes(char* str, int last);

    void SetAlpha(float a)
    {
        int i;

        for (i = 0; i < std::ssize(ml); i++) {
            ml[i].kanji->SetAlpha(128.0f * a);
        }

        alpha = a;
    }

    void SetType(int t)
    {
        int i;

        for (i = 0; i < std::ssize(ml); i++) {
            SetKanjiType(ml[i].kanji, t);
        }
    }

    void SetLayer(ccLayer* layer)
    {
        int i;

        for (i = 0; i < std::ssize(ml); i++) {
            ::SetLayer(ml[i].kanji, layer);
        }
    }

    void SetColor(int c)
    {
        int i;

        for (i = 0; i < std::ssize(ml); i++) {
            ml[i].kanji->SetColor(c);
        }
    }

    // Centers each line on x; a line of n bytes is n / 2 characters
    void CenterX(int x)
    {
        int i = 0;

        if (i < 0) {
            goto centerLine;
        }

        for (; i < lineNum; i++) {
        centerLine:
            ml[i].xpos = x - fontDx * ml[i].mesNum / 2 / 2;
        }
    }

    // Centers the block of lines on y
    void CenterY(int y)
    {
        int i;
        int h;

        h = lineNum * fontDy / 2 / 2;
        for (i = 0; i < lineNum; i++) {
            ml[i].ypos = i * fontDy + y - h;
        }
    }

    void FadeIn()
    {
        alpha = 0.0f;
        alphaAdd = 0.05f;
        alphaEnd = 1.0f;
    }

    void FadeIn(int frames)
    {
        alpha = 0.0f;
        alphaAdd = 1.0f / frames;
        alphaEnd = 1.0f;
    }

    void FadeOut()
    {
        alpha = 1.0f;
        alphaAdd = -0.05f;
        alphaEnd = 0.0f;
    }

    void Disp()
    {
        int i;

        if (alpha != 0.0f) {
            for (i = 0; i < lineNum; i++) {
                ccStrMsgLine* l = &ml[i];

                l->kanji->SetDrawPos(l->xpos, l->ypos);
                l->kanji->Disp((char*)l->mes);
            }
        }
    }
}; /* size 0x298 */

ccStrMsgLine::ccStrMsgLine()
{
    kanji = new ccKanji(3, 8);
    mes[0] = 0;
    mesNum = 0;
    xpos = 0;
    ypos = 0;
    kanji->SetColor(7);
    kanji->SetAlpha(128);
}

ccStrMsgLine::~ccStrMsgLine()
{
    delete kanji;
    kanji = 0;
    mes[0] = 0;
    mesNum = 0;
}

// Steps alpha toward alphaEnd and applies it to every line
void ccStrMsg::Fade()
{
    int i;

    if (alphaAdd != 0.0f) {
        alpha += alphaAdd * PC_DtScale();
        if (alphaAdd < 0.0f) {
            if (alpha < alphaEnd) {
                alpha = alphaEnd;
                alphaAdd = 0.0f;
            }
        }
        else if (alpha > alphaEnd) {
            alpha = alphaEnd;
            alphaAdd = 0.0f;
        }

        for (i = 0; i < lineNum; i++) {
            ml[i].kanji->SetAlpha(128.0f * alpha);
        }
    }
}

// Splits str at newlines into up to 10 lines of at most 40 bytes
void ccStrMsg::SetMes(char* str)
{
    int i;
    int len;
    int j;
    char* s;

    for (i = 0; i < lineNum; i++) {
        ml[i].mes[0] = 0;
    }
    lineNum = 0;

    for (i = 0; i < std::ssize(ml); i++) {
        s = str;
        for (len = 0; *str != '\n' && *str != 0; str++, len++) {
        }

        if (len > 40) {
            len = 40;
        }

        for (j = 0; j < len; j++) {
            ml[i].mes[j] = s[j];
        }

        ml[i].mes[j] = 0;
        ml[i].mesNum = len;
        ml[i].xpos = 0;
        ml[i].ypos = fontDy * i;
        if (*str == 0) {
            lineNum = i + 1;
            return;
        }

        str++;
    }

    lineNum = i;
}

// Takes NUL-separated lines up to line index last
void ccStrMsg::SetMes(char* str, int last)
{
    int i;
    int len;
    int j;
    char* s;

    for (i = 0; i < lineNum; i++) {
        ml[i].mes[0] = 0;
    }
    lineNum = 0;

    for (i = 0; i < std::ssize(ml); i++) {
        s = str;
        for (len = 0; *str != 0; str++, len++) {
        }

        if (len > 40) {
            len = 40;
        }

        for (j = 0; j < len; j++) {
            ml[i].mes[j] = s[j];
        }

        ml[i].mes[j] = 0;
        ml[i].mesNum = len;
        ml[i].xpos = 0;
        ml[i].ypos = fontDy * i;
        if (i >= last) {
            lineNum = i + 1;
            return;
        }

        str++;
    }

    lineNum = i;
}

class ccStrMsgEasy {
public:
    /* 0x00 */ ccStrMsg* msg[2];
    /* 0x08 */ ccEvMsgData* msgTbl;
    /* 0x0C */ ccLayer* msgLayer;
    /* 0x10 */ signed short msgCnt;
    /* 0x12 */ signed short msgf;
    /* 0x14 */ int color;

    ccStrMsgEasy(ccEvMsgData* tbl);

    ~ccStrMsgEasy()
    {
        delete msg[1];
        delete msg[0];
        delete msgLayer;
    }

    void SetMes(char* str, int frames);
    void SetMes(ccEvMsgData* data, int frames);

    // Fades the current message out and switches to the other one
    void Next()
    {
        msg[msgf]->FadeOut();
        msgf ^= 1;
    }

    void Disp()
    {
        msg[0]->Fade();
        msg[1]->Fade();
        msg[0]->Disp();
        msg[1]->Disp();
    }
}; /* size 0x18 */

// The constructor and both SetMes are out of line.
ccStrMsgEasy::ccStrMsgEasy(ccEvMsgData* tbl)
{
    msgLayer = new ccLayer(1000, sysLayer.view);
    msg[0] = new ccStrMsg;
    msg[1] = new ccStrMsg;
    msg[0]->SetLayer(msgLayer);
    msg[0]->SetAlpha(0.0f);
    msg[1]->SetLayer(msgLayer);
    msg[1]->SetAlpha(0.0f);
    msgCnt = 0;
    msgf = 0;
    msgTbl = tbl;
    color = 2;
}

// Shows str, or else the next table message, fading in over frames
void ccStrMsgEasy::SetMes(char* str, int frames)
{
    if (str) {
        msg[msgf]->SetMes(str);
    }
    else {
        if (!msgTbl) {
            return;
        }

        msg[msgf]->SetMes((char*)msgTbl[msgCnt].str, 3);
        msgCnt++;
    }

    msg[msgf]->CenterX(256);
    msg[msgf]->CenterY(175);
    msg[msgf]->FadeIn(frames);
    msg[msgf]->SetColor(color);
}

// Shows lines 0 to 3 of data in the current message
void ccStrMsgEasy::SetMes(ccEvMsgData* data, int frames)
{
    msg[msgf]->SetMes((char*)data->str, 3);
    msg[msgf]->CenterX(256);
    msg[msgf]->CenterY(175);
    msg[msgf]->FadeIn(frames);
    msg[msgf]->SetColor(color);
}

static inline void SetEffLayerView(ccStream* ccs)
{
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }
}

static inline void EmitSceneHit(ccAnmNote* note, const float* angles, ccLayer* layer)
{
    sceVu0FVECTOR rot;

    if (layer) {
        rot[0] = (3.1415927f * angles[0]) / 180.0f;
        rot[1] = (3.1415927f * angles[1]) / 180.0f;
        rot[2] = (3.1415927f * angles[2]) / 180.0f;
        note->coord->UpdateLWMatrix();
        sceVu0CopyVector(vecWork[vecWorkCnt], note->coord->lwMatrix[3]);
        effHitMarkStr(vecWork[vecWorkCnt], rot, layer);
        vecWorkCnt++;
        if (vecWorkCnt >= 8) {
            vecWorkCnt = 0;
        }
    }
}

ccCoord* ccEventObj::SetObj(unsigned int eventNum)
{
    const ccEventObjTbl* l_tbl;
    l_tbl = tbl;
    if (tbl->eventNum < eventNum) {
        do {
            l_tbl++;
            if (eventNum == l_tbl->eventNum) {
                goto found;
            }
        } while (eventNum < l_tbl->eventNum);
    }
    else if (eventNum < l_tbl->eventNum) {
        do {
            l_tbl--;
            if (eventNum == l_tbl->eventNum) {
                goto found;
            }
        } while (eventNum > l_tbl->eventNum);
    }
    return 0;

found:
    coord = FindCoord(l_tbl);
    tbl = l_tbl;
    return coord;
}

extern const BossSkillNameTbl bossSkillNameTbl[7];
const BossSkillNameTbl bossSkillNameTbl[7] = {
    { "xeffect", "TEX_detadrain", 0 }, { "x01", "TEX_kbi_skl", 2 }, { "x02", "TEX_kbi_skl", 2 }, { "x03", "TEX_kbi_skl", 2 },
    { "x04", "TEX_kbi_skl", 2 },       { "x51", "TEX_gol_skl", 1 }, { "x71", "TEX_tal_skl", 1 },
};

// Both are out of line, after the part classes.
ccStrEffectCtrl::ccStrEffectCtrl(ccStream* stream)
{
    ccs = stream;
    layer = new ccLayer(100, stream->defaultLayer->view);
    rn = new ccRasterNoizeSDM_sc(ccs, layer);
    fd = new ccScFade_sc(ccs, layer);
    bs = new ccBufferSampling_sc(ccs, layer);
    br = new ccBufferReverce_sc(ccs, layer);
    sd = new ccBufferShade_sc(ccs, layer);
    bsn = 0;
}

void ccStrEffectCtrl::Ctrl()
{
    bs->Ctrl();
    fd->Ctrl();
    rn->Ctrl();
    br->Ctrl();
    sd->Ctrl();
    if (bsn) {
        bsn->Ctrl();
    }
}

static ccTscb* eventExTscb;
static ccTscb* eventExTscb2;
static ccAnmNote eventExNoteTbl[8];
static unsigned int eventExNoteParamTbl[8];
static unsigned int eventExNum;
int eventMsg = -2;
static const char* fogOffTown3a[9] = {
    "OBJ_sr3bac1", "OBJ_sr3bac2", "OBJ_sr3mou1", "OBJ_sr3mou2", "OBJ_sr3dat1_1", "OBJ_sr3dat1_2", "OBJ_sr3dat1_3", "OBJ_sr3wat00", "",
};
static const char* fogOffTown4a[8] = {
    "OBJ_sr4bac1", "OBJ_sr4clo1_1", "OBJ_sr4clo1_2", "OBJ_sr4clo2", "OBJ_sr4dat1_1", "OBJ_sr4dat1_2", "OBJ_sr4dat1_3", "",
};
static const char* fogOffNetSlum[2] = { "OBJ_se1_1bg1", "" };

// Pops the newest queued note
static inline ccAnmNote* GetEventExNote(unsigned int& param)
{
    if (eventExNum) {
        eventExNum--;
        param = eventExNoteParamTbl[eventExNum];
        return &eventExNoteTbl[eventExNum];
    }

    param = 0;
    return 0;
}

static void ccSetStreamDemoNote(ccAnmNote* anmNote)
{
    switch (anmNote->event) {
    case 0x8010:
        if (eventExTscb) {
            if (eventExNum < sizeof(eventExNoteTbl) / sizeof(eventExNoteTbl[0])) {
                eventExNoteTbl[eventExNum] = *anmNote;
                eventExNoteParamTbl[eventExNum] = anmNote->param;
                eventExNum++;
            }
        }
        break;

    case 0x8011:
        eventMsg = -1;
        break;

    case 0x8001:
        eventMsg = anmNote->param;
        break;
    }

    ccSndStreamSE(anmNote);
}

int ccGetStreamDemoMsg()
{
    int value;

    value = eventMsg;
    eventMsg = -2;
    return value;
}

static inline void EmitSceneTransfer(ccAnmNote* note, int type, ccLayer* layer)
{
    if (layer) {
        note->coord->UpdateLWMatrix();
        sceVu0CopyVector(vecWork[vecWorkCnt], note->coord->lwMatrix[3]);
        effTransferStr(vecWork[vecWorkCnt], charHeightTbl[type], layer);
        vecWorkCnt++;
        if (vecWorkCnt >= 8) {
            vecWorkCnt = 0;
        }
    }
}

static ccStream* GetSceneStream(const char* name)
{
    ccStream* stream;
    char ccsName[16];
    int len;

    stream = ccStream::GetCCSAdrsNE(name);
    if (!stream) {
        len = strlen(name);
        imoq::CopyText(ccsName, name);
        ccsName[len] = 'p';
        ccsName[len + 1] = 0;
        stream = ccStream::GetCCSAdrs(ccsName);
    }

    return stream;
}

static void Func_str8000(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs = (ccStream*)GetParam(tscb, 0);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            if (eventExNoteParam != 999) {
                if (eventExNoteParam != 55) {
                    switch (eventExNoteParam % 10) {
                    case 1:
                        rn->Enable();
                        break;
                    case 2:
                        rn->flag = 0;
                        break;
                    case 3:
                        br->flag = 1;
                        break;
                    case 4:
                        br->flag = 0;
                        break;
                    case 5:
                        bs->Enable(1.015f, 0.0f, 0x50808080);
                        break;
                    case 6:
                        bs->flag = 0;
                        bs->execTime = 0;
                        bs->fadeTime = 0;
                        break;
                    case 7:
                        fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                        break;
                    case 8:
                        fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                        break;
                    }
                }
                else {
                    bs->Enable(1.125f, 0.0f, 0x48808080);
                }
            }
            else {
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str8800(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;

    while (tscb->param[1] == 0) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.005f, 0.0f, 0x60808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                case 7:
                    fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                    break;
                case 8:
                    fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                    break;
                }
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str9001sub(unsigned int eventExNoteParam, ccStrEffectCtrl* ectrl, ccStream* ccs)
{
    unsigned int tim;
    switch (eventExNoteParam) {
    default:
        switch (eventExNoteParam % 10) {
        case 0:
            break;
        case 1:
            ectrl->rn->Enable();
            break;
        case 2:
            ectrl->rn->SetFlag(0);
            break;
        case 3:
            ectrl->br->SetFlag(1);
            break;
        case 4:
            ectrl->br->SetFlag(0);
            break;
        case 5:
            ectrl->bs->Enable(1.0f, 0.0f, 0x48808080);
            ectrl->bs->FadeIn(60);
            break;
        case 6:
            ectrl->bs->SetFlag(2);
            break;
        case 7:
            ectrl->fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
            break;
        case 8:
            ectrl->fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
            break;
        }
        break;
    case 999:
        tim = FrameEnd(ccs) - FrameNow(ccs);
        ectrl->fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
        break;
    }
}
void Func_str9001sub(unsigned int eventExNoteParam, ccStrEffectCtrl* ectrl, ccStream* ccs);

static void Func_str9001(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);

    ectrl = new ccStrEffectCtrl(ccs);

    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            Func_str9001sub(eventExNoteParam, ectrl, ccs);
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static inline void SetWideFrame(ccView* view, float w, float h, float h2, const float& sy)
{
    float y = 30.0f;
    view->SetFrame(0.0f, y, w, h2, w / 2.0f, h / 2.0f - y, 1.0f, sy);
}

static void Func_str9000(ccTscb* tscb)
{
    ccStream* ccs;
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccs = (ccStream*)GetParam(tscb, 0);

    view = ccs->defaultLayer->view;
    {
        float h = strViewHeight;
        float w = strViewWidth;
        float h2 = h - 60.0f;
        float sy = h2 / h;
        SetWideFrame(view, w, h, h2, sy);
    }

    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;

    ectrl->bsn = new BossSkillName(bossSkillNameTbl);
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    while (GetParam(tscb, 1) == 0) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.01f, 0.0f, 0x50808080);
                    bs->FadeIn(15);
                    break;
                case 6:
                    bs->flag = 2;
                    break;
                case 7:
                    fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                    break;
                case 8:
                    fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                    break;
                }
                break;
            case 989:
                fd->Entry(4, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 910:

                fd->Entry(12, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 999: {
                unsigned int tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);

    delete ectrl;

    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str9203(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.01f, 0.0f, 0x60808080);
                bs->FadeIn(15);
                break;
            case 6:
                bs->flag = 2;
                break;
            case 900:
                fd->Entry(15, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str7100(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccRasterNoizeSDM_sc* rn = ectrl->rn;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam))) {
            switch (eventExNoteParam) {
            default:
                switch (eventExNoteParam % 10) {
                case 5:
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                }
                break;
            }
        }
        ectrl->Ctrl();
        tscb->Breath(1);
    }
    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str0001(ccTscb* tscb)
{
    static const char* fogOffObj[5] = { "OBJ_se1_6bac1", "OBJ_se1_6clo1_1", "OBJ_se1_6clo1_2", "OBJ_se1_6moo1", "" };
    static const float fogt[2] = { 7500.0f, 20000.0f };
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);

    ccObj* obj = (ccObj*)ccs->GetSubstAdrsF("OBJ_se1_6flo1", 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    obj->SetRenderState(CCRS_ZWRITEENABLE, 0);

    DisableSceneFog(ccs, fogOffObj);

    ccs->drawEnv->SetFog(*fogt, fogt[1], 0);

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;

    bs->layer = static_cast<ccLayer*>(ccs->GetSubstAdrsF("LYR_jm", 0));

    bs->Enable(1.015f, 0.0f, 0x58808080);

    fd->Entry(30, 0x80000000, 0);

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.015f, 0.0f, 0x58808080);
                break;
            case 15:
                bs->Enable(1.015f, 0.0f, 0x60808080);
                break;
            case 6:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;

            case 11:
                rn->Enable();
                break;

            case 12:
                rn->flag = 0;
                break;

            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }
    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0150(ccTscb* tscb)
{
    static const char* fogObj0150[2] = { "OBJ_sfp7bac2", "" };
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs = (ccStream*)GetParam(tscb, 0);
    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(1000.0f, 7500.0f, 0.0f, 85.0f, 0x144870);
    DisableSceneFog(ccs, fogObj0150);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str0300(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;

    while (tscb->param[1] == 0 && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam))) {
            switch (eventExNoteParam) {
            case 55:
                bs->Enable(1.125f, 0.0f, 0x48808080);
                break;
            case 75:

                bs->Enable(1.015f, 0.0f, 0x40808080);
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;

            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->SetFlag(0);
                    break;
                case 3:
                    br->SetFlag(1);
                    break;
                case 4:
                    br->SetFlag(0);
                    break;
                case 5:
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                    break;
                case 6:
                    bs->SetFlag(0);
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                case 7:
                    fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                    break;
                case 8:
                    fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->SetFlag(0);
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot0240[7] = {
    { 0.0f, 30.0f, 180.0f, 0.0f }, { 0.0f, 30.0f, 0.0f, 0.0f }, { 0.0f, 30.0f, 180.0f, 0.0f }, { 0.0f, 30.0f, 0.0f, 0.0f },
    { 0.0f, 30.0f, 180.0f, 0.0f }, { 0.0f, 30.0f, 0.0f, 0.0f }, { 0.0f, 30.0f, 180.0f, 0.0f },
};

static void Func_str0240(ccTscb* tscb)
{
    ccStream* ccs;
    int hitRotCnt;
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    hitRotCnt = 0;

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 610:
            case 611:
            case 600:
            case 601:
            case 602:
            case 603:
            case 604:
            case 605:
                EmitSceneHit(eventExNote, hitRot0240[hitRotCnt++], strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot0250[1] = { { 0.0f, 0.0f, 0.0f, 0.0f } };
static void Func_str0250(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                bs->FadeIn(15);
                break;
            case 15:
                bs->Enable(1.03f, 0.0f, 0x40808080);
                bs->FadeIn(15);
                break;
            case 25:
                bs->Enable(1.015f, 0.0f, 0x40808080);
                break;
            case 900:
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 910:
            case 920:
            case 930:
                bs->Enable(1.0f, (3.1415927f * 0.4f) / 180.0f, 0x50808080);
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 940:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 989:

                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 601:
                EmitSceneHit(eventExNote, hitRot0250[0], strEffLayer);
                break;
            default:

                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 6:
                    bs->flag = 2;
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

// First of the stream frames one pass of a scene's loop acts on; the last is the current frame, left in *seen.
// Classic: the current frame alone. Dynamic: each frame passed since the last pass.
static inline unsigned int PcStreamFramesFrom(ccStream* ccs, unsigned int* seen)
{
    unsigned int prev = *seen;

    *seen = ccs->frameNow;
    if (!PC_DynamicTimestepActive()) {
        return *seen;
    }

    return *seen < prev ? 0 : prev + 1; // 0: the stream restarted; past *seen: it has not moved
}

// v0 += v1 * s
static inline void PcAddScaledVector(sceVu0FVECTOR v0, sceVu0FVECTOR v1, float s)
{
    sceVu0FVECTOR t;

    sceVu0ScaleVector(t, v1, s);
    sceVu0AddVector(v0, v0, t);
}

static void Func_str0570(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)tscb->GetParamValue(0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccRasterNoizeSDM_sc* rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!GetParam(tscb, 1) && (ccs->state & 0x40)) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
            if (f == 1455) {
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
            }

            if (f == 1470) {
                fd->Clear();
            }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam))) {
            switch (eventExNoteParam) {
            case 15:
                bs->Enable(1.001f, 0.0f, 0x61808080);
                break;
            case 25:
                bs->Enable(1.001f, 0.0f, 0x61808080);
                bs->FadeIn(64);
                break;
            case 45:
                bs->Enable(1.015f, 0.0f, 0x40808080);
                break;
            case 55:
                bs->Enable(1.015f, 0.0f, 0x40808080);
                bs->FadeIn(32);
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                    break;
                case 6:
                    bs->flag = 2;
                    break;
                case 7:
                    fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                    break;
                case 8:
                    fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

int ccObjPart0580::Ctrl()
{
    float dt = PC_DtScale();

    PcAddScaledVector(pos, spd, dt);
    PcAddScaledVector(spd, acl, dt);
    ccRotate(rot[1], rotspd[1] * dt);
    ccRotate(rot[2], rotspd[2] * dt);
    obj.SetMatrix_PosRotXYZScale(pos, rot, scale);
    if (!obj.CheckBoundingBox()) {
        return 1;
    }
    obj.Draw(1.0f);
    return 0;
}

static const float rockScaleTbl[4] = { 0.2f, 0.4f, 1.0f, 1.0f };
int ccObjPartCreate0580::Ctrl()
{
    if (!PC_IsFixedTick()) {
        return 0;
    }
    int i;
    int num;
    StrObjPartCreateScratch* s;
    ccObjPart0580* op;
    float opa;
    int rnum;
    if (coord && param) {
        num = Birth();
        for (i = 0; i < num; i++) {
            s = (StrObjPartCreateScratch*)ccSpadAlloc(sizeof(StrObjPartCreateScratch));

            op = new ccObjPart0580;
            op->Link(&grp->root);

            coord->UpdateLWMatrix();
            ZeroVector(s->v0);
            ZeroVector(s->v1);
            ZeroVector(s->v2);
            sceVu0UnitMatrix(s->m0);
            opa = (3.1415927f * (StrRandF(360.0f) - 180.0f)) / 180.0f;
            sceVu0RotMatrixZ(s->m0, s->m0, opa);
            s->v0[0] = StrRandF(param->offsetPosR);
            s->v1[0] = StrRandF(param->xyspd);
            s->v2[0] = StrRandF(param->xyacl);
            sceVu0ApplyMatrix(s->v0, s->m0, s->v0);
            sceVu0ApplyMatrix(s->v1, s->m0, s->v1);
            sceVu0ApplyMatrix(s->v2, s->m0, s->v2);
            sceVu0AddVector(s->v0, s->v0, coord->lwMatrix[3]);
            s->v1[2] = param->zspd + StrRandF(param->zspd2);
            s->v2[2] = param->zacl;
            sceVu0CopyVector(op->pos, s->v0);
            sceVu0CopyVector(op->spd, s->v1);
            sceVu0CopyVector(op->acl, s->v2);

            ZeroVector(s->v0);
            ZeroVector(s->v1);
            s->v0[0] = (3.1415927f * (-180.0f + StrRandF(360.0f))) / 180.0f;
            s->v0[1] = (3.1415927f * (-180.0f + StrRandF(360.0f))) / 180.0f;
            s->v1[1] = (3.1415927f * (param->yrot + StrRandF(param->yrot2))) / 180.0f;
            s->v1[2] = (3.1415927f * (param->zrot + StrRandF(param->zrot2))) / 180.0f;
            sceVu0CopyVector(op->rot, s->v0);
            sceVu0CopyVector(op->rotspd, s->v1);

            rnum = StrRand(3);
            s->v0[0] = s->v0[1] = s->v0[2] = rockScaleTbl[rnum];

            sceVu0CopyVector(op->scale, s->v0);
            op->obj.Init(chunk[rnum], 0, 0);
            ccSys->spadAdrs = (upointer)s;
        }
    }
    time++;
    return time < timeEnd ? 0 : 1;
}

int ccEffPart0580::Ctrl()
{
    float dt = PC_DtScale();

    PcAddScaledVector(pos, spd, dt);
    PcAddScaledVector(spd, acl, dt);
    xscale += xscaleSpd * dt;
    yscale += yscaleSpd * dt;
    tr += trSpd * dt;
    if (tr < 0.01f) {
        return 1;
    }

    eff.transparency = tr;
    eff.scaleX = xscale;
    eff.scaleY = yscale;
    eff.Draw(pos, patNow);
    return 0;
}

void ccEffPart0580::Create(ccStrPartGrp* grp, ccEffChunk* chunk, ccCoord* coord, ccEffPartParam0580* param)
{
    StrEffPartCreateScratch* s;
    int num;
    int i;
    ccEffPart0580* pt;
    float opa;
    if (coord && param) {
        s = (StrEffPartCreateScratch*)ccSpadAlloc(sizeof(StrEffPartCreateScratch));

        num = param->birthNum + StrRand(param->birthNum2);
        for (i = 0; i < num; i++) {
            pt = new ccEffPart0580;
            pt->next = grp->root.next;
            pt->back = &grp->root;
            grp->root.next->back = pt;
            grp->root.next = pt;

            coord->UpdateLWMatrix();

            ZeroVector(s->v0);
            sceVu0UnitMatrix(s->m0);
            opa = (3.1415927f * ((StrRandF(param->offsetPosA)) - 180.0f)) / 180.0f;
            sceVu0RotMatrixZ(s->m0, s->m0, opa);
            s->v0[0] = StrRandF(param->offsetPosR);
            sceVu0ApplyMatrix(s->v0, s->m0, s->v0);
            sceVu0AddVector(s->v0, s->v0, coord->lwMatrix[3]);
            s->v0[2] += param->offsetPosZ + StrRandF(param->offsetPosZ2);

            pt->eff.Init(chunk, 1);
            sceVu0CopyVector(pt->pos, s->v0);
            sceVu0CopyVector(pt->spd, param->spd);
            sceVu0CopyVector(pt->acl, param->acl);
            pt->xscale = param->xscale;
            pt->yscale = param->yscale;
            pt->xscaleSpd = param->xscaleSpd;
            pt->yscaleSpd = param->yscaleSpd;
            pt->tr = param->tr;
            pt->trSpd = param->trSpd;
            pt->patNow = rand() % 4;
            pt->patNum = chunk->patNum;
            pt->eff.color = param->color;
        }
        ccSys->spadAdrs = (upointer)s;
    }
}

static ccEffPartParam0580 p0580 = {
    { 0.0f, 0.0f, 12.0f, 0.0f }, { 0.0f, 0.0f, -0.01f, 0.0f }, 6.0f, 6.0f, 0.5f, 0.5f, 1.0f, -0.05f, 360.0f, 100.0f, 0.0f, 0.0f, 1, 1, 0x80606060
};
static ccEffPartParam0580 p0580_1 = {
    { 10.0f, 0.0f, 4.0f, 0.0f }, { 0.0f, 0.0f, -0.05f, 0.0f }, 2.0f, 2.0f, 0.1f, 0.1f, 1.0f, -0.05f, 360.0f, 70.0f, 0.0f, 0.0f, 3, 0, 0x80606060
};
static ccEffPartParam0580 p0580_2 = {
    { 0.0f, 0.0f, 25.0f, 0.0f }, { 0.0f, 0.0f, -0.01f, 0.0f }, 6.0f, 6.0f, 0.5f, 0.5f, 1.0f, -0.04f, 360.0f, 800.0f, 0.0f, -100.0f, 5, 0, 0x80606060
};
static ccEffPartParam0580 p0580_4 = {
    { 7.0f, -7.0f, 0.5f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, 2.0f, 1.0f, 0.1f, 0.1f, 1.0f, -0.01f, 360.0f, 300.0f, 0.0f, -100.0f, 20, 0, 0x40606060
};
static ccObjPartParam0580 p0580_3 = { 15.0f, -0.0f, 80.0f, 20.0f, -6.0f, 800.0f, 1.0f, 10.0f, 2.0f, 20.0f, { 12288, 8192, 1 } };
static ccPartParam0580 p0580_0 = { &p0580_2, &p0580_3 };

static const ccEventObjTbl eventObjTbl_0580[104] = {
    { 0, "EXT_t0", 2, &p0580_0 },
    { 500, "OBJ_pas_center01", 2, &p0580_0 },
    { 501, "OBJ_pas_center02", 2, &p0580_0 },
    { 502, "OBJ_pas_center03", 2, &p0580_0 },
    { 503, "OBJ_pas_center05", 2, &p0580_0 },
    { 504, "OBJ_pas_center04", 2, &p0580_0 },
    { 505, "OBJ_pas_center26", 2, &p0580_0 },
    { 506, "OBJ_pas_center06", 2, &p0580_0 },
    { 507, "OBJ_pas_center07", 2, &p0580_0 },
    { 508, "OBJ_pas_center08", 2, &p0580_0 },
    { 509, "OBJ_pas_center09", 2, &p0580_0 },
    { 510, "OBJ_pas_center10", 2, &p0580_0 },
    { 511, "OBJ_pas_center11", 2, &p0580_0 },
    { 512, "OBJ_pas_center12", 2, &p0580_0 },
    { 513, "OBJ_pas_center13", 2, &p0580_0 },
    { 514, "OBJ_pas_center14", 2, &p0580_0 },
    { 515, "OBJ_pas_center15", 2, &p0580_0 },
    { 516, "OBJ_pas_center26", 2, &p0580_0 },
    { 517, "OBJ_pas_center06", 2, &p0580_0 },
    { 518, "OBJ_pas_center07", 2, &p0580_0 },
    { 519, "OBJ_pas_center08", 2, &p0580_0 },
    { 520, "OBJ_pas_center09", 2, &p0580_0 },
    { 521, "OBJ_pas_center10", 2, &p0580_0 },
    { 522, "OBJ_pas_center11", 2, &p0580_0 },
    { 523, "OBJ_pas_center12", 2, &p0580_0 },
    { 524, "OBJ_pas_center13", 2, &p0580_0 },
    { 525, "OBJ_pas_center14", 2, &p0580_0 },
    { 526, "OBJ_pas_center15", 2, &p0580_0 },
    { 527, "OBJ_pas_center16", 2, &p0580_0 },
    { 528, "OBJ_pas_center17", 2, &p0580_0 },
    { 529, "OBJ_pas_center18", 2, &p0580_0 },
    { 530, "OBJ_pas_center19", 2, &p0580_0 },
    { 531, "OBJ_pas_center20", 2, &p0580_0 },
    { 532, "OBJ_pas_center21", 2, &p0580_0 },
    { 533, "OBJ_pas_center27", 2, &p0580_0 },
    { 534, "OBJ_pas_center22", 2, &p0580_0 },
    { 535, "OBJ_pas_center23", 2, &p0580_0 },
    { 536, "OBJ_pas_center24", 2, &p0580_0 },
    { 537, "OBJ_pas_center25", 2, &p0580_0 },
    { 538, "OBJ_pas_center28", 2, &p0580_0 },
    { 539, "OBJ_pas_center30", 2, &p0580_0 },
    { 540, "OBJ_pas_center31", 2, &p0580_0 },
    { 541, "OBJ_pas_center32", 2, &p0580_0 },
    { 542, "OBJ_pas_center34", 2, &p0580_0 },
    { 543, "OBJ_pas_center35", 2, &p0580_0 },
    { 544, "OBJ_pas_center36", 2, &p0580_0 },
    { 545, "OBJ_pas_center37", 2, &p0580_0 },
    { 546, "OBJ_pas_center38", 2, &p0580_0 },
    { 547, "OBJ_pas_center39", 2, &p0580_0 },
    { 548, "OBJ_pas_center40", 2, &p0580_0 },
    { 549, "OBJ_pas_center41", 2, &p0580_0 },
    { 550, "OBJ_pas_center42", 2, &p0580_0 },
    { 551, "OBJ_pas_center43", 2, &p0580_0 },
    { 552, "OBJ_pas_center44", 2, &p0580_0 },
    { 553, "OBJ_pas_center45", 2, &p0580_0 },
    { 554, "OBJ_pas_center46", 2, &p0580_0 },
    { 555, "OBJ_pas_center47", 2, &p0580_0 },
    { 556, "OBJ_pas_center48", 2, &p0580_0 },
    { 557, "OBJ_pas_center49", 2, &p0580_0 },
    { 558, "OBJ_pas_center50", 2, &p0580_0 },
    { 559, "OBJ_pas_center51", 2, &p0580_0 },
    { 560, "EXT_ex0b_l06b", 2, &p0580_0 },
    { 561, "OBJ_pas_center53", 2, &p0580_0 },
    { 562, "EXT_ex0b_l04", 2, &p0580_0 },
    { 563, "OBJ_pas_center34", 2, &p0580_0 },
    { 564, "OBJ_pas_center35", 2, &p0580_0 },
    { 565, "OBJ_pas_center36", 2, &p0580_0 },
    { 566, "OBJ_pas_center37", 2, &p0580_0 },
    { 567, "OBJ_pas_center38", 2, &p0580_0 },
    { 568, "OBJ_pas_center39", 2, &p0580_0 },
    { 569, "OBJ_pas_center40", 2, &p0580_0 },
    { 570, "OBJ_pas_center41", 2, &p0580_0 },
    { 571, "OBJ_pas_center42", 2, &p0580_0 },
    { 572, "OBJ_pas_center43", 2, &p0580_0 },
    { 573, "OBJ_pas_center44", 2, &p0580_0 },
    { 574, "OBJ_pas_center45", 2, &p0580_0 },
    { 575, "OBJ_pas_center46", 2, &p0580_0 },
    { 576, "OBJ_pas_center47", 2, &p0580_0 },
    { 577, "OBJ_pas_center48", 2, &p0580_0 },
    { 578, "OBJ_pas_center49", 2, &p0580_0 },
    { 579, "OBJ_pas_center50", 2, &p0580_0 },
    { 580, "OBJ_pas_center51", 2, &p0580_0 },
    { 581, "EXT_ex0b_l06b", 2, &p0580_0 },
    { 582, "OBJ_pas_center01", 0, &p0580 },
    { 583, "EXT_ex0b_l03", 2, &p0580_0 },
    { 584, "EXT_ex0b_l04", 0, &p0580 },
    { 585, "EXT_ex0b_l02", 0, &p0580 },
    { 586, "EXT_ex0b_l01", 0, &p0580 },
    { 587, "OBJ_pas_center34", 2, &p0580_0 },
    { 588, "OBJ_pas_center35", 2, &p0580_0 },
    { 589, "OBJ_pas_center36", 2, &p0580_0 },
    { 590, "OBJ_pas_center37", 2, &p0580_0 },
    { 591, "OBJ_pas_center38", 2, &p0580_0 },
    { 592, "OBJ_pas_center39", 2, &p0580_0 },
    { 593, "OBJ_pas_center40", 2, &p0580_0 },
    { 594, "OBJ_pas_center41", 2, &p0580_0 },
    { 595, "OBJ_pas_center42", 2, &p0580_0 },
    { 596, "OBJ_pas_center43", 2, &p0580_0 },
    { 597, "OBJ_pas_center44", 2, &p0580_0 },
    { 598, "OBJ_pas_center45", 2, &p0580_0 },
    { 599, "OBJ_pas_center46", 2, &p0580_0 },
    { 600, "OBJ_pas_center47", 2, &p0580_0 },
    { 601, "OBJ_eda_center01", 2, &p0580_0 },
    { 100000, 0, 0, 0 },
};

static const ccEventObjTbl eventObjTbl_0581[6] = {
    { 0, "EXT_t0", 2, &p0580_0 },   { 602, "EXT_t0", 0, &p0580_1 },       { 603, "EXT_t0", 0, &p0580_1 },
    { 604, "EXT_t0", 0, &p0580_1 }, { 607, "OBJ_marker01", 0, &p0580_4 }, { 100000, 0, 0, 0 },
};

static float str0581Fog[2] = { 30000.0f, 50000.0f };

static void Func_str0580(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);

    ccStream* ccse = GetSceneStream("str0580e");
    ccEffChunk* smeff = (ccEffChunk*)ccse->GetChunkAdrsF("EFF_x001", 0);
    ccObjChunk* rockChunk[4];
    {
        int i;
        ccChunkSearchResult res;

        ccse->GetChunkAdrs("OBJ_se1_6ro*", &res);
        if (res.entries.size() != 4) {
            ccHalt();
        }
        for (i = 0; i < std::ssize(rockChunk); i++) {
            rockChunk[i] = (ccObjChunk*)res.entries[i].adrs;
        }
    }

    ccs->defaultLayer->view->divZ = 2000.0f;

    ccEventObj* evobj = new ccEventObj(ccs, &eventObjTbl_0580[0]);

    ccStrPartGrp* part = new ccStrPartGrp;

    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccRasterNoizeSDM_sc* rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
            switch (f) {
            case 1500:
            case 1575:
            case 1630:
            case 1664:
            case 1682:
            case 1694:
            case 1706:
            case 1718:
            case 1730:
            case 1741:
                bs->Enable(1.0f, 0.0f, 0x4C808080);
                bs->oy = 0.16f;
                break;
            case 1565:
            case 1592:
            case 1640:
            case 1670:
            case 1685:
            case 1697:
            case 1709:
            case 1721:
            case 1733:
            case 1744:
                bs->flag = 2;
                break;
            }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            if (eventExNoteParam >= 500 && eventExNoteParam < 611) {
                if (evobj->SetObj(eventExNoteParam)) {
                    switch (evobj->tbl->type) {
                    case 0:

                        ccEffPart0580::Create(part, smeff, evobj->GetCoord(), (ccEffPartParam0580*)evobj->GetObjParam());
                        break;
                    case 1:

                        ccObjPartCreate0580::Create(part, rockChunk, evobj->GetCoord(), (ccObjPartParam0580*)evobj->GetObjParam());
                        break;
                    case 2:
                        ccEffPart0580::Create(part, smeff, evobj->GetCoord(), ((ccPartParam0580*)evobj->GetObjParam())->param0);
                        ccObjPartCreate0580::Create(part, rockChunk, evobj->GetCoord(), ((ccPartParam0580*)evobj->GetObjParam())->param1);
                        break;
                    }
                }
            }
            else {
                switch (eventExNoteParam) {
                case 999:
                    fd->Entry(30, 0xFFFFFF, 0x80FFFFFF);
                    break;
                default:
                    switch (eventExNoteParam % 10) {
                    case 1:
                        rn->Enable();
                        break;
                    case 2:
                        rn->flag = 0;
                        break;
                    case 3:
                        br->flag = 1;
                        break;
                    case 4:
                        br->flag = 0;
                        break;
                    case 5:
                        bs->Enable(1.0f, 0.0f, 0x4C808080);
                        bs->oy = 0.16f;
                        break;
                    case 6:
                        bs->flag = 0;
                        bs->execTime = 0;
                        bs->fadeTime = 0;
                        break;
                    case 7:
                        fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                        break;
                    case 8:
                        fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                        break;
                    }
                    break;
                }
            }
        }

        ccLayer::active = ccs->defaultLayer;
        part->Ctrl();

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    eventExTscb2 = tscb;

    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    ectrl->Ctrl();

    tscb->Breath(1);

    delete part;
    delete evobj;

    while (tscb->param[1] != 2) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    for (int i = 0; i < 3; i++) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0581(ccTscb* tscb)
{
    static const char* fogOffObj[4] = { "EXT_se1_6bac1", "EXT_se1_6clo1_1", "EXT_se1_6clo1_2", "" };
    ccStream* ccs;
    ccStream* ccse;
    ccEffChunk* smeff;
    ccEventObj* evobj;
    ccStrPartGrp* part;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    ccs = (ccStream*)GetParam(tscb, 0);
    SetEffLayerView(ccs);
    ccs->defaultLayer[0].view->divZ = 3000.0f;
    ccse = GetSceneStream("str0580e");
    smeff = (ccEffChunk*)ccse->GetChunkAdrsF("EFF_x001", 0);
    ccs->drawEnv->SetFog(30000.0f, 50000.0f, 0);
    DisableSceneFog(ccs, fogOffObj);
    evobj = new ccEventObj(ccs, &eventObjTbl_0581[0]);
    part = new ccStrPartGrp;
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (tscb->param[1] == 0 && (ccs->state & 0x40)) {
        ccs->drawEnv->SetFog(str0581Fog[0], str0581Fog[1], 0);
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
            switch (f) {
            case 1050:
                bs->Enable(1.005f, 0.0f, 0x58808080);
                break;
            case 1155:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 2:
                break;
            }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            if (eventExNoteParam >= 600 && eventExNoteParam < 611) {
                if (evobj->SetObj(eventExNoteParam)) {
                    switch (evobj->tbl->type) {
                    case 0:
                        ccEffPart0580::Create(part, smeff, evobj->GetCoord(), (ccEffPartParam0580*)evobj->GetObjParam());
                        break;
                    }
                }
            }
            else {
                switch (eventExNoteParam) {
                case 699:
                    EmitSceneTransfer(eventExNote, 17, strEffLayer);
                    break;
                case 900:
                    fd->Entry(45, 0x80FFFFFF, 0xFFFFFF);
                    break;
                case 901:
                case 902:
                case 903:
                case 904:
                    fd->Entry(5, 0x80FFFFFF, 0xFFFFFF);
                    break;
                case 899:
                    fd->Entry(30, 0, 0x80000000);
                    break;
                case 55:
                    sd->Enable();
                    bs->Enable(1.01f, 0.0f, 0x50808080);
                    bs->z = 1000.0f;
                    break;
                case 56:
                    sd->flag = 0;
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                case 65:
                    bs->Enable(1.005f, 0.0f, 0x40808080);
                    bs->FadeIn(15);
                    break;
                default:
                    switch (eventExNoteParam % 10) {
                    case 1:
                        rn->Enable();
                        break;
                    case 2:
                        rn->flag = 0;
                        break;
                    case 3:
                        br->flag = 1;
                        break;
                    case 4:
                        br->flag = 0;
                        break;
                    case 5:
                        bs->Enable(1.02f, 0.0f, 0x40808080);
                        break;
                    case 6:
                        bs->flag = 2;
                        break;
                    case 7:
                        fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                        break;
                    case 8:
                        fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                        break;
                    }
                    break;
                }
            }
        }

        ccLayer::active = ccs->defaultLayer;
        part->Ctrl();

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;
    tscb->Breath(1);
    delete part;
    delete evobj;
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0090(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);

    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    ccs->drawEnv->SetFog(200.0f, 7000.0f, 0x141E00);

    while (tscb->param[1] == 0 && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
            case 15:
                bs->Enable(1.001f, 0.0f, 0x6C808080);
                break;
            case 6:
            case 16:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot0301[1] = { { 0.0f, 30.0f, 180.0f, 0.0f } };
static void Func_str0301(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;

    while (tscb->param[1] == 0 && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 601:
                EmitSceneHit(eventExNote, hitRot0301[0], strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0350(ccTscb* tscb)
{
    static const char* fogOffObj[2] = { "OBJ_sfp7bac2", "" };
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer != 0) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;

    ccs->drawEnv->SetFog(1000.0f, 7500.0f, 0.0f, 85.0f, 0x144870);

    DisableSceneFog(ccs, fogOffObj);

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0305(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.001f, 0.0f, 0x40808080);
                bs->FadeIn(20);
                break;
            case 6:
                bs->flag = 2;
                break;
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0110(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    br = ectrl->br;
    ccs->drawEnv->SetFog(200.0f, 7000.0f, 0x141E00);

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.015f, 0.0f, 0x40808080);
                bs->execTime = 10;
                bs->FadeIn(15);
                break;

            case 15:
                bs->Enable(1.04f, 0.0f, 0x66808080);
                bs->execTime = 44;
                bs->FadeIn(32);
                break;

            case 16:
                bs->SetFlag(2);
                break;
            case 25:

                bs->Enable(1.02f, 0.0f, 0x40808080);
                break;

            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->SetFlag(0);
                    break;
                case 3:
                    ccs->drawEnv->SetFog(0.0f, 0.0f, 0.0f, 0.0f, 0);
                    br->SetFlag(1);
                    break;
                case 4:
                    br->SetFlag(0);
                    break;
                case 6:
                    bs->SetFlag(2);
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->SetFlag(0);
    bs->execTime = 0;
    bs->fadeTime = 0;

    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot0120a[3] = {
    { 0.0f, 30.0f, 180.0f, 0.0f },
    { 0.0f, 30.0f, 0.0f, 0.0f },
    { 0.0f, 30.0f, 180.0f, 0.0f },
};
static void Func_str0120(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    int hitRotCntA;
    int hitRotCntB;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    ccs = (ccStream*)GetParam(tscb, 0);
    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    hitRotCntA = 0;
    hitRotCntB = 0;
    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 999:
                fd->Entry(9, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 899:
                fd->Entry(1, 0x80000000, 0x80000000);
                break;
            case 800:
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 601:
            case 602:
            case 603:
                EmitSceneHit(eventExNote, hitRot0120a[hitRotCntA++], strEffLayer);
                break;
            case 610:
            case 611:
            case 612:
            case 613:
            case 614:
                // Retail uses table A for both
                EmitSceneHit(eventExNote, hitRot0120a[hitRotCntB++], strEffLayer);
                bs->Enable(1.02f, 0.0f, 0x60808080);
                bs->execTime = 2;
                bs->FadeIn(10);
                break;
            case 5:
                bs->Enable(1.04f, 0.0f, 0x66808080);
                bs->execTime = 24;
                bs->FadeIn(32);
                break;
            case 12:
                ccs->defaultLayer->view->divZ = 500.0f;
                rn->SetFlag(0);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->SetFlag(0);
                    break;
                case 3:
                    br->SetFlag(1);
                    break;
                case 4:
                    br->SetFlag(0);
                    break;
                case 5:
                    bs->Enable(1.03f, 0.0f, 0x30808080);
                    break;
                case 6:
                    bs->SetFlag(0);
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    bs->SetFlag(0);
    bs->execTime = 0;
    bs->fadeTime = 0;
    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0130(ccTscb* tscb)
{
    ccStream* ccs;
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccs = (ccStream*)GetParam(tscb, 0);
    view = ccs->defaultLayer[0].view;
    view->SetFrame(0.0f, 48.0f, strViewWidth, strViewHeight - 96.0f, strViewWidth / 2.0f, strViewHeight / 2.0f, 0.75f, 0.75f);

    ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();

        tscb->Breath(1);
    }
    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;

    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);
    tscb->Breath(1);

    delete ectrl;

    ccDeleteThread(tscb);
}

static void Func_str0610(ccTscb* tscb)
{
    static const char* fogObj0610[2] = { "OBJ_sfp7bac2", "" };
    ccStream* ccs = (ccStream*)tscb->GetParamValue(0);

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(1000.0f, 7500.0f, 0.0f, 85.0f, 0x144870);
    DisableSceneFog(ccs, fogObj0610);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 510:
                EmitSceneTransfer(eventExNote, 17, strEffLayer);
                break;
            case 5:
                bs->Enable(1.01f, 0.0f, 0x40808080);
                bs->FadeIn(10);
                break;
            case 6:
                bs->flag = 2;
                break;
            case 899:
                fd->Entry(30, 0, 0x80000000);
                break;
            case 800:
                fd->Entry(20, 0x80000000, 0);
                break;
            case 889:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

// str0710's closing lines, then their parody-mode versions
extern const char str0710ClosingLine1[];
extern const char str0710ClosingLine2[];
extern const char str0710ClosingParody1[];
extern const char str0710ClosingParody2[];
extern const ccEventObjTbl evObjTbl0710[6];
const char str0710ClosingLine1[] = "We had come so far,\nbut we knew so little...";
const char str0710ClosingLine2[] = "And now, the true battle is\nabout to begin...";
const char str0710ClosingParody1[] =
    "\x82\xA8\x82\xEA\x82\xBD\x82\xBF\x82\xCD\x81\x41\x89\xBD\x82\xE0\x82\xED\x82\xA9\x82\xC1\x82\xBF\x82\xE1\x82\xA2\x82\xC8\x82\xA9\x82\xC1\x82\xBD\x81\x42";
const char str0710ClosingParody2[] = "\x82\xDC\x82\x9F\x81\x41\x82\xBB\x82\xA4\x82\xA2\x82\xA4\x82\xB1\x82\xC6\x81\x63\x81\x63";

// The same objects as str0581
const ccEventObjTbl evObjTbl0710[6] = {
    { 0, "EXT_t0", 2, &p0580_0 },   { 602, "EXT_t0", 0, &p0580_1 },       { 603, "EXT_t0", 0, &p0580_1 },
    { 604, "EXT_t0", 0, &p0580_1 }, { 607, "OBJ_marker01", 0, &p0580_4 }, { 100000, 0, 0, 0 },
};

static void Func_str0710(ccTscb* tscb)
{
    ccStream* ccs;
    ccStream* ccse;
    ccEffChunk* smeff;
    ccEventObj* evobj;
    ccStrPartGrp* part;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccBufferShade_sc* sd;
    ccStrMsg* msg;
    ccStrMsg* msg1;
    ccLayer* msgLayer;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    ccs = (ccStream*)GetParam(tscb, 0);
    ccs->defaultLayer[0].view->divZ = 3000.0f;
    ccse = GetSceneStream("str0710e");
    smeff = (ccEffChunk*)ccse->GetChunkAdrsF("EFF_x001", 0);
    evobj = new ccEventObj(ccs, &evObjTbl0710[0]);
    part = new ccStrPartGrp;
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    sd = ectrl->sd;
    msg = new ccStrMsg;
    msg1 = new ccStrMsg;
    msgLayer = new ccLayer(1000, sysLayer.view);
    msg->SetLayer(msgLayer);
    msg->SetAlpha(0.0f);
    msg->SetColor(2);
    msg1->SetLayer(msgLayer);
    msg1->SetAlpha(0.0f);
    msg1->SetColor(2);
    fd->Entry(1, 0x80000000, 0x80000000);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (tscb->param[1] == 0 && (ccs->state & 0x40)) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1050:
            bs->Enable(1.005f, 0.0f, 0x58808080);
            break;
        case 1155:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            [[fallthrough]];
        case 465:
            sd->flag = 0;
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            if (eventExNoteParam >= 602 && eventExNoteParam < 611) {
                if (evobj->SetObj(eventExNoteParam)) {
                    switch (evobj->tbl->type) {
                    case 0:
                        ccEffPart0580::Create(part, smeff, evobj->GetCoord(), (ccEffPartParam0580*)evobj->GetObjParam());
                        break;
                    }
                }
            }
            else {
                switch (eventExNoteParam) {
                case 55:
                    sd->EnableDepth(2, 7, 250.0f, 1.0f, 64);
                    bs->Enable(1.01f, 0.0f, 0x50808080);
                    bs->z = 1000.0f;
                    break;
                case 56:
                    sd->flag = 0;
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                case 65:
                    bs->Enable(1.005f, 0.0f, 0x40808080);
                    bs->FadeIn(15);
                    break;
                case 800:
                    fd->Entry(30, 0x80000000, 0);
                    break;
                case 999:
                    fd->Entry(1, 0x80000000, 0x80000000);
                    break;
                case 900:
                    fd->Entry(16, 0x80FFFFFF, 0xFFFFFF);
                    break;
                case 901:
                case 902:
                case 903:
                case 904:
                    fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                    break;
                case 600:
                    fd->Entry(20, 0, 0x40000000);
                    break;
                case 601:
                    fd->Entry(20, 0x40000000, 0x80000000);
                    break;
                case 700:
                    do {
                        msg->SetMes(saveData->parodyFlag == 0 ? (char*)str0710ClosingLine1 : (char*)str0710ClosingParody1);
                    } while (0);
                    msg->CenterX(256);
                    msg->CenterY(175);
                    msg->FadeIn();
                    break;
                case 709:
                    msg->FadeOut();
                    break;
                case 710:
                    do {
                        msg1->SetMes(saveData->parodyFlag == 0 ? (char*)str0710ClosingLine2 : (char*)str0710ClosingParody2);
                    } while (0);
                    msg1->CenterX(256);
                    msg1->CenterY(175);
                    msg1->FadeIn();
                    break;
                case 719:
                    msg1->FadeOut();
                    break;
                default:
                    switch (eventExNoteParam % 10) {
                    case 1:
                        rn->Enable();
                        break;
                    case 2:
                        rn->flag = 0;
                        break;
                    case 3:
                        br->flag = 1;
                        break;
                    case 4:
                        br->flag = 0;
                        break;
                    case 5:
                        bs->Enable(1.02f, 0.0f, 0x40808080);
                        break;
                    case 6:
                        bs->flag = 2;
                        break;
                    case 7:
                        fd->Entry(1, 0xFFFFFF, 0x80FFFFFF);
                        break;
                    case 8:
                        fd->Entry(1, 0x80FFFFFF, 0xFFFFFF);
                        break;
                    }
                    break;
                }
            }
        }

        ccLayer::active = ccs->defaultLayer;
        part->Ctrl();
        msg->Fade();
        msg->Disp();
        msg1->Fade();
        msg1->Disp();
        ectrl->Ctrl();

        tscb->Breath(1);
    }

    bs->flag = 0;
    bs->execTime = 0;
    bs->fadeTime = 0;
    tscb->Breath(1);
    delete msg;
    delete msg1;
    delete msgLayer;
    delete part;
    delete evobj;
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0770(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferShade_sc* sd = ectrl->sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs->drawEnv->SetFog(0.0f, 4000.0f, 0.0f, 50.0f, 0x8C5000);
    sd->EnableDepth(2, 8, 310.0f, 2.0f, 64);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0780(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferShade_sc* sd = ectrl->sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs->drawEnv->SetFog(0.0f, 4000.0f, 0.0f, 50.0f, 0x8C5000);
    sd->EnableDepth(2, 8, 1000.0f, 3.0f, 64);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 287:
        case 2540:
            sd->EnableDepth(2, 8, 310.0f, 2.0f, 64);
            break;
        case 2469:
            sd->EnableDepth(2, 8, 800.0f, 2.0f, 64);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0820(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    fd->Entry(1, 0x80FFFFFF, 0x80FFFFFF);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 510:
                EmitSceneTransfer(eventExNote, 15, strEffLayer);
                break;
            case 900:
                fd->Entry(20, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 5:
                fd->Entry(10, 0x80C0C0C0, 0xC0C0C0);
                bs->Enable(1.01f, 0.0f, 0x34808080);
                break;
            case 15:
            case 25:
                bs->Enable(1.01f, 0.0f, 0x50808080);
                bs->FadeIn(20);
                break;
            case 6:
            case 16:
            case 26:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0821(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    fd->Entry(1, 0x80FFFFFF, 0x80FFFFFF);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (FrameNow(ccs)) {
            case 2:
                fd->Entry(20, 0x80FFFFFF, 0xFFFFFF);
                break;
            }

            switch (eventExNoteParam) {
            case 501:
                EmitSceneTransfer(eventExNote, 17, strEffLayer);
                break;
            case 502:
                EmitSceneTransfer(eventExNote, 15, strEffLayer);
                break;
            case 900:
                fd->Entry(20, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot0880[4] = {
    { 0.0f, 30.0f, 180.0f, 0.0f },
    { 0.0f, 30.0f, 0.0f, 0.0f },
    { 0.0f, 30.0f, 180.0f, 0.0f },
    { 0.0f, 30.0f, 0.0f, 0.0f },
};
static void Func_str0880(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    int hitRotCnt;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    br = ectrl->br;
    ccs->drawEnv->SetFog(0.0f, 4000.0f, 0.0f, 60.0f, 0x78145A);
    hitRotCnt = 0;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 601:
            case 602:
            case 603:
            case 604:
                EmitSceneHit(eventExNote, hitRot0880[hitRotCnt++], strEffLayer);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str0932(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    ccs->drawEnv->SetFog(200.0f, 4000.0f, 0.0f, 60.0f, 0x19140A);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1700:
            ccs->drawEnv->SetFog(0.0f, 0.0f, 0.0f, 0.0f, 0);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.02f, 0.0f, 0x48808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        // ectrl->Ctrl() written out
        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str1040(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferShade_sc* sd = ectrl->sd;
    ccStrMsgEasy* msg = new ccStrMsgEasy(0);
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 621:
        case 1586:
        case 2106:
        case 2961:
        case 3411:
        case 4416:
            sd->flag = 0;
            break;
        case 340:
            sd->EnableDepth(2, 8, 310.0f, 2.0f, 0);
            sd->FadeAlpha(96, 20);
            break;
        case 1331:
            sd->EnableDepth(2, 8, 1000.0f, 1.6f, 64);
            break;
        case 1676:
            sd->EnableDepth(2, 8, 150.0f, 2.0f, 80);
            break;
        case 1752:
            sd->EnableDepth(2, 8, 1000.0f, 1.6f, 64);
            break;
        case 2400:
            sd->EnableDepth(2, 8, 335.0f, 2.0f, 80);
            break;
        case 2566:
            sd->EnableDepth(2, 8, 750.0f, 2.0f, 80);
            break;
        case 3170:
            sd->EnableDepth(2, 8, 1500.0f, 2.0f, 64);
            break;
        case 4146:
            sd->EnableDepth(2, 8, 1500.0f, 1.0f, 80);
            break;
        case 4306:
        case 4725:
            sd->EnableDepth(2, 8, 1500.0f, 1.0f, 80);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 700:
                msg->SetMes(saveData->parodyFlag == 0 ? &strMsg_31D010[16] : &strMsg_31D170[16], 20);
                break;
            case 710:
                msg->SetMes(saveData->parodyFlag == 0 ? &strMsg_31D010[17] : &strMsg_31D170[17], 20);
                break;
            case 720:
                msg->SetMes(saveData->parodyFlag == 0 ? &strMsg_31D010[18] : &strMsg_31D170[18], 20);
                break;
            case 730:
                msg->SetMes(saveData->parodyFlag == 0 ? &strMsg_31D010[19] : &strMsg_31D170[19], 20);
                break;
            case 709:
            case 719:
            case 729:
            case 739:
                msg->Next();
                break;
            case 809:
                fd->Entry(20, 0, 0x80000000);
                break;
            case 800:
                fd->Entry(20, 0x80000000, 0);
                break;
            case 819:
                fd->Entry(20, 0, 0x40000000);
                break;
            case 801:
                fd->Entry(20, 0x40000000, 0);
                break;
            case 829:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        msg->Disp();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete msg;
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str1041(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    fd->Entry(1, 0x80000000, 0x80000000);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 2:
            fd->Entry(30, 0x80000000, 0);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 800:
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    bs->Enable(1.02f, 0.0f, 0x40808080);
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.015f, 0.0f, 0x48808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        // ectrl->Ctrl() written out
        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str1050(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 7:
                EmitSceneTransfer(eventExNote, 6, strEffLayer);
                break;
            case 9:
                EmitSceneTransfer(eventExNote, 17, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 1:
                    rn->Enable();
                    break;
                case 2:
                    rn->flag = 0;
                    break;
                case 3:
                    br->flag = 1;
                    break;
                case 4:
                    br->flag = 0;
                    break;
                case 5:
                    bs->Enable(1.01f, 0.0f, 0x48808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

class ccObjPartParam1070 {
public:
    /* 0x00 */ float radius;
    /* 0x04 */ float radius2;
    /* 0x08 */ float ang;
    /* 0x0C */ float ang2;
    /* 0x10 */ float angSpd;
    /* 0x14 */ float angSpd2;
    /* 0x18 */ float zpos;
    /* 0x1C */ float zpos2;
    /* 0x20 */ float zspd;
    /* 0x24 */ float zspd2;
    /* 0x28 */ float yrot;
    /* 0x2C */ float yrot2;
    /* 0x30 */ float zrot;
    /* 0x34 */ float zrot2;
    /* 0x38 */ ccPartCreateParam create;
}; /* size 0x44 */

// A part circling the stream origin at radius, angle ang turning by angSpd
class ccObjPart1070 : public ccStrPart {
public:
    /* 0x10 */ ccObj obj;
    /* 0xC0 */ sceVu0FVECTOR pos;
    /* 0xD0 */ sceVu0FVECTOR spd;
    /* 0xE0 */ sceVu0FVECTOR rot;
    /* 0xF0 */ sceVu0FVECTOR rotspd;
    /* 0x100 */ sceVu0FVECTOR scale;
    /* 0x110 */ float ang;
    /* 0x114 */ float angSpd;
    /* 0x118 */ float radius;

    virtual ~ccObjPart1070()
    {
    }

    virtual int Ctrl();
}; /* size 0x120 */

class ccObjPartCreate1070 : public ccPartCreate {
public:
    /* 0x30 */ ccStrPartGrp* grp;
    /* 0x34 */ ccObjChunk** chunk;
    /* 0x38 */ ccCoord* coord;
    /* 0x3C */ ccObjPartParam1070* param;
    /* 0x40 */ ccObj* obj;

    static void Create(ccStrPartGrp* grp, ccObjChunk** chunk, ccCoord* coord, ccObjPartParam1070* param)
    {
        ccObjPartCreate1070* pt;

        pt = new ccObjPartCreate1070;
        pt->grp = grp;
        pt->chunk = chunk;
        pt->coord = coord;
        pt->param = param;
        pt->Link(&grp->createrRoot);
        pt->time = 0;
        pt->birthCnt1 = 0;
        pt->birthCnt2 = 0;
        pt->birthNum1 = param->create.birthNum1;
        pt->birthNum2 = param->create.birthNum2;
        pt->timeEnd = param->create.timeEnd;
    }

    virtual ~ccObjPartCreate1070()
    {
    }

    virtual int Ctrl();
}; /* size 0x44 */

class ccPartScale1070 {
public:
    /* 0x00 */ int no;
    /* 0x04 */ float scale;
}; /* size 0x8 */

int ccObjPart1070::Ctrl()
{
    sceVu0FVECTOR v;
    float dt = PC_DtScale();

    ccRotate(ang, angSpd * dt);
    v[0] = radius * sinf(ang);
    v[1] = radius * cosf(ang);
    v[2] = v[3] = 0.0f;
    PcAddScaledVector(pos, spd, dt);
    ccRotate(rot[1], rotspd[1] * dt);
    ccRotate(rot[2], rotspd[2] * dt);
    sceVu0AddVector(v, v, pos);
    obj.SetMatrix_PosRotXYZScale(v, rot, scale);
    if (pos[2] > 200.0f && !obj.CheckBoundingBox()) {
        return 1;
    }

    obj.Draw(1.0f);
    return 0;
}

// Object number and scale of each part
static const ccPartScale1070 partScaleTbl1070[10] = {
    { 4, 1.5f }, { 5, 0.8f }, { 4, 1.2f }, { 2, 0.6f }, { 4, 0.9f }, { 4, 0.6f }, { 1, 0.4f }, { 0, 0.2f }, { 2, 1.0f }, { 1, 0.7f },
};

int ccObjPartCreate1070::Ctrl()
{
    int i;
    int num;
    StrObjPartCreateScratch* s;
    ccObjPart1070* op;
    float a;
    int rnum;

    if (!PC_IsFixedTick()) {
        return 0;
    }

    if (param) {
        num = Birth();
        for (i = 0; i < num; i++) {
            s = (StrObjPartCreateScratch*)ccSpadAlloc(sizeof(StrObjPartCreateScratch));
            op = new ccObjPart1070;
            op->Link(&grp->root);
            op->radius = param->radius + StrRandF(param->radius2);
            a = param->ang + StrRandF(param->ang2) - 180.0f;
            if (a > 180.0f) {
                a -= 360.0f;
            }
            a *= 0.017453292f;
            op->ang = a;
            op->angSpd = (3.1415927f * (param->angSpd + StrRandF(param->angSpd2))) / 180.0f;
            ClearVector(s->v0);
            s->v0[2] = param->zpos + StrRandF(param->zpos2);
            sceVu0CopyVector(op->pos, s->v0);
            ZeroVector(s->v0);
            s->v0[2] = param->zspd + StrRandF(param->zspd2);
            sceVu0CopyVector(op->spd, s->v0);

            ZeroVector(s->v0);
            ZeroVector(s->v1);
            s->v0[0] = (3.1415927f * (-180.0f + StrRandF(360.0f))) / 180.0f;
            s->v0[1] = (3.1415927f * (-180.0f + StrRandF(360.0f))) / 180.0f;
            s->v1[0] = (3.1415927f * (param->yrot + StrRandF(param->yrot2))) / 180.0f;
            s->v1[1] = (3.1415927f * (param->zrot + StrRandF(param->zrot2))) / 180.0f;
            sceVu0CopyVector(op->rot, s->v0);
            sceVu0CopyVector(op->rotspd, s->v1);

            rnum = StrRand(10);
            s->v0[0] = s->v0[1] = s->v0[2] = partScaleTbl1070[rnum].scale;
            sceVu0CopyVector(op->scale, s->v0);
            op->obj.Init(chunk[partScaleTbl1070[rnum].no], 0, 0);
            ccSys->spadAdrs = (upointer)s;
        }
    }
    time++;
    return time < timeEnd ? 0 : 1;
}

static ccObjPartParam1070 p1070 = { 2900.0f, 1000.0f, -15.0f, 10.0f, 0.0f, 0.0f, 0.0f, 500.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 65536, 0, 1 } };
static ccObjPartParam1070 p1070_1 = { 2900.0f, 1000.0f, -15.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 2048, 0, 300 } };
static ccObjPartParam1070 p1070_2 = { 4000.0f, 2200.0f, 20.0f, 10.0f, 0.0f, 0.0f, 0.0f, 500.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 65536, 0, 1 } };
static ccObjPartParam1070 p1070_3 = { 4000.0f, 2200.0f, 20.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 2048, 0, 200 } };
static ccObjPartParam1070 p1070_4 = { 3000.0f, 2000.0f, 150.0f, 120.0f, 0.0f, 1.0f, 1000.0f, 2000.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 65536, 0, 1 } };
static ccObjPartParam1070 p1070_5 = { 3000.0f, 2000.0f, 120.0f, 120.0f, 0.0f, 1.0f, 500.0f, 1000.0f, 20.0f, 50.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 3072, 0, 200 } };
static ccObjPartParam1070 p1070_6 = { 1000.0f, 4000.0f, 15.0f, 200.0f, 0.0f, 1.0f, 0.0f, 3000.0f, 10.0f, 30.0f, 1.0f, 5.0f, 2.0f, 10.0f, { 262144, 0, 1 } };

static void Func_str1070(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccRasterNoizeSDM_sc* rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
    ccBufferShade_sc* sd = ectrl->sd;
    ccObjChunk* chunk[8];
    ccStream* partStream = GetSceneStream("str1070e");
    const char* objName[6] = { "OBJ_xpart00", "OBJ_xpart01", "OBJ_xpart02", "OBJ_xpart03", "OBJ_xpart04", "OBJ_xpart05" };
    ccStrPartGrp* grp;
    int i;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    for (i = 0; i < 6; i++) {
        chunk[i] = (ccObjChunk*)partStream->GetChunkAdrsF(objName[i], 0);
    }

    grp = new ccStrPartGrp;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1] && (ccs->state & 0x40)) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 260:
            grp->Clear();
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070);
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_1);
            break;
        case 261:
            sd->EnableDepth(2, 7, 500.0f, 2.0f, 64);
            break;
        case 411:
            grp->Clear();
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_2);
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_3);
            break;
        case 505:
            sd->EnableDepth(1, 7, 3100.0f, 1.0f, 80);
            grp->Clear();
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_4);
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_5);
            break;
        case 636:
            sd->EnableDepth(2, 8, 2500.0f, 2.0f, 64);
            grp->Clear();
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_4);
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_5);
            break;
        case 781:
            sd->EnableDepth(2, 8, 8500.0f, 1.3f, 80);
            grp->Clear();
            ccObjPartCreate1070::Create(grp, chunk, 0, &p1070_6);
            break;
        case 932:
            sd->flag = 0;
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 3:
                br->flag = 1;
                break;
            case 4:
                br->flag = 0;
                break;
            case 5:
            case 15:
            case 25:
                bs->Enable(1.01f, 0.0f, 0x40808080);
                bs->FadeIn(10);
                break;
            case 6:
            case 16:
            case 26:
                bs->flag = 2;
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ccLayer::active = ccs->defaultLayer;
        grp->Ctrl();
        // ectrl->Ctrl() written out; CtrlRn stays
        ectrl->Ctrl();

        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete grp;
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str1090(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 501:
                EmitSceneTransfer(eventExNote, 15, strEffLayer);
                break;
            case 900:
            case 910:
            case 920:
            case 930:
            case 940:
            case 950:
                fd->Entry(6, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 809:
            case 819:
            case 829:
            case 839:
            case 849:
            case 859:
                fd->Entry(40, 0, 0x60000000);
                break;
            case 869:
                fd->Entry(1, 0, 0x80000000);
                break;
            default:
                switch (eventExNoteParam % 10) {
                case 5:
                    bs->Enable(1.01f, 0.0f, 0x30808080);
                    break;
                case 6:
                    bs->flag = 0;
                    bs->execTime = 0;
                    bs->fadeTime = 0;
                    break;
                }
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str9204(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    view = ccs->defaultLayer->view;
    {
        float h = strViewHeight;
        float w = strViewWidth;
        float h2 = h - 60.0f;
        float sy = h2 / h;
        SetWideFrame(view, w, h, h2, sy);
    }
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    br = ectrl->br;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 3:
                br->flag = 1;
                break;
            case 4:
                br->flag = 0;
                break;
            case 5:
                bs->Enable(1.01f, 0.0f, 0x58808080);
                bs->FadeIn(60);
                break;
            case 6:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);
    delete ectrl;
    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot3010[2] = { { 0.0f, 30.0f, 180.0f, 0.0f }, { 0.0f, 30.0f, 0.0f, 0.0f } };
static void Func_str3010(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    int hitRotCnt;
    int pulse;
    float ang;
    int alpha;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    hitRotCnt = 0;
    pulse = 0;
    ang = 0.0f;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 600:
            case 601:
                EmitSceneHit(eventExNote, hitRot3010[hitRotCnt++], strEffLayer);
                break;
            case 809:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            case 5:
                pulse = 1;
                break;
            case 6:
                pulse = 0;
                bs->FadeIn(60);
                bs->flag = 2;
                break;
            }
        }

        // The reflection pulses with a sine of ang
        if (pulse) {
            ccRotate(ang, 0.06981317f * PC_DtScale());
            alpha = (int)(16.0f * sinf(ang)) + 96;
            bs->Enable(1.005f, 0.0f, (alpha << 24) + 0x808080);
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1195(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.0f, 0.0f, 0x30808080);
                bs->FadeIn(50);
                break;
            case 6:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1200(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccStrMsgEasy* msg;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(3000.0f, 15000.0f, 0.0f, 85.0f, 0x14140C);
    DisableSceneFog(ccs, fogOffTown3a);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    msg = new ccStrMsgEasy(saveData->parodyFlag == 0 ? strMsg_31D760 : strMsg_31DBA0);
    fd->Entry(1, 0, 0x40000000);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 700:
            case 710:
            case 720:
                msg->SetMes((char*)0, 20);
                break;
            case 709:
            case 719:
            case 729:
                msg->Next();
                break;
            case 900:
            case 910:
            case 920:
            case 930:
            case 940:
            case 950:
                fd->Entry(6, 0x80FFFFFF, 0x40000000);
                break;
            case 809:
            case 819:
            case 829:
            case 839:
            case 849:
            case 859:
            case 869:
                fd->Entry(40, 0x40000000, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        msg->Disp();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete msg;
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1210(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(3000.0f, 15000.0f, 0.0f, 85.0f, 0x14140C);
    DisableSceneFog(ccs, fogOffTown3a);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.01f, 0.0f, 0x60808080);
                break;
            case 6:
                bs->flag = 2;
                break;
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 501:
                EmitSceneTransfer(eventExNote, 1, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1250(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(3000.0f, 15000.0f, 0.0f, 85.0f, 0x14140C);
    DisableSceneFog(ccs, fogOffTown3a);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 15, strEffLayer);
                break;
            case 501:
                EmitSceneTransfer(eventExNote, 15, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot1270[4] = {
    { 0.0f, 30.0f, 180.0f, 0.0f },
    { 0.0f, 30.0f, 0.0f, 0.0f },
    { 0.0f, 30.0f, 180.0f, 0.0f },
    { 0.0f, 90.0f, 180.0f, 0.0f },
};
void Func_str1270(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    int hitRotCnt;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs->drawEnv->SetFog(200.0f, 4000.0f, 0.0f, 80.0f, 0x1E0A00);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    hitRotCnt = 0;
    sd->EnableDepth(2, 8, 1000.0f, 2.0f, 64);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 600:
            case 601:
            case 602:
            case 610:
                EmitSceneHit(eventExNote, hitRot1270[hitRotCnt++], strEffLayer);
                break;
            case 5:
            case 15:
            case 25:
                bs->Enable(1.0f, 0.0f, 0x40808080);
                break;
            case 26:
                bs->FadeIn(20);
                [[fallthrough]];
            case 6:
            case 16:
                bs->flag = 2;
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1280(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferShade_sc* sd;

    ccs->drawEnv->SetFog(200.0f, 4000.0f, 0.0f, 80.0f, 0x1E0A00);
    ectrl = new ccStrEffectCtrl(ccs);
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 730.0f, 2.5f, 64);
    while (!tscb->param[1]) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1310(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(1, 8, 400.0f, 1.0f, 64);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 91:
        case 1320:
        case 3825:
        case 4820:
            sd->EnableDepth(2, 8, 800.0f, 1.0f, 64);
            break;
        case 987:
            sd->EnableDepth(2, 8, 1200.0f, 1.0f, 64);
            break;
        case 3269:
            sd->flag = 0;
            break;
        case 4726:
        case 3494:
            sd->EnableDepth(1, 8, 800.0f, 1.0f, 64);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1420(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(1, 8, 2000.0f, 1.0f, 64);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            case 909:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1430(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccStrMsgEasy* msg;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    GetSceneStream("str1430e");
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    msg = new ccStrMsgEasy(saveData->parodyFlag == 0 ? strMsg_211240 : strMsg_2112A0);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
            case 501:
            case 502:
            case 503:
                break;
            case 700:
            case 710:
            case 720:
            case 730:
                msg->SetMes((char*)0, 20);
                break;
            case 709:
            case 719:
            case 729:
            case 739:
                msg->Next();
                break;
            case 909:
            case 919:
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 809:
                fd->Entry(20, 0, 0x40000000);
                break;
            case 801:
                fd->Entry(20, 0x40000000, 0);
                break;
            case 5:
            case 15:
                bs->Enable(1.01f, 0.0f, 0x40808080);
                break;
            case 6:
            case 16:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();
        msg->Disp();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete msg;
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1460(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(1500.0f, 10000.0f, 0.0f, 30.0f, 0xC8F0FB);
    DisableSceneFog(ccs, fogOffTown4a);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 510:
                EmitSceneTransfer(eventExNote, 1, strEffLayer);
                break;
            case 520:
                EmitSceneTransfer(eventExNote, 10, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            case 900:
                fd->Entry(15, 0x80FFFFFF, 0xFFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1492(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 700.0f, 2.6f, 0x40);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1545:
            sd->flag = 0;
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            case 5:
                bs->Enable(1.001f, 0.0f, 0x50808080);
                bs->FadeIn(0x808080);
                break;
            case 15:
                bs->Enable(1.015f, 0.0f, 0x3C808080);
                break;
            case 6:
            case 16:
                bs->flag = 2;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1500(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(150.0f, 4000.0f, 0.0f, 80.0f, 0x1E1E1E);
    DisableSceneFog(ccs, fogOffNetSlum);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 400.0f, 1.0f, 0x50);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 200:
            sd->EnableDepth(2, 8, 8, 750.0f, 1.5f, 0x50);
            break;
        case 900:
            sd->EnableDepth(2, 8, 8, 800.0f, 1.1f, 0x50);
            break;
        case 1240:
            sd->EnableDepth(2, 8, 8, 600.0f, 1.0f, 0x40);
            break;
        case 2125:
            sd->EnableDepth(2, 8, 8, 750.0f, 1.0f, 0x40);
            break;
        case 3140:
            sd->EnableDepth(2, 8, 8, 300.0f, 1.0f, 0x40);
            break;
        case 3500:
            sd->EnableDepth(2, 8, 8, 500.0f, 1.0f, 0x40);
            break;
        case 3620:
            sd->EnableDepth(2, 8, 8, 500.0f, 1.6f, 0x40);
            break;
        case 3950:
            sd->EnableDepth(2, 8, 8, 200.0f, 1.0f, 0x40);
            break;
        case 3965:
            sd->EnableDepth(2, 8, 8, 500.0f, 1.0f, 0x40);
            break;
        case 4125:
            sd->flag = 0;
            break;
        case 4375:
            sd->EnableDepth(2, 8, 8, 880.0f, 1.0f, 0x40);
            break;
        case 4865:
            sd->EnableDepth(2, 8, 8, 500.0f, 1.5f, 0x40);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
            case 510:
                EmitSceneTransfer(eventExNote, 17, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1610(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 800:
                fd->Entry(10, 0x80000000, 0);
                break;
            case 900:
                fd->Entry(10, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 999:
                ectrl->fd->Entry(15, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 910:
                ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
                fd->Entry(15, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 819:
                fd->Entry(20, 0, 0x80000000);
                break;
            case 32:
                ccs->drawEnv->SetFog(0.0f, 0.0f, 0.0f, 0.0f, 0);
                [[fallthrough]];
            default:
                Func_str9001sub(eventExNoteParam, ectrl, ccs);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1620(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
                EmitSceneTransfer(eventExNote, 17, strEffLayer);
                break;
            case 5:
                bs->Enable(1.015f, 0.0f, 0x70808080);
                bs->FadeIn(60);
                break;
            case 6:
                bs->flag = 2;
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str9504(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer[0].view;
    }
    ccView* view = ccs->defaultLayer[0].view;
    {
        float h = strViewHeight;
        float w = strViewWidth;
        float h2 = h - 60.0f;
        float sy = h2 / h;
        SetWideFrame(view, w, h, h2, sy);
    }
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ectrl->bsn = new BossSkillName(&bossSkillNameTbl[5]);
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam))) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.01f, 0.0f, 0x48808080);
                break;
            case 6:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }
        ectrl->Ctrl();
        tscb->Breath(1);
    }
    tscb->Breath(1);
    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1800(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccStrMsgEasy* msg;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    msg = new ccStrMsgEasy(saveData->parodyFlag == 0 ? &strMsg_2112D0[2] : &strMsg_211A70[2]);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 700:
                msg->SetMes((char*)0, 20);
                break;
            case 709:
                msg->Next();
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        msg->Disp();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete msg;
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1930(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 151:
            sd->EnableDepth(3, 8, 8, 600.0f, 1.6f, 0x40);
            break;
        case 1274:
            bs->Enable(1.0f, 0.0f, 0x40808080);
            break;
        case 1291:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            break;
        case 1347:
            bs->Enable(1.01f, 0.0f, 0x50808080);
            break;
        case 1400:
            sd->EnableDepth(2, 8, 8, 1000.0f, 1.0f, 0x40);
            break;
        case 1420:
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        case 1553:
            sd->flag = 0;
            bs->Enable(1.005f, 0.0f, 0x50808080);
            break;
        case 1925:
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 5:
                bs->Enable(1.02f, 0.0f, 0x50808080);
                break;
            case 6:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1931(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 37:
            sd->EnableDepth(1, 7, 7, 750.0f, 1.0f, 0x40);
            break;
        case 92:
            sd->EnableDepth(1, 7, 7, 1000.0f, 1.0f, 0x40);
            bs->Enable(1.01f, 0.0f, 0x60808080);
            bs->FadeIn(30, 0x38);
            bs->flag = 2;
            break;
        case 231:
            bs->FadeIn(30);
            bs->flag = 2;
            break;
        case 339:
            sd->EnableDepth(1, 7, 7, 550.0f, 1.5f, 0x40);
            bs->Enable(1.0f, 0.0f, 0x38808080);
            break;
        case 414:
            sd->EnableDepth(1, 7, 7, 1000.0f, 1.0f, 0x40);
            break;
        case 548:
            sd->EnableDepth(2, 7, 7, 1000.0f, 1.0f, 0x40);
            bs->flag = 2;
            break;
        case 722:
            sd->EnableDepth(2, 7, 7, 700.0f, 1.3f, 0x40);
            bs->flag = 2;
            break;
        case 800:
            sd->FadeAlpha(0, 30);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 11:
                rn->Enable();
                break;
            case 12:
                rn->flag = 0;
                break;
            case 15:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;
            case 16:
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1940(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 500:
            case 501:
                EmitSceneTransfer(eventExNote, 10, strEffLayer);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str1980(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 60:
            bs->Enable(1.01f, 0.0f, 0x70808080);
            bs->execTime = 15;
            bs->FadeIn(80);
            break;
        case 120:
            sd->EnableDepth(1, 7, 7, 900.0f, 1.0f, 0x40);
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            break;
        case 156:
            bs->Enable(1.01f, 0.0f, 0x40808080);
            sd->EnableDepth(2, 7, 7, 400.0f, 2.7f, 0x40);
            break;
        case 465:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            bs->FadeIn(40);
            break;
        case 725:
            sd->EnableDepth(1, 7, 7, 1000.0f, 2.7f, 0x40);
            break;
        case 890:
            sd->EnableDepth(1, 7, 7, 600.0f, 2.7f, 0x40);
            break;
        case 935:
            sd->EnableDepth(2, 8, 8, 1000.0f, 1.0f, 0x40);
            break;
        case 955:
            sd->FadeAlpha(0, 30);
            break;
        case 1120:
            sd->EnableDepth(2, 7, 7, 25000.0f, 1.0f, 0x50);
            break;
        case 1240:
            sd->EnableDepth(2, 8, 8, 1800.0f, 1.0f, 0x50);
            break;
        default:
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 5:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;
            case 6:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2020(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccStrMsgEasy* msg;
    int flashFlag;
    int flashCnt;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    msg = new ccStrMsgEasy(saveData->parodyFlag == 0 ? &strMsg_2114D0[20] : &strMsg_211C70[20]);
    flashFlag = 0;
    flashCnt = 1;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        if (PC_IsFixedTick() && flashFlag && flashCnt) {
            flashCnt--;
            if (!flashCnt) {
                flashCnt = rand() % 6 + 2;
                fd->Entry(40, 0x40FFFFFF, 0);
            }
        }

        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 5200:
            scFadeDef->EntryFade(1, 0xFFFFFF, 0x80FFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 700:
            case 710:
            case 720:
            case 730:
            case 740:
            case 750:
            case 760:
            case 770:
            case 780:
            case 790:
            case 800:
                fd->Entry(30, 0xFFFFFF, 0x40FFFFFF);
                msg->SetMes((char*)0, 10);
                flashFlag = 1;
                flashCnt = 25;
                break;
            case 709:
            case 719:
            case 729:
            case 739:
            case 749:
            case 759:
            case 769:
            case 779:
            case 789:
            case 799:
            case 809:
                msg->Next();
                flashFlag = 0;
                break;
            case 1:
            case 11:
            case 21:
                rn->Enable();
                break;
            case 2:
            case 12:
            case 22:
                rn->flag = 0;
                break;
            case 3:
            case 13:
                br->flag = 1;
                break;
            case 4:
            case 14:
                br->flag = 0;
                break;
            case 5:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;
            case 15:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;
            case 6:
            case 16:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            }
        }

        ectrl->Ctrl();
        msg->Disp();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete msg;
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2021(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    ectrl = new ccStrEffectCtrl(ccs);
    scFadeDef->Init();
    scFadeDef->EntryFade(10, 0x80FFFFFF, 0xFFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2030(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 3:
                br->flag = 1;
                break;
            case 4:
                br->flag = 0;
                break;
            case 5:
            case 15:
                bs->Enable(1.0f, 0.0f, 0x40808080);
                break;
            case 6:
            case 16:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 910:
            case 920:
                fd->Entry(12, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 999:
                fd->Entry(4, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2031(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    int i;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1438:
            bs->Enable(1.015f, 0.0f, 0x70808080);
            bs->execTime = 4;
            bs->FadeIn(15, 0x58);
            break;
        case 1521:
            bs->Enable(1.0f, 0.0f, 0x50808080);
            break;
        case 1627:
        case 1753:
            bs->Enable(1.02f, 0.0f, 0x50808080);
            bs->execTime = 5;
            bs->FadeIn(15);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 3:
            case 13:
            case 23:
                br->flag = 1;
                bs->Enable(1.01f, 0.0f, 0x60808080);
                break;
            case 4:
            case 14:
            case 24:
                br->flag = 0;
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 5:
                bs->Enable(1.0f, 0.0f, 0x30808080);
                break;
            case 6:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 999:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    eventExTscb2 = tscb;
    while (tscb->param[1] != 2) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    for (i = 0; i < 3; i++) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2032(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 259:
        case 635:
        case 666:
            bs->Enable(1.015f, 0.0f, 0x68808080);
            bs->execTime = 5;
            bs->FadeIn(15);
            break;
        case 361:
            bs->Enable(1.0f, 0.0f, 0x30808080);
            break;
        case 716:
            bs->Enable(1.0f, 0.0f, 0x40808080);
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2060(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 190:
            bs->Enable(0.99f, 0.0f, 0x30808080);
            break;
        case 255:
            bs->Enable(1.0f, 0.0f, 0x40808080);
            break;
        case 359:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            break;
        case 395:
            bs->Enable(1.0f, 0.0f, 0x32808080);
            break;
        case 716:
            bs->Enable(1.0f, 0.0f, 0x40808080);
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2061(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            case 3:
                br->flag = 1;
                bs->Enable(1.0f, 0.0f, 0x32808080);
                break;
            case 4:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                br->flag = 0;
                break;
            case 999:
                fd->Entry(20, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 900:
                fd->Entry(30, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2062(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    scFadeDef->Init();
    fd->Entry(20, 0x80FFFFFF, 0xFFFFFF);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 638:
            scFadeDef->Init();
            scFadeDef->EntryFade(1, 0xFFFFFF, 0x80FFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2063(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    scFadeDef->Init();
    scFadeDef->EntryFade(20, 0x80FFFFFF, 0xFFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                scFadeDef->Init();
                scFadeDef->EntryFade(tim ? tim : 1, 0xFFFFFF, 0x80FFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
                break;
            case 999:
                fd->Entry(20, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 900:
            case 910:
            case 920:
            case 930:
            case 940:
                fd->Entry(30, 0x80FFFFFF, 0xFFFFFF);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2064(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    scFadeDef->Init();
    scFadeDef->EntryFade(10, 0x80FFFFFF, 0xFFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 990:
            scFadeDef->Init();
            scFadeDef->EntryFade(1, 0xFFFFFF, 0x80FFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2065(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    scFadeDef->Init();
    scFadeDef->EntryFade(10, 0x80FFFFFF, 0xFFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 2600:
            scFadeDef->Init();
            scFadeDef->EntryFade(1, 0xFFFFFF, 0x80FFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
            case 15:
            case 25:
                bs->Enable(1.015f, 0.0f, 0x50808080);
                break;
            case 6:
            case 16:
            case 26:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str2070(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    scFadeDef->Init();
    scFadeDef->EntryFade(60, 0x80FFFFFF, 0xFFFFFF, 0.0f, 0.0f, strViewWidth, strViewHeight);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 909:
                fd->Entry(20, 0xFFFFFF, 0x80FFFFFF);
                break;
            case 900:
                fd->Entry(30, 0x80FFFFFF, 0xFFFFFF);
                break;
            case 809:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str9705(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;

    SetEffLayerView(ccs);
    view = ccs->defaultLayer->view;
    {
        float h = strViewHeight;
        float w = strViewWidth;
        float h2 = h - 60.0f;
        float sy = h2 / h;
        SetWideFrame(view, w, h, h2, sy);
    }
    ccs->drawEnv->SetFog(1500.0f, 12000.0f, 0.0f, 70.0f, 0x1E1E1E);
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    bs->Enable(1.0f, 0.0f, 0x38808080);
    ectrl->bsn = new BossSkillName(&bossSkillNameTbl[6]);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 453:
            bs->Enable(1.001f, 0.0f, 0x58808080);
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str9902(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;
    int ccsnum;

    SetEffLayerView(ccs);
    view = ccs->defaultLayer->view;
    {
        float h = strViewHeight;
        float w = strViewWidth;
        float h2 = h - 60.0f;
        float sy = h2 / h;
        SetWideFrame(view, w, h, h2, sy);
    }
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    ccsnum = ccs->ccsName[5] - '0';
    ectrl->bsn = new BossSkillName(&bossSkillNameTbl[ccsnum + 1]);
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 13:
            bs->Enable(1.001f, 0.0f, 0x60808080);
            break;
        case 23:
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        case 45:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            break;
        case 194:
            bs->Enable(1.001f, 0.0f, 0x58808080);
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    view->SetFrame(0.0f, 0.0f, strViewWidth, strViewHeight, strViewWidth / 2.0f, strViewHeight / 2.0f, 1.0f, 1.0f);
    delete ectrl;
    ccDeleteThread(tscb);
}

static void Func_str9903(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferSampling_sc* bs;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    bs = ectrl->bs;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1:
            bs->Enable(1.001f, 0.0f, 0x60808080);
            break;
        case 127:
        case 341:
        case 498:
            bs->Enable(1.002f, 0.0f, 0x58808080);
            break;
        case 187:
        case 521:
            bs->Enable(1.001f, 0.0f, 0x58808080);
            break;
        case 397:
        case 609:
            bs->flag = 0;
            bs->execTime = 0;
            bs->fadeTime = 0;
            break;
        case 670:
            bs->Enable(1.01f, 0.0f, 0x70808080);
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str9913(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 498:
            bs->Enable(1.002f, 0.0f, 0x58808080);
            break;
        case 517:
            bs->Enable(1.01f, 0.0f, 0x70808080);
            bs->FadeIn(40);
            bs->flag = 2;
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.015f, 0.0f, 0x58808080);
                break;
            case 6:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 1:
                rn->Enable();
                break;
            case 2:
                rn->flag = 0;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3001(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccBufferShade_sc* sd;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x0A232D);
    ectrl = new ccStrEffectCtrl(ccs);
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 650.0f, 2.6f, 0x34);
    while (!tscb->param[1]) {
        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3110(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 2000.0f, 0.0f, 60.0f, 0x143C28);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 800.0f, 2.7f, 0x34);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 24:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3111(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 2000.0f, 0.0f, 60.0f, 0x143C28);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 800.0f, 2.7f, 0x34);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 51:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 52:
                EmitSceneTransfer(eventExNote, 0, strEffLayer);
                break;
            case 53:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

static const sceVu0FVECTOR hitRot3200[2] = { { 0.0f, 30.0f, 180.0f, 0.0f }, { 0.0f, 30.0f, 0.0f, 0.0f } };
void Func_str3200(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    int hitRotCnt;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x0A232D);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    bs = ectrl->bs;
    sd = ectrl->sd;
    hitRotCnt = 0;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 1078:
            bs->Enable(1.02f, 0.0f, 0x70808080);
            bs->execTime = 5;
            bs->FadeIn(30);
            break;
        case 261:
            sd->EnableDepth(2, 8, 8, 500.0f, 1.0f, 0x40);
            break;
        case 331:
            sd->EnableDepth(2, 8, 8, 500.0f, 2.0f, 0x40);
            break;
        case 516:
            sd->EnableDepth(2, 8, 8, 700.0f, 1.8f, 0x40);
            break;
        case 776:
            sd->EnableDepth(2, 8, 8, 210.0f, 1.0f, 0x40);
            break;
        case 816:
            sd->EnableDepth(2, 8, 8, 700.0f, 2.3f, 0x40);
            break;
        case 1521:
            sd->EnableDepth(2, 8, 8, 600.0f, 2.0f, 0x40);
            break;
        case 1646:
            sd->EnableDepth(2, 8, 8, 500.0f, 2.0f, 0x40);
            break;
        case 1731:
            sd->flag = 0;
            break;
        case 1790:
            sd->EnableDepth(2, 8, 8, 800.0f, 2.6f, 0x40);
            break;
        case 2300:
            sd->EnableDepth(2, 8, 8, 700.0f, 1.5f, 0x40);
            break;
        case 3701:
            sd->EnableDepth(2, 8, 8, 970.0f, 2.3f, 0x40);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 5:
                bs->Enable(1.0f, 0.0f, 0x44808080);
                break;
            case 15:
                bs->Enable(1.0f, 0.0f, 0x38808080);
                break;
            case 25:
            case 35:
                bs->Enable(1.002f, 0.0f, 0x48808080);
                break;
            case 6:
            case 16:
            case 36:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 26:
                bs->FadeIn(40);
                bs->flag = 2;
                break;
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            case 600:
            case 601:
                EmitSceneHit(eventExNote, hitRot3200[hitRotCnt++], strEffLayer);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3340(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(300.0f, 3000.0f, 0.0f, 80.0f, 0x1E1414);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 261:
            sd->EnableDepth(2, 8, 8, 590.0f, 1.0f, 0x30);
            break;
        case 331:
            sd->EnableDepth(2, 8, 8, 420.0f, 1.0f, 0x40);
            break;
        case 516:
            sd->EnableDepth(1, 8, 8, 1500.0f, 1.0f, 0x50);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 899:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3420(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x281423);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 500.0f, 1.6f, 0x60);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 24:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3430(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccScFade_sc* fd;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x281423);
    ectrl = new ccStrEffectCtrl(ccs);
    fd = ectrl->fd;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 600.0f, 1.0f, 0x50);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 24:
                tim = FrameEnd(ccs) - FrameNow(ccs);
                fd->Entry(tim, 0, 0x80000000);
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3440(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x281423);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    br = ectrl->br;
    sd = ectrl->sd;
    sd->EnableDepth(2, 8, 8, 900.0f, 2.0f, 0x40);
    while (!tscb->param[1]) {
        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 15:
                bs->Enable(1.01f, 0.0f, 0x40808080);
                break;
            case 16:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 11:
                rn->Enable();
                break;
            case 12:
                rn->flag = 0;
                break;
            case 13:
                br->flag = 1;
                break;
            case 14:
                br->flag = 0;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str3450(ccTscb* tscb)
{
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccBufferSampling_sc* bs;
    ccBufferShade_sc* sd;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;

    SetEffLayerView(ccs);
    ccs->drawEnv->SetFog(0.0f, 3000.0f, 0.0f, 75.0f, 0x281423);
    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    bs = ectrl->bs;
    sd = ectrl->sd;
    unsigned int pcSeen = ccs->frameNow - 1; // one under: the first pass acts on the current frame

    while (!tscb->param[1]) {
        for (unsigned int f = PcStreamFramesFrom(ccs, &pcSeen); f <= pcSeen; f++) {
        switch (f) {
        case 400:
            sd->EnableDepth(2, 8, 8, 800.0f, 1.0f, 0x58);
            break;
        case 537:
            sd->EnableDepth(2, 8, 8, 300.0f, 1.2f, 0x58);
            break;
        case 805:
            sd->flag = 0;
            break;
        case 945:
            sd->EnableDepth(2, 8, 8, 820.0f, 1.6f, 0x40);
            break;
        }
        }

        while ((eventExNote = GetEventExNote(eventExNoteParam)) != 0) {
            switch (eventExNoteParam) {
            case 501:
                EmitSceneTransfer(eventExNote, 1, strEffLayer);
                break;
            case 502:
                EmitSceneTransfer(eventExNote, 10, strEffLayer);
                break;
            case 15:
                bs->Enable(0.985f, 0.0f, 0x4C808080);
                break;
            case 16:
                bs->flag = 0;
                bs->execTime = 0;
                bs->fadeTime = 0;
                break;
            case 13:
                rn->Enable();
                break;
            case 14:
                rn->flag = 0;
                break;
            }
        }

        ectrl->Ctrl();
        tscb->Breath(1);
    }

    tscb->Breath(1);
    delete ectrl;
    ccDeleteThread(tscb);
}

void Func_str0001(ccTscb* tscb);
void Func_str0130(ccTscb* tscb);
void Func_str0570(ccTscb* tscb);
void Func_str0580(ccTscb* tscb);
void Func_str0581(ccTscb* tscb);
void Func_str0710(ccTscb* tscb);
void Func_str0770(ccTscb* tscb);
void Func_str0780(ccTscb* tscb);
void Func_str0932(ccTscb* tscb);
void Func_str1040(ccTscb* tscb);
void Func_str1041(ccTscb* tscb);
void Func_str1070(ccTscb* tscb);
void Func_str1195(ccTscb* tscb);
void Func_str1200(ccTscb* tscb);
void Func_str1210(ccTscb* tscb);
void Func_str1250(ccTscb* tscb);
void Func_str1270(ccTscb* tscb);
void Func_str1280(ccTscb* tscb);
void Func_str1310(ccTscb* tscb);
void Func_str1420(ccTscb* tscb);
void Func_str1430(ccTscb* tscb);
void Func_str1460(ccTscb* tscb);
void Func_str1492(ccTscb* tscb);
void Func_str1500(ccTscb* tscb);
void Func_str1610(ccTscb* tscb);
void Func_str1620(ccTscb* tscb);
void Func_str3001(ccTscb* tscb);
void Func_str3110(ccTscb* tscb);
void Func_str3111(ccTscb* tscb);
void Func_str3200(ccTscb* tscb);
void Func_str7100(ccTscb* tscb);
void Func_str9000(ccTscb* tscb);
void Func_str9204(ccTscb* tscb);
void Func_str9504(ccTscb* tscb);
void Func_str9902(ccTscb* tscb);
void Func_str9913(ccTscb* tscb);
void Func_str1800(ccTscb* tscb);
void Func_str1930(ccTscb* tscb);
void Func_str1931(ccTscb* tscb);
void Func_str1940(ccTscb* tscb);
void Func_str1980(ccTscb* tscb);
void Func_str2020(ccTscb* tscb);
void Func_str2021(ccTscb* tscb);
void Func_str2030(ccTscb* tscb);
void Func_str2031(ccTscb* tscb);
void Func_str2032(ccTscb* tscb);
void Func_str2060(ccTscb* tscb);
void Func_str2061(ccTscb* tscb);
void Func_str2062(ccTscb* tscb);
void Func_str2063(ccTscb* tscb);
void Func_str2064(ccTscb* tscb);
void Func_str2065(ccTscb* tscb);
void Func_str2070(ccTscb* tscb);
void Func_str9705(ccTscb* tscb);
void Func_str3340(ccTscb* tscb);
void Func_str3420(ccTscb* tscb);
void Func_str3430(ccTscb* tscb);
void Func_str3440(ccTscb* tscb);
void Func_str3450(ccTscb* tscb);

static const demoFuncTbl StreamDemoFuncTbl[121] = {
    { "str7100", Func_str7100 },
    { "str8000", Func_str8000 },
    { "str8800", Func_str8800 },
    { "str0001", Func_str0001 },
    { "str0090", Func_str0090 },
    { "str0110", Func_str0110 },
    { "str0120", Func_str0120 },
    { "str0130", Func_str0130 },
    { "str0150", Func_str0150 },
    { "str0240", Func_str0240 },
    { "str0250", Func_str0250 },
    { "str0300", Func_str0300 },
    { "str0301", Func_str0301 },
    { "str0305", Func_str0305 },
    { "str0350", Func_str0350 },
    { "str0570", Func_str0570 },
    { "str0580", Func_str0580 },
    { "str0581", Func_str0581 },
    { "str0610", Func_str0610 },
    { "str9101", Func_str9001 },
    { "str9104", Func_str9000 },
    { "str9102", Func_str8000 },
    { "str0710", Func_str0710 },
    { "str0770", Func_str0770 },
    { "str0780", Func_str0780 },
    { "str0820", Func_str0820 },
    { "str0821", Func_str0821 },
    { "str0880", Func_str0880 },
    { "str0885", Func_str0880 },
    { "str0932", Func_str0932 },
    { "str1040", Func_str1040 },
    { "str1041", Func_str1041 },
    { "str1050", Func_str1050 },
    { "str1070", Func_str1070 },
    { "str1090", Func_str1090 },
    { "str9204", Func_str9204 },
    { "str9205", Func_str9204 },
    { "str9206", Func_str9204 },
    { "str9201", Func_str9001 },
    { "str9301", Func_str9001 },
    { "str9202", Func_str8000 },
    { "str9302", Func_str8000 },
    { "str9203", Func_str9203 },
    { "str9303", Func_str9203 },
    { "str9207", Func_str9000 },
    { "str9304", Func_str9000 },
    { "str9902", Func_str9902 },
    { "str9903", Func_str9903 },
    { "str3010", Func_str3010 },
    { "str3020", Func_str3010 },
    { "str3030", Func_str3010 },
    { "str3040", Func_str3010 },
    { "str1195", Func_str1195 },
    { "str1200", Func_str1200 },
    { "str1210", Func_str1210 },
    { "str1250", Func_str1250 },
    { "str1270", Func_str1270 },
    { "str1280", Func_str1280 },
    { "str1310", Func_str1310 },
    { "str1420", Func_str1420 },
    { "str1430", Func_str1430 },
    { "str1460", Func_str1460 },
    { "str1492", Func_str1492 },
    { "str1500", Func_str1500 },
    { "str1610", Func_str1610 },
    { "str1620", Func_str1620 },
    { "str9401", Func_str9001 },
    { "str9501", Func_str9001 },
    { "str9402", Func_str8000 },
    { "str9502", Func_str8000 },
    { "str9403", Func_str9203 },
    { "str9503", Func_str9203 },
    { "str9408", Func_str9000 },
    { "str9505", Func_str9000 },
    { "str9504", Func_str9504 },
    { "str9912", Func_str9902 },
    { "str9913", Func_str9913 },
    { "str3001", Func_str3001 },
    { "str3110", Func_str3110 },
    { "str3111", Func_str3111 },
    { "str3200", Func_str3200 },
    { "str1795", Func_str1195 },
    { "str1800", Func_str1800 },
    { "str1930", Func_str1930 },
    { "str1931", Func_str1931 },
    { "str1940", Func_str1940 },
    { "str1980", Func_str1980 },
    { "str2020", Func_str2020 },
    { "str2021", Func_str2021 },
    { "str2030", Func_str2030 },
    { "str2031", Func_str2031 },
    { "str2032", Func_str2032 },
    { "str2060", Func_str2060 },
    { "str2061", Func_str2061 },
    { "str2062", Func_str2062 },
    { "str2063", Func_str2063 },
    { "str2064", Func_str2064 },
    { "str2065", Func_str2065 },
    { "str2070", Func_str2070 },
    { "str9601", Func_str9001 },
    { "str9701", Func_str9001 },
    { "str9801", Func_str9001 },
    { "str9602", Func_str8000 },
    { "str9702", Func_str8000 },
    { "str9603", Func_str9203 },
    { "str9703", Func_str9203 },
    { "str9604", Func_str9000 },
    { "str9706", Func_str9000 },
    { "str9824", Func_str9000 },
    { "str9504", Func_str9504 },
    { "str9705", Func_str9705 },
    { "str9922", Func_str9902 },
    { "str9932", Func_str9902 },
    { "str9923", Func_str9913 },
    { "str9923", Func_str9913 },
    { "str3340", Func_str3340 },
    { "str3420", Func_str3420 },
    { "str3430", Func_str3430 },
    { "str3440", Func_str3440 },
    { "str3450", Func_str3450 },
    { "", 0 },
};

void ccInitStreamDemoThread()
{
    eventExTscb = 0;
}

void ccEndStreamDemoThread()
{
    if (eventExTscb) {
        eventExTscb->param[1] = 1;
        eventExTscb = 0;
    }
}

void ccSetStreamDemoThread(ccStream* ccs)
{
    char ccsName[16];
    int sl;
    const demoFuncTbl* funcTbl;

    ccs->defaultLayer->view->divZ = 1000.0f;
    strEffectStopFlag = 0;
    ccEndStreamDemoThread();
    if (eventExTscb2) {
        eventExTscb2->param[1] = 2;
        eventExTscb2 = 0;
    }

    eventExNum = 0;
    eventMsg = -2;
    vecWorkCnt = 0;
    imoq::CopyText(ccsName, ccs->ccsName);
    sl = strlen(ccsName) - 1;
    if (ccsName[sl] == 'p') {
        ccsName[sl] = 0;
    }

    if (ccsName[3] == '7' && ccsName[4] >= '0' && ccsName[4] < '5') {
        // Retail writes index 5 twice
        ccsName[5] = '1';
        ccsName[5] = '0';
        ccsName[6] = '0';
    }
    else if (ccsName[3] == '8') {
        if (ccsName[4] == '8') {
            ccsName[4] = '8';
            ccsName[5] = '0';
            ccsName[6] = '0';
        }
        else if (ccsName[4] >= '1' && ccsName[4] < '4') {
            ccsName[4] = '0';
            ccsName[5] = '0';
            ccsName[6] = '0';
        }
    }

    ccs->funcNoteProcess = ccSetStreamDemoNote;
    funcTbl = StreamDemoFuncTbl;
    for (;;) {
        if (!funcTbl->ccsName[0]) {
            return;
        }

        if (!strcmp(funcTbl->ccsName, ccsName)) {
            break;
        }

        funcTbl++;
    }

    if (funcTbl->func) {
        eventExTscb = ccStartThread(funcTbl->func, 96, 2048);
        eventExTscb->name = funcTbl->ccsName;
        eventExTscb->param[0] = (spointer)ccs;
        eventExTscb->param[1] = 0;
    }
}

const float strViewHeight = 384.0f;
const float strViewWidth = 512.0f;

#ifdef PC_PORT
#include "pc_text.h"
#include "source/strdemo_registry.inc" // (the asset tools' text and tables)
#endif
