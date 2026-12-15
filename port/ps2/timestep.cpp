// Dynamic timestep & fixed-tick accumulator implementation.
#include "ps2/timestep.h"
#include "include/pc_timestep.h"

#include "host/settings.h"
#include "ps2/clock.h"
#include "ps2/ps2.h"
#include "render/scene_capture.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ps2 {

namespace {

TimestepState g_ts;
std::atomic<uint32_t> g_fixed_tick_count { 0 };
std::chrono::steady_clock::time_point g_prev_time;
int g_fixed_dt_depth = 0;
bool g_fiber_fixed_dt = false;
unsigned int g_pad_fixed_push[2] = {};

// Clamping dt avoids tunneling or huge jumps after loading stalls, window drags, or breakpoints.
constexpr double kMaxDtSec = 0.1;     // 10 Hz floor
constexpr int kMaxFixedTicks = 4;
constexpr int kMaxVBlankTicks = 8;

// A tick falls due kTickSnap early, so a render rate that is a whole multiple of the tick rate does not sit on
// the boundary, where timestamp jitter would decide each tick's frame.
constexpr double kTickSnap = 0.02;

int advance_accum(double& accum, double delta, int max_ticks)
{
    accum += delta;
    int ticks = static_cast<int>(std::floor(accum + kTickSnap));
    if (ticks > max_ticks) {
        accum = 0.0;
        return max_ticks;
    }
    accum -= static_cast<double>(ticks);
    return ticks;
}

} // namespace

void timestep_step(TimestepState& st, double dt_sec, int frame_rate, bool dynamic_enabled)
{
    int fr = std::clamp(frame_rate, 1, 4);
    st.render_frame++;

    if (!dynamic_enabled) {
        st.active = false;
        st.has_prev = false;
        st.game_accum = 0.0;
        st.vblank_accum = 0.0;
        st.dt_scale = 1.0f;
        st.dt_60 = static_cast<float>(fr);
        st.fixed_ticks = 1;
        st.vblank_ticks = fr;
        st.fixed_tick_count += 1;
        st.tick_phase = 0.0f;
        return;
    }

    const double nominal_hz = kNtscFieldHz / static_cast<double>(fr);
    if (!st.has_prev) {
        // First frame after boot or returning from movie/classic starts cleanly at 1 nominal tick.
        st.has_prev = true;
        dt_sec = 1.0 / nominal_hz;
    } else {
        // No more time than the ticks one frame may carry.
        const double max_dt = std::min(kMaxDtSec, static_cast<double>(kMaxFixedTicks) / nominal_hz);
        dt_sec = std::clamp(dt_sec, kMinDtSec, max_dt);
    }

    st.active = true;
    const double dt_game = dt_sec * nominal_hz;
    const double dt_field = dt_sec * kNtscFieldHz;
    st.dt_scale = static_cast<float>(dt_game);
    st.dt_60 = static_cast<float>(dt_field);
    st.fixed_ticks = advance_accum(st.game_accum, dt_game, kMaxFixedTicks);
    st.fixed_tick_count += static_cast<uint32_t>(st.fixed_ticks);
    st.vblank_ticks = advance_accum(st.vblank_accum, dt_field, kMaxVBlankTicks);
    // Kept under 1 as a float too.
    st.tick_phase = static_cast<float>(std::clamp(st.game_accum + kTickSnap, 0.0, 0.999999));
}

double timestep_sim_fps()
{
    static const double fps = [] {
        const char* e = std::getenv("IMOQ_SIM_FPS");
        if (!e || !*e) return 0.0;
        constexpr double kMinSimFps = 5.0;
        constexpr double kMaxSimFps = 1.0 / kMinDtSec;
        char* end = nullptr;
        double v = std::strtod(e, &end);
        if (end == e || *end != '\0' || !(v >= kMinSimFps && v <= kMaxSimFps)) {
            std::fprintf(stderr, "[timestep] ignoring invalid --sim-fps / IMOQ_SIM_FPS '%s' (expected %.0f..%.0f)\n",
                e, kMinSimFps, kMaxSimFps);
            return 0.0;
        }
        return v;
    }();
    return fps;
}

