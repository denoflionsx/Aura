// Vulkan GPU asset cache: static/skinned/shadow meshes & PS2/HD textures with alpha-weighted mipmaps.
#include "vk/vk_assets.h"

#include "render/scene_capture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vk {

AssetCache::~AssetCache() { shutdown(); }

bool AssetCache::init(Context& ctx, StagingRing& staging)
{
    ctx_ = &ctx;
    staging_ = &staging;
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
    supports_linear_blit_ = (fp.optimalTilingFeatures & kBlitFlags) == kBlitFlags;
    create_samplers();
    const uint8_t white_px[4] = { 0x80, 0x80, 0x80, 0x80 };
    bool ok = ctx_->submit_immediate([&](VkCommandBuffer cmd) {
        upload_texture_rgba8(cmd, 0, white_px, 1, 1, false, false, white_tex_);
    });
    staging_->reset(0);
    return ok;
}

void AssetCache::shutdown()
{
    if (!ctx_ || !ctx_->valid()) return;
    VkDevice dev = ctx_->device();
    vkDeviceWaitIdle(dev);

    for (auto& [k, m] : static_meshes_) retire_buffer(m.vbo);
    static_meshes_.clear();
    for (auto& [k, m] : skinned_meshes_) { retire_buffer(m.inf_ssbo); retire_buffer(m.vert_ssbo); retire_buffer(m.ibo); }
    skinned_meshes_.clear();
    shadow_meshes_.clear();
    for (auto& [k, t] : textures_) retire_texture(t);
    textures_.clear();
    tex_vram_bytes_ = 0;
    retire_texture(white_tex_);

    frame_num_ += 100;
    flush_deferred();

    auto kill_samp = [&](VkSampler& s) { if (s) { vkDestroySampler(dev, s, nullptr); s = VK_NULL_HANDLE; } };
    for (int f = 0; f < 4; f++) for (int u = 0; u < 2; u++) for (int v = 0; v < 2; v++) kill_samp(samplers_[f][u][v]);
    kill_samp(linear_clamp_);
    kill_samp(nearest_clamp_);
    ctx_ = nullptr;
    staging_ = nullptr;
}

void AssetCache::create_samplers()
{
    VkDevice dev = ctx_->device();
    float max_aniso = ctx_->has_anisotropy() ? std::min(16.0f, ctx_->max_anisotropy()) : 1.0f;

    for (int f = 0; f < 4; f++) {
        for (int u = 0; u < 2; u++) {
            for (int v = 0; v < 2; v++) {
                VkSamplerCreateInfo ci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
                ci.magFilter = ci.minFilter = (f == 3) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
                ci.mipmapMode = (f < 2) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
                ci.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                ci.anisotropyEnable = (f == 0 && ctx_->has_anisotropy()) ? VK_TRUE : VK_FALSE;
                ci.maxAnisotropy = (f == 0) ? max_aniso : 1.0f;
                ci.maxLod = (f < 2) ? VK_LOD_CLAMP_NONE : 0.0f;
                vkCreateSampler(dev, &ci, nullptr, &samplers_[f][u][v]);
            }
        }
    }

    VkSamplerCreateInfo ci { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    ci.magFilter = ci.minFilter = VK_FILTER_LINEAR;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.maxLod = VK_LOD_CLAMP_NONE;
    vkCreateSampler(dev, &ci, nullptr, &linear_clamp_);
    ci.magFilter = ci.minFilter = VK_FILTER_NEAREST;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    vkCreateSampler(dev, &ci, nullptr, &nearest_clamp_);
}

VkSampler AssetCache::get_sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const
{
    uint32_t wms = static_cast<uint32_t>(clamp & 3u), wmt = static_cast<uint32_t>((clamp >> 2) & 3u);
    int wu = (wms == 1u || wms == 2u) ? 1 : 0, wv = (wmt == 1u || wmt == 2u) ? 1 : 0;
    int fv = (mode == host::TextureFilterMode::ClassicPS2) ? (((tex1 >> 5) & 1u) ? 2 : 3) : static_cast<int>(mode);
    return samplers_[fv][wu][wv];
}

VkSampler AssetCache::get_ui_sampler(uint64_t clamp, bool nearest) const
{
    uint32_t wms = static_cast<uint32_t>(clamp & 3u), wmt = static_cast<uint32_t>((clamp >> 2) & 3u);
    return samplers_[nearest ? 3 : 2][(wms == 1u || wms == 2u) ? 1 : 0][(wmt == 1u || wmt == 2u) ? 1 : 0];
}

void AssetCache::retire_buffer(GpuBuffer& b)
{
    if (b.buffer) { deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, b.buffer, VK_NULL_HANDLE, VK_NULL_HANDLE, b.alloc }); b = {}; }
}

