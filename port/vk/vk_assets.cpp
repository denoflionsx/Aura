// Vulkan GPU asset cache: static/skinned/shadow meshes & PS2/HD textures with mipmaps.
#include "vk/vk_assets.h"

#include "ps2/ps2_log.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"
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

// Parse Decode_Mmat02's csBoneData (mc03b multi-bone or mc03m single-bone) into GPU SSBO arrays.
bool parse_skinned_cs_bone_data(const render::SkinnedMeshCmd& m,
    std::vector<SkinInfluenceGpu>& out_infs,
    std::vector<SkinnedVertMetaGpu>& out_verts,
    std::vector<uint32_t>& out_indices)
{
    if (!m.src_cs_bone_data || m.src_cs_bone_size == 0 || m.vertex_num == 0) {
        return false;
    }
    const uint32_t* base = static_cast<const uint32_t*>(m.src_cs_bone_data);
    const uint32_t total_words = m.src_cs_bone_size * 4;
    std::vector<int8_t> all_adc;
    all_adc.reserve(m.vertex_num);

    if (m.offset_num > 0) {
        // Multi-bone format (mc03b): walk transNum blocks written by Decode_Mmat02.
        // Note: every block's GIFtag has PRE=0, so the PS2 GS TRISTRIP vertex queue continues
        // seamlessly across block boundaries! Collect all vertices + ADC flags first, then emit
        // the continuous strip once across the whole ccMmat.
        const uint32_t* p = base;
        const uint32_t* end = base + total_words;
        uint32_t verts_parsed = 0;

        while (verts_parsed < m.vertex_num && p + 6 < end) {
            // Header: p[0]=0x03.. transAdrs, p[1]=0x02000000, p[2]=0x01000103, p[3]=0x05000000,
            // p[4] = 0x6900C001 | (tonum << 16)
            if ((p[4] & 0xFF00FFFFu) != 0x6900C001u) {
                break;
            }
            uint32_t tonum = (p[4] >> 16) & 0xFFu;
            if (tonum == 0) break;

            const uint16_t* inf16 = reinterpret_cast<const uint16_t*>(p + 5);
            const uint32_t* pos_tag = p + 5 + (tonum * 3 + 1) / 2;
            if (pos_tag + 1 + tonum * 3 >= end) break;
            const float* pos_f = reinterpret_cast<const float*>(pos_tag + 1);

            const uint32_t* norm_tag = pos_tag + 1 + tonum * 3;
            if (norm_tag + 1 + tonum >= end) break;
            const uint32_t* norm_u32 = norm_tag + 1;

            const uint32_t* st_block = norm_tag + 1 + tonum;
            if (st_block + 5 >= end) break;
            uint32_t tvnum = (st_block[4] >> 16) & 0xFFu;
            if (st_block + 5 + tvnum > end) break;
            const uint32_t* st_u32 = st_block + 5;

            uint32_t inf_i = 0;
            for (uint32_t v = 0; v < tvnum && inf_i < tonum; v++) {
                uint32_t count = inf16[inf_i * 3 + 2];
                if (count == 0) count = 1;
                if (inf_i + count > tonum) count = tonum - inf_i;

                SkinnedVertMetaGpu meta {};
                meta.first_inf = static_cast<uint32_t>(out_infs.size());
                meta.inf_count = count;
                uint32_t st_raw = st_u32[v];
                uint16_t su = static_cast<uint16_t>(st_raw & 0xFFFFu);
                uint16_t sv = static_cast<uint16_t>((st_raw >> 16) & 0xFFFFu);
                meta.u = static_cast<float>(su) / 4096.0f;
                meta.v = static_cast<float>(sv) / 4096.0f;
                meta.rgba = 0x80808080u;

                int8_t adc = 0;
                for (uint32_t c = 0; c < count; c++, inf_i++) {
                    uint16_t pow16 = inf16[inf_i * 3 + 0];
                    uint16_t bone_adrs = inf16[inf_i * 3 + 1];
                    uint32_t bone_idx = (bone_adrs >= 20) ? ((bone_adrs - 20u) / 4u) : 0u;
                    if (bone_idx >= m.bone_count && m.bone_count > 0) bone_idx = 0;

                    uint32_t nu = norm_u32[inf_i];
                    int8_t nx = static_cast<int8_t>(nu & 0xFFu);
                    int8_t ny = static_cast<int8_t>((nu >> 8) & 0xFFu);
                    int8_t nz = static_cast<int8_t>((nu >> 16) & 0xFFu);
                    int8_t na = static_cast<int8_t>((nu >> 24) & 0xFFu);
                    if (c == 0) adc = na;

                    SkinInfluenceGpu inf {};
                    inf.px = pos_f[inf_i * 3 + 0];
                    inf.py = pos_f[inf_i * 3 + 1];
                    inf.pz = pos_f[inf_i * 3 + 2];
                    inf.weight = static_cast<float>(pow16) / 4096.0f;
                    inf.nx = static_cast<float>(nx) / 127.0f;
                    inf.ny = static_cast<float>(ny) / 127.0f;
                    inf.nz = static_cast<float>(nz) / 127.0f;
                    inf.bone_index = bone_idx;
                    out_infs.push_back(inf);
                }
                all_adc.push_back(adc);
                out_verts.push_back(meta);
            }

            verts_parsed += tvnum;
            p += tvnum + 13 + (tonum + 1 + ((tonum * 3 + 1) / 2 + 6 + tonum * 3));
        }
    }
    else {
        // Single-bone format (mc03m): p[0] = 0x01000103, followed by blocks of up to 82 vertices.
        // Every block's GIFtag has PRE=0, so the TRISTRIP continues across 82-vertex boundaries!
        const uint32_t* p = base + 1;
        const uint32_t* end = base + total_words;
        uint32_t remaining = m.vertex_num;

        while (remaining > 0 && p + 12 < end) {
            uint32_t k = remaining > 82 ? 82 : remaining;
            uint32_t matrix_adrs = p[7];
            uint32_t bone_idx = (matrix_adrs >= 20) ? ((matrix_adrs - 20u) / 4u) : 0u;
            if (bone_idx >= m.bone_count && m.bone_count > 0) bone_idx = 0;

            const float* pos_f = reinterpret_cast<const float*>(p + 12);
            const uint32_t* norm_u32 = p + 12 + k * 3 + 1;
            const uint32_t* st_u32 = norm_u32 + k + 4;
            if (st_u32 + k > end) break;

            for (uint32_t i = 0; i < k; i++) {
                uint32_t nu = norm_u32[i];
                int8_t nx = static_cast<int8_t>(nu & 0xFFu);
                int8_t ny = static_cast<int8_t>((nu >> 8) & 0xFFu);
                int8_t nz = static_cast<int8_t>((nu >> 16) & 0xFFu);
                all_adc.push_back(static_cast<int8_t>((nu >> 24) & 0xFFu));

                SkinInfluenceGpu inf {};
                inf.px = pos_f[i * 3 + 0];
                inf.py = pos_f[i * 3 + 1];
                inf.pz = pos_f[i * 3 + 2];
                inf.weight = 1.0f;
                inf.nx = static_cast<float>(nx) / 127.0f;
                inf.ny = static_cast<float>(ny) / 127.0f;
                inf.nz = static_cast<float>(nz) / 127.0f;
                inf.bone_index = bone_idx;

                SkinnedVertMetaGpu meta {};
                meta.first_inf = static_cast<uint32_t>(out_infs.size());
                meta.inf_count = 1;
                uint32_t st_raw = st_u32[i];
                meta.u = static_cast<float>(static_cast<uint16_t>(st_raw & 0xFFFFu)) / 4096.0f;
                meta.v = static_cast<float>(static_cast<uint16_t>((st_raw >> 16) & 0xFFFFu)) / 4096.0f;
                meta.rgba = 0x80808080u;

                out_infs.push_back(inf);
                out_verts.push_back(meta);
            }

            remaining -= k;
            p += k + 6 + (k + 1 + (k * 3 + 12));
        }
    }

    const uint32_t total_v = static_cast<uint32_t>(out_verts.size());
    for (uint32_t v = 2; v < total_v; v++) {
        if (is_adc_skip(all_adc[v])) continue;
        out_indices.push_back(v - 2);
        out_indices.push_back(v - 1);
        out_indices.push_back(v);
    }

    return !out_indices.empty();
}