bool timestep_dynamic_enabled()
{
    return !deterministic() && !movie_active() && host::settings::get().dynamic_timestep;
}

int timestep_fiber_exchange(int state)
{
    int prev = (g_fixed_dt_depth << 1) | (g_fiber_fixed_dt ? 1 : 0);
    g_fiber_fixed_dt = (state & 1) != 0;
    int depth = state >> 1;
    g_fixed_dt_depth = depth > 0 ? depth : 0;
    return prev;
}

} // namespace ps2

extern "C" {

void PC_TimestepAdvance(int frameRate)
{
    const bool dyn = ps2::timestep_dynamic_enabled();
    double dt_sec = 0.0;
    if (dyn) {
        double sim_fps = ps2::timestep_sim_fps();
        if (sim_fps > 0.0) {
            dt_sec = 1.0 / sim_fps;
            // In simulated-FPS mode, even the first frame uses exact 1/sim_fps so multi-FPS runs match.
            ps2::g_ts.has_prev = true;
        } else {
            auto now = std::chrono::steady_clock::now();
            if (render::picture_held()) {
                // A held picture (a seamless room change): its unseen frames run unpaced (main.cpp),
                // each a whole game tick, so the change's fades and waits take as few as they can.
                dt_sec = std::clamp(frameRate, 1, 4) / ps2::kNtscFieldHz;
            }
            else if (ps2::g_ts.has_prev) {
                dt_sec = std::chrono::duration<double>(now - ps2::g_prev_time).count();
            }
            ps2::g_prev_time = now;
        }
    }
    ps2::g_fixed_dt_depth = 0;
    ps2::g_fiber_fixed_dt = false;
    ps2::timestep_step(ps2::g_ts, dt_sec, frameRate, dyn);
    ps2::g_fixed_tick_count.store(ps2::g_ts.fixed_tick_count, std::memory_order_relaxed);
}

int PC_DynamicTimestepActive(void) { return ps2::g_ts.active ? 1 : 0; }
int PC_DynamicTimestepWanted(void) { return ps2::timestep_dynamic_enabled() ? 1 : 0; }
float PC_DtScale(void) { return ps2::g_ts.dt_scale; }
float PC_Dt60(void) { return ps2::g_ts.dt_60; }
float PC_ActiveDt(void) { return PC_InFixedDtScope() ? 1.0f : ps2::g_ts.dt_scale; }
void PC_PushFixedDt(void) { ps2::g_fixed_dt_depth++; }
void PC_PopFixedDt(void) { if (ps2::g_fixed_dt_depth > 0) ps2::g_fixed_dt_depth--; }
int PC_SwapFixedDtDepth(int depth)
{
    int old = ps2::g_fixed_dt_depth;
    ps2::g_fixed_dt_depth = depth > 0 ? depth : 0;
    return old;
}
void PC_SetFiberFixedDt(int on) { ps2::g_fiber_fixed_dt = (on != 0); }
int PC_FiberFixedDt(void) { return ps2::g_fiber_fixed_dt ? 1 : 0; }
int PC_InFixedDtScope(void) { return (ps2::g_fiber_fixed_dt || ps2::g_fixed_dt_depth > 0) ? 1 : 0; }
float PC_TickPhase(void) { return ps2::g_ts.tick_phase; }
int PC_FixedTicks(void) { return ps2::g_ts.fixed_ticks; }
int PC_VBlankTicks(void) { return ps2::g_ts.vblank_ticks; }
unsigned int PC_RenderFrameCount(void) { return ps2::g_ts.render_frame; }
unsigned int PC_FixedTickCount(void) { return ps2::g_fixed_tick_count.load(std::memory_order_relaxed); }

void PC_PadAccumEdge(int port, unsigned int push)
{
    if (port >= 0 && port <= 1) ps2::g_pad_fixed_push[port] |= push;
}

unsigned int PC_PadFixedPush(int port)
{
    return (port >= 0 && port <= 1) ? ps2::g_pad_fixed_push[port] : 0;
}

void PC_PadClearFixedEdges(void)
{
    ps2::g_pad_fixed_push[0] = ps2::g_pad_fixed_push[1] = 0;
}

} // extern "C"
