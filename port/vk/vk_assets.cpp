// Vulkan GPU asset cache: static/skinned/shadow meshes & PS2/HD textures with alpha-weighted mipmaps.
#include "vk/vk_assets.h"

#include "ps2/cdvd.h"
#include "ps2/tex_replace.h"
#include "render/color.h"
#include "render/material.h"
#include "render/scene_capture.h"
#include "render/toon_palette.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vk {

static constexpr uint32_t kBlitPixels = 512u * 512u;

bool GpuBuffer::Create(VmaAllocator allocator, VkDeviceSize bytes, VkBufferUsageFlags usage, void** mapped)
{
    VkBufferCreateInfo info { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    info.size = bytes;
    info.usage = usage;
    VmaAllocationCreateInfo allocation {};
    allocation.usage = mapped ? VMA_MEMORY_USAGE_AUTO_PREFER_HOST : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (mapped) {
        *mapped = nullptr;
        const bool upload = usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        const auto access = upload ? VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT : VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
        allocation.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | access;
    }
    VmaAllocationInfo result;
    if (vmaCreateBuffer(allocator, &info, &allocation, &buffer, &alloc, mapped ? &result : nullptr) != VK_SUCCESS) {
        *this = {};
        return false;
    }
    if (mapped) {
        *mapped = result.pMappedData;
        if (!*mapped) {
            Destroy(allocator);
            return false;
        }
    }
    size = bytes;
    return true;
}

void GpuBuffer::Destroy(VmaAllocator allocator)
{
    if (buffer) {
        vmaDestroyBuffer(allocator, buffer, alloc);
        *this = {};
    }
}

AssetCache::~AssetCache()
{
    shutdown();
}

bool AssetCache::init(Context& ctx, StagingRing& staging, bool async_toon)
{
    ctx_ = &ctx;
    staging_ = &staging;
    async_toon_ = async_toon;
    VkPhysicalDeviceMemoryProperties mp {};
    vkGetPhysicalDeviceMemoryProperties(ctx_->physical_device(), &mp);
    uint64_t dev_vram = 0;
    for (uint32_t i = 0; i < mp.memoryHeapCount; i++) {
        if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) dev_vram += mp.memoryHeaps[i].size;
    }
    max_tex_vram_bytes_ = std::clamp<uint64_t>(dev_vram / 4, kMaxTexVramBytes, 1024ull * 1024 * 1024);
    VkFormatProperties fp {};
    vkGetPhysicalDeviceFormatProperties(ctx_->physical_device(), VK_FORMAT_R8G8B8A8_UNORM, &fp);
    constexpr VkFormatFeatureFlags kBlitFlags = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const auto limit = [&](VkImageUsageFlags usage) {
        const auto extent = ctx.Image_Properties(VK_FORMAT_R8G8B8A8_UNORM, usage).maxExtent;
        return std::min(extent.width, extent.height);
    };
    constexpr auto sampled = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    texture_limit_ = limit(sampled);
    blit_limit_ = (fp.optimalTilingFeatures & kBlitFlags) == kBlitFlags ? limit(sampled | VK_IMAGE_USAGE_TRANSFER_SRC_BIT) : 0;
    gs::texrep::Set_Texture_Reserve([this](uint32_t width, uint32_t height, bool toon, uint64_t hash, Pixels source) {
        Reserve_Images(width, height, toon, hash, std::move(source));
    });
    if (!create_samplers()) {
        return false;
    }
    const uint8_t white_px[4] = { 0x80, 0x80, 0x80, 0x80 };
    const bool ok = ctx_->submit_immediate([&](VkCommandBuffer cmd) {
        upload_texture_rgba8(cmd, 0, white_px, 1, 1, Mips::Generate, white_tex_);
    });
    staging_->reset(0);
    return ok && white_tex_.view;
}

void AssetCache::Load_Atlases(VkCommandBuffer command, uint32_t frame_index)
{
    if (brushes_.view) {
        return;
    }
    auto load = [&](const char* name, CachedTexture& atlas) {
        std::vector<uint8_t> data;
        constexpr uint32_t side = 512;
        const render::MipChain chain(side, side);
        uint32_t header[32];
        constexpr uint32_t format[] = { 32, 65, 0, 32, 0xff, 0xff00, 0xff0000, 0xff000000 };
        if (!ps2::cdvd_read_file(name, &data) || data.size() != sizeof(header) + chain.Bytes) {
            return false;
        }
        std::memcpy(header, data.data(), sizeof(header));
        if (header[0] != 0x20534444 || header[1] != 124 || header[3] != side || header[4] != side || header[7] != chain.Count || std::memcmp(header + 19, format, sizeof(format)) != 0) {
            return false;
        }
        return upload_texture_rgba8(command, frame_index, data.data() + sizeof(header), side, side, Mips::Supplied, atlas);
    };
    if (load("textures/lighting/brushes.dds", brushes_)) {
        load("textures/lighting/costumes.dds", costumes_);
        return;
    }

    // Tileable marks for installations without the painted atlases.
    constexpr int side = 128;
    std::vector<uint8_t> texels(side * side * 4);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const float u = x * (6.2831853f / side);
            const float v = y * (6.2831853f / side);
            const float streak = std::sin(16 * u + std::sin(6 * v)) * std::cos(5 * u - v);
            const float grain = std::sin(31 * u - 7 * v) * std::sin(19 * v + 21 * u);
            const float dab = std::sin(2 * u) * std::sin(2 * v);
            auto* pixel = &texels[(y * side + x) * 4];
            pixel[0] = static_cast<uint8_t>(128.5f + 50 * streak + 22 * grain);
            pixel[1] = static_cast<uint8_t>(dab * dab * (194 + 60 * grain));
            pixel[2] = static_cast<uint8_t>(28 + 27 * streak);
            pixel[3] = static_cast<uint8_t>(128.5f + 51 * std::sin(27 * u - 16 * v) * grain);
        }
    }
    upload_texture_rgba8(command, frame_index, texels.data(), side, side, Mips::Surface, brushes_);
}

