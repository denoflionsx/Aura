// PC shim: the decomp's own "ctype.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define CTYPE_H
#include <ctype.h>
