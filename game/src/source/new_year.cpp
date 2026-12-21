// New Year's in the root towns (December 31 and January 1), over their winter decorations: confetti
// among the snow, fireworks beyond the roofs, and a finale at midnight. docs/desktop.md.
#include "source/new_year.h"

#include "source/camera.h"
#include "source/event.h"
#include "source/player.h"
#include "source/sndlib.h"

#include "system/libcc3d.h"
#include "system/libccs.h"

#include "math.h"
#include "pc_holiday.h"
#include "pc_timestep.h"
#include <algorithm>
#include <iterator>
#include <vector>

namespace {

constexpr float kTurn = 6.2831853f;

// Aura's own random numbers: the game's are for the game.
unsigned int g_seed = 0x9E3779B9u;
float Random()
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed >> 8) / 16777216.0f;
}
float Random(float from, float to)
{
    return from + (to - from) * Random();
}

struct Colour {
    float r, g, b;
};
unsigned int Packed(const Colour& c, float light)
{
    // (the game's colours: 128 is full)
    const auto part = [light](float v) { return static_cast<unsigned int>(std::clamp(v * light, 0.0f, 255.0f)); };
    return part(c.r) | part(c.g) << 8 | part(c.b) << 16;
}

// ---- Confetti: a scrap is the middle of the soft flake's picture, where it's plain white.

constexpr int kScraps = 150;
constexpr float kBox = 2200.0f;
constexpr float kTop = 1100.0f;
constexpr float kBottom = 400.0f;
const Colour kPaper[] = { { 250, 52, 70 }, { 255, 190, 30 }, { 40, 200, 90 }, { 50, 130, 255 }, { 240, 80, 210 }, { 245, 245, 245 } };
ccEffUVPat g_plain = { 15 * 64, 2048 + 15 * 64, 4096, 0 };

struct Scrap {
    float pos[3];
    float speed, swing, phase, flip, spin, size;
    int colour;
};

float Wrap(float v, float centre)
{
    const float d = v - centre;
    return centre + d - kBox * floorf(d / kBox + 0.5f);
}

// ---- Fireworks

constexpr float kDrag = 1.7f;     // of a spark's speed, a second
constexpr float kGravity = 420.0f;
constexpr int kMostSprites = 1100; // a frame's (the layer's sort list also holds the snow and the town's own)
constexpr float kFinale = 40.0f;  // seconds

enum class Burst { Ball, TwoColours, Ring, Willow, Crackle, Count };
const Colour kFire[] = { { 255, 60, 50 }, { 255, 150, 40 }, { 255, 215, 90 }, { 70, 255, 110 }, { 70, 150, 255 }, { 200, 90, 255 }, { 255, 110, 190 }, { 150, 240, 255 } };
const Colour kGold = { 255, 185, 80 };

struct Spark {
    float v[3];
    float life, phase;
    bool second; // the second colour
};

struct Shell {
    float from[3], at[3]; // where it starts and where it bursts
    float t;              // seconds, below 0 rising
    float rise;           // how long it rises
    float sound;          // when the bang is heard (below 0: it was)
    Burst kind;
    Colour a, b;
    std::vector<Spark> sparks;
};

// The finale is shown once a run: at midnight, or on coming to a town within the hour after it.
bool g_finale_shown = false;
float g_finale = 0.0f; // seconds left of it (kept from town to town)

} // namespace

struct NEW_YEAR::Impl {
    ccEff* paper;
    ccEff* fire; // a spark, over the sky it's in front of (light alone would pale it by day)
    ccEff* glow; // light
    std::vector<Scrap> scraps;
    std::vector<Shell> shells;
    float next = 2.0f;  // seconds to the next one
    float check = 0.0f; // ... to the next look at the clock
    bool on = false;
    int sprites = 0;

    void Launch(bool finale);
    void Confetti(float dt);
    void Sprite(ccEff* eff, const float* pos, float size, const Colour& c, float light);
    void Fireworks(float dt);
};

NEW_YEAR::NEW_YEAR(ccEffChunk* flake)
    : impl(new Impl)
{
    impl->paper = new ccEff(flake, 1);
    impl->paper->SetBlendType(0);
    impl->paper->SetRenderState(CCRS_ZWRITEENABLE, 0);
    impl->paper->flag |= 0x20; // (sorted among the snow)
    impl->paper->pat = &g_plain;
    impl->paper->wh = 128 | 128 << 16;
    impl->glow = new ccEff(flake, 0); // (the town's haze doesn't dim them)
    impl->fire = new ccEff(flake, 0);
    impl->fire->SetBlendType(0);
    impl->fire->SetRenderState(CCRS_ZWRITEENABLE, 0);
    impl->fire->flag |= 0x20;
    for (int i = 0; i < kScraps; i++) {
        impl->scraps.push_back({ { Random() * kBox, Random() * kBox, Random() * (kTop + kBottom) }, Random(2.4f, 4.4f), Random(0.8f, 2.4f), Random() * kTurn, Random() * kTurn,
                                 Random(0.10f, 0.26f), Random(0.75f, 1.25f), static_cast<int>(Random() * std::size(kPaper)) });
    }
}