// Parse DecodeShadowModel's csBoneData buffer into face & edge topology for full-res shadow extrusion.
bool parse_shadow_cs_bone_data(const render::ShadowVolumeCmd& s, CachedShadowMesh& out)
{
    if (!s.src_cs_bone_data || s.src_cs_bone_size < 16 || s.normal_count == 0) {
        return false;
    }
    const uint8_t* ptr = static_cast<const uint8_t*>(s.src_cs_bone_data);
    const uint8_t* end = ptr + s.src_cs_bone_size;

    // sdnVif0 (16 bytes) + normal_count * float[4]
    if (ptr + 16 + s.normal_count * 16 > end) return false;
    ptr += 16;
    out.normals.resize(s.normal_count);
    for (uint32_t i = 0; i < s.normal_count; i++) {
        const float* n = reinterpret_cast<const float*>(ptr);
        out.normals[i] = { n[0], n[1], n[2] };
        ptr += 16;
    }

    // sdpVif0 (48 bytes = 12 uint32)
    if (ptr + 48 > end) return false;
    ptr += 48;

    // Face batches: sdpVif1 (32 bytes) + unum * ccShadowDmaPoly (24 bytes) + sdpVif2 (16 bytes)
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        // sdsVif0 starts with vif[0]=0x11000000, vif[1]=0x1000404 (not 0x6C01C000)
        if (vif[1] != 0x6C01C000u) {
            break;
        }
        uint32_t unum = vif[2] & 0x7FFFu;
        if (unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 24 + 16 > end) break;

        for (uint32_t j = 0; j < unum; j++) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            ShadowFace f {};
            // ccShadowDmaPoly: v1(3 s16), nid(u16), v2(3 s16), d1(u16), v3(3 s16), d2(u16)
            constexpr float kScale = 1.0f / 4096.0f;
            f.v[0][0] = v[0] * kScale; f.v[0][1] = v[1] * kScale; f.v[0][2] = v[2] * kScale;
            uint16_t nid_raw = static_cast<uint16_t>(v[3]);
            f.v[1][0] = v[4] * kScale; f.v[1][1] = v[5] * kScale; f.v[1][2] = v[6] * kScale;
            f.v[2][0] = v[8] * kScale; f.v[2][1] = v[9] * kScale; f.v[2][2] = v[10] * kScale;
            f.normal_idx = (nid_raw >= 0x212) ? (nid_raw - 0x212u) : 0u;
            if (f.normal_idx >= s.normal_count) f.normal_idx = 0;
            out.faces.push_back(f);
            ptr += 24;
        }
        ptr += 16; // sdpVif2
    }

    // sdsVif0 (16 bytes)
    if (ptr + 16 > end) return !out.faces.empty();
    ptr += 16;

    // Edge batches: sdsVif1 (32 bytes) + unum * ccShadowDmaSide (16 bytes) + sdsVif2 (16 bytes)
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        if (vif[1] != 0x6C01C000u) break;
        uint32_t unum = vif[2] & 0x7FFFu;
        if (unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 16 + 16 > end) break;

        for (uint32_t j = 0; j < unum; j++) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            ShadowEdge e {};
            constexpr float kScale = 1.0f / 4096.0f;
            e.v[0][0] = v[0] * kScale; e.v[0][1] = v[1] * kScale; e.v[0][2] = v[2] * kScale;
            uint16_t n0_raw = static_cast<uint16_t>(v[3]);
            e.v[1][0] = v[4] * kScale; e.v[1][1] = v[5] * kScale; e.v[1][2] = v[6] * kScale;
            uint16_t n1_raw = static_cast<uint16_t>(v[7]);
            e.n0 = (n0_raw >= 0x212) ? (n0_raw - 0x212u) : 0u;
            e.n1 = (n1_raw >= 0x212) ? (n1_raw - 0x212u) : 0u;
            if (e.n0 >= s.normal_count) e.n0 = 0;
            if (e.n1 >= s.normal_count) e.n1 = 0;
            out.edges.push_back(e);
            ptr += 16;
        }
        ptr += 16; // sdsVif2
    }

    return !out.faces.empty() || !out.edges.empty();
}

} // namespace

