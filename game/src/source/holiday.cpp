#include "source/holiday.h"

#include "source/camera.h"
#include "source/player.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libhit.h"
#include "system/ringbuff.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "libvu0.h"
#include "math.h"
#include "pc_holiday.h"
#include "pc_timestep.h"
#include <iterator>
#include <vector>

bool PC_HolidaySet(void* out, unsigned int* size); // port/ps2/holiday_set.cpp: the models' CCS file
bool PC_HolidayPaints(); // port/ps2/holiday_textures.cpp: the town's textures are in season too

namespace {

struct Place {
    const char* model;
    float x, y, z;
    float turn; // degrees, about z
};

// Mac Anu. The main street is 1200 wide (x -600 to 600) on ground at 300, between the gate's steps
// and the bridge and again south of it; the church's square is at 300 around (0, -5450). What
// stands on the ground keeps off the paths the town's people walk (town01's DMY_marker positions)
// and off its story scenes' marks (DMY_marker_ev).
const Place kMacAnuWinter[] = {
    { "MDL_lights", 0.0f, 2420.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, 2760.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, 3100.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, 3440.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, 3780.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, -2420.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, -2720.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, -3020.0f, 930.0f, 3.2f },
    { "MDL_wreath", -600.0f, 2600.0f, 600.0f, 90.0f },
    { "MDL_wreath", -600.0f, 2950.0f, 600.0f, 90.0f },
    { "MDL_wreath", 600.0f, 2600.0f, 600.0f, 270.0f },
    { "MDL_wreath", 600.0f, 2950.0f, 600.0f, 270.0f },
    { "MDL_wreath", -600.0f, -2600.0f, 600.0f, 90.0f },
    { "MDL_wreath", -600.0f, -2950.0f, 600.0f, 90.0f },
    { "MDL_wreath", 600.0f, -2600.0f, 600.0f, 270.0f },
    { "MDL_wreath", 600.0f, -2950.0f, 600.0f, 270.0f },
    { "MDL_tree", -510.0f, 2340.0f, 300.0f, 12.0f },
    { "MDL_tree", 510.0f, 2340.0f, 300.0f, 338.0f },
    { "MDL_tree", -510.0f, -2340.0f, 300.0f, 165.0f },
    { "MDL_tree", 510.0f, -2340.0f, 300.0f, 197.0f },
    { "MDL_snowman", 525.0f, 3250.0f, 300.0f, -70.0f },
    { "MDL_bigtree", 0.0f, -5300.0f, 300.0f, 0.0f },
};

struct DecorDrawScratch {
    sceVu0FMATRIX local_world;
    ccDrawModelParam param;
};

struct Decor {
    ccModel* model;
    sceVu0FMATRIX matrix;
};

constexpr int kFlakes = 260;
constexpr float kFlakeBox = 2600.0f;   // the snow falls in a box this wide around the player
constexpr float kFlakeTop = 1100.0f;   // from this high over the player
constexpr float kFlakeBottom = 400.0f; // to this far under (the bridge is 600 over the canal's banks)
constexpr float kDrawDistance = 6500.0f;

struct Flake {
    ccEff* eff;
    float pos[3];
    float speed, swing, phase;
};

// Aura's own random numbers: the game's are for the game (a town's people draw on them).
unsigned int g_seed = 0x2545F491u;
float Random()
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed >> 8) / 16777216.0f;
}

float Wrap(float v, float centre)
{
    float d = v - centre;
    d -= kFlakeBox * floorf(d / kFlakeBox + 0.5f);
    return centre + d;
}

} // namespace

struct HOLIDAY::Impl {
    ccStream* ccs = nullptr;
    std::vector<Decor> decor;
    std::vector<Flake> flakes;
};

HOLIDAY::HOLIDAY()
    : impl(new Impl)
{
}

