// Force-included into every translation unit that sees the PS2 headers (game, port, self test):
// name clashes between the PS2 SDK/decomp and host system headers.
#pragma once

// These EE kernel calls share their names with kernel32 functions; renaming
// them keeps the game's calls (and our definitions) off the Win32 symbols.
// Applied on every host so all builds behave the same.

#define CreateThread ee_CreateThread
#define TerminateThread ee_TerminateThread
#define GetThreadId ee_GetThreadId
#define SuspendThread ee_SuspendThread
#define ResumeThread ee_ResumeThread

// glibc's <sys/types.h> defines u_long and ulong as unsigned long; the decomp defines both as
// its own 64-bit types. Pull the host header in first with glibc's names moved aside.
#if defined(__linux__)
#define u_long glibc_u_long
#define ulong glibc_ulong
#include <sys/types.h>
#undef u_long
#undef ulong
#define PC_HOST_SYS_TYPES 1 // the SDK's eetypes.h: define u_long and the rest even so
#endif
