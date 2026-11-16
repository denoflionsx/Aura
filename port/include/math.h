// PC shim: the decomp's own "math.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define MATH_H
#include <math.h>
