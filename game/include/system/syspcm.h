#pragma once

#include "types.h"

class ccTscb;
class ccStreamReader;

class ccPcmSound {
public:
    int Voice = 0;

    ~ccPcmSound();
    void Open(int voice);
    void StartPlay();
    void NextData();
    void EndPlay();
    void Close();
    void Read_Blocks(ccStreamReader& stream, u32 count, u32 words, bool play);
    void PlayThread(ccTscb* thread);

private:
    static constexpr int BlockCount = 256;
    static constexpr usize BlockSize = 1024;

    char* buffer = nullptr;
    ccTscb* playback = nullptr;
    int semaphore = -1;
    int filled = 0;
    int writeIndex = 0;
    int readIndex = 0;
    int nextData = -1;
};

extern ccPcmSound sysPcmSound;
