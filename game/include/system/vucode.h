#ifndef SYSTEM_VUCODE_H
#define SYSTEM_VUCODE_H

// VU0 / VU1 microprogram entry point symbols defined by src/system/ccInitDL.dsm
extern unsigned int ccInitDL_dsmS __attribute__((section(".vudata")));
extern unsigned int ccInitDL_dsmE __attribute__((section(".vudata")));
extern unsigned int mcVu0_Top __attribute__((section(".vudata")));

#ifdef __EMSCRIPTEN__
// The web build: wasm objects have no absolute symbols, so the entry points are constants
// (CMakeLists.txt generates vu_entry_points.h from port/game/vu_entry_points.txt).
#include "vu_entry_points.h"
#else
extern unsigned int mc01_Start00[];
extern unsigned int mc01_Start01[];
extern unsigned int mc02_Start00[];
extern unsigned int mc02_Start01[];
extern unsigned int mc_SetObjParam[];
extern unsigned int mc_SetMatrix[];
extern unsigned int mc_DrawTriFast[];
extern unsigned int mc_DrawTriSFast[];
extern unsigned int mc_DrawTriL[];
extern unsigned int mc_DrawTriLC[];
extern unsigned int mc03_SetParam[];
extern unsigned int mc0_CheckBoundingBox[];
extern unsigned int mc_DrawEff[];

extern unsigned int mc03b_DrawModel0[];
extern unsigned int mc03b_DrawModel1[];
extern unsigned int mc03m_DrawModel0[];
extern unsigned int mc03m_DrawModel1[];

extern unsigned int mc0_CheckBoundingBoxShadow[];
extern unsigned int mc_DrawShadow1[];
extern unsigned int mc_DrawShadow2[];
extern unsigned int mc_DrawShadow3[];
#endif

#endif
