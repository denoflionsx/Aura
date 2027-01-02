#include <algorithm>

#include "stdlib.h"
#include "math.h"
#include "source/constants.h"
#include "source/calc.h"
#include "source/common.h"
#include "source/debugmode.h"
#include "source/spc.h"
#include "source/ccSaveData.h"
#include "source/enetable.h"
#include "source/enemy.h"
#include "source/skillparam.h"
#include "source/spcchar.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "source/world_man.h"
#include "source/camera.h"
#include "source/menu.h"
#include "source/bosstbl.h"
#include "source/equiptbl.h"
#include "source/itemtbl.h"
#include "source/skilltbl.h"
#include "source/vector.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/system.h"
#include "source/effect.h"
#include "source/entctrl.h"
#include "source/particle.h"
#include "pc_hud.h"
#include "pc_vk_render.h"
#include "source/personal.h"
#include <iterator>

class ccStoreCondition {
public:
    /* 0x00 */ ccCondition condition;
    /* 0x24 */ ccCharParamElement temp;
    /* 0x44 */ ccCharParamElement time;
    /* 0x64 */ short HP;
    /* 0x66 */ short SP;
    /* 0x68 */ short maxHP;
    /* 0x6A */ short maxSP;
    /* 0x6C */ int conditionNum;
}; /* size 0x70 */

static ccStoreCondition storeCondition[21];

short expCalcTbl[21] = { 1, 2, 3, 4, 6, 8, 13, 28, 40, 50, 60, 70, 80, 100, 130, 170, 220, 280, 350, 430, 520 };

ccChar::ccChar()
{
    cmndLink = 0;
    cmndSort = 0;

    affectFunc = 0;
    affectPerson = 0;
    affectType = 0;
    affectColorFix = 0;
    affectColorRate = 0;
    affectParam[0] = 0;
    affectParam[1] = 0;
    affectParam[2] = 0;
    affectHoldNest = 0;
    affectMask = 0;

    ccsc = 0;
    clump = 0;
    anm = 0;

    base = 0;
    personality = 0;

    ClearCondition();
    condition.dead = 0;

    conditionEffect = 0;
    conditionNum = -1;

    targetChar = 0;
    skillID = 0;
    skillStatus = -1;

    hitAttribute = 0;

    transparency = 1.0f;
    setTransparency = 1.0f;
    transDist = 1;
}

ccChar::~ccChar()
{
    ccDeleteCmnd(this);
    ClearConditionEffect();
    ccDetachEffects(this);
    ccDetachParticles(this);
}

#ifdef IMOQ_DEBUG_BUILD
int PC_ServersBossHere(); // net_enemies.cpp: the boss here is a copy of a server's
namespace {

// Character type bits (ccCharBaseParam::type)
constexpr int kTypeSpc = 0x07; // Kite and the other player characters
constexpr int kTypeEnemy = 0xE0; // field enemies and bosses

// Frames a debug-mode protect break shows its marker for; the timer is held inside it, so it never runs out
constexpr short kDebugBreakHold = 239;
constexpr short kProtectBreakFrames = 300;

bool IsSpc(ccChar* c)
{
    return ccCheckTarget(c) && (c->base->type & kTypeSpc);
}

bool FullFights() // IMOQ_TEST_FULL_FIGHTS
{
    static const bool on = getenv("IMOQ_TEST_FULL_FIGHTS") && *getenv("IMOQ_TEST_FULL_FIGHTS") != '0';
    return on;
}

// Debug mode: the party takes no HP or SP damage, and every hit it lands on an enemy deals the maximum
short DebugAffectAmount(ccChar* target, ccChar* source, short type, short amount)
{
    const bool hpDamage = type == 1 || type == 3;
    const bool spDamage = type == 2 || type == 4;
    if ((hpDamage || spDamage) && IsSpc(target)) {
        return amount > 0 ? 0 : amount;
    }
    // (IMOQ_TEST_FULL_FIGHTS=1: hits on bosses as they are, so boss fights run their course for
    // timing runs, docs/mmo-server.md gap 6)
    if (hpDamage && (target->base->type & kTypeEnemy) && IsSpc(source) && !(FullFights() && (target->base->type & 0x80))) {
        return imoq::kMaxDamage;
    }
    return amount;
}

// The player can act: no event, text box or menu (Data Drain included) owns the scene. Bosses
// reset their protect while their scripts run, so the debug break must leave them alone then.
bool PlayerInControl()
{
    if (!plw.pw || !ccMenu || ccMenu->forbid || static_cast<ccSpcChar*>(plw.pw)->CheckControlMode()) {
        return false;
    }
    const int menu = ccMenu->CheckMenuType();
    return menu == -1 || menu == kMenuIdle;
}

// Debug mode: an enemy that can be protect broken (a drainable enemy, or a boss, with its protect
// up and Kite holding the bracelet) breaks once the player is in control and stays broken.
void DebugHoldProtectBreak(ccChar* c, short& count, short& pp, int maxPP, int effectSize)
{
    if (!saveData->plcol || maxPP < 0 || pp < 0 || c->condition.dead || !PlayerInControl()) {
        return;
    }
    // (a server's boss in a full fight, and its parts, Gorre's brothers: their gauge is the server's
    // word, or the runner drains it in vain)
    if (FullFights() && (c->base->type & 0x80) && PC_ServersBossHere()) {
        return;
    }
    if (!count) {
        count = kProtectBreakFrames;
        pp = 0;
        effProtect(c, 0, effectSize);
        ccMenu->SetProtect(0, c);
    }
    else if (count == 1) {
        count = kDebugBreakHold;
    }
}

} // namespace
#endif

int PC_NetAffect(ccChar* target, ccChar* by, int t, int p0, int p1, int p2); // port/game/net_enemies.cpp: hits in a party
int PC_DebugDamage(ccChar* by, ccChar* target, int dmg); // port/game/debug_tools.cpp: --debug-strong
int PC_NetServerProtect(ccChar* t);
void PC_OracleAffect(ccChar* to, ccChar* by, int t, int p0, int p1); // port/game/oracle.cpp: "aff" records
void ccChar::EntryAffect(ccChar* ch, short t, short p0, short p1, short p2)
{
    PC_OracleAffect(this, ch, t, p0, p1);
#ifdef IMOQ_DEBUG_BUILD
    if (IMOQ_DEBUG_ON()) {
        p0 = DebugAffectAmount(this, ch, t, p0);
    }
#endif
    if (PC_NetAffect(this, ch, t, p0, p1, p2)) {
        return;
    }
    if (ccCheckTarget(this) != 0) {
        if (!(base->type & 0xE0) || affectType != 13) {
            if (t == 5) {
                condition.hold = 1;
                return;
            }
            if (t != 6) {
                if (affectFunc) {
                    affectPerson = ch;
                    affectType = t;
                    affectParam[0] = p0;
                    affectParam[1] = p1;
                    affectParam[2] = p2;

                    affectColor = 0;
                    switch (t) {
                    case 1:
                    case 2:
                    case 3:
                    case 4:
                        affectColorCnt = -10;
                        affectColorRate = 70;

                        affectColor = 0xFF;
                        break;
                    case 7:
                    case 8:
                    case 9:
                    case 10:

                        affectColorCnt = -5;
                        affectColorRate = 65;
                        affectColor = 0xD0FF60;
                        break;
                    }

                    if (affectColor) {
                        conditionColor = 0;
                        conditionColorRate = 0;
                        conditionColorCnt = 12;
                    }

                    if (!(affectMask & (1 << t))) {
                        affectFunc(this);
                    }
                }
            }
        }
    }
}

int ccChar::Draw()
{
    worldman->SetActiveLayer(5);
    if (condition.dead != 0 && condition.dead != 1) {
        if (condition.dead == 4) {
            ccDrawEnv::active->SetFogBlend(60.0f, 0xC0C060);
        }
        else if (condition.dead == 5) {
            if (!affectColorFix) {
                affectColorRate = 0;
                affectColor = 0;
            }
        }
        else if (condition.dead != 5) {
            ccDrawEnv::active->SetFogBlend(60.0f, 0);
        }
    }
    else if (affectColorFix) {
        ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
    }
    else if (affectColorRate) {
        if (PC_IsFixedTick()) {
            affectColorRate += affectColorCnt;
        }
        if (affectColorRate <= 0) {
            affectColorRate = 0;
            affectColor = 0;
        }

        ccDrawEnv::active->SetFogBlend(affectColorRate, affectColor);
    }
    else {
        conditionColor = 0;
        // (the tint a UI mod hides: hud.hide("condition_glow"), request 55)
        if (conditionNum != -1 && ccSpcConditionEffectSW() && !imoq_hud_hidden(PC_HUD_CONDITION_GLOW)) {
            switch (conditionNum) {
            case 0:
                conditionColor = 0x7000E0;
                break;
            case 1:
                conditionColor = 0xE0E0;
                break;
            case 3:
                conditionColor = 0xB070E0;
                break;
            case 4:
                conditionColor = 0xE0;
                break;
            case 5:
                conditionColor = 0xE0E0;
                break;
            case 6:
                conditionColor = 0x100010;
                break;
            }
        }

        if (conditionColor) {
            if (PC_IsFixedTick()) {
                conditionColorRate += conditionColorCnt;
            }
            if (conditionColorRate >= 60) {
                conditionColorRate = 60;
                conditionColorCnt = -2;
            }
            else if (conditionColorRate <= 0) {
                conditionColorRate = 0;
                conditionColorCnt = 12;
            }

            ccDrawEnv::active->SetFogBlend(conditionColorRate, conditionColor);
        }
    }

    return Draw_Model(anm);
}

void ccChar::Draw_Faded(ccAnm* animation, float rate, bool close)
{
    // Finish fading before the camera reaches the head. Preserve opacity for shadow casters.
    const bool fade = close && PC_VkLighting(0);
    if (fade) {
        const float amount = std::max(0.0f, 1.5f * rate - 0.5f);
        ccDrawEnv::active->cameraOpacity = amount * amount * (3.0f - 2.0f * amount);
    }
    animation->localtp = fade ? setTransparency : setTransparency * rate;
    animation->Draw();
    if (fade) {
        ccDrawEnv::active->cameraOpacity = 1.0f;
        animation->localtp = setTransparency * rate;
    }
}

