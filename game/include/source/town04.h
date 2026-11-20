#ifndef TOWN04_H
#define TOWN04_H

#include "source/dungeon.h"
#include "source/roottown.h"

class CLOUD;
class LENSFLARE;

class ROOTTOWN04 : public ROOTTOWN {
public:
    /* 0x1B0 */ LENSFLARE* lensflare;
    /* 0x1B4 */ ccStream* effccs;
    /* 0x1B8 */ CLOUD* cloud[25];
    /* 0x21C */ ccClump* bg2[5];

    ROOTTOWN04();
    ~ROOTTOWN04();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x230 */
#ifndef PC_PORT
typedef char check_size_ROOTTOWN04[sizeof(ROOTTOWN04) == 0x230 ? 1 : -1];
#endif

#endif
