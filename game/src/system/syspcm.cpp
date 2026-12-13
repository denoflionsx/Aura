#include "system/syspcm.h"
#include "system/libccs2.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "source/sndSYS.h"
#include "ccinterrupt.h"
#include "cchalt.h"
#include <cstring>

enum {
    PCM_START = 1,
    PCM_END = 2,
    PCM_CLOSE = 4,
};

ccPcmSound sysPcmSound;

static void Play_PCM(ccTscb* thread)
{
    sysPcmSound.PlayThread(thread);
}

ccPcmSound::~ccPcmSound()
{
    Close();
}

void ccPcmSound::Open(int voice)
{
    pcmTransStream = nullptr;
    filled = writeIndex = readIndex = 0;
    nextData = -1;
    buffer = static_cast<char*>(ccMemalign(0x80, BlockSize * BlockCount));
    Voice = voice;

    SemaParam options {};
    options.maxCount = BlockCount + 1;
    semaphore = CreateSema(&options);
    playback = ccStartThread(Play_PCM, 5, 0x800);
    playback->name = "PCM";
    playback->param[1] = 0;
    playback->mask |= 0x40;
}

void ccPcmSound::StartPlay()
{
    if (playback) {
        playback->param[1] |= PCM_START;
        SignalSema(semaphore);
    }
}

void ccPcmSound::NextData()
{
    if (playback) {
        int flags = DIntr();
        if (nextData < 0) {
            nextData = filled;
        }
        RestoreInterrupts(flags);
    }
}

void ccPcmSound::EndPlay()
{
    if (playback) {
        playback->param[1] |= PCM_END;
        SignalSema(semaphore);
    }
}

void ccPcmSound::Close()
{
    pcmTransStream = nullptr;
    if (playback) {
        playback->param[1] |= PCM_CLOSE;
        playback = nullptr;
        SignalSema(semaphore);
    }
}

void ccPcmSound::Read_Blocks(ccStreamReader& stream, u32 count, u32 words, bool play)
{
    if (!words || !count) {
        return;
    }
    if (words > SIZE_MAX / sizeof(u32) / count) {
        ccHalt();
    }
    usize size = static_cast<usize>(words) * sizeof(u32);
    if (!play || size > BlockSize || !playback) {
        stream.ReadStruct(nullptr, size * count);
        return;
    }

    for (u32 index = 0; index < count; ++index) {
        if (!playback || filled >= BlockCount) {
            stream.ReadStruct(nullptr, size);
            continue;
        }

        char* block = buffer + writeIndex * BlockSize;
        stream.ReadStruct(block, size);
        std::memset(block + size, 0, BlockSize - size);

        int flags = DIntr();
        writeIndex = (writeIndex + 1) % BlockCount;
        ++filled;
        RestoreInterrupts(flags);
        SignalSema(semaphore);
    }
}

void ccPcmSound::PlayThread(ccTscb* thread)
{
    sewordCmd(0x120, 0);
    u32 format[] = { BlockCount, 8 };
    Send_PCM(0x200, format, sizeof(format));
    bool playing = false;
    for (;;) {
        WaitSema(semaphore);
        auto flags = thread->param[1];
        thread->param[1] = 0;
        if (playing && (flags & (PCM_END | PCM_CLOSE))) {
            Send_PCM(0x240);
            playing = false;
        }
        else if (!playing && (flags & PCM_START) && !(flags & PCM_CLOSE)) {
            Send_PCM(0x230);
            playing = true;
        }
        if (flags & PCM_CLOSE) {
            break;
        }

        while (filled) {
            if (nextData == 0) {
                Send_PCM(0x260);
            }
            Send_PCM(0x220, buffer + readIndex * BlockSize, BlockSize);

            int previous = DIntr();
            readIndex = (readIndex + 1) % BlockCount;
            --filled;
            if (nextData >= 0) {
                --nextData;
            }
            RestoreInterrupts(previous);
        }
    }

    Send_PCM(0x210);
    DeleteSema(semaphore);
    semaphore = -1;
    ccFree(buffer);
    buffer = nullptr;
    ccDeleteThread(thread);
}