AssetCache::~AssetCache()
{
    shutdown();
}

bool AssetCache::init(Context& ctx, StagingRing& staging)
{
    ctx_ = &ctx;
    staging_ = &staging;
    create_samplers();

    // Create 1x1 white fallback texture (PS2 neutral = 0x80, 0x80, 0x80, 0x80).
    const uint8_t white_px[4] = { 0x80, 0x80, 0x80, 0x80 };
    bool ok = ctx_->submit_immediate([&](VkCommandBuffer cmd) {
        upload_texture_rgba8(cmd, 0, white_px, 1, 1, false, white_tex_);
    });
    staging_->reset(0);
    return ok;
}

void AssetCache::shutdown()
{
    if (!ctx_ || !ctx_->valid()) {
        return;
    }
    VkDevice dev = ctx_->device();
    vkDeviceWaitIdle(dev);

    for (auto& [k, m] : static_meshes_) retire_buffer(m.vbo);
    static_meshes_.clear();

    for (auto& [k, m] : skinned_meshes_) {
        retire_buffer(m.inf_ssbo);
        retire_buffer(m.vert_ssbo);
        retire_buffer(m.ibo);
    }
    skinned_meshes_.clear();
    shadow_meshes_.clear();

    for (auto& [k, t] : textures_) retire_texture(t);
    textures_.clear();
    tex_vram_bytes_ = 0;

    retire_texture(white_tex_);

    frame_num_ += 100;
    flush_deferred();

    for (int f = 0; f < 4; f++) {
        for (int u = 0; u < 2; u++) {
            for (int v = 0; v < 2; v++) {
                if (samplers_[f][u][v] != VK_NULL_HANDLE) {
                    vkDestroySampler(dev, samplers_[f][u][v], nullptr);
                    samplers_[f][u][v] = VK_NULL_HANDLE;
                }
            }
        }
    }
    if (linear_clamp_ != VK_NULL_HANDLE) {
        vkDestroySampler(dev, linear_clamp_, nullptr);
        linear_clamp_ = VK_NULL_HANDLE;
    }
    if (nearest_clamp_ != VK_NULL_HANDLE) {
        vkDestroySampler(dev, nearest_clamp_, nullptr);
        nearest_clamp_ = VK_NULL_HANDLE;
    }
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
                VkSamplerCreateInfo ci {};
                ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
                ci.magFilter = (f == 3) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
                ci.minFilter = (f == 3) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
                ci.mipmapMode = (f == 0 || f == 1) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
                ci.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                ci.anisotropyEnable = (f == 0 && ctx_->has_anisotropy()) ? VK_TRUE : VK_FALSE;
                ci.maxAnisotropy = (f == 0) ? max_aniso : 1.0f;
                ci.maxLod = (f == 0 || f == 1) ? VK_LOD_CLAMP_NONE : 0.0f;
                vkCreateSampler(dev, &ci, nullptr, &samplers_[f][u][v]);
            }
        }
    }

    VkSamplerCreateInfo lc {};
    lc.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    lc.magFilter = VK_FILTER_LINEAR;
    lc.minFilter = VK_FILTER_LINEAR;
    lc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    lc.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    lc.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    lc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    lc.maxLod = VK_LOD_CLAMP_NONE;
    vkCreateSampler(dev, &lc, nullptr, &linear_clamp_);

    VkSamplerCreateInfo nc = lc;
    nc.magFilter = VK_FILTER_NEAREST;
    nc.minFilter = VK_FILTER_NEAREST;
    nc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    vkCreateSampler(dev, &nc, nullptr, &nearest_clamp_);
}

