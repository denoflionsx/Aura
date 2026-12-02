#ifndef TOWN06_H
#define TOWN06_H

#include "source/roottown.h"

class CLOUD;
class ccEff;

// Mutation's sixth root town. Its members follow ROOTTOWN05's; the constructor
// sets only bg2.
class ROOTTOWN06 : public ROOTTOWN {
public:
    /* 0x1B4 */ ccLayer* mapBaseLayer;
    /* 0x1B8 */ ccLayer* fullMapLayer;
    /* 0x1BC */ ccAnm* waterAnm[3];
    /* 0x1C8 */ ccTexChunkDesc desc;
    /* 0x1E0 */ ccTexChunk* texChunk;
    /* 0x1E4 */ class CLOUD* cloud[25];
    /* 0x248 */ ccEff* LensFlare[6];
    /* 0x260 */ ccStream* effccs;
    /* 0x264 */ ccClump* bg2[5];

    ROOTTOWN06();
    ~ROOTTOWN06();
    void Draw();
    void DrawBG();
    void DrawObj();
    void DrawObj2();
    void DrawFloor();
    void DrawMap();
}; /* size 0x278 */

#endif
