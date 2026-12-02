
#include "math.h"
#include "portability.h"
#include "source/bosscam.h"
#include "source/camera.h"
#include "source/effect.h"
#include "source/mother.h"
#include "source/gamectrl.h"
#include "source/world_man.h"
#include "source/party.h"
#include "system/system.h"
#include "system/syslayer.h"
#include "system/thread.h"
#include "system/libccs.h"
#include "system/fade.h"
#include "system/sprite.h"
#include "source/calc.h"
#include "source/sndlib.h"
#include "source/player.h"
#include "string.h"
#include "stdlib.h"
#include "stdio.h"
#include "system/libhit.h"
#include "source/effect2.h"
#include "source/bosseff.h"
#include "source/skillparam.h"
#include "source/vector.h"
#include "source/enesub.h"
#include <iterator>
#include "imoq/text.h"

inline void ccCoord::SetMatrix_Pos(float* pos)
{
    sceVu0UnitMatrix(matrix);
    sceVu0TransMatrix(matrix, matrix, pos);
    matCalcSW = 1;
}

static inline void BindEffectClut(ccEff* effect, ccStream* stream, const char* name)
{
    effect->tex.clutChunk = static_cast<ccClutChunk*>(stream->GetChunkAdrsF(name, 0));
}

ccBossEffManager* _g_bossEffManager;
ccBossCam* ccIBossEff::cmn_bossCam;

CINEMASKILLNAME_T _g_cinemaSkillName[76] = {
    { 0, 0, 0 },
    { 0, 0, 0 },
    { "x11", 0, 0 },
    { "x11", 0, 0 },
    { 0, 0, 0 },
    { "x21", "TEX_ini_skl", 0 },
    { "x21", "TEX_ini_skl", 1 },
    { "x21", "TEX_ini_skl", 2 },
    { "x21", "TEX_ini_skl", 3 },
    { "x31", "TEX_mei_skl", 0 },
    { "x31", "TEX_mei_skl", 1 },
    { 0, 0, 0 },
    { 0, 0, 0 },
    { 0, 0, 0 },
    { "x41", "TEX_fid_skl", 0 },
    { "x41", "TEX_fid_skl", 1 },
    { "x41", "TEX_fid_skl", 2 },
    { "x41", "TEX_fid_skl", 3 },
    { "x51", 0, 0 },
    { "x51", "TEX_gol_skl", 0 },
    { "x51", 0, 1 },
    { "x61", "TEX_mah_skl", 0 },
    { "x61", 0, 0 },
    { 0, 0, 0 },
    { 0, 0, 0 },
    { "x71", "TEX_tal_skl", 0 },
    { "x71", 0, 0 },
    { 0, 0, 0 },
    { 0, 0, 0 },
    { "x81", "TEX_col_skl", 0 },
    { "x81", "TEX_col_skl", 1 },
    { "x81", 0, 0 },
    { 0, "TEX_kbi_skl", 0 },
    { 0, "TEX_kbi_skl", 1 },
    { 0, "TEX_kbi_skl", 2 },
    { 0, 0, -1 },
    { 0, "TEX_kbi_skl", 1 },
    { 0, "TEX_kbi_skl", 0 },
    { 0, "TEX_kbi_skl", 2 },
    { 0, 0, -1 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 1 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 8 },
    { 0, "TEX_kbi_skl", 0 },
    { 0, "TEX_kbi_skl", 0 },
    { 0, "TEX_kbi_skl", 2 },
    { 0, 0, -1 },
    { 0, "TEX_kbi_skl", 3 },
    { "x81", "TEX_col_skl", 2 },
    { "x81", "TEX_col_skl", 3 },
    { "x81", "TEX_col_skl", 4 },
    { "x81", 0, 0 },
    { "x81", 0, 0 },
    { "x71", 0, 0 },
    { 0, "TEX_kbi_skl", 4 },
    { 0, "TEX_kbi_skl", 5 },
    { "x41", "TEX_fid_skl", 4 },
    { "x41", "TEX_fid_skl", 5 },
    { "x41", "TEX_fid_skl", 6 },
    { "x41", "TEX_fid_skl", 7 },
    { "x51", "TEX_gol_skl", 2 },
    { "x61", "TEX_mah_skl", 1 },
    { "x21", "TEX_ini_skl", 4 },
    { "x04", "TEX_kbi_skl", 6 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
    { 0, "TEX_kbi_skl", 7 },
};

// Names of the skills a field's boss shares with the player characters
static CINEMASKILLNAME_T _g_cinemaSkillNameF2[20] = {
    { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 },
    { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 },
    { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 }, { "x21", 0, 0 },
};
static CINEMASKILLNAME_T _g_cinemaSkillNameF4[8] = {
    { "x41", "TEX_fid_skl", 8 },  { "x41", "TEX_fid_skl", 9 },  { "x41", "TEX_fid_skl", 10 }, { "x41", "TEX_fid_skl", 11 },
    { "x41", "TEX_fid_skl", 12 }, { "x41", "TEX_fid_skl", 13 }, { "x41", "TEX_fid_skl", 14 },
};
static CINEMASKILLNAME_T _g_cinemaSkillNameF5[8] = {
    { "x51", "TEX_gol_skl", 3 }, { "x51", "TEX_gol_skl", 4 }, { "x51", "TEX_gol_skl", 5 }, { "x51", "TEX_gol_skl", 6 },
    { "x51", "TEX_gol_skl", 7 }, { "x51", "TEX_gol_skl", 8 }, { "x51", "TEX_gol_skl", 9 }, { "x51", "TEX_gol_skl", 10 },
};
static CINEMASKILLNAME_T _g_cinemaSkillNameF6[5] = {
    { "x61", "TEX_mah_skl", 2 }, { "x61", "TEX_mah_skl", 3 }, { "x61", "TEX_mah_skl", 4 }, { "x61", "TEX_mah_skl", 5 }, { "x61", "TEX_mah_skl", 6 },
};
static CINEMASKILLNAME_T _g_cinemaSkillNameF7[5] = {
    { "x71", "TEX_tal_skl", 2 }, { "x71", "TEX_tal_skl", 3 }, { "x71", "TEX_tal_skl", 4 }, { "x71", "TEX_tal_skl", 5 }, { "x71", "TEX_tal_skl", 6 },
};
static CINEMASKILLNAME_T _g_cinemaSkillNameF8[4] = {
    { "x81", "TEX_col_skl", 5 },
    { "x81", "TEX_col_skl", 6 },
    { "x81", "TEX_col_skl", 7 },
};

static inline void SetObjBlendType(ccObj* obj, int type)
{
    ccModel* model = obj->model;

    if (model) {
        *reinterpret_cast<ulong*>(&model->alpha) = alphaBlendTbl[type];
        if (type == 0) {
            model->SetRenderState(CCRS_ZWRITEENABLE, 1);
            model->flag &= ~0x20;
        }
        else {
            model->SetRenderState(CCRS_ZWRITEENABLE, 0);
            model->flag |= 0x20;
        }
    }
}

static inline void GetVelocityToward(float* velocity, float* pos, float* target, float speed)
{
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR targetP;

    ccTransPosW2P(posP, pos);
    ccTransPosW2P(targetP, target);
    sceVu0UnitMatrix(mat);
    ClearVector(offset);
    offset[0] = speed;
    sceVu0RotMatrixY(mat, mat, atan2f(posP[2] - targetP[2], ccGetDist(posP, targetP)));
    sceVu0RotMatrixZ(mat, mat, ccGetDirc(posP, targetP));
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(velocity, mat, offset);
}

static inline void FadeBlurScale(HellSpecialExpress* effect, float scale)
{
    if (scale >= 1.0f) {
        scale -= 0.001f;
        effect->HellDataSet.blur->m_scale = scale;
    }
}

static inline bool CanFadeBlur(unsigned int abgr)
{
    return abgr >= 0x30808080;
}

static inline void FadeBlurColor(HellSpecialExpress* effect, unsigned int abgr)
{
    abgr -= 0x1000000;
    effect->HellDataSet.blur->m_abgr = abgr;
}

static inline int RegisterBossEff(ccIBossEff* eff)
{
    auto& tbl = _g_bossEffManager->m_effTbl;
    for (unsigned int i = 0; i < tbl.size(); ++i) {
        if (!tbl[i]) {
            tbl[i] = eff;
            return static_cast<int>(i);
        }
    }
    tbl.push_back(eff);
    return static_cast<int>(tbl.size() - 1);
}

// A boss's player skill takes its name from the field's table
static CINEMASKILLNAME_T* FieldSkillName(int skillID)
{
    CINEMASKILLNAME_T* name = 0;
    int index;

    if (game->field == 2) {
        switch (skillID) {
        case 0x9C:
            index = 0;
            break;
        case 0x9D:
            index = 1;
            break;
        case 0x9E:
            index = 2;
            break;
        case 0x9F:
            index = 3;
            break;
        case 0xA0:
            index = 4;
            break;
        case 0xA1:
            index = 5;
            break;
        case 0xA2:
            index = 6;
            break;
        case 0xA3:
            index = 7;
            break;
        case 0xA4:
            index = 8;
            break;
        case 0xA5:
            index = 9;
            break;
        case 0xA6:
            index = 10;
            break;
        case 0xA7:
            index = 11;
            break;
        case 0xA8:
            index = 12;
            break;
        case 0xA9:
            index = 13;
            break;
        case 0xAA:
            index = 14;
            break;
        case 0xAB:
            index = 15;
            break;
        case 0xAC:
            index = 16;
            break;
        case 0xAD:
            index = 17;
            break;
        case 0xAE:
            index = 18;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF2[index];
        }
    }
    else if (game->field == 4) {
        switch (skillID) {
        case 0x9D:
            index = 0;
            break;
        case 0x9E:
            index = 1;
            break;
        case 0xA0:
            index = 2;
            break;
        case 0xE3:
            index = 3;
            break;
        case 0xDB:
            index = 4;
            break;
        case 0xCB:
            index = 5;
            break;
        case 0x103:
            index = 6;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF4[index];
        }
    }
    else if (game->field == 5) {
        switch (skillID) {
        case 0xC8:
            index = 0;
            break;
        case 0xD4:
            index = 1;
            break;
        case 0xE8:
            index = 2;
            break;
        case 0x108:
            index = 3;
            break;
        case 0x9D:
            index = 4;
            break;
        case 0x9E:
            index = 5;
            break;
        case 0x9F:
            index = 6;
            break;
        case 0xA0:
            index = 7;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF5[index];
        }
    }
    else if (game->field == 6) {
        switch (skillID) {
        case 0xE4:
            index = 0;
            break;
        case 0xDC:
            index = 1;
            break;
        case 0xCC:
            index = 2;
            break;
        case 0x104:
            index = 3;
            break;
        case 0xA1:
            index = 4;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF6[index];
        }
    }
    else if (game->field == 7) {
        switch (skillID) {
        case 0x9D:
            index = 0;
            break;
        case 0x9E:
            index = 1;
            break;
        case 0xA0:
            index = 2;
            break;
        case 0x114:
            index = 3;
            break;
        case 0x11C:
            index = 4;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF7[index];
        }
    }
    else if (game->field == 8) {
        switch (skillID) {
        case 0xFC:
            index = 0;
            break;
        case 0x9D:
            index = 1;
            break;
        case 0xF4:
            index = 2;
            break;
        default:
            index = -1;
            break;
        }
        if (index != -1) {
            name = &_g_cinemaSkillNameF8[index];
        }
    }

    if (name && (!name->ccsName || !name->texName)) {
        return 0;
    }

    return name;
}

void ccBoss03BlurParamCB(float* s, float* r, unsigned int* abgr)
{
    static float blurRad = 0.0f;
    blurRad += 0.10471976f * PC_DtScale();
    if (blurRad > 3.1415927f) {
        blurRad -= 6.2831855f;
    }

    *s = 1.0f + 0.01f * sinf(blurRad);
    *r = 3.1415927f * (sinf(blurRad) / 1800.0f);
    *abgr = 0x48808080;
}

void ccBossBlur::Main()
{
    int scaleEnd;
    int rotEnd;
    if (!m_exit) {
        if (m_func && m_enabled) {
            m_func(&m_scale, &m_rot, &m_abgr);
        }

        if (!m_enabled) {
            float dt = PC_DtScale();
            scaleEnd = 0;
            rotEnd = 0;

            if (m_endScale < 1.0f) {
                m_scale += ((1.0f - m_endScale) / 30.0f) * dt;
                if (m_scale > 1.0f) {
                    m_scale = 1.0f;
                    scaleEnd = 1;
                }
            }
            else {
                m_scale -= ((m_endScale - 1.0f) / 30.0f) * dt;
                if (m_scale < 1.0f) {
                    m_scale = 1.0f;
                    scaleEnd = 1;
                }
            }

            m_rot += (-m_endRot / 30.0f) * dt;
            if (m_endRot < 0.0f && m_rot > 0.0f) {
                m_rot = 0.0f;
                rotEnd = 1;
            }
            else if (m_endRot > 0.0f && m_rot < 0.0f) {
                m_rot = 0.0f;
                rotEnd = 1;
            }

            if (scaleEnd && rotEnd) {
                m_exit = 1;
            }
        }

        m_bs->SetReflex(m_scale, m_rot, m_abgr);
        m_bs->MakePacket(m_setLayer);
    }
}

void ccThBossEffectDelete(void* data)
{
    delete (ccBossEffManager*)data;
    _g_bossEffManager = 0;
}

inline void SetThreadCleanup(ccTscb* thread, void (*function)(void*), void* data)
{
    thread->func = function;
    thread->tmng = data;
}

void ccThBossEffect(void* data)
{
    ccTscb* tsm = static_cast<ccTscb*>(data);

    _g_bossEffManager = new ccBossEffManager;
    tsm->name = "BOSS EFFECT";
    SetThreadCleanup(tsm, ccThBossEffectDelete, _g_bossEffManager);
    while (1) {
        tsm->Breath(1);

        _g_bossEffManager->Draw();
    }
}

ccIBossEff* ccGetBossEffAdrs(int n)
{
    if (!_g_bossEffManager || n < 0 || static_cast<unsigned int>(n) >= _g_bossEffManager->m_effTbl.size()) {
        return nullptr;
    }
    return _g_bossEffManager->m_effTbl[n];
}

ccBossEffManager::ccBossEffManager()
{
    m_bInitialized = 0;
    m_effTbl.reserve(64);
    m_cinema = new ccBossEffCinemaFade(0);
    Init();
}

ccBossEffManager::~ccBossEffManager()
{
    Release();

    delete m_cinema;
}

void ccBossEffManager::Init()
{
    Release();
    m_bInitialized = 1;
}

void ccBossEffManager::Draw()
{
    worldman->SetActiveLayer(3);

    for (unsigned int i = 0; i < m_effTbl.size(); ++i) {
        ccIBossEff* eff = m_effTbl[i];
        if (!eff) {
            continue;
        }
        if (!eff->m_bEnabled) {
            // Bosses poll m_bEnabled on ticks through a kept pointer: a finished effect stays until a tick frame has passed.
            if (PC_DynamicTimestepActive() && !eff->pcReapTick) {
                eff->pcReapTick = PC_IsFixedTick();
                continue;
            }
            delete eff;
            m_effTbl[i] = nullptr;
        }
        else {
            eff->Draw();
        }
    }

    while (!m_effTbl.empty() && m_effTbl.back() == nullptr) {
        m_effTbl.pop_back();
    }

    worldman->SetActiveLayer(5);

    m_blur.Main();

    m_cinema->Draw();
}

void ccBossEffManager::OnCinemaMode(int skillID)
{
    int mode = m_cinema->GetCineMode();

    if (mode != 2 && mode != 3 && mode != 1 && !checkPartyAnnihilation() && !compulsionGameOver) {
        m_cinema->CinemaOn(skillID);
    }
}

void ccBossEffManager::OnCinemaModeSkill(int skillID)
{
    int mode = m_cinema->GetCineMode();

    if (mode != 2 && mode != 3 && mode != 1 && !checkPartyAnnihilation() && !compulsionGameOver) {
        m_cinema->CinemaOnSkill(skillID);
    }
}

void ccBossEffManager::OffCinemaMode()
{
    int mode = m_cinema->GetCineMode();

    if (mode != 4 && mode != 5 && mode != 0) {
        m_cinema->CinemaOff();
    }
}

void ccBossEffManager::Release()
{
    if (m_bInitialized == 1) {
        DeleteAllEffects();
    }

    m_bInitialized = 0;
}

void ccBossEffManager::DeleteAllEffects()
{
    for (auto* eff : m_effTbl) {
        delete eff;
    }
    m_effTbl.clear();
}

unsigned char ccBossEffManager::IsEnabledEffect(ccIBossEff* eff)
{
    if (!eff) {
        return 0;
    }
    if (IsValidAdrs(eff) && eff->m_bEnabled) {
        return 1;
    }
    return 0;
}

unsigned char ccBossEffManager::IsValidAdrs(ccIBossEff* eff)
{
    if (!eff) {
        return 0;
    }
    for (auto* entry : m_effTbl) {
        if (entry == eff) {
            return 1;
        }
    }
    return 0;
}

ccBossEffEruption::ccBossEffEruption(float* pos, short tex)
{
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* pp;
    ccParticleForceFieldParam* ff;
    sceVu0FVECTOR offset;

    pp = &g_eruptionGenerator;
    ff = g_eruptionForceField;
    gp = new ccParticleGenerator(pp, ff, ff + 1, 0, 0);
    sceVu0CopyVector(gp->pos, pos);
    ClearVector(offset);
    sceVu0CopyVector(gp->offset, offset);
    gp->pTexMod = tex;
    startParticleGenerator(gp);
}

ccEffSamonRing::~ccEffSamonRing()
{
    delete EffCmp;
}

void ccEffSamonRing::SetModel(int Mode)
{
    switch (Mode) {
    case 0x20:
    case 0xA1:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030";
        break;
    case 0xA2:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c1";
        break;
    case 0xA3:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c2";
        break;
    case 0xA4:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c3";
        break;
    case 0xA5:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c4";
        break;
    case 0xA6:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c5";
        break;
    case 0xA7:
        CMPSTR = "CMP_x030";
        CLUT = "CLT_x030";
        CLUTSTR = "CLT_x030c6";
        break;

    case 0x21:
    case 0xA8:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031";
        break;
    case 0xA9:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c1";
        break;
    case 0xAA:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c2";
        break;
    case 0xAB:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c3";
        break;
    case 0xAC:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c4";
        break;
    case 0xAD:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c5";
        break;
    case 0xAE:
        CMPSTR = "CMP_x031";
        CLUT = "CLT_x031";
        CLUTSTR = "CLT_x031c6";
        break;

    case 0x22:
        CMPSTR = "CMP_x032";
        break;

    case 0x23:
    case 0xAF:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033";
        break;

    case 0xB0:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c1";
        break;

    case 0xB1:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c2";
        break;

    case 0xB2:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c3";
        break;

    case 0xB3:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c4";
        break;

    case 0xB4:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c5";
        break;

    case 0xB5:
        CMPSTR = "CMP_x033";
        CLUT = "CLT_x033";
        CLUTSTR = "CLT_x033c6";
        break;

    case 0x2A:
    case 0xBE:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037";
        break;

    case 0xBF:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c1";
        break;

    case 0xC0:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c2";
        break;

    case 0xC1:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c3";
        break;

    case 0xC2:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c4";
        break;

    case 0xC3:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c5";
        break;

    case 0xC4:
        CMPSTR = "CMP_x037";
        CLUT = "CLT_x037";
        CLUTSTR = "CLT_x037c6";
        break;

    case 0x2B:
    case 0xC5:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003";
        break;

    case 0xC6:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c1";
        break;

    case 0xC7:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c2";

        break;

    case 0xC8:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c3";

        break;

    case 0xC9:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c4";

        break;

    case 0xCA:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c5";

        break;

    case 0xCB:
        CMPSTR = "CMP_x038";
        CLUT = "CLT_x003";
        CLUTSTR = "CLT_x003c6";
        break;
    }

    CCSSTR = "particle";
    if (((Mode >= 0xA1) && (Mode <= 0xA7)) || ((Mode >= 0xAF) && (Mode <= 0xB5)) || ((Mode >= 0xBE) && (Mode <= 0xC4)) || ((Mode >= 0xC5) && (Mode <= 0xCB))) {
        CCSSTR = "xeffect";
    }
}

ccEffSamonRing::ccEffSamonRing(float* VP, float* VR, float* VS, int Mode)
{
    ccClutChunk* tempChunk;
    ccClutChunk* old;
    EnyFlg = 0;
    Flg = 0;

    Transparency = 1.0f;
    Tpoint = 0.05f;

    CLUTSTR = 0;

    SetModel(Mode);

    Effccsc = ccStream::GetCCSAdrs(CCSSTR);
    EffCmp = new ccClump(Effccsc, CMPSTR);

    if (CLUTSTR) {
        EffCmp->Duplicate(0x2000);

        tempChunk = (ccClutChunk*)GetChunk(Effccsc, CLUTSTR);

        old = (ccClutChunk*)GetChunk(Effccsc, CLUT);
        EffCmp->ChangeClut(tempChunk, old);
    }

    sceVu0CopyVector(Pos, VP);
    sceVu0CopyVector(Rot, VR);
    sceVu0CopyVector(Scale, VS);

    Spoint[0] = Spoint[1] = Spoint[2] = Spoint[3] = 0.5f;

    m_bEnabled = 1;
}

void ccEffSamonRing::Draw()
{
    if (!EnyFlg) {
        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
    }
    else {
        float dt = PC_DtScale();
        Scale[0] += Spoint[0] * dt;
        Scale[1] += Spoint[1] * dt;
        Scale[2] += Spoint[2] * dt;

        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
        EffCmp->SetTransparency(Transparency);
        Transparency -= Tpoint * dt;
    }

    if (Transparency < 0.0f) {
        m_bEnabled = 0;
    }

    EffCmp->Draw();
}

void ccEffSamonRing::BurstScale(float* scale)
{
    sceVu0CopyVector(Spoint, scale);
}

void ccEffSamonRing::BurstTransparency(float trans)
{
    Tpoint = trans;
}

void ccEffSamonRing::SetPosRot(float* pos, float* rot)
{
    sceVu0CopyVector(Rot, rot);
    sceVu0CopyVector(Pos, pos);
}

ccBossEffIceMissile::~ccBossEffIceMissile()
{
    if (EffCmp) {
        delete EffCmp;
    }
    if (EffEobj) {
        delete EffEobj;
    }
    if (EffAnm) {
        delete EffAnm;
    }
    if (EffAnm2) {
        delete EffAnm2;
    }
}

static inline void SetSyncRot(ccParticleGenerator* gp, float* rot)
{
    gp->syncRot = rot;
}

ccBossEffIceMissile::ccBossEffIceMissile(sceVu0FVECTOR* vec, int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam)
{
    const char* CMPSTR;

    t = 0.0f;
    EnyFlg = 0;
    NO = ModelFlg;

    m_cbFunc = func;

    EffEobj = 0;
    EffAnm = 0;
    EffAnm2 = 0;
    Transparency = 1.0f;

    bossCam = Cam;

    ClearVector(Scale);
    ClearVector(Rot);

    sceVu0CopyVector(Vec1, vec[0]);
    sceVu0CopyVector(Vec2, vec[1]);
    sceVu0CopyVector(Vec3, vec[2]);
    sceVu0CopyVector(Vec4, vec[3]);

    CMPSTR = "CMP_x202a";

    Effccsc = ccStream::GetCCSAdrs("particle");
    EffCmp = new ccClump(Effccsc, CMPSTR);

    const char* nameTbl[4] = { "OBJ_x048", "OBJ_x049", "OBJ_x050", "OBJ_x051" };

    const char* cltTbl[4] = { "CLT_x048", "CLT_x049", "CLT_x050", "CLT_x051" };
    char buff[32];
    ccClutChunk* clut;
    ccObj* obj;
    int i;

    if (NO == 1) {
        EffAnm2 = new ccAnm;
        EffAnm2->SetAnm(Effccsc, "ANM_x305", 0);

        for (i = 0; i < std::ssize(nameTbl); i++) {
            obj = (ccObj*)GetSubst(EffAnm2, nameTbl[i]);
            imoq::CopyText(buff, cltTbl[i]);
            imoq::AppendText(buff, "c1");
            clut = static_cast<ccClutChunk*>(Effccsc->GetChunkAdrsF(buff, 0));
            obj->Duplicate(0x2000);
            if (obj->model) {
                obj->model->ChangeClut(clut, static_cast<ccClutChunk*>(0));
            }
        }

        Effccsc = ccStream::GetCCSAdrs("xeffect");

        EffAnm = new ccAnm;
        EffAnm->SetAnm(Effccsc, "ANM_ex31lhit", 0);
    }
    m_bEnabled = 1;

    sceVu0CopyVector(Pos, Vec1);

    Pgp = new ccParticleGenerator(&MissileSmokeGenerator[0], &MissileSmokeForceField[0], 0, 0, 0);
    Pgp->SyncPos(Pos);
    SetSyncRot(Pgp, Rot);
    if (Pgp) {
        Pgp->distSW = 0;
    }

    startParticleGenerator(Pgp);

    ClearVector(QuakeVector);

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 10.0f;
}

void ccBossEffIceMissile::Draw()
{
    sceVu0FVECTOR PosP, TPosP, tempRot, tempScale, tempScale2;
    float Spoint, Tpoint;
    int no;

    float dt = PC_DtScale();
    Spoint = 1.0f * dt;
    Tpoint = 0.02f * dt;
    ClearVector(PosP);
    ClearVector(TPosP);
    ClearVector(tempRot);
    ClearVector(tempScale);
    ClearVector(tempScale2);

    if (t == 0.0f) {
        ccSeOn3DNote(0x39, Pos, 60);
    }

    if (NO == 1 && t == 0.0f) {
        ccSeOn3DNote(0x3D, Pos, 65);
    }
    if (!EnyFlg) {
        Spline();

        ccTransPosW2P(PosP, Pos);

        ccTransPosW2P(TPosP, Vec4);

        Rot[2] = ccGetDirc(PosP, TPosP);

        tempScale[0] = 3.0f;
        tempScale[1] = 3.0f;
        tempScale[2] = 3.0f;

        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, tempScale);

        EffCmp->Draw();
    }
    else {
        Scale[0] += Spoint;
        Scale[1] += Spoint;
        Scale[2] += Spoint;

        tempRot[0] = 5.0f;
        tempRot[1] = 5.0f;
        tempRot[2] = 5.0f;

        for (no = 0; no < 3; no++) {
            if (Scale[no] > 100.0f) {
                Scale[no] = 100.0f;
            }
        }

        Transparency -= Tpoint;

        if (NO == 1) {
            tempScale[0] = 2.5f;
            tempScale[1] = 2.5f;
            tempScale[2] = 2.5f;

            if (EffEobj) {
                EffEobj->SetMatrix_PosRotZYXScale(Pos, Rot, Scale);
            }
            if (EffEobj) {
                EffEobj->SetTransparency(Transparency);
            }
            Transparency -= Tpoint;

            EffAnm->SetMatrix_PosRotZYXScale(Pos, Rot, tempRot);
            EffAnm->AnimateForward();

            EffAnm2->SetMatrix_PosRotZYXScale(Pos, Rot, tempScale);

            EffAnm2->AnimateForward();

            EffAnm->Draw();

            EffAnm2->Draw();
        }
    }

    if (t > 0.984 && !EnyFlg) {
        Pgp->ParticleKill();

        ClearVector(Rot);
        EnyFlg = 1;

        if (NO == 1) {
            ccParticleGenerator* gp;
            gp = new ccParticleGenerator(&BurstSmokeGenerator[0], &BurstSmokeForceField[0], 0, 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            sceVu0CopyVector(gp->offset, offset);
            if (gp) {
                gp->distSW = 0;
            }

            startParticleGenerator(gp);
            ccParticleGenerator* gp2;

            gp2 = new ccParticleGenerator(&BurstSmokeGenerator[0], &BurstSmokeForceField[0], 0, 0, 0);
            sceVu0CopyVector(offset, Pos);

            offset[2] += 50.0f;
            sceVu0CopyVector(gp2->pos, offset);
            if (gp2) {
                gp2->distSW = 0;
            }

            startParticleGenerator(gp2);
            ccParticleGenerator* gp3;
            gp3 = new ccParticleGenerator(&BurstSmokeGenerator[5], &BurstSmokeForceField[4], &BurstSmokeForceField[0], &BurstSmokeForceField[9], 0);

            offset[2] += 150.0f;
            sceVu0CopyVector(gp3->pos, offset);
            if (gp3) {
                gp3->distSW = 0;
            }

            startParticleGenerator(gp3);

            Rot[0] = -1.5707964f;
            effIceRock(Pos, Rot, 50.0f, 1.0f, 20);
            effIceRock(Pos, Rot, 100.0f, 0.5f, 20);
            ccSeOn3DNote(0x23, Pos, 60);
            ccSeOn3DNote(0x42, Pos, 60);
            ccSeOn3DNote(0x42, Pos, 50);
            ccSeOn3DNote(0x23, Pos, 52);
            ccEnemyEffDust(Pos, 10, 5.0f);

            ClearVector(Rot);
        }
    }

    if (EnyFlg) {
        if (bossCam) {
            bossCam->QuakeCam(QuakeVector);
        }
    }

    if (Transparency < 0.0f) {
        if (m_cbFunc) {
            if (m_cbFunc(Pos, 5)) {
                m_bEnabled = 0;
            }
        }
        else {
            m_bEnabled = 0;
        }
    }
    t += 0.02f * dt;
    if (t > 0.35) {
        t += 0.005f * dt;
    }
}

void ccBossEffIceMissile::Spline()
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T;

    T = 1.0f - t;

    b1 = T * (T * T);
    b2 = t * (3.0f * T * T);
    b3 = t * (3.0f * T * t);
    b4 = t * (t * t);

    Pos[0] = Vec1[0] * b1 + Vec2[0] * b2 + Vec3[0] * b3 + Vec4[0] * b4;
    Pos[1] = Vec1[1] * b1 + Vec2[1] * b2 + Vec3[1] * b3 + Vec4[1] * b4;
    Pos[2] = Vec1[2] * b1 + Vec2[2] * b2 + Vec3[2] * b3 + Vec4[2] * b4;
    Pos[3] = 1.0f;
}

ccBossEffLightningMissile::~ccBossEffLightningMissile()
{
    if (EffCmp) {
        delete EffCmp;
    }
    if (EffEobj) {
        delete EffEobj;
    }
    if (EffAnm) {
        delete EffAnm;
    }
}

