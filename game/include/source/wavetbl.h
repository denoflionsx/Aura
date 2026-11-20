#ifndef WAVETBL_H
#define WAVETBL_H

class WaveData {
public:
    /* 0x00 */ char* title;
    /* 0x04 */ int category;
    /* 0x08 */ int fieldType;
    /* 0x0C */ int bgNum;
    /* 0x10 */ char* comment;
    /* 0x14 */ int NO;
}; /* size 0x18 */

extern int MAX_WAVE_NUM;
extern WaveData Wave[];

#endif
