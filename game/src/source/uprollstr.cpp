#include "libvu0.h"
#include "portability.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/enemy.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/uprollstr.h"
#ifdef PC_PORT
extern "C" float PC_Widescreen2DScale(void);
#endif
#include "system/font.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "source/boss.h"

ccUprollStr::ccUprollStr()
{
    int i;

    for (i = 0; i < 16; i++) {
        line[i].str[0] = 0;
        line[i].alphaCnt = 0;
        line[i].alpha = 0;
        line[i].color = 2;
        line[i].ftype = 0;
        line[i].lx = 0;
        line[i].ly = 0;
        line[i].addly = 0;
        line[i].lyF = 0.0f;
        line[i].addlyF = 0.0f;
        line[i].alphaCntF = 0.0f;
        line[i].sx = 1.0f;
        line[i].sy = 1.0f;
    }

    lineTop = 0;
    lineNum = 0;
    x = 0;
    y = 0;
    dispSw = 1;
}

void ccUprollStr::AddStr(const char* str, int fontColor, int fontType, float _sx, float _sy)
{
    ccUprollStrLine* oldl;
    ccUprollStrLine* newl;
    char* sp0;
    char* spE;
    int len;
    int u;
    int v;

    oldl = &line[lineTop];
    lineTop = lineTop < 15 ? lineTop + 1 : 0;
    lineNum = lineNum < 16 ? lineNum + 1 : 16;
    newl = &line[lineTop];
    sp0 = newl->str;
    spE = newl->str + 15;
    while (*str != 0 && sp0 < spE) {
        *sp0 = *str;
        sp0++;
        str++;
    }

    *sp0 = 0;
    len = sp0 - newl->str;
    newl->alphaCnt = 24;
    newl->alpha = 0x80;
    newl->color = fontColor;
    newl->ftype = fontType;
    font->SetType(fontType & 0xF);
    u = font->su;
    v = font->sv;
    u = (int)(_sx * (u << 4));
    v = (int)(_sy * (v << 4));
    newl->lx = -(len * u) / 2;
    newl->ly = 0;
    newl->sx = _sx;
    newl->sy = _sy;
    if (oldl->ly < v + 16) {
        oldl->addly = v + 16 - oldl->ly;
        oldl->addlyF = (float)oldl->addly;
    }

    newl->addly = 0x120;
    newl->lyF = 0.0f;
    newl->addlyF = (float)newl->addly;
    newl->alphaCntF = 24.0f;
}

inline float FontHeightF(ccSprite* f)
{
    return f->sy;
}

void ccUprollStr::Draw()
{
    int lnum;
    ccUprollStrLine* now;
    int lx;
    int ly;
    int i;
    float sx;
    float sy;

    lnum = lineNum;
    if (dispSw && lnum) {
        now = &line[lineTop];
        lx = x << 4;
        ly = y << 4;
        for (i = 0; i < lnum; i++) {
            font->SetType(now->ftype & 0xF);
            font->Scale(sx = now->sx, sy = now->sy);
            font->ctrl |= 0x10;
            font->SetColor(now->color);
            font->SetPos((lx + now->lx) >> 4, ((ly -= now->ly) >> 4) - (int)FontHeightF(font));
            font->SetAlpha(now->alpha);
            font->MakePacketStr(now->str, 0);
            now--;
            if (now < line) {
                now = &line[15];
            }
        }
    }
}

void ccUprollStr::Ctrl()
{
    int lnum;
    ccUprollStrLine* now;
    int i;
    int ly;
    int displine;
    int yd;
    int alpha;

    lnum = lineNum;
    if (lnum) {
        now = &line[lineTop];
        ly = 0;
        displine = 0;
        for (i = 0; i < lnum; i++) {
            if (PC_DynamicTimestepActive()) {
                float dt = PC_DtScale();
                if (now->addlyF > 0.0f) {
                    float ydf = now->addlyF * PC_DampFactor(0.25f, dt);
                    if (ydf < 0.01f || now->addlyF - ydf < 0.5f) {
                        ydf = now->addlyF;
                    }
                    now->lyF += ydf;
                    now->addlyF -= ydf;
                    now->ly = (signed short)now->lyF;
                    now->addly = (signed short)now->addlyF;
                }
                ly += now->ly;
                now->alphaCntF -= dt;
                now->alphaCnt = (int)now->alphaCntF;
                if (now->alphaCntF < -8.0f) {
                    alpha = 0;
                }
                else if (now->alphaCntF < 0.0f) {
                    alpha = (int)((now->alphaCntF + 8.0f) * 16.0f);
                    displine = i + 1;
                }
                else {
                    alpha = 0x80;
                    displine = i + 1;
                }
            }
            else {
                yd = now->addly;
                if (yd) {
                    yd >>= 2;
                    if (yd == 0) {
                        yd = 1;
                    }

                    now->ly += yd;
                    now->addly -= yd;
                }

                ly += now->ly;
                now->alphaCnt--;
                // Keep the float mirrors level so a switch to dynamic picks up here.
                now->lyF = (float)now->ly;
                now->addlyF = (float)now->addly;
                now->alphaCntF = (float)now->alphaCnt;
                if (now->alphaCnt < -8) {
                    alpha = 0;
                }
                else if (now->alphaCnt < 0) {
                    alpha = ((now->alphaCnt + 8) * 128) / 8;
                    displine = i + 1;
                }
                else {
                    alpha = 0x80;
                    displine = i + 1;
                }
            }

            if (ly > 0xA00) {
                break;
            }

            if (ly > 0x500) {
                alpha -= ((ly - 0x500) * 8) / 80;
                if (alpha < 0) {
                    alpha = 0;
                }
                else {
                    displine = i + 1;
                }
            }

            now->alpha = alpha;
            now--;
            if (now < line) {
                now = &line[15];
            }
        }

        lineNum = displine;
    }
}