ccBossEffLightningMissile::ccBossEffLightningMissile(sceVu0FVECTOR* vec, int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam)
{
    const char* CMPSTR;

    t = 0.0f;
    EnyFlg = 0;
    Enyint = 0;
    NO = ModelFlg;

    m_cbFunc = func;

    EffCmp = 0;
    EffEobj = 0;
    EffAnm = 0;
    Transparency = 1.0f;

    bossCam = Cam;

    ClearVector(Scale);
    ClearVector(Rot);

    Rot[0] = 1.5707964f;

    sceVu0CopyVector(Vec1, vec[0]);
    sceVu0CopyVector(Vec2, vec[1]);
    sceVu0CopyVector(Vec3, vec[2]);
    sceVu0CopyVector(Vec4, vec[3]);

    CMPSTR = "CMP_x500";

    Effccsc = ccStream::GetCCSAdrs("particle");
    EffCmp = new ccClump(Effccsc, CMPSTR);

    m_bEnabled = 1;

    sceVu0CopyVector(Pos, Vec1);

    Pgp = 0;
    Pgp = new ccParticleGenerator(&MissileSmokeGenerator[1], &MissileSmokeForceField[12], 0, 0, 0);
    Pgp->SyncPos(Pos);
    SetSyncRot(Pgp, Rot);
    Pgp->SetDistSW(0);

    Pgp2 = new ccParticleGenerator(&MissileSmokeGenerator[2], &MissileSmokeForceField[1], 0, 0, 0);
    Pgp2->SyncPos(Pos);
    SetSyncRot(Pgp2, Rot);
    if (Pgp2) {
        Pgp2->SetDistSW(0);
    }

    if (Pgp) {
        startParticleGenerator(Pgp);
    }
    startParticleGenerator(Pgp2);

    ClearVector(QuakeVector);

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 10.0f;
}

void ccBossEffLightningMissile::Draw()
{
    sceVu0FVECTOR PosP, TPosP, tempRot, Tscale;
    float Tpoint;
    // Unused

    float dt = PC_DtScale();
    int fixed = PC_IsFixedTick();
    Tpoint = 0.015f * dt;
    ClearVector(PosP);
    ClearVector(TPosP);
    ClearVector(tempRot);
    ClearVector(Tscale);

    Tscale[0] = 3.0f;
    Tscale[1] = 3.0f;
    Tscale[2] = 3.0f;

    if (t == 0.0f) {
        ccSeOn3DNote(0x39, Pos, 60);
    }

    if (!EnyFlg) {
        Spline();

        ccTransPosW2P(PosP, Pos);

        ccTransPosW2P(TPosP, Vec4);

        Rot[0] = ccGetDirc(PosP, TPosP);

        EffCmp->SetTransparency(0.5f);

        EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Tscale);

        EffCmp->Draw();
    }

    if (t > 0.984 && !EnyFlg) {
        if (Pgp) {
            Pgp->ParticleKill();
        }
        Pgp2->ParticleKill();

        ClearVector(Rot);
        EnyFlg = 1;
        if (NO == 1) {
            ccBossEffWaveShockCreate(Pos, tempRot, 1.0f);
            ccParticleGenerator* gp;
            gp = new ccParticleGenerator(&BurstSmokeGenerator[1], &BurstSmokeForceField[1], 0, 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            sceVu0CopyVector(gp->offset, offset);
            if (gp) {
                gp->distSW = 0;
            }

            startParticleGenerator(gp);
            ccParticleGenerator* gp2;
            gp2 = new ccParticleGenerator(&BurstSmokeGenerator[6], &BurstSmokeForceField[5], 0, 0, 0);
            sceVu0CopyVector(gp2->pos, Pos);

            sceVu0CopyVector(offset, Pos);

            sceVu0CopyVector(gp2->offset, offset);
            if (gp2) {
                gp2->distSW = 0;
            }

            startParticleGenerator(gp2);
            ccParticleGenerator* gp3;

            gp3 = new ccParticleGenerator(&BurstSmokeGenerator[13], &BurstSmokeForceField[9], 0, 0, 0);
            sceVu0CopyVector(gp3->pos, Pos);
            if (gp3) {
                gp3->distSW = 0;
            }

            startParticleGenerator(gp3);

            ccSeOn3DNote(0x23, Pos, 53);
            ccSeOn3DNote(0x44, Pos, 60);
        }
    }

    if (EnyFlg) {
        if (fixed) {
            Enyint++;
        }
        if (bossCam) {
            bossCam->QuakeCam(QuakeVector);
        }
    }

    if (fixed && Enyint > 20) {
        if (m_cbFunc) {
            if (m_cbFunc(Pos, 6)) {
                m_bEnabled = 0;
            }
        }
        else {
            m_bEnabled = 0;
        }
    }
    t += Tpoint;
}

void ccBossEffLightningMissile::Spline()
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T;

    T = 1.0f - t;

    b1 = T * (T * T);
    b2 = t * (3.0f * T * T);
    b3 = t * (3.0f * T * t);
    b4 = t * (t * t);

    Pos[0] = Vec1[0] * b1 + Vec2[0] * b2 + Vec3[0] * b3 + Vec4[0] * b4;
    Pos[1] = Vec1[1] * b1 + Vec2[1] * b2 + Vec3[1] * b3 + Vec4[1] * b4;
    Pos[2] = Vec1[2] * b1 + Vec2[2] * b2 + Vec3[2] * b3 + Vec4[2] * b4;
    Pos[3] = 1.0f;
}

ccBossEffExplode::ccBossEffExplode(float* p)
{
    ccStream* ccsc;
    sceVu0FVECTOR offset;
    ccParticleGenerator* gp;
    ccParticleGenerator* gp2;
    ccsc = ccStream::GetCCSAdrs("xeffect");

    sceVu0CopyVector(pos, p);
    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex31lhit", 0);
    m_bEnabled = 1;

    cmpDome = new ccClump(ccsc, "CMP_ex31exp1");
    ClearVector(scale);
    transparency = 1.0f;

    ZeroVector(offset);
    offset[3] = 1.0f;

    gp = new ccParticleGenerator(&BurstSmokeGenerator[0], &BurstSmokeForceField[0], 0, 0, 0);
    sceVu0CopyVector(gp->pos, pos);
    sceVu0CopyVector(gp->offset, offset);

    startParticleGenerator(gp);

    gp2 = new ccParticleGenerator(&BurstSmokeGenerator[0], &BurstSmokeForceField[0], 0, 0, 0);
    sceVu0CopyVector(offset, pos);
    offset[2] += 50.0f;
    sceVu0CopyVector(gp2->pos, offset);
    startParticleGenerator(gp2);
    ccEnemyEffDust(pos, 10, 5.0f);
}

ccBossEffExplode::~ccBossEffExplode()
{
    delete anm;
    delete cmpDome;
}

void ccBossEffExplode::Draw()
{
    int aws;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR s;
    float dt = PC_DtScale();
    aws = anm->AnimateForward();

    s[0] = s[1] = s[2] = 5.0f;
    s[3] = 1.0f;

    scale[0] += 1.5f * dt;
    scale[1] += 1.5f * dt;
    scale[2] += 1.5f * dt;
    transparency -= 0.05f * dt;
    if (transparency < 0.0f) {
        transparency = 0.0f;
    }

    // Retail bug: dirc is read before it is set

    cmpDome->SetMatrix_PosRotZYXScale(pos, dirc, scale);
    cmpDome->SetTransparency(transparency);
    cmpDome->Draw();

    sceVu0CopyVector(dirc, plw.pw->dirc);
    anm->SetMatrix_PosRotZYXScale(pos, dirc, s);
    anm->Draw();
    if (aws && transparency == 0.0f) {
        m_bEnabled = 0;
    }
}

ccBossEffBlazeMissile::~ccBossEffBlazeMissile()
{
    if (EffCmp) {
        delete EffCmp;
    }
    if (EffEobj) {
        delete EffEobj;
    }
    if (EffAnm) {
        delete EffAnm;
    }
}

ccBossEffBlazeMissile::ccBossEffBlazeMissile(sceVu0FVECTOR* vec, int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam)
{
    const char* CMPSTR;

    t = 0.0f;
    EnyFlg = 0;
    Enyint = 0;
    NO = ModelFlg;

    m_cbFunc = func;

    EffEobj = 0;
    EffAnm = 0;
    EffCmp = 0;
    Transparency = 1.0f;

    ClearVector(Scale);
    ClearVector(Rot);

    Rot[0] = 1.5707964f;

    sceVu0CopyVector(Vec1, vec[0]);
    sceVu0CopyVector(Vec2, vec[1]);
    sceVu0CopyVector(Vec3, vec[2]);
    sceVu0CopyVector(Vec4, vec[3]);

    bossCam = Cam;

    CMPSTR = "particle";
    Effccsc = ccStream::GetCCSAdrs(CMPSTR);
    EffAnm = new ccAnm;
    EffAnm->SetAnm(Effccsc, "ANM_x300", 0);

    m_bEnabled = 1;

    sceVu0CopyVector(Pos, Vec1);

    Pgp = new ccParticleGenerator(&MissileSmokeGenerator[3], &MissileSmokeForceField[2], 0, 0, 0);
    Pgp->SyncPos(Pos);
    SetSyncRot(Pgp, Rot);
    if (Pgp) {
        Pgp->distSW = 0;
    }

    Pgp2 = new ccParticleGenerator(&MissileSmokeGenerator[4], &MissileSmokeForceField[3], 0, 0, 0);
    Pgp2->SyncPos(Pos);
    SetSyncRot(Pgp2, Rot);
    if (Pgp2) {
        Pgp2->distSW = 0;
    }

    startParticleGenerator(Pgp);
    startParticleGenerator(Pgp2);

    ClearVector(QuakeVector);

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 10.0f;
}

void ccBossEffBlazeMissile::Draw()
{
    sceVu0FVECTOR PosP, TPosP, tempRot, Tscale;

    float dt = PC_DtScale();
    int fixed = PC_IsFixedTick();
    float Spoint = 0.8f * dt;
    float Tpoint = 0.013f * dt;
    int anmFlg, no;
    ClearVector(PosP);
    ClearVector(TPosP);
    ClearVector(tempRot);
    ClearVector(Tscale);

    Tscale[0] = 3.0f;
    Tscale[1] = 3.0f;
    Tscale[2] = 3.0f;

    if (t == 0.0f) {
        ccSeOn3DNote(57, Pos, 60);
    }

    if (!EnyFlg) {
        Spline();

        ccTransPosW2P(PosP, Pos);

        ccTransPosW2P(TPosP, Vec4);

        Rot[0] = ccGetDirc(PosP, TPosP);
        EffAnm->AnimateForward();
        EffAnm->SetLocalTp(0.5f);
        EffAnm->SetMatrix_PosRotXYZScale(Pos, Rot, Tscale);

        EffAnm->Draw();
    }
    else {
        Scale[0] += Spoint;
        Scale[1] += Spoint;
        Scale[2] += Spoint;

        for (no = 0; no < 3; no++) {
            if (Scale[no] > 100.0f) {
                Scale[no] = 100.0f;
            }
        }

        Transparency -= Tpoint;

        Tscale[0] = Tscale[1] = Tscale[2] = 4.0f;

        if (NO == 1) {
            anmFlg = EffAnm->AnimateForward();
            EffAnm->SetMatrix_PosRotXYZScale(Pos, tempRot, Tscale);
            EffAnm->Draw();
            if (anmFlg) {
                EffAnm->SetAnm(Effccsc, "ANM_x305", EffAnm->GetAnmFrameMax());
            }
        }
    }

    if (t > 0.984 && !EnyFlg) {
        Pgp->ParticleKill();
        Pgp2->ParticleKill();
        ClearVector(Rot);
        EnyFlg = 1;
        if (NO == 1) {
            ccParticleGenerator* gp;
            ccParticleGenerator* gp2;
            ccParticleGenerator* gp3;
            ccParticleGenerator* gp4;
            ccParticleGenerator* gp5;
            sceVu0CopyVector(offset, Pos);

            gp = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[10], 0, 0, 0);

            sceVu0CopyVector(gp->pos, offset);
            if (gp) {
                gp->distSW = 0;
            }

            startParticleGenerator(gp);

            gp2 = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[2], 0, 0, 0);
            if (gp2) {
                gp2->distSW = 0;
            }

            offset[2] += 70.0f;
            sceVu0CopyVector(gp2->pos, offset);

            startParticleGenerator(gp2);

            gp3 = new ccParticleGenerator(&BurstSmokeGenerator[3], &BurstSmokeForceField[16], &BurstSmokeForceField[2], 0, 0);
            if (gp3) {
                gp3->distSW = 0;
            }

            sceVu0CopyVector(gp3->pos, offset);

            startParticleGenerator(gp3);

            gp4 = new ccParticleGenerator(&BurstSmokeGenerator[4], &BurstSmokeForceField[3], &BurstSmokeForceField[2], 0, 0);

            offset[2] = 0.0f;
            sceVu0CopyVector(gp4->pos, offset);
            if (gp4) {
                gp4->distSW = 0;
            }

            startParticleGenerator(gp4);

            gp5 = new ccParticleGenerator(&BurstSmokeGenerator[7], &BurstSmokeForceField[6], &BurstSmokeForceField[7], &BurstSmokeForceField[8], 0);

            offset[2] += 90.0f;
            sceVu0CopyVector(gp5->pos, offset);
            if (gp5) {
                gp5->distSW = 0;
            }

            startParticleGenerator(gp5);

            ccEnemyEffDust(Pos, 10, 5.0f);

            ccSeOn3DNote(35, Pos, 60);

            EffAnm->SetAnm(Effccsc, "ANM_x305", 0);
        }
    }

    if (EnyFlg) {
        if (fixed) {
            Enyint++;
        }
        if (bossCam) {
            bossCam->QuakeCam(QuakeVector);
        }
    }

    if (fixed && Enyint > 20) {
        if (m_cbFunc) {
            if (m_cbFunc(Pos, 7)) {
                m_bEnabled = 0;
            }
        }
        else {
            m_bEnabled = 0;
        }
    }
    t += Tpoint;
}

void ccBossEffBlazeMissile::Spline()
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T;

    T = 1.0f - t;

    b1 = T * (T * T);
    b2 = t * (3.0f * T * T);
    b3 = t * (3.0f * T * t);
    b4 = t * (t * t);

    Pos[0] = Vec1[0] * b1 + Vec2[0] * b2 + Vec3[0] * b3 + Vec4[0] * b4;
    Pos[1] = Vec1[1] * b1 + Vec2[1] * b2 + Vec3[1] * b3 + Vec4[1] * b4;
    Pos[2] = Vec1[2] * b1 + Vec2[2] * b2 + Vec3[2] * b3 + Vec4[2] * b4;
    Pos[3] = 1.0f;
}

ccBossEffMeteoriteMissile::~ccBossEffMeteoriteMissile()
{
    if (EffCmp) {
        delete EffCmp;
    }
    if (EffEobj) {
        delete EffEobj;
    }
    if (EffAnm) {
        delete[] EffAnm;
    }

    delete[] End;
    delete[] Start;
    delete[] Pos2;
    delete[] Pos3;
    delete[] t;
    delete[] Time;
    delete[] NowPos;
    delete[] EnyFlg;
    delete[] Enyint;
}

ccBossEffMeteoriteMissile::ccBossEffMeteoriteMissile(sceVu0FVECTOR* POS, float range, int IN, int OUT, ccBossEffMeteoriteCB func, ccBossCam* Cam)
    : FF(0)
{
    const char* CMPSTR;
    int no;
    sceVu0FMATRIX mat;
    float rndRange;
    float Xrot;
    t = 0;
    EnyFlg = 0;
    Enyint = 0;
    bossCam = Cam;

    m_cbFunc = func;

    EffEobj = 0;
    EffAnm = 0;
    EffCmp = 0;
    Transparency = 1.0f;

    ClearVector(Scale);
    ClearVector(Rot);

    sceVu0CopyVector(Pos, POS[0]);

    INnum = IN;
    OUTnum = OUT;

    End = new float[INnum][4];
    rndRange = 0.5f;

    for (no = 0; no < INnum; no++) {
        sceVu0UnitMatrix(mat);
        ClearVector(End[no]);

        sceVu0RotMatrixZ(mat, mat, ccRandF(3.14f));
        End[no][1] = range * (1.0f - rndRange) + ccRandF(range * rndRange);
        End[no][1] = fabs(End[no][1]);
        sceVu0ApplyMatrix(End[no], mat, End[no]);
    }

    Start = new float[INnum][4];
    Pos2 = new float[INnum][4];
    Pos3 = new float[INnum][4];

    Xrot = -2.5525441f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixX(mat, mat, Xrot);

    for (no = 0; no < INnum; no++) {
        ClearVector(Start[no]);
        ClearVector(Pos2[no]);
        ClearVector(Pos3[no]);

        Start[no][1] = -500.0f;
        Pos2[no][1] = -500.0f;
        Pos3[no][1] = -500.0f;

        sceVu0ApplyMatrix(Start[no], mat, Start[no]);
        sceVu0ApplyMatrix(Pos2[no], mat, Pos2[no]);
        sceVu0ApplyMatrix(Pos3[no], mat, Pos3[no]);

        sceVu0AddVector(Pos3[no], End[no], Pos3[no]);
        sceVu0AddVector(Pos2[no], Pos3[no], Pos2[no]);
        sceVu0AddVector(Pos2[no], Pos3[no], Pos2[no]);
        sceVu0AddVector(Start[no], Pos2[no], Start[no]);
    }

    t = new float[INnum];
    Time = new float[INnum];

    for (no = 0; no < INnum; no++) {
        t[no] = ccRandF(0.03f);
        t[no] = 0.03f + fabs(t[no]);
        Time[no] = 0.0f;
    }

    CMPSTR = "particle";
    Effccsc = ccStream::GetCCSAdrs(CMPSTR);

    EffAnm = new ccAnm[INnum];

    for (no = 0; no < INnum; no++) {
        EffAnm[no].SetAnm(Effccsc, "ANM_x300", 0);
    }

    m_bEnabled = 1;

    QuakeVector[0] = 30.0f;
    QuakeVector[1] = 40.0f;
    QuakeVector[2] = 50.0f;

    NowPos = new float[INnum][4];

    Pgptemp.clear();
    Pgptemp2.clear();
    Pgptemp3.clear();
    Pgptemp.resize(INnum, nullptr);
    Pgptemp2.resize(INnum, nullptr);
    Pgptemp3.resize(INnum, nullptr);

    for (no = 0; no < INnum; no++) {
        Pgptemp2[no] = new ccParticleGenerator(&MissileSmokeGenerator[6], &MissileSmokeForceField[5], 0, 0, 0);
        Pgptemp2[no]->SyncPos(NowPos[no]);
        if (Pgptemp2[no]) {
            Pgptemp2[no]->distSW = 0;
        }
        startParticleGenerator(Pgptemp2[no]);

        Pgptemp[no] = new ccParticleGenerator(&MissileSmokeGenerator[7], &MissileSmokeForceField[6], 0, 0, 0);
        Pgptemp[no]->SyncPos(NowPos[no]);
        if (Pgptemp[no]) {
            Pgptemp[no]->distSW = 0;
        }
        startParticleGenerator(Pgptemp[no]);
    }

    if (INnum > 0) {
        EnyFlg = new unsigned char[INnum];
        Enyint = new int[INnum];

        for (no = 0; no < INnum; no++) {
            EnyFlg[no] = 0;
            Enyint[no] = 0;
        }
    }
    else {
        EnyFlg = nullptr;
        Enyint = nullptr;
    }
}

void ccBossEffMeteoriteMissile::Draw()
{
    sceVu0FVECTOR PosP;
    sceVu0FVECTOR TPosP;
    sceVu0FVECTOR tempRot;
    sceVu0FVECTOR Tscale;
    int no;
    ccParticleGenerator* gp;
    ccParticleGenerator* killgp;
    ccParticleGenerator* killgp2;
    sceVu0FVECTOR rot;
    int v;
    sceVu0FVECTOR dmy; // Unused
    float dt = PC_DtScale();
    int fixed = PC_IsFixedTick();
    ClearVector(PosP);
    ClearVector(TPosP);
    ClearVector(tempRot);
    ClearVector(Tscale);

    Tscale[0] = 3.0f;
    Tscale[1] = 3.0f;
    Tscale[2] = 3.0f;

    for (no = 0; no < INnum; no++) {
        if (!EnyFlg[no]) {
            Spline(NowPos[no], Start[no], Pos2[no], Pos3[no], End[no], Time[no]);

            sceVu0AddVector(NowPos[no], Pos, NowPos[no]);

            EffAnm[no].SetLocalTp(0.5f);
            EffAnm[no].SetMatrix_PosRotXYZScale(NowPos[no], tempRot, Tscale);

            EffAnm[no].Draw();
        }

        if (Time[no] > 0.984 && !EnyFlg[no]) {
            ClearVector(rot);

            cameraGetRot(rot, 2);

            v = 75;

            killgp = Pgptemp[no];
            killgp->ParticleDelete();

            killgp2 = Pgptemp2[no];
            killgp2->ParticleDelete();

            EnyFlg[no] = 1;

            ccSeOn3DNote(35, Pos, 60);

            if (no == 0) {
                gp = new ccParticleGenerator(&BurstSmokeGenerator[8], &BurstSmokeForceField[11], &BurstSmokeForceField[12], &BurstSmokeForceField[13], 0);
                sceVu0CopyVector(gp->pos, Pos);
                if (gp) {
                    gp->distSW = 0;
                }
                startParticleGenerator(gp);

                gp = new ccParticleGenerator(&BurstSmokeGenerator[9], &BurstSmokeForceField[11], &BurstSmokeForceField[12], &BurstSmokeForceField[14], 0);
                sceVu0CopyVector(gp->pos, Pos);
                if (gp) {
                    gp->distSW = 0;
                }
                startParticleGenerator(gp);

                ClearVector(dmy);
                dmy[2] = 120.0f;

                gp = new ccParticleGenerator(&BurstSmokeGenerator[11], &BurstSmokeForceField[17], &BurstSmokeForceField[12], &BurstSmokeForceField[16], 0);
                sceVu0AddVector(dmy, dmy, Pos);
                sceVu0CopyVector(gp->pos, dmy);
                if (gp) {
                    gp->distSW = 0;
                }
                startParticleGenerator(gp);

                rot[2] -= 3.1415927f;
                rot[0] = 0.0f;
                rot[1] = 0.0f;
                if (rot[2] > 3.1415927f) {
                    rot[2] -= 6.2831855f;
                }
                if (rot[2] < -3.1415927f) {
                    rot[2] += 6.2831855f;
                }

                effSmokeRock(NowPos[no], rot, v, 0, 20, -1);
            }
        }

        if (EnyFlg[no]) {
            if (fixed) {
                Enyint[no]++;
            }
            if (bossCam && Enyint[no] < 60) {
                bossCam->QuakeCam(QuakeVector);
            }
        }

        if (fixed && no == 0) {
            if (Enyint[no] == 20 || Enyint[no] == 60) {
                if (m_cbFunc) {
                    m_cbFunc(Pos);
                }
            }
        }
        Time[no] += t[no] * dt;
    }

    for (no = 0; no < INnum; no++) {
        if (EnyFlg[no] == 1) {
            if (Enyint[no] < 90) {
                return;
            }
        }
        else {
            return;
        }
    }

    m_bEnabled = 0;
}

void ccBossEffMeteoriteMissile::Spline(float* Pos, float* Vec1, float* Vec2, float* Vec3, float* Vec4, float t)
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T;

    T = 1.0f - t;

    b1 = T * (T * T);
    b2 = t * (3.0f * T * T);
    b3 = t * (3.0f * T * t);
    b4 = t * (t * t);

    Pos[0] = Vec1[0] * b1 + Vec2[0] * b2 + Vec3[0] * b3 + Vec4[0] * b4;
    Pos[1] = Vec1[1] * b1 + Vec2[1] * b2 + Vec3[1] * b3 + Vec4[1] * b4;
    Pos[2] = Vec1[2] * b1 + Vec2[2] * b2 + Vec3[2] * b3 + Vec4[2] * b4;
    Pos[3] = 1.0f;
}

ccBossEffThunderbolt::~ccBossEffThunderbolt()
{
    delete EffCmp;
    delete[] BreakPoint;
    delete[] Spot;
}

ccBossEffThunderbolt::ccBossEffThunderbolt(float* vec, int SetTime, int Ran, short num, ThunderData* dat)
{
    const char* CLUT;
    const char* CLUTSTR;
    const char* CmpStr;
    const char* PlaStr;
    ccClutChunk* tempChunk;
    ccClutChunk* old;
    Num = num;
    Time = SetTime;
    BottomRange = Ran;
    EndFlg = 0;

    if (dat) {
        DefaultScale = dat->DefaultScale;
        RandScale = dat->RandScale;

        DefaultAngle = dat->DefaultAngle;
        RandAngle = dat->RandAngle;

        Thunder_Mode = dat->Mode;
        flg = dat->EFF_SW;
        flg2 = dat->EFF_SW;

        sceVu0CopyVector(RndPoint, dat->RndPoint);
    }
    else {
        flg = 1;
        flg2 = 1;

        DefaultScale = 1;
        RandScale = 10;

        DefaultAngle = 0.0f;
        RandAngle = 3.1415927f;

        Thunder_Mode = 1;

        RndPoint[0] = 100.0f;
        RndPoint[1] = 100.0f;
        RndPoint[2] = 100.0f;
        RndPoint[3] = 1.0f;

        DefaultData.DefaultScale = DefaultScale;
        DefaultData.RandScale = RandScale;
        DefaultData.DefaultAngle = DefaultAngle;
        DefaultData.RandAngle = RandAngle;
        DefaultData.Mode = Thunder_Mode;
        DefaultData.EFF_SW = flg;
        ClearVector(DefaultData.OffSet);
        sceVu0CopyVector(DefaultData.RndPoint, RndPoint);
    }

    sceVu0CopyVector(CenterPos, vec);

    CLUT = "CLT_x012";

    switch (Thunder_Mode) {
    case 0:
        CLUTSTR = CLUT;
        break;
    case 1:

        CLUTSTR = "CLT_x012c1";
        break;
    default:

        CLUTSTR = CLUT;
        break;
    }

    CmpStr = "CMP_x012";

    PlaStr = "particle";
    Effccsc = ccStream::GetCCSAdrs(PlaStr);
    EffCmp = new ccClump(Effccsc, CmpStr);

    EffCmp->Duplicate(0x2000);

    tempChunk = static_cast<ccClutChunk*>(Effccsc->GetChunkAdrsF(CLUTSTR, 0));
    old = static_cast<ccClutChunk*>(Effccsc->GetChunkAdrsF(CLUT, 0));
    EffCmp->ChangeClut(tempChunk, old);

    BreakPoint = new short[Num];

    SetBreakPoint();

    UnitPoint();

    m_bEnabled = 1;

    hoge = 0;
}

void ccBossEffThunderbolt::UnitPoint()
{
    int i;
    float B;
    sceVu0FMATRIX mat;
    B = BottomRange / 10;

    Spot = new sceVu0FVECTOR[Num];

    for (i = 0; i < Num; i++) {
        sceVu0UnitMatrix(mat);
        ClearVector(Spot[i]);

        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));

        Spot[i][1] = BottomRange - ccRandF(B);

        sceVu0ApplyMatrix(Spot[i], mat, Spot[i]);
        sceVu0AddVector(Spot[i], CenterPos, Spot[i]);
    }
}

void ccBossEffThunderbolt::SetBreakPoint()
{
    int i;

    for (i = 0; i < Num; i++) {
        BreakPoint[i] = abs(ccRand() % 8) + 10;
    }
}

void ccBossEffThunderbolt::Draw()
{
    int tempBre, i;
    sceVu0FVECTOR temp, tempSpot, tempSpotNew, NewPos, VecScale, VecRot;
    float ModelRange, range, XRot, Rot;
    sceVu0FMATRIX NextMat, Mat, ModelMat, TestMat;
    int scale;

    if (flg) {
        ccParticleGenerator* gp;
        MissileSmokeGenerator[8].gLife = Time;
        if (BottomRange + 100 < 350) {
            MissileSmokeGenerator[8].gRadius = 350.0f;
        }
        else {
            MissileSmokeGenerator[8].gRadius = BottomRange + 100;
        }

        gp = new ccParticleGenerator(&MissileSmokeGenerator[8], &MissileSmokeForceField[9], 0, 0, 0);

        sceVu0AddVector(CenterPos, CenterPos, DefaultData.OffSet);
        sceVu0CopyVector(gp->pos, CenterPos);
        if (gp) {
            gp->distSW = 0;
        }
        startParticleGenerator(gp);
        flg = 0;
    }

    for (i = 0; i < Num; i++) {
        ClearVector(tempSpotNew);
        ClearVector(temp);
        ClearVector(NewPos);
        ClearVector(VecScale);
        ClearVector(VecRot);

        sceVu0UnitMatrix(Mat);
        sceVu0UnitMatrix(NextMat);
        sceVu0UnitMatrix(TestMat);

        ModelRange = 200.0f;
        range = 0.0011111111f * ModelRange;

        scale = DefaultScale + abs(ccRand() % RandScale);

        ccRandF(3.1415927f);
        ccRandF(3.1415927f);

        Mat[0][0] = scale;
        Mat[1][1] = range;
        Mat[2][2] = scale;

        NewPos[1] = ModelRange;

        Rot = ccRandF(3.1415927f);
        XRot = DefaultAngle + fabs(ccRandF(RandAngle));
        sceVu0RotMatrixX(Mat, Mat, XRot);
        sceVu0RotMatrixZ(Mat, Mat, Rot);

        sceVu0RotMatrixX(TestMat, TestMat, XRot);
        sceVu0RotMatrixZ(TestMat, TestMat, Rot);

        sceVu0CopyVector(tempSpot, Spot[i]);

        tempSpot[0] += ccRandF(RndPoint[0]);
        tempSpot[1] += ccRandF(RndPoint[1]);
        tempSpot[2] += ccRandF(RndPoint[2]);

        sceVu0TransMatrix(ModelMat, Mat, tempSpot);
        sceVu0ApplyMatrix(tempSpotNew, TestMat, NewPos);

        sceVu0AddVector(tempSpotNew, tempSpotNew, tempSpot);

        SetFrameMatrix(EffCmp, ModelMat);
        EffCmp->Draw();

        for (tempBre = 0; tempBre < BreakPoint[i]; tempBre++) {
            sceVu0UnitMatrix(Mat);
            sceVu0UnitMatrix(NextMat);
            sceVu0UnitMatrix(TestMat);

            ClearVector(NewPos);

            Mat[0][0] = scale;
            Mat[1][1] = range;
            Mat[2][2] = scale;

            NewPos[1] = ModelRange;
            Rot = ccRandF(3.1415927f);
            XRot = DefaultAngle + fabs(ccRandF(RandAngle));
            sceVu0RotMatrixX(Mat, Mat, XRot);
            sceVu0RotMatrixZ(Mat, Mat, Rot);

            sceVu0RotMatrixX(TestMat, TestMat, XRot);
            sceVu0RotMatrixZ(TestMat, TestMat, Rot);

            sceVu0CopyVector(tempSpot, tempSpotNew);

            sceVu0TransMatrix(ModelMat, Mat, tempSpot);
            sceVu0ApplyMatrix(tempSpotNew, TestMat, NewPos);

            sceVu0AddVector(tempSpotNew, tempSpotNew, tempSpot);

            SetFrameMatrix(EffCmp, ModelMat);
            EffCmp->Draw();
        }
    }

    if (PC_IsFixedTick() && hoge++ == Time) {
        m_bEnabled = 0;
        EndFlg = 1;

        if (flg2) {
            ccParticleGenerator* gp2;
            gp2 = new ccParticleGenerator(&BurstSmokeGenerator[10], &BurstSmokeForceField[15], 0, 0, 0);
            if (gp2) {
                gp2->distSW = 0;
            }
            sceVu0CopyVector(gp2->pos, CenterPos);

            startParticleGenerator(gp2);
        }
    }
}

