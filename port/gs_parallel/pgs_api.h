// C interface of the paraLLEl-GS backend library (parallel_gs.dll / libparallel_gs.so), which
// the game loads at run time (port/ps2/gs_parallel.cpp). Only plain C types cross it: the
// library carries its own C++ runtime.
//
// paraLLEl-GS is LGPLv3+; keeping it in a separate library lets anyone rebuild and replace it.
#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define PGS_API __declspec(dllexport)
#else
#define PGS_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PGS_API_VERSION 2

typedef void (*pgs_log_fn)(const char* line);

// Returns PGS_API_VERSION, so the loader can refuse a mismatched library.
PGS_API int pgs_api_version(void);

// Creates the Vulkan device. super_sampling: 1, 2, 4, 8 or 16. Returns 1 on success; `log`
// receives one line per message (warnings, errors, the chosen device). `pipeline_cache` (may
// be null) names a file of pipeline hints: shader variants compiled before rendering starts,
// and updated with any that rendering then had to compile (stutters).
PGS_API int pgs_init(int super_sampling, pgs_log_fn log, const char* pipeline_cache);

// One GS input record (as port/ps2/gs_parallel.h describes): 1 GIF data on `path`, 2 a
// privileged register write ({reg, value} as two uint64_t), 3 the end of a path's transfer,
// 4 an XGKICK starting a PATH1 packet.
PGS_API void pgs_record(int type, int path, const void* data, uint32_t bytes);

// A vblank: draws everything pending, scans out and starts reading the image back.
PGS_API void pgs_vsync(void);

// The newest frame read back (RGBA8, R in the low byte). Returns its pixel count and sets
// *width / *height, copying it into `dst` when `capacity` (pixels) is large enough; returns
// 0 while there is no frame yet.
PGS_API size_t pgs_latest(uint32_t* dst, size_t capacity, int* width, int* height);

#ifdef __cplusplus
}
#endif
