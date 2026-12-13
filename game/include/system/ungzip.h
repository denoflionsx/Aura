#pragma once

#include "types.h"
#include <vector>

class ccRingBufferTh;

class ccUngzip {
public:
    ccUngzip(ccRingBufferTh& source, ccRingBufferTh& destination) : input(source), output(destination)
    {
    }

    void Decode();

private:
    ccRingBufferTh& input;
    ccRingBufferTh& output;
    std::vector<u8> window;

    void Write(const u8* data, usize size);
    void Decode_Gzip();
    void Decode_LZ4();
};