std::vector<uint8_t> AssetCache::Request_Palette(const TextureKey& key, const std::shared_ptr<const render::DecodedTexture>& texture)
{
    std::lock_guard lock(toon_mutex_);
    auto [entry, queued] = toonPalettes.try_emplace(key);
    if (queued) {
        if (!toon_worker_.joinable()) {
            toon_stop_ = false;
            toon_worker_ = std::thread(&AssetCache::Paint_Palettes, this);
        }
        toon_queue_.push_back({ key, texture });
        toon_cv_.notify_one();
    }
    if (entry->second.empty()) {
        return {};
    }
    auto result = std::move(entry->second);
    toonReadyBytes -= result.size();
    toonPalettes.erase(entry);
    return result;
}

void AssetCache::Paint_Palettes()
{
    for (;;) {
        ToonJob job;
        {
            std::unique_lock lock(toon_mutex_);
            toon_cv_.wait(lock, [this] { return toon_stop_ || !toon_queue_.empty(); });
            if (toon_stop_) {
                return;
            }
            job = std::move(toon_queue_.front());
            toon_queue_.pop_front();
        }
        auto source = job.Source.lock();
        std::vector<uint8_t> palette;
        if (source) {
            render::Toon_Palette(source->pixels(), static_cast<size_t>(source->width) * source->height * 4, palette);
        }
        std::lock_guard lock(toon_mutex_);
        if (toon_stop_) {
            return;
        }
        if (!source) {
            toonPalettes.erase(job.Key);
            continue;
        }
        // A one-frame actor may never request its result again. Keep pending jobs.
        auto entry = toonPalettes.begin();
        while (entry != toonPalettes.end() && toonReadyBytes + palette.size() > 32u * 1024u * 1024u) {
            if (entry->second.empty()) {
                ++entry;
            }
            else {
                toonReadyBytes -= entry->second.size();
                entry = toonPalettes.erase(entry);
            }
        }
        toonReadyBytes += palette.size();
        toonPalettes.at(job.Key) = std::move(palette);
    }
}

void AssetCache::Stop_Toon_Worker()
{
    {
        std::lock_guard<std::mutex> lock(toon_mutex_);
        toon_stop_ = true;
        toon_queue_.clear();
        toonPalettes.clear();
        toonReadyBytes = 0;
    }
    toon_cv_.notify_all();
    if (toon_worker_.joinable()) {
        toon_worker_.join();
    }
}

void AssetCache::shutdown()
{
    Stop_Toon_Worker();
    if (!ctx_ || !ctx_->valid()) return;
    gs::texrep::Set_Texture_Reserve({});
    for (const auto& texture : reservedImages) {
        vmaDestroyImage(ctx_->allocator(), texture.Image.image, texture.Image.alloc);
    }
    reservedImages.clear();
    reservedBytes = 0;
    VkDevice dev = ctx_->device();
    vkDeviceWaitIdle(dev);

    for (auto& [k, m] : static_meshes_) retire_buffer(m.vbo);
    static_meshes_.clear();
    for (auto& [key, mesh] : skinned_meshes_) {
        Retire_Skin(mesh);
    }
    skinned_meshes_.clear();
    shadow_meshes_.clear();
    for (auto& [k, t] : textures_) retire_texture(t);
    textures_.clear();
    tex_vram_bytes_ = 0;
    retire_texture(white_tex_);
    retire_texture(brushes_);
    retire_texture(costumes_);

    flush_deferred(true);
    last_inv_scene_frame_id_ = 0;
    meshUploadsPending = false;

    for (auto& filter : samplers_) {
        for (auto& row : filter) {
            for (auto& sampler : row) {
                vkDestroySampler(dev, sampler, nullptr);
                sampler = VK_NULL_HANDLE;
            }
        }
    }
    vkDestroySampler(dev, nearest_clamp_, nullptr);
    nearest_clamp_ = VK_NULL_HANDLE;
    ctx_ = nullptr;
    staging_ = nullptr;
}

