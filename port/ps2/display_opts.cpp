// Display options the game and the host share: the widescreen option (--widescreen,
// IMOQ_WIDESCREEN=1) and whether a movie is playing (movies stay 4:3).
//
// The title page and the Altimit desktop are 2D screens laid out for 4:3, partly drawn
// without the 2D layer transform the widescreen layout adjusts, so while their overlay
// module (TOPPAGE.PRG, DESKTOP.PRG) is loaded the game is shown 4:3 with side bars.
#include "ps2/ps2.h"

#include <atomic>
#include <cstdlib>
#include <cstring>

namespace {
std::atomic<int> g_movies { 0 };
std::atomic<bool> g_2d_screens { true }; // the game boots into the title page
}

namespace ps2 {

bool widescreen()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_WIDESCREEN");
        return e && *e && *e != '0';
    }();
    return on;
}

bool coop()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_COOP");
        return e && *e && *e != '0';
    }();
    return on;
}

void movie_playing(bool on)
{
    g_movies += on ? 1 : -1;
}

bool movie_active()
{
    return g_movies.load() > 0;
}

bool widescreen_now()
{
    return widescreen() && !g_2d_screens.load() && !movie_active();
}

} // namespace ps2

// IMOQ_Decomp's syshelper.cpp (ccSetViewScreenClipMatrix): the horizontal screen scale that
// widens the 3D view for 16:9.
extern "C" float PC_WidescreenScale(void)
{
    return ps2::widescreen() && !g_2d_screens.load() ? 0.75f : 1.0f;
}

// IMOQ_Decomp's sysview.cpp (SetLayerScreen, SetFrame, PC_LayerFullWidth): the same for 2D
// layers; IMOQ_WS_2D=0 leaves 2D uncompressed (stretched), for comparison.
extern "C" float PC_Widescreen2DScale(void)
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_WS_2D");
        return e && e[0] == '0';
    }();
    return off ? 1.0f : PC_WidescreenScale();
}

// The HUD scale (--hud-scale, IMOQ_HUD_SCALE: 0.4 to 1), which port/game/hud_scale.cpp draws
// with. The overlay's ` menu changes it while the game runs; the game takes it up as it next
// draws the HUD.
namespace {
std::atomic<float> g_hud_scale { -1.0f };

float clamp_hud(float s)
{
    return s < 0.4f ? 0.4f : s > 1.0f ? 1.0f : s;
}
} // namespace

extern "C" float imoq_hud_scale(void)
{
    float s = g_hud_scale.load(std::memory_order_relaxed);
    if (s < 0.0f) {
        const char* e = std::getenv("IMOQ_HUD_SCALE");
        s = clamp_hud(e && *e ? static_cast<float>(std::atof(e)) : 1.0f);
        g_hud_scale.store(s, std::memory_order_relaxed);
    }
    return s;
}

extern "C" void imoq_set_hud_scale(float s)
{
    g_hud_scale.store(clamp_hud(s), std::memory_order_relaxed);
}

// IMOQ_Decomp's mother.cpp (ccLoadOverlay): the module in overlay slot 1 decides the layout.
extern "C" void PC_OverlayLoaded(int num, const char* fn)
{
    if (num == 1 && fn) {
        g_2d_screens = std::strstr(fn, "TOPPAGE") || std::strstr(fn, "DESKTOP");
    }
}
