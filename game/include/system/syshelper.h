#ifndef SYSHELPER_H
#define SYSHELPER_H

#include "libvu0.h"
#include "system/search_result.h"

#include "types.h"

typedef char ccChunkName[30];
#define CHUNKNAME_ALIGN alignas(8)

class ccAnmIndex;
class ccChunkIndex;
class ccDummyPosRotChunk;

class ccChunkBasis {
public:
    /* 0x00 */ ccChunkIndex* index;
    /* 0x04 */ unsigned int adrsFlag : 1;
}; /* size 0x8 */

class alignas(16) ccChunkIndex {
public:
    char* path;
    char name[sizeof(ccChunkName) + 1];
    bool Pending;
    u16 ccstag;
    void* subst;
    ccChunkBasis* chunk;
    ccAnmIndex* anmIndex;

    // A decoded chunk may be empty. Only pending entries need a lookup.
    void Set_Chunk(ccChunkBasis* value)
    {
        chunk = value;
        Pending = false;
    }
};

class ccClumpChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccClumpChunk* next;
    /* 0x0C */ unsigned short objNum;
    /* 0x0E bit 0 */ unsigned short shadowCheckFlag : 1;
    /* 0x10 */ ccChunkIndex** objIndexTbl;
    /* 0x14 */ signed short* parentTbl;
}; /* size 0x18 */

class ccDummyPosChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccDummyPosChunk* next;
    /* 0x10 */ sceVu0FVECTOR pos;
}; /* size 0x20 */

class ccDummyPosRotChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccDummyPosRotChunk* next;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR rot;
}; /* size 0x30 */

class ccCoordChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccChunkIndex* parentIndex;
    /* 0x0C */ unsigned int succession;
}; /* size 0x10 */

class ccExtObjChunk : public ccCoordChunk {
public:
    /* 0x10 */ ccExtObjChunk* next;
    /* 0x14 */ ccChunkIndex* objIndex;
    /* 0x18 */ ccChunkIndex* modifierIndex;
    /* 0x1C */ ccChunkIndex* layerIndex;
    /* 0x20 */ ccChunkIndex* slayerIndex;
}; /* size 0x24 */

class ccSearchChunkName {
public:
    char name[sizeof(ccChunkName) + 1];
    bool flag;
};

int ccCmpChunkName(const char* name1, const char* name2);
void ccSetSearchChunkName(ccSearchChunkName& tmp, const char* name);
ccChunkIndex* ccGetExternalIndex(ccChunkIndex* index);
ccChunkIndex* ccGetExternalCCSIndex(ccChunkIndex* index);
ccChunkIndex* ccMatchIndex(const ccSearchChunkName& match, ccChunkIndex* index);
void ccRotate(float& rot, float rad);
int ccMatchStr(const char* sp, const char* p0);

#endif
