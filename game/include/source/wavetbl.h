#ifndef WAVETBL_H
#define WAVETBL_H

class WaveData {
public:
    /* 0x00 */ const char* title;
    /* 0x04 */ int category;
    /* 0x08 */ int fieldType;
    /* 0x0C */ int bgNum;
    /* 0x10 */ const char* comment;
    /* 0x14 */ int NO;
}; /* size 0x18 */

// The entry count below the list terminator; MAX_WAVE_NUM stays the original track's index.
extern int MAX_WAVE_LIST_NUM;
// Constant, not overlay data: new-game save setup reads it outside the DESKTOP overlay.
inline constexpr int MAX_WAVE_NUM = 50;
extern WaveData Wave[];

#endif