void AssetCache::retire_texture(CachedTexture& t)
{
    if (t.image || t.view) {
        deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, VK_NULL_HANDLE, t.image, t.view, t.alloc });
        t.image = VK_NULL_HANDLE; t.view = VK_NULL_HANDLE; t.alloc = VK_NULL_HANDLE;
    }
}

void AssetCache::flush_deferred()
{
    if (!ctx_ || !ctx_->valid()) return;
    VkDevice dev = ctx_->device();
    VmaAllocator alloc = ctx_->allocator();
    size_t write = 0;
    for (const auto& d : deferred_) {
        if (d.retire_frame <= frame_num_) {
            if (d.view) {
                if (on_view_destroyed_) on_view_destroyed_(d.view);
                vkDestroyImageView(dev, d.view, nullptr);
            }
            if (d.img) vmaDestroyImage(alloc, d.img, d.alloc);
            if (d.buf) {
                if (on_buf_destroyed_) on_buf_destroyed_(d.buf);
                vmaDestroyBuffer(alloc, d.buf, d.alloc);
            }
        } else {
            deferred_[write++] = d;
        }
    }
    deferred_.resize(write);
}

void AssetCache::evict_lru_textures()
{
    if (tex_vram_bytes_ <= max_tex_vram_bytes_) return;
    std::vector<std::pair<uint64_t, TextureKey>> order;
    order.reserve(textures_.size());
    for (const auto& [k, t] : textures_) if (t.last_used_frame + 4 < frame_num_) order.push_back({ t.last_used_frame, k });
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [_, key] : order) {
        if (tex_vram_bytes_ <= (max_tex_vram_bytes_ * 3) / 4) break;
        if (auto it = textures_.find(key); it != textures_.end()) {
            tex_vram_bytes_ -= std::min(tex_vram_bytes_, it->second.byte_size);
            retire_texture(it->second);
            textures_.erase(it);
        }
    }
}

void AssetCache::begin_frame(uint32_t, uint64_t frame_num)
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
            retire_buffer(it->second.inf_ssbo); retire_buffer(it->second.vert_ssbo); retire_buffer(it->second.ibo);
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

    VkBufferCreateInfo bci { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = bytes; bci.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT; bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci {}; aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(ctx_->allocator(), &bci, &aci, &out.buffer, &out.alloc, nullptr) != VK_SUCCESS) return false;
    out.size = bytes;

    VkBufferCopy region { slice.offset, 0, bytes };
    vkCmdCopyBuffer(cmd, slice.buffer, out.buffer, 1, &region);
    VkBufferMemoryBarrier bar { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, out.buffer, 0, bytes };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
        0, 0, nullptr, 1, &bar, 0, nullptr);
    return true;
}