VkSampler AssetCache::get_sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const
{
    uint32_t wms = static_cast<uint32_t>(clamp & 3u);
    uint32_t wmt = static_cast<uint32_t>((clamp >> 2) & 3u);
    int wu = (wms == 1u || wms == 2u) ? 1 : 0; // GS CLAMP / REGION_CLAMP
    int wv = (wmt == 1u || wmt == 2u) ? 1 : 0;
    int fv = 0;
    switch (mode) {
    case host::TextureFilterMode::Modern16xAF: fv = 0; break;
    case host::TextureFilterMode::Trilinear:   fv = 1; break;
    case host::TextureFilterMode::Bilinear:    fv = 2; break;
    case host::TextureFilterMode::ClassicPS2:
        // GS TEX1 bit 5 = MMAG (0=nearest, 1=linear)
        fv = ((tex1 >> 5) & 1u) ? 2 : 3;
        break;
    }
    return samplers_[fv][wu][wv];
}

VkSampler AssetCache::get_ui_sampler(uint64_t clamp, bool nearest) const
{
    uint32_t wms = static_cast<uint32_t>(clamp & 3u);
    uint32_t wmt = static_cast<uint32_t>((clamp >> 2) & 3u);
    int wu = (wms == 1u || wms == 2u) ? 1 : 0;
    int wv = (wmt == 1u || wmt == 2u) ? 1 : 0;
    return samplers_[nearest ? 3 : 2][wu][wv];
}

void AssetCache::retire_buffer(GpuBuffer& b)
{
    if (b.buffer != VK_NULL_HANDLE) {
        deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, b.buffer, VK_NULL_HANDLE, VK_NULL_HANDLE, b.alloc });
        b = {};
    }
}

void AssetCache::retire_texture(CachedTexture& t)
{
    if (t.image != VK_NULL_HANDLE || t.view != VK_NULL_HANDLE) {
        deferred_.push_back({ frame_num_ + kMaxFramesInFlight + 1, VK_NULL_HANDLE, t.image, t.view, t.alloc });
        t.image = VK_NULL_HANDLE;
        t.view = VK_NULL_HANDLE;
        t.alloc = VK_NULL_HANDLE;
    }
}

void AssetCache::flush_deferred()
{
    if (!ctx_ || !ctx_->valid()) return;
    VkDevice dev = ctx_->device();
    VmaAllocator alloc = ctx_->allocator();

    size_t write = 0;
    for (size_t i = 0; i < deferred_.size(); i++) {
        auto& d = deferred_[i];
        if (d.retire_frame <= frame_num_) {
            if (d.view != VK_NULL_HANDLE) vkDestroyImageView(dev, d.view, nullptr);
            if (d.img != VK_NULL_HANDLE) vmaDestroyImage(alloc, d.img, d.alloc);
            if (d.buf != VK_NULL_HANDLE) vmaDestroyBuffer(alloc, d.buf, d.alloc);
        }
        else {
            deferred_[write++] = d;
        }
    }
    deferred_.resize(write);
}