NEW_YEAR::~NEW_YEAR()
{
    delete impl->paper;
    delete impl->fire;
    delete impl->glow;
    delete impl;
}

void NEW_YEAR::Impl::Confetti(float dt)
{
    const float* centre = plw.pw->pos;
    for (Scrap& s : scraps) {
        s.phase = fmodf(s.phase + 0.05f * dt, kTurn);
        s.flip = fmodf(s.flip + s.spin * dt, kTurn);
        s.pos[0] = Wrap(s.pos[0] + (s.swing * cosf(s.phase) + 0.8f) * dt, centre[0]);
        s.pos[1] = Wrap(s.pos[1] + s.swing * sinf(s.phase * 2.0f) * 0.6f * dt, centre[1]);
        s.pos[2] -= s.speed * (0.7f + 0.3f * fabsf(cosf(s.flip))) * dt;
        const float up = s.pos[2] - (centre[2] - kBottom);
        s.pos[2] -= (kTop + kBottom) * floorf(up / (kTop + kBottom));
        const float face = cosf(s.flip); // (it tumbles)
        paper->scaleX = s.size;
        paper->scaleY = s.size * 0.62f * (0.12f + 0.88f * fabsf(face));
        paper->rotate = s.phase;
        paper->color = Packed(kPaper[s.colour], face > 0.0f ? 0.5f : 0.36f);
        paper->Draw(s.pos, 0);
    }
}

void NEW_YEAR::Impl::Launch(bool finale)
{
    // Beyond the roofs, mostly where the player is looking.
    sceVu0FVECTOR cam;
    cameraGetPos(cam, camID);
    const float* me = plw.pw->pos;
    const float ahead = atan2f(me[1] - cam[1], me[0] - cam[0]);
    const float turn = ahead + (Random() < 0.8f ? Random(-0.55f, 0.55f) : Random(0.0f, kTurn));
    const float away = Random(3000.0f, 4600.0f);

    Shell s;
    s.at[0] = me[0] + away * cosf(turn);
    s.at[1] = me[1] + away * sinf(turn);
    s.at[2] = me[2] + away * Random(0.13f, 0.27f);
    s.from[0] = s.at[0] + Random(-250.0f, 250.0f);
    s.from[1] = s.at[1] + Random(-250.0f, 250.0f);
    s.from[2] = me[2] - 200.0f;
    s.rise = Random(0.9f, 1.3f);
    s.t = -s.rise;
    s.sound = 0.25f;
    s.kind = static_cast<Burst>(static_cast<int>(Random() * static_cast<float>(Burst::Count)));
    s.a = s.kind == Burst::Willow ? kGold : kFire[static_cast<int>(Random() * std::size(kFire))];
    s.b = s.kind == Burst::Crackle ? kGold : kFire[static_cast<int>(Random() * std::size(kFire))];

    const float speed = Random(1000.0f, 1500.0f) * (finale ? 1.15f : 1.0f);
    const int count = s.kind == Burst::Ring ? 36 : s.kind == Burst::Willow ? 56 : 70;
    const float lean = Random(0.3f, 1.2f), about = Random() * kTurn; // (a ring's)
    for (int i = 0; i < count; i++) {
        Spark p;
        if (s.kind == Burst::Ring) {
            const float a = kTurn * static_cast<float>(i) / static_cast<float>(count);
            const float x = cosf(a), y = sinf(a) * cosf(lean), z = sinf(a) * sinf(lean);
            p.v[0] = (x * cosf(about) - y * sinf(about)) * speed;
            p.v[1] = (x * sinf(about) + y * cosf(about)) * speed;
            p.v[2] = z * speed;
        }
        else { // evenly over a ball
            const float z = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count), r = sqrtf(1.0f - z * z), a = 2.3999632f * static_cast<float>(i) + about;
            const float v = speed * Random(0.9f, 1.05f) * (s.kind == Burst::TwoColours && i % 3 == 0 ? 0.5f : 1.0f);
            p.v[0] = r * cosf(a) * v;
            p.v[1] = r * sinf(a) * v;
            p.v[2] = z * v;
        }
        p.life = (s.kind == Burst::Willow ? 2.9f : 1.9f) * Random(0.8f, 1.1f);
        p.phase = Random() * kTurn;
        p.second = i % 3 == 0;
        s.sparks.push_back(p);
    }
    shells.push_back(s);
}

void NEW_YEAR::Impl::Sprite(ccEff* eff, const float* pos, float size, const Colour& c, float light)
{
    if (sprites >= kMostSprites || light <= 0.01f) {
        return;
    }
    sprites++;
    float p[3] = { pos[0], pos[1], pos[2] };
    eff->scaleX = eff->scaleY = size;
    eff->color = Packed(c, 0.5f);
    eff->transparency = std::min(light, 1.0f);
    eff->Draw(p, 0);
}