ccBossEffLight::ccBossEffLight(float* vec, int setmode, int settime, int setdelay)
{
    sceVu0FMATRIX Matrix;
    sceVu0FMATRIX tempMatrix;

    sceVu0CopyVector(Vec, vec);

    Time = settime;
    Delay = setdelay;
    Mode = setmode;
    count = 0;
    count2 = 0;
    EnyFlg = 0;
    Enyint = 0;
    Enyfloat = 0.0f;
    light = 0;
    light2 = 0;
    light3 = 0;

    light = new ccOmniLight;

    ClearVector(Lpos);
    ClearVector(Lrot);

    Lpos[0] = 0.0f;
    Lpos[1] = 200.0f;
    Lpos[2] = 200.0f;

    switch (Mode) {
    case 0:
        Lpos[2] += 100.0f;
        break;
    case 1:
    case 2:
        break;
    }

    sceVu0UnitMatrix(tempMatrix);
    sceVu0UnitMatrix(Matrix);

    sceVu0ApplyMatrix(Pos, Matrix, Lpos);
    sceVu0AddVector(Pos, Pos, Vec);

    Lrot[0] = 3.1415927f;
    light->SetMatrix_Pos(Pos);
    ccSetColor(light->color, 1, 1.0f);

    m_bEnabled = 1;
}

ccBossEffLight::~ccBossEffLight()
{
    cc3d->DelLightGrp(light);
    delete light;

    if (light2) {
        cc3d->lightGrp.DelGrp(light2);
        delete light2;
    }

    if (light3) {
        cc3d->lightGrp.DelGrp(light3);
        delete light3;
    }
}

void ccBossEffLight::Draw()
{
    if (!PC_IsFixedTick()) {
        return;
    }
    float color;
    sceVu0FMATRIX Matrix;
    sceVu0FMATRIX tempMatrix;
    sceVu0FVECTOR tempVec;

    if (Delay > 0) {
        Delay--;
    }
    else {
        if (Delay == 0) {
            Delay = -1;
            cc3d->AddLightGrp(light);
            if (light2) {
                cc3d->lightGrp.AddGrp(light2);
            }
            if (light3) {
                cc3d->lightGrp.AddGrp(light3);
            }
        }
        Time--;

        sceVu0UnitMatrix(tempMatrix);
        sceVu0UnitMatrix(Matrix);
        ClearVector(CamRot);
        ClearVector(tempVec);

        switch (Mode) {
        case 0:

            cameraGetRot(CamRot, camID);
            Enyfloat = CamRot[2];

            count2++;

            if (CamRot[2] > 3.1415927f) {
                CamRot[2] -= 6.2831855f;
            }
            if (CamRot[2] < -3.1415927f) {
                CamRot[2] += 6.2831855f;
            }
            if (Enyfloat > 3.1415927f) {
                Enyfloat -= 6.2831855f;
            }
            if (Enyfloat < -3.1415927f) {
                Enyfloat += 6.2831855f;
            }
            sceVu0RotMatrixX(Matrix, Matrix, -1.5707964f);
            sceVu0RotMatrixZ(Matrix, Matrix, Enyfloat);
            sceVu0ApplyMatrix(Pos, Matrix, Lpos);
            sceVu0AddVector(Pos, Pos, Vec);

            if (count >= 250) {
                EnyFlg = 1;
            }
            if (!EnyFlg) {
                count += 10;
            }
            else {
                count -= 10;
            }
            if (EnyFlg == 1) {
                if (Enyint < 15) {
                    Enyint++;
                    count = 255;
                }
            }
            // Retail: >= comparisons, not >> shifts
            color = ((count >= 2) & 255) | ((count << 16) | (((count >= 2) & 255) << 8));

            light->SetColor(color, 1.0f);
            {
                light->SetTransMatrix(Pos);
            }
            break;
        case 1:

            cameraGetRot(CamRot, camID);
            CamRot[2] = CamRot[2];
            if (CamRot[2] > 3.1415927f) {
                CamRot[2] -= 6.2831855f;
            }
            if (CamRot[2] < -3.1415927f) {
                CamRot[2] += 6.2831855f;
            }
            sceVu0RotMatrixX(Matrix, tempMatrix, ccRandF(0.5f));
            sceVu0RotMatrixZ(Matrix, tempMatrix, CamRot[2]);

            count++;
            sceVu0ApplyMatrix(Pos, Matrix, Lpos);
            sceVu0AddVector(Pos, Pos, Vec);

            if (count % 3 == 0) {
                light->SetColor(0x555555, 1.0f);
                {
                    light->SetTransMatrix(Pos);
                }
            }
            else {
                light->SetColor(0xFFAB44, 1.0f);
            }
            break;
        case 2:

            cameraGetRot(CamRot, camID);
            CamRot[2] = CamRot[2];

            count2++;
            if (count2 >= 15) {
                Enyfloat -= 0.6f;

                count2 = 15;
            }
            else {
                Enyfloat = CamRot[2];
            }
            if (CamRot[2] > 3.1415927f) {
                CamRot[2] -= 6.2831855f;
            }
            if (CamRot[2] < -3.1415927f) {
                CamRot[2] += 6.2831855f;
            }
            if (Enyfloat > 3.1415927f) {
                Enyfloat -= 6.2831855f;
            }
            if (Enyfloat < -3.1415927f) {
                Enyfloat += 6.2831855f;
            }
            sceVu0RotMatrixX(Matrix, Matrix, -1.5393804f);
            sceVu0RotMatrixZ(Matrix, Matrix, Enyfloat);

            sceVu0ApplyMatrix(Pos, Matrix, Lpos);
            sceVu0ApplyMatrix(tempVec, tempMatrix, Lpos);

            sceVu0AddVector(Pos, Pos, Vec);
            sceVu0AddVector(tempVec, tempVec, Vec);

            if (count >= 250) {
                EnyFlg = 1;
            }
            if (!EnyFlg) {
                count += 10;
            }
            else {
                count -= 10;
            }
            if (EnyFlg == 1) {
                if (Enyint < 15) {
                    Enyint++;
                    count = 255;
                }
            }
            color = count;

            light->SetColor(color, 1.0f);
            {
                light->SetTransMatrix(Pos);
            }
            break;
        }
    }

    if (Time < 0) {
        m_bEnabled = 0;
    }
}

ccBossEffMagicalBall::ccBossEffMagicalBall(float ren, float* pos, ccBossBlur* blur, ccBossEffMissileCB cbFunc)
{
    m_bEnabled = 1;
    InitData(ren, pos, blur, cbFunc);
}

ccBossEffMagicalBall::~ccBossEffMagicalBall()
{
    if (EffAnm) {
        delete EffAnm;
    }
    if (PlaEff) {
        delete PlaEff;
    }
    if (EffCmp) {
        delete EffCmp;
    }

    delete[] SBpoint1;
    delete[] SBpoint2;
    delete[] SBpoint3;

    delete[] SetT;
    delete[] TempT;

    delete[] RndSBpoint1;
    delete[] RndSBpoint2;
    delete[] RndSBpoint3;

    delete[] PlaPos;
    delete[] PlaPos2;

    delete[] Plasma_gp;
    delete[] Plasma_gp2;

    delete[] time;
    delete[] Mode;
}

void ccBossEffMagicalBall::InitData(float ran, float* Setpos, ccBossBlur* pblur, ccBossEffMissileCB func)
{
    const char* AnmStr = "ANM_ex31exp3";
    const char* PlaStr = "EFF_x007";
    const char* ClutStr = "CLT_x007c1";
    int n;
    EffCmp = 0;
    EffAnm = 0;
    PlaEff = 0;
    m_cbFunc = 0;
    blur = 0;

    if (func) {
        m_cbFunc = func;
    }
    if (pblur) {
        blur = pblur;
    }

    Effccsc = ccStream::GetCCSAdrs("xeffect");

    EffAnm = new ccAnm;
    EffAnm->SetAnm(Effccsc, AnmStr, 0);
    EffAnm->AnimateForward();
    Effccsc = ccStream::GetCCSAdrs("particle");
    PlaEff = new ccEff(Effccsc, PlaStr, 1);

    BindEffectClut(PlaEff, Effccsc, ClutStr);
    PlaEff->scaleX = 1.5f;
    PlaEff->scaleY = 1.5f;

    EffMode = 1;
    NUM = 7;
    Count = 0;
    CFLG = 1;
    Transparency = 0.5f;
    ScalePoint = 0.0f;
    Delay = 0;
    MaxScale = ran;
    color = 0xF0F28;
    sceVu0CopyVector(Pos, Setpos);
    ClearVector(Scale);
    ClearVector(Rot);

    SBpoint1 = new float[NUM][4];
    SBpoint2 = new float[NUM][4];
    SBpoint3 = new float[NUM][4];

    RndSBpoint1 = new float[NUM][4];
    RndSBpoint2 = new float[NUM][4];
    RndSBpoint3 = new float[NUM][4];

    PlaPos = new float[NUM][4];
    PlaPos2 = new float[NUM][4];

    Plasma_gp = new ccParticleGenerator*[NUM];
    Plasma_gp2 = new ccParticleGenerator*[NUM];

    SetT = new float[NUM];
    TempT = new float[NUM];

    SetSpPoint();

    time = new float[NUM];
    Mode = new int[NUM];

    for (n = 0; n < NUM; n++) {
        time[n] = -fabs(ccRandF(2.0f));
        Mode[n] = 0;
    }
}

static inline void FadeToZero(float* value, float step)
{
    float current;

    current = *value;
    current -= step;
    if (current < 0.0f) {
        current = 0.0f;
    }

    *value = current;
}

void ccBossEffMagicalBall::Draw()
{
    ccParticleGenerator* gp;
    int n;
    float trans;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();

    switch (EffMode) {
    case 1:
        if (EffCmp) {
            EffCmp->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
            EffCmp->SetTransparency(Transparency);
        }

        if (EffAnm) {
            EffAnm->SetMatrix_PosRotXYZScale(Pos, Rot, Scale);
            trans = Transparency;
            EffAnm->localtp = trans;
        }

        if (ScalePoint == 0.0f) {
            ccSeOnNote(61, 36);
            ccSeOnNote(246, 65);
        }

        ScalePoint += 1.5f * dt;
        Scale[0] = ScalePoint;
        Scale[1] = ScalePoint;
        Scale[2] = ScalePoint;
        if (ScalePoint > MaxScale) {
            EffMode++;
            Delay = 0;
            MissileSmokeGenerator[12].gLife = 150;
            MissileSmokeGenerator[10].gLife = 120;
            gp = new ccParticleGenerator(&MissileSmokeGenerator[12], &MissileSmokeForceField[13], &MissileSmokeForceField[22], 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
            gp = new ccParticleGenerator(&MissileSmokeGenerator[12], &MissileSmokeForceField[13], &MissileSmokeForceField[23], 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
            for (n = 0; n < NUM; n++) {
                Plasma_gp[n] = new ccParticleGenerator(&MissileSmokeGenerator[10], &MissileSmokeForceField[11], 0, 0, 0);
                Plasma_gp[n]->SyncPos(PlaPos[n]);
                Plasma_gp[n]->SetDistSW(0);
                startParticleGenerator(Plasma_gp[n]);
                Plasma_gp2[n] = new ccParticleGenerator(&MissileSmokeGenerator[10], &MissileSmokeForceField[11], 0, 0, 0);
                Plasma_gp2[n]->SyncPos(PlaPos2[n]);
                Plasma_gp2[n]->SetDistSW(0);
                startParticleGenerator(Plasma_gp2[n]);
            }
        }
        break;
    case 2:
        if (fixed) {
            Delay++;
            if (Delay < 120 && !(Delay % 6)) {
                ccSeOnNote(229, 60);
            }
        }
        if (Delay < 120) {
            DrawPlasma();
        }

        if (fixed && Delay == 120) {
            ccParticleGenerator* gp;

            gp = new ccParticleGenerator(&MissileSmokeGenerator[14], &MissileSmokeForceField[14], &MissileSmokeForceField[22], 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
        }

        if (fixed && Delay == 150) {
            EffMode++;
            Delay = 0;
            BlurDelay = 80;
        }
        break;
    case 3:
        if (fixed && Delay++ == BlurDelay) {
            if (blur) {
                blur->m_abgr = 0x30808080;
                blur->SetScale(1.0f);
            }

            if (m_cbFunc) {
                m_cbFunc(Pos, 2);
            }

            m_bEnabled = 0;
        }

        if (Delay > 20) {
            FadeToZero(&EffAnm->localtp, 0.05f * dt);
            if (blur) {
                DePoint = BlurDelay - Delay;
                if (DePoint > 20) {
                    blur->m_scale = 1.0f + 0.001f * DePoint;
                }
                else if (fixed) {
                    ABGR += 0xFE000000;
                    blur->SetAbgr(ABGR);
                }
            }
        }

        if (fixed && Delay == 30) {
            if (m_cbFunc) {
                m_cbFunc(Pos, 1);
            }

            ccSeOnNote(56, 55);
        }

        if (fixed && Delay == 30) {
            ccSeOnNote(35, 53);
        }

        if (fixed && Delay == 20) {
            ccParticleGenerator* gp;

            ccSeOnNote(56, 60);
            if (m_cbFunc) {
                m_cbFunc(Pos, 3);
            }

            if (blur) {
                blur->m_scale = 1.06f;
                ABGR = 0x60808080;
                blur->SetAbgr(ABGR);
            }

            scFadeDef->EntryFlash(5, 0x50FFFFFF);
            gp = new ccParticleGenerator(&MissileSmokeGenerator[15], &MissileSmokeForceField[15], &MissileSmokeForceField[22], 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
            gp = new ccParticleGenerator(&MissileSmokeGenerator[15], &MissileSmokeForceField[15], &MissileSmokeForceField[23], 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
            gp = new ccParticleGenerator(&MissileSmokeGenerator[16], &MissileSmokeForceField[15], 0, 0, 0);
            sceVu0CopyVector(gp->pos, Pos);
            gp->distSW = 0;
            startParticleGenerator(gp);
        }
        break;
    }

    if (EffAnm) {
        EffAnm->Draw();
    }
}

void ccBossEffMagicalBall::DrawPlasma()
{
    int n;
    int c;
    sceVu0FVECTOR PlPos;
    sceVu0FVECTOR Dammy;
    sceVu0FVECTOR PlPos2;
    sceVu0FMATRIX Mat;
    sceVu0FMATRIX Mat2;
    int nrot;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();

    ClearVector(Dammy);
    sceVu0UnitMatrix(Mat);

    for (n = 0; n < NUM; n++) {
        if (time[n] >= 0.0f) {
            if (time[n] > 1.0f) {
                time[n] = 0.0f;
                Mode[n]++;
            }

            // Retail: PlPos keeps its last value in the other states

            switch (Mode[n]) {
            case 1:

                Spline(PlPos, SBpoint3[n], SBpoint3[n], SBpoint2[n], SBpoint1[n], time[n]);

                break;

            case 2:
                Spline(PlPos, SBpoint3[n], SBpoint2[n], SBpoint1[n], Dammy, time[n]);

                break;

            case 3:
                Spline(PlPos, SBpoint2[n], SBpoint1[n], Dammy, Dammy, time[n]);

                break;
            case 4:

                if (n != 0) {
                    if (n % 3 == 0) {
                        if (m_cbFunc) {
                            m_cbFunc(Pos, 0);
                        }
                    }
                }

                Mode[n] = 0;

                SBpoint1[n][3] = 1.0f;
                SBpoint2[n][3] = 1.0f;
                SBpoint3[n][3] = 1.0f;

                SetT[n] -= TempT[n];
                break;
            }

            if (SetT[n] < 0.0f) {
                SetT[n] = 1.0f;
            }
            sceVu0CopyVector(PlPos2, PlPos);
            sceVu0UnitMatrix(Mat);

            sceVu0RotMatrixX(Mat, Mat, Rot[0]);
            sceVu0RotMatrixY(Mat, Mat, Rot[1]);
            sceVu0RotMatrixZ(Mat, Mat, Rot[2]);

            sceVu0RotMatrixX(Mat2, Mat, -3.1415927f);

            sceVu0ApplyMatrix(PlPos, Mat, PlPos);
            sceVu0ApplyMatrix(PlPos2, Mat2, PlPos2);

            sceVu0AddVector(PlaPos[n], Pos, PlPos);
            sceVu0AddVector(PlaPos2[n], Pos, PlPos2);
        }

        time[n] += 0.2f * dt;
    }

    if (fixed) {
        Count++;
        c = Count % 30;
        if (c == 0) {
            CFLG = -CFLG;
        }
    }

    for (nrot = 0; nrot < 3; nrot++) {
        Rot[nrot] += 0.03f * dt;
        if (Rot[nrot] > 3.1415927f) {
            Rot[nrot] -= 6.2831855f;
        }
        if (Rot[nrot] < -3.1415927f) {
            Rot[nrot] += 6.2831855f;
        }
    }
}

void ccBossEffMagicalBall::SetSpPoint()
{
    int n;
    sceVu0FMATRIX Mat;

    for (n = 0; n < NUM; n++) {
        ClearVector(SBpoint1[n]);
        ClearVector(SBpoint2[n]);
        ClearVector(SBpoint3[n]);

        ClearVector(RndSBpoint1[n]);
        ClearVector(RndSBpoint2[n]);
        ClearVector(RndSBpoint3[n]);

        sceVu0UnitMatrix(Mat);

        sceVu0RotMatrixX(Mat, Mat, ccRandF(3.1415927f));
        sceVu0RotMatrixY(Mat, Mat, ccRandF(3.1415927f));

        SBpoint1[n][0] = 150.0 + fabs(ccRandF(100.0f));
        SBpoint1[n][1] = -fabs(ccRandF(100.0f)) - 350.0;
        SBpoint1[n][2] = 150.0 + fabs(ccRandF(100.0f));

        sceVu0ApplyMatrix(SBpoint1[n], Mat, SBpoint1[n]);

        SBpoint2[n][0] = 150.0 + fabs(ccRandF(100.0f));
        SBpoint2[n][1] = -fabs(ccRandF(100.0f)) - 750.0;
        SBpoint2[n][2] = 150.0 + fabs(ccRandF(100.0f));

        sceVu0ApplyMatrix(SBpoint2[n], Mat, SBpoint2[n]);

        SBpoint3[n][0] = ccRandF(100.0f);
        SBpoint3[n][1] = -17.5 * MaxScale;
        SBpoint3[n][2] = ccRandF(100.0f);

        sceVu0ApplyMatrix(SBpoint3[n], Mat, SBpoint3[n]);

        RndSBpoint1[n][0] = ccRandF(10.0f);
        RndSBpoint1[n][1] = ccRandF(10.0f);
        RndSBpoint1[n][2] = ccRandF(15.0f);

        RndSBpoint2[n][0] = ccRandF(10.0f);
        RndSBpoint2[n][1] = ccRandF(5.0f);
        RndSBpoint2[n][2] = ccRandF(5.0f);

        RndSBpoint3[n][0] = ccRandF(5.0f);
        RndSBpoint3[n][1] = ccRandF(10.0f);
        RndSBpoint3[n][2] = ccRandF(8.0f);

        SetT[n] = 1.0f;
        TempT[n] = fabs(ccRandF(0.1f));
    }
}

void ccBossEffMagicalBall::Spline(float* pos, float* p1, float* p2, float* p3, float* p4, float time)
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T3;
    float T2;

    T2 = time * time;
    T3 = time * time * time;

    // Catmull-Rom basis weights for the four control points.
    b1 = -0.5f * T3 + T2 - 0.5f * time;
    b2 = 1.0f + (1.5f * T3 + -2.5f * T2);
    b3 = 0.5f * time + (-1.5f * T3 + 2.0f * T2);
    b4 = 0.5f * T3 - 0.5f * T2;

    pos[0] = p1[0] * b1 + p2[0] * b2 + p3[0] * b3 + p4[0] * b4;
    pos[1] = p1[1] * b1 + p2[1] * b2 + p3[1] * b3 + p4[1] * b4;
    pos[2] = p1[2] * b1 + p2[2] * b2 + p3[2] * b3 + p4[2] * b4;
    pos[3] = 1.0f;
}

HellSpecialExpress::HellSpecialExpress(float* pos, HeDataSet* func)
{
    Clear();
    Init(pos, func);
}

void HellSpecialExpress::Clear()
{
    int n;

    HellDataSet.blur = 0;
    HellDataSet.bossCam = 0;
    HellDataSet.cbFunc = 0;
    EndCount = 0;
    SoulNum = 0;
    ccsc = 0;
    BungAnm = 0;
    BungStartFlg = 0;
    target = 0;

    ClearVector(Spoint1);
    ClearVector(Spoint2);
    ClearVector(Spoint3);
    ClearVector(Spoint4);

    ClearVector(BungPos);
    ClearVector(BungRot);
    ClearVector(BungScale);

    ClearVector(targetCamPos);

    for (n = 0; n < std::ssize(DCount); n++) {
        DCount[n] = 0;
        time[n] = 0.0f;
        ActProccess[n] = 0;
        Sgp[n] = 0;
        Kgp[n] = 0;
        Pgp[n] = 0;
        ClearVector(Pos[n]);
    }
}

void HellSpecialExpress::Init(float* pos, HeDataSet* dataSet)
{
    int n;
    sceVu0FVECTOR tmpPos, tmpRot;
    sceVu0FMATRIX tmpMat;
    float Rot, REflg;
    ccClutChunk* NewClt;
    ccClutChunk* OldClt;
    sceVu0CopyVector(Spoint1, pos);
    sceVu0CopyVector(Spoint2, pos);
    sceVu0CopyVector(Spoint3, pos);
    sceVu0CopyVector(Spoint4, pos);

    cameraGetRot(tmpRot, camID);

    REflg = 1.2f;

    if (dataSet->KyviaLV == 3) {
        REflg = -2.0f;
    }

    sceVu0UnitMatrix(tmpMat);
    ClearVector(tmpPos);

    tmpPos[1] = 800.0f * REflg;

    Rot = tmpRot[2];
    Rot += 3.1415927f + ccRandF(0.5f);
    if (Rot > 3.1415927f) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }
    sceVu0RotMatrixZ(tmpMat, tmpMat, Rot);
    sceVu0RotMatrixX(tmpMat, tmpMat, ccRandF(0.2f));
    sceVu0ApplyMatrix(tmpPos, tmpMat, tmpPos);
    tmpPos[2] += 200.0f;
    if (dataSet->KyviaLV == 2) {
        tmpPos[2] += 300.0f;
    }
    sceVu0AddVector(Spoint3, Spoint4, tmpPos);

    sceVu0UnitMatrix(tmpMat);
    ClearVector(tmpPos);
    tmpPos[1] = 800.0f * REflg;
    Rot = tmpRot[2];
    Rot += 3.1415927f + ccRandF(0.5f);
    if (Rot > 3.1415927f) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }
    sceVu0RotMatrixZ(tmpMat, tmpMat, Rot);
    sceVu0RotMatrixX(tmpMat, tmpMat, ccRandF(0.2f));
    sceVu0ApplyMatrix(tmpPos, tmpMat, tmpPos);
    tmpPos[2] += 200.0f;
    if (dataSet->KyviaLV == 2) {
        tmpPos[2] += 200.0f;
    }
    sceVu0AddVector(Spoint2, Spoint3, tmpPos);

    sceVu0UnitMatrix(tmpMat);
    ClearVector(tmpPos);
    tmpPos[1] = 800.0f * REflg;
    Rot = tmpRot[2];
    Rot += 3.1415927f + ccRandF(0.5f);
    if (Rot > 3.1415927f) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }
    sceVu0RotMatrixZ(tmpMat, tmpMat, Rot);
    sceVu0RotMatrixX(tmpMat, tmpMat, ccRandF(0.2f));
    sceVu0ApplyMatrix(tmpPos, tmpMat, tmpPos);
    tmpPos[2] -= 200.0f;

    sceVu0AddVector(Spoint1, Spoint2, tmpPos);

    sceVu0UnitMatrix(tmpMat);
    ClearVector(tmpPos);
    tmpPos[1] = 1600.0f;
    tmpPos[2] = 100.0f + 300.0f * (1.0f - REflg);
    sceVu0RotMatrixZ(tmpMat, tmpMat, tmpRot[2]);
    sceVu0ApplyMatrix(tmpPos, tmpMat, tmpPos);
    sceVu0AddVector(targetCamPos, Spoint4, tmpPos);
    for (n = 0; n < std::ssize(ActProccess); n++) {
        ActProccess[n] = 1;
    }

    EndCount = 70;

    SoulNum = 3;

    ccsc = ccStream::GetCCSAdrs("xeffect");
    BungAnm = new ccAnm;
    BungAnm->SetAnm(ccsc, "ANM_ex31lhit", 0);

    NewClt = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_exx004c1", 0);
    OldClt = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_exx004", 0);
    BungAnm->ChangeClut(NewClt, OldClt);

    sceVu0CopyVector(BungPos, Spoint4);
    BungScale[0] = BungScale[1] = BungScale[2] = 8.0f;

    for (n = 0; n < SoulNum; n++) {
        Sgp[n] = new ccParticleGenerator(&MissileSmokeGenerator[18], &MissileSmokeForceField[13], 0, 0, 0);
        Sgp[n]->SyncPos(Pos[n]);
        Sgp[n]->SetDistSW(0);

        startParticleGenerator(Sgp[n]);

        Kgp[n] = new ccParticleGenerator(&MissileSmokeGenerator[19], &MissileSmokeForceField[13], 0, 0, 0);
        Kgp[n]->SyncPos(Pos[n]);
        Kgp[n]->SetDistSW(0);

        startParticleGenerator(Kgp[n]);

        Pgp[n] = new ccParticleGenerator(&MissileSmokeGenerator[21], &MissileSmokeForceField[17], 0, 0, 0);
        Pgp[n]->SyncPos(Pos[n]);
        Pgp[n]->SetDistSW(0);

        startParticleGenerator(Pgp[n]);
    }

    Ogp = new ccParticleGenerator(&MissileSmokeGenerator[20], &MissileSmokeForceField[16], 0, 0, 0);
    Ogp->SyncPos(Pos[SoulNum - 1]);
    Ogp->SetDistSW(0);

    startParticleGenerator(Ogp);

    m_bEnabled = 1;

    time[1] = -0.3f;
    time[2] = -0.6f;

    if (dataSet) {
        HellDataSet = *dataSet;
    }
    HellDataSet.blur->SetAbgr(0x65808080);
    HellDataSet.blur->SetScale(1.01f);

    HellDataSet.bossCam->SetMode(5, 0.0f, 0, 0);

    HellAct = 0;
    HellCou = 0;
}

HellSpecialExpress::~HellSpecialExpress()
{
    if (BungAnm) {
        delete BungAnm;
    }
}

int HellSpecialExpress::HellStartScene()
{
    sceVu0FVECTOR damy;
    switch (HellAct) {
    case 0: {
        ccParticleGenerator* gp;

        ClearVector(damy);

        gp = new ccParticleGenerator(&MissileSmokeGenerator[26], &MissileSmokeForceField[19], &MissileSmokeForceField[20], 0, 0);
        sceVu0CopyVector(gp->pos, Spoint1);
        gp->distSW = 0;

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&MissileSmokeGenerator[27], &MissileSmokeForceField[10], &MissileSmokeForceField[21], 0, 0);
        sceVu0CopyVector(gp->pos, Spoint1);
        gp->distSW = 0;

        startParticleGenerator(gp);

        damy[2] = 200.0f;
        Spline(Pos[0], Spoint1, Spoint1, Spoint2, Spoint3, time[0]);
        sceVu0AddVector(damy, Pos[0], damy);
        HellDataSet.bossCam->SetFreeCamPosView(targetCamPos, damy);

        HellAct++;
        ccSeOnNote(0xAE, 0x24);
        break;
    }
    case 1:
        if (!PC_IsFixedTick()) {
            break;
        }
        HellCou++;
        if (HellCou == 70) {
            ccParticleGenerator* gp;
            HellAct++;
            HellCou = 0;

            gp = new ccParticleGenerator(&MissileSmokeGenerator[28], 0, 0, 0, 0);
            sceVu0CopyVector(gp->pos, Spoint1);
            gp->distSW = 0;

            startParticleGenerator(gp);
        }
        if (HellCou == 10) {
            ccSeOnNote(0xAE, 0x26);
        }
        break;
    case 2:

        return 1;
    default:

        return 1;
    }

    return 0;
}

void HellSpecialExpress::Draw()
{
    unsigned int abgr;
    float scale;
    sceVu0FVECTOR damy;

    ClearVector(damy);
    if (HellStartScene()) {
        if (!BungStartFlg) {
            int num;

            if (PC_IsFixedTick()) {
                HellCou++;
                if (HellCou == 15) {
                    ccSeOnNote(0xA5, ccRand() % 5 + 55);
                    HellCou = 0;
                }
            }

            for (num = 0; num < SoulNum; num++) {
                if (time[num] >= 0.0f) {
                    if (time[num] > 1.0f) {
                        time[num] = 0.0f;
                        ActProccess[num]++;
                        if (ActProccess[num] == 4) {
                            ccSeOnNote(56, 60);
                        }
                    }

                    switch (ActProccess[num]) {
                    case 1:
                        Spline(Pos[num], Spoint1, Spoint1, Spoint2, Spoint3, time[num]);
                        break;
                    case 2:
                        Spline(Pos[num], Spoint1, Spoint2, Spoint3, Spoint4, time[num]);
                        break;
                    case 3:
                        Spline(Pos[num], Spoint2, Spoint3, Spoint4, Spoint4, time[num]);
                        break;
                    case 4:
                        if (num == 0) {
                            ccParticleGenerator* gp;

                            ActProccess[num]++;
                            gp = new ccParticleGenerator(&MissileSmokeGenerator[22], &MissileSmokeForceField[9], 0, 0, 0);
                            sceVu0CopyVector(gp->pos, Spoint4);
                            gp->distSW = 0;
                            startParticleGenerator(gp);
                        }

                        if (num == SoulNum - 1 && PC_IsFixedTick()) {
                            abgr = HellDataSet.blur->m_abgr;
                            if (abgr >= 0x50808080) {
                                abgr -= 0x1000000;
                            }

                            HellDataSet.blur->m_abgr = abgr;
                            if (EndCount-- <= 0 && HellDataSet.blur->m_abgr <= 0x60808080U) {
                                ccParticleGenerator* gp;
                                int n;

                                BungStartFlg = 1;
                                ccSeOnNote(69, 60);
                                ccSeOnNote(35, 48);
                                ccSeOnNote(56, 55);
                                gp = new ccParticleGenerator(&MissileSmokeGenerator[23], &MissileSmokeForceField[9], &MissileSmokeForceField[17], 0, 0);
                                sceVu0CopyVector(gp->pos, Spoint4);
                                gp->distSW = 0;
                                startParticleGenerator(gp);
                                gp = new ccParticleGenerator(&MissileSmokeGenerator[24], &MissileSmokeForceField[13], &MissileSmokeForceField[18], 0, 0);
                                sceVu0CopyVector(gp->pos, Spoint4);
                                gp->distSW = 0;
                                startParticleGenerator(gp);
                                gp = new ccParticleGenerator(&MissileSmokeGenerator[25], &MissileSmokeForceField[17], 0, 0, 0);
                                sceVu0CopyVector(gp->pos, Spoint4);
                                gp->distSW = 0;
                                startParticleGenerator(gp);
                                if (HellDataSet.cbFunc) {
                                    HellDataSet.cbFunc(HellDataSet.target);
                                }

                                if (ccCheckParticleGenerator(Ogp)) {
                                    Ogp->ParticleKill();
                                    Ogp = 0;
                                }

                                for (n = 0; n < SoulNum; n++) {
                                    if (ccCheckParticleGenerator(Sgp[n])) {
                                        Sgp[n]->ParticleKill();
                                        Sgp[n] = 0;
                                    }

                                    if (ccCheckParticleGenerator(Kgp[n])) {
                                        Kgp[n]->ParticleKill();
                                        Kgp[n] = 0;
                                    }

                                    if (ccCheckParticleGenerator(Pgp[n])) {
                                        Pgp[n]->ParticleKill();
                                        Pgp[n] = 0;
                                    }
                                }
                            }
                        }
                        break;
                    }

                    if (num == 0) {
                        damy[2] = 200.0f;
                        sceVu0AddVector(damy, Pos[0], damy);
                        HellDataSet.bossCam->SetFreeCamPosView(targetCamPos, damy);
                    }
                }

                if (ActProccess[num] < 4) {
                    time[num] += 0.02f * PC_DtScale();
                }
            }

            return;
        }

        BungAnm->SetMatrix_PosRotXYZScale(BungPos, BungRot, BungScale);
        if (BungAnm->AnimateForward()) {
            if (!PC_IsFixedTick()) {
                return; // (the blur fades a step per tick)
            }
            abgr = HellDataSet.blur->m_abgr;
            scale = HellDataSet.blur->m_scale;
            FadeBlurScale(this, scale);
            if (CanFadeBlur(abgr)) {
                FadeBlurColor(this, abgr);
                return;
            }

            HellDataSet.blur->SetScale(1.0f);
            m_bEnabled = 0;
            HellDataSet.bossCam->SetMode(6, 0.0f, 0, 0);
            return;
        }

        BungAnm->Draw();
        BungAnm->Draw();
        damy[0] = 20.0f;
        damy[1] = 20.0f;
        damy[2] = 40.0f;
        HellDataSet.bossCam->QuakeCam(damy);
    }
}

