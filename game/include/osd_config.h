/*
 * PS2DEV Open Source Project.
 * Licenced under Academic Free License version 2.0.
 * See licenses/AFL-2.0.txt.
 */
#ifndef OSD_CONFIG_H
#define OSD_CONFIG_H

typedef struct {
    /* 0x00 bit 0 */ unsigned int spdifMode : 1;
    /* 0x00 bit 1 */ unsigned int screenType : 2;
    /* 0x00 bit 3 */ unsigned int videoOutput : 1;
    /* 0x00 bit 4 */ unsigned int japLanguage : 1;
    /* 0x00 bit 5 */ unsigned int ps1drvConfig : 8;
    /* 0x00 bit 13 */ unsigned int version : 3;
    /* 0x00 bit 16 */ unsigned int language : 5;
    /* 0x00 bit 21 */ unsigned int timezoneOffset : 11;
} ConfigParam; /* size 0x4 */

#ifdef __cplusplus
extern "C" {
#endif
void GetOsdConfigParam(ConfigParam* config);
void SetOsdConfigParam(ConfigParam* config);
#ifdef __cplusplus
}
#endif

#endif