bool AssetCache::create_samplers()
{
    VkDevice dev = ctx_->device();
    float max_aniso = ctx_->has_anisotropy() ? std::min(16.0f, ctx_->max_anisotropy()) : 1.0f;

    for (size_t f = 0; f < std::size(samplers_); ++f) {
        for (int u = 0; u < 2; u++) {
            for (int v = 0; v < 2; v++) {
                VkSamplerCreateInfo ci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
                const bool mips = f < 2 || f == 4;
                ci.magFilter = f >= 3 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
                ci.minFilter = f == 3 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
                ci.mipmapMode = mips ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
                ci.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                ci.anisotropyEnable = (f == 0 && ctx_->has_anisotropy()) ? VK_TRUE : VK_FALSE;
                ci.maxAnisotropy = (f == 0) ? max_aniso : 1.0f;
                ci.maxLod = mips ? VK_LOD_CLAMP_NONE : 0.0f;
                if (vkCreateSampler(dev, &ci, nullptr, &samplers_[f][u][v]) != VK_SUCCESS) {
                    return false;
                }
            }
        }
    }

    VkSamplerCreateInfo ci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    ci.magFilter = ci.minFilter = VK_FILTER_NEAREST;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.maxLod = VK_LOD_CLAMP_NONE;
    return vkCreateSampler(dev, &ci, nullptr, &nearest_clamp_) == VK_SUCCESS;
}

VkSampler AssetCache::get_sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const
{
    return samplers_[render::Sampler_Filter(mode, tex1)][render::Uses_Clamp(clamp)][render::Uses_Clamp(clamp >> 2)];
}

VkSampler AssetCache::get_ui_sampler(uint64_t clamp, bool nearest, bool mips) const
{
    const int filter = mips ? (nearest ? 4 : 1) : (nearest ? 3 : 2);
    return samplers_[filter][render::Uses_Clamp(clamp)][render::Uses_Clamp(clamp >> 2)];
}

void AssetCache::retire_buffer(GpuBuffer& buffer)
{
    if (buffer.buffer) {
        deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, buffer.buffer, VK_NULL_HANDLE, VK_NULL_HANDLE, buffer.alloc });
        buffer = {};
    }
}

bool AssetCache::Reserve_Buffer(GpuBuffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage)
{
    if (buffer.size >= bytes) {
        return true;
    }
    retire_buffer(buffer);
    return buffer.Create(ctx_->allocator(), std::max<VkDeviceSize>(bytes, 64), usage);
}

void AssetCache::Retire_Skin(CachedSkinnedMesh& mesh)
{
    retire_buffer(mesh.inf_ssbo);
    retire_buffer(mesh.vert_ssbo);
    retire_buffer(mesh.ibo);
}

void AssetCache::retire_texture(CachedTexture& t)
{
    for (auto* image : { static_cast<TextureImage*>(&t), &t.Surface }) {
        if (image->image || image->view) {
            deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, VK_NULL_HANDLE, image->image, image->view, image->alloc });
            *image = {};
        }
    }
}

void AssetCache::flush_deferred(bool all)
{
    while (!deferred_.empty() && (all || deferred_.front().retire_frame <= frame_num_)) {
        const auto& item = deferred_.front();
        if (item.view) {
            if (on_view_destroyed_) {
                on_view_destroyed_(item.view);
            }
            vkDestroyImageView(ctx_->device(), item.view, nullptr);
        }
        if (item.img) {
            vmaDestroyImage(ctx_->allocator(), item.img, item.alloc);
        }
        if (item.buf) {
            if (on_buf_destroyed_) {
                on_buf_destroyed_(item.buf);
            }
            vmaDestroyBuffer(ctx_->allocator(), item.buf, item.alloc);
        }
        deferred_.pop_front();
    }
}

