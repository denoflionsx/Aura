// Dynamic timestep & fixed-tick accumulator API for native high-FPS gameplay.
// C and C++98 compatible: game/ sources include this directly.
#ifndef PC_TIMESTEP_H
#define PC_TIMESTEP_H

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

// Advance timestep accumulators at the top of each rendered game frame (ccSystem::Ctrl).
// frameRate is the game's PS2 field divider (1 = 59.94 Hz, 2 = 29.97 Hz, etc.).
void PC_TimestepAdvance(int frameRate);

// 1 when dynamic timestep is active for the current frame; 0 in classic/deterministic/movie mode.
int PC_DynamicTimestepActive(void);
// Live query before sceGsSyncV so ccSystem::Ctrl matches host pacing on mode/movie transitions.
int PC_DynamicTimestepWanted(void);

// Frame delta in nominal PS2 game frames (1.0f at nominal rate, 0.25f at 120 Hz in 30 Hz mode; 1.0f when off).
float PC_DtScale(void);
// Frame delta in 59.94 Hz NTSC fields (1.0f at 60 Hz, 0.5f at 120 Hz).
float PC_Dt60(void);

// Context-aware delta for shared helpers: PC_DtScale() at render rate, 1.0f inside fixed-tick scopes/fibers.
float PC_ActiveDt(void);
void PC_PushFixedDt(void);
void PC_PopFixedDt(void);
// Sets how many fixed-dt scopes are open; returns how many were.
int PC_SwapFixedDtDepth(int depth);
void PC_SetFiberFixedDt(int on);
int PC_FiberFixedDt(void);
// 1 inside a fixed fiber or a PcFixedDtScope.
int PC_InFixedDtScope(void);

// Nominal PS2 game ticks (0..4; 1 when off) and 59.94 Hz vblank ticks due this frame.
int PC_FixedTicks(void);
static inline int PC_IsFixedTick(void) { return PC_FixedTicks() > 0; }
int PC_VBlankTicks(void);

// Monotonic rendered-frame and fixed-tick counters.
unsigned int PC_RenderFrameCount(void);
unsigned int PC_FixedTickCount(void);
// How far the rendered frame is into the current tick, [0, 1): tick count + phase is game time in ticks (0 when off).
float PC_TickPhase(void);

// Edge accumulator so CC_TH_FIXED fibers never miss single-frame button presses at >30 Hz.
void PC_PadAccumEdge(int port, unsigned int push);
unsigned int PC_PadFixedPush(int port);
void PC_PadClearFixedEdges(void);

// Cutscene PCM audio clock (48 kHz stereo frames) for non-blocking A/V sync in ccStream::PlaySceneMain.
int PC_PcmClockActive(void);
unsigned int PC_PcmQueuedFrames(void);

// Framerate-independent exponential smoothing equivalent of `x += (target - x) * k` per nominal frame.
static inline float PC_DampFactor(float k, float dt)
{
    if (dt == 1.0f || k <= 0.0f || k >= 1.0f) return k;
    return 1.0f - powf(1.0f - k, dt);
}

// Carry fractional increments across high-FPS frames for integer/BAM counters.
static inline int PC_StepFrac(float delta, float* rem)
{
    float v = *rem + delta;
    int step = (int)v;
    *rem = v - (float)step;
    return step;
}

// A scroll offset past 1.0: classic restarts at 0 (retail); the dynamic timestep keeps the remainder.
static inline float PC_WrapUV(float x)
{
    return PC_DynamicTimestepActive() ? x - 1.0f : 0.0f;
}

// A fade that starts below 0 so its first tick lands on 0 draws as 0 until then (as a GS alpha, -24 is 232).
static inline int PC_DrawAlpha(int a)
{
    return (a < 0 && PC_DynamicTimestepActive()) ? 0 : a;
}

#ifdef __cplusplus
}

// RAII scope forcing PC_ActiveDt() == 1.0f while executing fixed-tick logic blocks.
struct PcFixedDtScope {
    PcFixedDtScope() { PC_PushFixedDt(); }
    ~PcFixedDtScope() { PC_PopFixedDt(); }
};

// RAII scope giving PC_ActiveDt() the rendered frame's delta again inside a PcFixedDtScope, for a step that is
// also taken on the frames between ticks.
struct PcRenderDtScope {
    int saved;
    PcRenderDtScope() : saved(PC_SwapFixedDtDepth(0)) {}
    ~PcRenderDtScope() { PC_SwapFixedDtDepth(saved); }
};
#endif

#endif
