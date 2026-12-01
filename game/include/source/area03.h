#ifndef AREA03_H
#define AREA03_H

#include "libvu0.h"
#include "source/eventarea.h"

class EVENTAREA03 : public EVENTAREA {
public:
    /* 0x1C4 */ int cnt;
    /* 0x1C8 */ int flag;

    EVENTAREA03();
    ~EVENTAREA03();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
}; /* size 0x1cc */

// Event room 0x7E. It loads no scenery; drawing only sets the menu panel status.
class EVENTAREA03B : public EVENTAREA {
public:
    EVENTAREA03B();
    ~EVENTAREA03B();
    virtual void Draw();
}; /* size 0x1c4 */

#endif
