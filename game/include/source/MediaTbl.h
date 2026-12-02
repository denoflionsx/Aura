#ifndef MEDIATBL_H
#define MEDIATBL_H

class StrData {
public:
    /* 0x0 */ const char* name;
    /* 0x4 */ const char* comment; // The player shows the first two NUL-separated lines
    /* 0x8 */ int StrNum; // Playback stream number
}; /* size 0xc */

extern StrData Stream[];

int ccGetMovieCount();
int ccGetMovieClearVolume(int index);

#endif
