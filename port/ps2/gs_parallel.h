// GS backend: paraLLEl-GS (third_party/parallel-gs, Vulkan compute) draws instead of the
// port's own rasterizer. It is the default; IMOQ_GS_BACKEND=builtin (--gs-backend builtin)
// keeps the built-in renderer, which is also used when the backend library
// (parallel_gs.dll / libparallel_gs.so, next to the executable) or a Vulkan device is missing.
//
// The port's GS (gs.cpp) still parses every packet: it keeps the registers, CSR, SIGNAL/
// FINISH and image transfers the game sees. paraLLEl-GS is fed the same input stream (the
// records a GS capture holds) and its scanout is read back for the host to present.
//
// All calls come from the thread that runs GS commands (the parse thread), in order.
#pragma once

#include <cstdint>
#include <vector>

namespace gs::pgs {

enum Record { GIF = 1, PRIV = 2, PATH_END = 3, KICK = 4 };

// Reads IMOQ_GS_BACKEND, loads the backend library and creates the Vulkan device. Returns
// whether the backend is active.
bool init();
bool active();

// One input record: GIF data on `path`, a privileged register write ({reg, value}), the end
// of a path's transfer, or an XGKICK starting a PATH1 packet.
void record(int type, int path, const void* data, uint32_t bytes);

// A vblank: draws everything pending, scans out the display and starts reading it back.
void vsync();

// The newest frame read back (RGBA8, R in the low byte). False until one exists.
bool latest(std::vector<uint32_t>& rgba, int& width, int& height);

} // namespace gs::pgs