void AssetCache::evict_lru_textures()
{
    if (texture_vram_bytes() <= max_tex_vram_bytes_) {
        return;
    }
    std::vector<std::pair<uint64_t, decltype(textures_)::iterator>> order;
    order.reserve(textures_.size());
    for (auto entry = textures_.begin(); entry != textures_.end(); ++entry) {
        if (entry->second.last_used_frame + 4 < frame_num_) {
            order.emplace_back(entry->second.last_used_frame, entry);
        }
    }
    std::sort(order.begin(), order.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
    for (const auto& [frame, entry] : order) {
        if (texture_vram_bytes() <= max_tex_vram_bytes_ * 3 / 4) {
            break;
        }
        auto& texture = entry->second;
        tex_vram_bytes_ -= texture.byte_size;
        retire_texture(texture);
        textures_.erase(entry);
    }
}

void AssetCache::begin_frame(uint64_t frame_num)
{
    frame_num_ = frame_num;
    flush_deferred();
    evict_lru_textures();
}

void AssetCache::apply_frame_invalidations(uint64_t scene_frame_id, const std::vector<const void*>& dead_meshes)
{
    if (scene_frame_id == 0 || scene_frame_id == last_inv_scene_frame_id_) return;
    last_inv_scene_frame_id_ = scene_frame_id;
    for (const void* k : dead_meshes) {
        if (auto it = static_meshes_.find(k); it != static_meshes_.end()) { retire_buffer(it->second.vbo); static_meshes_.erase(it); }
        if (auto it = skinned_meshes_.find(k); it != skinned_meshes_.end()) {
            Retire_Skin(it->second);
            skinned_meshes_.erase(it);
        }
        shadow_meshes_.erase(k);
    }
}

bool AssetCache::upload_buffer(VkCommandBuffer cmd, uint32_t fi, const void* data, VkDeviceSize bytes, VkBufferUsageFlags usage, GpuBuffer& out)
{
    if (!data || bytes == 0) return false;
    StagingSlice slice = staging_->alloc(fi, bytes, 16);
    if (!slice.mapped) return false;
    std::memcpy(slice.mapped, data, static_cast<size_t>(bytes));

    if (!out.Create(ctx_->allocator(), bytes, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT)) {
        return false;
    }
    VkBufferCopy region { slice.offset, 0, bytes };
    vkCmdCopyBuffer(cmd, slice.buffer, out.buffer, 1, &region);
    meshUploadsPending = true;
    return true;
}

void AssetCache::Finish_Uploads(VkCommandBuffer command, uint32_t frame_index)
{
    if (meshUploadsPending) {
        constexpr auto stages = VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT;
        constexpr auto reads = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        const VkMemoryBarrier barrier { VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, reads };
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, stages, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        meshUploadsPending = false;
    }
    Preload_Texture(command, frame_index);
}

bool AssetCache::Create_Texture_Image(TextureImage& texture, const render::MipChain& chain, bool blit, VmaAllocationInfo* reserve)
{
    VkImageCreateInfo image { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = VK_FORMAT_R8G8B8A8_UNORM;
    image.extent = { chain.Levels[0].Width, chain.Levels[0].Height, 1 };
    image.mipLevels = chain.Count;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | (blit ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u);
    VmaAllocationCreateInfo allocation {};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (reserve) {
        allocation.flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
    }
    return vmaCreateImage(ctx_->allocator(), &image, &allocation, &texture.image, &texture.alloc, reserve) == VK_SUCCESS;
}

// Reserve on the PNG workers. A first-use allocation can take milliseconds.
void AssetCache::Reserve_Images(uint32_t width, uint32_t height, bool toon, uint64_t hash, Pixels source)
{
    const auto pixels = static_cast<size_t>(width) * height;
    if (pixels < 256u * 256u || pixels > 2048u * 2048u || std::max(width, height) > texture_limit_) {
        return;
    }
    const render::MipChain chain(width, height);
    const bool blit = std::max(width, height) <= blit_limit_ && pixels >= kBlitPixels;
    // A shared face and costume atlas needs both palettes.
    for (int copy = 0; copy < (toon ? 2 : 1); ++copy) {
        TextureImage image;
        VmaAllocationInfo info;
        if (!Create_Texture_Image(image, chain, blit, &info)) {
            return;
        }
        std::unique_lock lock(reserveMutex);
        reservedImages.push_back({ image, { hash, width, height }, std::move(source), info.size, blit ? 4 * pixels : chain.Bytes });
        reservedBytes += info.size;
        // A cut can queue a whole cast before the render thread consumes the first image.
        while (reservedBytes > max_tex_vram_bytes_ / 2) {
            auto oldest = std::move(reservedImages.front());
            reservedImages.pop_front();
            reservedBytes -= oldest.Bytes;
            lock.unlock();
            vmaDestroyImage(ctx_->allocator(), oldest.Image.image, oldest.Image.alloc);
            lock.lock();
        }
    }
}

void AssetCache::Claim_Image(TextureImage& target, std::deque<ReservedImage>::iterator entry)
{
    target = entry->Image;
    reservedBytes -= entry->Bytes;
    reservedImages.erase(entry);
}

// Spread large costume uploads over quiet frames before a cut.
void AssetCache::Preload_Texture(VkCommandBuffer cmd, uint32_t frame_index)
{
    const auto used = staging_->bytes_used(frame_index);
    if (used >= 1024u * 1024u || !reservedBytes.load(std::memory_order_relaxed)) {
        return;
    }
    const auto limit = (used + StagingRing::kRingBytes * 3 / 4) & ~VkDeviceSize(15);
    std::unique_lock lock(reserveMutex);
    while (staging_->bytes_used(frame_index) < limit) {
        auto entry = reservedImages.end();
        const auto remaining = limit - ((staging_->bytes_used(frame_index) + 15) & ~VkDeviceSize(15));
        for (auto image = reservedImages.begin(); image != reservedImages.end(); ++image) {
            if (image->UploadBytes <= remaining && (entry == reservedImages.end() || image->Bytes > entry->Bytes) && !image->Source.expired()) {
                entry = image;
            }
        }
        if (entry == reservedImages.end()) {
            return;
        }
        auto pixels = entry->Source.lock();
        entry->Source.reset();
        const auto key = entry->Key;
        if (!pixels || textures_.count(key)) {
            continue;
        }
        CachedTexture texture;
        texture.content_hash = key.content_hash;
        Claim_Image(texture, entry);
        lock.unlock();
        const auto* data = reinterpret_cast<const uint8_t*>(pixels->data());
        if (upload_texture_rgba8(cmd, frame_index, data, key.width, key.height, Mips::Replacement, texture)) {
            tex_vram_bytes_ += texture.byte_size;
            textures_.emplace(key, texture);
        }
        else {
            retire_texture(texture);
        }
        lock.lock();
    }
}

void AssetCache::Upload_Mips(VkCommandBuffer command, VkImage image, const render::MipChain& chain, const StagingSlice& slice, bool blit)
{
    constexpr auto source = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto destination = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkPipelineStageFlags readers = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    if (ctx_->has_modern_lighting_caps()) {
        readers |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }
    VkImageMemoryBarrier barrier {
        VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, destination,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image, { VK_IMAGE_ASPECT_COLOR_BIT, 0, chain.Count, 0, 1 }
    };
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    const uint32_t count = blit ? 1u : chain.Count;
    VkBufferImageCopy copies[render::MipChain::MaxLevels];
    for (uint32_t index = 0; index < count; ++index) {
        const auto& level = chain.Levels[index];
        copies[index] = { slice.offset + level.Offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, index, 0, 1 }, {}, { level.Width, level.Height, 1 } };
    }
    vkCmdCopyBufferToImage(command, slice.buffer, image, destination, count, copies);

    // Each blit reads the preceding level. Make the whole chain sampleable in one barrier.
    barrier.oldLayout = destination;
    barrier.newLayout = source;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    for (uint32_t index = count; index < chain.Count; ++index) {
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, index - 1, 1, 0, 1 };
        vkCmdPipelineBarrier(command, transfer, transfer, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        const auto& from = chain.Levels[index - 1];
        const auto& to = chain.Levels[index];
        VkImageBlit region {};
        region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, index - 1, 0, 1 };
        region.srcOffsets[1] = { static_cast<int32_t>(from.Width), static_cast<int32_t>(from.Height), 1 };
        region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, index, 0, 1 };
        region.dstOffsets[1] = { static_cast<int32_t>(to.Width), static_cast<int32_t>(to.Height), 1 };
        vkCmdBlitImage(command, image, source, image, destination, 1, &region, VK_FILTER_LINEAR);
    }

    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    const uint32_t last = chain.Count - count;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, last, count, 0, 1 };
    VkImageMemoryBarrier ready[] { barrier, barrier };
    if (last) {
        ready[1].oldLayout = source;
        ready[1].srcAccessMask |= VK_ACCESS_TRANSFER_READ_BIT;
        ready[1].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, last, 0, 1 };
    }
    vkCmdPipelineBarrier(command, transfer, readers, 0, 0, nullptr, 0, nullptr, last ? 2u : 1u, ready);
}

