// Vulkan GPU asset cache: static/skinned/shadow meshes & PS2/HD textures with alpha-weighted mipmaps.
#include "vk/vk_assets.h"

#include "render/scene_capture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vk {

namespace {

inline bool is_adc_skip(int8_t flag_byte)
{
    uint32_t flag = static_cast<uint32_t>(static_cast<int32_t>(flag_byte));
    return ((((flag & 0xFFFFu) + 0x7FFFu) & 0x8000u) != 0);
}

inline uint32_t decode_bone_idx(uint32_t adrs, uint32_t bone_count)
{
    uint32_t idx = (adrs >= 20u) ? ((adrs - 20u) / 4u) : 0u;
    return (bone_count > 0 && idx >= bone_count) ? 0u : idx;
}

inline SkinInfluenceGpu make_influence(const float* pos, uint32_t norm_u32, float weight, uint32_t bone_idx, int8_t& out_adc)
{
    out_adc = static_cast<int8_t>((norm_u32 >> 24) & 0xFFu);
    return {
        pos[0], pos[1], pos[2], weight,
        static_cast<int8_t>(norm_u32 & 0xFFu) / 127.0f,
        static_cast<int8_t>((norm_u32 >> 8) & 0xFFu) / 127.0f,
        static_cast<int8_t>((norm_u32 >> 16) & 0xFFu) / 127.0f,
        bone_idx
    };
}

inline SkinnedVertMetaGpu make_skin_meta(uint32_t first_inf, uint32_t inf_count, uint32_t st_raw)
{
    return {
        first_inf, inf_count,
        static_cast<float>(static_cast<uint16_t>(st_raw & 0xFFFFu)) / 4096.0f,
        static_cast<float>(static_cast<uint16_t>(st_raw >> 16)) / 4096.0f,
        0x80808080u, 0u
    };
}

// Parse Decode_Mmat02's csBoneData (mc03b multi-bone or mc03m single-bone) into GPU SSBO arrays.
// All VU1 blocks emit PRE=0 GIFtags, forming one continuous TRISTRIP across block boundaries.
bool parse_skinned_cs_bone_data(const render::SkinnedMeshCmd& m,
    std::vector<SkinInfluenceGpu>& out_infs, std::vector<SkinnedVertMetaGpu>& out_verts, std::vector<uint32_t>& out_indices)
{
    if (!m.src_cs_bone_data || m.src_cs_bone_size == 0 || m.vertex_num == 0) return false;
    const uint32_t* base = static_cast<const uint32_t*>(m.src_cs_bone_data);
    const uint32_t* end = base + m.src_cs_bone_size * 4;
    std::vector<int8_t> all_adc;
    all_adc.reserve(m.vertex_num);

    if (m.offset_num > 0) { // mc03b multi-bone
        const uint32_t* p = base;
        for (uint32_t parsed = 0; parsed < m.vertex_num && p + 6 < end;) {
            if ((p[4] & 0xFF00FFFFu) != 0x6900C001u) break;
            uint32_t tonum = (p[4] >> 16) & 0xFFu;
            if (tonum == 0) break;

            const uint16_t* inf16 = reinterpret_cast<const uint16_t*>(p + 5);
            const uint32_t* pos_tag = p + 5 + (tonum * 3 + 1) / 2;
            const uint32_t* norm_tag = pos_tag + 1 + tonum * 3;
            const uint32_t* st_block = norm_tag + 1 + tonum;
            if (st_block + 5 >= end) break;
            uint32_t tvnum = (st_block[4] >> 16) & 0xFFu;
            if (st_block + 5 + tvnum > end) break;

            const float* pos_f = reinterpret_cast<const float*>(pos_tag + 1);
            const uint32_t* norm_u32 = norm_tag + 1;
            const uint32_t* st_u32 = st_block + 5;

            for (uint32_t v = 0, inf_i = 0; v < tvnum && inf_i < tonum; v++) {
                uint32_t count = std::min(std::max<uint32_t>(1u, inf16[inf_i * 3 + 2]), tonum - inf_i);
                out_verts.push_back(make_skin_meta(static_cast<uint32_t>(out_infs.size()), count, st_u32[v]));
                int8_t adc = 0;
                for (uint32_t c = 0; c < count; c++, inf_i++) {
                    int8_t na = 0;
                    out_infs.push_back(make_influence(pos_f + inf_i * 3, norm_u32[inf_i],
                        inf16[inf_i * 3] / 4096.0f, decode_bone_idx(inf16[inf_i * 3 + 1], m.bone_count), na));
                    if (c == 0) adc = na;
                }
                all_adc.push_back(adc);
            }
            parsed += tvnum;
            p += tvnum + 13 + (tonum + 1 + ((tonum * 3 + 1) / 2 + 6 + tonum * 3));
        }
    } else { // mc03m single-bone (chunks of up to 82 vertices)
        const uint32_t* p = base + 1;
        for (uint32_t rem = m.vertex_num; rem > 0 && p + 12 < end;) {
            uint32_t k = std::min(rem, 82u);
            uint32_t bone_idx = decode_bone_idx(p[7], m.bone_count);
            const float* pos_f = reinterpret_cast<const float*>(p + 12);
            const uint32_t* norm_u32 = p + 12 + k * 3 + 1;
            const uint32_t* st_u32 = norm_u32 + k + 4;
            if (st_u32 + k > end) break;

            for (uint32_t i = 0; i < k; i++) {
                int8_t adc = 0;
                out_verts.push_back(make_skin_meta(static_cast<uint32_t>(out_infs.size()), 1, st_u32[i]));
                out_infs.push_back(make_influence(pos_f + i * 3, norm_u32[i], 1.0f, bone_idx, adc));
                all_adc.push_back(adc);
            }
            rem -= k;
            p += k + 6 + (k + 1 + (k * 3 + 12));
        }
    }

    for (uint32_t v = 2; v < static_cast<uint32_t>(out_verts.size()); v++) {
        if (is_adc_skip(all_adc[v])) continue;
        out_indices.push_back(v - 2);
        out_indices.push_back(v - 1);
        out_indices.push_back(v);
    }
    return !out_indices.empty();
}

bool parse_shadow_cs_bone_data(const render::ShadowVolumeCmd& s, CachedShadowMesh& out)
{
    if (!s.src_cs_bone_data || s.src_cs_bone_size < 16 || s.normal_count == 0) return false;
    const uint8_t* ptr = static_cast<const uint8_t*>(s.src_cs_bone_data);
    const uint8_t* end = ptr + s.src_cs_bone_size;
    if (ptr + 16 + s.normal_count * 16 > end) return false;
    ptr += 16;

    out.normals.resize(s.normal_count);
    for (uint32_t i = 0; i < s.normal_count; i++, ptr += 16) {
        const float* n = reinterpret_cast<const float*>(ptr);
        out.normals[i] = { n[0], n[1], n[2] };
    }
    if (ptr + 48 > end) return false;
    ptr += 48;

    constexpr float kScale = 1.0f / 4096.0f;
    auto norm_idx = [&](uint16_t raw) -> uint32_t {
        uint32_t id = (raw >= 0x212u) ? (raw - 0x212u) : 0u;
        return id < s.normal_count ? id : 0u;
    };

    // Face batches
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        uint32_t unum = vif[2] & 0x7FFFu;
        if (vif[1] != 0x6C01C000u || unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 24 + 16 > end) break;
        for (uint32_t j = 0; j < unum; j++, ptr += 24) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            out.faces.push_back({
                { { v[0] * kScale, v[1] * kScale, v[2] * kScale },
                  { v[4] * kScale, v[5] * kScale, v[6] * kScale },
                  { v[8] * kScale, v[9] * kScale, v[10] * kScale } },
                norm_idx(static_cast<uint16_t>(v[3]))
            });
        }
        ptr += 16;
    }

    if (ptr + 16 > end) return !out.faces.empty();
    ptr += 16;

    // Edge batches
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        uint32_t unum = vif[2] & 0x7FFFu;
        if (vif[1] != 0x6C01C000u || unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 16 + 16 > end) break;
        for (uint32_t j = 0; j < unum; j++, ptr += 16) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            out.edges.push_back({
                { { v[0] * kScale, v[1] * kScale, v[2] * kScale },
                  { v[4] * kScale, v[5] * kScale, v[6] * kScale } },
                norm_idx(static_cast<uint16_t>(v[3])), norm_idx(static_cast<uint16_t>(v[7]))
            });
        }
        ptr += 16;
    }
    return !out.faces.empty() || !out.edges.empty();
}

} // namespace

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