void HellSpecialExpress::Spline(float* pos, float* p1, float* p2, float* p3, float* p4, float time)
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T3;
    float T2;

    T2 = time * time;
    T3 = time * time * time;

    // Catmull-Rom basis weights for the four control points.
    b1 = -0.5f * T3 + T2 - 0.5f * time;
    b2 = 1.0f + (1.5f * T3 + -2.5f * T2);
    b3 = 0.5f * time + (-1.5f * T3 + 2.0f * T2);
    b4 = 0.5f * T3 - 0.5f * T2;

    pos[0] = p1[0] * b1 + p2[0] * b2 + p3[0] * b3 + p4[0] * b4;
    pos[1] = p1[1] * b1 + p2[1] * b2 + p3[1] * b3 + p4[1] * b4;
    pos[2] = p1[2] * b1 + p2[2] * b2 + p3[2] * b3 + p4[2] * b4;
    pos[3] = 1.0f;
}

ccBossEffDead::ccBossEffDead(float* pos, float* ran, int time)
{
    sceVu0CopyVector(Pos, pos);
    if (ran) {
        sceVu0CopyVector(Ran, ran);
    }

    Time = time;
    EffStep = 1;
    EffCount = 0;
    m_bEnabled = 1;
}

ccBossEffDead::~ccBossEffDead()
{
}

void ccBossEffDead::Draw()
{
    if (!PC_IsFixedTick()) {
        return;
    }

    switch (EffStep) {
    case 1: {
        ccParticleGenerator* gp;
        EffStep++;
        gp = new ccParticleGenerator(BossDeadGenerator, BossDeadForceField, &BossDeadForceField[1], 0, 0);
        Pos[2] += 220.0f;
        gp->distSW = 0;
        sceVu0CopyVector(gp->pos, Pos);

        startParticleGenerator(gp);

        ccSeOnNote(56, 56);

        break;
    }
    case 2:

        if (EffCount++ == 35) {
            ccParticleGenerator* gp;
            EffStep++;
            gp = new ccParticleGenerator(&BossDeadGenerator[1], &BossDeadForceField[6], 0, 0, 0);
            Pos[2] += 20.0f;
            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, Pos);

            startParticleGenerator(gp);
            EffCount = 0;

            ccSeOnNote(104, 36);

            break;
        }
        break;
    case 3:
        if (EffCount++ == 60) {
            ccParticleGenerator* gp;
            EffStep++;
            gp = new ccParticleGenerator(&BossDeadGenerator[1], &BossDeadForceField[3], &BossDeadForceField[2], 0, 0);
            Pos[2] += 20.0f;
            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, Pos);

            startParticleGenerator(gp);
            EffCount = 0;

            break;
        }
        break;
    case 4:
        if (EffCount++ == 20) {
            EffStep++;
            Pgp = new ccParticleGenerator(&BossDeadGenerator[2], &BossDeadForceField[4], &BossDeadForceField[2], &BossDeadForceField[5], 0);
            Pos[2] += 20.0f;
            Pgp->distSW = 0;
            sceVu0CopyVector(Pgp->pos, Pos);

            startParticleGenerator(Pgp);

            break;
        }
        break;
    case 5:
        if (!ccCheckParticleGenerator(Pgp)) {
            m_bEnabled = 0;
        }
        break;
    }
}

ccBossEffCinemaFade::ccBossEffCinemaFade(CinemaDataSet* Data)
{
    Clear();
    Init(Data);

    m_name = new ccMask(128, 0);
    m_name->layer = m_layer;
    m_texTransparency = 0.0f;
    m_drawNameFlag = 0;
    m_cinemaName = 0;
}

void ccBossEffCinemaFade::SetupSkillName(CINEMASKILLNAME_T* c)
{
    const char* ccsName;
    int field;
    if (!c) {
        return;
    }

    field = game->field;
    switch (field) {
    case 9:
        ccsName = "x01";
        break;
    case 10:
        ccsName = "x02";
        break;
    case 11:
        ccsName = "x03";
        break;
    case 12:
        ccsName = "x04";
        break;
    default:
        ccsName = c->ccsName;
        break;
    }

    m_name->SetTex(ccsName, c->texName, 1);

    m_texTransparency = 0.0f;

    m_drawNameFlag = 1;

    m_cinemaName = c;
}

inline CINEMASKILLNAME_T* CinemaSkillName(int skillID)
{
    CINEMASKILLNAME_T* name;

    if (skillID < 0 || skillID >= 79) {
        return 0;
    }

    name = &_g_cinemaSkillName[skillID];
    if (game->field >= 9 && game->field < 13) {
        return name;
    }

    if (!name->ccsName || !name->texName) {
        return 0;
    }

    return name;
}

void ccBossEffCinemaFade::CinemaOn(int skillID)
{
    CINEMASKILLNAME_T* c;
    c = CinemaSkillName(skillID);
    if (c) {
        SetupSkillName(c);
    }
    CineMode = 2;
}

void ccBossEffCinemaFade::CinemaOnSkill(int skillID)
{
    CINEMASKILLNAME_T* c;
    c = FieldSkillName(skillID);
    if (c) {
        SetupSkillName(c);
    }
    CineMode = 2;
}

void ccBossEffCinemaFade::CinemaOff()
{
    CineMode = 4;
}

static inline void SetFadeLayer(ccScFade* fade, ccLayer* layer)
{
    fade->layer = layer;
}

void ccBossEffCinemaFade::Init(CinemaDataSet* Data)
{
    int i;

    m_layer = new ccLayer;
    m_layer->Init(241, sysLayer.view);
    m_layer->SetFrame(0.0f, 0.0f, SCREEN_W, SCREEN_H);
    scfade = new ccScFade[2];

    for (i = 0; i < 2; i++) {
        scfade[i].Init();
        SetFadeLayer(&scfade[i], m_layer);
    }

    CinemaHight = 30;

    CinemaData.TopX = 0.0f;
    CinemaData.TopY = 0.0f;

    CinemaData.BotX = 0.0f;
    CinemaData.BotY = 354.0f;

    NowCinemaData.TopX = 0.0f;
    NowCinemaData.TopY = CinemaHight;

    NowCinemaData.BotX = 0.0f;
    NowCinemaData.BotY = -CinemaHight;

    m_bEnabled = 1;
}

void ccBossEffCinemaFade::Clear()
{
    m_layer = 0;
    scfade = 0;
    CineMode = 0;
    CinemaHight = 0;
}

ccBossEffCinemaFade::~ccBossEffCinemaFade()
{
    if (m_layer) {
        delete m_layer;
    }
    if (scfade) {
        delete[] scfade;
    }
    Clear();

    delete m_name;
}
// The bars' ease, x / 1.5 a frame: retail's division in classic.
static inline float PcCinemaEase(float x)
{
    return PC_DynamicTimestepActive() ? x * (1.0f - PC_DampFactor(1.0f / 3.0f, PC_DtScale())) : x / 1.5f;
}

void ccBossEffCinemaFade::Draw()
{
    ccMask* n;
    int flg;
    int Color;
    if (m_drawNameFlag) {
        n = m_name;

        n->transp = m_texTransparency;
        n->SetTexPos(0, m_cinemaName->nameIndex * 20, 1);
        n->SetDrawSize(256.0f, 20.0f);
        n->SetTexelSize(256, 20);
        n->SetPos(128.0f, 10.0f);
        n->MakePacket(0, 1);
        n->SendPacket();
    }
    // The bars are a 1-frame flash re-entered every call: replace the last one, or the four slots run out.
    if (PC_DynamicTimestepActive()) {
        scfade[0].Init();
        scfade[1].Init();
    }

    flg = 0;

    Color = 0x80000000;

    switch (CineMode) {
    case 0:

        m_drawNameFlag = 0;
        break;
    case 1:
        flg = 1;
        scfade[0].EntryFlash(flg, Color, 0.0f, CinemaData.TopY, 512.0f, CinemaHight);
        scfade[1].EntryFlash(flg, Color, 0.0f, CinemaData.BotY, 512.0f, CinemaHight);

        if (m_texTransparency < 1.0f) {
            float t = m_texTransparency;
            t += 0.06666667f * PC_DtScale();
            if (t >= 1.0f) {
                t = 1.0f;
            }
            m_texTransparency = t;
        }
        break;
    case 2:

        CineMode = 3;
        flg = 1;
        scfade[0].EntryFlash(flg, Color, 0.0f, tempDat.TopY, 512.0f, CinemaHight);
        scfade[1].EntryFlash(flg, Color, 0.0f, tempDat.BotY, 512.0f, CinemaHight);
        break;
    case 3: {
        if (NowCinemaData.TopY) {
            NowCinemaData.TopY = PcCinemaEase(NowCinemaData.TopY);
            if (fabs(NowCinemaData.TopY) < 1.0) {
                NowCinemaData.TopY = 0.0f;
            }
            flg++;
        }
        tempDat.TopY = CinemaData.TopY - NowCinemaData.TopY;

        if (NowCinemaData.BotY) {
            NowCinemaData.BotY = PcCinemaEase(NowCinemaData.BotY);
            if (fabs(NowCinemaData.BotY) < 1.0) {
                NowCinemaData.BotY = 0.0f;
            }
            flg++;
        }
        tempDat.BotY = CinemaData.BotY - NowCinemaData.BotY;

        scfade[0].EntryFlash(1, Color, 0.0f, tempDat.TopY, 512.0f, CinemaHight);
        scfade[1].EntryFlash(1, Color, 0.0f, tempDat.BotY, 512.0f, CinemaHight);

        if (!flg) {
            CineMode = 1;
            NowCinemaData.TopY = CinemaHight;
            NowCinemaData.BotY = -CinemaHight;
        }
        break;
    }
    case 4:

        flg = 1;
        CineMode = 5;

        scfade[0].EntryFlash(flg, Color, 0.0f, tempDat.TopY, 512.0f, CinemaHight);
        scfade[1].EntryFlash(flg, Color, 0.0f, tempDat.BotY, 512.0f, CinemaHight);

        break;
    case 5: {
        float dt = PC_DtScale();

        // The bars wait until the name has faded out
        if (m_texTransparency > 0.0f) {
            float t = m_texTransparency;
            t -= 0.1f * dt;
            if (t <= 0.0f) {
                t = 0.0f;
            }
            m_texTransparency = t;
            flg = 1;
        }
        else {
            if (NowCinemaData.TopY) {
                NowCinemaData.TopY = PcCinemaEase(NowCinemaData.TopY);
                if (fabs(NowCinemaData.TopY) < 1.0) {
                    NowCinemaData.TopY = 0.0f;
                }
                flg++;
            }
            tempDat.TopY = CinemaData.TopY - (CinemaHight - NowCinemaData.TopY);

            if (NowCinemaData.BotY) {
                NowCinemaData.BotY = PcCinemaEase(NowCinemaData.BotY);
                if (fabs(NowCinemaData.BotY) < 1.0) {
                    NowCinemaData.BotY = 0.0f;
                }
                flg++;
            }
            tempDat.BotY = CinemaData.BotY + (CinemaHight + NowCinemaData.BotY);
        }
        scfade[0].EntryFlash(1, Color, 0.0f, tempDat.TopY, 512.0f, CinemaHight);
        scfade[1].EntryFlash(1, Color, 0.0f, tempDat.BotY, 512.0f, CinemaHight);

        if (!flg) {
            NowCinemaData.TopY = CinemaHight;
            NowCinemaData.BotY = -CinemaHight;
            CineMode = 0;
        }

        break;
    }
    case 6:

        m_bEnabled = 0;
        break;
    }

    for (int i = 0; i < 2; i++) {
        scfade[i].SendPacket();
    }
}

ccBossEffWaveShock::ccBossEffWaveShock(float* p, float* d, float s)
{
    ccStream* ccsc;

    ccsc = ccStream::GetCCSAdrs("xeffect");
    sceVu0CopyVector(pos, p);
    ClearVector(dirc);
    scale = s;
    anm = new ccAnm;
    anm->SetAnm(static_cast<ccAnmChunk*>(ccsc->GetChunkAdrsF("ANM_ex31lhit", 0)), 0);
    m_bEnabled = 1;
    ccBossEffEruptionCreate(pos, 158, 100.0f, 10.0f);
}

ccBossEffWaveShock::~ccBossEffWaveShock()
{
    delete anm;
}

void ccBossEffWaveShock::Draw()
{
    sceVu0FVECTOR s;
    int ret;

    s[0] = s[1] = s[2] = 5.0f * scale;
    s[3] = 1.0f;

    ret = anm->AnimateForward();
    anm->SetMatrix_PosRotZYXScale(pos, dirc, s);

    anm->Draw();

    if (ret) {
        m_bEnabled = 0;
    }
}

ccBossEffNeedle::ccBossEffNeedle(float* p, float l, float v, float a, int n, short t1, short t2, short t3)
{
    int i;
    NEEDLE_T* ndl;
    sceVu0FVECTOR dirc;
    ccStream* ccsc;
    ccsc = ccStream::GetCCSAdrs("xeffect");

    sceVu0CopyVector(pos, p);
    velocity = v;
    length = l;
    transparency = a;
    trans1 = (1.0f - a) / t1;
    trans2 = t2;
    trans3 = -1.0f / t2;
    needleNum = n;
    breturn = 0;

    ndl = new NEEDLE_T[n];
    needle = ndl;
    for (i = 0; i < n; i++) {
        ndl->needle = new ccObj(ccsc, "OBJ_ex71body2");

        dirc[0] = ccRandF(3.1415927f);
        dirc[1] = ccRandF(3.1415927f);
        dirc[2] = ccRandF(3.1415927f);
        dirc[3] = 1.0f;

        sceVu0CopyVector(ndl->dirc, dirc);
        ndl++;
    }

    actProccess = 0;

    m_bEnabled = 1;
}

ccBossEffNeedle::~ccBossEffNeedle()
{
    NEEDLE_T* ndl = needle;
    int nmax = needleNum;

    for (int i = 0; i < nmax; i++) {
        delete ndl->needle;
        ndl++;
    }

    delete[] needle;
}

void ccBossEffNeedle::Draw()
{
    int i;
    int nmax;
    NEEDLE_T* ndl;
    sceVu0FMATRIX mat;
    float alpha;
    float t1;
    float t3;
    float len;
    short t2;
    float dt = PC_DtScale();
    nmax = needleNum;

    alpha = transparency;
    t1 = trans1;
    t3 = trans3;
    len = length / 200.0f;
    t2 = trans2;

    if (len < 0.0f) {
        len = 0.0f;
    }

    ndl = needle;

    ccDrawEnv::active->SetFogBlend(75.0f, 0);

    for (i = 0; i < nmax; i++) {
        sceVu0UnitMatrix(mat);

        mat[0][0] = 0.5f;
        mat[1][1] = 0.5f;
        mat[2][2] = len;

        sceVu0RotMatrixX(mat, mat, -1.5707964f);
        sceVu0RotMatrixX(mat, mat, ndl->dirc[0]);
        sceVu0RotMatrixY(mat, mat, ndl->dirc[1]);
        sceVu0RotMatrixZ(mat, mat, ndl->dirc[2]);

        sceVu0TransMatrix(mat, mat, pos);

        SetFrameMatrix(ndl->needle, mat);
        ndl->needle->SetTransparency(alpha);
        ndl->needle->Draw(1.0f);
        ndl++;
    }
    ccDrawEnv::active->ResetFogBlend();

    switch (actProccess) {
    case 0:
        length += velocity * dt;
        alpha += t1 * dt;
        if (alpha >= 1.0f) {
            ccSeOn3D(231, pos);
            alpha = 1.0f;
            actProccess++;
        }
        break;
    case 1:

        if (PC_IsFixedTick() && t2-- <= 0) {
            actProccess++;
        }
        break;
    case 2:

        length -= velocity * dt;
        alpha += t3 * dt;
        if (alpha <= 0.0f) {
            m_bEnabled = 0;
        }
        break;
    }
    transparency = alpha;
    trans2 = t2;
}

ccBossEffMeteoSworm::ccBossEffMeteoSworm(float* sp, float* ep, int n, float radius, float v, sceVu0FVECTOR* syncPos)
{
    float rad;
    sceVu0FVECTOR posP, tposP, tpos, offset;
    int i;
    METEO_T* meteo;
    sceVu0FMATRIX mat;
    ccOmniLight* light;

    meteo = new METEO_T[n];
    m_meteoNum = n;
    m_meteoTbl = meteo;
    m_syncPos = syncPos;

    for (i = 0; i < n - 1; i++) {
        ccTransPosW2P(posP, sp);
        ccTransPosW2P(tposP, ep);

        sceVu0UnitMatrix(mat);
        ClearVector(offset);
        rad = ccRandF(3.1415927f);

        offset[0] = ccRandF(radius);
        sceVu0TransMatrix(mat, mat, offset);
        sceVu0RotMatrixZ(mat, mat, rad);
        ClearVector(offset);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(tposP, tposP, offset);

        ccTransPosP2W(tpos, tposP);

        meteo->meteo.Init(sp, tpos, v, 0, 2.0 + fabs(ccRandF(2.0f)));
        meteo->interval = (ccRand() & 31) + 31;
        meteo->enabled = 0;
        meteo->bSEOn = 0;
        meteo->pad = 0;
        meteo++;
    }

    meteo->meteo.Init(sp, ep, v, 0, 3.0f);
    meteo->interval = 31;
    meteo->enabled = 0;
    meteo->bSEOn = 0;
    meteo->pad = 0;
    m_syncPos = syncPos;

    light = new ccOmniLight;
    ccSetColor(light->color, 0x80FFFFFF, 1.0f);
    light->intensity = 1.0f;
    light->farDownStart = 0.0f;
    light->farDownEnd = 500.0f;
    light->farDownEnd2 = 250000.0f;
    light->SetTransMatrix(sp);

    cc3d->lightGrp.AddGrp(light);
    m_light = light;

    m_bEnabled = 1;

    m_camStatus = 0;
    ClearVector(m_camPos);
    ClearVector(m_camView);
}

ccBossEffMeteoSworm::~ccBossEffMeteoSworm()
{
    if (m_meteoNum < 2) {
        delete m_meteoTbl;
    }
    else {
        delete[] m_meteoTbl;
    }
    if (m_light) {
        cc3d->lightGrp.DelGrp(m_light);
        delete m_light;
        m_light = 0;
    }
}

void ccBossEffMeteoSworm::Draw()
{
    int i;
    int n;
    METEO_T* meteo;
    int alldie;
    int unborn;
    sceVu0FVECTOR pos;
    n = m_meteoNum;
    meteo = m_meteoTbl;
    alldie = 1;
    unborn = 0;

    int fixed = PC_IsFixedTick();
    for (i = 0; i < n; i++) {
        if (fixed) {
            meteo->interval--;
        }
        if (meteo->interval < 0) {
            meteo->enabled = 1;
            if (!meteo->meteo.m_endFlag) {
                alldie = 0;
                meteo->meteo.Move();
                meteo->meteo.Draw();

                if (i == n - 1) {
                    if (m_light) {
                        m_light->SetTransMatrix(meteo->meteo.m_pos);
                    }
                    if (m_syncPos) {
                        sceVu0CopyVector(pos, meteo->meteo.m_pos);
                        pos[2] += 200.0f;
                        sceVu0CopyVector(*m_syncPos, pos);
                    }
                }

                if (!meteo->bSEOn) {
                    meteo->bSEOn = 1;

                    if (!(i & 7)) {
                        ccSeOn(57);
                    }
                }
            }

            else if (i == n - 1 && m_light) {
                cc3d->lightGrp.DelGrp(m_light);
                delete m_light;
                m_light = 0;
            }
        }
        else {
            unborn = 1;
        }

        meteo++;
    }

    if (!unborn && alldie) {
        m_bEnabled = 0;
    }
}

ccBossEffMeteo2::~ccBossEffMeteo2()
{
    delete m_anmFire;
    delete m_cmpLight;
}

void ccBossEffMeteo2::Init(float* sp, float* ep, float v, ccBossEffMeteoCB cbFunc, float accel)
{
    float tan;
    float targetDirc;
    float targetDist;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tposP;
    sceVu0FMATRIX mat;
    m_ccsc = ccStream::GetCCSAdrs("particle");

    m_endHeight = ep[2];
    m_endFlag = 0;
    m_cbFunc = cbFunc;
    sceVu0CopyVector(m_pos, sp);

    ccTransPosW2P(posP, sp);
    ccTransPosW2P(tposP, ep);
    targetDirc = ccGetDirc(posP, tposP);
    targetDist = ccGetDist(posP, tposP);
    tan = atan2f(posP[2] - tposP[2], targetDist);
    if (tan < -3.1415927f) {
        tan += 6.2831855f;
    }
    if (tan > 3.1415927f) {
        tan -= 6.2831855f;
    }
    m_dirc[0] = 0.0f;
    m_dirc[1] = tan;
    m_dirc[2] = targetDirc;
    m_dirc[3] = 1.0f;

    ZeroVector(m_velocity);
    m_velocity[0] = v;
    m_velocity[3] = 1.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, tan);
    sceVu0RotMatrixZ(mat, mat, targetDirc);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(m_velocity, mat, m_velocity);

    ClearVector(m_accel);
    if (accel > 0.0f) {
        m_accel[0] = accel;
        sceVu0ApplyMatrix(m_accel, mat, m_accel);
    }

    m_anmFire = new ccAnm;
    m_anmFire->SetAnm(m_ccsc, "ANM_x300", 0);

    m_cmpLight = new ccClump(m_ccsc, "CMP_x100");

    m_rotLight = 0.0f;
}

void ccBossEffMeteo2::Draw()
{
    sceVu0FMATRIX mat;
    ccAnm* anm;
    int anmEnd;
    sceVu0UnitMatrix(mat);

    sceVu0RotMatrixY(mat, mat, m_rotLight);
    sceVu0RotMatrixZ(mat, mat, 1.5707964f);
    sceVu0RotMatrixY(mat, mat, m_dirc[1]);
    sceVu0RotMatrixZ(mat, mat, m_dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);

    sceVu0TransMatrix(mat, mat, m_pos);

    anm = m_anmFire;
    anmEnd = anm->AnimateForward();
    SetFrameMatrix(anm, mat);
    anm->Draw();
    if (anmEnd) {
        anm->SetAnm(m_ccsc, "ANM_x300", 0);
    }

    SetFrameMatrix(m_cmpLight, mat);
    m_cmpLight->Draw();

    m_rotLight += 0.10471976f * PC_DtScale();
    if (m_rotLight < -3.1415927f) {
        m_rotLight += 6.2831855f;
    }
    if (m_rotLight > 3.1415927f) {
        m_rotLight -= 6.2831855f;
    }
}

void ccBossEffMeteo2::Move()
{
    sceVu0FVECTOR posP;
    float v;
    sceVu0FVECTOR r, spd;
    sceVu0FVECTOR pos;
    float dt = PC_DtScale();
    ccTransPosW2P(posP, m_pos);
    for (int i = 0; i < 3; i++) {
        posP[i] += m_velocity[i] * dt;
    }
    ccTransPosP2W(m_pos, posP);

    for (int i = 0; i < 3; i++) {
        m_velocity[i] += m_accel[i] * dt;
    }

    if (m_pos[2] <= m_endHeight) {
        m_endFlag = 1;

        sceVu0CopyVector(pos, m_pos);
        pos[2] = m_endHeight;
        ClearVector(r);
        ClearVector(spd);
        r[0] = DEG2RAD(-0x4000);
        v = 45.0f;
        effSmokeRock(pos, r, v, 2, 1, -1);
        spd[2] = 10.0f;
        ccParticleExplode(pos, spd, 5.0f, 1);
        spd[2] = 15.0f;
        ccParticleExplode(pos, spd, 5.0f, 1);

        ccSeOn3D(35, pos);
        ccSeOn3D(40, pos);
    }
}

ccBossEffIceBreak::ccBossEffIceBreak(float* tPos, float scale)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("particle");
    const char* cmpstr[4] = { "CMP_x201a", "CMP_x201b", "CMP_x201c", "CMP_x201d" };
    ccParticleForceFieldParam* ff;
    sceVu0FVECTOR headPos;
    m_scale = scale;
    m_transparency = 0.0f;
    m_count = 0;
    m_proccess = 0;
    sceVu0CopyVector(m_tPos, tPos);

    ccRand();
    m_cmpIce = new ccClump(ccsc, cmpstr[3]);

    ff = g_IceSmokeForceField;

    sceVu0CopyVector(headPos, tPos);
    headPos[2] = 180.0f;
    m_gp = new ccParticleGenerator(&g_IceSmokeGenerator, &ff[0], &ff[1], &ff[2], 0);
    sceVu0CopyVector(m_gp->pos, headPos);
    headPos[2] += 100.0f;
    sceVu0CopyVector(m_gp->offset, headPos);
    startParticleGenerator(m_gp);

    m_bEnabled = 1;
}

ccBossEffIceBreak::~ccBossEffIceBreak()
{
    delete m_cmpIce;
    if (m_gp) {
        m_gp->ParticleKill();
    }
}

void ccBossEffIceBreak::Draw()
{
    if (PC_IsFixedTick()) {
        switch (m_proccess) {
        case 0:
            scFadeDef->EntryFlash(60, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
            m_count = 0;
            m_proccess++;
            break;
        case 1:

            m_transparency = 1.0f;
            if (m_count++ == 60) {
                m_gp->ParticleKill();
                m_gp = 0;
                m_proccess++;
                m_count = 0;
            }

            break;
        case 2:

            if (m_count++ >= 60) {
                sceVu0FVECTOR tpos, r, dirc;
                int i;
                sceVu0CopyVector(tpos, m_tPos);
                m_proccess++;
                scFadeDef->EntryFlash(30, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);

                tpos[2] += 100.0f;

                ZeroVector(dirc);
                r[0] = 0.0f;
                r[1] = 1.5707964f;
                r[2] = -3.1415927f;
                r[3] = -1.5707964f;
                for (i = 0; i < std::ssize(r); i++) {
                    dirc[2] = r[i];
                    effIceRock(tpos, dirc, 50.0f, 0.2f, 10);
                    effIceRock(tpos, dirc, 25.0f, 1.0f, 5);
                    effIceRock(tpos, dirc, 10.0f, 5.0f, 1);
                }

                m_bEnabled = 0;
            }
            break;
        }
    }

    switch (m_proccess) {
    case 1:
    case 2: {
        sceVu0FVECTOR pos, scale, dirc;
        ZeroVector(dirc);
        scale[0] = scale[1] = scale[2] = m_scale;
        scale[3] = 1.0f;

        sceVu0CopyVector(pos, m_tPos);
        m_cmpIce->SetMatrix_PosRotZYXScale(pos, dirc, scale);
        m_cmpIce->SetTransparency(m_transparency);
        m_cmpIce->Draw();
        break;
    }
    }
}

ccBossEffThunder2::ccBossEffThunder2(float* pos, float scale, int type)
{
    ccStream* ccscPtcl;
    sceVu0FVECTOR tpos;
    CONNECTION_T* co;
    ccEff* thunder;
    ccClump* bow;
    ccscPtcl = ccStream::GetCCSAdrs("particle");

    m_actCount = 0;
    m_actProccess = 0;
    m_eTransparency = 1.0f;
    m_eScale = 0.0f;
    m_anmIndex = 0;
    m_bShock = 0;
    sceVu0CopyVector(m_pos, pos);

    sceVu0CopyVector(tpos, pos);

    sceVu0CopyVector(m_connection[9].pos, tpos);

    tpos[2] = 1000.0f;
    sceVu0CopyVector(m_connection[0].pos, tpos);

    co = m_connection;

    const char* cltStr[2] = { "CLT_x012", "CLT_x012c1" };
    ccClutChunk* clt = static_cast<ccClutChunk*>(ccscPtcl->GetChunkAdrsF(cltStr[type], 0));
    int i;
    for (i = 0; i < 10; i++) {
        thunder = new ccEff(ccscPtcl, "EFF_x011", 1);
        thunder->tex.clutChunk = static_cast<ccClutChunk*>(ccscPtcl->GetChunkAdrsF("CLT_x011c2", 0));

        bow = new ccClump(ccscPtcl, "CMP_x012");
        bow->ChangeClut(clt, static_cast<ccClutChunk*>(0));

        co->thunder = thunder;
        co->bow = bow;
        co->index = ccRand() % thunder->patNum;

        co++;
    }

    m_bEnabled = 1;
}

ccBossEffThunder2::~ccBossEffThunder2()
{
    CONNECTION_T* co = m_connection;

    for (int i = 0; i < 10; i++) {
        delete co->thunder;
        delete co->bow;
        co++;
    }
}

void ccBossEffThunder2::Draw()
{
    CONNECTION_T* co;
    CONNECTION_T* nco;
    int i;
    sceVu0FVECTOR pv;
    float rotz;
    sceVu0FMATRIX mat;
    float dist;
    float dist3D;
    float dircZ;
    sceVu0FVECTOR spos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR posP;
    float tan;
    int anmIndex;

    int fixed = PC_IsFixedTick(); // (the bolt's shape changes per tick; the storm reads m_bShock == 2 on ticks)
    anmIndex = m_anmIndex;
    sceVu0CopyVector(spos, m_connection[0].pos);
    co = &m_connection[1];
    for (int i = 0; fixed && i < 8; co++, i++) {
        pv[0] = ccRandF(100.0f);
        pv[1] = 0.0f;
        pv[2] = 100.0f * -i - 100.0f;
        pv[3] = 1.0f;
        rotz = ccRandF(3.1415927f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, rotz);
        sceVu0ApplyMatrix(pv, mat, pv);
        sceVu0AddVector(co->pos, pv, spos);
    }

    co = m_connection;
    nco = co + 1;
    for (i = 0; i < anmIndex; co++, nco++, i++) {
        ccClump* bow;
        ccEff* thunder;

        ccTransPosW2P(posP, co->pos);
        ccTransPosW2P(tposP, nco->pos);
        dircZ = ccGetDirc(posP, tposP);
        dist = ccGetDist(posP, tposP);
        dist3D = ccGetDist3D(posP, tposP);
        tan = atan2f(co->pos[2] - nco->pos[2], dist);
        if (tan < -3.1415927f) {
            tan += 6.2831855f;
        }

        if (tan > 3.1415927f) {
            tan -= 6.2831855f;
        }

        sceVu0UnitMatrix(mat);
        mat[0][0] = 3.0f;
        mat[1][1] = 0.0011111111f * dist3D;
        mat[2][2] = 3.0f;
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, dircZ);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0TransMatrix(mat, mat, co->pos);
        bow = co->bow;
        SetFrameMatrix(bow, mat);
        bow->SetTransparency(m_eTransparency);
        bow->Draw();
        tan -= 1.5707964f;
        if (tan < -3.1415927f) {
            tan += 6.2831855f;
        }

        if (tan > 3.1415927f) {
            tan -= 6.2831855f;
        }

        thunder = co->thunder;
        thunder->scaleY = 0.025f * dist3D;
        thunder->scaleX = 3.0f;
        thunder->rotate = tan;
        thunder->transparency = m_eTransparency;
        thunder->Draw(co->pos, ccRand() % co->thunder->patNum);
    }

    if (fixed && anmIndex != 9) {
        anmIndex++;
        if (anmIndex == 9) {
            m_bShock = 1;
        }
    }

    if (fixed && m_bShock == 1) {
        Shock();
        m_bShock = 2;
    }
    else if (m_bShock >= 2) {
        float t;

        t = m_eTransparency;
        t -= 0.06666667f * PC_DtScale();
        if (t < 0.0f) {
            t = 0.0f;
            if (fixed && m_actCount++ == 30) {
                m_bEnabled = 0;
            }
        }

        m_eTransparency = t;
        if (fixed) {
            m_bShock = 3;
        }
    }

    m_anmIndex = anmIndex;
}