bool AssetCache::upload_texture_rgba8(VkCommandBuffer cmd, uint32_t fi, const uint8_t* rgba, uint32_t w, uint32_t h, Mips source, CachedTexture& out)
{
    const auto side = std::max(w, h);
    if (!rgba || !w || !h || !texture_limit_ || side / 2 > texture_limit_) {
        return false;
    }
    render::MipChain chain(w, h);
    const bool shrink = side > texture_limit_;
    const bool replacement = source == Mips::Replacement || source == Mips::Surface;
    const auto pixels = static_cast<size_t>(w) * h;
    const bool blit = replacement && !shrink && side <= blit_limit_ && pixels >= kBlitPixels;
    const size_t base_bytes = pixels * 4;
    if (source != Mips::Surface && source != Mips::Supplied) {
        uint8_t minimum = 255, maximum = 0;
        for (size_t index = 3; index < base_bytes; index += 4) {
            minimum = std::min(minimum, rgba[index]);
            maximum = std::max(maximum, rgba[index]);
        }
        out.MinAlpha = minimum;
        out.MaxAlpha = maximum;
    }

    if (chain.Count > 1 && !blit && source != Mips::Supplied) {
        chain.Build(rgba, mip_scratch_, source == Mips::Surface || out.MinAlpha == out.MaxAlpha, shrink);
        rgba = mip_scratch_.data();
    }
    // Skip the largest mip on smaller GPUs. Keep source dimensions for UVs.
    if (shrink) {
        if (source == Mips::Supplied) {
            rgba += base_bytes;
        }
        chain = render::MipChain(chain.Levels[1].Width, chain.Levels[1].Height);
    }
    const size_t bytes = blit ? base_bytes : chain.Bytes;
    const auto slice = staging_->alloc(fi, bytes, 16);
    if (!slice.mapped) {
        return false;
    }
    std::memcpy(slice.mapped, rgba, bytes);
    out.width = w;
    out.height = h;
    if (!out.image && replacement) {
        std::lock_guard lock(reserveMutex);
        for (auto image = reservedImages.begin(); image != reservedImages.end(); ++image) {
            if (image->Key.width == w && image->Key.height == h && (image->Key.content_hash == out.content_hash || image->Source.expired())) {
                Claim_Image(out, image);
                break;
            }
        }
    }
    if (!out.image && !Create_Texture_Image(out, chain, blit)) {
        return false;
    }

    Upload_Mips(cmd, out.image, chain, slice, blit);
    const VkImageViewCreateInfo view {
        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, out.image, VK_IMAGE_VIEW_TYPE_2D,
        VK_FORMAT_R8G8B8A8_UNORM, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, chain.Count, 0, 1 }
    };
    if (vkCreateImageView(ctx_->device(), &view, nullptr, &out.view) != VK_SUCCESS) {
        retire_texture(out);
        return false;
    }
    out.byte_size = chain.Bytes;
    out.last_used_frame = frame_num_;
    return true;
}