int ccChar::Draw_Model(ccAnm* animation, bool distance_fade, float ambient_scale)
{
    int close = 0;
    float rate = 1.0f;
    if (distance_fade) {
        close = !transDist || checkCameraType() == 1;
        const bool town = game->area == 0;
        rate = ccGetCameraTransparency(pos, base->width, base->height, town ? 4000.0f : 7000.0f, town ? 400.0f : 600.0f, close);
    }

    ccDrawEnv* environment = ccDrawEnv::active;
    transparency = setTransparency * rate;
    environment->SetShadowAlpha(close ? setTransparency : transparency);
    const bool visible = transparency >= 0.05f || close;
    if (visible) {
        environment->shadowLength = 3.0f * base->height;
        if (hitAttribute & 0x40000) {
            sceVu0FVECTOR ambient;
            environment->GetAmbient(ambient);
            sceVu0FVECTOR dimmed = { ambient[0] * ambient_scale, ambient[1] * ambient_scale, ambient[2] * ambient_scale };
            environment->SetAmbient(dimmed);
            worldman->SleepDistantLight();
            Draw_Faded(animation, rate, close);
            worldman->AwakeDistantLight();
            environment->SetAmbient(ambient);
        }
        else {
            Draw_Faded(animation, rate, close);
        }
    }
    else {
        animation->localtp = transparency;
    }

    environment->ResetShadowAlpha(0x80);
    environment->ResetFogBlend();
    worldman->SetActiveLayer(0);
    return visible;
}

void ccChar::SetBaseParam(ccSpcParam* b)
{
    base = &b->base;
    personality = b;

    b->real = b->elm;

    ccClearParamElement(&b->tune);
    ccClearParamElement(&b->temp);
    ccClearParamElement(&b->time);

    maxHP = b->maxHP;
    maxSP = b->maxSP;

    HP = maxHP;
    SP = maxSP;

    ClearCondition();
    condition.dead = 0;
}

void ccChar::SetBaseParam(ccEnemyParamData* d, ccEnemyParam* b)
{
    base = &d->base;
    personality = b;

    b->real = d->elm;
    ccClearParamElement(&b->temp);
    ccClearParamElement(&b->time);

    maxHP = d->maxHP;
    maxSP = d->maxSP;
    HP = maxHP;
    SP = maxSP;
    b->PP = 0;
    b->PPcount = 0;

    ClearCondition();
    condition.dead = 0;
}

void ccChar::SetBaseParam(ccNpcParam* b)
{
    base = &b->base;
    ClearCondition();
    condition.dead = 0;
}

void ccChar::SetBaseParam(ccGimmickParam* b)
{
    base = &b->base;
    ClearCondition();
    condition.dead = 0;
}

void ccChar::SetBaseParam(ccBossParamData* d, ccBossParam* b)
{
    base = &d->base;

    personality = b;
    b->real = d->elm;
    ccClearParamElement(&b->temp);
    ccClearParamElement(&b->time);

    maxHP = d->maxHP;
    maxSP = d->maxSP;
    HP = maxHP;
    SP = maxSP;
    b->PP = 0;
    b->PPcount = 0;
    b->PPrestore = 0;

    ClearCondition();
    condition.dead = 0;
}

void ccChar::CalcReal(int flag)
{
    if (base->type & 7) {
        ccEquipmentParam* eq;
        ccCharParamElement* real;
        ccCharParamElement* tune;
        ccSpcParam* b;

        b = (ccSpcParam*)GetPersonality();
        real = &b->real;
        tune = &b->tune;
        b->real = b->elm;
        eq = &equipmentHeadTbl[b->equipment.head];
        *tune = eq->elm;
        eq = &equipmentBodyTbl[b->equipment.body];
        ccAddParamElement(tune, &eq->elm, imoq::kMaxStat, -imoq::kMaxStat);
        eq = &equipmentLegTbl[b->equipment.leg];
        ccAddParamElement(tune, &eq->elm, imoq::kMaxStat, -imoq::kMaxStat);
        eq = &equipmentArmTbl[b->equipment.arm];
        ccAddParamElement(tune, &eq->elm, imoq::kMaxStat, -imoq::kMaxStat);
        eq = ccGetJobWeaponParam(b->job, b->equipment.weapon);
        ccAddParamElement(tune, &eq->elm, imoq::kMaxStat, -imoq::kMaxStat);
        ccAddParamElement(real, &b->tune, imoq::kMaxStat, -imoq::kMaxStat);
        maxHP = b->maxHP;
        maxSP = b->maxSP;
        if (!flag) {
            ConditionTimeCount();
        }

        ConditionBattleEffect();
        ccAddParamElement(&b->real, &b->temp, imoq::kMaxStat, -imoq::kMaxStat);
    }
    else if (base->type & 0x60) {
        ccEnemyParamData* dt = ccGetEnemyParam(base->id);
        ccEnemyParam* b = (ccEnemyParam*)GetPersonality();

        b->real = dt->elm;
        maxHP = dt->maxHP;
        maxSP = dt->maxSP;
        if (!flag) {
            ConditionTimeCount();
        }

        ConditionBattleEffect();
        ccAddParamElement(&b->real, &b->temp, 32767, 0);

#ifdef IMOQ_DEBUG_BUILD
        if (IMOQ_DEBUG_ON() && !flag && !ccCheckDrainEnemy(base->id)) {
            DebugHoldProtectBreak(this, b->PPcount, b->PP, dt->maxPP, -1);
        }
#endif
        if (!flag && b->PPcount && PC_IsFixedTick()) {
            b->PPcount--;
            if (b->PPcount <= 0) {
                b->PPcount = 0;
                b->PP = dt->maxPP / 2;
                effProtect(this, 1, -1);
                ccMenu->SetProtect(1, this);
            }
        }
    }
    else if (base->type & 0x80) {
        ccBossParamData* dt = ccGetBossParam(base->id);
        ccBossParam* b = (ccBossParam*)GetPersonality();
        int siz;

        b->real = dt->elm;
        if (!flag) {
            ConditionTimeCount();
        }

        ConditionBattleEffect();
        ccAddParamElement(&b->real, &b->temp, 32767, 0);
#ifdef IMOQ_DEBUG_BUILD
        if (IMOQ_DEBUG_ON() && !flag) {
            DebugHoldProtectBreak(this, b->PPcount, b->PP, dt->maxPP, base->id == 0 ? 1 : 2);
        }
#endif
        if (!flag && b->PPcount && b->PP >= 0 && PC_IsFixedTick()) {
            b->PPcount--;
            if (b->PPcount <= 0) {
                b->PPcount = 0;
                b->PPrestore++;
                if (b->PPrestore >= 2) {
                    b->PPrestore = 2;
                    b->PP = dt->maxPP * 3 / 4;
                }
                else {
                    b->PP = dt->maxPP / 2;
                }

                siz = 2;
                if (base->id == 0) {
                    siz = 1;
                }

                effProtect(this, 1, siz);
                ccMenu->SetProtect(1, this);
            }
        }
    }

    if (flag <= 0 && game->area) {
        DispConditionEffect();
    }
}