void AssetCache::evict_lru_textures()
{
    if (tex_vram_bytes_ <= kMaxTexVramBytes) {
        return;
    }
    std::vector<std::pair<uint64_t, TextureKey>> order;
    order.reserve(textures_.size());
    for (const auto& [k, t] : textures_) {
        if (t.last_used_frame + 4 < frame_num_) {
            order.push_back({ t.last_used_frame, k });
        }
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    for (const auto& [last_f, key] : order) {
        if (tex_vram_bytes_ <= (kMaxTexVramBytes * 3) / 4) break;
        auto it = textures_.find(key);
        if (it != textures_.end()) {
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
    if (scene_frame_id == 0 || scene_frame_id == last_inv_scene_frame_id_) {
        return;
    }
    last_inv_scene_frame_id_ = scene_frame_id;
    for (uint64_t k : dead_meshes) {
        if (auto it = static_meshes_.find(k); it != static_meshes_.end()) {
            retire_buffer(it->second.vbo);
            static_meshes_.erase(it);
        }
        if (auto it = skinned_meshes_.find(k); it != skinned_meshes_.end()) {
            retire_buffer(it->second.inf_ssbo);
            retire_buffer(it->second.vert_ssbo);
            retire_buffer(it->second.ibo);
            skinned_meshes_.erase(it);
        }
        shadow_meshes_.erase(k);
    }
}

bool AssetCache::upload_buffer(VkCommandBuffer cmd, uint32_t frame_index, const void* data, VkDeviceSize bytes,
    VkBufferUsageFlags usage, GpuBuffer& out)
{
    if (!data || bytes == 0) return false;
    StagingSlice slice = staging_->alloc(frame_index, bytes, 16);
    if (!slice.mapped) return false;
    std::memcpy(slice.mapped, data, static_cast<size_t>(bytes));

    VkBufferCreateInfo bci {};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = bytes;
    bci.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo aci {};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(ctx_->allocator(), &bci, &aci, &out.buffer, &out.alloc, nullptr) != VK_SUCCESS) {
        return false;
    }
    out.size = bytes;

    VkBufferCopy region { slice.offset, 0, bytes };
    vkCmdCopyBuffer(cmd, slice.buffer, out.buffer, 1, &region);

    VkBufferMemoryBarrier bar {};
    bar.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    bar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    bar.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    bar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bar.buffer = out.buffer;
    bar.offset = 0;
    bar.size = bytes;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
        0, 0, nullptr, 1, &bar, 0, nullptr);
    return true;
}

bool AssetCache::upload_texture_rgba8(VkCommandBuffer cmd, uint32_t frame_index, const uint8_t* rgba,
    uint32_t w, uint32_t h, bool gen_mips, CachedTexture& out)
{
    if (!rgba || w == 0 || h == 0) return false;
    uint32_t mips = 1;
    if (gen_mips && (w > 1 || h > 1)) {
        mips = static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(w, h))))) + 1;
    }

    // Build all mip levels on CPU with alpha-weighted RGB box filtering so transparent texels
    // (a==0) never bleed dark/white color halos into opaque cutout edges!
    struct MipDesc {
        uint32_t mw, mh;
        size_t byte_off;
    };
    std::vector<MipDesc> descs;
    descs.reserve(mips);
    size_t total_bytes = 0;
    {
        uint32_t mw = w, mh = h;
        for (uint32_t i = 0; i < mips; i++) {
            descs.push_back({ mw, mh, total_bytes });
            total_bytes += static_cast<size_t>(mw) * mh * 4;
            mw = std::max(1u, mw / 2);
            mh = std::max(1u, mh / 2);
        }
    }

    std::vector<uint8_t> mip_buf;
    const uint8_t* src_upload = rgba;
    if (mips > 1) {
        mip_buf.resize(total_bytes);
        std::memcpy(mip_buf.data(), rgba, static_cast<size_t>(w) * h * 4);
        for (uint32_t i = 1; i < mips; i++) {
            const uint32_t sw = descs[i - 1].mw;
            const uint32_t sh = descs[i - 1].mh;
            const uint32_t dw = descs[i].mw;
            const uint32_t dh = descs[i].mh;
            const uint8_t* sp = mip_buf.data() + descs[i - 1].byte_off;
            uint8_t* dp = mip_buf.data() + descs[i].byte_off;

            for (uint32_t y = 0; y < dh; y++) {
                uint32_t sy0 = y * 2;
                uint32_t sy1 = std::min(sy0 + 1, sh - 1);
                for (uint32_t x = 0; x < dw; x++) {
                    uint32_t sx0 = x * 2;
                    uint32_t sx1 = std::min(sx0 + 1, sw - 1);
                    const uint8_t* p00 = sp + (static_cast<size_t>(sy0) * sw + sx0) * 4;
                    const uint8_t* p10 = sp + (static_cast<size_t>(sy0) * sw + sx1) * 4;
                    const uint8_t* p01 = sp + (static_cast<size_t>(sy1) * sw + sx0) * 4;
                    const uint8_t* p11 = sp + (static_cast<size_t>(sy1) * sw + sx1) * 4;

                    uint32_t a0 = p00[3], a1 = p10[3], a2 = p01[3], a3 = p11[3];
                    uint32_t a_sum = a0 + a1 + a2 + a3;
                    uint8_t* dst = dp + (static_cast<size_t>(y) * dw + x) * 4;
                    if (a_sum > 0) {
                        dst[0] = static_cast<uint8_t>((p00[0] * a0 + p10[0] * a1 + p01[0] * a2 + p11[0] * a3 + a_sum / 2) / a_sum);
                        dst[1] = static_cast<uint8_t>((p00[1] * a0 + p10[1] * a1 + p01[1] * a2 + p11[1] * a3 + a_sum / 2) / a_sum);
                        dst[2] = static_cast<uint8_t>((p00[2] * a0 + p10[2] * a1 + p01[2] * a2 + p11[2] * a3 + a_sum / 2) / a_sum);
                    }
                    else {
                        dst[0] = static_cast<uint8_t>((uint32_t(p00[0]) + p10[0] + p01[0] + p11[0] + 2) >> 2);
                        dst[1] = static_cast<uint8_t>((uint32_t(p00[1]) + p10[1] + p01[1] + p11[1] + 2) >> 2);
                        dst[2] = static_cast<uint8_t>((uint32_t(p00[2]) + p10[2] + p01[2] + p11[2] + 2) >> 2);
                    }
                    dst[3] = static_cast<uint8_t>((a_sum + 2) >> 2);
                }
            }
        }
        src_upload = mip_buf.data();
    }

    StagingSlice slice = staging_->alloc(frame_index, static_cast<VkDeviceSize>(total_bytes), 16);
    if (!slice.mapped) return false;
    std::memcpy(slice.mapped, src_upload, total_bytes);

    VkImageCreateInfo ici {};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = { w, h, 1 };
    ici.mipLevels = mips;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo aci {};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(ctx_->allocator(), &ici, &aci, &out.image, &out.alloc, nullptr) != VK_SUCCESS) {
        return false;
    }

    VkImageMemoryBarrier bar {};
    bar.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    bar.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    bar.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    bar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bar.image = out.image;
    bar.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1 };
    bar.srcAccessMask = 0;
    bar.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &bar);

    std::vector<VkBufferImageCopy> copies(mips);
    for (uint32_t i = 0; i < mips; i++) {
        copies[i] = {};
        copies[i].bufferOffset = slice.offset + descs[i].byte_off;
        copies[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
        copies[i].imageExtent = { descs[i].mw, descs[i].mh, 1 };
    }
    vkCmdCopyBufferToImage(cmd, slice.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        static_cast<uint32_t>(copies.size()), copies.data());

    bar.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    bar.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    bar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    bar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &bar);

    VkImageViewCreateInfo ivci {};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = out.image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ivci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1 };
    if (vkCreateImageView(ctx_->device(), &ivci, nullptr, &out.view) != VK_SUCCESS) {
        retire_texture(out);
        return false;
    }

    out.width = w;
    out.height = h;
    out.mip_levels = mips;
    out.byte_size = static_cast<uint64_t>(total_bytes);
    out.last_used_frame = frame_num_;
    return true;
}

