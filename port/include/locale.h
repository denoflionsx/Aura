// PC shim: the decomp's own "locale.h" only declares the PS2 newlib subset.
// Forward to the host C library instead.
#pragma once
#define LOCALE_H
#include <locale.h>
