#ifndef RINGBUFF_H
#define RINGBUFF_H

#include "types.h"

struct BlockInfo {
    usize size;
    char* adrs;
    volatile u8 state;
};

class ccRingBufferTh {
public:
    usize blockSize = 0;
    u8 buffType = 0;

    ccRingBufferTh() = default;
    ccRingBufferTh(const ccRingBufferTh&) = delete;
    ccRingBufferTh& operator=(const ccRingBufferTh&) = delete;
    ~ccRingBufferTh();
    void OpenDataSize(void* address, usize size);
    void OpenBufferData(void* address, usize size, usize block_size);
    void OpenBuffer(usize block_size, usize count);
    void OpenBuffer(void* address, usize block_size, usize count);
    void CloseBuffer();
    bool CheckCancelWriteBlock() const
    {
        return exitWrite;
    }

    void EndWriteBlock();
    usize CheckWriteBlock(char** address);
    void SetWriteBlock(usize size);
    void CancelReadBlock();
    void EndReadBlock();
    usize CheckReadBlock(char** address);
    void SetReadBlock(usize size);
    void* GetReadPointer() const;
    usize GetBlockSize() const
    {
        return blockSize;
    }

    void SetReadPointer(void* address);
    u8 ReadU8();
    u16 ReadU16();
    s16 ReadS16();
    u32 ReadU32();
    s32 ReadS32();
    float ReadFloat();
    void ReadStruct(void* data, usize size);
    void ReadPadding(usize alignment);

private:
    usize buffSize = 0;
    char* buffAdrs = nullptr;
    bool buffMine = false;
    bool exitWrite = false;
    BlockInfo* wblock = nullptr;
    char* wbptr = nullptr;
    char* wbend = nullptr;
    BlockInfo* rblock = nullptr;
    char* rbptr = nullptr;
    char* rbend = nullptr;
    usize blockNum = 0;
    BlockInfo* blockInfo = nullptr;

    void AdvanceBlock(BlockInfo*& block) const;
};

class ccStreamReader : public ccRingBufferTh {
};

#endif