HOLIDAY* HOLIDAY::Create(int town)
{
    if (town != 0 || imoq_holiday() != PC_HOLIDAY_WINTER) {
        return nullptr;
    }
    unsigned int size = 0;
    if (!PC_HolidaySet(nullptr, &size)) {
        return nullptr;
    }
    char* file = static_cast<char*>(ccMemalign(0x40, size));
    if (!PC_HolidaySet(file, &size)) {
        ccFree(file);
        return nullptr;
    }

    HOLIDAY* h = new HOLIDAY;
    // Decoded from memory, as a file read whole is (filelib.cpp).
    ccStreamReader* reader = new ccStreamReader;
    reader->OpenDataSize(file, size);
    h->impl->ccs = new ccStream(reader);
    h->impl->ccs->DecodeSetup();
    delete reader;
    h->impl->ccs->reader = 0;
    h->impl->ccs->readBuff = 0;
    ccFree(file);

    for (const Place& p : kMacAnuWinter) {
        Decor d;
        d.model = new ccModel((ccModelChunk*)h->impl->ccs->GetChunkAdrsF(p.model, 0));
        sceVu0FVECTOR pos = { p.x, p.y, p.z, 1.0f };
        sceVu0UnitMatrix(d.matrix);
        if (d.model->hit) { // (upright prisms: their place is enough)
            sceVu0FMATRIX hm;
            sceVu0UnitMatrix(hm);
            sceVu0TransMatrix(hm, hm, pos);
            d.model->SetHitMatrix(hm);
            d.model->hit->HitEnable(0);
        }
        sceVu0RotMatrixZ(d.matrix, d.matrix, p.turn * (3.14159265f / 180.0f));
        sceVu0TransMatrix(d.matrix, d.matrix, pos);
        h->impl->decor.push_back(d);
    }
    for (int i = 0; i < kFlakes; i++) {
        Flake f;
        f.eff = new ccEff((ccEffChunk*)h->impl->ccs->GetChunkAdrsF(i % 3 ? "EFF_flake0" : "EFF_flake1", 0), 1);
        f.eff->scaleX = f.eff->scaleY = (i % 3 ? 0.7f : 1.1f) + 0.7f * Random();
        f.eff->rotate = 6.2831853f * Random();
        f.pos[0] = kFlakeBox * Random();
        f.pos[1] = kFlakeBox * Random();
        f.pos[2] = (kFlakeTop + kFlakeBottom) * Random(); // (Draw brings them all around the player, who isn't there yet)
        f.speed = 2.6f + 2.4f * Random();
        f.swing = 0.6f + 1.2f * Random();
        f.phase = 6.2831853f * Random();
        h->impl->flakes.push_back(f);
    }
    return h;
}

HOLIDAY::~HOLIDAY()
{
    for (Flake& f : impl->flakes) {
        delete f.eff;
    }
    for (Decor& d : impl->decor) {
        delete d.model;
    }
    delete impl->ccs;
    delete impl;
}

unsigned int HOLIDAY::FogColor(unsigned int own) const
{
    if (!PC_HolidayPaints()) {
        return own;
    }
    return 0x4C | (0x50 << 8) | (0x66 << 16);
}

void HOLIDAY::Draw()
{
    sceVu0FVECTOR cam;
    cameraGetPos(cam, camID);

    for (Decor& d : impl->decor) {
        float x = cam[0] - d.matrix[3][0], y = cam[1] - d.matrix[3][1];
        if (x * x + y * y > kDrawDistance * kDrawDistance) {
            continue;
        }
        DecorDrawScratch* s = static_cast<DecorDrawScratch*>(ccSpadAlloc(sizeof(DecorDrawScratch)));
        sceVu0CopyMatrix(s->local_world, d.matrix);
        s->param.modifier = 0;
        s->param.local_world = (float (*)[4][4])s->local_world;
        s->param.layer = ccLayer::active;
        s->param.view = s->param.layer->view;
        s->param.env = ccDrawEnv::active;
        s->param.transparency = 1.0f;
        s->param.tex1 = *(ulong*)&s->param.env->tex1;
        s->param.prim = 0x2C;
        d.model->Draw(&s->param);
        ccSpadFree(s);
    }

    if (!plw.pw) {
        return;
    }
    const float dt = PC_DtScale();
    const float* centre = plw.pw->pos;
    for (Flake& f : impl->flakes) {
        f.phase += 0.04f * dt;
        if (f.phase > 6.2831853f) {
            f.phase -= 6.2831853f;
        }
        f.pos[0] = Wrap(f.pos[0] + (f.swing * cosf(f.phase) + 0.8f) * dt, centre[0]);
        f.pos[1] = Wrap(f.pos[1] + f.swing * sinf(f.phase * 2.0f) * 0.5f * dt, centre[1]);
        f.pos[2] -= f.speed * dt;
        const float span = kFlakeTop + kFlakeBottom;
        const float up = f.pos[2] - (centre[2] - kFlakeBottom);
        if (up < 0.0f || up > span) {
            f.pos[2] -= span * floorf(up / span);
        }
        f.eff->Draw(f.pos, 0);
    }
}