int ccBossEffThunder2::Shock()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    float v;
    int i;
    sceVu0FVECTOR expPos;
    sceVu0FVECTOR expSpd;

    sceVu0CopyVector(pos, m_pos);
    pos[2] = 10.0f;
    effFlareRing(pos, 2);

    ClearVector(rot);
    rot[0] = DEG2RAD(-0x4000);
    rot[2] = ccRandF(3.1415927f);
    v = 45.0f;
    for (int i = 0; i < 4; i++) {
        effRadiateSomething2(pos, rot, v, 4, 4);
    }

    sceVu0CopyVector(expPos, pos);
    ClearVector(expSpd);

    for (i = 0; i < 5; i++) {
        expSpd[0] = ccRandF(10.0f);
        expSpd[1] = ccRandF(10.0f);
        expSpd[2] = 10.0f * (ccRand() & 1);
        ccParticleExplode(expPos, expSpd, 5.0f, 1);
    }

    return 1;
}

ccBossEffThunderStorm::ccBossEffThunderStorm(float* sp, float radius, int num)
{
    THUNDER_T* tbl;
    int i;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    tbl = new THUNDER_T[num];

    sceVu0CopyVector(m_pos, sp);
    m_radius = radius;
    m_num = num;
    m_actCount = 0;
    m_tbl = tbl;

    for (i = 0; i < num; i++) {
        sceVu0CopyVector(pos, sp);
        ClearVector(offset);
        offset[0] = m_radius;

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);

        sceVu0AddVector(pos, pos, offset);

        tbl->thunder = new ccBossEffThunder2(pos, 3.0f, 0);
        tbl->interval = (i / 3) * 5 + 15;
        tbl->status = 0;
        tbl++;
    }

    m_bEnabled = 1;
}

ccBossEffThunderStorm::~ccBossEffThunderStorm()
{
    THUNDER_T* tbl;
    int n;
    int i;
    tbl = m_tbl;
    n = m_num;

    for (i = 0; i < n; i++) {
        delete tbl->thunder;
        tbl++;
    }
    delete[] m_tbl;
}

void ccBossEffThunderStorm::Draw()
{
    THUNDER_T* tbl;
    int n;
    int bAll;
    int i;
    tbl = m_tbl;
    n = m_num;
    bAll = 1;
    int fixed = PC_IsFixedTick();

    for (i = 0; i < n; i++) {
        if (tbl->status == 0) {
            if (fixed && tbl->interval-- == 0) {
                tbl->status = 1;
                ccSeOn(68);
                if (i & 1) {
                    ccSeOnNote(41, 67);
                }
            }
            bAll = 0;
        }
        else if (tbl->status == 1) {
            bAll = 0;
            if (tbl->thunder->m_bEnabled) {
                tbl->thunder->Draw();

                if (fixed && (i & 1) && tbl->thunder->m_bShock == 2) {
                    ccSeOn(35);
                }
            }
            else {
                tbl->status = -1;

                if (i == 0) {
                    ccBossEffMagicSquareCreate(m_pos, 1);
                    m_actProccess++;
                }
            }
        }

        tbl++;
    }

    if (fixed && m_tbl->status == -1) {
        switch (m_actCount++) {
        case 4:
        case 23:
        case 39:
        case 48:
        case 57:

            m_actProccess++;

            ccSeOnNote(68, 63 - abs(ccRand() & 7));
            break;
        default:
            if (bAll && m_actCount >= 85) {
                m_bEnabled = 0;
            }
            break;
        }
    }
}

ccBossEffBrightMagicSquare::ccBossEffBrightMagicSquare(float* sp, float* dirc, float velocity, float genR, float outR, int num, int life, int type)
{
    FOTON_T* foton;
    int n;
    int i;
    char cltChar[32];
    ccEff* eff;
    ccStream* ccscPtcl;
    ccClutChunk* cltFoton;
    sceVu0FVECTOR pos;
    sceVu0FMATRIX mat;
    ccParticleForceFieldParam* ff;

    n = num;
    foton = new FOTON_T[n];
    m_tblNum = n;
    m_tbl = foton;
    m_type = type - 3;
    m_velocity = velocity;
    m_genR = genR;
    m_outR = outR;
    m_actCount = 0;
    m_maxLife = life;
    sceVu0CopyVector(m_dirc, dirc);
    sceVu0CopyVector(m_cpos, sp);
    m_dirc[3] = 1.0f;
    if (type != 3) {
        imoq::FormatText(cltChar, "CLT_x000c%d", type - 3);
    }
    else {
        imoq::FormatText(cltChar, "CLT_x000");
    }

    ccscPtcl = ccStream::GetCCSAdrs("particle");
    cltFoton = static_cast<ccClutChunk*>(ccscPtcl->GetChunkAdrsF(cltChar, 0));
    // Unused
    for (i = 0; i < num; foton++, i++) {
        eff = new ccEff(ccscPtcl, "EFF_x000", 1);
        eff->tex.clutChunk = cltFoton;
        foton->foton = eff;
        ClearVector(pos);
        sceVu0UnitMatrix(mat);
        pos[0] = genR;
        ClearVector(foton->dirc);
        if (i & 1) {
            sceVu0RotMatrixZ(mat, mat, 3.1415927f);
            foton->dirc[2] = 3.1415927f;
        }
        else {
            sceVu0RotMatrixZ(mat, mat, 0.0f);
            foton->dirc[2] = 0.0f;
        }

        sceVu0ApplyMatrix(pos, mat, pos);
        sceVu0AddVector(foton->pos, sp, pos);
        foton->interval = (i / 2) * 10;
        foton->enabled = 0;
        sceVu0CopyVector(foton->cpos, sp);
        ff = g_energyOutForceField;
        if (dirc[3] == 1.0f) {
            foton->gp = new ccParticleGenerator(g_energyOutGenerator, &ff[1], &ff[2], 0, 0);
        }
        else if (dirc[3] == 0.0f) {
            foton->gp = new ccParticleGenerator(g_energyOutGenerator, &ff[1], 0, 0, 0);
        }
        else {
            foton->gp = new ccParticleGenerator(g_energyOutGenerator, &ff[0], &ff[1], 0, 0);
        }

        foton->gp->SyncPos(foton->pos);
        foton->bf = 0;
        foton->transparency = 0.0f;
        foton->radius = genR;
        foton->life = life;
    }

    m_bEnabled = 1;
}

ccBossEffBrightMagicSquare::~ccBossEffBrightMagicSquare()
{
    int i;
    int m;
    FOTON_T* foton;
    m = m_tblNum;
    foton = m_tbl;

    for (i = 0; i < m; i++) {
        delete foton->foton;
        foton++;
    }

    foton = m_tbl;
    if (m > 1) {
        delete[] foton;
    }
    else {
        delete foton;
    }
}

void ccBossEffBrightMagicSquare::Draw()
{
    int m;
    FOTON_T* foton;
    ccEff* eff;
    sceVu0FVECTOR offset;
    float dirc;
    float genR;
    float outR;
    int maxLife;
    float radius;
    float velocity;
    int allEnd;
    float subR;
    int life;

    allEnd = 1;
    foton = m_tbl;
    m = m_tblNum;
    maxLife = m_maxLife;
    genR = m_genR;
    outR = m_outR;
    velocity = m_velocity;
    float dt = PC_DtScale();
    int fixed = PC_IsFixedTick();
    while (m--) {
        switch (foton->enabled) {
        case 0:
            if (fixed && foton->interval-- <= 0) {
                foton->enabled = 1;
                startParticleGenerator(foton->gp);
            }

            allEnd = 0;
            break;
        case 1:
            allEnd = 0;
            foton->cpos[2] -= velocity * dt;
            dirc = foton->dirc[2];
            ClearVector(offset);
            offset[0] = foton->radius * cosf(dirc);
            offset[1] = foton->radius * sinf(dirc);
            sceVu0AddVector(foton->pos, foton->cpos, offset);
            dirc += 0.19634955f * dt;
            if (dirc < -3.1415927f) {
                dirc += 6.2831855f;
            }

            if (dirc > 3.1415927f) {
                dirc -= 6.2831855f;
            }

            foton->dirc[2] = dirc;
            subR = outR - genR;
            radius = foton->radius + (subR / maxLife) * dt;
            if (subR >= 0.0f) {
                if (radius > outR) {
                    radius = outR;
                }
            }
            else if (radius < outR) {
                radius = outR;
            }

            foton->radius = radius;
            if (fixed) {
                life = foton->life;
                if (life-- <= 0) {
                    if (ccCheckParticleGenerator(foton->gp)) {
                        foton->gp->ParticleKill();
                    }

                    foton->gp = 0;
                    life = 0;
                    foton->enabled = -1;
                }

                foton->life = life;
            }
            eff = foton->foton;
            eff->scaleY = 10.0f;
            eff->scaleX = 10.0f;
            eff->Draw(foton->pos, 0);
            break;
        }

        foton++;
    }

    if (allEnd) {
        m_bEnabled = 0;
    }
}

ccBossEffRockTower::ccBossEffRockTower(float* pos, int num)
{
    int i;
    char cmpName[16];
    char typeName[5] = "abcd";
    ccStream* ccscPtcl;
    TOWER_T* tbl;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    ccClumpChunk* cmpChunk;
    ccscPtcl = ccStream::GetCCSAdrs("particle");

    imoq::FormatText(cmpName, "CMP_x101%c", typeName[1]);
    cmpChunk = static_cast<ccClumpChunk*>(ccscPtcl->GetChunkAdrsF(cmpName, 0));

    tbl = new TOWER_T[num];
    m_towerTbl = tbl;

    for (i = 0; i < num; i++) {
        tbl->tower.Init(cmpChunk);

        ClearVector(offset);
        offset[0] = ccRandF(400.0f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(tbl->pos, pos, offset);
        tbl->pos[2] = -1000.0f;

        ClearVector(tbl->scale);
        tbl->scale[0] = tbl->scale[1] = tbl->scale[2] = 1.0f + ccRandF(0.5f);

        ClearVector(tbl->dirc);
        tbl->dirc[2] = ccRandF(3.1415927f);

        tbl->interval = ((i * 5) >> 2) + 15;
        tbl->transparency = 1.0f;
        tbl->status = 0;

        tbl++;
    }

    m_tblNum = num;
    m_actCount = 0;
    m_actProccess = 0;

    sceVu0CopyVector(m_camView, pos);
    ClearVector(m_camShakeWidth);
    m_camShakeWidth[0] = 50.0f + ccRandF(100.0f);
    m_camShakeWidth[2] = 50.0f + ccRandF(100.0f);

    m_bEnabled = 1;
}

ccBossEffRockTower::~ccBossEffRockTower()
{
    delete[] m_towerTbl;
}

void ccBossEffRockTower::Draw()
{
    TOWER_T* tbl;
    ccClump* cmp;
    int tblNum;
    int bAllEnd;
    int cnt;
    sceVu0FVECTOR spd;
    sceVu0FVECTOR r;
    float v;
    float t;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    tbl = m_towerTbl;

    tblNum = m_tblNum;
    bAllEnd = 1;
    if (fixed) {
        m_actCount++;
    }

    while (tblNum--) {
        cmp = &tbl->tower;
        cmp->SetMatrix_PosRotZYXScale(tbl->pos, tbl->dirc, tbl->scale);
        cmp->SetTransparency(tbl->transparency);
        cmp->Draw();

        switch (tbl->status) {
        case 0:

            if (fixed && tbl->interval-- == 0) {
                tbl->status++;
            }
            bAllEnd = 0;

            break;

        case 1:

            tbl->pos[2] += 33.333332f * dt;
            if (tbl->pos[2] > -100.0f) {
                tbl->pos[2] = -100.0f;
                tbl->status++;

                ClearVector(spd);

                effSmoke(tbl->pos, spd, 10.0f, 60, 114, 512, 32);

                v = 45.0f;

                ClearVector(r);
                r[0] = DEG2RAD(-0x4000);
                r[2] = ccRandF(3.1415927f);
                effRadiateSomething2(tbl->pos, r, v, 4, 4);

                cnt = tblNum & 1;
                if (cnt) {
                }
            }

            bAllEnd = 0;

            break;

        case 2:

            t = tbl->transparency;
            t -= 0.06666667f * dt;
            if (t < 0.0f) {
                t = 0.0f;
                tbl->status++;
            }
            tbl->transparency = t;

            bAllEnd = 0;
            break;
        }

        tbl++;
    }

    if (fixed && m_actProccess++ >= 30 && m_actProccess % 12 == 0) {
        ccSeOnNote(56, (abs(ccRand()) & 7) + 60);
    }

    if (bAllEnd) {
        m_bEnabled = 0;
    }
}

ccBossEffAutoSamonRing::~ccBossEffAutoSamonRing()
{
    if (m_ring) {
        delete m_ring;
    }
}

void ccBossEffAutoSamonRing::Draw()
{
    sceVu0FVECTOR s;

    s[0] = s[1] = s[2] = m_scaleSpd;
    s[3] = 1.0f;

    m_ring->BurstScale(s);
    m_ring->Draw();

    if (!m_ring->m_bEnabled) {
        m_bEnabled = 0;
        delete m_ring;
        m_ring = 0;
    }
}

ccBossEffTransform::ccBossEffTransform(float* pos)
{
    ccStream* ccsc = ccStream::GetCCSAdrs("x81");
    ccClutChunk* clt = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_ex8efc2c1", 0);
    ccClutChunk* old = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_ex8efc2", 0);

    m_cmpLay = new ccClump(ccsc, "CMP_ex8efc2");
    m_cmpLay->ChangeClut(clt, old);

    sceVu0CopyVector(m_pos, pos);
    m_count = 0;
    m_proccess = 0;

    LAY_T* lay = m_layTbl;
    for (int i = 0; i < 8; i++) {
        lay->status = 0;
        lay->count = 0;
        lay->alpha = 0.0f;
        ClearVector(lay->dirc);
        lay->dirc[1] = ccRandF(3.1415927f);
        lay->dirc[2] = ccRandF(3.1415927f);

        lay++;
    }

    m_bEnabled = 1;
}

ccBossEffTransform::~ccBossEffTransform()
{
    delete m_cmpLay;
    m_cmpLay = 0;
}

void ccBossEffTransform::Draw()
{
    ccParticleGeneratorParam* gen = g_transformGen;
    ccParticleForceFieldParam* ff = g_transformFF;

    float dt = PC_DtScale();
    switch (PC_IsFixedTick() ? m_proccess : -1) {
    case 0: {
        ccParticleGenerator* gp;

        gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
        sceVu0CopyVector(gp->pos, m_pos);
        startParticleGenerator(gp);
        ccSeOnNote(0xF6, 0x34);

        m_proccess++;

        break;
    }
    case 1: {
        int count;
        count = m_count++;

        if (count >= 30) {
            if (!(count & 15)) {
                EntryLay(2);
            }
            if (count == 60) {
                scFadeDef->EntryFlash3(120, 30, 30, 0x80FFFFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
            }
            else if (count >= 150) {
                m_count = 0;
                m_proccess++;
            }
        }

        break;
    }
    case 2:
        if (m_count++ == 30) {
            ccSeOn(0x38);
        }
        if (m_gp && !ccCheckParticleGenerator(m_gp)) {
            m_gp = 0;
        }
        if (!m_gp && m_count >= 120) {
            m_bEnabled = 0;
        }
        break;
    }

    LAY_T* lay = m_layTbl;
    ccClump* eff = m_cmpLay;
    sceVu0FVECTOR s = { 0.5f, 2.0f, 0.5f, 1.0f };
    int i;
    for (i = 0; i < 8; i++) {
        if (lay->status > 0) {
            eff->SetMatrix_PosRotZYXScale(m_pos, lay->dirc, s);
            eff->SetTransparency(lay->alpha);
            eff->Draw();

            if (lay->status == 1) {
                lay->alpha += 0.033333335f * dt;
                if (lay->alpha >= 1.0f) {
                    lay->alpha = 1.0f;
                    lay->status = 2;
                }
            }
            else if (lay->status == 2) {
                lay->alpha -= 0.033333335f * dt;
                if (lay->alpha <= 0.0f) {
                    lay->alpha = 0.0f;
                    lay->status = 0;
                }
            }
        }

        lay++;
    }
}

void ccBossEffTransform::EntryLay(int n)
{
    LAY_T* lay;
    int i;

    lay = m_layTbl;

    for (i = 0; i < 8; i++) {
        if (n <= 0) {
            break;
        }
        if (lay->status == 0) {
            lay->status = 1;
            lay->alpha = 0.0f;

            n--;
        }
        lay++;
    }
}

ccBossEffFinalPhotonFlash::ccBossEffFinalPhotonFlash(float* pos)
{
    ccStream* ccsc;

    ccsc = ccStream::GetCCSAdrs("particle");
    m_scale = 1000.0f;
    m_corona = new ccEff(ccsc, "EFF_x000", 1);
    m_corona->tex.clutChunk = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_x000c5", 0);
    sceVu0CopyVector(m_pos, pos);
    m_actProccess = 0;
    m_actCount = 0;
    m_expSE = 0;
    m_flashSE = 0;
    m_bEnabled = 1;
}

ccBossEffFinalPhotonFlash::~ccBossEffFinalPhotonFlash()
{
    delete m_corona;
}

void ccBossEffFinalPhotonFlash::Draw()
{
    ccEff* eff;
    float s;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR param;
    switch (m_actProccess) {
    case 0:

        eff = m_corona;

        if (!m_flashSE) {
            m_flashSE = 1;
            ccSeOnNote(159, 70);
        }

        eff->scaleX = eff->scaleY = m_scale;
        eff->SetRenderState(CCRS_ZENABLE, 0);
        eff->color = 0x80E0FFFF;
        eff->Draw(m_pos, 0);

        s = m_scale;
        s -= 100.0f * PC_DtScale();
        if (s < 0.0f) {
            ClearVector(dirc);
            param[0] = 0.0f;
            param[1] = 0.6666667f;
            param[2] = 10.0f;
            s = 0.0f;
            ccBossEffAutoSamonRingCreate(m_pos, dirc, param, 176);

            Explode();

            m_actProccess++;
        }
        m_scale = s;

        break;
    case 1:

        if (PC_IsFixedTick() && m_actCount++ == 60) {
            m_bEnabled = 0;
        }
        break;
    }
}

void ccBossEffFinalPhotonFlash::Explode()
{
    sceVu0FVECTOR offset;
    ccParticleGenerator* gp;
    ccParticleGenerator* gp2;
    ccParticleGenerator* gp3;
    ccParticleGenerator* gp4;
    ccParticleGenerator* gp5;
    sceVu0CopyVector(offset, m_pos);

    if (!m_expSE) {
        m_expSE = 1;
        ccSeOnNote(35, 55);
        ccSeOnNote(40, 55);
    }

    gp = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[2], 0, 0, 0);

    offset[2] += 100.0f;
    sceVu0CopyVector(gp->pos, offset);

    startParticleGenerator(gp);

    gp2 = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[2], 0, 0, 0);

    offset[2] += 70.0f;
    sceVu0CopyVector(gp2->pos, offset);

    startParticleGenerator(gp2);

    gp3 = new ccParticleGenerator(&BurstSmokeGenerator[3], &BurstSmokeForceField[2], 0, 0, 0);

    sceVu0CopyVector(gp3->pos, offset);

    startParticleGenerator(gp3);

    gp4 = new ccParticleGenerator(&BurstSmokeGenerator[4], &BurstSmokeForceField[3], &BurstSmokeForceField[2], 0, 0);

    offset[2] = 0.0f;
    sceVu0CopyVector(gp4->pos, offset);

    startParticleGenerator(gp4);

    gp5 = new ccParticleGenerator(&BurstSmokeGenerator[7], &BurstSmokeForceField[6], &BurstSmokeForceField[7], &BurstSmokeForceField[8], 0);

    offset[2] += 90.0f;
    sceVu0CopyVector(gp5->pos, offset);

    startParticleGenerator(gp5);

    ccEnemyEffDust(m_pos, 10, 5.0f);
}

enum {
    SpikeWaiting,
    SpikeFlying,
    SpikeFading,
    SpikeFinished
};

ccBossEffSpikeRain::ccBossEffSpikeRain(ccChar* ch, ccChar* master, ccBossEffSpikeRainCB funcCB)
{
    int i;
    SPIKE_T* tbl;
    ccStream* ccscEff;
    ccClumpChunk* spikeChunk;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR base;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR posP;
    float height;
    float rotZ;
    float rotY;
    float rad;
    tbl = m_spikeTbl;
    ccscEff = ccStream::GetCCSAdrs("xeffect");
    spikeChunk = static_cast<ccClumpChunk*>(ccscEff->GetChunkAdrsF("CMP_ex71body2", 0));

    sceVu0CopyVector(tpos, ch->pos);
    height = ch->base->height;
    sceVu0CopyVector(base, tpos);
    base[2] += 500.0f + height;
    tpos[2] += height / 2.0f;
    sceVu0CopyVector(m_tpos, tpos);
    ccTransPosW2P(m_tposP, tpos);

    m_dmg = 0;
    m_targetChar = ch;
    m_master = master;

    m_fallSEOne = 1;

    m_funcCB = funcCB;

    for (i = 0; i < 32; i++) {
        tbl->spike.Init(spikeChunk);
        tbl->transparency = 1.0f;
        tbl->status = SpikeWaiting;
        tbl->interval = i * 60 / 32;
        tbl->rot = 0.0f;

        ClearVector(offset);
        offset[0] = 200.0f;
        sceVu0UnitMatrix(mat);

        rad = ccRandF(3.1415927f);
        if (rad < 0.0f) {
            rad += 3.1415927f;
        }

        sceVu0RotMatrixY(mat, mat, rad);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(tbl->pos, base, offset);

        sceVu0CopyVector(pos, tbl->pos);

        ccTransPosW2P(posP, pos);
        ccTransPosW2P(tposP, tpos);
        rotY = atan2(posP[2] - tposP[2], ccGetDist(tposP, posP));
        rotZ = ccGetDirc(posP, tposP);

        ClearVector(offset);
        offset[0] = 50.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, rotY);
        sceVu0RotMatrixZ(mat, mat, rotZ);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(tbl->velocity, mat, offset);

        tbl++;
    }

    m_bFallSE = 0;
    m_bEnabled = 1;
}

void ccBossEffSpikeRain::Draw()
{
    SPIKE_T* tbl;
    int i;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tpos;
    float rotX;
    float rotZ;
    int bAllEnd = 1;
    sceVu0FVECTOR offset;
    float t;
    int bHit;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    sceVu0CopyVector(tpos, m_tpos);
    ccTransPosW2P(tposP, tpos);

    if (!ccCheckTarget(m_targetChar) || m_targetChar->condition.dead) {
        tbl = m_spikeTbl;
        i = 32;
        while (i--) {
            if (tbl->status != SpikeFinished) {
                tbl->status = SpikeFading;
            }
            tbl++;
        }
    }

    bHit = 0;
    i = 32;
    tbl = m_spikeTbl;
    while (i--) {
        if (tbl->status == SpikeFinished) {
            tbl++;
            continue;
        }

        bAllEnd = 0;

        ccTransPosW2P(posP, tbl->pos);

        sceVu0UnitMatrix(mat);
        mat[0][0] = mat[1][1] = mat[2][2] = 0.25f;

        rotX = atan2(posP[2] - tposP[2], ccGetDist(posP, tposP));
        rotZ = ccGetDirc(posP, tposP);
        sceVu0RotMatrixX(mat, mat, -1.5707964f);

        sceVu0RotMatrixX(mat, mat, rotX);
        sceVu0RotMatrixZ(mat, mat, rotZ);

        sceVu0TransMatrix(mat, mat, tbl->pos);

        tbl->spike.SetTransparency(tbl->transparency);
        SetFrameMatrix(&tbl->spike, mat);
        tbl->spike.Draw();

        if (tbl->status == SpikeWaiting) {
            if (fixed && tbl->interval-- < 0) {
                tbl->interval = 0;
                tbl->status = SpikeFlying;

                // One fall sound for the volley
                if (!m_bFallSE) {
                    m_bFallSE = 1;
                    ccSeOn3D(0x3F, m_tpos);
                }
            }
        }
        else if (tbl->status == SpikeFlying) {
            ccTransPosW2P(posP, tbl->pos);
            if (ccGetDist3D(posP, tposP) > 50.0f) {
                ClearVector(offset);
                offset[0] = 50.0f * dt;

                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixY(mat, mat, rotX);
                sceVu0RotMatrixZ(mat, mat, rotZ);
                sceVu0RotMatrixZ(mat, mat, -1.5707964f);
                sceVu0ApplyMatrix(offset, mat, offset);
                sceVu0AddVector(posP, posP, offset);
                ccTransPosP2W(tbl->pos, posP);
            }
            else {
                tbl->status = SpikeFading;

                if (m_funcCB) {
                    m_funcCB(m_targetChar, tbl->pos, i);
                }
                bHit = 1;
            }
        }
        else if (tbl->status == SpikeFading) {
            t = tbl->transparency;
            t -= 0.06666667f * dt;
            if (t < 0.0f) {
                t = 0.0f;
                tbl->status = SpikeFinished;
            }
            tbl->transparency = t;
        }

        tbl++;
    }

    if (bHit) {
        ccSeOn3D(0xAB, m_tpos);
    }

    if (bAllEnd) {
        m_bEnabled = 0;
    }
}

ccBossEffLaserShot::ccBossEffLaserShot(float* sp, float* ep, float v)
{
    ccStream* ccsc;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    float rotY;
    float rotZ;
    ccsc = ccStream::GetCCSAdrs("xeffect");

    m_laser = new ccClump(ccsc, "CMP_ex31les0");

    sceVu0CopyVector(m_pos, sp);
    sceVu0CopyVector(m_sp, sp);
    sceVu0CopyVector(m_ep, ep);

    ccTransPosW2P(spP, sp);
    ccTransPosW2P(epP, ep);

    rotY = atan2f(spP[2] - epP[2], ccGetDist(spP, epP));
    rotZ = ccGetDirc(spP, epP);

    ClearVector(offset);
    offset[0] = v;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, rotY);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(m_velocity, mat, offset);

    m_bEnabled = 1;
}

ccBossEffLaserShot::~ccBossEffLaserShot()
{
    delete m_laser;
}

void ccBossEffLaserShot::Draw()
{
    sceVu0FMATRIX mat;
    float rotX;
    float rotZ;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR spd;
    sceVu0FVECTOR rot;
    float v;
    ccTransPosW2P(spP, m_sp);
    ccTransPosW2P(epP, m_ep);

    rotX = atan2f(spP[2] - epP[2], ccGetDist(spP, epP));
    rotZ = ccGetDirc(spP, epP);

    sceVu0UnitMatrix(mat);
    mat[0][0] = mat[1][1] = mat[2][2] = 0.1f;
    sceVu0RotMatrixX(mat, mat, -1.5707964f);
    sceVu0RotMatrixX(mat, mat, rotX);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0TransMatrix(mat, mat, m_pos);

    SetFrameMatrix(m_laser, mat);

    m_laser->Draw();

    sceVu0CopyVector(sp, m_sp);
    sceVu0CopyVector(ep, m_pos);
    if (ccHitCheckLM(sp, ep, 0x20000000) != -1.0f) {
        v = 45.0f;

        ClearVector(rot);
        ClearVector(spd);
        spd[2] = 5.0f;
        ccParticleExplode(ep, spd, 5.0f, 1);
        spd[2] = 2.0f;
        ccParticleExplode(ep, spd, 5.0f, 1);

        rot[0] = DEG2RAD(-0x4000);
        rot[2] = ccRandF(3.1415927f);
        effSmokeRock(ep, rot, v, 2, 2, -1);

        m_bEnabled = 0;
    }

    ccTransPosW2P(m_pos, m_pos);
    float dt = PC_DtScale();
    for (int i = 0; i < 3; i++) {
        m_pos[i] += m_velocity[i] * dt;
    }
    ccTransPosP2W(m_pos, m_pos);
}

ccBossEffLightBallShock::ccBossEffLightBallShock(float* pos)
{
    ccStream* ccsc;
    sceVu0FVECTOR dirc;
    sceVu0FVECTOR param;

    ccsc = ccStream::GetCCSAdrs("xeffect");
    m_dome = new ccClump(ccsc, "CMP_ex31exp1");
    m_transparency = 1.0f;
    m_actCount = 0;
    m_scale = 0.0f;
    sceVu0CopyVector(m_pos, pos);
    ClearVector(dirc);
    param[0] = 0.0f;
    param[1] = 0.6666667f;
    param[2] = 10.0f;
    ccBossEffAutoSamonRingCreate(pos, dirc, param, 180);
    m_bEnabled = 1;
}

ccBossEffLightBallShock::~ccBossEffLightBallShock()
{
    delete m_dome;
}