ccList2 ccDamUprStr::root;

ccDamUprStr::ccDamUprStr()
{
    list.Insert(&root);
    ch = 0;
}

void ccDamUprStr::ResetAll()
{
    ccList2* nowl;
    ccList2* nextl;

    for (nowl = root.next; nowl != &root; nowl = nextl) {
        nextl = nowl->next;
        delete (ccDamUprStr*)nowl;
    }
}

static inline ccDamUprStr* DamUprOf(ccList2* l)
{
    return (ccDamUprStr*)l;
}

void ccDamUprStr::CtrlAll()
{
    ccList2* nowl;
    ccList2* nextl;
    ccDamUprStr* damupr;
    sceVu0FVECTOR vec;
    sceVu0FVECTOR vec2;
    sceVu0IVECTOR ivec;
    unsigned int chtype;
    int f;
    int tpc;
    int meterOfsY;
    int n;
    int n1;

    for (nowl = root.next; nowl != &root; nowl = nextl) {
        nextl = nowl->next;
        damupr = DamUprOf(nowl);
        if (!damupr->ch) {
            continue;
        }

        if (ccCheckTarget(damupr->ch) == 0) {
            if (damupr->uproll.lineNum == 0) {
                delete damupr;
                damupr = 0;
                continue;
            }
        }
        else {
            chtype = damupr->ch->base->type;
            meterOfsY = 0;
            if (chtype & 2) {
                if (checkCameraID() == 1 && checkCameraType() == 1) {
                    n = checkPartyMenberNum(damupr->ch->base->id);
                    n1 = ccConditionIconNum(damupr->ch) + 4;
                    damupr->uproll.x = n * 170 + 60;
                    damupr->uproll.y = 360 - (n1 / 5) * 32;
                    damupr->uproll.dispSw = 1;
                    goto ctrl;
                }

                sceVu0CopyVector(vec, damupr->ch->pos);
            }
            else {
                sceVu0CopyVector(vec, damupr->ch->pos);
                vec[2] += 0.9f * damupr->ch->base->height;
                meterOfsY = 16;
            }

            f = 0;
            ZERO_VECTOR(vec2);
            vec2[2] = 160.0f;
            tpc = ccCalcTagPosChar(damupr->ch, ivec, vec2, 1);
            if (tpc == 1) {
                sceVu0AddVector(vec, vec, FZeroVector);
                vec[3] = 1.0f;
                sceVu0RotTransPers(ivec, sysLayer.view->world_screen, vec, 0);
                if ((unsigned int)ivec[2] < 0xFFFFFFF && ivec[2] > 0) {
                    ivec[0] -= 28672.0f;
                    ivec[0] /= 16;
                    ivec[1] -= 0x8000;
                    ivec[1] += 0xE00;
                    ivec[1] /= 16;
                }
#ifdef PC_PORT
                {
                    float wide = PC_Widescreen2DScale();
                    int minX = 26, maxX = 486;
                    if (wide != 1.0f && wide > 0.01f) {
                        ivec[0] = (int)(256.0f + ((float)ivec[0] - 256.0f) / wide);
                        minX = (int)(256.0f + (26.0f - 256.0f) / wide);
                        maxX = (int)(256.0f + (486.0f - 256.0f) / wide);
                    }
                    if (ivec[0] < minX) {
                        ivec[0] = minX;
                    }
                    else if (ivec[0] > maxX) {
                        ivec[0] = maxX;
                    }
                }
#else
                if (ivec[0] < 26) {
                    ivec[0] = 26;
                }
                else if (ivec[0] > 486) {
                    ivec[0] = 486;
                }
#endif

                if (ivec[1] < 90) {
                    ivec[1] = 90;
                }
                else if (ivec[1] > 436) {
                    ivec[1] = 436;
                }

                damupr->uproll.SetPos(ivec[0], ivec[1] + meterOfsY);
                f = 1;
            }

            damupr->uproll.dispSw = f != 0;
        }
    ctrl:
        damupr->uproll.Ctrl();
    }
}

void ccDamUprStr::DrawAll()
{
    ccList2* nowl;
    ccDamUprStr* damupr;

    for (nowl = root.next; nowl != &root; nowl = nowl->next) {
        damupr = DamUprOf(nowl);
        damupr->uproll.Draw();
    }
}

