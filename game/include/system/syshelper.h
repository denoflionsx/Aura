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

class ccChunkIndex {
public:
    /* 0x00 */ char* path;
    /* 0x08 */ ccChunkName name CHUNKNAME_ALIGN;
    /* 0x26 */ unsigned short ccstag;
    /* 0x28 */ void* subst;
    /* 0x2C */ ccChunkBasis* chunk;
    /* 0x30 */ ccAnmIndex* anmIndex;
} __attribute__((aligned(16))); /* sizeof = 0x40 */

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
    /* 0x00 */ ccChunkName name CHUNKNAME_ALIGN;
    /* 0x1E */ unsigned char flag; // Name has a ? or * wildcard
}; /* sizeof = 0x20 */

int ccCmpChunkName(const char* name1, const char* name2);
int ccCmpChunkPathName(const char* cpath, const char* cname, ccChunkIndex* index, int flag);
void ccSetSearchChunkName(ccSearchChunkName& tmp, const char* name);
ccChunkIndex* ccGetExternalIndex(const ccChunkIndex* index);
ccChunkIndex* ccGetExternalCCSIndex(const ccChunkIndex* index);
ccChunkIndex* ccMatchIndex(const ccSearchChunkName& match, const ccChunkIndex* index);
void ccRotate(float& rot, float rad);
int ccMatchStr(const char* sp, const char* p0);

#endif
