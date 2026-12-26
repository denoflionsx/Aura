// Vulkan GPU asset cache: static & skinned meshes, shadow topology, decoded PS2/HD textures + mipmaps.
#pragma once

#include "host/settings.h"
#include "render/geometry.h"
#include "render/mesh_decode.h"
#include "render/scene_ir.h"
#include "vk/vk_context.h"
#include "vk/vk_staging.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>

namespace vk {

using render::MeshBounds;
using render::ShadowVolumeVertex;
using render::SkinInfluenceGpu;
using render::SkinnedVertMetaGpu;

struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkDeviceSize size = 0;

    bool Create(VmaAllocator allocator, VkDeviceSize bytes, VkBufferUsageFlags usage, void** mapped = nullptr);
    void Destroy(VmaAllocator allocator);
    VkDescriptorBufferInfo Descriptor() const
    {
        return { buffer, 0, size };
    }
};

template<typename Vertex>
std::optional<uint8_t> Uniform_Alpha(const Vertex* vertices, size_t count)
{
    if (!count) {
        return std::nullopt;
    }
    const auto alpha = static_cast<uint8_t>(vertices->rgba >> 24);
    for (size_t index = 1; index < count; ++index) {
        if ((vertices[index].rgba >> 24) != alpha) {
            return std::nullopt;
        }
    }
    return alpha;
}

struct CachedStaticMesh {
    std::vector<MeshBounds> Bounds;
    GpuBuffer vbo;
    uint32_t vertex_count = 0;
    uint8_t UniformAlpha = 0;
    bool uv_unit_u = false, uv_unit_v = false, baked_foliage = false;
    float LocalCenter[3] {};
    float LocalInvExtent[3] {};
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
    uint32_t src_vertex_num = 0, src_model_type = 0;
    float src_vertex_scale = 0.0f;
    uint32_t QuadRevision = 0;
};

struct CachedSkinnedMesh {
    GpuBuffer inf_ssbo, vert_ssbo, ibo;
    uint32_t index_count = 0;
    bool uv_unit_u = false, uv_unit_v = false;
    int32_t HeadBone = -1;
    bool HasHeadBounds = false;
    float HeadCenter[3] {};
    float HeadInvExtent[3] {};
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0, src_vertex_num = 0, src_offset_num = 0, src_bone_flag = 0;
};

struct CachedShadowMesh : render::ShadowTopology {
    std::vector<std::array<float, 3>> Points;
    float LocalCenter[3] {};
    float LocalAxis[3] {};
    float LocalMidT = 0.0f;
    float LocalHalfSpan = 0.0f;
    float LocalPerpRms = 0.0f;
    float LocalTrace = 0.0f;
    bool HasCapsule = false;
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0, src_normal_count = 0;
};

struct TextureImage {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct CachedTexture : TextureImage {
    TextureImage Surface;
    uint32_t width = 0, height = 0;
    uint8_t MinAlpha = 0, MaxAlpha = 255;
    mutable bool ColorsReady = false;
    mutable float AvgRgb[3] { 1.0f, 1.0f, 1.0f };
    mutable float BrightRgb[3] { 1.0f, 1.0f, 1.0f };
    uint64_t byte_size = 0, content_hash = 0, last_used_frame = 0;

