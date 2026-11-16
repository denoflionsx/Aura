// PC shim: the decomp's own "stdio.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define STDIO_H
#include <stdio.h>
