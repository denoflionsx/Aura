// VIF0/VIF1 command streams (port/ps2/vif.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::vif {

// Feeds `count` words of VIF codes/data to unit 0 or 1. `start_pos` is the position of
// the first word within its quadword (2 for a DMA tag's upper half), which DIRECT and
// MPG alignment depend on.
void feed(int unit, const uint32_t* words, size_t count, uint32_t start_pos);

void reset();

// Logs how often each microprogram ran (debugging).
void dump_stats();
// Checks the fast UNPACK path against the general one (IMOQ_VIF_SELFTEST=1 at start-up).
int unpack_selftest();

} // namespace ps2::vif
