// PC shim: the decomp's own "string.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define STRING_H
#include <string.h>

// Non-standard newlib extensions the game uses.
#ifdef __cplusplus
extern "C" {
#endif
char* strupr(char* s);
char* strlwr(char* s);
#ifdef __cplusplus
}
#endif
