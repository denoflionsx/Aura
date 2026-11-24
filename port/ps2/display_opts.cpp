// Display options shared between the game engine and host:
// - Free-aspect widescreen is ON by default (reads host/settings.h + live window aspect).
// - Fixed 4:3 screens (DEMO.PRG, TOPPAGE.PRG, DESKTOP.PRG, movies, Book of Ryu, Staff Roll) automatically
//   report fixed_aspect_now() = true so the Vulkan presenter frames them with Ambient Mode (or black bars).
// - Audio_control::SimplePlayStream (3D cutscenes inside DESKTOP.PRG) overrides fixed-aspect OFF.
#include "host/settings.h"
#include "ps2/ps2.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
std::atomic<int> g_movies { 0 };
std::atomic<bool> g_2d_screens { true };       // game boots into DEMO.PRG (title/boot screens)
std::atomic<bool> g_book_fixed { false };      // Book of Ryu (book.cpp)
std::atomic<bool> g_staff_fixed { false };     // Staff Roll (stfroll.cpp)
std::atomic<bool> g_stream_3d { false };       // Audio_control::SimplePlayStream override
std::atomic<float> g_window_aspect { 16.0f / 9.0f };
std::atomic<uint64_t> g_aspect_gen { 1 };
} // namespace

namespace ps2 {

bool widescreen()
{
    return host::settings::get().aspect_mode != host::AspectMode::Ratio4x3;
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
    g_aspect_gen.fetch_add(1, std::memory_order_release);
}

bool movie_active()
{
    return g_movies.load(std::memory_order_relaxed) > 0;
}

bool fixed_aspect_now()
{
    if (movie_active()) {
        return true;
    }
    if (g_stream_3d.load(std::memory_order_relaxed)) {
        return false; // Real-time 3D cutscene inside DESKTOP.PRG -> expand to free aspect!
    }
    return g_2d_screens.load(std::memory_order_relaxed)
        || g_book_fixed.load(std::memory_order_relaxed)
        || g_staff_fixed.load(std::memory_order_relaxed);
}

bool widescreen_now()
{
    return widescreen() && !fixed_aspect_now();
}

void set_window_aspect(float aspect)
{
    float clamped = std::clamp(aspect, 0.5f, 4.5f);
    float prev = g_window_aspect.load(std::memory_order_relaxed);
    if (std::fabs(clamped - prev) > 0.002f) {
        g_window_aspect.store(clamped, std::memory_order_relaxed);
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

float active_aspect()
{
    if (fixed_aspect_now()) {
        return 4.0f / 3.0f;
    }
    host::AspectMode mode = host::settings::get().aspect_mode;
    if (mode == host::AspectMode::Ratio4x3) {
        return 4.0f / 3.0f;
    }
    if (mode == host::AspectMode::Ratio16x9) {
        return 16.0f / 9.0f;
    }
    // FreeAspect: match live window aspect ratio (minimum 4:3 so narrow windows never crop horizontally)
    float wa = g_window_aspect.load(std::memory_order_relaxed);
    return std::clamp(wa, 4.0f / 3.0f, 4.0f);
}

} // namespace ps2

extern "C" {

// Horizontal projection & 2D scale relative to PS2's 4:3 frame: (4/3) / active_aspect.
// 1.0 at 4:3, 0.75 at 16:9, ~0.57 at 21:9, ~0.375 at 32:9.
float PC_WidescreenScale(void)
{
    if (!ps2::widescreen_now()) {
        return 1.0f;
    }
    float a = ps2::active_aspect();
    return std::clamp((4.0f / 3.0f) / std::max(a, 0.5f), 0.25f, 1.0f);
}

float PC_Widescreen2DScale(void)
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_WS_2D");
        return e && e[0] == '0';
    }();
    return off ? 1.0f : PC_WidescreenScale();
}

uint64_t PC_DisplayAspectGen(void)
{
    return g_aspect_gen.load(std::memory_order_acquire) + host::settings::generation();
}

float imoq_hud_scale(void)
{
    return host::settings::get().hud_scale;
}

void imoq_set_hud_scale(float s)
{
    host::RenderSettings cur = host::settings::get();
    cur.hud_scale = s;
    host::settings::set(cur);
}

void PC_OverlayLoaded(int num, const char* fn)
{
    if (num == 1 && fn) {
        bool is_2d = (std::strstr(fn, "DEMO") != nullptr)
            || (std::strstr(fn, "TOPPAGE") != nullptr)
            || (std::strstr(fn, "DESKTOP") != nullptr);
        g_2d_screens.store(is_2d, std::memory_order_relaxed);
        g_book_fixed.store(false, std::memory_order_relaxed);
        g_staff_fixed.store(false, std::memory_order_relaxed);
        g_stream_3d.store(false, std::memory_order_relaxed);
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

void PC_SetBookFixedAspect(int on)
{
    bool v = on != 0;
    if (g_book_fixed.exchange(v, std::memory_order_relaxed) != v) {
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

void PC_SetStaffRollFixedAspect(int on)
{
    bool v = on != 0;
    if (g_staff_fixed.exchange(v, std::memory_order_relaxed) != v) {
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

void PC_SetStream3DOverride(int on)
{
    bool v = on != 0;
    if (g_stream_3d.exchange(v, std::memory_order_relaxed) != v) {
        g_aspect_gen.fetch_add(1, std::memory_order_release);
    }
}

} // extern "C"
