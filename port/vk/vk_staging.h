// Fixed-size per-frame persistent-mapped staging ring (zero leaks, zero per-frame allocations).
#pragma once

#include "vk/vk_context.h"
#include "vk/vk_swapchain.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vk {

struct StagingSlice {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    void* mapped = nullptr;
};

class StagingRing {
public:
    static constexpr VkDeviceSize kRingBytes = 32 * 1024 * 1024; // 32 MiB per frame-in-flight
    static constexpr VkDeviceSize kTailGuard = 4096;             // Keeps dynamic SSBO ranges in-bounds

    StagingRing() = default;
    ~StagingRing();

    StagingRing(const StagingRing&) = delete;
    StagingRing& operator=(const StagingRing&) = delete;

    bool init(Context& ctx);
    void shutdown();

    // Called at start of frame `frame_index` AFTER its VkFence has signaled.
    void reset(uint32_t frame_index);

    // Allocate `bytes` aligned to `alignment` in the frame's staging ring (or a one-off overflow buffer).
    StagingSlice alloc(uint32_t frame_index, VkDeviceSize bytes, VkDeviceSize alignment = 256);

    VkBuffer ring_buffer(uint32_t frame_index) const { return slots_[frame_index].buffer; }
    VkDeviceSize bytes_used(uint32_t frame_index) const { return slots_[frame_index].head; }

private:
    struct OverflowBuf {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
    };

    struct Slot {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        uint8_t* mapped = nullptr;
        VkDeviceSize head = 0;
        std::vector<OverflowBuf> overflow;
    };

    Context* ctx_ = nullptr;
    Slot slots_[kMaxFramesInFlight] {};
};

} // namespace vk
