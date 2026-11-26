#ifndef MWUTILS_PS2_H
#define MWUTILS_PS2_H

#include "ExceptionTables.h"

#ifdef __cplusplus
extern "C" {
#endif

// The typedef name is ours
typedef void (*StaticInitializer)(void);

// Linker symbols for the main program
extern StaticInitializer __static_init[];
extern StaticInitializer __static_init_end[];
extern ExceptionTableIndex __exception_table_start__[];
extern ExceptionTableIndex __exception_table_end__[];

void __initialize_cpp_rts(StaticInitializer* si_start, StaticInitializer* si_end, ExceptionTableIndex* et_start, ExceptionTableIndex* et_end);

void mwInit(void);
int mwBload(char* pFilePath, void* pAddress);
#ifdef DEBUG
#define mwOverlayNotifyToDebugger MWNotifyOverlayLoaded
void mwOverlayNotifyToDebugger(const void* pAddress);
#else
#define mwOverlayNotifyToDebugger(pAddress)
#endif

int mwLoadOverlay(char* pFilePath, void* pAddress);

#ifdef __cplusplus
}
#endif

#endif