const CachedStaticMesh* AssetCache::get_static_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::StaticMeshCmd& m)
{
    if (m.mesh_key == 0 || !m.src_vertex || !m.src_normal || m.vertex_num < 3) {
        return nullptr;
    }
    auto it = static_meshes_.find(m.mesh_key);
    if (it != static_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_vertex == m.src_vertex && c.src_normal == m.src_normal
            && c.src_color == m.src_color && c.src_st == m.src_st
            && c.src_vertex_num == m.vertex_num && c.src_model_type == m.model_type
            && c.src_vertex_scale == m.vertex_scale) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        retire_buffer(it->second.vbo);
        static_meshes_.erase(it);
    }

    std::vector<render::StaticVertex> tris;
    tris.reserve(static_cast<size_t>(m.vertex_num) * 3);
    float vscale = m.vertex_scale / 4096.0f;
    bool has_col = ((m.model_type & 0x201u) == 0) && m.src_color != nullptr;
    bool has_st = ((m.model_type & 0x400u) == 0) && m.src_st != nullptr;

    auto make_vert = [&](uint32_t idx) -> render::StaticVertex {
        render::StaticVertex v {};
        v.px = static_cast<float>(m.src_vertex[idx * 3 + 0]) * vscale;
        v.py = static_cast<float>(m.src_vertex[idx * 3 + 1]) * vscale;
        v.pz = static_cast<float>(m.src_vertex[idx * 3 + 2]) * vscale;
        v.nx = static_cast<float>(m.src_normal[idx * 4 + 0]) / 127.0f;
        v.ny = static_cast<float>(m.src_normal[idx * 4 + 1]) / 127.0f;
        v.nz = static_cast<float>(m.src_normal[idx * 4 + 2]) / 127.0f;
        if (has_col) {
            v.rgba = static_cast<uint32_t>(m.src_color[idx * 4 + 0])
                | (static_cast<uint32_t>(m.src_color[idx * 4 + 1]) << 8)
                | (static_cast<uint32_t>(m.src_color[idx * 4 + 2]) << 16)
                | (static_cast<uint32_t>(m.src_color[idx * 4 + 3]) << 24);
        }
        else {
            v.rgba = 0x80808080u;
        }
        if (has_st) {
            // Static mesh ST is unsigned 16-bit divided by 256.0 (ROW.z = 1/16, ITOF12 / (1/16) = / 256.0)!
            v.u = static_cast<float>(m.src_st[idx * 2 + 0]) / 256.0f;
            v.v = static_cast<float>(m.src_st[idx * 2 + 1]) / 256.0f;
        }
        return v;
    };

    float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
    for (uint32_t i = 2; i < m.vertex_num; i++) {
        if (is_adc_skip(m.src_normal[i * 4 + 3])) continue;
        render::StaticVertex v0 = make_vert(i - 2);
        render::StaticVertex v1 = make_vert(i - 1);
        render::StaticVertex v2 = make_vert(i);
        if (has_st) {
            min_u = std::min({ min_u, v0.u, v1.u, v2.u });
            max_u = std::max({ max_u, v0.u, v1.u, v2.u });
            min_v = std::min({ min_v, v0.v, v1.v, v2.v });
            max_v = std::max({ max_v, v0.v, v1.v, v2.v });
        }
        tris.push_back(v0);
        tris.push_back(v1);
        tris.push_back(v2);
    }
    if (tris.empty()) return nullptr;

    CachedStaticMesh cached {};
    if (!upload_buffer(cmd, frame_index, tris.data(), tris.size() * sizeof(render::StaticVertex),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, cached.vbo)) {
        return nullptr;
    }
    cached.vertex_count = static_cast<uint32_t>(tris.size());
    if (has_st) {
        cached.uv_unit_u = (min_u >= -1e-4f && max_u <= 1.0f + 1e-4f);
        cached.uv_unit_v = (min_v >= -1e-4f && max_v <= 1.0f + 1e-4f);
    }
    cached.src_vertex = m.src_vertex;
    cached.src_normal = m.src_normal;
    cached.src_color = m.src_color;
    cached.src_st = m.src_st;
    cached.src_vertex_num = m.vertex_num;
    cached.src_model_type = m.model_type;
    cached.src_vertex_scale = m.vertex_scale;
    cached.last_used_frame = frame_num_;
    auto [ins, _] = static_meshes_.emplace(m.mesh_key, std::move(cached));
    return &ins->second;
}