void CachedTexture::Sample_Colors(const render::MaterialState& material) const
{
    const auto& texture = material.decoded_tex;
    if (ColorsReady || !texture || texture->empty() || texture->width != width || texture->height != height || texture->content_hash != content_hash) {
        return;
    }
    ColorsReady = true;
    const auto* rgba = texture->pixels();
    const uint32_t w = width, h = height;
    // Bound sky sampling even for replacement textures.
    const uint32_t dx = (w + 63) / 64, dy = (h + 63) / 64;
    float sum_rgb[3] {}, sum_w = 0.0f;
    float bright_rgb[3] {}, bright_w = 0.0f;
    for (uint32_t row = dy / 2; row < h; row += dy) {
        for (uint32_t column = dx / 2; column < w; column += dx) {
            const auto* pixel = rgba + (row * w + column) * 4;
            if (pixel[3] <= 8) {
                continue;
            }
            const float peak = std::max({ pixel[0], pixel[1], pixel[2] });
            const float low = std::min({ pixel[0], pixel[1], pixel[2] });
            const float saturation = (peak - low) / std::max(1.0f, peak);
            float squared[3];
            for (int channel = 0; channel < 3; ++channel) {
                squared[channel] = pixel[channel] * pixel[channel];
            }
            const float brightness = std::max(render::Luminance(squared), peak * peak * 0.45f);
            const float weight = pixel[3] * brightness * (0.18f + 3.2f * saturation * saturation);
            sum_w += pixel[3];
            bright_w += weight;
            for (int axis = 0; axis < 3; ++axis) {
                const float linear = squared[axis] * (1.0f / 65025.0f);
                sum_rgb[axis] += linear * pixel[3];
                bright_rgb[axis] += linear * weight;
            }
        }
    }
    for (int channel = 0; channel < 3; ++channel) {
        if (sum_w > 1e-6f) {
            AvgRgb[channel] = sum_rgb[channel] / sum_w;
        }
        BrightRgb[channel] = bright_w > 1e-8f ? bright_rgb[channel] / bright_w : AvgRgb[channel];
    }
}

const CachedStaticMesh* AssetCache::find_static_mesh(const void* mesh_key)
{
    const auto found = static_meshes_.find(mesh_key);
    return found != static_meshes_.end() ? &found->second : nullptr;
}

const CachedTexture* AssetCache::find_texture(const TextureKey& key)
{
    if (!key.content_hash || !key.width || !key.height) {
        return nullptr;
    }
    if (auto it = textures_.find(key); it != textures_.end()) {
        it->second.last_used_frame = frame_num_;
        return &it->second;
    }
    return nullptr;
}

const CachedStaticMesh* AssetCache::get_static_mesh(VkCommandBuffer cmd, uint32_t fi, const render::StaticMeshCmd& m, bool is_foliage)
{
    if (!m.mesh_key || !m.src_vertex || !m.src_normal || m.vertex_num < 3) {
        return nullptr;
    }
    if (auto it = static_meshes_.find(m.mesh_key); it != static_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_vertex == m.src_vertex && c.src_normal == m.src_normal && c.src_color == m.src_color
            && c.src_st == m.src_st && c.src_vertex_num == m.vertex_num && c.src_model_type == m.model_type
            && c.src_vertex_scale == m.vertex_scale && c.QuadRevision == m.QuadRevision && c.baked_foliage == is_foliage) {
            return &it->second;
        }
        retire_buffer(it->second.vbo);
        static_meshes_.erase(it);
    }

    std::vector<render::StaticVertex> tris;
    std::vector<int8_t> tri_signs;
    tris.reserve(static_cast<size_t>(m.vertex_num) * 3);
    tri_signs.reserve(m.vertex_num);
    CachedStaticMesh cached {};
    if (!render::build_static_tris(m.src_vertex, m.src_normal, m.src_color, m.src_st,
            m.vertex_num, m.model_type, m.vertex_scale, tris, cached.uv_unit_u, cached.uv_unit_v, &tri_signs)) {
        return nullptr;
    }
    render::Bake_Static_Mesh_Normals(tris.data(), tris.size(), tri_signs.data(), (m.model_type & 1u) != 0u, is_foliage);
    if (!upload_buffer(cmd, fi, tris.data(), tris.size() * sizeof(render::StaticVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, cached.vbo)) {
        return nullptr;
    }
    cached.baked_foliage = is_foliage;
    cached.UniformAlpha = Uniform_Alpha(tris.data(), tris.size()).value_or(0);

    // Keep sky triangles from spanning the entire field.
    constexpr float max_extent = 1536.0f;
    MeshBounds total;
    for (size_t index = 0; index < tris.size(); index += 3) {
        MeshBounds box;
        for (size_t corner = 0; corner < 3; ++corner) {
            const auto& vertex = tris[index + corner];
            box.Add(vertex.px, vertex.py, vertex.pz);
        }
        for (int axis = 0; axis < 3; ++axis) {
            total.Low[axis] = std::min(total.Low[axis], box.Low[axis]);
            total.High[axis] = std::max(total.High[axis], box.High[axis]);
        }
        if (!cached.Bounds.empty()) {
            auto merged = cached.Bounds.back();
            bool nearby = true;
            for (int axis = 0; axis < 3; ++axis) {
                merged.Low[axis] = std::min(merged.Low[axis], box.Low[axis]);
                merged.High[axis] = std::max(merged.High[axis], box.High[axis]);
                nearby &= merged.High[axis] - merged.Low[axis] <= max_extent;
            }
            if (nearby) {
                cached.Bounds.back() = merged;
                continue;
            }
        }
        cached.Bounds.push_back(box);
    }
    total.Ellipsoid(cached.LocalCenter, cached.LocalInvExtent);
    cached.vertex_count = static_cast<uint32_t>(tris.size());
    cached.src_vertex = m.src_vertex; cached.src_normal = m.src_normal; cached.src_color = m.src_color; cached.src_st = m.src_st;
    cached.src_vertex_num = m.vertex_num; cached.src_model_type = m.model_type; cached.src_vertex_scale = m.vertex_scale;
    cached.QuadRevision = m.QuadRevision;
    return &static_meshes_.emplace(m.mesh_key, std::move(cached)).first->second;
}