void AssetCache::apply_frame_invalidations(uint64_t scene_frame_id, const std::vector<uint64_t>& dead_meshes)
{
    if (scene_frame_id == 0 || scene_frame_id == last_inv_scene_frame_id_) return;
    last_inv_scene_frame_id_ = scene_frame_id;
    for (uint64_t k : dead_meshes) {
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
    uint32_t mips = (gen_mips && (w > 1 || h > 1)) ? std::min<uint32_t>(16u, static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(w, h))))) + 1u) : 1u;

    struct MipDesc { uint32_t mw, mh; size_t off; };
    MipDesc descs[16] {};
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
        mip_scratch_.resize(total_vram);
        std::memcpy(mip_scratch_.data(), rgba, base_bytes);
        for (uint32_t i = 1; i < mips; i++) {
            uint32_t sw = descs[i - 1].mw, sh = descs[i - 1].mh, dw = descs[i].mw, dh = descs[i].mh;
            const uint8_t* sp = mip_scratch_.data() + descs[i - 1].off;
            uint8_t* dp = mip_scratch_.data() + descs[i].off;
            for (uint32_t y = 0; y < dh; y++) {
                const uint8_t* r0 = sp + static_cast<size_t>(y * 2) * sw * 4;
                const uint8_t* r1 = sp + static_cast<size_t>(std::min(y * 2 + 1, sh - 1)) * sw * 4;
                uint8_t* dst = dp + static_cast<size_t>(y) * dw * 4;
                for (uint32_t x = 0; x < dw; x++, dst += 4) {
                    size_t x0 = static_cast<size_t>(x * 2) * 4;
                    size_t x1 = static_cast<size_t>(std::min(x * 2 + 1, sw - 1)) * 4;
                    const uint8_t* p0 = r0 + x0;
                    const uint8_t* p1 = r0 + x1;
                    const uint8_t* p2 = r1 + x0;
                    const uint8_t* p3 = r1 + x1;
                    uint32_t a0 = p0[3], a1 = p1[3], a2 = p2[3], a3 = p3[3];
                    uint32_t a_sum = a0 + a1 + a2 + a3, half = a_sum >> 1;
                    const bool flat = a0 == a1 && a0 == a2 && a0 == a3; // (also covers a_sum == 0)
                    for (int c = 0; c < 3; c++) {
                        dst[c] = static_cast<uint8_t>(flat ? (uint32_t(p0[c]) + p1[c] + p2[c] + p3[c] + 2) >> 2
                                                           : (p0[c] * a0 + p1[c] * a1 + p2[c] * a2 + p3[c] * a3 + half) / a_sum);
                    }
                    dst[3] = static_cast<uint8_t>((a_sum + 2) >> 2); // (a0 when flat)
                }
            }
        }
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
            blit.srcOffsets[1] = { static_cast<int32_t>(descs[i - 1].mw), static_cast<int32_t>(descs[i - 1].mh), 1 };
            blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
            blit.dstOffsets[1] = { static_cast<int32_t>(descs[i].mw), static_cast<int32_t>(descs[i].mh), 1 };
            vkCmdBlitImage(cmd, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

            mip_layout(i - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
        mip_layout(mips - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    } else {
        VkBufferImageCopy copies[16] {};
        for (uint32_t i = 0; i < mips; i++) {
            copies[i] = { slice.offset + descs[i].off, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 }, { 0, 0, 0 }, { descs[i].mw, descs[i].mh, 1 } };
        }
        vkCmdCopyBufferToImage(cmd, slice.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mips, copies);

        bar.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; bar.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        bar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; bar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &bar);
    }

    VkImageViewCreateInfo ivci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, out.image, VK_IMAGE_VIEW_TYPE_2D,
        VK_FORMAT_R8G8B8A8_UNORM, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1 } };
    if (vkCreateImageView(ctx_->device(), &ivci, nullptr, &out.view) != VK_SUCCESS) { retire_texture(out); return false; }

    out.width = w; out.height = h; out.mip_levels = mips;
    out.byte_size = static_cast<uint64_t>(total_vram); out.last_used_frame = frame_num_;
    return true;
}