const CachedSkinnedMesh* AssetCache::get_skinned_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::SkinnedMeshCmd& m)
{
    if (m.mesh_key == 0) return nullptr;
    auto it = skinned_meshes_.find(m.mesh_key);
    if (it != skinned_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == m.src_cs_bone_data && c.src_cs_bone_size == m.src_cs_bone_size
            && c.src_vertex_num == m.vertex_num && c.src_offset_num == m.offset_num
            && c.src_bone_flag == m.bone_flag) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        retire_buffer(it->second.inf_ssbo);
        retire_buffer(it->second.vert_ssbo);
        retire_buffer(it->second.ibo);
        skinned_meshes_.erase(it);
    }

    std::vector<SkinInfluenceGpu> infs;
    std::vector<SkinnedVertMetaGpu> verts;
    std::vector<uint32_t> indices;
    if (!parse_skinned_cs_bone_data(m, infs, verts, indices)) {
        return nullptr;
    }

    CachedSkinnedMesh cached {};
    if (!upload_buffer(cmd, frame_index, infs.data(), infs.size() * sizeof(SkinInfluenceGpu),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.inf_ssbo)
        || !upload_buffer(cmd, frame_index, verts.data(), verts.size() * sizeof(SkinnedVertMetaGpu),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cached.vert_ssbo)
        || !upload_buffer(cmd, frame_index, indices.data(), indices.size() * sizeof(uint32_t),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT, cached.ibo)) {
        retire_buffer(cached.inf_ssbo);
        retire_buffer(cached.vert_ssbo);
        retire_buffer(cached.ibo);
        return nullptr;
    }
    cached.index_count = static_cast<uint32_t>(indices.size());
    cached.vert_count = static_cast<uint32_t>(verts.size());
    if (!verts.empty()) {
        float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
        for (const auto& vt : verts) {
            min_u = std::min(min_u, vt.u);
            max_u = std::max(max_u, vt.u);
            min_v = std::min(min_v, vt.v);
            max_v = std::max(max_v, vt.v);
        }
        cached.uv_unit_u = (min_u >= -1e-4f && max_u <= 1.0f + 1e-4f);
        cached.uv_unit_v = (min_v >= -1e-4f && max_v <= 1.0f + 1e-4f);
    }
    cached.src_cs_bone_data = m.src_cs_bone_data;
    cached.src_cs_bone_size = m.src_cs_bone_size;
    cached.src_vertex_num = m.vertex_num;
    cached.src_offset_num = m.offset_num;
    cached.src_bone_flag = m.bone_flag;
    cached.last_used_frame = frame_num_;
    auto [ins, _] = skinned_meshes_.emplace(m.mesh_key, std::move(cached));
    return &ins->second;
}