void ccChar::ConditionTimeCount()
{
    ccCharParamElement* temp;
    ccCharParamElement* time;
    int t;
    if (!PC_IsFixedTick()) {
        return;
    }
    t = GetType();
    if (t & 7) {
        ccSpcParam* b = (ccSpcParam*)GetPersonality();

        temp = &b->temp;
        time = &b->time;
    }
    else if (t & 0x60) {
        ccEnemyParam* b = (ccEnemyParam*)GetPersonality();

        temp = &b->temp;
        time = &b->time;
    }
    else if (t & 0x80) {
        ccBossParam* b = (ccBossParam*)GetPersonality();

        temp = &b->temp;
        time = &b->time;
    }
    else {
        return;
    }

    if (time->battleAbility.pAtk > 0) {
        if (!--time->battleAbility.pAtk) {
            temp->battleAbility.pAtk = 0;
        }
    }
    else if (time->battleAbility.pAtk < 0) {
        time->battleAbility.pAtk = 0;
        temp->battleAbility.pAtk = 0;
    }

    if (time->battleAbility.pDef > 0) {
        if (!--time->battleAbility.pDef) {
            temp->battleAbility.pDef = 0;
        }
    }
    else if (time->battleAbility.pDef < 0) {
        time->battleAbility.pDef = 0;
        temp->battleAbility.pDef = 0;
    }

    if (time->battleAbility.pHit > 0) {
        if (!--time->battleAbility.pHit) {
            temp->battleAbility.pHit = 0;
        }
    }
    else if (time->battleAbility.pHit < 0) {
        time->battleAbility.pHit = 0;
        temp->battleAbility.pHit = 0;
    }

    if (time->battleAbility.mAtk > 0) {
        if (!--time->battleAbility.mAtk) {
            temp->battleAbility.mAtk = 0;
        }
    }
    else if (time->battleAbility.mAtk < 0) {
        time->battleAbility.mAtk = 0;
        temp->battleAbility.mAtk = 0;
    }

    if (time->battleAbility.mDef > 0) {
        if (!--time->battleAbility.mDef) {
            temp->battleAbility.mDef = 0;
        }
    }
    else if (time->battleAbility.mDef < 0) {
        time->battleAbility.mDef = 0;
        temp->battleAbility.mDef = 0;
    }

    if (time->battleAbility.mHit > 0) {
        if (!--time->battleAbility.mHit) {
            temp->battleAbility.mHit = 0;
        }
    }
    else if (time->battleAbility.mHit < 0) {
        time->battleAbility.mHit = 0;
        temp->battleAbility.mHit = 0;
    }

    if (time->attribute.soil > 0) {
        if (!--time->attribute.soil) {
            temp->attribute.soil = 0;
        }
    }
    else if (time->attribute.soil < 0) {
        time->attribute.soil = 0;
        temp->attribute.soil = 0;
    }

    if (time->attribute.water > 0) {
        if (!--time->attribute.water) {
            temp->attribute.water = 0;
        }
    }
    else if (time->attribute.water < 0) {
        time->attribute.water = 0;
        temp->attribute.water = 0;
    }

    if (time->attribute.fire > 0) {
        if (!--time->attribute.fire) {
            temp->attribute.fire = 0;
        }
    }
    else if (time->attribute.fire < 0) {
        time->attribute.fire = 0;
        temp->attribute.fire = 0;
    }

    if (time->attribute.wind > 0) {
        if (!--time->attribute.wind) {
            temp->attribute.wind = 0;
        }
    }
    else if (time->attribute.wind < 0) {
        time->attribute.wind = 0;
        temp->attribute.wind = 0;
    }

    if (time->attribute.thunder > 0) {
        if (!--time->attribute.thunder) {
            temp->attribute.thunder = 0;
        }
    }
    else if (time->attribute.thunder < 0) {
        time->attribute.thunder = 0;
        temp->attribute.thunder = 0;
    }

    if (time->attribute.dark > 0) {
        if (!--time->attribute.dark) {
            temp->attribute.dark = 0;
        }
    }
    else if (time->attribute.dark < 0) {
        time->attribute.dark = 0;
        temp->attribute.dark = 0;
    }

    if (condition.sleep > 0) {
        condition.sleep--;
    }
    else if (condition.sleep < 0) {
        condition.sleep = 0;
    }

    if (condition.confusion > 0) {
        condition.confusion--;
    }
    else if (condition.confusion < 0) {
        condition.confusion = 0;
    }

    if (condition.charm > 0) {
        condition.charm--;
    }
    else if (condition.charm < 0) {
        condition.charm = 0;
    }

    if (condition.paralysis > 0) {
        condition.paralysis--;
    }
    else if (condition.paralysis < 0) {
        condition.paralysis = 0;
    }

    if (condition.speed > 0) {
        if (!--condition.speed) {
            condition.speedValue = 1.0f;
        }
    }
    else if (condition.speed < 0) {
        condition.speed = 0;
        condition.speedValue = 1.0f;
    }

    int sv;

    if (condition.regeneHP) {
        condition.regeneHP--;
        if (!(condition.regeneHP % 60)) {
            sv = maxHP / 50;
            if (!sv) {
                sv = 1;
            }

            EntryAffect(this, 9, sv, 0, 0);
        }
    }

    if (condition.poison && ccMenu && ccMenu->CheckMenuType() == -1) {
        condition.poison--;
        if (!(condition.poison % 90)) {
            sv = 0;
            if ((t & 7) && static_cast<ccSpcChar*>(this)->noDeathFlag) {
                sv = -1;
            }

            if (!sv) {
                sv = maxHP / 100;
                if (!sv) {
                    sv = 1;
                }

                EntryAffect(this, 3, sv, 0, 0);
            }
        }
    }

    if (!condition.curse) {
        if (t & 7) {
            ccSpcChar* spc = (ccSpcChar*)this;

            if (spc->CheckSpRegeneSpeed()) {
                if (game->inBattle) {
                    if (!(ccSys->count % 60)) {
                        sv = maxSP / 50;
                        if (!sv) {
                            sv = 1;
                        }

                        SP += sv;
                    }
                }
                else {
                    if (!(ccSys->count % 60)) {
                        sv = maxSP / 20;
                        if (!sv) {
                            sv = 1;
                        }

                        SP += sv;
                    }
                }
            }
            else {
                if (game->inBattle) {
                    if (!(ccSys->count % 60)) {
                        sv = maxSP / 100;
                        if (!sv) {
                            sv = 1;
                        }

                        SP += sv;
                    }
                }
                else {
                    if (!(ccSys->count % 60)) {
                        sv = maxSP / 33;
                        if (!sv) {
                            sv = 1;
                        }

                        SP += sv;
                    }
                }
            }

            if (SP > maxSP) {
                SP = maxSP;
            }
        }
        else if (!(ccSys->count % 60)) {
            sv = maxSP / 50;
            if (!sv) {
                sv = 1;
            }

            SP += sv;
            if (SP > maxSP) {
                SP = maxSP;
            }
        }
    }

    if (condition.regeneSP) {
        condition.regeneSP--;
        if (!(condition.regeneSP % 60)) {
            sv = maxSP / 50;
            if (!sv) {
                sv = 1;
            }

            EntryAffect(this, 10, sv, 0, 0);
        }
    }

    if (condition.curse) {
        condition.curse--;
        if (!(condition.curse % 90)) {
            sv = maxSP / 100;
            if (!sv) {
                sv = 1;
            }

            EntryAffect(this, 4, sv, 0, 0);
        }
    }
}

void PC_NetBattleEffects(ccChar* c); // port/game/net_actions.cpp: another player's are as their game tells them

void ccChar::ConditionBattleEffect()
{
    int t;
    ccEquipment* eq;
    ccEquipmentParam* eqp;
    condition.drainHP = 0;
    condition.drainSP = 0;
    condition.critical = 0;
    condition.dying = 0;
    condition.invincible = 0;

    t = GetType();

    if (t & 7) {
        eq = &((ccSpcParam*)personality)->equipment;

        eqp = ccGetEquipHeadParam(eq->head);
        ccSetBeffToCondition(&condition, &eqp->beff);

        eqp = ccGetEquipBodyParam(eq->body);
        ccSetBeffToCondition(&condition, &eqp->beff);

        eqp = ccGetEquipArmParam(eq->arm);
        ccSetBeffToCondition(&condition, &eqp->beff);

        eqp = ccGetEquipLegParam(eq->leg);
        ccSetBeffToCondition(&condition, &eqp->beff);

        switch (((ccSpcParam*)personality)->job) {
        case 0:
            eqp = ccGetEquipWeapon1Param(eq->weapon);
            break;
        case 1:
            eqp = ccGetEquipWeapon2Param(eq->weapon);
            break;
        case 2:
            eqp = ccGetEquipWeapon3Param(eq->weapon);
            break;
        case 3:
            eqp = ccGetEquipWeapon4Param(eq->weapon);
            break;
        case 4:
            eqp = ccGetEquipWeapon5Param(eq->weapon);
            break;
        case 5:
            eqp = ccGetEquipWeapon6Param(eq->weapon);
            break;
        }
        ccSetBeffToCondition(&condition, &eqp->beff);
        PC_NetBattleEffects(this);
    }
    else if (t & 0x60) {
        ccEnemyParamData* dt = ccGetEnemyParam(base->id);
        ccSetBeffToCondition(&condition, &dt->beff);
    }
    else if (t & 0x80) {
        ccBossParamData* dt = ccGetBossParam(base->id);
        ccSetBeffToCondition(&condition, &dt->beff);
    }
}

void ccChar::ClearCondition()
{
    condition.curse = 0;
    condition.sleep = 0;
    condition.confusion = 0;
    condition.charm = 0;
    condition.poison = 0;
    condition.paralysis = 0;
    condition.regeneHP = 0;
    condition.regeneSP = 0;
    condition.speed = 0;
    condition.speedValue = 1.0f;

    condition.hold = 0;

    condition.drainHP = 0;
    condition.drainSP = 0;
    condition.critical = 0;
    condition.dying = 0;
    condition.invincible = 0;
}

void ccChar::ClearCondition(ccSpcParam* sp)
{
    ClearCondition();
    ccClearParamElement(&sp->temp);
    ccClearParamElement(&sp->time);
}

void ccChar::ClearCondition(ccEnemyParam* ep)
{
    ClearCondition();
    ccClearParamElement(&ep->temp);
    ccClearParamElement(&ep->time);
    ep->PP = 0;
    ep->PPcount = 0;
}

void ccStoreSpcCondition()
{
    for (int i = 0; i < 21; i++) {
        int id = ccSpcManager.CheckSpc(i);
        if (id >= 0) {
            ccChar* ch = ccSpcManager.registry[id].charPtr;
            if (ch) {
                ccStoreSpcConditionOne(ch);
            }
        }
    }
}

void ccStoreSpcConditionOne(ccChar* ch)
{
    ccStoreCondition* con;
    ccSpcParam* param;
    int i;

    con = storeCondition;

    param = (ccSpcParam*)ch->GetPersonality();
    i = ch->base->id;
    if (i < 0 || i >= imoq::kTotalCharacterCount) { // online, another player's member (an alias id): its state is the player's
        return;
    }
    con[i].condition = ch->condition;
    con[i].temp = param->temp;
    con[i].time = param->time;
    con[i].HP = ch->HP;
    con[i].SP = ch->SP;
    con[i].maxHP = ch->maxHP;
    con[i].maxSP = ch->maxSP;

    con[i].conditionNum = ch->conditionNum;
}

void ccRestoreSpcCondition(ccChar* ch)
{
    int i;
    ccStoreCondition* con;
    ccSpcParam* param;
    // Online, another player's member (an alias id, past the cast's 21): its state is the player's,
    // and nothing was stored for it (a scene's end, MenuClr, restores every registered character).
    if (ch->base->id < 0 || ch->base->id >= imoq::kTotalCharacterCount) {
        return;
    }

    if (game->area == 1 && game->GetField() == 13 && saveData->eventStatus[39] == 1) {
        ch->HP = ch->maxHP;
        ch->SP = ch->maxSP;
    }
    else {
        if (game->area != 0 && game->areaPrev != -1) {
            con = storeCondition;

            i = ch->base->id;

            param = (ccSpcParam*)ch->GetPersonality();
            ch->condition = con[i].condition;
            param->temp = con[i].temp;
            param->time = con[i].time;
            ch->HP = con[i].HP;
            ch->SP = con[i].SP;
            ch->maxHP = con[i].maxHP;
            ch->maxSP = con[i].maxSP;

            ch->conditionNum = con[i].conditionNum;
        }
    }
}

void PC_CondCleared(); // port/game/net_enemies.cpp: a server hears of it as a cure
void ccClearSpcCondition()
{
    int i;
    int id;
    int df;
    ccSpcChar* ch;
    ccCondition* con;
    ccSpcConditionEffectOFF();

    for (i = 0; i < 21; i++) {
        id = ccSpcManager.CheckSpc(i);
        if (id >= 0) {
            ch = ccSpcManager.GetCharPtr(id);
            if (ch) {
                con = ch->GetCondition();
                df = con->dead;

                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(0);

                ch->noDeathFlag = 1;

                ccDeleteCmnd(ch);

                ch->ClearCondition((ccSpcParam*)ch->personality);
                con->dead = df;
            }
        }
    }
    PC_CondCleared();
}