void ccBossEffLightBallShock::Draw()
{
    sceVu0FVECTOR s;
    sceVu0FVECTOR d;
    float t;
    sceVu0FVECTOR r;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR spd;
    float scale;
    float v;
    sceVu0FMATRIX mat;
    int i;
    ClearVector(s);
    ClearVector(d);

    s[0] = s[1] = s[2] = m_scale;

    m_dome->SetMatrix_PosRotZYXScale(m_pos, d, s);
    m_dome->SetTransparency(m_transparency);
    m_dome->Draw();

    float dt = PC_DtScale();
    m_scale += 3.3333333f * dt;

    t = m_transparency;
    t -= 0.033333335f * dt;
    if (t < 0.0f) {
        m_bEnabled = 0;
    }
    m_transparency = t;

    if (PC_IsFixedTick() && m_actCount-- <= 0) {
        m_actCount = ccRand() & 15;

        for (i = 0; i < 8; i++) {
            sceVu0CopyVector(pos, m_pos);

            ClearVector(offset);
            ClearVector(spd);
            offset[0] = fabs(ccRandF(1000.0f));

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(pos, pos, offset);

            ClearVector(r);
            v = 15.0 + fabs(ccRandF(45.0f));
            r[0] = DEG2RAD(-0x4000);
            scale = 1.0 + fabs(ccRandF(20.0f));

            ccParticleExplode(pos, spd, scale, i & 1);
            effSmoke(pos, spd, scale, 30, 31, 512, 32);
            effSmokeRock(pos, r, v, 0, 1, -1);
        }
    }
}

ccBossEffStarDustFlash::ccBossEffStarDustFlash(float* p, float* tp)
{
    ccStream* ccsc;
    ccClutChunk* clut;
    ccEffChunk* chunk;
    ccEff* eff;
    STAR_T* tbl;
    int i;
    int n;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR pos;
    ccsc = ccStream::GetCCSAdrs("particle");

    chunk = (ccEffChunk*)ccsc->GetChunkAdrsF("EFF_x000", 0);
    clut = static_cast<ccClutChunk*>(ccsc->GetChunkAdrsF("CLT_x000c7", 0));
    n = 64;
    tbl = new STAR_T[n];
    m_tblNum = n;
    m_starTbl = tbl;
    m_actCount = 0;
    m_actProccess = 0;

    sceVu0CopyVector(pos, p);
    pos[2] += 200.0f;

    sceVu0CopyVector(m_pos, pos);
    sceVu0CopyVector(m_cp, pos);

    eff = &m_star;
    eff->Init(chunk, 1);
    eff->tex.clutChunk = clut;
    eff->scaleX = eff->scaleY = 10.0f;
    eff->color = 0x80E0FFFF;
    eff->SetBlendType(1);

    for (i = 0; i < n; i++) {
        ClearVector(offset);
        offset[0] = 400.0f + ccRandF(100.0f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, ccRandF(3.1415927f));
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);

        sceVu0AddVector(tbl->p, pos, offset);
        sceVu0CopyVector(tbl->bp, tbl->p);

        tbl->interval = (i / 5) * 5;

        tbl->status = 0;

        tbl->transparency = 1.0f;

        tbl->scale = 40.0f;

        tbl->velocity = 0.0f;

        tbl++;
    }

    eff = &m_energy;
    eff->Init((ccEffChunk*)ccsc->GetChunkAdrsF("EFF_x000", 0), 1);
    eff->tex.clutChunk = clut;
    eff->color = 0x80E0FFFF;
    eff->scaleX = eff->scaleY = 0.0f;
    m_eScale = 0.0f;
    m_transparency = 1.0f;
    m_energyUp = 0;

    m_oldCamID = camID;

    sceVu0CopyVector(m_targetPos, tp);
    tp[2] += 3000.0f;
    sceVu0CopyVector(m_camPos, tp);
    m_camV = -5.0f;
    m_camA = -4.9f;

    m_camRot = 0.0f;

    m_effRain = 0;
    m_bAllUp = 0;

    m_bEnabled = 1;
}

ccBossEffStarDustFlash::~ccBossEffStarDustFlash()
{ // Retail bug: scalar delete on an array
    delete m_starTbl;
    delete m_effRain;
}

void ccBossEffStarDustFlash::Draw()
{
    switch (m_actProccess) {
    case 0:
        _Generate();
        break;

    case 1:
        _Birst();
        break;

    case 2:
        _CameraDown();
        break;

    case 3:
        _Fall();
        break;

    default:
        m_bEnabled = 0;
        break;
    }
}

void ccBossEffStarDustFlash::_Generate()
{
    char allEnd;
    char allUp;
    int i;
    int n;
    STAR_T* tbl;
    ccEff* eff;
    float v;
    float s;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    allUp = allEnd = 1;
    n = m_tblNum;
    tbl = m_starTbl;
    eff = &m_star;

    if (cmn_bossCam->ResetFlg == 5) {
        sceVu0CopyVector(cmn_bossCam->CamView, m_cp);
    }

    if (m_energyUp >= m_tblNum / 3) {
        if (m_actCount < 60) {
            v = (3000.0f - m_cp[2]) / 60.0f;
            m_cp[2] += v * dt;
        }
        if (fixed) {
            m_actCount++;
        }
    }

    for (i = 0; i < n; i++) {
        switch (tbl->status) {
        case 0:
            if (fixed && tbl->interval-- < 0) {
                tbl->status++;
                tbl->interval = 0;
            }
            break;

        case 1:
            s = tbl->scale;
            s -= 8.0f * dt;
            if (s < 10.0f) {
                s = 10.0f;
                m_energyUp++;
                tbl->status = 3;
                tbl->interval = 60;
                tbl->velocity = -45.0f;
            }
            tbl->scale = s;
            break;
        case 2:
            break;

        case 3: {
            float v;
            sceVu0FVECTOR p0;
            sceVu0FVECTOR p1;
            v = (3000.0f - (tbl->p[2] - tbl->bp[2])) / 60.0f;
            tbl->p[2] += v * dt;
            if (fixed && tbl->interval-- < 0) {
                tbl->interval = (i >> 2) * 5;
                tbl->status++;

                ccTransPosW2P(p0, tbl->p);
                ccTransPosW2P(p1, m_cp);
                tbl->dist3D = ccGetDist3D(p0, p1);
            }
            break;
        }
        case 4:
            break;

        case 5:

            if (fixed && tbl->interval-- < 0) {
                tbl->interval = 45;
                tbl->status++;
                ccBossEffThunder3Create(&tbl->p, &m_cp, 1.0f, 15, 1, 1);
            }
            break;

        case 6: {
            int interval = tbl->interval;
            if (fixed) {
                tbl->interval--;
            }
            if (interval < 0) {
                _Concentrate(tbl);
            }
            break;
        }
        }

        if (tbl->status != 7) {
            allEnd = 0;
        }
        if (tbl->status != 2) {
        }

        if (tbl->status != 4) {
            allUp = 0;
        }
        if (tbl->status > 0) {
            eff->transparency = tbl->transparency;
            eff->scaleX = eff->scaleY = tbl->scale;
            eff->Draw(tbl->p, 0);
        }

        tbl++;
    }

    if (m_eScale) {
        ccEff* eff = &m_energy;
        eff->scaleX = eff->scaleY = m_eScale;
        eff->Draw(m_cp, 0);
    }

    if (allUp) {
        m_bAllUp = allUp;
        tbl = m_starTbl;
        for (i = 0; i < m_tblNum; i++) {
            tbl->interval = (i >> 2) * 5;
            tbl->status = 5;
            tbl++;
        }
    }
    if (allEnd) {
        m_actProccess++;
        m_actCount = 0;
    }

    // Once the stars rise the camera closes in on its view point
    if (m_bAllUp) {
        sceVu0FVECTOR rot;
        sceVu0FVECTOR cp;
        sceVu0FVECTOR cv;
        sceVu0FVECTOR cpP;
        sceVu0FVECTOR cvP;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR offset;

        sceVu0CopyVector(cp, cmn_bossCam->CamPos);
        sceVu0CopyVector(cv, cmn_bossCam->CamView);
        ClearVector(rot);
        ccTransPosW2P(cpP, cp);
        ccTransPosW2P(cvP, cv);
        rot[0] = atan2f(cpP[2] - cvP[2], ccGetDist(cpP, cvP));
        rot[2] = ccGetDirc(cpP, cvP);

        ClearVector(offset);
        offset[0] = 10.0f * PC_DtScale();
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixX(mat, mat, rot[0]);
        sceVu0RotMatrixZ(mat, mat, rot[2]);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(cpP, cpP, offset);
        ccTransPosP2W(cp, cpP);

        if (cmn_bossCam->ResetFlg == 5) {
            sceVu0CopyVector(cmn_bossCam->CamPos, cp);
        }
    }
}

void ccBossEffStarDustFlash::_Concentrate(STAR_T* star)
{
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    float tan;
    float dirc;
    float dist;
    float dist3D;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tposP;
    float t;
    sceVu0FVECTOR d;
    sceVu0FVECTOR param;
    int type;

    ccTransPosW2P(posP, star->p);
    ccTransPosW2P(tposP, m_cp);

    dirc = ccGetDirc(posP, tposP);
    dist = ccGetDist(posP, tposP);
    dist3D = ccGetDist3D(posP, tposP);
    tan = atan2f(posP[2] - tposP[2], dist);
    if (tan < -3.1415927f) {
        tan += 6.2831855f;
    }
    if (tan > 3.1415927f) {
        tan -= 6.2831855f;
    }

    if (dist3D > 25.0f) {
        ClearVector(offset);
        offset[0] = 25.0f * PC_DtScale();
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, dirc);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(posP, posP, offset);

        ccTransPosP2W(star->p, posP);

        if (star->dist3D <= 0.0f) {
            t = 0.0f;
        }
        else {
            t = dist3D / star->dist3D;
        }
        if (t < 0.0f) {
            t = 0.0f;
        }
        star->transparency = t;

        return;
    }
    star->status++;

    ClearVector(param);
    ClearVector(d);
    d[0] = ccRandF(3.1415927f);
    d[2] = ccRandF(3.1415927f);

    type = ccRand() & 7;
    param[0] = 0.5f;
    param[1] = 1.0f;
    param[3] = 40.0f;
    ccBossEffAutoSamonRingCreate(star->p, d, param, type + 190);

    star->transparency = 0.0f;

    m_eScale += 200.0f / m_tblNum;
}

void ccBossEffStarDustFlash::_Birst()
{
    if (PC_IsFixedTick() && m_actCount++ == 15) {
        scFadeDef->EntryFlash(15, 0x80E0FFFF);
        m_actProccess++;
    }

    ccEff* eff = &m_energy;
    eff->scaleX = eff->scaleY = m_eScale;
    eff->Draw(m_cp, 0);
}

void ccBossEffStarDustFlash::_CameraDown()
{
    float h;
    sceVu0FVECTOR centerPos;
    sceVu0FVECTOR centerPosP;
    sceVu0FVECTOR tposP;
    float centerDirc;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR camRot;
    float rot;
    float dt = PC_DtScale();
    h = m_camPos[2];
    h += m_camV * dt;
    if (h < 200.0f) {
        m_actProccess++;

        m_effRain = new ccBossEffLaserRain(m_targetPos);

        ClearVector(centerPos);

        ccTransPosW2P(centerPosP, centerPos);
        ccTransPosW2P(tposP, m_targetPos);
        centerDirc = ccGetDirc(tposP, centerPosP);

        ClearVector(offset);
        offset[0] = 2000.0f;
        offset[2] = 110.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, centerDirc);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(cp, tposP, offset);
        ccTransPosP2W(cp, cp);

        sceVu0CopyVector(vp, m_targetPos);
        vp[2] += 300.0f;

        cmn_bossCam->SetFreeCamPosView(cp, vp);

        return;
    }
    m_camPos[2] = h;

    m_camV += m_camA * dt;

    cmn_bossCam->SetFreeCamPosView(m_camPos, m_targetPos);

    rot = m_camRot;

    ClearVector(camRot);
    camRot[0] = rot;
    cameraSetRot(camRot, 3);

    if (PC_IsFixedTick()) { // (a quarter turn per tick: 4 fixed angles at 30 Hz)
        rot += 1.5707964f;
    }
    if (rot > 3.1415927f) {
        rot -= 6.2831855f;
    }
    m_camRot = rot;
}

void ccBossEffStarDustFlash::_Fall()
{
    sceVu0FVECTOR v;
    m_effRain->Draw();
    if (!m_effRain->m_bEnabled) {
        m_actProccess++;
    }

    v[0] = v[1] = v[2] = 50.0f;
    v[3] = 1.0f;
    cmn_bossCam->QuakeCam(v);
}

ccBossEffThunder3::ccBossEffThunder3(sceVu0FVECTOR* sp, sceVu0FVECTOR* ep, float scale, int life, int sync, int type)
{
    ccStream* ccsc;
    ccClumpChunk* cmp;
    ccClutChunk* clt;
    ccsc = ccStream::GetCCSAdrs("particle");

    const char* cltstr[2] = { "CLT_x012", "CLT_x012c1" };

    if (type < 0) {
        type = 0;
    }
    else if (type > 1) {
        type = 1;
    }
    cmp = static_cast<ccClumpChunk*>(ccsc->GetChunkAdrsF("CMP_x012", 0));
    clt = static_cast<ccClutChunk*>(ccsc->GetChunkAdrsF(cltstr[type], 0));

    m_spSync = 0;
    m_epSync = 0;
    sceVu0CopyVector(m_sp, *sp);
    sceVu0CopyVector(m_ep, *ep);
    switch (sync) {
    case 1:
        m_spSync = sp;
        break;
    case 2:

        m_epSync = ep;
        break;
    case 3:

        m_spSync = sp;
        m_epSync = ep;
        break;
    }

    m_thunder.Init(cmp);
    m_thunder.ChangeClut(clt, static_cast<ccClutChunk*>(0));
    m_transparency = 1.0f;
    m_anmIndex = 0;
    m_actProccess = 0;
    m_life = life;
    m_tblNum = 8;
    m_scale = scale;
    m_coTbl = new CONNECTION_T[m_tblNum];

    m_bEnabled = 1;
}

ccBossEffThunder3::~ccBossEffThunder3()
{
    delete[] m_coTbl;
}

void ccBossEffThunder3::Draw()
{
    CONNECTION_T* tbl;
    CONNECTION_T* co;
    int i;
    int m;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR o;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tposP;
    CONNECTION_T* nco;
    float tan;
    float dircZ;
    float dist;
    float dist3D;
    float scale;
    float transparency;
    ccClump* bow;
    float t;
    int fixed = PC_IsFixedTick(); // (the bolt's shape changes per tick, like ccBossEffThunder2)

    co = m_coTbl;
    transparency = m_transparency;
    bow = &m_thunder;
    sceVu0CopyVector(sp, m_sp);
    sceVu0CopyVector(ep, m_ep);
    if (m_spSync) {
        sceVu0CopyVector(sp, *m_spSync);
    }

    if (m_epSync) {
        sceVu0CopyVector(ep, *m_epSync);
    }

    m = m_tblNum;
    ccTransPosW2P(posP, sp);
    ccTransPosW2P(tposP, ep);
    dist3D = ccGetDist3D(posP, tposP);
    dist3D /= m;
    dircZ = ccGetDirc(posP, tposP);
    tan = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
    for (i = 0; fixed && i < m; co++, i++) {
        ClearVector(offset);
        offset[0] = i * dist3D;
        ClearVector(o);
        o[1] = ccRandF(200.0f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixX(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(o, mat, o);
        sceVu0AddVector(offset, offset, o);
        ccRandF(3.1415927f);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, dircZ);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(co->pos, sp, offset);
    }

    sceVu0CopyVector(m_coTbl[0].pos, sp);
    tbl = &m_coTbl[m_tblNum - 1];
    sceVu0CopyVector(tbl->pos, ep);
    co = m_coTbl;
    nco = co + 1;
    scale = m_scale;
    for (i = 0; i < m_anmIndex - 1; co++, nco++, i++) {
        ccTransPosW2P(posP, co->pos);
        ccTransPosW2P(tposP, nco->pos);
        dircZ = ccGetDirc(posP, tposP);
        dist = ccGetDist(posP, tposP);
        dist3D = ccGetDist3D(posP, tposP);
        tan = atan2f(co->pos[2] - nco->pos[2], dist);
        if (tan < -3.1415927f) {
            tan += 6.2831855f;
        }

        if (tan > 3.1415927f) {
            tan -= 6.2831855f;
        }

        sceVu0UnitMatrix(mat);
        mat[0][0] = scale;
        mat[1][1] = 0.0011111111f * dist3D;
        mat[2][2] = scale;
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, dircZ);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0TransMatrix(mat, mat, co->pos);
        SetFrameMatrix(bow, mat);
        bow->SetTransparency(transparency);
        bow->Draw();
    }

    if (m_anmIndex == m_tblNum) {
        if (m_life > 0) {
            if (fixed) {
                m_life--;
            }
            return;
        }

        t = m_transparency - 0.033333335f * PC_DtScale();
        if (t < 0.0f) {
            t = 0.0f;
            m_bEnabled = 0;
        }

        m_transparency = t;
        return;
    }

    if (fixed) {
        m_anmIndex++;
    }
}

ccBossEffEnergyGrow::ccBossEffEnergyGrow(sceVu0FVECTOR pos, float* gp, float* vp, float* rp, float* fp, int life, int type)
{
    int n;
    ENERGY_T* tbl;
    ccStream* ccscPtcl;
    ccEffChunk* eff;
    ccClutChunk* clt = nullptr;
    const char* cltStr;
    n = gp[2];
    tbl = new ENERGY_T[n];
    memset(tbl, 0, sizeof(ENERGY_T) * n);

    m_tblNum = n;
    m_energyTbl = tbl;

    sceVu0CopyVector(m_pos, pos);
    m_genV = gp[0];
    m_genA = gp[1];
    m_genRnd = gp[3];

    m_movV = vp[0];
    m_movA = vp[1];
    m_movMax = vp[2];
    m_movRnd = vp[3];

    m_radius = rp[0];
    m_radV = rp[1];
    m_radMax = rp[2];
    m_radRnd = rp[3];

    m_fadeIn = fp[0];
    m_noFade = fp[1];
    m_fadeOut = fp[2];
    m_fadeRnd = fp[3];

    m_life = life;

    ccscPtcl = ccStream::GetCCSAdrs("particle");
    eff = (ccEffChunk*)ccscPtcl->GetChunkAdrsF("EFF_x005", 0);

    cltStr = 0;

    if (type >= 134 && type < 141) {
        const char* c[7] = { "CLT_x005", "CLT_x005c1", "CLT_x005c2", "CLT_x005c3", "CLT_x005c4", "CLT_x005c5", "CLT_x005c6" };

        type -= 134;

        cltStr = c[type];
    }
    if (cltStr) {
        clt = (ccClutChunk*)ccscPtcl->GetChunkAdrsF(cltStr, 0);
    }
    m_energy.Init(eff, 1); // Retail bug: clt is unset for other types
    m_energy.tex.clutChunk = clt;
    m_energy.scaleX = m_energy.scaleY = 5.0f;

    _Entry(1);

    m_bEnabled = 1;
}

ccBossEffEnergyGrow::~ccBossEffEnergyGrow()
{
    delete[] m_energyTbl;
}

void ccBossEffEnergyGrow::Draw()
{
    int i;
    ENERGY_T* tbl;
    ccEff* eff;
    float t;
    int allend;
    float movA;
    float movMax;
    float movV;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();

    eff = &m_energy;
    allend = 1;
    movA = m_movA;
    movMax = m_movMax;
    movV = m_movV;
    tbl = m_energyTbl;
    for (i = 0; i < m_tblNum; tbl++, i++) {
        if (tbl->status) {
            allend = 0;
            eff->transparency = tbl->transparency;
            eff->Draw(tbl->pos, tbl->anmIndex);
            tbl->pos[2] += tbl->velocity * dt;
            tbl->velocity += movA * dt;
            if (movV < movMax && tbl->velocity > movMax) {
                tbl->velocity = movMax;
            }
        }

        switch (tbl->status) {
        case 1:
            t = tbl->transparency;
            t += dt / tbl->fadeIn;
            if (t > 1.0f) {
                t = 1.0f;
                tbl->status++;
            }

            tbl->transparency = t;
            break;
        case 2:
            t = tbl->noFade;
            t -= dt;
            if (t < 0.0f) {
                t = 0.0f;
                tbl->status++;
            }

            tbl->noFade = t;
            break;
        case 3:
            t = tbl->transparency;
            t -= dt / tbl->fadeOut;
            if (t < 0.0f) {
                t = 0.0f;
                tbl->status = 0;
            }

            tbl->transparency = t;
            break;
        }
    }

    // (spawns, the spawn rate and the spawn radius change per tick)
    if (fixed) {
        if (m_life) {
            _Entry(m_genV);
        }

        if (m_genA) {
            m_genV += m_genA;
        }

        if (m_genRnd) {
            m_genV = m_genV * ccRandF(1.0f, m_genRnd);
        }

        if (m_genV < 0) {
            m_genV = -m_genV;
        }

        if (m_radius < m_radMax) {
            m_radius += m_radV;
        }

        if (m_life > 0) {
            m_life--;
        }
    }

    if (m_life <= 0 && allend) {
        m_bEnabled = 0;
    }
}

void ccBossEffEnergyGrow::_Entry(int n)
{
    int i;
    int k;
    int index;
    int tblNum;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    float radius;
    float velocity;
    float movRnd;
    ENERGY_T* tbl;
    float radRnd;
    float rnd;
    int fadeIn;
    int fadeOut;
    int noFade;
    float fadeRnd;
    index = 0;
    tblNum = m_tblNum;

    radius = m_radius;
    velocity = m_movV;
    movRnd = m_movRnd;
    tbl = m_energyTbl;
    radRnd = m_radRnd;

    fadeIn = m_fadeIn;
    fadeOut = m_fadeOut;
    noFade = m_noFade;
    fadeRnd = m_fadeRnd;

    sceVu0CopyVector(pos, m_pos);

    for (i = 0; i < n; i++) {
        for (k = index; k < tblNum; k++) {
            if (tbl->status == 0) {
                rnd = radRnd + fabs(ccRandF(1.0f - radRnd));

                ClearVector(offset);
                offset[0] = radius * rnd;
                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
                sceVu0ApplyMatrix(offset, mat, offset);

                sceVu0AddVector(tbl->pos, pos, offset);

                rnd = 1.0f;
                if (movRnd) {
                    if (movRnd == 1.0f) {
                        rnd = fabs(ccRandF(1.0f));
                    }
                    else {
                        rnd = movRnd + fabs(ccRandF(1.0f - movRnd));
                    }
                }
                tbl->velocity = velocity * rnd;

                rnd = 1.0f;
                if (fadeRnd) {
                    if (fadeRnd == 1.0f) {
                        rnd = fabs(ccRandF(1.0f));
                    }
                    else {
                        rnd = fadeRnd + fabs(ccRandF(1.0f - fadeRnd));
                    }
                }
                tbl->fadeIn = fadeIn * rnd;
                tbl->noFade = noFade * rnd;
                tbl->fadeOut = fadeOut * rnd;

                tbl->status = 1;
                tbl->transparency = 1.0f;

                index++;
                tbl++;

                break;
            }
            index++;
            tbl++;
        }
    }
}

ccBossEffFlush::ccBossEffFlush(float* pos, float ss, float es)
{
    ccStream* ccsc;

    ccsc = ccStream::GetCCSAdrs("particle");
    m_corona = new ccEff(ccsc, "EFF_x000", 1);
    m_corona->tex.clutChunk = static_cast<ccClutChunk*>(ccsc->GetChunkAdrsF("CLT_x000c5", 0));
    sceVu0CopyVector(m_pos, pos);
    m_ss = ss;
    m_es = es;
    m_scale = ss;
    m_bEnabled = 1;
}

ccBossEffFlush::~ccBossEffFlush()
{
    delete m_corona;
    m_corona = 0;
}

void ccBossEffFlush::Draw()
{
    ccEff* eff = m_corona;

    eff->scaleX = eff->scaleY = m_scale;
    eff->SetRenderState(CCRS_ZENABLE, 0);
    eff->color = 0x80E0FFFF;
    eff->Draw(m_pos, 0);

    m_scale += ((m_es - m_ss) / 10.0f) * PC_DtScale();
    if (m_scale < m_es) {
        m_scale = m_ss;
        m_bEnabled = 0;
    }
}

ccBossEffRefrectionLaser::ccBossEffRefrectionLaser(float* sp, float* ep, ccChar** refChar, int tpNum, ccBossEffRefrectionLaserCB func)
{
    m_refNum = tpNum + 2;
    m_refIndex = 1;
    m_spd = 200.0f;
    m_func = func;

    m_refCharTbl = new ccChar*[tpNum];
    memcpy(m_refCharTbl, refChar, tpNum * sizeof(ccChar*));

    m_refPoints = new float[tpNum + 2][4];
    for (int i = 1; i < tpNum + 1; i++) {
        sceVu0CopyVector(m_refPoints[i], m_refCharTbl[i - 1]->pos);
    }
    sceVu0CopyVector(m_refPoints[0], sp);
    sceVu0CopyVector(m_refPoints[tpNum + 1], ep);

    CONNECTION_T* co = m_connection;
    float t = 1.0f;
    for (int i = 0; i < 16; i++) {
        sceVu0CopyVector(co->pos, sp);
        co->transparency = t;
        t -= 0.0625f;
        if (t < 0.0f) {
            t = 0.0f;
        }
        co->status = 0;
        co++;
    }

    ccStream* ccscEff = ccStream::GetCCSAdrs("xeffect");
    m_laserBlue = new ccObj(ccscEff, "OBJ_ex31les1");
    SetObjBlendType(m_laserBlue, 1);
    m_laserWhite = new ccObj(ccscEff, "OBJ_ex31les0");

    m_anmHead = new ccAnm;
    m_anmHead->SetAnm(ccscEff, "ANM_ex31les3", 0);
    m_anmHead->SetBlendType(1);

    m_cmpHead = new ccClump(ccscEff, "CMP_ex31les3");

    m_quakeCount = 0;

    m_bEnabled = 1;
}

ccBossEffRefrectionLaser::~ccBossEffRefrectionLaser()
{
    delete[] m_refCharTbl;
    delete[] m_refPoints;
    delete m_laserBlue;
    delete m_laserWhite;
    delete m_anmHead;
    delete m_cmpHead;
}

void ccBossEffRefrectionLaser::Draw()
{
    CONNECTION_T* co;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR npP;
    sceVu0FMATRIX mat;
    float s;
    ccObj* laserBlue;
    ccObj* laserWhite;
    sceVu0FMATRIX matAnm;
    sceVu0FMATRIX matObj;

    co = m_connection;
    laserBlue = m_laserBlue;
    laserWhite = m_laserWhite;
    if (co->status == 0) {
        ccTransPosW2P(spP, co->pos);
        ccTransPosW2P(npP, (co + 1)->pos);
        sceVu0UnitMatrix(mat);
        sceVu0UnitMatrix(matObj);
        sceVu0UnitMatrix(matAnm);
        sceVu0RotMatrixX(mat, mat, atan2f(spP[2] - npP[2], ccGetDist(spP, npP)));
        sceVu0RotMatrixZ(mat, mat, ccGetDirc(spP, npP));
        sceVu0TransMatrix(mat, mat, co->pos);
        sceVu0RotMatrixX(matAnm, matAnm, 1.5707964f);
        sceVu0MulMatrix(matAnm, mat, matAnm);
        m_anmHead->AnimateForward();
        SetFrameMatrix(m_anmHead, matAnm);
        m_anmHead->Draw();
        matObj[1][1] = 2.0f;
        matObj[0][0] = 2.0f;
        matObj[2][2] = 3.0f;
        sceVu0RotMatrixX(matObj, matObj, -1.5707964f);
        sceVu0MulMatrix(matObj, mat, matObj);
        SetFrameMatrix(m_cmpHead, matObj);
        m_cmpHead->Draw();
    }

    for (int i = 0; i < 15; co++, i++) {
        if ((co + 1)->status == 0) {
            ccTransPosW2P(spP, co->pos);
            ccTransPosW2P(npP, (co + 1)->pos);
            s = ccGetDist3D(spP, npP) / 2000.0f;
            sceVu0UnitMatrix(mat);
            mat[2][2] = s;
            sceVu0RotMatrixX(mat, mat, -1.5707964f);
            sceVu0RotMatrixX(mat, mat, atan2f(spP[2] - npP[2], ccGetDist(spP, npP)));
            sceVu0RotMatrixZ(mat, mat, ccGetDirc(spP, npP));
            sceVu0TransMatrix(mat, mat, co->pos);
            SetFrameMatrix(laserWhite, mat);
            laserWhite->SetTransparency(co->transparency);
            laserWhite->Draw(1.0f);
            ccDrawEnv::active->SetFogBlend(50.0f, 0xFF0000);
            SetFrameMatrix(laserBlue, mat);
            laserBlue->SetTransparency(co->transparency);
            laserBlue->Draw(1.0f);
            ccDrawEnv::active->ResetFogBlend();
        }
    }

    co = m_connection;
    if (m_refIndex == m_refNum - 1) {
        int allStop = 1;

        ccTransPosW2P(npP, m_refPoints[m_refIndex]);
        for (int i = 0; i < 16; co++, i++) {
            if (co->status == 0) {
                ccTransPosW2P(spP, co->pos);
                if (ccGetDist3D(spP, npP) <= m_spd) {
                    co->status = 1;
                    if (i == 0) {
                        sceVu0FVECTOR spd;
                        sceVu0FVECTOR offset;
                        sceVu0FVECTOR pos;
                        sceVu0FMATRIX mat;

                        ClearVector(offset);
                        offset[0] = ccRandF(100.0f);
                        sceVu0UnitMatrix(mat);
                        sceVu0RotMatrixY(mat, mat, ccRandF(3.1415927f));
                        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
                        sceVu0ApplyMatrix(offset, mat, offset);
                        ccTransPosW2P(pos, co->pos);
                        sceVu0AddVector(pos, pos, offset);
                        ccTransPosP2W(pos, pos);
                        ClearVector(spd);
                        effExplode3(pos, spd, 1.5f, -1);
                        ccSeOn(0x23);
                        // The hit shakes the camera for half a second
                        m_quakeCount = 30;
                    }
                }
                else {
                    allStop = 0;
                }
            }
        }

        if (allStop) {
            OffEnabled();
        }
    }
    else if (co->status == 0) {
        ccTransPosW2P(spP, co->pos);
        ccTransPosW2P(npP, m_refPoints[m_refIndex]);
        if (ccGetDist3D(spP, npP) <= m_spd) {
            sceVu0CopyVector(co->pos, m_refPoints[m_refIndex]);
            if (m_func) {
                m_func(m_refCharTbl[m_refIndex - 1]);
            }

            m_refIndex++;
        }
    }

    // The trail keeps the head's position per tick; the head itself moves every frame.
    if (PC_IsFixedTick()) {
        co = &m_connection[15];
        for (int i = 15; i > 0; co--, i--) {
            sceVu0CopyVector(co->pos, (co - 1)->pos);
        }
    }

    {
        co = m_connection;
        sceVu0FVECTOR* points = m_refPoints;
        sceVu0FVECTOR velocity;
        float dt = PC_DtScale();

        GetVelocityToward(velocity, co->pos, points[m_refIndex], m_spd);
        if (co->status == 0) {
            ccTransPosW2P(spP, co->pos);
            for (int i = 0; i < 3; i++) {
                spP[i] += velocity[i] * dt;
            }
            ccTransPosP2W(co->pos, spP);
        }
    }

    if (m_quakeCount > 0 && PC_IsFixedTick()) {
        sceVu0FVECTOR v;

        m_quakeCount--;
        v[0] = v[1] = 80.0f;
        v[2] = 100.0f;
        v[3] = 1.0f;
        if (cmn_bossCam) {
            cmn_bossCam->QuakeCam(v);
        }
    }
}