bool AssetCache::upload_texture_rgba8(VkCommandBuffer cmd, uint32_t fi, const uint8_t* rgba, uint32_t w, uint32_t h, bool gen_mips,
    bool replacement, CachedTexture& out)
{
    if (!rgba || w == 0 || h == 0) return false;
    uint32_t mips = gen_mips ? render::mip_level_count(w, h) : 1u;

    render::MipLevel descs[16] {};
    size_t total_vram = 0;
    for (uint32_t i = 0, mw = w, mh = h; i < mips; i++, mw = std::max(1u, mw / 2), mh = std::max(1u, mh / 2)) {
        descs[i] = { mw, mh, total_vram };
        total_vram += static_cast<size_t>(mw) * mh * 4;
    }

    // Replacement textures of 512x512 pixels' worth or more get GPU mipmaps (RGB pre-bled where transparent, tex_replace.cpp); others the alpha-weighted CPU box filter.
    const bool use_gpu_mips = (replacement && mips > 1 && supports_linear_blit_ && static_cast<size_t>(w) * h >= 262144u);
    const size_t base_bytes = static_cast<size_t>(w) * h * 4;
    const size_t upload_bytes = use_gpu_mips ? base_bytes : total_vram;
    const uint8_t* src_upload = rgba;

    if (mips > 1 && !use_gpu_mips) {
        render::build_mip_chain(rgba, w, h, mips, mip_scratch_, descs);
        src_upload = mip_scratch_.data();
    }

    StagingSlice slice = staging_->alloc(fi, static_cast<VkDeviceSize>(upload_bytes), 16);
    if (!slice.mapped) return false;
    std::memcpy(slice.mapped, src_upload, upload_bytes);

    VkImageCreateInfo ici { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = VK_FORMAT_R8G8B8A8_UNORM; ici.extent = { w, h, 1 };
    ici.mipLevels = mips; ici.arrayLayers = 1; ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | (use_gpu_mips ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u);
    VmaAllocationCreateInfo aci {}; aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(ctx_->allocator(), &ici, &aci, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;

    VkImageMemoryBarrier bar { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED,
        out.image, { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1 } };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &bar);

    if (use_gpu_mips) {
        VkBufferImageCopy copy0 { slice.offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { w, h, 1 } };
        vkCmdCopyBufferToImage(cmd, slice.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy0);

        // A layout barrier on one mip level, after transfer work.
        auto mip_layout = [&](uint32_t level, VkImageLayout from, VkImageLayout to, VkAccessFlags src_access, VkAccessFlags dst_access,
                              VkPipelineStageFlags dst_stage) {
            VkImageMemoryBarrier mb { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, src_access, dst_access, from, to,
                VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, out.image, { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, 1 } };
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, dst_stage, 0, 0, nullptr, 0, nullptr, 1, &mb);
        };
        for (uint32_t i = 1; i < mips; i++) {
            mip_layout(i - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

            VkImageBlit blit {};
            blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, 1 };
            blit.srcOffsets[1] = { static_cast<int32_t>(descs[i - 1].w), static_cast<int32_t>(descs[i - 1].h), 1 };
            blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
            blit.dstOffsets[1] = { static_cast<int32_t>(descs[i].w), static_cast<int32_t>(descs[i].h), 1 };
            vkCmdBlitImage(cmd, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

            mip_layout(i - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
        mip_layout(mips - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    } else {
        VkBufferImageCopy copies[16] {};
        for (uint32_t i = 0; i < mips; i++) {
            copies[i] = { slice.offset + descs[i].offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 }, { 0, 0, 0 }, { descs[i].w, descs[i].h, 1 } };
        }
        vkCmdCopyBufferToImage(cmd, slice.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mips, copies);

        bar.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; bar.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        bar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; bar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &bar);
    }

    VkImageViewCreateInfo ivci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, out.image, VK_IMAGE_VIEW_TYPE_2D,
        VK_FORMAT_R8G8B8A8_UNORM, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1 } };
    if (vkCreateImageView(ctx_->device(), &ivci, nullptr, &out.view) != VK_SUCCESS) { retire_texture(out); return false; }

    out.MinAlpha = 255;
    out.MaxAlpha = 0;
    for (size_t index = 3; index < base_bytes; index += 4) {
        out.MinAlpha = std::min(out.MinAlpha, rgba[index]);
        out.MaxAlpha = std::max(out.MaxAlpha, rgba[index]);
    }
    out.width = w; out.height = h; out.mip_levels = mips;
    out.byte_size = static_cast<uint64_t>(total_vram); out.last_used_frame = frame_num_;
    return true;
}