ccLevelUpTbl* PC_LevelUpTbl(int id); // port/game/body.cpp: a character's growth (a created Kite's: his class's)
int ccChar::CheckLevelUp()
{
    int c;
    ccLevelUpTbl* tbl;
    ccSpcParam* p;
    ccCharParamElement* elm;
    c = 0;
    tbl = PC_LevelUpTbl(base->id); // (the online branch's growth by class: port/game/body.cpp)
    p = (ccSpcParam*)personality;
    elm = &p->elm;

    while (base->exp >= imoq::kExpPerLevel) {
        base->exp -= imoq::kExpPerLevel;
        base->level++;

        ccAddBattleAbility(&elm->battleAbility, &tbl->battleAbility, imoq::kMaxStat, 0);
        ccAddAttribute(&elm->attribute, &tbl->attribute, imoq::kMaxStat, 0);
        ccAddTolerance(&elm->tolerance, &tbl->tolerance, imoq::kMaxStat, 0);

        p->maxHP += tbl->maxHP;
        p->maxSP += tbl->maxSP;
        if (p->maxHP <= 0) {
            p->maxHP = 1;
        }
        if (p->maxHP > imoq::kMaxHP) {
            p->maxHP = imoq::kMaxHP;
        }
        if (p->maxSP <= 0) {
            p->maxSP = 1;
        }
        if (p->maxSP > imoq::kMaxSP) {
            p->maxSP = imoq::kMaxSP;
        }
        maxHP = p->maxHP;
        maxSP = p->maxSP;
        HP += tbl->maxHP;
        SP += tbl->maxSP;
        if (HP > imoq::kMaxHP) {
            HP = imoq::kMaxHP;
        }
        if (SP > imoq::kMaxSP) {
            SP = imoq::kMaxSP;
        }

        c++;

        if (base->level >= imoq::kMaxLevel) {
            base->level = imoq::kMaxLevel;
            base->exp = 0;
            break;
        }
    }

    return c;
}

void ccChar::LevelDown()
{
    base->level--;
    ccLevelUpTbl* tbl;
    ccSpcParam* p;
    ccCharParamElement* elm;
    ccBattleAbility ba;
    ccAttribute atr;
    ccTolerance tol;
    if (base->level <= 0) {
        base->level = 1;
        return;
    }

    tbl = PC_LevelUpTbl(base->id); // (the online branch's growth by class: port/game/body.cpp)
    p = (ccSpcParam*)personality;
    elm = &p->elm;

    ba.pAtk = -tbl->battleAbility.pAtk;
    ba.pDef = -tbl->battleAbility.pDef;
    ba.pHit = -tbl->battleAbility.pHit;
    ba.pEva = -tbl->battleAbility.pEva;
    ba.mAtk = -tbl->battleAbility.mAtk;
    ba.mDef = -tbl->battleAbility.mDef;
    ba.mHit = -tbl->battleAbility.mHit;
    ba.mEva = -tbl->battleAbility.mEva;
    ccAddBattleAbility(&elm->battleAbility, &ba, imoq::kMaxStat, 0);

    atr.soil = -tbl->attribute.soil;
    atr.water = -tbl->attribute.water;
    atr.fire = -tbl->attribute.fire;
    atr.wind = -tbl->attribute.wind;
    atr.thunder = -tbl->attribute.thunder;
    atr.dark = -tbl->attribute.dark;
    ccAddAttribute(&elm->attribute, &atr, imoq::kMaxStat, 0);

    tol.spirit = -tbl->tolerance.spirit;
    tol.body = -tbl->tolerance.body;
    ccAddTolerance(&elm->tolerance, &tol, imoq::kMaxStat, 0);

    p->maxHP -= tbl->maxHP;
    p->maxSP -= tbl->maxSP;
    if (p->maxHP <= 0) {
        p->maxHP = 1;
    }
    if (p->maxHP > imoq::kMaxHP) {
        p->maxHP = imoq::kMaxHP;
    }
    if (p->maxSP <= 0) {
        p->maxSP = 1;
    }
    if (p->maxSP > imoq::kMaxSP) {
        p->maxSP = imoq::kMaxSP;
    }
    maxHP = p->maxHP;
    maxSP = p->maxSP;
    if (HP > p->maxHP) {
        HP = p->maxHP;
    }
    if (SP > p->maxSP) {
        SP = p->maxSP;
    }
}
void PC_UiCritical(ccChar* t); // port/game/ui_state.cpp
// port/game/oracle.cpp (IMOQ_ORACLE, docs/mmo-server.md, milestone 0): a hit's inputs, its random
// draws and its outcome, as a record a rules implementation outside the engine is checked against.
void PC_OracleDamageBegin(ccChar* by, ccChar* t, ccSkillParam* sk, float mag, int h);
void PC_OracleDamageEnd(ccChar* t, int dmg, int rec);
int PC_OracleRand(); // rand(), the draw recorded while a hit is traced
#define CC_DMG_RAND() PC_OracleRand()

int ccChar::CalcBattleDamage(ccChar* t, int s, float mag, int h)
{
    return CalcBattleDamage(t, ccGetSkillParam(s), mag, h);
}

