// Performance counters for the debug overlay (port/host/debug_overlay.cpp): totals since
// start, updated by the emulation threads with relaxed atomics and read by the host once
// per displayed frame, which turns them into rates.
#pragma once

#include <atomic>
#include <cstdint>

#if defined(__x86_64__)
#include <x86intrin.h>
#else
#include <chrono>
#endif

namespace ps2::perf {

// A cycle counter for timing (tsc_ns turns its ticks into nanoseconds): the TSC.
inline uint64_t cpu_ticks()
{
#if defined(__x86_64__)
    return __rdtsc();
#else
    // (no TSC, the web build: nanoseconds; tsc_ns calibrates whatever the tick is)
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
#endif
}

struct Counters {
    // EE (game) thread
    std::atomic<uint64_t> game_frames { 0 };    // buffer swaps
    std::atomic<uint64_t> ee_dma_wait_ns { 0 }; // waiting for the DMA thread (end of frame)
    std::atomic<uint64_t> ee_vsync_wait_ns { 0 };
    // DMA thread (display lists: VIF, VU1, GS packet parsing)
    std::atomic<uint64_t> dma_busy_ns { 0 };
    std::atomic<uint64_t> dma_chains { 0 };
    std::atomic<uint64_t> dma_raster_wait_ns { 0 }; // the DMA thread waiting for the rasterizer
    // VU1
    std::atomic<uint64_t> vu1_programs { 0 };
    std::atomic<uint64_t> vu1_pairs { 0 };
    std::atomic<uint64_t> vu1_ns { 0 };
    // GS packet parsing (GIF paths, XGKICK included), in TSC ticks (see tsc_ns)
    std::atomic<uint64_t> gif_ticks { 0 };
    std::atomic<uint64_t> parse_busy_ns { 0 };  // the GS parse thread running commands
    std::atomic<uint64_t> parse_full_ns { 0 };  // producers (DMA thread) waiting for queue space
    std::atomic<uint64_t> pgs_ns { 0 };         // inside paraLLEl-GS (records and vsyncs)
    std::atomic<uint64_t> gpu_ns { 0 };         // handing primitives to the GPU renderer (gs_gpu.h), on the parse thread
    // GS
    std::atomic<uint64_t> prims { 0 };          // primitives queued for drawing
    std::atomic<uint64_t> batches { 0 };
    std::atomic<uint64_t> dep_batches { 0 };    // batches that had to wait for an earlier one
    std::atomic<uint64_t> tex_decodes { 0 };
    std::atomic<uint64_t> uploads { 0 };        // host -> local transfers
    std::atomic<uint64_t> uploads_queued { 0 }; // of which queued behind drawing
    std::atomic<uint64_t> raster_busy_ns { 0 }; // summed over raster threads
    std::atomic<uint64_t> pixels { 0 };         // shaded pixels (only while counting is on)
    std::atomic<int> raster_threads { 0 };
};

Counters& counters();

// Per-pixel counting costs a little; the overlay turns it on while it is shown.
extern std::atomic<bool> g_count_pixels;

// Nanoseconds per TSC tick, measured once.
double tsc_ns();

inline void add(std::atomic<uint64_t>& c, uint64_t v)
{
    c.fetch_add(v, std::memory_order_relaxed);
}

} // namespace ps2::perf
