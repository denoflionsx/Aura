// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1876 after 390
#pragma name_counter 2153 after 442
#pragma name_counter 2448 after 691
#pragma name_counter 2730 after 940
#pragma name_counter 3383 after 1526
#pragma name_counter 3874 after 1732
#pragma name_counter 4159 after 1974
#pragma name_counter 4176 after 1989
#pragma name_counter 4704 after 2454
#pragma name_counter 4953 after 2671
#pragma name_counter 5614 after 3251
#pragma name_counter 5820 after 3406
#pragma name_counter 6704 after 4144
#pragma name_counter 6738 after 4172
#pragma name_counter 7164 after 4545
#pragma name_counter 7632 after 4945
#pragma name_counter 8680 after 5856
#pragma name_counter 8926 after 6067
#pragma name_counter 10113 after 6324
#include "source/boss.h"
#include "source/effect.h"
#include "source/menuwin.h"
#include "source/message.h"
#include "source/mother.h"
#include "source/particle.h"
#include "source/sndlib.h"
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
#include "stdlib.h"
#include "string.h"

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

        for (i = 0; i < 8; i++) {
            noize[i].Init(layer);
        }
    }

    void SetTex(unsigned int fx, unsigned int fy)
    {
        int i;

        for (i = 0; i < 8; i++) {
            noize[i].SetTex(fx, fy);
        }
    }

    void Setup()
    {
        int i;
        int py;
        int ph;

        for (i = 0; i < 8; i++) {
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

        for (i = 0; i < 8; i++) {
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

        for (i = 0; i < 8; i++) {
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
#ifndef PC_PORT
typedef char check_size_ccRasterNoizeSDM_sc[sizeof(ccRasterNoizeSDM_sc) == 0x328 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccBufferReverce_sc[sizeof(ccBufferReverce_sc) == 0xC ? 1 : -1];
#endif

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
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_ccBufferSampling_sc[sizeof(ccBufferSampling_sc) == 0x50 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccScFade_sc[sizeof(ccScFade_sc) == 0xA8 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccBufferShade_sc[sizeof(ccBufferShade_sc) == 0xF8 ? 1 : -1];
#endif

static inline void SetSpriteTransp(ccSprite* s, float t)
{
    s->transp = t;
}

class BossSkillNameTbl {
public:
    /* 0x00 */ char* ccsName;
    /* 0x04 */ char* texName;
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

    void Ctrl()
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
}; /* size 0x20 */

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

class ccEventObjTbl {
public:
    /* 0x00 */ unsigned int eventNum;
    /* 0x04 */ char* name;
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

    // Uninitialized for a null name, as retail leaves it
    ccCoord* FindCoord(const ccEventObjTbl* table)
    {
        ccCoord* c;

        if (table->name) {
            c = (ccCoord*)ccs->GetSubstAdrsF(table->name, 1);
        }

        return c;
    }

    void Init(ccStream* stream, const ccEventObjTbl* table)
    {
        ccCoord* c;

        ccs = stream;
        tbl = table;

        // Retail leaves it uninitialized for a null name
        if (table->name) {
            c = (ccCoord*)ccs->GetSubstAdrsF(table->name, 1);
        }

        coord = c;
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

static inline void DisableSceneFog(ccStream* ccs, char** names)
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
#ifndef PC_PORT
typedef char check_size_ccStrPart[sizeof(ccStrPart) == 0xC ? 1 : -1];
#endif

class ccPartCreate {
public:
    /* 0x00 */ ccPartList list;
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
#ifndef PC_PORT
typedef char check_size_ccPartCreate[sizeof(ccPartCreate) == 0x30 ? 1 : -1];
#endif

#ifdef PC_PORT
// The creators' list links each one's list member (Link below: &pt->list), which a cast takes back
// to the creator. On the PS2 that member is at offset 0 (MWCC puts the vtable at the end); on PC
// the vtable comes first, so the creator starts before its member.
static inline ccPartCreate* CreatorOf(ccPartList* pt)
{
    static ccPartCreate* const probe = (ccPartCreate*)0x1000;
    return (ccPartCreate*)((char*)pt - ((char*)&probe->list - (char*)probe));
}
#define PART_CREATOR(pt) CreatorOf(pt)
#else
#define PART_CREATOR(pt) ((ccPartCreate*)(pt))
#endif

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
#ifndef PC_PORT
typedef char check_size_ccEffPartParam0580[sizeof(ccEffPartParam0580) == 0x60 ? 1 : -1];
#endif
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
#ifndef PC_PORT
typedef char check_size_ccObjPartParam0580[sizeof(ccObjPartParam0580) == 0x34 ? 1 : -1];
#endif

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
#ifndef PC_PORT
typedef char check_size_ccObjPart0580[sizeof(ccObjPart0580) == 0x120 ? 1 : -1];
#endif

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
        *(u_long128*)acl = 0;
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
#ifndef PC_PORT
typedef char check_size_ccEffPart0580[sizeof(ccEffPart0580) == 0xD0 ? 1 : -1];
#endif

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
        pt->list.next = grp->createrRoot.next;
        pt->list.back = &grp->createrRoot;
        grp->createrRoot.next->back = &pt->list;
        grp->createrRoot.next = &pt->list;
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
#ifndef PC_PORT
typedef char check_size_ccObjPartCreate0580[sizeof(ccObjPartCreate0580) == 0x44 ? 1 : -1];
#endif

class demoFuncTbl {
public:
    /* 0x00 */ char* ccsName;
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

static const float charHeightTbl[18] = { 160.0f, 190.0f, 190.0f, 190.0f, 185.0f, 220.0f, 180.0f, 180.0f, 210.0f,
                                         190.0f, 150.0f, 170.0f, 170.0f, 175.0f, 170.0f, 165.0f, 160.0f, 210.0f };
ccLayer* strEffLayer;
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

    ccStrMsgLine()
    {
        kanji = 0;
    }

    ~ccStrMsgLine()
    {
        delete kanji;
    }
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
}; /* size 0x298 */

class ccStrMsgEasy {
public:
    /* 0x00 */ ccStrMsg* msg[2];
    /* 0x08 */ ccEvMsgData* msgTbl;
    /* 0x0C */ ccLayer* msgLayer;
    /* 0x10 */ signed short msgCnt;
    /* 0x12 */ signed short msgf;
    /* 0x14 */ int color;
}; /* size 0x18 */

// FAKEMATCH
static void DroppedStrMsg(ccStrMsgEasy* e)
{
    e->msgLayer = &sysLayer;
    e->msg[0] = new ccStrMsg;
    e->color = ccSpriteColorTable[7];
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

// FAKEMATCH: retail's dropped caller emits the four inline bodies here.
#pragma dont_inline on
static void DroppedPartCalls(ccStrPart* part, ccPartCreate* create)
{
    create->ccPartCreate::Ctrl();
    part->ccStrPart::Ctrl();
    create->ccPartCreate::~ccPartCreate();
    part->ccStrPart::~ccStrPart();
}
#pragma dont_inline reset

static const BossSkillNameTbl bossSkillNameTbl[6] = {
    { "xeffect", "TEX_detadrain", 0 }, { "x01", "TEX_kbi_skl", 2 }, { "x02", "TEX_kbi_skl", 2 },
    { "x03", "TEX_kbi_skl", 2 },       { "x04", "TEX_kbi_skl", 2 }, { "x51", "TEX_gol_skl", 1 },
};

// FAKEMATCH
static ccLayer* DroppedLayer()
{
    return ccLayer::active;
}

static ccTscb* eventExTscb;
static ccTscb* eventExTscb2;
static ccAnmNote eventExNoteTbl[8];
static unsigned int eventExNoteParamTbl[8];
// Unused; retail's link dropped it
static ccCoord* eventExNoteCoordTbl[8];
static unsigned int eventExNum;
int eventMsg = -2;
// Unused; retail's link dropped them
static char* fogOffTown2[6];
static char* fogOffTown2a[9];
static char* fogOffTown3[6];
static char* fogOffTown3a[9];
static char* fogOffTown4[5];
static char* fogOffTown4a[8];
static char* fogOffTown5[3];
static char* fogOffNetSlum[2];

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

// FAKEMATCH
static char* DroppedEmptyName()
{
    return "";
}

static ccStream* GetSceneStream(const char* name)
{
    ccStream* stream;
    char ccsName[16];
    int len;

    stream = ccStream::GetCCSAdrsNE(name);
    if (!stream) {
        len = strlen(name);
        strcpy(ccsName, name);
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
    if (eventExNoteParam != 999) {
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1)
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
    }
    else {
        tim = FrameEnd(ccs) - FrameNow(ccs);
        ectrl->fd->Entry(tim, 0xFFFFFF, 0x80FFFFFF);
    }
}

static void Func_str9001(ccTscb* tscb)
{
    ccStream* ccs;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);


    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;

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

static void Func_str9000(ccTscb* tscb)
{
    ccStream* ccs;
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccs = (ccStream*)GetParam(tscb, 0);
#pragma stale_hascall(1, 0, 0, 1, 1)

    view = ccs->defaultLayer->view;
    view->SetFrame(0.0f, 30.0f, 512.0f, 324.0f, 256.0f, 162.0f, 1.0f, 324.0f / 384.0f);
#pragma stale_hascall(0, 1)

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
#pragma stale_hascall(0, 0, 0, 0, 0, 1)

    view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);


    delete ectrl;


    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

static void Func_str7100(ccTscb* tscb)
{


    ccStream* ccs = (ccStream*)GetParam(tscb, 0);
    int ccsnum = ccs->ccsName[4] - '0';


    ccStrEffectCtrl* ectrl = new ccStrEffectCtrl(ccs);
    ccRasterNoizeSDM_sc* rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    while (!GetParam(tscb, 1)) {
        while ((eventExNote = GetEventExNote(eventExNoteParam))) {
#pragma stale_hascall(0, 0, 0, 0, 1)




            switch (eventExNoteParam % 10) {
            case 5: // Both arms equal
                if (ccsnum == 2) {
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                }
                else {
                    bs->Enable(1.015f, 0.0f, 0x50808080);
                }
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
    static char* fogOffObj[5] = { "OBJ_se1_6bac1", "OBJ_se1_6clo1_1", "OBJ_se1_6clo1_2", "OBJ_se1_6moo1", "" };
    static const float fogt[2] = { 7500.0f, 20000.0f };
    ccStream* ccs = (ccStream*)GetParam(tscb, 0);


    ccObj* obj = (ccObj*)ccs->GetSubstAdrsF("OBJ_se1_6flo1", 0);
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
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
    br = ectrl->br;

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

        // ectrl->Ctrl() written out
        ectrl->bs->Ctrl();
        ectrl->fd->Ctrl();
        ectrl->rn->Ctrl();
        ectrl->br->Ctrl();
        ectrl->sd->Ctrl();
        if (ectrl->bsn) {
            ectrl->bsn->Ctrl();
        }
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
    static char* fogObj0150[2] = { "OBJ_sfp7bac2", "" };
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
#pragma stale_hascall(0, 0, 1)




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
    ccObj* kite;
    int hitRotCnt;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    unsigned int tim;
    ccs = (ccStream*)GetParam(tscb, 0);
    kite = (ccObj*)ccs->GetSubstAdrsF("OBJ_trall", 0);
    if (strEffLayer) {
        strEffLayer->view = ccs->defaultLayer->view;
    }

    hitRotCnt = 0;


    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;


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
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1)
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

        // ectrl->Ctrl() written out
        ectrl->bs->Ctrl();
        ectrl->fd->Ctrl();
        ectrl->rn->Ctrl();
        ectrl->br->Ctrl();
        ectrl->sd->Ctrl();
        if (ectrl->bsn) {
            ectrl->bsn->Ctrl();
        }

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
    class S {
    public:
        sceVu0FMATRIX m0;
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
        sceVu0FVECTOR v2;
    };
    int i;
    int num;
    S* s;
    ccObjPart0580* op;
    float opa;
    int rnum;
    if (coord && param) {

        num = Birth();
        for (i = 0; i < num; i++) {






            s = (S*)ccSpadAlloc(sizeof(S));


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
    class S {
    public:
        sceVu0FMATRIX m0;
        sceVu0FVECTOR v0;
    };
    S* s;
    int num;
    int i;
    ccEffPart0580* pt;
    float opa;
    if (coord && param) {




        s = (S*)ccSpadAlloc(sizeof(S));


        num = param->birthNum + StrRand(param->birthNum2);
        for (i = 0; i < num; i++) {

            pt = new ccEffPart0580;
            pt->next = grp->root.next;
            pt->back = &grp->root;
            grp->root.next->back = pt;
            grp->root.next = pt;

            coord->UpdateLWMatrix();

            *(u_long128*)s->v0 = 0;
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

        res.tbl = 0;
        res.Reset(64);


        ccse->GetChunkAdrs("OBJ_se1_6ro*", &res);
        if (res.num != 4) {
            ccHalt();
        }
        for (i = 0; i < 4; i++) {
            rockChunk[i] = (ccObjChunk*)res.tbl[i].adrs;
        }
        if (res.tbl != 0) {
            delete[] res.tbl;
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
    ccBufferShade_sc* sd = ectrl->sd;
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
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1)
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

        // ectrl->Ctrl() written out
        ectrl->bs->Ctrl();
        ectrl->fd->Ctrl();
        ectrl->rn->Ctrl();
        ectrl->br->Ctrl();
        ectrl->sd->Ctrl();
        if (ectrl->bsn) {
            ectrl->bsn->Ctrl();
        }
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
    static char* fogOffObj[4] = { "EXT_se1_6bac1", "EXT_se1_6clo1_1", "EXT_se1_6clo1_2", "" };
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
#pragma stale_hascall(0, 1)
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

        // ectrl->Ctrl() written out; CtrlRn stays
        ectrl->bs->Ctrl();
        ectrl->fd->Ctrl();
        ectrl->CtrlRn();
        ectrl->br->Ctrl();
        ectrl->sd->Ctrl();
        if (ectrl->bsn) {
            ectrl->bsn->Ctrl();
        }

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
    ccRasterNoizeSDM_sc* rn;
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);


    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
#pragma stale_hascall(0, 1)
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
    static char* fogOffObj[2] = { "OBJ_sfp7bac2", "" };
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
#pragma stale_hascall(0, 0, 1)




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
    ccScFade_sc* fd;
    ccBufferSampling_sc* bs;
    ccBufferReverce_sc* br;
    ccAnmNote* eventExNote;
    unsigned int eventExNoteParam;
    ccs = (ccStream*)GetParam(tscb, 0);


    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    fd = ectrl->fd;
    bs = ectrl->bs;
    br = ectrl->br;
#pragma stale_hascall(0, 1)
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
// Unused; retail's link dropped it
static sceVu0FVECTOR hitRot0120b[5];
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
#pragma stale_hascall(0, 1)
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

#pragma stale_hascall(0, 0, 0, 1, 0, 1)
static void Func_str0130(ccTscb* tscb)
{
    ccStream* ccs;
    ccView* view;
    ccStrEffectCtrl* ectrl;
    ccRasterNoizeSDM_sc* rn;
    ccs = (ccStream*)GetParam(tscb, 0);
    view = ccs->defaultLayer[0].view;
    view->SetFrame(0.0f, 48.0f, 512.0f, 288.0f, 256.0f, 192.0f, 0.75f, 0.75f);


    ectrl = new ccStrEffectCtrl(ccs);
    rn = ectrl->rn;
    ccScFade_sc* fd = ectrl->fd;
    ccBufferSampling_sc* bs = ectrl->bs;
    ccBufferReverce_sc* br = ectrl->br;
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
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 1)

    view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);
    tscb->Breath(1);


    delete ectrl;


    ccDeleteThread(tscb);
}

static void Func_str0610(ccTscb* tscb)
{
    static char* fogObj0610[2] = { "OBJ_sfp7bac2", "" };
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

static const demoFuncTbl StreamDemoFuncTbl[23] = {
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
    strcpy(ccsName, ccs->ccsName);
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