int ccChar::CalcBattleDamage(ccChar* t, ccSkillParam* sk, float mag, int h)
{
    int dmg;
    int pdmg;
    int hit;
    int rec;
    int rectemp;
    ccAttribute* sat;
    int charType;
    ccBattleAbility* bbt;
    ccAttribute* bat;
    ccBattleAbility bbtd;
    ccAttribute batd;
    int npd;
    ccBattleAbility* tbt;
    ccBattleAbility* tbtElm;
    ccAttribute* tat;
    ccAttribute* tatElm;
    int adef;
    int exdef;
    int d0;
    int d1;
    int asodmg;
    int awadmg;
    int afidmg;
    int awidmg;
    int athdmg;
    int adadmg;

    if (ccCheckTarget(this) == 0) {
        return -1;
    }

    if (condition.dead != 0 && condition.dead != 1) {
        return -1;
    }

    if (ccCheckTarget(t) == 0) {
        return -1;
    }

    if (t->condition.dead) {
        return -1;
    }

    PC_OracleDamageBegin(this, t, sk, mag, h); // (port/game/oracle.cpp: the mmo-server's damage trace)
    dmg = -1;
    if (h < 0) {
        hit = CC_DMG_RAND() % 101;
    }
    else if (!h) {
        hit = 100;
    }
    else {
        hit = h;
        h = -1;
    }

    rec = 0;
    sat = &sk->attribute;
    charType = base->type;
    if (charType & 7) {
        bbt = &((ccSpcParam*)personality)->real.battleAbility;
        bat = &((ccSpcParam*)personality)->real.attribute;
    }
    else if (charType & 0x60) {
        bbt = &((ccEnemyParam*)personality)->real.battleAbility;
        bat = &((ccEnemyParam*)personality)->real.attribute;
    }
    else if (charType & 0x80) {
        bbt = &((ccBossParam*)personality)->real.battleAbility;
        bat = &((ccBossParam*)personality)->real.attribute;
    }
    else {
        bbt = &bbtd;
        bat = &batd;
        bbtd.pAtk = 0;
        bbtd.pHit = 999;
        bbtd.pDef = 0;
        bbtd.pEva = 0;
        bbtd.mAtk = 0;
        bbtd.mHit = 999;
        bbtd.mDef = 0;
        bbtd.mEva = 0;
        batd.soil = 0;
        batd.water = 0;
        batd.fire = 0;
        batd.wind = 0;
        batd.thunder = 0;
        batd.dark = 0;
        hit = 100;
    }

    npd = ((charType & 7) && static_cast<ccSpcChar*>(this)->noDeathFlag) || (ccMenu && ccMenu->forbid);

    charType = TypeOf(t);
    tbtElm = 0;
    tatElm = 0;
    adef = 0;
    exdef = 0;
    if (charType & 7) {
        tbt = &((ccSpcParam*)t->personality)->real.battleAbility;
        tat = &((ccSpcParam*)t->personality)->real.attribute;
    }
    else if (charType & 0x60) {
        tbt = &((ccEnemyParam*)t->personality)->real.battleAbility;
        tbtElm = &ccGetEnemyParam(t->base->id)->elm.battleAbility;
        tat = &((ccEnemyParam*)t->personality)->real.attribute;
        tatElm = &ccGetEnemyParam(t->base->id)->elm.attribute;
        exdef = ccGetEnemyParam(t->base->id)->Exdefense;
    }
    else if (charType & 0x80) {
        tbt = &BossParamOf(t)->real.battleAbility;
        tbtElm = &ccGetBossParam(t->base->id)->elm.battleAbility;
        tat = &((ccBossParam*)t->personality)->real.attribute;
        tatElm = &ccGetBossParam(t->base->id)->elm.attribute;
        exdef = ccGetBossParam(t->base->id)->Exdefense;
    }
    else {
        PC_OracleDamageEnd(t, -1, 0);
        return -1;
    }

    if (exdef) {
        if ((exdef & 1) && (sk->type & 1) && tbt->pDef >= tbtElm->pDef) {
            adef |= 1;
        }

        if ((exdef & 2) && (sk->type & 2) && tbt->mDef >= tbtElm->mDef) {
            adef |= 2;
        }

        if ((exdef & 0x4) && (sk->type & 0x4) && tat->soil >= tatElm->soil) {
            adef |= 0x4;
        }

        if ((exdef & 0x8) && (sk->type & 0x8) && tat->water >= tatElm->water) {
            adef |= 0x8;
        }

        if ((exdef & 0x10) && (sk->type & 0x10) && tat->fire >= tatElm->fire) {
            adef |= 0x10;
        }

        if ((exdef & 0x20) && (sk->type & 0x20) && tat->wind >= tatElm->wind) {
            adef |= 0x20;
        }

        if ((exdef & 0x40) && (sk->type & 0x40) && tat->thunder >= tatElm->thunder) {
            adef |= 0x40;
        }

        if ((exdef & 0x80) && (sk->type & 0x80) && tat->dark >= tatElm->dark) {
            adef |= 0x80;
        }

        if (exdef & 0x100) {
            adef = 0;
        }
    }

    asodmg = 0;
    awadmg = 0;
    afidmg = 0;
    awidmg = 0;
    athdmg = 0;
    adadmg = 0;
    if (sk->type & 1) {
        if (hit < 5) {
            dmg = -1;
        }
        else if (hit >= 95) {
            dmg = 1;
            hit = 100;
        }
        else {
            hit += (bbt->pHit + sk->hit - tbt->pEva * 2 / 3) / 10;
            if (hit < 50) {
                dmg = -1;
                if (hit < 0) {
                    hit = 0;
                }
            }
            else {
                dmg = 1;
                if (hit > 100) {
                    hit = 100;
                }
            }
        }

        if (dmg > 0) {
            if (!(adef & 0xFD)) {
                d0 = bbt->pAtk + sk->atk;
                d1 = tbt->pDef;
                if (d0 <= 0) {
                    d0 = 1;
                }

                if (d1 <= 0) {
                    d1 = 1;
                }

                dmg = d0 * d0 / (d1 * 2);
                dmg *= hit;
                dmg /= 100;
                if (dmg <= 0) {
                    dmg = 1;
                }

                if (sk->type & 0x4) {
                    if (sat->soil) {
                        d0 = (sat->soil + bat->soil) / 10;
                        d1 = tat->soil / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        asodmg = d0 * d0 / (d1 * 2);
                    }

                    if (asodmg < 0) {
                        asodmg = 0;
                    }
                    else if (tat->soil >= imoq::kMaxStat) {
                        rectemp = asodmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x8) {
                    if (sat->water) {
                        d0 = (sat->water + bat->water) / 10;
                        d1 = tat->water / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        awadmg = d0 * d0 / (d1 * 2);
                    }

                    if (awadmg < 0) {
                        awadmg = 0;
                    }
                    else if (tat->water >= imoq::kMaxStat) {
                        rectemp = awadmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x10) {
                    if (sat->fire) {
                        d0 = (sat->fire + bat->fire) / 10;
                        d1 = tat->fire / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        afidmg = d0 * d0 / (d1 * 2);
                    }

                    if (afidmg < 0) {
                        afidmg = 0;
                    }
                    else if (tat->fire >= imoq::kMaxStat) {
                        rectemp = afidmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x20) {
                    if (sat->wind) {
                        d0 = (sat->wind + bat->wind) / 10;
                        d1 = tat->wind / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        awidmg = d0 * d0 / (d1 * 2);
                    }

                    if (awidmg < 0) {
                        awidmg = 0;
                    }
                    else if (tat->wind >= imoq::kMaxStat) {
                        rectemp = awidmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x40) {
                    if (sat->thunder) {
                        d0 = (sat->thunder + bat->thunder) / 10;
                        d1 = tat->thunder / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        athdmg = d0 * d0 / (d1 * 2);
                    }

                    if (athdmg < 0) {
                        athdmg = 0;
                    }
                    else if (tat->thunder >= imoq::kMaxStat) {
                        rectemp = athdmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x80) {
                    if (sat->dark) {
                        d0 = (sat->dark + bat->dark) / 10;
                        d1 = tat->dark / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        adadmg = d0 * d0 / (d1 * 2);
                    }

                    if (adadmg < 0) {
                        adadmg = 0;
                    }
                    else if (tat->dark >= imoq::kMaxStat) {
                        rectemp = adadmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                dmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + dmg;
                dmg = dmg * sk->dmgRate / 100;
                dmg = (int)((float)dmg * mag);
                if (dmg > imoq::kMaxDamage) {
                    dmg = imoq::kMaxDamage;
                }
                dmg = PC_DebugDamage(this, t, dmg);
            }
            else {
                if (h < 0 && !(adef & ~0xFC)) {
                    ccParticleAttributeGuard(t, this);
                }

                dmg = 0;
            }

            if (h < 0 && saveData->plcol && !(adef & 0xFD)) {
                if (charType & 0x60) {
                    if (!ccCheckDrainEnemy(t->base->id)) {
                        ccEnemyParam* ep = EnemyParamOf(t);
                        ccEnemyParamData* epd = ccGetEnemyParam(t->base->id);

                        if (!ep->PPcount && ep->PP >= 0 && epd->maxPP >= 0 && !npd) {
                            if (!adef) {
                                d0 = bbt->pAtk + sk->atk;
                                d1 = epd->pDefPP;
                                if (d0 <= 0) {
                                    d0 = 1;
                                }

                                if (d1 <= 0) {
                                    d1 = 1;
                                }

                                pdmg = d0 * d0 / (d1 * 2);
                                pdmg *= hit;
                                pdmg /= 100;
                                if (pdmg <= 0) {
                                    pdmg = 1;
                                }

                                pdmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + pdmg;
                                pdmg = pdmg * sk->dmgRate / 100;
                                pdmg = (int)((float)pdmg * mag);
                                if (pdmg > imoq::kMaxDamage) {
                                    pdmg = imoq::kMaxDamage;
                                }
                            }
                            else {
                                pdmg = 0;
                            }

                            ep->PP += pdmg;
                            if (ep->PP >= epd->maxPP) {
                                ep->PP = epd->maxPP;
                                if (t->HP - dmg > 0 && !PC_NetServerProtect(t)) { // (an mmo server's enemy: its snapshot says, and shows it)
                                    ep->PPcount = 300;
                                    ep->PP = 0;
                                    effProtect(t, 0, -1);
                                    ccMenu->SetProtect(0, t);
                                }
                            }
                        }
                    }
                }
                else if (charType & 0x80) {
                    ccBossParam* ep = BossParamOf(t);
                    ccBossParamData* epd = ccGetBossParam(t->base->id);

                    if (!ep->PPcount && ep->PP >= 0 && epd->maxPP >= 0) {
                        if (!ep->PPcount && ep->PP >= 0 && epd->maxPP >= 0 && !npd) {
                            if (!adef) {
                                d0 = bbt->pAtk + sk->atk;
                                d1 = epd->pDefPP;
                                if (d0 <= 0) {
                                    d0 = 1;
                                }

                                if (d1 <= 0) {
                                    d1 = 1;
                                }

                                pdmg = d0 * d0 / (d1 * 2);
                                pdmg *= hit;
                                pdmg /= 80;
                                if (pdmg <= 0) {
                                    pdmg = 1;
                                }

                                pdmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + pdmg;
                                pdmg = pdmg * sk->dmgRate / 100;
                                if (pdmg > imoq::kMaxDamage) {
                                    pdmg = imoq::kMaxDamage;
                                }

                                pdmg = (int)((float)pdmg * mag);
                            }
                            else {
                                pdmg = 0;
                            }

                            ep->PP += pdmg;
                            if (ep->PP >= epd->maxPP && !PC_NetServerProtect(t)) { // (an mmo server's boss: its gauge says)
                                ep->PPcount = 300;
                                ep->PP = 0;
                                int siz = 2;
                                if (base->id == 0) {
                                    siz = 1;
                                }

                                effProtect(t, 0, siz);
                                ccMenu->SetProtect(0, t);
                            }
                        }
                    }
                }
            }

            if (h < 0 && !sk->cost && !(adef & 0xFD)) {
                ccCondition* con = GetCondition();

                if (con->critical && CC_DMG_RAND() % 100 <= con->critical) {
                    dmg += dmg;
                    ccParticleCritical(t);
                    PC_UiCritical(t); // (port/game/ui_state.cpp: the hit's number is a critical's)
                }

                if (con->dying && !(charType & 0x80)) {
                    // Risky Treasure checks the party member's weapon at the retail entRoot offset.
                    const bool rooted = (charType & 7) ? static_cast<ccSpcChar*>(t)->weaponPos[0] != nullptr : static_cast<ccEnemy*>(t)->entParam.entRoot != 0;
                    if (rooted && CC_DMG_RAND() % 100 <= con->dying) {
                        const int hp = t->HP * 3 / 4;
                        if (dmg < hp) {
                            dmg = hp;
                            ccParticleDying(t);
                        }
                    }
                }

                if (con->drainHP && CC_DMG_RAND() % 100 <= con->drainHP) {
                    int dhp = (dmg + 1) / 2;

                    if (t->HP < dmg) {
                        dhp = (t->HP + 1) / 2;
                    }

                    EntryAffect(t, 9, dhp, 0, 0);
                    effDrainCtrl(this, t, 0, 5, 5);
                }

                if (con->drainSP && CC_DMG_RAND() % 100 <= con->drainSP) {
                    int dsp = (dmg + 1) / 2;

                    if (t->HP < dmg) {
                        dsp = (t->HP + 1) / 2;
                    }

                    if (t->SP < dsp) {
                        dsp = t->SP;
                    }

                    EntryAffect(t, 10, dsp, 0, 0);
                    t->EntryAffect(this, 4, dsp, 0, 0);
                    effDrainCtrl(this, t, 1, 5, 5);
                }

                // Retail: target's flag, attacker's chance
                if (t->condition.invincible && CC_DMG_RAND() % 100 <= con->invincible) {
                    dmg = 0;
                    ccParticleNoDamage(t);
                }
            }
        }
    }
    else if (sk->type & 2) {
        if (hit < 5) {
            dmg = -1;
        }
        else if (hit >= 95) {
            dmg = 1;
            hit = 100;
        }
        else {
            hit += (bbt->mHit + sk->hit - tbt->mEva * 2 / 3) / 10;
            if (hit < 50) {
                dmg = -1;
                if (hit < 0) {
                    hit = 0;
                }
            }
            else {
                dmg = 1;
                if (hit > 100) {
                    hit = 100;
                }
            }
        }

        if (dmg > 0) {
            if (!(adef & 0xFE)) {
                d0 = bbt->mAtk + sk->atk;
                d1 = tbt->mDef;
                if (d0 <= 0) {
                    d0 = 1;
                }

                if (d1 <= 0) {
                    d1 = 1;
                }

                dmg = d0 * d0 / (d1 * 2);
                dmg *= hit;
                dmg /= 100;
                if (dmg <= 0) {
                    dmg = 1;
                }

                if (sk->type & 0x4) {
                    if (sat->soil) {
                        d0 = (sat->soil + bat->soil) / 10;
                        d1 = tat->soil / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        asodmg = d0 * d0 / (d1 * 2);
                    }

                    if (asodmg < 0) {
                        asodmg = 0;
                    }
                    else if (tat->soil >= imoq::kMaxStat) {
                        rectemp = asodmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x8) {
                    if (sat->water) {
                        d0 = (sat->water + bat->water) / 10;
                        d1 = tat->water / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        awadmg = d0 * d0 / (d1 * 2);
                    }

                    if (awadmg < 0) {
                        awadmg = 0;
                    }
                    else if (tat->water >= imoq::kMaxStat) {
                        rectemp = awadmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x10) {
                    if (sat->fire) {
                        d0 = (sat->fire + bat->fire) / 10;
                        d1 = tat->fire / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        afidmg = d0 * d0 / (d1 * 2);
                    }

                    if (afidmg < 0) {
                        afidmg = 0;
                    }
                    else if (tat->fire >= imoq::kMaxStat) {
                        rectemp = afidmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x20) {
                    if (sat->wind) {
                        d0 = (sat->wind + bat->wind) / 10;
                        d1 = tat->wind / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        awidmg = d0 * d0 / (d1 * 2);
                    }

                    if (awidmg < 0) {
                        awidmg = 0;
                    }
                    else if (tat->wind >= imoq::kMaxStat) {
                        rectemp = awidmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x40) {
                    if (sat->thunder) {
                        d0 = (sat->thunder + bat->thunder) / 10;
                        d1 = tat->thunder / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        athdmg = d0 * d0 / (d1 * 2);
                    }

                    if (athdmg < 0) {
                        athdmg = 0;
                    }
                    else if (tat->thunder >= imoq::kMaxStat) {
                        rectemp = athdmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                if (sk->type & 0x80) {
                    if (sat->dark) {
                        d0 = (sat->dark + bat->dark) / 10;
                        d1 = tat->dark / 10;
                        if (d0 <= 0) {
                            d0 = 1;
                        }

                        if (d1 <= 0) {
                            d1 = 1;
                        }

                        adadmg = d0 * d0 / (d1 * 2);
                    }

                    if (adadmg < 0) {
                        adadmg = 0;
                    }
                    else if (tat->dark >= imoq::kMaxStat) {
                        rectemp = adadmg / 10;
                        if (rectemp <= 0) {
                            rectemp = 1;
                        }

                        rec += rectemp;
                    }
                }

                dmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + dmg;
                dmg = dmg * sk->dmgRate / 100;
                dmg = (int)((float)dmg * mag);
                if (dmg > imoq::kMaxDamage) {
                    dmg = imoq::kMaxDamage;
                }
                dmg = PC_DebugDamage(this, t, dmg);
            }
            else {
                if (h < 0 && !(adef & ~0xFC)) {
                    ccParticleAttributeGuard(t, this);
                }

                dmg = 0;
            }

            if (h < 0 && saveData->plcol && !(adef & 0xFE)) {
                if (charType & 0x60) {
                    if (!ccCheckDrainEnemy(t->base->id)) {
                        ccEnemyParam* ep = EnemyParamOf(t);
                        ccEnemyParamData* epd = ccGetEnemyParam(t->base->id);

                        if (!ep->PPcount && ep->PP >= 0 && epd->maxPP >= 0 && !npd) {
                            if (!adef) {
                                d0 = bbt->mAtk + sk->atk;
                                d1 = epd->mDefPP;
                                if (d0 <= 0) {
                                    d0 = 1;
                                }

                                if (d1 <= 0) {
                                    d1 = 1;
                                }

                                pdmg = d0 * d0 / (d1 * 2);
                                pdmg *= hit;
                                pdmg /= 100;
                                if (pdmg <= 0) {
                                    pdmg = 1;
                                }

                                pdmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + pdmg;
                                pdmg = pdmg * sk->dmgRate / 100;
                                pdmg = (int)((float)pdmg * mag);
                                if (pdmg > imoq::kMaxDamage) {
                                    pdmg = imoq::kMaxDamage;
                                }
                            }
                            else {
                                pdmg = 0;
                            }

                            ep->PP += pdmg;
                            if (ep->PP >= epd->maxPP) {
                                ep->PP = epd->maxPP;
                                if (t->HP - dmg > 0 && !PC_NetServerProtect(t)) { // (an mmo server's enemy: its snapshot says, and shows it)
                                    ep->PPcount = 300;
                                    ep->PP = 0;
                                    effProtect(t, 0, -1);
                                    ccMenu->SetProtect(0, t);
                                }
                            }
                        }
                    }
                }
                else if (charType & 0x80) {
                    ccBossParam* ep = BossParamOf(t);
                    ccBossParamData* epd = ccGetBossParam(t->base->id);

                    if (!ep->PPcount && ep->PP >= 0 && epd->maxPP >= 0 && !npd) {
                        if (!adef) {
                            d0 = bbt->mAtk + sk->atk;
                            d1 = epd->mDefPP;
                            if (d0 <= 0) {
                                d0 = 1;
                            }

                            if (d1 <= 0) {
                                d1 = 1;
                            }

                            pdmg = d0 * d0 / (d1 * 2);
                            pdmg *= hit;
                            pdmg /= 80;
                            if (pdmg <= 0) {
                                pdmg = 1;
                            }

                            pdmg = asodmg + awadmg + afidmg + awidmg + athdmg + adadmg + pdmg;
                            pdmg = pdmg * sk->dmgRate / 100;
                            pdmg = (int)((float)pdmg * mag);
                            if (pdmg > imoq::kMaxDamage) {
                                pdmg = imoq::kMaxDamage;
                            }
                        }
                        else {
                            pdmg = 0;
                        }

                        ep->PP += pdmg;
                        if (ep->PP >= epd->maxPP && !PC_NetServerProtect(t)) { // (an mmo server's boss: its gauge says)
                            ep->PPcount = 300;
                            ep->PP = 0;
                            int siz = 2;
                            if (base->id == 0) {
                                siz = 1;
                            }

                            effProtect(t, 0, siz);
                            ccMenu->SetProtect(0, t);
                        }
                    }
                }
            }
        }
    }

    if (h < 0 && rec > 0) {
        ccEntryRecoveryReq(t, rec);
    }

    PC_OracleDamageEnd(t, dmg, rec);
    return dmg;
}

void ccChar::DispConditionEffect()
{
    int selectEffect;
    ccCharParamElement* temp = nullptr;
    ccCharParamElement* time = nullptr;
    selectEffect = -1;
    const int pcParty = (base->type & 7) != 0;
#define PC_FX(k) (!imoq_effect_hidden((k), pcParty))

    auto* cep = conditionEffect;

    if (condition.dead != 0 && condition.dead != 1) {
        killConditionEffect(cep);
        conditionEffect = nullptr;
        conditionNum = -1;
        return;
    }

    // Keep conditionNum in sync for tinting even when a mod hides the effect.
    int noEffect = imoq_hud_hidden(PC_HUD_CONDITION_EFFECTS) || ((base->type & 7) && imoq_hud_hidden(PC_HUD_PARTY_CONDITION_EFFECTS));
    if (noEffect && cep) {
        deleteConditionEffect(cep);
        conditionEffect = 0;
        cep = 0;
    }
    if ((base->type & 4) && (ccSpcConditionEffectSW() == 0 || (base->id == 0 && checkCameraType() == 1))) {
        if (cep) {
            deleteConditionEffect(cep);
            conditionEffect = 0;
            conditionNum = -1;
        }
        else {
            conditionNum = -1;
        }

        return;
    }

    if (condition.paralysis) {
        if (conditionNum == 1 && PC_FX(1)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(1)) {
            selectEffect = 1;
        }
    }
    if (condition.sleep) {
        if (conditionNum == 5 && PC_FX(5)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(5)) {
            selectEffect = 5;
        }
    }

    if (condition.confusion) {
        if (conditionNum == 4 && PC_FX(4)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(4)) {
            selectEffect = 4;
        }
    }

    if (condition.charm) {
        if (conditionNum == 3 && PC_FX(3)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(3)) {
            selectEffect = 3;
        }
    }

    if (condition.speed) {
        if (!(condition.speedValue <= 1.0f)) {
            if (conditionNum == 22 && PC_FX(22)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(22)) {
                selectEffect = 22;
            }
        }
        if (condition.speedValue < 1.0f) {
            if (conditionNum == 2 && PC_FX(2)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(2)) {
                selectEffect = 2;
            }
        }
    }

    if (base->type & 7) {
        ccSpcParam* spcP = (ccSpcParam*)GetPersonality();

        temp = &spcP->temp;
        time = &spcP->time;
    }
    else if (base->type & 0x60) {
        ccEnemyParam* enemyP = (ccEnemyParam*)GetPersonality();

        temp = &enemyP->temp;
        time = &enemyP->time;
    }
    else if (base->type & 0x80) {
        ccBossParam* enemyP = (ccBossParam*)GetPersonality();

        temp = &enemyP->temp;
        time = &enemyP->time;
    }

    if (time->battleAbility.pAtk) {
        if (temp->battleAbility.pAtk > 0) {
            if (conditionNum == 23 && PC_FX(23)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(23)) {
                selectEffect = 23;
            }
        }
        if (temp->battleAbility.pAtk < 0) {
            if (conditionNum == 7 && PC_FX(7)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(7)) {
                selectEffect = 7;
            }
        }
    }

    if (time->battleAbility.pDef) {
        if (temp->battleAbility.pDef > 0) {
            if (conditionNum == 24 && PC_FX(24)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(24)) {
                selectEffect = 24;
            }
        }
        if (temp->battleAbility.pDef < 0) {
            if (conditionNum == 8 && PC_FX(8)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(8)) {
                selectEffect = 8;
            }
        }
    }

    if (time->battleAbility.pHit) {
        if (temp->battleAbility.pHit > 0) {
            if (conditionNum == 25 && PC_FX(25)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(25)) {
                selectEffect = 25;
            }
        }
        if (temp->battleAbility.pHit < 0) {
            if (conditionNum == 9 && PC_FX(9)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(9)) {
                selectEffect = 9;
            }
        }
    }

    if (time->battleAbility.mAtk) {
        if (temp->battleAbility.mAtk > 0) {
            if (conditionNum == 26 && PC_FX(26)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(26)) {
                selectEffect = 26;
            }
        }
        if (temp->battleAbility.mAtk < 0) {
            if (conditionNum == 10 && PC_FX(10)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(10)) {
                selectEffect = 10;
            }
        }
    }

    if (time->battleAbility.mDef) {
        if (temp->battleAbility.mDef > 0) {
            if (conditionNum == 27 && PC_FX(27)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(27)) {
                selectEffect = 27;
            }
        }
        if (temp->battleAbility.mDef < 0) {
            if (conditionNum == 11 && PC_FX(11)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(11)) {
                selectEffect = 11;
            }
        }
    }

    if (time->battleAbility.mHit) {
        if (temp->battleAbility.mHit > 0) {
            if (conditionNum == 28 && PC_FX(28)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(28)) {
                selectEffect = 28;
            }
        }
        if (temp->battleAbility.mHit < 0) {
            if (conditionNum == 12 && PC_FX(12)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(12)) {
                selectEffect = 12;
            }
        }
    }

    if (time->attribute.soil) {
        if (temp->attribute.soil > 0) {
            if (conditionNum == 29 && PC_FX(29)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(29)) {
                selectEffect = 29;
            }
        }
        if (temp->attribute.soil < 0) {
            if (conditionNum == 13 && PC_FX(13)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(13)) {
                selectEffect = 13;
            }
        }
    }

    if (time->attribute.water) {
        if (temp->attribute.water > 0) {
            if (conditionNum == 30 && PC_FX(30)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(30)) {
                selectEffect = 30;
            }
        }
        if (temp->attribute.water < 0) {
            if (conditionNum == 14 && PC_FX(14)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(14)) {
                selectEffect = 14;
            }
        }
    }

    if (time->attribute.fire) {
        if (temp->attribute.fire > 0) {
            if (conditionNum == 31 && PC_FX(31)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(31)) {
                selectEffect = 31;
            }
        }
        if (temp->attribute.fire < 0) {
            if (conditionNum == 15 && PC_FX(15)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(15)) {
                selectEffect = 15;
            }
        }
    }

    if (time->attribute.wind) {
        if (temp->attribute.wind > 0) {
            if (conditionNum == 32 && PC_FX(32)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(32)) {
                selectEffect = 32;
            }
        }
        if (temp->attribute.wind < 0) {
            if (conditionNum == 16 && PC_FX(16)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(16)) {
                selectEffect = 16;
            }
        }
    }

    if (time->attribute.thunder) {
        if (temp->attribute.thunder > 0) {
            if (conditionNum == 33 && PC_FX(33)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(33)) {
                selectEffect = 33;
            }
        }
        if (temp->attribute.thunder < 0) {
            if (conditionNum == 17 && PC_FX(17)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(17)) {
                selectEffect = 17;
            }
        }
    }

    if (time->attribute.dark) {
        if (temp->attribute.dark > 0) {
            if (conditionNum == 34 && PC_FX(34)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(34)) {
                selectEffect = 34;
            }
        }
        if (temp->attribute.dark < 0) {
            if (conditionNum == 18 && PC_FX(18)) {
                goto keepEffect;
            }
            if (selectEffect == -1 && PC_FX(18)) {
                selectEffect = 18;
            }
        }
    }

    if (condition.regeneHP) {
        if (conditionNum == 20 && PC_FX(20)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(20)) {
            selectEffect = 20;
        }
    }

    if (condition.regeneSP) {
        if (conditionNum == 21 && PC_FX(21)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(21)) {
            selectEffect = 21;
        }
    }

    if (condition.poison) {
        if (conditionNum == 0 && PC_FX(0)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(0)) {
            selectEffect = 0;
        }
    }

    if (condition.curse) {
        if (conditionNum == 6 && PC_FX(6)) {
            goto keepEffect;
        }
        if (selectEffect == -1 && PC_FX(6)) {
            selectEffect = 6;
        }
    }

    if (conditionNum != -1) {
        killConditionEffect(cep);
        conditionEffect = 0;
        conditionNum = -1;
    }

    if (selectEffect == -1) {
        return;
    }
    conditionNum = selectEffect;

    goto createEffect;

keepEffect:
    if (cep) {
        if (conditionNum == cep->now) {
            return;
        }
        killConditionEffect(cep);
    }
createEffect:
    if (noEffect) {
        conditionEffect = 0;
        return;
    }

    conditionEffect = setConditionEffect(this);
#undef PC_FX
}

void ccChar::ClearConditionEffect()
{
    deleteConditionEffect(conditionEffect);
    conditionEffect = nullptr;
    conditionNum = -1;
}

int ccChar::CheckCharAttribute(int flag)
{
    ccAttribute* att;
    int mn;
    int an;

    if (TypeOf(this) & 4) {
        att = &ccGetCharParam(base->id)->elm.attribute;
    }
    else if (base->type & 0x60) {
        att = &ccGetEnemyParam(base->id)->elm.attribute;
    }
    else if (base->type & 0x80) {
        att = &ccGetBossParam(base->id)->elm.attribute;
    }
    else {
        return -1;
    }

    mn = att->soil;
    an = 2;
    if (mn < att->water) {
        mn = att->water;
        an = 3;
    }
    else if (mn == att->water) {
        an = -1;
    }

    if (mn < att->fire) {
        mn = att->fire;
        an = 4;
    }
    else if (mn == att->fire) {
        an = -1;
    }

    if (mn < att->wind) {
        mn = att->wind;
        an = 5;
    }
    else if (mn == att->wind) {
        an = -1;
    }

    if (mn < att->thunder) {
        mn = att->thunder;
        an = 6;
    }
    else if (mn == att->thunder) {
        an = -1;
    }

    if (mn < att->dark) {
        mn = att->dark;
        an = 7;
    }
    else if (mn == att->dark) {
        an = -1;
    }

    if (an >= 0 && flag) {
        if (an == 2) {
            an = 5;
        }
        else if (an == 5) {
            an = 2;
        }
        else if (an == 3) {
            an = 4;
        }
        else if (an == 4) {
            an = 3;
        }
        else if (an == 6) {
            an = 7;
        }
        else if (an == 7) {
            an = 6;
        }
    }

    return an;
}

void ccClearParamElement(ccCharParamElement* p)
{
    ccBattleAbility* bt;
    ccAttribute* at;
    ccTolerance* to;

    bt = &p->battleAbility;
    bt->pAtk = 0;
    bt->pDef = 0;
    bt->pHit = 0;
    bt->pEva = 0;
    bt->mAtk = 0;
    bt->mDef = 0;
    bt->mHit = 0;
    bt->mEva = 0;
    at = &p->attribute;
    at->soil = 0;
    at->water = 0;
    at->fire = 0;
    at->wind = 0;
    at->thunder = 0;
    at->dark = 0;
    to = &p->tolerance;
    to->spirit = 0;
    to->body = 0;
}

void ccAddParamElement(ccCharParamElement* d, ccCharParamElement* s, int limMax, int limMin)
{
    ccAddBattleAbility(&d->battleAbility, &s->battleAbility, limMax, limMin);
    ccAddAttribute(&d->attribute, &s->attribute, limMax, limMin);
    ccAddTolerance(&d->tolerance, &s->tolerance, limMax, limMin);
}

void ccAddBattleAbility(ccBattleAbility* d, ccBattleAbility* s, int limMax, int limMin)
{
    auto addClamped = [limMin, limMax](short& dst, short delta) { dst = static_cast<short>(std::clamp<int>(dst + delta, limMin, limMax)); };
    addClamped(d->pAtk, s->pAtk);
    addClamped(d->pDef, s->pDef);
    addClamped(d->pHit, s->pHit);
    addClamped(d->pEva, s->pEva);
    addClamped(d->mAtk, s->mAtk);
    addClamped(d->mDef, s->mDef);
    addClamped(d->mHit, s->mHit);
    addClamped(d->mEva, s->mEva);
}

void ccAddAttribute(ccAttribute* d, ccAttribute* s, int limMax, int limMin)
{
    auto addClamped = [limMin, limMax](short& dst, short delta) { dst = static_cast<short>(std::clamp<int>(dst + delta, limMin, limMax)); };
    addClamped(d->soil, s->soil);
    addClamped(d->water, s->water);
    addClamped(d->fire, s->fire);
    addClamped(d->wind, s->wind);
    addClamped(d->thunder, s->thunder);
    addClamped(d->dark, s->dark);
}

void ccAddTolerance(ccTolerance* d, ccTolerance* s, int limMax, int limMin)
{
    d->spirit = static_cast<short>(std::clamp<int>(d->spirit + s->spirit, limMin, limMax));
    d->body = static_cast<short>(std::clamp<int>(d->body + s->body, limMin, limMax));
}

void ccMulBattleAbility(ccBattleAbility* d, ccBattleAbility* s, int m)
{
    auto mulClamped = [m](short& dst, short step) { dst = static_cast<short>(std::clamp<int>(dst + step * m, 0, imoq::kMaxStat)); };
    mulClamped(d->pAtk, s->pAtk);
    mulClamped(d->pDef, s->pDef);
    mulClamped(d->pHit, s->pHit);
    mulClamped(d->pEva, s->pEva);
    mulClamped(d->mAtk, s->mAtk);
    mulClamped(d->mDef, s->mDef);
    mulClamped(d->mHit, s->mHit);
    mulClamped(d->mEva, s->mEva);
}

void ccMulAttribute(ccAttribute* d, ccAttribute* s, int m)
{
    auto mulClamped = [m](short& dst, short step) { dst = static_cast<short>(std::clamp<int>(dst + step * m, 0, imoq::kMaxStat)); };
    mulClamped(d->soil, s->soil);
    mulClamped(d->water, s->water);
    mulClamped(d->fire, s->fire);
    mulClamped(d->wind, s->wind);
    mulClamped(d->thunder, s->thunder);
    mulClamped(d->dark, s->dark);
}

void ccSetBeffToCondition(ccCondition* d, ccBattleEffect* s)
{
    if (d->drainHP < s->drainHP) {
        d->drainHP = s->drainHP;
    }
    if (d->drainSP < s->drainSP) {
        d->drainSP = s->drainSP;
    }
    if (d->critical < s->critical) {
        d->critical = s->critical;
    }
    if (d->dying < s->dying) {
        d->dying = s->dying;
    }
    if (d->invincible < s->invincible) {
        d->invincible = s->invincible;
    }
}

ccSpcParam* PC_NetCharParam(int id); // port/game/net_party.cpp: another player's record
ccSpcParam* PC_NetMemberParam(int id); // port/game/net_members.cpp: a cast id another player's party member is using
ccSpcParam* ccGetCharParam(int i)
{
    if (i >= 100) { // another player in the game's party menus
        return PC_NetCharParam(i);
    }
    ccSpcParam* p = PC_NetMemberParam(i);
    if (p) {
        return p;
    }
    return saveData->GetSpcParam(i);
}

ccEnemyParamData* ccGetEnemyParam(int i)
{
    return &enemyTbl[i].param;
}

ccNpcParam* ccGetNpcParam(int i)
{
    return &npcTbl[i].param;
}

ccGimmickParam* ccGetGimmickParam(int i)
{
    return &gimmickTbl[i].param;
}

ccSkillParam* ccGetSkillParam(int i)
{
    return &skillTbl[i];
}

ccItemParam* ccGetItemParam(int i)
{
    const int category = i >> 16;
    const int index = i & 0xFFFF;
    auto table = ccGetItemTable(category);
    return index < std::ssize(table) ? &table[index] : nullptr;
}

ccEquipmentParam* ccGetEquipHeadParam(int i)
{
    return ccGetEquipParam(6, i);
}

ccEquipmentParam* ccGetEquipBodyParam(int i)
{
    return ccGetEquipParam(7, i);
}

ccEquipmentParam* ccGetEquipArmParam(int i)
{
    return ccGetEquipParam(8, i);
}

ccEquipmentParam* ccGetEquipLegParam(int i)
{
    return ccGetEquipParam(9, i);
}

ccEquipmentParam* ccGetEquipWeapon1Param(int i)
{
    return ccGetEquipParam(0, i);
}

ccEquipmentParam* ccGetEquipWeapon2Param(int i)
{
    return ccGetEquipParam(1, i);
}

ccEquipmentParam* ccGetEquipWeapon3Param(int i)
{
    return ccGetEquipParam(2, i);
}

ccEquipmentParam* ccGetEquipWeapon4Param(int i)
{
    return ccGetEquipParam(3, i);
}

ccEquipmentParam* ccGetEquipWeapon5Param(int i)
{
    return ccGetEquipParam(4, i);
}

ccEquipmentParam* ccGetEquipWeapon6Param(int i)
{
    return ccGetEquipParam(5, i);
}

ccEquipmentParam* PC_AddedWeapon(int category, int id); // port/game/weapons.cpp: a mod's
ccEquipmentParam* ccGetEquipParam(int type, int i)
{
    auto table = ccGetEquipTable(type);
    return i >= 0 && static_cast<unsigned>(i) < table.size() ? &table[i] : PC_AddedWeapon(type, i);
}

ccEquipmentParam* ccGetEquipParam(int i)
{
    return ccGetEquipParam(i >> 16, i & 0xFFFF);
}

ccEquipmentParam* ccGetJobWeaponParam(int job, int i)
{
    return (job >= 0 && job < 6) ? ccGetEquipParam(job, i) : nullptr;
}

int ccGetJobWeaponCategory(int job)
{
    return (job >= 0 && job < 6) ? job : 0;
}

ccBossParamData* ccGetBossParam(int i)
{
    return &bossTbl[i];
}

void ccExpDistributor(short lv)
{
    saveData->erosion = std::max<short>(0, static_cast<short>(saveData->erosion - (ccSys->count % 3 + 2)));

    for (int i = 0; i < imoq::kTotalCharacterCount; ++i) {
        const int memberSlot = checkPartyMenberNum(i);
        if (memberSlot != -1) {
            ccChar* pc = ccPartyManager.GetMemberChar(memberSlot);
            if (!pc->condition.dead && pc->base->level < imoq::kMaxLevel) {
                const int dlv = std::clamp(lv - pc->base->level, -10, 10);
                const int exp = expCalcTbl[10 + dlv];
                pc->base->exp += exp;
                sceVu0FVECTOR pos;
                sceVu0CopyVector(pos, pc->pos);
                ccEntryFlyFontNewExp(19, exp, pos, pc);
            }
        }
        else if (saveData->IsPartyMember(i) && CheckPartyMemberExp(saveData, i)) {
            ccSpcParam* sp = saveData->GetSpcParam(i);
            if (sp->base.level < imoq::kMaxLevel) {
                const int dlv = std::clamp(lv - sp->base.level, -10, 10);
                const short exp = static_cast<short>(expCalcTbl[10 + dlv] * 60 / 100);
                sp->base.exp += exp;
            }
        }
    }
}

void ccHitMarkDisp(ccChar* v, ccChar* p)
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    sceVu0FVECTOR a;
    sceVu0FVECTOR b;
    short flip;
    if (!v || !ccCheckTarget(v)) {
        return;
    }

    if (!p || !ccCheckTarget(p)) {
        return;
    }

    sceVu0CopyVector(a, v->pos);
    a[2] += 0.5f * v->base->height;

    sceVu0CopyVector(b, p->pos);
    b[2] += 0.5f * p->base->height;

    sceVu0SubVector(pos, b, a);
    sceVu0Normalize(pos, pos);
    sceVu0ScaleVector(pos, pos, v->base->width);
    sceVu0AddVector(pos, pos, a);

    effHitMark(pos);

    ZeroVector(rot);
    v->hitFlip = (bool)(v->hitFlip ? 0 : 1);
    flip = v->hitFlip ? 0x1000 : -0x1000;
    rot[1] = DEG2RAD(flip);

    if (v == p) {
        sceVu0CopyVector(b, v->dirc);
        rot[2] = b[2];
    }
    else {
        sceVu0CopyVector(a, v->pos);
        a[2] = 0.0f;
        sceVu0CopyVector(b, p->pos);
        b[2] = 0.0f;
        sceVu0SubVector(b, b, a);
        rot[2] = DEG2RAD(RAD2DEG(atan2f(b[1], b[0])) + 0x4000);
    }

    effHitRing(pos, rot);

    if (v == p) {
        sceVu0CopyVector(b, v->dirc);
        rot[2] = b[2];
        if (v->hitFlip) {
            rot[2] = DEG2RAD(RAD2DEG(b[2]) - 0x4000);
        }
        else {
            rot[2] = DEG2RAD(RAD2DEG(b[2]) + 0x4000);
        }
    }
    else if (v->hitFlip) {
        rot[2] = atan2f(b[1], b[0]);
    }
    else {
        rot[2] = DEG2RAD(RAD2DEG(atan2f(b[1], b[0])) - 0x8000);
    }
    rot[0] = DEG2RAD(-0x1000);

    effHitPhoton(pos, rot);
}

void PC_OracleCondRoll(int ok);
int ccCheckConditionSkillSuccess(ccChar* t, int s)
{
    int ret;
    int charType;
    ccTolerance* tot;
    if (ccCheckTarget(t) == 0) {
        return 0;
    }

    ret = 1;

    // Unused

    charType = t->GetType();

    if (charType & 7) {
        tot = &((ccSpcParam*)t->personality)->real.tolerance;
    }
    else if (charType & 0x60) {
        tot = &((ccEnemyParam*)t->personality)->real.tolerance;
    }
    else if (charType & 0x80) {
        tot = &((ccBossParam*)t->personality)->real.tolerance;
    }
    else {
        return 0;
    }

    if ((unsigned int)(s - 156) <= 2 || (unsigned int)(s - 163) <= 2 || (unsigned int)(s - 169) <= 4 || s == 174) {
        if (tot->body >= 1000) {
            ret = 0;
        }
        else if (tot->body > rand() % 1000 + 100) {
            ret = 0;
        }
    }

    if ((unsigned int)(s - 159) <= 3 || (unsigned int)(s - 166) <= 1 || s == 168) {
        if (tot->spirit >= 1000) {
            ret = 0;
        }
        else if (tot->spirit > rand() % 1000 + 100) {
            ret = 0;
        }
    }

    PC_OracleCondRoll(ret); // port/game/oracle.cpp: the think record's "cs"
    return ret;
}

void ccSetLevelParam(ccSpcParam* p, int lvs)
{
    ccCharBaseParam* base;
    ccCharParamElement* elm;
    ccLevelUpTbl* tbl;
    int lv;
    int i;
    ccBattleAbility ba;
    ccAttribute atr;
    ccTolerance tol;
    base = &p->base;
    elm = &p->elm;
    tbl = PC_LevelUpTbl(base->id); // (the online branch's growth by class: port/game/body.cpp)

    lv = lvs - base->level;

    if (lv > 0) {
        ccMulBattleAbility(&elm->battleAbility, &tbl->battleAbility, lv);
        ccMulAttribute(&elm->attribute, &tbl->attribute, lv);
        elm->tolerance.spirit = static_cast<short>(std::clamp<int>(elm->tolerance.spirit + tbl->tolerance.spirit * lv, 0, imoq::kMaxStat));
        elm->tolerance.body = static_cast<short>(std::clamp<int>(elm->tolerance.body + tbl->tolerance.body * lv, 0, imoq::kMaxStat));
        p->maxHP += tbl->maxHP * lv;
        p->maxSP += tbl->maxSP * lv;
    }
    else if (lv < 0) {
        lv = -lv;
        for (i = 0; i < lv; i++) {
            base->level--;
            if (base->level <= 0) {
                base->level = 1;
                break;
            }

            ba.pAtk = -tbl->battleAbility.pAtk;
            ba.pDef = -tbl->battleAbility.pDef;
            ba.pHit = -tbl->battleAbility.pHit;
            ba.pEva = -tbl->battleAbility.pEva;
            ba.mAtk = -tbl->battleAbility.mAtk;
            ba.mDef = -tbl->battleAbility.mDef;
            ba.mHit = -tbl->battleAbility.mHit;
            ba.mEva = -tbl->battleAbility.mEva;
            ccAddBattleAbility(&elm->battleAbility, &ba, imoq::kMaxStat, 0);

            atr.soil = -tbl->attribute.soil;
            atr.water = -tbl->attribute.water;
            atr.fire = -tbl->attribute.fire;
            atr.wind = -tbl->attribute.wind;
            atr.thunder = -tbl->attribute.thunder;
            atr.dark = -tbl->attribute.dark;
            ccAddAttribute(&elm->attribute, &atr, imoq::kMaxStat, 0);

            tol.spirit = -tbl->tolerance.spirit;
            tol.body = -tbl->tolerance.body;
            ccAddTolerance(&elm->tolerance, &tol, imoq::kMaxStat, 0);

            p->maxHP -= tbl->maxHP;
            p->maxSP -= tbl->maxSP;
        }
    }
    p->maxHP = static_cast<short>(std::clamp<int>(p->maxHP, 1, imoq::kMaxHP));
    p->maxSP = static_cast<short>(std::clamp<int>(p->maxSP, 1, imoq::kMaxSP));
    base->level = lvs;
}
