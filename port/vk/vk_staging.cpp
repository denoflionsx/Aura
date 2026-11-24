// Fixed-size per-frame persistent-mapped staging ring.
#include "vk/vk_staging.h"

#include "ps2/ps2_log.h"

namespace vk {

StagingRing::~StagingRing()
{
    shutdown();
}

bool StagingRing::init(Context& ctx)
{
    ctx_ = &ctx;
    for (uint32_t i = 0; i < kMaxFramesInFlight; i++) {
        VkBufferCreateInfo bci {};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = kRingBytes;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
            | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
            | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo aci {};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo info {};
        if (vmaCreateBuffer(ctx_->allocator(), &bci, &aci, &slots_[i].buffer, &slots_[i].alloc, &info) != VK_SUCCESS) {
            ps2_log("[vk] failed to allocate staging ring %u", i);
            shutdown();
            return false;
        }
        slots_[i].mapped = static_cast<uint8_t*>(info.pMappedData);
        slots_[i].head = 0;
    }
    return true;
}

void StagingRing::shutdown()
{
    if (!ctx_ || !ctx_->valid()) {
        return;
    }
    for (uint32_t i = 0; i < kMaxFramesInFlight; i++) {
        for (auto& ov : slots_[i].overflow) {
            vmaDestroyBuffer(ctx_->allocator(), ov.buffer, ov.alloc);
        }
        slots_[i].overflow.clear();
        if (slots_[i].buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(ctx_->allocator(), slots_[i].buffer, slots_[i].alloc);
            slots_[i].buffer = VK_NULL_HANDLE;
            slots_[i].alloc = VK_NULL_HANDLE;
            slots_[i].mapped = nullptr;
            slots_[i].head = 0;
        }
    }
    ctx_ = nullptr;
}

void StagingRing::reset(uint32_t frame_index)
{
    Slot& s = slots_[frame_index];
    s.head = 0;
    if (!s.overflow.empty() && ctx_ && ctx_->valid()) {
        for (auto& ov : s.overflow) {
            vmaDestroyBuffer(ctx_->allocator(), ov.buffer, ov.alloc);
        }
        s.overflow.clear();
    }
}

StagingSlice StagingRing::alloc(uint32_t frame_index, VkDeviceSize bytes, VkDeviceSize alignment)
{
    Slot& s = slots_[frame_index];
    if (alignment < 16) alignment = 16;
    VkDeviceSize aligned = (s.head + alignment - 1) & ~(alignment - 1);
    if (aligned + bytes <= kRingBytes) {
        s.head = aligned + bytes;
        return { s.buffer, aligned, s.mapped + aligned };
    }

    // Rare overflow (e.g. giant HD texture batch): one-off staging buffer freed on next fence wait.
    VkBufferCreateInfo bci {};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
        | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
        | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo aci {};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    OverflowBuf ov {};
    VmaAllocationInfo info {};
    if (vmaCreateBuffer(ctx_->allocator(), &bci, &aci, &ov.buffer, &ov.alloc, &info) != VK_SUCCESS) {
        ps2_log("[vk] staging overflow alloc failed (%llu bytes)", static_cast<unsigned long long>(bytes));
        return {};
    }
    s.overflow.push_back(ov);
    return { ov.buffer, 0, info.pMappedData };
}

} // namespace vk
