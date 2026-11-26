// VIF0/VIF1 command streams (port/ps2/vif.cpp).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::vif {

// Feeds `count` words of VIF codes/data to unit 0 or 1. `start_pos` is the position of
// the first word within its quadword (2 for a DMA tag's upper half), which DIRECT and
// MPG alignment depend on. The caller holds a BatchScope, and a HostAllocScope for the payload buffers.
void feed(int unit, const uint32_t* words, size_t count, uint32_t start_pos);

// VIF's mutex, held across a DMA chain's feeds.
struct BatchScope {
    BatchScope();
    ~BatchScope();
    BatchScope(const BatchScope&) = delete;
    BatchScope& operator=(const BatchScope&) = delete;
};

void reset();

// For a native-call packet standing in for VIF1 packets (port/ps2/render_native.cpp), so VIF1 and
// VU1 are left as those packets left them: where a TOPS-relative unpack would land now; a program
// call's double-buffer swap (with the ITOP it set; -1 keeps it); and the cycle, mode, mask and row
// they set.
uint32_t vif1_tops();
// Native VU1 programs (port/ps2/render_native.cpp): an MSCAL to `pc` calls fn instead of running
// the microcode; fn returns false to have the microcode run after all (a case it doesn't port).
using NativeProgram = bool (*)(uint32_t pc);
void set_native_program(uint32_t pc, NativeProgram fn);
// VIF1's whole state, saved and restored (checking).
struct Vif1Saved {
    alignas(16) unsigned char bytes[160];
};
void vif1_save(Vif1Saved& s);
void vif1_restore(const Vif1Saved& s);
void vif1_program_call(int itops);
void vif1_base_offset(uint32_t base, uint32_t ofst); // BASE, then OFFSET (which resets the double buffer)
struct Vif1After {
    uint32_t cl, wl, mode, mask;
    bool set_mask;
    uint32_t row[4];
};
void vif1_after_native(const Vif1After& a);

// Logs how often each microprogram ran (debugging).
void dump_stats();
// Checks the fast UNPACK path against the general one (IMOQ_VIF_SELFTEST=1 at start-up).
int unpack_selftest();

} // namespace ps2::vif