const CachedShadowMesh* AssetCache::get_shadow_mesh(const render::ShadowVolumeCmd& s)
{
    if (s.mesh_key == 0) return nullptr;
    auto it = shadow_meshes_.find(s.mesh_key);
    if (it != shadow_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == s.src_cs_bone_data && c.src_cs_bone_size == s.src_cs_bone_size
            && c.src_normal_count == s.normal_count) {
            it->second.last_used_frame = frame_num_;
            return &it->second;
        }
        shadow_meshes_.erase(it);
    }
    CachedShadowMesh parsed;
    if (!parse_shadow_cs_bone_data(s, parsed)) {
        return nullptr;
    }
    parsed.src_cs_bone_data = s.src_cs_bone_data;
    parsed.src_cs_bone_size = s.src_cs_bone_size;
    parsed.src_normal_count = s.normal_count;
    parsed.last_used_frame = frame_num_;
    auto [ins, _] = shadow_meshes_.emplace(s.mesh_key, std::move(parsed));
    return &ins->second;
}

void AssetCache::build_shadow_vertices(const CachedShadowMesh& mesh, const float light_normal[3],
    bool flip_winding, std::vector<ShadowVolumeVertex>& out_verts)
{
    const size_t ncount = mesh.normals.size();
    std::vector<bool> facing(ncount, false);
    for (size_t i = 0; i < ncount; i++) {
        float d = mesh.normals[i][0] * light_normal[0]
                + mesh.normals[i][1] * light_normal[1]
                + mesh.normals[i][2] * light_normal[2];
        // Matches mc_DrawShadow1 (FMAND VI01, 0x80): light_normal points along shadow extrusion,
        // so dot < 0 faces the light (near cap, extrude=0) and dot >= 0 faces away (far cap, extrude=1)!
        facing[i] = (d < 0.0f);
    }

    auto emit_tri = [&](const ShadowVolumeVertex& a, const ShadowVolumeVertex& b, const ShadowVolumeVertex& c) {
        if (flip_winding) {
            out_verts.push_back(a);
            out_verts.push_back(c);
            out_verts.push_back(b);
        }
        else {
            out_verts.push_back(a);
            out_verts.push_back(b);
            out_verts.push_back(c);
        }
    };

    // Near & far caps
    for (const auto& f : mesh.faces) {
        float ext = facing[f.normal_idx] ? 0.0f : 1.0f;
        emit_tri(
            { f.v[0][0], f.v[0][1], f.v[0][2], ext },
            { f.v[1][0], f.v[1][1], f.v[1][2], ext },
            { f.v[2][0], f.v[2][1], f.v[2][2], ext });
    }

    // Silhouette extruded side quads (matching mc_DrawShadow3 winding)
    for (const auto& e : mesh.edges) {
        bool f0 = facing[e.n0];
        bool f1 = facing[e.n1];
        if (f0 == f1) continue;

        ShadowVolumeVertex a0 { e.v[0][0], e.v[0][1], e.v[0][2], 0.0f };
        ShadowVolumeVertex b0 { e.v[1][0], e.v[1][1], e.v[1][2], 0.0f };
        ShadowVolumeVertex a1 { e.v[0][0], e.v[0][1], e.v[0][2], 1.0f };
        ShadowVolumeVertex b1 { e.v[1][0], e.v[1][1], e.v[1][2], 1.0f };

        if (f0) {
            emit_tri(a0, b0, b1);
            emit_tri(a0, b1, a1);
        }
        else {
            emit_tri(b0, a0, a1);
            emit_tri(b0, a1, b1);
        }
    }
}

const CachedTexture& AssetCache::get_texture(VkCommandBuffer cmd, uint32_t frame_index, const render::MaterialState& mat)
{
    if (!mat.decoded_tex || mat.decoded_tex->rgba.empty()
        || mat.decoded_tex->width == 0 || mat.decoded_tex->height == 0) {
        return white_tex_;
    }
    const auto& dec = *mat.decoded_tex;
    TextureKey key { dec.content_hash, dec.width, dec.height };

    auto it = textures_.find(key);
    if (it != textures_.end()) {
        it->second.last_used_frame = frame_num_;
        return it->second;
    }

    CachedTexture created {};
    if (!upload_texture_rgba8(cmd, frame_index, dec.rgba.data(), dec.width, dec.height, true, created)) {
        return white_tex_;
    }
    created.content_hash = dec.content_hash;

    tex_vram_bytes_ += created.byte_size;
    auto [ins, _] = textures_.emplace(key, created);
    return ins->second;
}

} // namespace vk