const CachedStaticMesh* AssetCache::get_static_mesh(VkCommandBuffer cmd, uint32_t fi, const render::StaticMeshCmd& m)
{
    if (m.mesh_key == 0 || !m.src_vertex || !m.src_normal || m.vertex_num < 3) return nullptr;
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
    cached.vertex_count = static_cast<uint32_t>(tris.size());
    cached.src_vertex = m.src_vertex; cached.src_normal = m.src_normal; cached.src_color = m.src_color; cached.src_st = m.src_st;
    cached.src_vertex_num = m.vertex_num; cached.src_model_type = m.model_type; cached.src_vertex_scale = m.vertex_scale;
    cached.last_used_frame = frame_num_;
    return &static_meshes_.emplace(m.mesh_key, std::move(cached)).first->second;
}

const CachedSkinnedMesh* AssetCache::get_skinned_mesh(VkCommandBuffer cmd, uint32_t fi, const render::SkinnedMeshCmd& m)
{
    if (m.mesh_key == 0) return nullptr;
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
    if (!parse_skinned_cs_bone_data(m, infs, verts, indices)) return nullptr;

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
    if (s.mesh_key == 0) return nullptr;
    if (auto it = shadow_meshes_.find(s.mesh_key); it != shadow_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == s.src_cs_bone_data && c.src_cs_bone_size == s.src_cs_bone_size && c.src_normal_count == s.normal_count) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        shadow_meshes_.erase(it);
    }
    CachedShadowMesh parsed;
    if (!parse_shadow_cs_bone_data(s, parsed)) return nullptr;
    parsed.src_cs_bone_data = s.src_cs_bone_data; parsed.src_cs_bone_size = s.src_cs_bone_size;
    parsed.src_normal_count = s.normal_count; parsed.last_used_frame = frame_num_;
    return &shadow_meshes_.emplace(s.mesh_key, std::move(parsed)).first->second;
}

