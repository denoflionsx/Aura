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
#ifndef PC_PORT
typedef char check_size_EVENTAREA03[sizeof(EVENTAREA03) == 0x1cc ? 1 : -1];
#endif

#endif
