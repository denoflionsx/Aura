// Host-side dynamic timestep engine and fixed-tick accumulators.
#pragma once

#include <cstdint>

namespace ps2 {

constexpr double kNtscFieldHz = 60000.0 / 1001.0;

// The shortest frame measured (4000 Hz): the host never runs faster, or the game would run fast.
constexpr double kMinDtSec = 0.00025;

struct TimestepState {
    bool active = false;
    bool has_prev = false;
    double game_accum = 0.0;
    double vblank_accum = 0.0;
    float dt_scale = 1.0f;
    float dt_60 = 2.0f;
    int fixed_ticks = 1;
    int vblank_ticks = 2;
    uint32_t render_frame = 0;
    uint32_t fixed_tick_count = 0;
    // How far into the current tick this frame is, [0, 1); 0 when off.
    float tick_phase = 0.0f;
};

// Pure accumulator step (used by PC_TimestepAdvance and unit-tested directly by selftest).
void timestep_step(TimestepState& st, double dt_sec, int frame_rate, bool dynamic_enabled);

// True when the live runtime should run in native dynamic-timestep mode right now.
bool timestep_dynamic_enabled();

// Simulated FPS from IMOQ_SIM_FPS (0.0 when unset — real wall-clock delta is used).
double timestep_sim_fps();

// Exchanges the current fiber's packed fixed-dt state (bit 0: fiber fixed flag, bits 1..: scope depth).
// Saved and restored across EE kernel fiber switches and interrupt handlers so state never leaks between fibers.
int timestep_fiber_exchange(int state);

} // namespace ps2
