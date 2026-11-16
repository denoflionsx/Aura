// PC shim: the decomp's own "stdlib.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define STDLIB_H
#include <stdlib.h>

#ifdef PC_PORT
// The game's heap must be DMA-addressable; see port/ps2/runtime_symbols.cpp.
#ifdef __cplusplus
extern "C" {
#endif
void* ps2_malloc(size_t n);
void ps2_free(void* p);
#ifdef __cplusplus
}
#endif
#define malloc(n) ps2_malloc(n)
#define free(p) ps2_free(p)

// newlib's only abs is int abs(int); glibc's C++ overloads make unsigned arguments ambiguous.
static inline int ps2_abs(int x)
{
    return x < 0 ? -x : x;
}
#define abs(x) ps2_abs(x)
#endif