static inline ccDamUprStr* Search(ccChar* ch)
{
    ccList2* nowl;

    for (nowl = ccDamUprStr::root.next; nowl != &ccDamUprStr::root; nowl = nowl->next) {
        if (((ccDamUprStr*)nowl)->ch == ch) {
            return (ccDamUprStr*)nowl;
        }
    }

    return 0;
}

ccDamUprStr* ccDamUprStr::AddStr(const char* str, int col, int ftype, ccChar* ch, float sx, float sy)
{
    ccDamUprStr* damupr;

    damupr = Search(ch);
    if (!damupr) {
        damupr = new ccDamUprStr;
        damupr->ch = ch;
    }

    damupr->uproll.AddStr(str, col, ftype, sx, sy);
    damupr->uproll.dispSw = 0;
    return damupr;
}

static inline int IsType(ccChar* c, int m)
{
    unsigned int t;
    int r;

    t = c->base->type;
    r = t & m;
    return r;
}

static inline ccSpcParam* SpcParamOf(ccChar* c)
{
    return (ccSpcParam*)c->personality;
}

static const float sNormalSpeed = 1.0f;

static inline int IconNo(int i, ccCondition*& con, ccBattleAbility* bta, ccAttribute* atr)
{
    int n1 = -1;

    switch (i) {
    case 0:
        if (con->poison) {
            n1 = 0;
        }
        break;
    case 1:
        if (con->curse) {
            n1 = 6;
        }
        break;
    case 2:
        if (con->paralysis) {
            n1 = 1;
        }
        break;
    case 3:
        if (con->sleep) {
            n1 = 5;
        }
        break;
    case 4:
        if (con->confusion) {
            n1 = 4;
        }
        break;
    case 5:
        if (con->charm) {
            n1 = 3;
        }
        break;
    case 6:
        if (con->speed) {
            if (con->speedValue < sNormalSpeed) {
                n1 = 2;
            }
            else if (con->speedValue > sNormalSpeed) {
                n1 = 22;
            }
        }
        break;
    case 7:
        if (bta->pAtk < 0) {
            n1 = 7;
        }
        else if (bta->pAtk > 0) {
            n1 = 23;
        }
        break;
    case 8:
        if (bta->pDef < 0) {
            n1 = 8;
        }
        else if (bta->pDef > 0) {
            n1 = 24;
        }
        break;
    case 9:
        if (bta->pHit < 0) {
            n1 = 9;
        }
        else if (bta->pHit > 0) {
            n1 = 25;
        }
        break;
    case 10:
        if (bta->mAtk < 0) {
            n1 = 10;
        }
        else if (bta->mAtk > 0) {
            n1 = 26;
        }
        break;
    case 11:
        if (bta->mDef < 0) {
            n1 = 11;
        }
        else if (bta->mDef > 0) {
            n1 = 27;
        }
        break;
    case 12:
        if (bta->mHit < 0) {
            n1 = 12;
        }
        else if (bta->mHit > 0) {
            n1 = 28;
        }
        break;
    case 13:
        if (atr->soil < 0) {
            n1 = 13;
        }
        else if (atr->soil > 0) {
            n1 = 29;
        }
        break;
    case 14:
        if (atr->water < 0) {
            n1 = 14;
        }
        else if (atr->water > 0) {
            n1 = 30;
        }
        break;
    case 15:
        if (atr->fire < 0) {
            n1 = 15;
        }
        else if (atr->fire > 0) {
            n1 = 31;
        }
        break;
    case 16:
        if (atr->wind < 0) {
            n1 = 16;
        }
        else if (atr->wind > 0) {
            n1 = 32;
        }
        break;
    case 17:
        if (atr->thunder < 0) {
            n1 = 17;
        }
        else if (atr->thunder > 0) {
            n1 = 33;
        }
        break;
    case 18:
        if (atr->dark < 0) {
            n1 = 18;
        }
        else if (atr->dark > 0) {
            n1 = 34;
        }
        break;
    case 19:
        if (con->regeneHP) {
            n1 = 20;
        }
        break;
    case 20:
        if (con->regeneSP) {
            n1 = 21;
        }
        break;
    }

    return n1;
}

int ccConditionIconNum(ccChar* cmnd)
{
    int n0;
    int n1;
    ccCondition* con;
    ccBattleAbility* bta;
    ccAttribute* atr;

    n0 = 0;
    GetCondition(cmnd, con);
    bta = 0;
    atr = 0;
    if (IsType(cmnd, 7)) {
        ccSpcParam* sprm = SpcParamOf(cmnd);

        bta = &sprm->temp.battleAbility;
        atr = &sprm->temp.attribute;
    }
    else if (IsType(cmnd, 0x60)) {
        ccEnemyParam* eprm = EnemyParamOf(cmnd);

        bta = &eprm->temp.battleAbility;
        atr = &eprm->temp.attribute;
    }
    else if (IsType(cmnd, 0x80)) {
        ccBossParam* bprm = BossParamOf(cmnd);

        bta = &bprm->temp.battleAbility;
        atr = &bprm->temp.attribute;
    }

    for (int i = 0; i < 21; i++) {
        n1 = IconNo(i, con, bta, atr);
        if (n1 != -1) {
            n0++;
        }
    }

    return n0;
}
