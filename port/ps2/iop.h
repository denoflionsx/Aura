// RPC services the game calls on the IOP, reimplemented in the port.
#pragma once

#include <cstdint>

namespace ps2 {

// Handles one call to an RPC service: `send` holds the request, `receive` the reply buffer.
typedef void (*RpcHandler)(unsigned int fno, const void* send, int ssize, void* receive, int rsize);

// Routes sceSifCallRpc for `service` (the id passed to sceSifBindRpc) to `handler`.
// Unregistered services reply with zeros.
void register_rpc(unsigned int service, RpcHandler handler);

// Registers the sound driver services (port/ps2/sound_rpc.cpp).
void sound_rpc_init();

constexpr uint32_t kIopRamSize = 0x00200000;
uint8_t* iop_ram();

void sound_sif_dma(uint32_t iop_addr, const void* data, uint32_t size);

} // namespace ps2