    void Sample_Colors(const render::MaterialState& material) const;
};

struct TextureKey {
    uint64_t content_hash;
    uint32_t width, height;
    bool toon = false;
    bool operator==(const TextureKey& o) const { return content_hash == o.content_hash && width == o.width && height == o.height && toon == o.toon; }
};

struct TextureKeyHash {
    size_t operator()(const TextureKey& k) const
    {
        uint64_t h = k.content_hash ^ (static_cast<uint64_t>(k.width) << 32) ^ k.height ^ (k.toon ? 0x9e3779b97f4a7c15ull : 0ull);
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

class AssetCache {
public:
    static constexpr uint64_t kMaxTexVramBytes = 256ull * 1024 * 1024;

    AssetCache() = default;
    ~AssetCache();

    bool init(Context& ctx, StagingRing& staging, bool async_toon);
    void shutdown();

    void retire_buffer(GpuBuffer& buffer);
    bool Reserve_Buffer(GpuBuffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage);
    void begin_frame(uint64_t frame_num);
    void apply_frame_invalidations(uint64_t scene_frame_id, const std::vector<const void*>& dead_meshes);
    void set_destroy_callbacks(std::function<void(VkImageView)> on_view, std::function<void(VkBuffer)> on_buf)
    {
        on_view_destroyed_ = std::move(on_view);
        on_buf_destroyed_ = std::move(on_buf);
    }

    const CachedStaticMesh* get_static_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::StaticMeshCmd& m, bool is_foliage = false);
    const CachedStaticMesh* find_static_mesh(const void* mesh_key);
    const CachedSkinnedMesh* get_skinned_mesh(VkCommandBuffer cmd, uint32_t frame_index, const render::SkinnedMeshCmd& m, int32_t head_bone = -1);
    const CachedShadowMesh* get_shadow_mesh(const render::ShadowVolumeCmd& s);
    const CachedTexture& get_texture(VkCommandBuffer cmd, uint32_t frame_index, const render::MaterialState& mat, bool toon);
    void Finish_Uploads(VkCommandBuffer cmd, uint32_t frame_index);
    const CachedTexture* find_texture(const TextureKey& key);
    const CachedTexture& white_texture() const { return white_tex_; }
    void Load_Atlases(VkCommandBuffer command, uint32_t frame_index);
    VkImageView Brushes() const { return brushes_.view ? brushes_.view : white_tex_.view; }
    VkImageView Costumes() const { return costumes_.view ? costumes_.view : white_tex_.view; }
    bool Has_Costumes() const { return costumes_.view != VK_NULL_HANDLE; }

    VkSampler get_sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const;
    VkSampler get_ui_sampler(uint64_t clamp, bool nearest, bool mips) const;
    VkSampler linear_clamp_sampler() const { return samplers_[1][1][1]; }
    VkSampler nearest_clamp_sampler() const { return nearest_clamp_; }

    size_t cached_static_count() const { return static_meshes_.size(); }
    size_t cached_skinned_count() const { return skinned_meshes_.size(); }
    size_t cached_texture_count() const { return textures_.size(); }
    uint64_t texture_vram_bytes() const { return tex_vram_bytes_ + reservedBytes.load(std::memory_order_relaxed); }

private:
    struct DeferredDestroy {
        uint64_t retire_frame = 0;
        VkBuffer buf = VK_NULL_HANDLE;
        VkImage img = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
    };

    enum class Mips { Generate, Replacement, Supplied, Surface };
    bool upload_buffer(VkCommandBuffer cmd, uint32_t frame_index, const void* data, VkDeviceSize bytes, VkBufferUsageFlags usage, GpuBuffer& out);
    void Preload_Texture(VkCommandBuffer cmd, uint32_t frame_index);
    bool upload_texture_rgba8(VkCommandBuffer cmd, uint32_t frame_index, const uint8_t* rgba, uint32_t w, uint32_t h, Mips source, CachedTexture& out);
    void Upload_Mips(VkCommandBuffer command, VkImage image, const render::MipChain& chain, const StagingSlice& slice, bool blit);
    bool Create_Texture_Image(TextureImage& texture, const render::MipChain& chain, bool blit, VmaAllocationInfo* reserve = nullptr);
    using Pixels = std::weak_ptr<const std::vector<uint32_t>>;
    void Reserve_Images(uint32_t width, uint32_t height, bool toon, uint64_t hash, Pixels pixels);
    void Retire_Skin(CachedSkinnedMesh& mesh);
    void retire_texture(CachedTexture& t);
    void flush_deferred(bool all = false);
    void evict_lru_textures();
    bool create_samplers();

    Context* ctx_ = nullptr;
    StagingRing* staging_ = nullptr;
    uint32_t texture_limit_ = 0;
    uint32_t blit_limit_ = 0;
    bool meshUploadsPending = false;
    uint64_t frame_num_ = 0, last_inv_scene_frame_id_ = 0, tex_vram_bytes_ = 0, max_tex_vram_bytes_ = kMaxTexVramBytes;

    CachedTexture white_tex_;
    CachedTexture brushes_, costumes_;
    std::unordered_map<const void*, CachedStaticMesh> static_meshes_;
    std::unordered_map<const void*, CachedSkinnedMesh> skinned_meshes_;
    std::unordered_map<const void*, CachedShadowMesh> shadow_meshes_;
    std::unordered_map<TextureKey, CachedTexture, TextureKeyHash> textures_;
    std::deque<DeferredDestroy> deferred_;
    std::vector<uint8_t> mip_scratch_;
    struct ReservedImage {
        TextureImage Image;
        TextureKey Key;
        Pixels Source;
        VkDeviceSize Bytes, UploadBytes;
    };
    void Claim_Image(TextureImage& target, std::deque<ReservedImage>::iterator entry);
    std::mutex reserveMutex;
    std::deque<ReservedImage> reservedImages;
    std::atomic<uint64_t> reservedBytes { 0 };

    struct ToonJob {
        TextureKey Key;
        std::weak_ptr<const render::DecodedTexture> Source;
    };

    std::vector<uint8_t> Request_Palette(const TextureKey& key, const std::shared_ptr<const render::DecodedTexture>& texture);
    void Paint_Palettes();
    void Stop_Toon_Worker();

    std::function<void(VkImageView)> on_view_destroyed_;
    std::function<void(VkBuffer)> on_buf_destroyed_;
    bool async_toon_ = false;
    bool toon_stop_ = false;
    std::mutex toon_mutex_;
    std::condition_variable toon_cv_;
    std::thread toon_worker_;
    std::deque<ToonJob> toon_queue_;
    // Empty until the worker paints the texture.
    std::unordered_map<TextureKey, std::vector<uint8_t>, TextureKeyHash> toonPalettes;
    size_t toonReadyBytes = 0;

    VkSampler samplers_[5][2][2] {}; // AF, trilinear, bilinear, nearest, nearest with trilinear minification
    VkSampler nearest_clamp_ = VK_NULL_HANDLE;
};

} // namespace vk
