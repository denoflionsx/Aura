#ifndef SYSTEM_VUCODE_H
#define SYSTEM_VUCODE_H

// Byte offsets in VU micro memory (ccInitDL.dsm).
enum {
    mc0_CheckBoundingBoxShadow = 0x0000,
    mc_SetMatrix = 0x0000,
    mc0_CheckBoundingBox = 0x00F8,
    mc_SetObjParam = 0x0110,
    mc01_Start00 = 0x0130,
    mc01_Start01 = 0x0170,
    mc_DrawTriFast = 0x0318,
    mc_DrawTriSFast = 0x07F0,
    mc02_Start00 = 0x0A08,
    mc02_Start01 = 0x0A40,
    mc_DrawTriL = 0x0AA0,
    mc_DrawTriLC = 0x0C08,
    mc03_SetParam = 0x2078,
    mc03b_DrawModel0 = 0x20C8,
    mc03b_DrawModel1 = 0x2198,
    mc03m_DrawModel0 = 0x26F0,
    mc03m_DrawModel1 = 0x27D0,
    mc_DrawEff = 0x2CA8,
    mc_DrawShadow1 = 0x2E90,
    mc_DrawShadow2 = 0x2F78,
    mc_DrawShadow3 = 0x3208,
};

#endif
