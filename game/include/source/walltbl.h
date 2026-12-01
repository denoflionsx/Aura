#ifndef WALLTBL_H
#define WALLTBL_H

#include "source/filelib.h"

class WallData {
public:
    /* 0x00 */ const char* title;
    /* 0x04 */ int No;
    /* 0x08 */ ccFileList* Wall;
    /* 0x0C */ const char* name;
    /* 0x10 */ const char* AnmName;
    /* 0x14 */ const char* comment;
}; /* size 0x18 */

// Built-in wallpapers (WallTbl indexes). These are constants rather than DESKTOP-overlay
// data because new-game save setup reads them while that overlay is not loaded.
inline constexpr int ORIGINAL_WALL_1 = 49;
inline constexpr int ORIGINAL_WALL_2 = 50;
inline constexpr int ORIGINAL_WALL_3 = 51;
inline constexpr int MAX_WALL_NUM = ORIGINAL_WALL_1;
extern WallData WallTbl[];
int ccGetWallCount();

#endif
