#include "cchalt.h"
#include "system/ringbuff.h"
#include "system/ungzip.h"
#include <algorithm>
#include <cstring>
#include <miniz.h>

void ccUngzip::Decode()
{
    const u16 magic = input.ReadU16();
    if (magic == 0x8B1F || magic == 0x9E1F) {
        Decode_Gzip();
    }
    else if (magic == 0x2204 && input.ReadU16() == 0x184D) {
        Decode_LZ4();
    }
    else {
        ccHalt();
    }
    output.EndWriteBlock();
    input.CancelReadBlock();
    input.EndReadBlock();
}

void ccUngzip::Write(const u8* data, usize size)
{
    while (size && !output.CheckCancelWriteBlock()) {
        char* destination;
        const usize count = std::min(size, output.CheckWriteBlock(&destination));
        std::memcpy(destination, data, count);
        output.SetWriteBlock(count);
        data += count;
        size -= count;
    }
}

void ccUngzip::Decode_Gzip()
{
    if (input.ReadU8() != 8) {
        ccHalt();
    }
    const u8 flags = input.ReadU8();
    input.ReadStruct(nullptr, 6);
    if (flags & 4) {
        input.ReadStruct(nullptr, input.ReadU16());
    }
    for (u8 field : { 8, 16 }) {
        if (flags & field) {
            while (input.ReadU8()) {
            }
        }
    }
    if (flags & 2) {
        input.ReadStruct(nullptr, 2);
    }

    tinfl_decompressor decoder;
    tinfl_init(&decoder);
    window.resize(TINFL_LZ_DICT_SIZE);
    usize offset = 0;
    while (!output.CheckCancelWriteBlock()) {
        char* source;
        usize consumed = input.CheckReadBlock(&source);
        if (!consumed) {
            ccHalt();
        }
        usize written = window.size() - offset;
        const auto status = tinfl_decompress(
            &decoder, reinterpret_cast<const u8*>(source), &consumed, window.data(), window.data() + offset, &written, TINFL_FLAG_HAS_MORE_INPUT
        );
        if (status < 0 || (!consumed && !written && status != TINFL_STATUS_DONE)) {
            ccHalt();
        }
        input.SetReadBlock(consumed);
        Write(window.data() + offset, written);
        if (status == TINFL_STATUS_DONE) {
            return;
        }
        offset = (offset + written) % window.size();
    }
}

void ccUngzip::Decode_LZ4()
{
    const u8 flags = input.ReadU8();
    const u8 size_code = (input.ReadU8() >> 4) & 7;
    if ((flags >> 6) != 1 || size_code < 4) {
        ccHalt();
    }
    const usize limit = usize{1} << (8 + size_code * 2);
    if (flags & 8) {
        input.ReadStruct(nullptr, 8);
    }
    if (flags & 1) {
        input.ReadStruct(nullptr, 4);
    }
    input.ReadU8(); // Header checksum.

    usize history = 0;
    while (!output.CheckCancelWriteBlock()) {
        const u32 header = input.ReadU32();
        if (!header) {
            return;
        }
        usize remaining = header & 0x7FFFFFFF;
        if (remaining > limit) {
            ccHalt();
        }
        window.resize(history + limit);
        usize position = history;
        if (header & 0x80000000) {
            input.ReadStruct(window.data() + position, remaining);
            position += remaining;
            remaining = 0;
        }
        auto length = [&](usize count) {
            if (count == 15) {
                u8 extra;
                do {
                    if (!remaining) {
                        ccHalt();
                    }
                    extra = input.ReadU8();
                    --remaining;
                    count += extra;
                } while (extra == 255);
            }
            return count;
        };
        while (remaining) {
            const u8 token = input.ReadU8();
            --remaining;
            const usize literals = length(token >> 4);
            if (literals > remaining || literals > window.size() - position) {
                ccHalt();
            }
            input.ReadStruct(window.data() + position, literals);
            remaining -= literals;
            position += literals;
            if (!remaining) {
                break;
            }
            if (remaining < 2) {
                ccHalt();
            }
            const usize distance = input.ReadU16();
            remaining -= 2;
            const usize match = length(token & 15) + 4;
            if (!distance || distance > position || match > window.size() - position) {
                ccHalt();
            }
            // Matches can overlap their own output.
            for (usize index = 0; index < match; ++index) {
                window[position] = window[position - distance];
                ++position;
            }
        }
        if (flags & 0x10) {
            input.ReadU32(); // Block checksum.
        }
        Write(window.data() + history, position - history);
        if (!(flags & 0x20)) {
            history = std::min<usize>(position, UINT16_MAX);
            std::memmove(window.data(), window.data() + position - history, history);
        }
    }
}