void ccBossEffRefrectionLaser::OffEnabled()
{
    m_bEnabled = 0;
}

ccBossEffWave::ccBossEffWave(float* pos, ccBossEffWaveCB func)
{
    ccStream* ccsc;

    ccsc = ccStream::GetCCSAdrs("xeffect");
    m_anmWave = new ccAnm;
    m_anmWave->SetAnm(ccsc, "ANM_xx11wave", 0);
    m_anmWave->frameSpd = 512;
    sceVu0CopyVector(m_pos, pos);
    m_func = func;
    pcFuncFrame = 0;
    m_bEnabled = 1;
}

ccBossEffWave::~ccBossEffWave()
{
    delete m_anmWave;
}

void ccBossEffWave::Draw()
{
    int anmEnd = m_anmWave->AnimateForward();
    m_anmWave->SetTransMatrix(m_pos);
    m_anmWave->Draw();

    if (anmEnd) {
        m_bEnabled = 0;
    }
    if (PC_DynamicTimestepActive()) {
        // The callback tests frameNow for one frame (the hit): call it once per frame passed.
        unsigned int now = m_anmWave->frameNow;
        unsigned int to = (anmEnd && now <= pcFuncFrame) ? m_anmWave->GetAnmFrameMax() - 1 : now;
        for (unsigned int f = pcFuncFrame + 1; f <= to; f++) {
            m_anmWave->frameNow = f;
            m_func(m_anmWave, m_pos);
        }
        m_anmWave->frameNow = now;
        pcFuncFrame = to;
        return;
    }

    m_func(m_anmWave, m_pos);
}

ccBossEffEnergySpark::ccBossEffEnergySpark(float* pos)
{
    ccStream* ccsc;
    ccClutChunk* clut;
    ccClutChunk* clutOld;
    SPARK_T* tbl;
    int i;
    sceVu0CopyVector(m_pos, pos);

    tbl = m_sparkTbl;
    for (i = 0; i < 128; i++) {
        tbl->transparency = 0.0f;
        tbl->frame = 0;
        tbl++;
    }

    ccsc = ccStream::GetCCSAdrs("particle");
    clutOld = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_x011", 0);
    clut = (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_x011c2", 0);

    m_eff = new ccEff(ccsc, "EFF_x011", 1);
    m_eff->ChangeClut(clut, clutOld);
    m_eff->prim = m_eff->prim & ~0x20ULL;

    m_actCount = 0;
    m_bEnabled = 1;
}

ccBossEffEnergySpark::~ccBossEffEnergySpark()
{
    delete m_eff;
}

void ccBossEffEnergySpark::Draw()
{
    SPARK_T* tbl;
    ccEff* eff;
    int i;
    float t;
    int cnt;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    cnt = m_actCount;
    if (fixed) {
        m_actCount++;
    }
    tbl = m_sparkTbl;

    if (fixed && (cnt & 3) == 3) {
        Entry(10);
    }

    eff = m_eff;
    for (i = 0; i < 128; i++) {
        if (tbl->transparency > 0.0f) {
            eff->rotate = tbl->rotate;
            eff->scaleX = eff->scaleY = 10.0f;
            eff->transparency = tbl->transparency;
            eff->Draw(tbl->pos, tbl->frame);
            if (fixed && ++tbl->frame == eff->GetPatNum()) {
                tbl->frame = 0;
            }

            t = tbl->transparency;
            t -= 0.033333335f * dt;
            if (t < 0.0f) {
                t = 0.0f;
            }
            tbl->transparency = t;
        }

        tbl++;
    }
}

// Starts up to n + 1 resting sparks on the sphere
void ccBossEffEnergySpark::Entry(int n)
{
    SPARK_T* tbl;
    int i;
    tbl = m_sparkTbl;

    for (i = 0; i < 128; i++) {
        if (tbl->transparency == 0.0f) {
            sceVu0FMATRIX mat;
            sceVu0FVECTOR offset;

            tbl->transparency = 1.0f;
            ClearVector(tbl->rot);
            tbl->rot[0] = ccRandF(3.1415927f);
            tbl->rot[2] = ccRandF(3.1415927f);

            ClearVector(offset);
            offset[0] = m_radius;
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrix(mat, mat, tbl->rot);
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(tbl->pos, m_pos, offset);

            tbl->frame = 0;
            tbl->rotate = ccRandF(3.1415927f);
            if (n-- == 0) {
                return;
            }
        }

        tbl++;
    }
}

ccBossEffEnergyGrow2::ccBossEffEnergyGrow2(float* pos)
{
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    sceVu0CopyVector(m_pos, pos);
    ClearVector(m_dirc);
    m_scale = 100.0f;
    m_transparency = 0.0f;
    m_actProccess = 0;
    m_actCount = 0;

    gen = &g_energyChargeGenerator[4];
    ff = g_energyChargeForceField;
    gp = new ccParticleGenerator(gen, &ff[5], &ff[7], 0, 0);
    gp->pTexMod = 108;
    sceVu0CopyVector(gp->pos, m_pos);
    startParticleGenerator(gp);

    // A second charge and the sparks replace the photon and shock wave
    gen = g_energyGrow2Gen;
    ff = g_energyGrow2FF;
    m_gp = 0;
    m_gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
    if (m_gp) {
        sceVu0CopyVector(m_gp->pos, pos);
        startParticleGenerator(m_gp);
    }

    m_spark = new ccBossEffEnergySpark(pos);
    m_spark->SetRadius(0.0f);
    m_sparkRadius = 0.0f;

    m_bEnabled = 1;
}

ccBossEffEnergyGrow2::~ccBossEffEnergyGrow2()
{
    delete m_spark;
    if (ccCheckParticleGenerator(m_gp)) {
        m_gp->ParticleKill();
    }
}

void ccBossEffEnergyGrow2::Draw()
{
    int cnt;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    cnt = m_actCount;
    if (fixed) {
        m_actCount++;
    }

    if (m_sparkRadius > 0.0f) {
        m_spark->SetRadius(m_sparkRadius);
        m_spark->Draw();
    }

    switch (m_actProccess) {
    case 0:
        m_sparkRadius += 3.3333333f * dt;
        if (fixed && cnt >= 150) {
            m_sparkRadius = 400.0f;
            m_actCount = 0;
            m_actProccess++;
        }
        break;
    case 1:
        m_sparkRadius -= 33.333332f * dt;
        if (m_sparkRadius <= 0.0f) {
            m_sparkRadius = 0.0f;
            m_spark->m_bEnabled = 0;
            m_actCount = 0;
            m_actProccess++;
        }
        break;
    }
}

ccBossEffDrain::ccBossEffDrain(float* pos)
{
    sceVu0CopyVector(m_pos, pos);
    m_time = 0.0f;
    m_gp = 0;
    m_proccess = 1;
    m_count = 0;
    m_bEnabled = 1;
}

void ccBossEffDrain::Draw()
{
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    gen = g_rootDrainGen;
    ff = g_rootDrainFF;
    int fixed = PC_IsFixedTick();

    switch (m_proccess) {
    case 1: {
        ccParticleGenerator* gp;
        m_proccess++;

        gp = new ccParticleGenerator(gen, ff, ff + 1, 0, 0);
        m_pos[2] += 50.0f;
        gp->distSW = 0;
        sceVu0CopyVector(gp->pos, m_pos);

        startParticleGenerator(gp);

        break;
    }
    case 2:

        if (fixed && m_count++ == 35) {
            ccParticleGenerator* gp;
            m_proccess++;

            gp = new ccParticleGenerator(gen + 1, ff + 6, 0, 0, 0);

            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, m_pos);

            startParticleGenerator(gp);
            m_count = 0;

            break;
        }
        break;
    case 3:
        if (fixed && m_count++ == 60) {
            ccParticleGenerator* gp;
            m_proccess++;

            gp = new ccParticleGenerator(gen + 1, ff + 3, ff + 2, 0, 0);

            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, m_pos);

            startParticleGenerator(gp);
            m_count = 0;

            break;
        }
        break;
    case 4:
        if (fixed && m_count++ == 20) {
            ccParticleGenerator* gp;
            m_proccess++;

            gp = new ccParticleGenerator(gen + 2, ff + 4, ff + 2, ff + 5, 0);

            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, m_pos);

            startParticleGenerator(gp);
            m_gp = gp;

            break;
        }
        break;
    case 5:
        if (!ccCheckParticleGenerator(m_gp)) {
            m_gp = 0;
            m_bEnabled = 0;
        }
        break;
    }
}

ccBossEffTeraLaser::ccBossEffTeraLaser(float* pos, float* dirc, float* scale, float* tpos, ccBossEffTeraLaserCB funcCB)
{
    ccStream* ccsc;
    ccStream* ccscEff;
    sceVu0FVECTOR gp;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR cpP;
    sceVu0FVECTOR bpP;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR gpP;
    float rot;
    ccsc = ccStream::GetCCSAdrs("x81");
    m_cmpLaser = new ccClump(ccsc, "CMP_ex8efc3");

    // The reflection laser's head rides the beam
    ccscEff = ccStream::GetCCSAdrs("xeffect");
    m_anmHead = new ccAnm;
    m_anmHead->SetAnm(ccscEff, "ANM_ex31les3", 0);
    m_anmHead->SetBlendType(1);
    m_cmpHead = new ccClump(ccscEff, "CMP_ex31les3");

    sceVu0CopyVector(m_pos, pos);
    sceVu0CopyVector(m_targetPos, tpos);
    sceVu0CopyVector(m_dirc, dirc);
    sceVu0CopyVector(m_scale, scale);

    // the energy gathers in front of the muzzle
    rot = dirc[2];
    ClearVector(offset);
    offset[0] = 200.0f;
    offset[2] = 0.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, rot);
    sceVu0ApplyMatrix(offset, mat, offset);
    ccTransPosW2P(gpP, pos);
    sceVu0AddVector(gp, gpP, offset);
    ccTransPosP2W(gp, gp);
    m_energyGrow = new ccBossEffEnergyGrow2(gp);

    m_laserBlend = 0.0f;

    cameraGetPos(m_camPos, camID);
    cameraGetView(m_camView, camID);

    ccTransPosW2P(posP, m_pos);
    ccTransPosW2P(cpP, m_camPos);
    sceVu0CopyVector(bpP, posP);
    bpP[1] = cpP[1];
    ccTransPosP2W(m_rotBasePos, bpP);
    m_radius = fabs(bpP[1] - posP[1]);

    m_rot = 0.0f;
    m_actCount = 0;
    m_actProccess = 0;

    m_funcCB = funcCB;

    m_gp = 0;
    m_bEnabled = 1;
}

ccBossEffTeraLaser::~ccBossEffTeraLaser()
{
    delete m_cmpLaser;
    delete m_energyGrow;
    delete m_anmHead;
    delete m_cmpHead;
}

void ccBossEffTeraLaser::Draw()
{
    ccClump* cmpLaser;
    sceVu0FMATRIX mat;
    int count;
    sceVu0FVECTOR tpP;
    sceVu0FVECTOR cpP;
    cmpLaser = m_cmpLaser;

    ccTransPosW2P(tpP, m_targetPos);
    sceVu0CopyVector(cpP, cmn_bossCam->CamPos);
    ccTransPosW2P(cpP, cpP);

    // The energy keeps growing until it ends itself
    if (m_energyGrow->m_bEnabled) {
        m_energyGrow->Draw();
    }

    // The timeline steps once per tick; the laser is drawn every frame
    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        count = m_actCount++;

        switch (m_actProccess) {
        case 0:
            if (count >= 170) {
                sceVu0FVECTOR cp;
                sceVu0FVECTOR vp;
                sceVu0FVECTOR posP;

                ccTransPosW2P(posP, m_pos);

                sceVu0CopyVector(&cp[0], posP);
                cp[0] += 200.0f;
                cp[1] -= 2400.0f;
                cp[2] += 30.0f;
                ccTransPosP2W(cp, cp);

                sceVu0CopyVector(vp, posP);
                vp[0] += 70.0f;
                vp[1] -= 2000.0f;
                ccTransPosP2W(vp, vp);

                scFadeDef->EntryFlash(15, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);

                m_actCount = 0;
                ++m_actProccess;
            }
            break;
        case 1:
            // The beam falls on the target from above
            if (count == 30) {
                sceVu0FVECTOR posP;
                sceVu0FVECTOR cp;
                sceVu0FVECTOR vp;

                ccTransPosW2P(posP, m_targetPos);
                ClearVector(cp);
                ClearVector(vp);
                sceVu0CopyVector(cp, posP);
                sceVu0CopyVector(vp, posP);
                cp[1] += 3400.0f;
                cp[2] += 1300.0f;
                vp[1] += 2800.0f;
                vp[2] += 1150.0f;
                ccTransPosP2W(cp, cp);
                ccTransPosP2W(vp, vp);
                cmn_bossCam->SetFreeCamPosView(cp, vp);
            }
            else if (count > 30) {
                if (count == 31) {
                    m_dirc[0] = -1.5707964f;
                    sceVu0CopyVector(m_pos, m_targetPos);
                    m_pos[2] = 3000.0f;

                    m_gp = new ccParticleGenerator(g_teraLaserGen, g_teraLaserFF, 0, 0, 0);
                    if (m_gp) {
                        m_gp->SyncPos(m_pos);
                        startParticleGenerator(m_gp);
                    }
                }

                m_pos[2] -= 200.0f;
                if (m_pos[2] <= m_targetPos[2]) {
                    m_pos[2] = m_targetPos[2];
                    m_actCount = 0;
                    m_actProccess++;
                }
            }

            break;
        case 2:
            if (count <= 40) {
                sceVu0FVECTOR v;

                v[0] = v[1] = 50.0f;
                v[2] = 60.0f;
                v[3] = 1.0f;
                cmn_bossCam->QuakeCam(v);
            }

            if (count == 5) {
                sceVu0FVECTOR d;
                sceVu0FVECTOR param;
                ccEffectElement* eff;
                ClearVector(d);
                param[0] = 0.0f;
                param[1] = 6.6666665f;
                param[2] = 1000.0f;
                param[3] = 1.0f;
                ccBossEffAutoSamonRingCreate(m_targetPos, d, param, 195);

                eff = effExplode3(m_targetPos, d, 0.0f, 0);
                if (eff) {
                    eff->SetScaleAnm(0.0f, 4.0f, 15.0f);
                }
            }
            else if (count == 25) {
                ccEffectElement* eff;
                sceVu0FVECTOR v;
                sceVu0FVECTOR p;
                float d;
                int i;
                if (m_funcCB) {
                    m_funcCB(m_targetPos);
                }

                d = 0.0f;
                for (i = 0; i < 3; ++i) {
                    d += 2.0943952f;
                    if (d > 3.1415927f) {
                        d -= 6.2831855f;
                    }
                    ClearVector(v);

                    ccTransPosW2P(p, m_targetPos);

                    p[0] += 500.0f * sinf(d);
                    p[1] += 500.0f * cosf(d);
                    ccTransPosP2W(p, p);

                    eff = effExplode3(p, v, 1.0f, 0);
                    eff->SetScaleAnm(4.0f, 10.0f, 15.0 * fabs(ccRandF(5.0f)));
                }
            }
            else if (count >= 40) {
                if (count == 55) {
                    ccEffectElement* eff;
                    sceVu0FVECTOR v;
                    ccBossEffExplode2Create(m_targetPos);

                    ClearVector(v);
                    eff = effExplode3(m_targetPos, v, 1.0f, 0);
                    eff->SetScaleAnm(4.0f, 10.0f, 15.0f);
                }
                m_scale[0] -= 0.083333336f;
                if (m_scale[0] < 0.0f) {
                    m_scale[0] = 0.0f;
                    m_actCount = 0;
                    m_actProccess++;
                }
                m_scale[1] = m_scale[0];
            }

            {
                sceVu0FVECTOR posP;

                ccTransPosW2P(posP, m_targetPos);
                posP[2] += 2000.0f * m_scale[2];
            }

            break;
        case 3:

            if (count == 60) {
                m_bEnabled = 0;
            }
            break;
        }
    }
    if (m_actProccess) {
        sceVu0UnitMatrix(mat);
        mat[0][0] = m_scale[0];
        mat[1][1] = m_scale[1];
        mat[2][2] = m_scale[2];
        sceVu0RotMatrixX(mat, mat, -1.5707964f);
        sceVu0RotMatrixX(mat, mat, m_dirc[0]);
        sceVu0RotMatrixY(mat, mat, m_dirc[1]);
        sceVu0RotMatrixZ(mat, mat, m_dirc[2]);
        sceVu0CopyVector(mat[3], m_pos);

        SetFrameMatrix(cmpLaser, mat);
        cmpLaser->Draw();
    }
}

ccBossEffLaserRain2::ccBossEffLaserRain2(float* tpos, float range, sceVu0FVECTOR* posTbl, int posTblNum)
{
    ccStream* ccscEff;
    int i;
    ccscEff = ccStream::GetCCSAdrs("xeffect");
    m_laserBlue = new ccObj(ccscEff, "OBJ_ex31les1");
    SetObjBlendType(m_laserBlue, 1);
    m_laserWhite = new ccObj(ccscEff, "OBJ_ex31les0");

    m_anmHead = new ccAnm;
    m_anmHead->SetAnm(ccscEff, "ANM_ex31les3", 0);
    m_anmHead->SetBlendType(1);

    m_cmpHead = new ccClump(ccscEff, "CMP_ex31les3");

    sceVu0CopyVector(m_targetPos, tpos);

    m_range = range;

    m_laserNum = posTblNum;

    m_laserTbl = new LASER_T[m_laserNum];
    for (i = 0; i < m_laserNum; i++) {
        sceVu0CopyVector(m_laserTbl[i].sp, posTbl[i]);

        _Init(&m_laserTbl[i]);

        m_laserTbl[i].status = 3;
    }

    _Entry(4);

    m_actCount = 0;

    m_bEnabled = 1;
}

ccBossEffLaserRain2::~ccBossEffLaserRain2()
{
    delete m_laserBlue;
    delete m_laserWhite;
    delete m_anmHead;
    delete m_cmpHead;

    if (m_laserNum > 1) {
        delete[] m_laserTbl;
    }
    else {
        delete m_laserTbl;
    }
}

void ccBossEffLaserRain2::Draw()
{
    LASER_T* tbl;
    CONNECTION_T* co;
    sceVu0FMATRIX mat;
    ccObj* laserWhite;
    ccObj* laserBlue;
    ccAnm* anmHead;
    ccClump* cmpHead;
    int coAllHit;
    int count;
    int laserNum;
    int i;
    int k;
    sceVu0FVECTOR cpP;
    sceVu0FVECTOR npP;
    float rotY;
    float rotZ;

    anmHead = m_anmHead;
    cmpHead = m_cmpHead;
    coAllHit = 1;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    count = m_actCount;
    if (fixed) {
        m_actCount++;
    }
    laserNum = m_laserNum;
    laserWhite = m_laserWhite;
    laserBlue = m_laserBlue;
    tbl = m_laserTbl;
    for (i = 0; i < laserNum; tbl++, i++) {
        if (tbl->status < 2) {
            coAllHit = 1;
            co = tbl->co;
            for (k = 0; k < 15; co++, k++) {
                if (co->coStatus != 1 && (co + 1)->coStatus != 1) {
                    if (co->coStatus != 1) {
                        sceVu0CopyMatrix(mat, tbl->coMat);
                    }
                    else {
                        ccTransPosW2P(cpP, co->pos);
                        ccTransPosW2P(npP, (co + 1)->pos);
                        rotY = atan2f(cpP[2] - npP[2], ccGetDist(cpP, npP));
                        rotZ = ccGetDirc(cpP, npP);
                        sceVu0UnitMatrix(mat);
                        mat[2][2] = ccGetDist3D(cpP, npP) / 2000.0f;
                        sceVu0RotMatrixX(mat, mat, -1.5707964f);
                        sceVu0RotMatrixX(mat, mat, rotY);
                        sceVu0RotMatrixZ(mat, mat, rotZ);
                    }

                    co->pos[0] += tbl->velocity[0] * dt;
                    co->pos[1] += tbl->velocity[1] * dt;
                    co->pos[2] += tbl->velocity[2] * dt;
                    if (co->pos[2] <= 0.0f) {
                        co->coStatus = 1;
                        co->pos[2] = 0.0f;
                        tbl->status = 1;
                        if (k == 0 && !(i & 3)) {
                            _LaserHit(tbl);
                        }
                    }
                    else {
                        coAllHit = 0;
                    }

                    sceVu0TransMatrix(mat, mat, co->pos);
                    SetFrameMatrix(laserWhite, mat);
                    laserWhite->SetTransparency(co->transparency);
                    laserWhite->Draw(1.0f);
                    ccDrawEnv::active->SetFogBlend(50.0f, 0xFF0000);
                    SetFrameMatrix(laserBlue, mat);
                    laserBlue->SetTransparency(co->transparency);
                    laserBlue->Draw(1.0f);
                    ccDrawEnv::active->ResetFogBlend();
                }
            }

            if (tbl->status != 1) {
                sceVu0UnitMatrix(mat);
                sceVu0TransMatrix(mat, mat, tbl->co[0].pos);
                sceVu0MulMatrix(mat, mat, tbl->headMat);
                anmHead->AnimateForward();
                SetFrameMatrix(anmHead, mat);
                anmHead->Draw();
                sceVu0UnitMatrix(mat);
                sceVu0TransMatrix(mat, mat, tbl->co[0].pos);
                sceVu0MulMatrix(mat, mat, tbl->headMat2);
                SetFrameMatrix(cmpHead, mat);
                cmpHead->Draw();
            }

            if (coAllHit) {
                tbl->status = 3;
            }
            else {
            }
        }
    }

    if (fixed && !(count & 3)) {
        _Entry(8);
    }
}

void ccBossEffLaserRain2::_LaserHit(LASER_T* p)
{
    ccEffectElement* eff;
    sceVu0FVECTOR v;
    sceVu0FVECTOR r;
    ClearVector(v);

    eff = effExplode3(p->ep, v, 1.0f, -1);
    eff->SetScaleAnm(1.0f, 4.0f, 15.0f);

    if (m_actCount < 60) {
        ClearVector(r);
        r[1] = DEG2RAD(-0x4000);
        r[2] = ccRandF(3.1415927f);
        effRadiateSomething2(p->ep, r, 45.0f, 4, 4);
    }
}

void ccBossEffLaserRain2::_Init(LASER_T* p)
{
    sceVu0FVECTOR offset;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR laserLen;
    float dirc;
    float radius;
    float spd;
    sceVu0FMATRIX mat;
    float len;
    float rotY;
    float rotZ;
    CONNECTION_T* co;
    int k;

    sceVu0CopyVector(tpos, m_targetPos);
    ClearVector(offset);
    if (m_range == 0.0f) {
        ClearVector(offset);
    }
    else {
        radius = ccRandF(m_range);
        dirc = ccRandF(3.1415927f);
        offset[0] = radius * cosf(dirc);
        offset[1] = radius * sinf(dirc);
        offset[2] = 0.0f;
    }

    sceVu0AddVector(p->ep, tpos, offset);
    ccTransPosW2P(spP, p->sp);
    ccTransPosW2P(epP, p->ep);
    ClearVector(p->dirc);
    p->dirc[1] = atan2f(spP[2] - epP[2], ccGetDist(spP, epP));
    p->dirc[2] = ccGetDirc(spP, epP);
    spd = 200.0f;
    len = 100.0f;
    ClearVector(offset);
    offset[0] = spd;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, p->dirc[1]);
    sceVu0RotMatrixZ(mat, mat, p->dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(p->velocity, mat, offset);
    rotY = atan2f(epP[2] - spP[2], ccGetDist(spP, epP));
    rotZ = ccGetDirc(epP, spP);
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, rotY);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    ClearVector(laserLen);
    laserLen[0] = len;
    sceVu0ApplyMatrix(laserLen, mat, laserLen);
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixX(mat, mat, rotY);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0UnitMatrix(p->headMat);
    sceVu0RotMatrixX(p->headMat, p->headMat, 1.5707964f);
    sceVu0MulMatrix(p->headMat, mat, p->headMat);
    sceVu0UnitMatrix(p->headMat2);
    p->headMat2[1][1] = 2.0f;
    p->headMat2[0][0] = 2.0f;
    p->headMat2[2][2] = 3.0f;
    sceVu0RotMatrixX(p->headMat2, p->headMat2, -1.5707964f);
    sceVu0MulMatrix(p->headMat2, mat, p->headMat2);
    sceVu0UnitMatrix(p->coMat);
    p->coMat[2][2] = len / 2000.0f;
    sceVu0RotMatrixX(p->coMat, p->coMat, -1.5707964f);
    sceVu0RotMatrixX(p->coMat, p->coMat, rotY);
    sceVu0RotMatrixZ(p->coMat, p->coMat, rotZ);
    sceVu0CopyVector(p->co[0].pos, p->sp);
    p->co[0].transparency = 1.0f;
    p->co[0].coStatus = 0;
    co = &p->co[1];
    for (k = 1; k < 16; co++, k++) {
        co->transparency = 1.0f - (float)k / 16.0f;
        co->coStatus = 0;
        sceVu0AddVector(co->pos, (co - 1)->pos, laserLen);
    }

    p->status = 0;
}

void ccBossEffLaserRain2::_Entry(int num)
{
    LASER_T* p;
    int index;
    int i;
    int k;
    p = m_laserTbl;
    index = 0;

    for (i = 0; i < num; i++) {
        for (k = index; k < m_laserNum; k++) {
            if (p[k].status == 3) {
                _Init(&p[k]);
                index = k + 1;
                break;
            }
        }
    }
}

ccBossEffLaserRain::ccBossEffLaserRain(float* tpos)
{
    ccStream* ccscEff;
    int i;
    ccscEff = ccStream::GetCCSAdrs("xeffect");
    m_laserBlue = new ccObj(ccscEff, "OBJ_ex31les1");
    SetObjBlendType(m_laserBlue, 1);
    m_laserWhite = new ccObj(ccscEff, "OBJ_ex31les0");

    m_anmHead = new ccAnm;
    m_anmHead->SetAnm(ccscEff, "ANM_ex31les3", 0);
    m_anmHead->SetBlendType(1);

    m_cmpHead = new ccClump(ccscEff, "CMP_ex31les3");

    sceVu0CopyVector(m_targetPos, tpos);

    for (i = 0; i < std::ssize(m_laserTbl); i++) {
        _Init(&m_laserTbl[i]);

        m_laserTbl[i].status = 3;
    }

    _Entry(4);

    m_actCount = 0;

    m_bEnabled = 1;
}

ccBossEffLaserRain::~ccBossEffLaserRain()
{
    delete m_laserWhite;
    delete m_laserBlue;
    delete m_anmHead;
    delete m_cmpHead;
}