void NEW_YEAR::Impl::Fireworks(float dt)
{
    const bool scene = eventMng && eventMng->puppetShow; // (a story scene has the stage: no new ones, no bangs)
    check -= dt;
    if (check <= 0.0f) {
        check = 0.5f;
        int since = -1;
        on = imoq_new_year(&since);
        if (since >= 0 && since < 3600 && !g_finale_shown && !scene) {
            g_finale_shown = true;
            g_finale = kFinale;
            next = 0.0f;
        }
    }
    next -= dt;
    if (on && !scene && next <= 0.0f) {
        const bool finale = g_finale > 0.0f;
        if (shells.size() < (finale ? 7u : 2u)) {
            Launch(finale);
        }
        next = finale ? Random(0.35f, 0.75f) : Random() < 0.35f ? Random(0.4f, 0.9f) : Random(3.5f, 8.0f);
    }
    if (!scene) {
        g_finale = std::max(0.0f, g_finale - dt);
    }

    sprites = 0;
    sceVu0FVECTOR cam;
    cameraGetPos(cam, camID);
    for (Shell& s : shells) {
        s.t += dt;
        if (s.t < 0.0f) { // rising, slower and slower, a tail behind it
            for (int i = 0; i < 6; i++) {
                const float k = 1.0f + (s.t - 0.035f * static_cast<float>(i)) / s.rise;
                if (k < 0.0f) {
                    break;
                }
                const float done = 1.0f - (1.0f - k) * (1.0f - k);
                const float p[3] = { s.from[0] + (s.at[0] - s.from[0]) * done, s.from[1] + (s.at[1] - s.from[1]) * done, s.from[2] + (s.at[2] - s.from[2]) * done };
                Sprite(fire, p, 7.0f - 0.8f * static_cast<float>(i), kGold, 0.9f - 0.14f * static_cast<float>(i));
            }
            continue;
        }
        if (s.sound >= 0.0f && s.t >= s.sound) {
            s.sound = -1.0f;
            if (!scene) { // from its direction, but just inside the 3437 where this sound falls silent: a far, quiet thud
                const float to[3] = { s.at[0] - cam[0], s.at[1] - cam[1], s.at[2] - cam[2] };
                const float away = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
                const float loud = std::clamp(21.0f - (away - 3000.0f) * 0.004f, 14.0f, 21.0f); // of the 96 it has close by
                const float reach = (3437.0f - loud * (1000.0f / 96.0f)) / std::max(away, 1.0f);
                float p[3];
                for (int k = 0; k < 3; k++) {
                    p[k] = cam[k] + to[k] * reach;
                }
                ccSeOn3D(0x23, p);
            }
        }
        if (s.t < 0.22f) {
            Sprite(glow, s.at, 150.0f * (0.5f + s.t * 4.0f), s.a, 0.55f * (1.0f - s.t / 0.22f));
        }
        const float drag = s.kind == Burst::Willow ? kDrag * 1.25f : kDrag;
        for (const Spark& p : s.sparks) {
            if (s.t >= p.life) {
                continue;
            }
            const float left = 1.0f - s.t / p.life;
            float light = std::min(1.0f, left * 1.8f);
            if (s.kind == Burst::Crackle && left < 0.6f) {
                light *= sinf(s.t * 46.0f + p.phase) > 0.1f ? 1.0f : 0.12f;
            }
            const Colour& own = p.second && s.kind != Burst::Ball && s.kind != Burst::Ring ? s.b : s.a;
            const float white = std::max(0.0f, 1.0f - s.t * 4.0f); // (white hot at first)
            const Colour c = { own.r + (255.0f - own.r) * white, own.g + (255.0f - own.g) * white, own.b + (255.0f - own.b) * white };
            const int tail = s.kind == Burst::Willow ? 4 : 2;
            for (int i = 0; i < tail; i++) {
                const float t = s.t - (s.kind == Burst::Willow ? 0.075f : 0.05f) * static_cast<float>(i);
                if (t < 0.0f) {
                    break;
                }
                const float gone = (1.0f - expf(-drag * t)) / drag;
                const float at[3] = { s.at[0] + p.v[0] * gone, s.at[1] + p.v[1] * gone, s.at[2] + p.v[2] * gone - kGravity * (t - gone) / drag };
                Sprite(fire, at, (10.0f - 1.6f * static_cast<float>(i)) * (0.6f + 0.4f * left), c, light * (1.0f - (tail == 2 ? 0.45f : 0.22f) * static_cast<float>(i)));
                if (i == 0) { // its white-hot middle
                    Sprite(glow, at, 4.6f, { 255.0f, 255.0f, 255.0f }, light * (0.35f + 0.55f * left));
                }
            }
        }
    }
    std::erase_if(shells, [](const Shell& s) { return s.t > (s.kind == Burst::Willow ? 3.2f : 2.1f); });
}

void NEW_YEAR::Draw()
{
    if (!plw.pw) {
        return;
    }
    impl->Fireworks(PC_Dt60() / 60.0f);
    if (impl->on) {
        impl->Confetti(PC_DtScale());
    }
}