const CachedStaticMesh* AssetCache::get_static_mesh(VkCommandBuffer cmd, uint32_t fi, const render::StaticMeshCmd& m)
{
    if (!m.mesh_key || !m.src_vertex || !m.src_normal || m.vertex_num < 3) {
        return nullptr;
    }
    if (auto it = static_meshes_.find(m.mesh_key); it != static_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_vertex == m.src_vertex && c.src_normal == m.src_normal && c.src_color == m.src_color
            && c.src_st == m.src_st && c.src_vertex_num == m.vertex_num && c.src_model_type == m.model_type
            && c.src_vertex_scale == m.vertex_scale) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        retire_buffer(it->second.vbo);
        static_meshes_.erase(it);
    }

    std::vector<render::StaticVertex> tris;
    tris.reserve(static_cast<size_t>(m.vertex_num) * 3);
    CachedStaticMesh cached {};
    if (!render::build_static_tris(m.src_vertex, m.src_normal, m.src_color, m.src_st,
            m.vertex_num, m.model_type, m.vertex_scale, tris, cached.uv_unit_u, cached.uv_unit_v)
        || !upload_buffer(cmd, fi, tris.data(), tris.size() * sizeof(render::StaticVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, cached.vbo)) {
        return nullptr;
    }
    cached.UniformAlpha = static_cast<uint8_t>(tris.front().rgba >> 24);
    for (const auto& vertex : tris) {
        if ((vertex.rgba >> 24) != cached.UniformAlpha) {
            cached.UniformAlpha = 0;
            break;
        }
    }

    // Group nearby triangles without letting the sky dome span the field.
    constexpr float max_extent = 1536.0f;
    for (size_t index = 0; index < tris.size(); index += 3) {
        const auto& first = tris[index];
        MeshBounds box { { first.px, first.py, first.pz }, { first.px, first.py, first.pz } };
        for (size_t jndex = index + 1; jndex < index + 3; ++jndex) {
            const auto& vertex = tris[jndex];
            const float point[] { vertex.px, vertex.py, vertex.pz };
            for (int axis = 0; axis < 3; ++axis) {
                box.Low[axis] = std::min(box.Low[axis], point[axis]);
                box.High[axis] = std::max(box.High[axis], point[axis]);
            }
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
    cached.vertex_count = static_cast<uint32_t>(tris.size());
    cached.src_vertex = m.src_vertex; cached.src_normal = m.src_normal; cached.src_color = m.src_color; cached.src_st = m.src_st;
    cached.src_vertex_num = m.vertex_num; cached.src_model_type = m.model_type; cached.src_vertex_scale = m.vertex_scale;
    cached.last_used_frame = frame_num_;
    return &static_meshes_.emplace(m.mesh_key, std::move(cached)).first->second;
}

const CachedSkinnedMesh* AssetCache::get_skinned_mesh(VkCommandBuffer cmd, uint32_t fi, const render::SkinnedMeshCmd& m)
{
    if (!m.mesh_key) {
        return nullptr;
    }
    if (auto it = skinned_meshes_.find(m.mesh_key); it != skinned_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == m.src_cs_bone_data && c.src_cs_bone_size == m.src_cs_bone_size
            && c.src_vertex_num == m.vertex_num && c.src_offset_num == m.offset_num && c.src_bone_flag == m.bone_flag) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        retire_buffer(it->second.inf_ssbo); retire_buffer(it->second.vert_ssbo); retire_buffer(it->second.ibo);
        skinned_meshes_.erase(it);
    }

    std::vector<SkinInfluenceGpu> infs;
    std::vector<SkinnedVertMetaGpu> verts;
    std::vector<uint32_t> indices;
    if (!render::parse_skinned_cs_bone_data(m, infs, verts, indices)) return nullptr;

    CachedSkinnedMesh cached {};
    if (!upload_buffer(cmd, fi, infs.data(), infs.size() * sizeof(SkinInfluenceGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.inf_ssbo)
        || !upload_buffer(cmd, fi, verts.data(), verts.size() * sizeof(SkinnedVertMetaGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.vert_ssbo)
        || !upload_buffer(cmd, fi, indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, cached.ibo)) {
        retire_buffer(cached.inf_ssbo); retire_buffer(cached.vert_ssbo); retire_buffer(cached.ibo);
        return nullptr;
    }
    cached.index_count = static_cast<uint32_t>(indices.size());
    cached.vert_count = static_cast<uint32_t>(verts.size());
    if (!verts.empty()) {
        float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
        for (const auto& vt : verts) {
            min_u = std::min(min_u, vt.u); max_u = std::max(max_u, vt.u);
            min_v = std::min(min_v, vt.v); max_v = std::max(max_v, vt.v);
        }
        cached.uv_unit_u = (min_u >= -1e-4f && max_u <= 1.0f + 1e-4f);
        cached.uv_unit_v = (min_v >= -1e-4f && max_v <= 1.0f + 1e-4f);
    }
    cached.src_cs_bone_data = m.src_cs_bone_data; cached.src_cs_bone_size = m.src_cs_bone_size;
    cached.src_vertex_num = m.vertex_num; cached.src_offset_num = m.offset_num; cached.src_bone_flag = m.bone_flag;
    cached.last_used_frame = frame_num_;
    return &skinned_meshes_.emplace(m.mesh_key, std::move(cached)).first->second;
}

const CachedShadowMesh* AssetCache::get_shadow_mesh(const render::ShadowVolumeCmd& s)
{
    if (!s.mesh_key) {
        return nullptr;
    }
    if (auto it = shadow_meshes_.find(s.mesh_key); it != shadow_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == s.src_cs_bone_data && c.src_cs_bone_size == s.src_cs_bone_size && c.src_normal_count == s.normal_count) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        shadow_meshes_.erase(it);
    }
    CachedShadowMesh parsed;
    if (!render::parse_shadow_cs_bone_data(s, parsed)) return nullptr;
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
    parsed.src_cs_bone_data = s.src_cs_bone_data; parsed.src_cs_bone_size = s.src_cs_bone_size;
    parsed.src_normal_count = s.normal_count; parsed.last_used_frame = frame_num_;
    return &shadow_meshes_.emplace(s.mesh_key, std::move(parsed)).first->second;
}

void AssetCache::build_shadow_vertices(const CachedShadowMesh& mesh, const float light_normal[3], bool flip_winding, std::vector<ShadowVolumeVertex>& out_verts)
{
    render::build_shadow_vertices(mesh, light_normal, flip_winding, out_verts);
}

const CachedTexture& AssetCache::get_texture(VkCommandBuffer cmd, uint32_t fi, const render::MaterialState& mat)
{
    if (!mat.decoded_tex || mat.decoded_tex->empty() || !mat.decoded_tex->width || !mat.decoded_tex->height) return white_tex_;
    const auto& dec = *mat.decoded_tex;
    TextureKey key { dec.content_hash, dec.width, dec.height };
    if (auto it = textures_.find(key); it != textures_.end()) {
        it->second.last_used_frame = frame_num_;
        return it->second;
    }
    CachedTexture created {};
    if (!upload_texture_rgba8(cmd, fi, dec.pixels(), dec.width, dec.height, true, dec.rgba_shared != nullptr, created)) return white_tex_;
    created.content_hash = dec.content_hash;
    tex_vram_bytes_ += created.byte_size;
    return textures_.emplace(key, created).first->second;
}

} // namespace vk