void ccBossEffLaserRain::Draw()
{
    LASER_T* tbl;
    CONNECTION_T* co;
    sceVu0FMATRIX mat;
    ccObj* laserWhite;
    ccObj* laserBlue;
    ccAnm* anmHead;
    ccClump* cmpHead;
    int coAllHit;
    int laserAllHit;
    int count;
    int i;
    int k;
    sceVu0FVECTOR cpP;
    sceVu0FVECTOR npP;
    float rotY;
    float rotZ;

    anmHead = m_anmHead;
    cmpHead = m_cmpHead;
    coAllHit = 1;
    laserAllHit = 1;
    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    count = m_actCount;
    if (fixed) {
        m_actCount++;
    }
    laserWhite = m_laserWhite;
    laserBlue = m_laserBlue;
    tbl = m_laserTbl;
    for (i = 0; i < 32; tbl++, i++) {
        if (tbl->status < 2) {
            coAllHit = 1;
            co = tbl->co;
            for (k = 0; k < 15; co++, k++) {
                if (co->coStatus != 1 && (co + 1)->coStatus != 1) {
                    if (co->coStatus != 1) {
                        sceVu0CopyMatrix(mat, tbl->coMat);
                    }
                    else {
                        ccTransPosW2P(cpP, co->pos);
                        ccTransPosW2P(npP, (co + 1)->pos);
                        rotY = atan2f(cpP[2] - npP[2], ccGetDist(cpP, npP));
                        rotZ = ccGetDirc(cpP, npP);
                        sceVu0UnitMatrix(mat);
                        mat[2][2] = ccGetDist3D(cpP, npP) / 2000.0f;
                        sceVu0RotMatrixX(mat, mat, -1.5707964f);
                        sceVu0RotMatrixX(mat, mat, rotY);
                        sceVu0RotMatrixZ(mat, mat, rotZ);
                    }

                    co->pos[0] += tbl->velocity[0] * dt;
                    co->pos[1] += tbl->velocity[1] * dt;
                    co->pos[2] += tbl->velocity[2] * dt;
                    if (co->pos[2] <= 0.0f) {
                        co->coStatus = 1;
                        co->pos[2] = 0.0f;
                        tbl->status = 1;
                        if (k == 0 && !(i & 3)) {
                            _LaserHit(tbl);
                        }
                    }
                    else {
                        coAllHit = 0;
                    }

                    sceVu0TransMatrix(mat, mat, co->pos);
                    SetFrameMatrix(laserWhite, mat);
                    laserWhite->SetTransparency(co->transparency);
                    laserWhite->Draw(1.0f);
                    ccDrawEnv::active->SetFogBlend(50.0f, 0xFF0000);
                    SetFrameMatrix(laserBlue, mat);
                    laserBlue->SetTransparency(co->transparency);
                    laserBlue->Draw(1.0f);
                    ccDrawEnv::active->ResetFogBlend();
                }
            }

            if (tbl->status != 1) {
                sceVu0UnitMatrix(mat);
                sceVu0TransMatrix(mat, mat, tbl->co[0].pos);
                sceVu0MulMatrix(mat, mat, tbl->headMat);
                anmHead->AnimateForward();
                SetFrameMatrix(anmHead, mat);
                anmHead->Draw();
                sceVu0UnitMatrix(mat);
                sceVu0TransMatrix(mat, mat, tbl->co[0].pos);
                sceVu0MulMatrix(mat, mat, tbl->headMat2);
                SetFrameMatrix(cmpHead, mat);
                cmpHead->Draw();
            }

            if (coAllHit != 0) {
                tbl->status = 3;
            }
            else {
                laserAllHit = 0;
            }
        }
    }

    if (count < 120) {
        if (fixed && !(count & 3)) {
            _Entry(4);
        }

        if (fixed && count == 60) {
            scFadeDef->EntryFlash2(60, 30, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
        }
    }
    else if (laserAllHit) {
        m_bEnabled = 0;
    }
}

void ccBossEffLaserRain::_LaserHit(LASER_T* p)
{
    ccEffectElement* eff;
    sceVu0FVECTOR v;
    sceVu0FVECTOR r;
    ClearVector(v);

    eff = effExplode3(p->ep, v, 1.0f, -1);
    eff->SetScaleAnm(1.0f, 4.0f, 15.0f);

    if (m_actCount < 60) {
        ClearVector(r);
        r[1] = DEG2RAD(-0x4000);
        r[2] = ccRandF(3.1415927f);
        effRadiateSomething2(p->ep, r, 45.0f, 4, 4);
    }
}

void ccBossEffLaserRain::_Init(LASER_T* p)
{
    sceVu0FVECTOR offset;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR spP;
    sceVu0FVECTOR epP;
    sceVu0FVECTOR laserLen;
    float dirc;
    float radius;
    float spd;
    sceVu0FMATRIX mat;
    float len;
    float rotY;
    float rotZ;
    CONNECTION_T* co;
    int k;

    sceVu0CopyVector(tpos, m_targetPos);
    ClearVector(offset);
    radius = ccRandF(2000.0f);
    dirc = ccRandF(3.1415927f);
    offset[0] = radius * cosf(dirc);
    offset[1] = radius * sinf(dirc);
    offset[2] = 1000.0f;
    sceVu0AddVector(p->sp, tpos, offset);
    radius = ccRandF(1000.0f);
    dirc = ccRandF(3.1415927f);
    offset[0] = radius * cosf(dirc);
    offset[1] = radius * sinf(dirc);
    offset[2] = 0.0f;
    sceVu0AddVector(p->ep, tpos, offset);
    ccTransPosW2P(spP, p->sp);
    ccTransPosW2P(epP, p->ep);
    ClearVector(p->dirc);
    p->dirc[1] = atan2f(spP[2] - epP[2], ccGetDist(spP, epP));
    p->dirc[2] = ccGetDirc(spP, epP);
    spd = 200.0f;
    len = 100.0f;
    ClearVector(offset);
    offset[0] = spd;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, p->dirc[1]);
    sceVu0RotMatrixZ(mat, mat, p->dirc[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(p->velocity, mat, offset);
    rotY = atan2f(epP[2] - spP[2], ccGetDist(spP, epP));
    rotZ = ccGetDirc(epP, spP);
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixY(mat, mat, rotY);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    ClearVector(laserLen);
    laserLen[0] = len;
    sceVu0ApplyMatrix(laserLen, mat, laserLen);
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixX(mat, mat, rotY);
    sceVu0RotMatrixZ(mat, mat, rotZ);
    sceVu0UnitMatrix(p->headMat);
    sceVu0RotMatrixX(p->headMat, p->headMat, 1.5707964f);
    sceVu0MulMatrix(p->headMat, mat, p->headMat);
    sceVu0UnitMatrix(p->headMat2);
    p->headMat2[1][1] = 2.0f;
    p->headMat2[0][0] = 2.0f;
    p->headMat2[2][2] = 3.0f;
    sceVu0RotMatrixX(p->headMat2, p->headMat2, -1.5707964f);
    sceVu0MulMatrix(p->headMat2, mat, p->headMat2);
    sceVu0UnitMatrix(p->coMat);
    p->coMat[2][2] = len / 2000.0f;
    sceVu0RotMatrixX(p->coMat, p->coMat, -1.5707964f);
    sceVu0RotMatrixX(p->coMat, p->coMat, rotY);
    sceVu0RotMatrixZ(p->coMat, p->coMat, rotZ);
    sceVu0CopyVector(p->co[0].pos, p->sp);
    p->co[0].transparency = 1.0f;
    p->co[0].coStatus = 0;
    co = &p->co[1];
    for (k = 1; k < 16; co++, k++) {
        co->transparency = 1.0f - (float)k / 16.0f;
        co->coStatus = 0;
        sceVu0AddVector(co->pos, (co - 1)->pos, laserLen);
    }

    p->status = 0;
}

void ccBossEffLaserRain::_Entry(int num)
{
    LASER_T* p;
    int index;
    int i;
    int k;
    p = m_laserTbl;
    index = 0;

    for (i = 0; i < num; i++) {
        for (k = index; k < 32; k++) {
            if (p[k].status == 3) {
                _Init(&p[k]);
                index = k + 1;
                break;
            }
        }
    }
}

ccBossEffPhantom::ccBossEffPhantom(float* pos, float dirc)
{
    ELEMENT_T* tbl;
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    float r;
    float rad;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR cp;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR posP;

    tbl = m_elements;
    gen = g_phantomGen;
    ff = g_phantomFF;
    ccTransPosW2P(posP, pos);
    ClearVector(offset);
    offset[0] = 1500.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, dirc);
    sceVu0ApplyMatrix(offset, mat, offset);
    sceVu0AddVector(cp, posP, offset);
    ccTransPosP2W(cp, cp);
    cp[2] = 500.0f;
    m_camDirc = dirc;
    ELEMENT_RADIUS = 400.0f;
    m_radius = ELEMENT_RADIUS;
    sceVu0CopyVector(m_pos, pos);
    sceVu0CopyVector(m_basePos, pos);
    ccTransPosW2P(m_posP, pos);
    m_actCount = 0;
    m_actProccess = 0;
    m_firstExplodeFlag = 0;
    for (int i = 0; i < 14; tbl++, i++) {
        gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
        if (gp) {
            gp->pTexMod = (i & 7) + 109;
            gp->syncPosType = 0;
            gp->syncPos = tbl->pos;
            startParticleGenerator(gp);
            gp->pauseFlag = 1;
        }

        tbl->gp = gp;
    }

    r = m_radius;
    rad = 0.0f;
    ClearVector(offset);
    tbl = m_elements;
    for (int i = 0; i < 8; tbl++, i++) {
        rad = 0.7853982f * i;
        if (rad > 3.1415927f) {
            rad -= 6.2831855f;
        }

        tbl->rot = rad;
        offset[0] = r * cosf(rad);
        offset[1] = r * sinf(rad);
        offset[2] = 200.0f;
        sceVu0AddVector(tbl->pos, pos, offset);
        sceVu0CopyVector(tbl->basePos, tbl->pos);
        tbl->gp->pauseFlag = 0;
        tbl->interval = i * 15;
        tbl->colorIndex = i & 7;
        tbl->status = 0;
    }

    ccStream* ccscPtcl;
    sceVu0FVECTOR vp;

    ccscPtcl = ccStream::GetCCSAdrs("particle");
    m_scale = 1000.0f;
    m_corona = new ccEff(ccscPtcl, "EFF_x000", 1);
    m_corona->tex.clutChunk = static_cast<ccClutChunk*>(ccscPtcl->GetChunkAdrsF("CLT_x000c7", 0));
    if (cmn_bossCam) {
        sceVu0CopyVector(m_camPos, cp);
        sceVu0CopyVector(cp, m_pos);
        cmn_bossCam->SetMode(5, 0.0f, 0, 0);

        // Retail bug: vp is uninitialized
        cmn_bossCam->SetFreeCamPosView(cp, vp);
    }

    m_bEnabled = 1;
}

ccBossEffPhantom::~ccBossEffPhantom()
{
    delete m_corona;
}

void ccBossEffPhantom::InitRadiateParam()
{
    sceVu0FMATRIX mat;
    ELEMENT_T* tbl;
    float d;

    tbl = m_elements;
    d = 0.0f;
    for (int i = 0; i < 14; tbl++, i++) {
        sceVu0CopyVector(tbl->pos, m_pos);
        tbl->gp->pauseFlag = 0;
    }

    tbl = m_elements;
    for (int i = 0; i < 4; tbl++, i++) {
        sceVu0UnitMatrix(mat);
        ClearVector(tbl->velocity);
        tbl->velocity[0] = 20.0f;
        sceVu0RotMatrixZ(mat, mat, d);
        sceVu0ApplyMatrix(tbl->velocity, mat, tbl->velocity);
        d += 1.5707964f;
        if (d > 3.1415927f) {
            d -= 6.2831855f;
        }
    }

    ClearVector(tbl->velocity);
    tbl->velocity[2] = 20.0f;
    tbl++;
    ClearVector(tbl->velocity);
    tbl->velocity[2] = -20.0f;
    tbl++;
    d = 0.7853982f;
    for (int i = 0; i < 2; i++) {
        sceVu0UnitMatrix(mat);
        ClearVector(tbl->velocity);
        tbl->velocity[0] = 20.0f;
        sceVu0RotMatrixY(mat, mat, 0.7853982f);
        sceVu0RotMatrixZ(mat, mat, d);
        sceVu0ApplyMatrix(tbl->velocity, mat, tbl->velocity);
        tbl++;
        sceVu0ScaleVector(tbl->velocity, (tbl - 1)->velocity, -1.0f);
        tbl++;
        sceVu0CopyVector(tbl->velocity, (tbl - 1)->velocity);
        tbl->velocity[2] *= -1.0f;
        tbl++;
        sceVu0ScaleVector(tbl->velocity, (tbl - 1)->velocity, -1.0f);
        d += 1.5707964f;
        if (d > 3.1415927f) {
            d -= 6.2831855f;
        }

        tbl++;
    }

    m_radiateTime = 25;
}

void ccBossEffPhantom::ChangePtclGenerator()
{
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    ccParticleGenerator* gp;
    ELEMENT_T* elm;
    int i;
    int index;
    gen = &g_phantomGen[1];
    ff = g_phantomFF;

    elm = m_elements;

    for (i = 0; i < 14; i++) {
        if (elm->gp) {
            elm->gp->pauseFlag = 0;
            elm->gp->ParticleDelete();
        }
        elm->gp = 0;

        elm++;
    }

    elm = m_elements;

    for (index = 0; index < 14; index += 2) {
        gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
        if (gp) {
            gp->pSyncFlag = 1;
            gp->pTexMod = (index & 7) + 109;
            gp->SyncPos(elm->pos);
            startParticleGenerator(gp);
            elm->gp = gp;
        }

        elm++;
    }
}

inline void ccBossEffPhantom::InitFallParam()
{
    ELEMENT_T* element;

    element = m_elements;
    for (int index = 0; index < 14; element++, index++) {
        ClearVector(element->velocity);
        element->velocity[2] = -100.0f;
        element->interval = (index / 2) * 5;
        element->status = 3;
        element->colorIndex = index & 7;
    }
}

void ccBossEffPhantom::Draw()
{
    ELEMENT_T* tbl;
    float radius;
    int tblNum;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR posP;
    ccBossCam* cam;
    sceVu0FVECTOR camView;

    int fixed = PC_IsFixedTick();
    float dt = PC_DtScale();
    tbl = m_elements;
    radius = m_radius;
    tblNum = 8;
    cam = cmn_bossCam;
    sceVu0CopyVector(camView, m_pos);
    sceVu0CopyVector(posP, m_posP);
    switch (m_actProccess) {
    case 0:
        if (fixed) {
            if (m_actCount++ > 30) {
                m_actCount = 0;
                m_actProccess++;
                ccSeOnNote(61, 60);
            }
            else if (m_actCount == 1) {
                ccSeOnNote(245, 62);
                ccSeOnNote(63, 55);
            }
        }

        if (cam) {
            cam->SetFreeCamPosView(m_camPos, camView);
        }
        break;
    case 1:
    case 2:
        while (tblNum--) {
            sceVu0UnitMatrix(mat);
            ClearVector(offset);
            sceVu0RotMatrixZ(mat, mat, tbl->rot);
            offset[0] = radius;
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(tbl->pos, posP, offset);
            ccTransPosP2W(tbl->pos, tbl->pos);
            tbl->rot += 0.05235988f * dt;
            if (tbl->rot > 3.1415927f) {
                tbl->rot -= 6.2831855f;
            }

            tbl++;
        }

        m_posP[2] += 66.666664f * dt;
        if (m_actProccess == 1 && m_posP[2] > 2000.0f) {
            m_actProccess++;
        }
        else if (m_actProccess == 2) {
            m_radius -= ELEMENT_RADIUS / 60.0f * dt;
            if (m_radius < 0.0f) {
                m_radius = 0.0f;
                m_actProccess++;
                m_camPos[2] = 5000.0f;
            }
        }

        ccTransPosP2W(m_pos, m_posP);
        if (m_actProccess == 2 && m_pos[2] > 2000.0f) {
            m_camPos[2] = 2500.0f;
            camView[2] -= 200.0f;
        }

        if (cam) {
            cam->SetFreeCamPosView(m_camPos, camView);
        }
        break;
    case 3: {
        ccEff* eff;
        float s;
        sceVu0FVECTOR dirc;
        sceVu0FVECTOR param;

        eff = m_corona;
        eff->scaleX = eff->scaleY = m_scale;
        eff->SetRenderState(CCRS_ZENABLE, 0);
        eff->color = 0x80E0FFFF;
        eff->Draw(m_pos, 0);
        s = m_scale;
        s -= 100.0f * dt;
        if (s < 0.0f) {
            ClearVector(dirc);
            param[0] = 0.0f;
            param[1] = 0.6666667f;
            param[2] = 10.0f;
            s = 0.0f;
            ccBossEffAutoSamonRingCreate(m_pos, dirc, param, 195);
            InitRadiateParam();
            ccSeOnNote(35, 52);
            m_actCount = 0;
            m_actProccess++;
        }

        m_scale = s;
        break;
    }
    case 4: {
        int cnt = m_radiateTime;

        if (cnt) {
            if (fixed) {
                cnt--;
            }
            tblNum = 14;
            while (tblNum--) {
                ccTransPosW2P(posP, tbl->pos);
                posP[0] += tbl->velocity[0] * dt;
                posP[1] += tbl->velocity[1] * dt;
                posP[2] += tbl->velocity[2] * dt;
                ccTransPosP2W(tbl->pos, posP);
                tbl++;
            }
        }
        else if (fixed && m_actCount++ == 30) {
            InitFallParam();
            ChangePtclGenerator();
            m_actCount = 0;
            m_actProccess++;
        }

        m_radiateTime = cnt;
        break;
    }
    case 5: {
        ccEffectElement* eff;
        int idTbl[8] = { 2, 1, 0, 3, 4, 5, 1, 2 };
        sceVu0FVECTOR spd;
        int bAllEnd;
        sceVu0FVECTOR v;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR offset;

        bAllEnd = 1;
        ClearVector(spd);
        tblNum = 14;
        while (tblNum--) {
            if (tbl->status == 3 && fixed && tbl->interval-- == 0) {
                tbl->status = 2;
            }
            else if (tbl->status == 2) {
                ccTransPosW2P(posP, tbl->pos);
                posP[0] += tbl->velocity[0] * dt;
                posP[1] += tbl->velocity[1] * dt;
                posP[2] += tbl->velocity[2] * dt;
                ccTransPosP2W(tbl->pos, posP);
                tbl->velocity[2] -= 5.0f * dt;
                if (posP[2] < 0.0f) {
                    eff = effExplode3(tbl->pos, spd, 1.0f, idTbl[tbl->colorIndex]);
                    if (eff) {
                        eff->SetScaleAnm(1.0f, 4.0f, 15.0f);
                    }

                    ccSeOn(35);
                    if (tblNum == 13 || tblNum == 0) {
                        ccSeOnNote(56, 57);
                    }
                    if (tbl->gp) {
                        tbl->gp->ParticleDelete();
                    }

                    tbl->status = 5;
                    if (cam) {
                        v[0] = 30.0f;
                        v[1] = 15.0f;
                        v[2] = 20.0f;
                        v[3] = 1.0f;
                        cam->QuakeCam(v);
                    }
                }
            }

            if (tbl->status != 5) {
                bAllEnd = 0;
            }

            tbl++;
        }

        switch (fixed ? m_actCount++ : -1) {
        case 11:
        case 20:
        case 23:
        case 27:
            ccSeOn(57);
            break;
        }

        if (cam) {
            camView[2] -= 200.0f;
            cam->SetFreeCamPosView(m_camPos, camView);
        }

        m_pos[2] -= 100.0f * dt;
        if (m_elements[0].pos[2] < 1000.0f) {
            sceVu0FVECTOR posP;

            m_camPos[2] = 100.0f;
            m_pos[2] = 200.0f;
            ClearVector(offset);
            sceVu0UnitMatrix(mat);
            ccTransPosW2P(posP, m_basePos);
            offset[0] = 1000.0f;
            sceVu0RotMatrixZ(mat, mat, m_camDirc);
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(m_camPos, posP, offset);
            ccTransPosP2W(m_camPos, m_camPos);
            m_camPos[2] = 100.0f;
            m_pos[2] = 300.0f;
        }

        if (!m_firstExplodeFlag) {
            int fallNum = 0;

            tbl = m_elements;
            for (int i = 0; i < 14; tbl++, i++) {
                if (tbl->status == 5) {
                    fallNum++;
                }
            }

            if (fallNum >= 3) {
                sceVu0FVECTOR r;

                ClearVector(r);
                r[1] = DEG2RAD(-0x4000);
                effRadiateSomething2(m_pos, r, 45.0f, 4, 16);
                ccBossEffExplode2Create(m_basePos);
                m_firstExplodeFlag = 1;
            }
        }

        if (bAllEnd) {
            m_actCount = 0;
            m_actProccess++;
        }
        break;
    }
    case 6:
        if (fixed && m_actCount++ == 25) {
            cam->SetMode(6, 0.0f, 0, 0);
            m_bEnabled = 0;
        }
        break;
    }
}

int ccBossEffEruptionCreate(float* pos, short tex, float, float)
{
    ccBossEffEruption* eruption;
    eruption = new ccBossEffEruption(pos, tex);

    return RegisterBossEff(eruption);
}

int ccBossEffThunderCreate(float* pos)
{
    ccParticleGenerator* gp;
    ccParticleForceFieldParam* ff = g_thunderForceField;

    gp = new ccParticleGenerator(&g_thunderGenerator, &ff[0], &ff[1], 0, 0);

    sceVu0CopyVector(gp->pos, pos);

    startParticleGenerator(gp);

    return -1;
}

int ccBossEffSamonRingCreate(float* pos, float* rot, float* scale, int mode)
{
    ccEffSamonRing* p = new ccEffSamonRing(pos, rot, scale, mode);
    return RegisterBossEff(p);
}

int ccBossEffIceMissileCreate(sceVu0FVECTOR* Bdata, int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam)
{
    ccBossEffIceMissile* p = new ccBossEffIceMissile(Bdata, flg, cbFunc, Cam);
    return RegisterBossEff(p);
}

int ccBossEffLightningMissileCreate(sceVu0FVECTOR* Bdata, int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam)
{
    ccBossEffLightningMissile* p = new ccBossEffLightningMissile(Bdata, flg, cbFunc, Cam);
    return RegisterBossEff(p);
}

int ccBossEffBlazeMissileCreate(sceVu0FVECTOR* Bdata, int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam)
{
    ccBossEffBlazeMissile* p = new ccBossEffBlazeMissile(Bdata, flg, cbFunc, Cam);
    return RegisterBossEff(p);
}

int ccBossEffMeteoriteMissileCreate(sceVu0FVECTOR* Bdata, float ren, int IN, int OUT, ccBossEffMeteoriteCB cbFunc, ccBossCam* Cam)
{
    ccBossEffMeteoriteMissile* p = new ccBossEffMeteoriteMissile(Bdata, ren, IN, OUT, cbFunc, Cam);
    return RegisterBossEff(p);
}

int ccBossEffThunderboltCreate(float* vec, int time, int ran, short num, ThunderData* dat)
{
    ccBossEffThunderbolt* p = new ccBossEffThunderbolt(vec, time, ran, num, dat);
    return RegisterBossEff(p);
}

int HellSpecialExpressCreate(float* pos, HeDataSet* func)
{
    return RegisterBossEff(new HellSpecialExpress(pos, func));
}

int ccBossEffWaveShockCreate(float* pos, float* dirc, float scale)
{
    ccSeOn3DNote(36, pos, 60);
    ccSeOn3DNote(68, pos, 60);
    ccSeOn3DNote(56, pos, 60);

    return RegisterBossEff(new ccBossEffWaveShock(pos, dirc, scale));
}

int ccBossEffMagicSquareCreate(float* pos, int Mode)
{
    ccParticleGenerator* gp;
    ccParticleGenerator* gp2;
    ccParticleGenerator* gp3;
    sceVu0FVECTOR POS;
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR trot;
    sceVu0FMATRIX Mat;
    int time = 0;
    int delay;
    gp = 0;
    gp2 = 0;
    gp3 = 0;

    sceVu0CopyVector(POS, pos);

    ClearVector(trot);
    ClearVector(tpos);
    sceVu0UnitMatrix(Mat);

    sceVu0CopyVector(tpos, POS);

    tpos[1] += 10.0f;

    switch (Mode) {
    case 0:

        ccSeOn3D(228, POS);
        gp2 = new ccParticleGenerator(&MagicSquareGenerator[1], &MagicSquareForceField[2], 0, 0, 0);
        gp = new ccParticleGenerator(&MagicSquareGenerator[7], &MagicSquareForceField[10], &MagicSquareForceField[1], 0, 0);
        gp3 = new ccParticleGenerator(&MagicSquareGenerator[0], &MagicSquareForceField[0], &MagicSquareForceField[12], 0, 0);

        if (gp3) {
            gp3->distSW = 0;
        }
        if (gp3) {
            sceVu0CopyVector(gp3->pos, POS);
        }
        if (gp3) {
            startParticleGenerator(gp3);
        }
        time = 80;
        delay = 10;
        break;
    case 1:

        if (game->field >= 4 && game->field < 9) {
            ccSeOn3D(68, POS);
        }
        else {
            ccSeOn3DNote(41, POS, 57);
        }

        gp = new ccParticleGenerator(&MagicSquareGenerator[2], &MagicSquareForceField[3], &MagicSquareForceField[4], 0, 0);

        POS[2] = 350.0f;
        if (gp3) {
            gp3->distSW = 0;
        }
        if (gp3) {
            sceVu0CopyVector(gp3->pos, POS);
        }
        if (gp3) {
            startParticleGenerator(gp3);
        }
        time = 60;
        delay = 10;

        break;
    case 2:

        time = 80;
        delay = 10;
        ccSeOn3DNote(35, POS, 48);
        gp2 = new ccParticleGenerator(&MagicSquareGenerator[6], &MagicSquareForceField[8], &MagicSquareForceField[7], 0, 0);
        gp = new ccParticleGenerator(&MagicSquareGenerator[5], &MagicSquareForceField[6], &MagicSquareForceField[10], &MagicSquareForceField[9], 0);
        break;
    }

    if (gp2) {
        gp2->distSW = 0;
    }
    if (gp) {
        gp->distSW = 0;
    }
    if (gp2) {
        sceVu0CopyVector(gp2->pos, POS);
    }
    if (gp) {
        sceVu0CopyVector(gp->pos, POS);
    }
    if (gp2) {
        startParticleGenerator(gp2);
    }
    if (gp) {
        startParticleGenerator(gp);
    } // Retail bug: time and delay are unset for other modes
    ccBossEffLightCreate(pos, Mode, time, delay);

    return -1;
}

int ccBossEffExplodeCreate(float* pos)
{
    return RegisterBossEff(new ccBossEffExplode(pos));
}

int ccBossEffNeedleCreate(float* p, float l, float v, float a, int n, short t1, short t2, short t3)
{
    return RegisterBossEff((ccIBossEff*)new ccBossEffNeedle(p, l, v, a, n, t1, t2, t3));
}

int ccBossEffMeteoSwormCreate(float* sp, float* ep, int n, float radius, float v, sceVu0FVECTOR* syncPos)
{
    return RegisterBossEff(new ccBossEffMeteoSworm(sp, ep, n, radius, v, syncPos));
}

int ccBossEffIceBreakCreate(float* tpos, float scale)
{
    return RegisterBossEff(new ccBossEffIceBreak(tpos, scale));
}

int ccBossEffThunderStormCreate(float* pos, float radius, int n)
{
    ccSeOnNote(41, 67);
    return RegisterBossEff(new ccBossEffThunderStorm(pos, radius, n));
}

int ccBossEffLightCreate(float* vec, int mode, int time, int delay)
{
    return RegisterBossEff(new ccBossEffLight(vec, mode, time, delay));
}

int ccBossEffMagicalBallCreate(float ren, float* pos, ccBossBlur* blur, ccBossEffMissileCB cbFunc)
{
    return RegisterBossEff(new ccBossEffMagicalBall(ren, pos, blur, cbFunc));
}

int ccBossEffDeadCreate(float* pos, float* ran, int time)
{
    return RegisterBossEff(new ccBossEffDead(pos, ran, time));
}

int ccBossEffRockTowerCreate(float* pos, int num)
{
    return RegisterBossEff((ccIBossEff*)new ccBossEffRockTower(pos, num));
}

int ccBossEffForceGeneratorCreate(float* pos, float* dirc, float velocity, float genR, float outR, int num, int life, int type)
{
    return RegisterBossEff(new ccBossEffBrightMagicSquare(pos, dirc, velocity, genR, outR, num, life, type));
}

int ccBossEffAutoSamonRingCreate(float* pos, float* dirc, float* param, int type)
{
    return RegisterBossEff(new ccBossEffAutoSamonRing(pos, dirc, param, type));
}

int ccBossEffFinalPhotonFlashCreate(float* pos)
{
    return RegisterBossEff(new ccBossEffFinalPhotonFlash(pos));
}

int ccBossEffSpikeRainCreate(ccChar* ch, ccChar* master, ccBossEffSpikeRainCB funcCB)
{
    return RegisterBossEff((ccIBossEff*)new ccBossEffSpikeRain(ch, master, funcCB));
}

int ccBossEffLaserShotCreate(float* sp, float* ep, float v)
{
    return RegisterBossEff(new ccBossEffLaserShot(sp, ep, v));
}

int ccBossEffLightBallShockCreate(float* pos)
{
    return RegisterBossEff(new ccBossEffLightBallShock(pos));
}

int ccBossEffStarDustFlashCreate(float* pos, float* targetPos)
{
    return RegisterBossEff(new ccBossEffStarDustFlash(pos, targetPos));
}

int ccBossEffThunder3Create(sceVu0FVECTOR* sp, sceVu0FVECTOR* ep, float scale, int life, int sync, int col)
{
    return RegisterBossEff(new ccBossEffThunder3(sp, ep, scale, life, sync, col));
}

int ccBossEffPollenCreate(float* pos)
{
    ccParticleGenerator* gp;
    ccParticleForceFieldParam* ff = g_pollenFF;
    ccParticleGeneratorParam* pp = g_pollenGenerator;

    gp = new ccParticleGenerator(pp, &ff[0], &ff[1], 0, 0);
    sceVu0CopyVector(gp->pos, pos);
    gp->pTexMod = 110;
    startParticleGenerator(gp);

    return -1;
}

int ccBossEffEnergyGrowCreate(float* pos, float* gp, float* vp, float* rp, float* fp, int life, int type)
{
    return RegisterBossEff(new ccBossEffEnergyGrow(pos, gp, vp, rp, fp, life, type));
}

int ccBossEffExplode2Create(float* pos)
{
    sceVu0FVECTOR offset;
    ccParticleGenerator* gp;
    sceVu0CopyVector(offset, pos);

    gp = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[2], 0, 0, 0);

    offset[2] += 100.0f;
    sceVu0CopyVector(gp->pos, offset);

    startParticleGenerator(gp);

    ccParticleGenerator* gp2 = new ccParticleGenerator(&BurstSmokeGenerator[2], &BurstSmokeForceField[2], 0, 0, 0);

    offset[2] += 70.0f;
    sceVu0CopyVector(gp2->pos, offset);

    startParticleGenerator(gp2);

    ccParticleGenerator* gp3 = new ccParticleGenerator(&BurstSmokeGenerator[3], &BurstSmokeForceField[2], 0, 0, 0);

    sceVu0CopyVector(gp3->pos, offset);

    startParticleGenerator(gp3);

    ccParticleGenerator* gp4 = new ccParticleGenerator(&BurstSmokeGenerator[4], &BurstSmokeForceField[3], &BurstSmokeForceField[2], 0, 0);

    offset[2] = 0.0f;
    sceVu0CopyVector(gp4->pos, offset);

    startParticleGenerator(gp4);

    ccParticleGenerator* gp5 = new ccParticleGenerator(&BurstSmokeGenerator[7], &BurstSmokeForceField[6], &BurstSmokeForceField[7], &BurstSmokeForceField[8], 0);

    offset[2] += 90.0f;
    sceVu0CopyVector(gp5->pos, offset);

    startParticleGenerator(gp5);

    ccEnemyEffDust(pos, 10, 5.0f);

    return -1;
}

int ccBossEffRefrectionLaserCreate(float* sp, float* ep, ccChar** tp, int tpNum, ccBossEffRefrectionLaserCB func)
{
    return RegisterBossEff(new ccBossEffRefrectionLaser(sp, ep, tp, tpNum, func));
}

int ccBossEffTransEffectCreate(float* pos)
{
    ccParticleGenerator* gp;
    ccParticleGenerator* gp2;
    gp2 = new ccParticleGenerator(g_transEffGen, g_transEffFF, 0, 0, 0);
    if (gp2) {
        sceVu0CopyVector(gp2->pos, pos);
        startParticleGenerator(gp2);
    }

    gp = new ccParticleGenerator(&MagicSquareGenerator[6], &MagicSquareForceField[8], &MagicSquareForceField[7], 0, 0);
    gp2 = new ccParticleGenerator(&MagicSquareGenerator[5], &MagicSquareForceField[6], &MagicSquareForceField[10], &MagicSquareForceField[9], 0);
    if (gp2) {
        sceVu0CopyVector(gp2->pos, pos);
        gp2->pTexMod = 114;
        startParticleGenerator(gp2);
    }
    if (gp) {
        sceVu0CopyVector(gp->pos, pos);
        gp->pTexMod = 31;
        startParticleGenerator(gp);
    }

    return -1;
}

int ccBossEffPhantomCreate(float* pos, float dirc)
{
    return RegisterBossEff(new ccBossEffPhantom(pos, dirc));
}

int ccBossEffWaveCreate(float* pos, ccBossEffWaveCB func)
{
    ccBossEffWave* n = new ccBossEffWave(pos, func);

    return RegisterBossEff(n);
}

int ccBossEffFlushCreate(float* pos, float ss, float es)
{
    return RegisterBossEff(new ccBossEffFlush(pos, ss, es));
}

ccIBossEff* ccBossEffLaserRainCreate2(float* tpos, float range, sceVu0FVECTOR* posTbl, int tblNum)
{
    ccBossEffLaserRain2* eff = new ccBossEffLaserRain2(tpos, range, posTbl, tblNum);

    RegisterBossEff(eff);
    return eff;
}

ccIBossEff* ccBossEffTeraLaserCreate(float* pos, float* dirc, float* scale, float* tpos, ccBossEffTeraLaserCB func)
{
    ccIBossEff* eff = new ccBossEffTeraLaser(pos, dirc, scale, tpos, func);

    RegisterBossEff(eff);
    return eff;
}

ccIBossEff* ccBossEffRootDrainCreate(float* pos)
{
    ccIBossEff* eff;
    eff = new ccBossEffDrain(pos);

    if (RegisterBossEff(eff) < 0) {
        if (eff) {
            delete eff;
        }
        eff = 0;
    }

    return eff;
}

ccIBossEff* ccBossEffTransformCreate(float* pos)
{
    ccIBossEff* eff = new ccBossEffTransform(pos);

    RegisterBossEff(eff);
    return eff;
}

void ccBossEffGenerateEyeCreate(float* pos)
{
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen = g_generateEyeGen;
    ccParticleForceFieldParam* ff = g_generateEyeFF;

    gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
    if (gp) {
        sceVu0CopyVector(gp->pos, pos);
        startParticleGenerator(gp);
    }
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bosseff_registry.inc" // (the asset tools' text and tables)
#endif
