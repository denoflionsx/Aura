// A PINE server (PCSX2's remote memory protocol) for the game's test runner (tools/runner/): the
// runner reads and writes the test hook, the pad injection and the save data as it would in PCSX2,
// at fixed addresses the port maps to its own memory (port/game/test_hook.cpp). Only what is
// mapped can be read or written; anything else answers an error.
#pragma once

#include <cstdint>

namespace pine {

// `size` bytes at runner address `va`: an access of `n` bytes at `offset` in them is the host
// memory `at(offset, n)` returns at the time (null: not there now, an error). Accesses are 1, 2,
// 4 or 8 bytes, aligned.
using Resolve = void* (*)(uint32_t offset, uint32_t n);
void map(uint32_t va, uint32_t size, Resolve at);

// Listens on 127.0.0.1:port in a thread of its own; each connection gets a thread. False if it can't listen.
bool start(int port);

} // namespace pine
