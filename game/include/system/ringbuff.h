#ifndef RINGBUFF_H
#define RINGBUFF_H

#include "eekernel.h"

class BlockInfo {
public:
    /* 0x00 */ unsigned int size;
    /* 0x04 */ char* adrs;
    /* 0x08 */ volatile unsigned char state; // Shared between threads
}; /* size 0xc */
#ifndef PC_PORT
typedef char check_size_BlockInfo[sizeof(BlockInfo) == 0xc ? 1 : -1];
#endif

class ccRingBufferTh {
public:
    /* 0x00 */ unsigned int buffSize;
    /* 0x04 */ char* buffAdrs;
    /* 0x08 */ unsigned char buffType;
    /* 0x09 */ unsigned char buffMine;
    /* 0x0A */ char exitWrite;
    /* 0x0C */ BlockInfo* wblock;
    /* 0x10 */ char* wbptr;
    /* 0x14 */ char* wbend;
    /* 0x18 */ int wsema;
    /* 0x1C */ unsigned int wbyte;
    /* 0x20 */ BlockInfo* rblock;
    /* 0x24 */ char* rbptr;
    /* 0x28 */ char* rbend;
    /* 0x2C */ int rsema;
    /* 0x30 */ unsigned int rbyte;
    /* 0x34 */ unsigned int blockSize;
    /* 0x38 */ unsigned short blockNum;
    /* 0x3A */ signed short overCheck;
    /* 0x3C */ BlockInfo* blockInfo;

    ccRingBufferTh();
    ~ccRingBufferTh();
    void OpenData(void* adrs);
    void OpenDataSize(void* adrs, unsigned int size);
    void OpenBufferData(void* adrs, unsigned int size, unsigned int bsize);
    void OpenBuffer(unsigned int bsize, unsigned int bnum);
    void OpenBuffer(void* adrs, unsigned int bsize, unsigned int bnum);
    void CloseBuffer();
    void ResetBuffer();
    int CheckCancelWriteBlock();
    void EndWriteBlock();
    unsigned int CheckWriteBlock(char** wadrs);
    void SetWriteBlock(unsigned int wsize);
    void CancelReadBlock();
    void EndReadBlock();
    unsigned int CheckReadBlock(char** radrs);
    void SetReadBlock(unsigned int rsize);
    void* GetReadPointer();
    unsigned int GetBlockSize()
    {
        return blockSize;
    }

    void SetReadPointer(void* adrs);
    unsigned char ReadU8();
    unsigned short ReadU16();
    signed short ReadS16();
    unsigned int ReadU32();
    int ReadS32();
    float ReadFloat();
    void ReadStruct(void* data, unsigned int size);
    void ReadPadding(int val);

    void CreateSemas()
    {
        SemaParam sp;

        sp.currentCount = 1;
        sp.maxCount = 1;
        sp.initCount = 0;
        wsema = CreateSema(&sp);
        rsema = CreateSema(&sp);
    }
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccRingBufferTh[sizeof(ccRingBufferTh) == 0x40 ? 1 : -1];
#endif

class ccStreamReader : public ccRingBufferTh {
public:
    ccStreamReader();
    ~ccStreamReader();
    void SetStreamBuffer(void* adrs, int bsize, short bnum, short (*check)(), short flag);
    void SetDataAdrs(void* adrs);
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccStreamReader[sizeof(ccStreamReader) == 0x40 ? 1 : -1];
#endif

#endif