void AssetCache::build_shadow_vertices(const CachedShadowMesh& mesh, const float light_normal[3], bool flip_winding, std::vector<ShadowVolumeVertex>& out_verts)
{
    thread_local std::vector<uint8_t> facing;
    facing.resize(mesh.normals.size());
    for (size_t i = 0; i < mesh.normals.size(); i++) {
        float d = mesh.normals[i][0] * light_normal[0] + mesh.normals[i][1] * light_normal[1] + mesh.normals[i][2] * light_normal[2];
        facing[i] = (d < 0.0f) ? 1 : 0; // Matches mc_DrawShadow1 (FMAND VI01, 0x80)
    }

    auto emit_tri = [&](ShadowVolumeVertex a, ShadowVolumeVertex b, ShadowVolumeVertex c) {
        out_verts.push_back(a);
        out_verts.push_back(flip_winding ? c : b);
        out_verts.push_back(flip_winding ? b : c);
    };

    for (const auto& f : mesh.faces) {
        float e = facing[f.normal_idx] ? 0.0f : 1.0f;
        emit_tri({ f.v[0][0], f.v[0][1], f.v[0][2], e }, { f.v[1][0], f.v[1][1], f.v[1][2], e }, { f.v[2][0], f.v[2][1], f.v[2][2], e });
    }
    for (const auto& e : mesh.edges) {
        if (facing[e.n0] == facing[e.n1]) continue;
        ShadowVolumeVertex a0 { e.v[0][0], e.v[0][1], e.v[0][2], 0.0f }, b0 { e.v[1][0], e.v[1][1], e.v[1][2], 0.0f };
        ShadowVolumeVertex a1 { e.v[0][0], e.v[0][1], e.v[0][2], 1.0f }, b1 { e.v[1][0], e.v[1][1], e.v[1][2], 1.0f };
        if (facing[e.n0]) { emit_tri(a0, b0, b1); emit_tri(a0, b1, a1); }
        else { emit_tri(b0, a0, a1); emit_tri(b0, a1, b1); }
    }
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
