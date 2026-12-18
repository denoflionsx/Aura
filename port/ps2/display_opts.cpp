// Display options shared between the game engine and host: free-aspect widescreen (default ON)
// and automatic 4:3 fixed-aspect Ambient Mode framing for 2D screens, movies, Book of Ryu, and Staff Roll.
#include "host/settings.h"
#include "ps2/ps2.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

namespace {
std::atomic<int> g_movies { 0 };
std::atomic<bool> g_2d_screens { true };   // boots into DEMO.PRG
std::atomic<bool> g_book_fixed { false };
std::atomic<bool> g_staff_fixed { false };
std::atomic<bool> g_stream_3d { false };
std::atomic<float> g_window_aspect { 16.0f / 9.0f };
std::atomic<uint64_t> g_aspect_gen { 1 };

void set_flag(std::atomic<bool>& flag, int on)
{
    bool v = on != 0;
    if (flag.exchange(v, std::memory_order_relaxed) != v) g_aspect_gen.fetch_add(1, std::memory_order_release);
}
} // namespace

namespace ps2 {

bool widescreen() { return host::settings::get().aspect_mode != host::AspectMode::Ratio4x3; }
bool coop() { static const bool on = [] { const char* e = std::getenv("IMOQ_COOP"); return e && *e && *e != '0'; }(); return on; }
void movie_playing(bool on) { g_movies += on ? 1 : -1; g_aspect_gen.fetch_add(1, std::memory_order_release); }
bool movie_active() { return g_movies.load(std::memory_order_relaxed) > 0; }

bool fixed_aspect_now()
{
    if (movie_active()) return true;
    if (g_stream_3d.load(std::memory_order_relaxed)) return false;
    return g_2d_screens.load(std::memory_order_relaxed) || g_book_fixed.load(std::memory_order_relaxed) || g_staff_fixed.load(std::memory_order_relaxed);
}

bool server_mode()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_SERVER");
        return e && *e && *e != '0';
    }();
    return on;
}

bool widescreen_now() { return widescreen() && !fixed_aspect_now(); }

void set_window_aspect(float aspect)
{
    float clamped = std::clamp(aspect, 0.5f, 4.5f);
    if (std::fabs(clamped - g_window_aspect.load(std::memory_order_relaxed)) > 0.002f) {
        g_window_aspect.store(clamped, std::memory_order_relaxed);
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

float active_aspect()
{
    if (fixed_aspect_now()) return 4.0f / 3.0f;
    auto mode = host::settings::get().aspect_mode;
    if (mode == host::AspectMode::Ratio4x3) return 4.0f / 3.0f;
    if (mode == host::AspectMode::Ratio16x9) return 16.0f / 9.0f;
    return std::clamp(g_window_aspect.load(std::memory_order_relaxed), 4.0f / 3.0f, 4.0f);
}

} // namespace ps2

extern "C" {

// IMOQ_Decomp (libcc3d.cpp ccObj::Draw, ...): a dedicated server builds no display lists.
int PC_ServerMode(void)
{
    return ps2::server_mode() ? 1 : 0;
}

float PC_WidescreenScale(void)
{
    if (!ps2::widescreen_now()) return 1.0f;
    return std::clamp((4.0f / 3.0f) / std::max(ps2::active_aspect(), 0.5f), 0.25f, 1.0f);
}

float PC_Widescreen2DScale(void)
{
    static const bool off = [] { const char* e = std::getenv("IMOQ_WS_2D"); return e && e[0] == '0'; }();
    return off ? 1.0f : PC_WidescreenScale();
}

uint64_t PC_DisplayAspectGen(void) { return g_aspect_gen.load(std::memory_order_acquire) + host::settings::generation(); }
float imoq_hud_scale(void) { return host::settings::get().hud_scale; }
void imoq_set_hud_scale(float s) { auto cur = host::settings::get(); cur.hud_scale = s; host::settings::set(cur); }

void PC_OverlayLoaded(bool world)
{
    g_2d_screens.store(!world, std::memory_order_relaxed);
    g_book_fixed.store(false, std::memory_order_relaxed);
    g_staff_fixed.store(false, std::memory_order_relaxed);
    g_stream_3d.store(false, std::memory_order_relaxed);
    g_aspect_gen.fetch_add(1, std::memory_order_release);
}

void PC_SetBookFixedAspect(int on) { set_flag(g_book_fixed, on); }
void PC_SetStaffRollFixedAspect(int on) { set_flag(g_staff_fixed, on); }
void PC_SetStream3DOverride(int on) { set_flag(g_stream_3d, on); }

} // extern "C"
