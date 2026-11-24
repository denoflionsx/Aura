// Vulkan GPU asset cache: static & skinned meshes, shadow topology, decoded PS2/HD textures + mipmaps.
#pragma once

#include "host/settings.h"
#include "render/scene_ir.h"
#include "vk/vk_context.h"
#include "vk/vk_staging.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace vk {

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};

struct CachedStaticMesh {
    GpuBuffer vbo;
    uint32_t vertex_count = 0;
    bool uv_unit_u = false;
    bool uv_unit_v = false;
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
    uint32_t src_vertex_num = 0;
    uint32_t src_model_type = 0;
    float src_vertex_scale = 0.0f;
    uint64_t last_used_frame = 0;
};

struct SkinInfluenceGpu {
    float px, py, pz, weight;
    float nx, ny, nz;
    uint32_t bone_index;
};
static_assert(sizeof(SkinInfluenceGpu) == 32, "aligned GPU influence");

struct SkinnedVertMetaGpu {
    uint32_t first_inf;
    uint32_t inf_count;
    float u, v;
    uint32_t rgba;
    uint32_t pad;
};
static_assert(sizeof(SkinnedVertMetaGpu) == 24, "aligned GPU skinned vert meta");

struct CachedSkinnedMesh {
    GpuBuffer inf_ssbo;
    GpuBuffer vert_ssbo;
    GpuBuffer ibo;
    uint32_t index_count = 0;
    uint32_t vert_count = 0;
    bool uv_unit_u = false;
    bool uv_unit_v = false;
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
    uint32_t src_vertex_num = 0;
    uint32_t src_offset_num = 0;
    uint32_t src_bone_flag = 0;
    uint64_t last_used_frame = 0;
};

struct ShadowFace {
    float v[3][3];
    uint32_t normal_idx;
};

struct ShadowEdge {
    float v[2][3];
    uint32_t n0, n1;
};

struct CachedShadowMesh {
    std::vector<std::array<float, 3>> normals;
    std::vector<ShadowFace> faces;
    std::vector<ShadowEdge> edges;
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0;
    uint32_t src_normal_count = 0;
    uint64_t last_used_frame = 0;
};

struct ShadowVolumeVertex {
    float px, py, pz;
    float extrude; // 0 = base, 1 = extruded
};
static_assert(sizeof(ShadowVolumeVertex) == 16, "packed shadow volume vertex");

struct CachedTexture {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mip_levels = 1;
    uint64_t byte_size = 0;
    uint64_t content_hash = 0;
    uint64_t last_used_frame = 0;
};

struct TextureKey {
    uint64_t content_hash;
    uint32_t width;
    uint32_t height;

    bool operator==(const TextureKey& o) const
    {
        return content_hash == o.content_hash && width == o.width && height == o.height;
    }
};

struct TextureKeyHash {
    size_t operator()(const TextureKey& k) const
    {
        uint64_t h = k.content_hash ^ (static_cast<uint64_t>(k.width) << 32) ^ k.height;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

class AssetCache {
public:
    static constexpr uint64_t kMaxTexVramBytes = 256ull * 1024 * 1024; // 256 MiB bounded LRU budget

    AssetCache() = default;
    ~AssetCache();

    bool init(Context& ctx, StagingRing& staging);
    void shutdown();

    // Advance frame counter, apply frame-synchronized mesh invalidations, and evict LRU textures if over budget.
    void begin_frame(uint32_t frame_index, uint64_t frame_num);
    void apply_frame_invalidations(uint64_t scene_frame_id, const std::vector<uint64_t>& dead_meshes);

    const CachedStaticMesh* get_static_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::StaticMeshCmd& m);
    const CachedSkinnedMesh* get_skinned_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::SkinnedMeshCmd& m);
    const CachedShadowMesh* get_shadow_mesh(const render::ShadowVolumeCmd& s);

    // Resolve texture for a material (falls back to 1x1 white texture if missing/untextured).
    const CachedTexture& get_texture(VkCommandBuffer cmd, uint32_t frame_index, const render::MaterialState& mat);
    const CachedTexture& white_texture() const { return white_tex_; }

    // Pick sampler matching user TextureFilterMode + GS CLAMP wrap bits + Classic GS TEX1 bits.
    VkSampler get_sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const;
    // 0-LOD sampler for 2D UI / sprites (eliminates atlas mipmap bleeding & sharp_uv derivative spikes).
    VkSampler get_ui_sampler(uint64_t clamp, bool nearest) const;
    VkSampler linear_clamp_sampler() const { return linear_clamp_; }
    VkSampler nearest_clamp_sampler() const { return nearest_clamp_; }

    size_t cached_static_count() const { return static_meshes_.size(); }
    size_t cached_skinned_count() const { return skinned_meshes_.size(); }
    size_t cached_texture_count() const { return textures_.size(); }
    uint64_t texture_vram_bytes() const { return tex_vram_bytes_; }

    // Build extruded shadow volume vertex list on CPU for a given shadow command.
    static void build_shadow_vertices(const CachedShadowMesh& mesh, const float light_normal[3],
        bool flip_winding, std::vector<ShadowVolumeVertex>& out_verts);

private:
    struct DeferredDestroy {
        uint64_t retire_frame = 0;
        VkBuffer buf = VK_NULL_HANDLE;
        VkImage img = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
    };

    bool upload_buffer(VkCommandBuffer cmd, uint32_t frame_index, const void* data, VkDeviceSize bytes,
        VkBufferUsageFlags usage, GpuBuffer& out);
    bool upload_texture_rgba8(VkCommandBuffer cmd, uint32_t frame_index, const uint8_t* rgba,
        uint32_t w, uint32_t h, bool gen_mips, CachedTexture& out);
    void retire_texture(CachedTexture& t);
    void retire_buffer(GpuBuffer& b);
    void flush_deferred();
    void evict_lru_textures();
    void create_samplers();

    Context* ctx_ = nullptr;
    StagingRing* staging_ = nullptr;
    uint64_t frame_num_ = 0;
    uint64_t last_inv_scene_frame_id_ = 0;
    uint64_t tex_vram_bytes_ = 0;

    CachedTexture white_tex_;
    std::unordered_map<uint64_t, CachedStaticMesh> static_meshes_;
    std::unordered_map<uint64_t, CachedSkinnedMesh> skinned_meshes_;
    std::unordered_map<uint64_t, CachedShadowMesh> shadow_meshes_;
    std::unordered_map<TextureKey, CachedTexture, TextureKeyHash> textures_;
    std::vector<DeferredDestroy> deferred_;

    // Samplers indexed by [filter_variant][wrap_u_clamp][wrap_v_clamp]
    // filter_variant: 0=16xAF, 1=Trilinear, 2=Bilinear, 3=Nearest
    VkSampler samplers_[4][2][2] {};
    VkSampler linear_clamp_ = VK_NULL_HANDLE;
    VkSampler nearest_clamp_ = VK_NULL_HANDLE;
};

} // namespace vk
