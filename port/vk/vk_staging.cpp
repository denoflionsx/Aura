// Fixed-size per-frame persistent-mapped staging ring.
#include "vk/vk_staging.h"

#include "ps2/ps2_log.h"

namespace vk {

namespace {

bool create_staging_buf(VmaAllocator alloc, VkDeviceSize size, VkBuffer& buf, VmaAllocation& mem, void*& mapped)
{
    VkBufferCreateInfo bci { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = size;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
        | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci {};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    aci.requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; // (nothing flushes these writes; phones also have memory that needs it)
    VmaAllocationInfo info {};
    if (vmaCreateBuffer(alloc, &bci, &aci, &buf, &mem, &info) != VK_SUCCESS) return false;
    mapped = info.pMappedData;
    return true;
}

} // namespace

StagingRing::~StagingRing() { shutdown(); }

bool StagingRing::init(Context& ctx)
{
    ctx_ = &ctx;
    for (uint32_t i = 0; i < kMaxFramesInFlight; i++) {
        void* p = nullptr;
        if (!create_staging_buf(ctx_->allocator(), kRingBytes, slots_[i].buffer, slots_[i].alloc, p)) {
            ps2_log("[vk] failed to allocate staging ring %u", i);
            shutdown();
            return false;
        }
        slots_[i].mapped = static_cast<uint8_t*>(p);
        slots_[i].head = 0;
    }
    return true;
}

void StagingRing::shutdown()
{
    if (!ctx_ || !ctx_->valid()) return;
    for (auto& s : slots_) {
        for (auto& ov : s.overflow) vmaDestroyBuffer(ctx_->allocator(), ov.buffer, ov.alloc);
        s.overflow.clear();
        if (s.buffer) { vmaDestroyBuffer(ctx_->allocator(), s.buffer, s.alloc); s.buffer = VK_NULL_HANDLE; s.alloc = VK_NULL_HANDLE; }
        s.mapped = nullptr; s.head = 0;
    }
    ctx_ = nullptr;
}

void StagingRing::reset(uint32_t fi)
{
    Slot& s = slots_[fi];
    s.head = 0;
    if (!s.overflow.empty() && ctx_ && ctx_->valid()) {
        for (auto& ov : s.overflow) vmaDestroyBuffer(ctx_->allocator(), ov.buffer, ov.alloc);
        s.overflow.clear();
    }
}

StagingSlice StagingRing::alloc(uint32_t fi, VkDeviceSize bytes, VkDeviceSize alignment)
{
    Slot& s = slots_[fi];
    if (alignment < 16) alignment = 16;
    VkDeviceSize aligned = (s.head + alignment - 1) & ~(alignment - 1);
    if (aligned + bytes + kTailGuard <= kRingBytes) {
        s.head = aligned + bytes;
        return { s.buffer, aligned, s.mapped + aligned };
    }
    OverflowBuf ov {}; void* p = nullptr;
    if (!create_staging_buf(ctx_->allocator(), bytes, ov.buffer, ov.alloc, p)) {
        ps2_log("[vk] staging overflow alloc failed (%llu bytes)", static_cast<unsigned long long>(bytes));
        return {};
    }
    s.overflow.push_back(ov);
    return { ov.buffer, 0, p };
}

} // namespace vk
