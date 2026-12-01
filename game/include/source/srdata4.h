#ifndef SRDATA4_H
#define SRDATA4_H

struct StfRoll4Text {
    /* 0x0 */ float x;
    /* 0x4 */ float y;
    /* 0x8 */ const char* str;
}; /* size 0xc */

extern StfRoll4Text stfRoll4Credits[221];
extern StfRoll4Text stfRoll4EndMsg[3];

#endif