const CachedSkinnedMesh* AssetCache::get_skinned_mesh(VkCommandBuffer cmd, uint32_t fi, const render::SkinnedMeshCmd& m, int32_t head_bone)
{
    if (!m.mesh_key) {
        return nullptr;
    }
    auto [entry, inserted] = skinned_meshes_.try_emplace(m.mesh_key);
    auto& cached = entry->second;
    const bool hit = !inserted && cached.src_cs_bone_data == m.src_cs_bone_data && cached.src_cs_bone_size == m.src_cs_bone_size
        && cached.src_vertex_num == m.vertex_num && cached.src_offset_num == m.offset_num && cached.src_bone_flag == m.bone_flag;
    if (hit && (head_bone < 0 || cached.HeadBone == head_bone)) {
        return &cached;
    }
    if (!hit && !inserted) {
        Retire_Skin(cached);
        cached = {};
    }

    std::vector<SkinInfluenceGpu> infs;
    std::vector<SkinnedVertMetaGpu> verts;
    std::vector<uint32_t> indices;
    const bool decoded = render::parse_skinned_cs_bone_data(m, infs, verts, indices);
    if (decoded && head_bone >= 0) {
        cached.HeadBone = head_bone;
        cached.HasHeadBounds = render::Compute_Head_Bone_Bounds(infs, static_cast<uint32_t>(head_bone), cached.HeadCenter, cached.HeadInvExtent);
    }
    if (hit) {
        return &cached;
    }
    if (!decoded) {
        skinned_meshes_.erase(entry);
        return nullptr;
    }
    if (!upload_buffer(cmd, fi, infs.data(), infs.size() * sizeof(SkinInfluenceGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.inf_ssbo)
        || !upload_buffer(cmd, fi, verts.data(), verts.size() * sizeof(SkinnedVertMetaGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.vert_ssbo)
        || !upload_buffer(cmd, fi, indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, cached.ibo)) {
        Retire_Skin(cached);
        skinned_meshes_.erase(entry);
        return nullptr;
    }
    cached.index_count = static_cast<uint32_t>(indices.size());
    render::Skin_UV_Range(verts, cached.uv_unit_u, cached.uv_unit_v);
    cached.src_cs_bone_data = m.src_cs_bone_data; cached.src_cs_bone_size = m.src_cs_bone_size;
    cached.src_vertex_num = m.vertex_num; cached.src_offset_num = m.offset_num; cached.src_bone_flag = m.bone_flag;
    return &cached;
}

// Fit along the principal axis of the shadow mesh.
static void Fit_Capsule(CachedShadowMesh& mesh)
{
    if (mesh.Points.empty()) {
        return;
    }
    const float weight = 1.0f / static_cast<float>(mesh.Points.size());
    for (const auto& point : mesh.Points) {
        for (int axis = 0; axis < 3; ++axis) {
            mesh.LocalCenter[axis] += point[axis];
        }
    }
    for (float& value : mesh.LocalCenter) {
        value *= weight;
    }
    auto offset = [&](const std::array<float, 3>& point) {
        return std::array<float, 3> { point[0] - mesh.LocalCenter[0], point[1] - mesh.LocalCenter[1], point[2] - mesh.LocalCenter[2] };
    };
    float covariance[3][3] {};
    for (const auto& point : mesh.Points) {
        const auto delta = offset(point);
        for (int row = 0; row < 3; ++row) {
            for (int column = row; column < 3; ++column) {
                covariance[row][column] += delta[row] * delta[column];
            }
        }
    }
    mesh.LocalTrace = (covariance[0][0] + covariance[1][1] + covariance[2][2]) * weight;
    if (!(mesh.LocalTrace > 1e-6f)) {
        return;
    }

    int largest = 0;
    for (int row = 1; row < 3; ++row) {
        if (covariance[row][row] > covariance[largest][largest]) {
            largest = row;
        }
        for (int column = 0; column < row; ++column) {
            covariance[row][column] = covariance[column][row];
        }
    }
    mesh.LocalAxis[largest] = 1.0f;
    for (int iteration = 0; iteration < 6; ++iteration) {
        float next[3];
        for (int row = 0; row < 3; ++row) {
            next[row] = render::Dot3(covariance[row], mesh.LocalAxis);
        }
        if (!render::Normalize(next, 1e-5f)) {
            break;
        }
        std::copy_n(next, 3, mesh.LocalAxis);
    }

    float low = 1e30f, high = -1e30f, radial_sum = 0.0f;
    for (const auto& point : mesh.Points) {
        auto delta = offset(point);
        const float along = render::Dot3(delta.data(), mesh.LocalAxis);
        low = std::min(low, along);
        high = std::max(high, along);
        for (int axis = 0; axis < 3; ++axis) {
            delta[axis] -= along * mesh.LocalAxis[axis];
        }
        radial_sum += render::Dot3(delta.data(), delta.data());
    }
    mesh.LocalMidT = 0.5f * (low + high);
    mesh.LocalHalfSpan = 0.5f * (high - low);
    mesh.LocalPerpRms = std::sqrt(radial_sum * weight) * 1.15f;
    mesh.HasCapsule = true;
}

const CachedShadowMesh* AssetCache::get_shadow_mesh(const render::ShadowVolumeCmd& s)
{
    if (!s.mesh_key) {
        return nullptr;
    }
    if (auto it = shadow_meshes_.find(s.mesh_key); it != shadow_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == s.src_cs_bone_data && c.src_cs_bone_size == s.src_cs_bone_size && c.src_normal_count == s.normal_count) {
            return &it->second;
        }
        shadow_meshes_.erase(it);
    }
    CachedShadowMesh parsed;
    if (!render::parse_shadow_cs_bone_data(s, parsed)) {
        return nullptr;
    }
    parsed.Points.reserve(parsed.faces.size() * 3 + parsed.edges.size() * 2);
    auto collect = [&](const auto& elements) {
        for (const auto& element : elements) {
            for (const auto& point : element.v) {
                parsed.Points.push_back({ point[0], point[1], point[2] });
            }
        }
    };
    collect(parsed.faces);
    collect(parsed.edges);
    std::sort(parsed.Points.begin(), parsed.Points.end());
    parsed.Points.erase(std::unique(parsed.Points.begin(), parsed.Points.end()), parsed.Points.end());
    parsed.Points.shrink_to_fit();

    Fit_Capsule(parsed);
    parsed.src_cs_bone_data = s.src_cs_bone_data;
    parsed.src_cs_bone_size = s.src_cs_bone_size;
    parsed.src_normal_count = s.normal_count;
    return &shadow_meshes_.emplace(s.mesh_key, std::move(parsed)).first->second;
}

const CachedTexture& AssetCache::get_texture(VkCommandBuffer cmd, uint32_t fi, const render::MaterialState& mat, bool toon)
{
    if (!mat.decoded_tex || mat.decoded_tex->empty() || !mat.decoded_tex->width || !mat.decoded_tex->height) {
        return white_tex_;
    }
    const auto& dec = *mat.decoded_tex;
    auto prepare_surface = [&](CachedTexture& texture) {
        if (!toon || !dec.Surface || texture.Surface.view) {
            return;
        }
        const auto& map = *dec.Surface;
        CachedTexture surface {};
        if (upload_texture_rgba8(cmd, fi, reinterpret_cast<const uint8_t*>(map.Pixels.data()), map.Width, map.Height, Mips::Surface, surface)) {
            texture.Surface = surface;
            texture.byte_size += surface.byte_size;
            tex_vram_bytes_ += surface.byte_size;
        }
    };
    TextureKey key { dec.content_hash, dec.width, dec.height, toon && !dec.Surface };
    if (auto it = textures_.find(key); it != textures_.end()) {
        it->second.last_used_frame = frame_num_;
        prepare_surface(it->second);
        return it->second;
    }
    std::vector<uint8_t> paint;
    const auto* pixels = dec.pixels();
    if (key.toon && dec.Toon) {
        pixels = dec.Toon->data();
    }
    else if (key.toon) {
        if (async_toon_) {
            paint = Request_Palette(key, mat.decoded_tex);
            if (paint.empty()) {
                return get_texture(cmd, fi, mat, false);
            }
        }
        else {
            render::Toon_Palette(pixels, static_cast<size_t>(dec.width) * dec.height * 4, paint);
        }
        pixels = paint.data();
    }

    CachedTexture created {};
    created.content_hash = dec.content_hash;
    if (!upload_texture_rgba8(cmd, fi, pixels, dec.width, dec.height, dec.rgba_shared ? Mips::Replacement : Mips::Generate, created)) {
        return white_tex_;
    }
    tex_vram_bytes_ += created.byte_size;
    prepare_surface(created);
    return textures_.emplace(key, created).first->second;
}

} // namespace vk
