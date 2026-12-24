// Native PC Vulkan Renderer: 3D static/skinned, stencil shadows, water refraction,
// half-res CoC Bokeh DoF, Post-FX, Ambient Mode, Sharp Bilinear present, and ImGui.
#pragma once

#include "host/settings.h"
#include "render/interp.h"
#include "render/scene_capture.h"
#include "render/scene_ir.h"
#include "vk/vk_assets.h"
#include "vk/vk_context.h"
#include "vk/vk_staging.h"
#include "vk/vk_swapchain.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <set>
#include <string>

struct SDL_Window;

namespace vk {

struct RendererStats {
    std::string gpu_name;
    uint32_t render_w = 0, render_h = 0, swap_w = 0, swap_h = 0;
    int msaa_samples = 1;
    uint32_t draw_calls = 0, static_draws = 0, skinned_draws = 0, shadow_draws = 0, ui_draws = 0;
    size_t cached_static_meshes = 0, cached_skinned_meshes = 0, cached_textures = 0;
    uint64_t tex_vram_bytes = 0;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(SDL_Window* window, uint32_t window_w, uint32_t window_h);
    void shutdown();

    bool valid() const { return initialized_; }
    Context& context() { return ctx_; }
    Swapchain& swapchain() { return swapchain_; }
    VkDescriptorPool imgui_pool() const { return imgui_pool_; }
    // The window's surface goes while the app is in the background (Android), and comes back.
    void release_surface() { swapchain_.release(); ctx_.release_surface(); }
    void remake_surface(SDL_Window* window) { ctx_.remake_surface(window); swapchain_.mark_dirty(); }
    void on_resize() { swapchain_.mark_dirty(); }
    void request_screenshot(const std::string& path) { pending_screenshot_ = path; }

    bool render_scene(uint32_t window_w, uint32_t window_h,
        const render::FramePair& pair, float interp_alpha,
        bool fixed_aspect, float fixed_aspect_ratio,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    // Offscreen deterministic render (works with headless init(nullptr, 0, 0) or windowed).
    // When out_rgba != nullptr, reads back rendered RGBA8 pixels into *out_rgba.
    bool render_scene_offscreen(const render::FramePair& pair,
        std::vector<uint32_t>* out_rgba, int& out_w, int& out_h);

    // Read back the most recently rendered scene_color_1x_ image as RGBA8.
    bool read_scene_rgba(std::vector<uint32_t>& out_rgba, int& out_w, int& out_h);

    bool present_rgba(const uint32_t* pixels, int width, int height,
        uint32_t window_w, uint32_t window_h,
        float content_aspect, bool force_fixed_aspect,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    RendererStats stats() const { return stats_; }
    MemoryTelemetry memory_telemetry() const { return ctx_.memory_telemetry(); }

    // UI mods' map picture: the minimap layer drawn alone into a kMapSize square (its rectangle on
    // the screen fills it), sampled by the overlay (SHADER_READ_ONLY). The image lives as long as the
    // renderer, so an ImGui texture of it stays valid; map_drawn: the last frame drew the map into it.
    static constexpr uint32_t kMapSize = 512;
    VkImageView map_view() const { return map_color_1x_.view; }
    bool map_drawn() const { return map_drawn_; }
    // UI mods' portraits: the party's heads (port/game/heads.cpp) drawn alone into kHeadSlots squares
    // of kHeadSize side by side (the heads layer's slots on the screen fill them), sampled by the
    // overlay. As the map's, the image lives as long as the renderer; heads_drawn: since when (the
    // frame count) each slot was last drawn, 0 never.
    static constexpr uint32_t kHeadSize = 256, kHeadSlots = 4;
    uint32_t head_size() const { return head_size_; } // (kHeadSize; larger for IMOQ_TEST_WEAPON_VIEW's pictures)
    VkImageView heads_view() const { return heads_color_1x_.view; }
    unsigned long long heads_frame() const { return heads_frame_; }
    unsigned long long head_drawn(int slot) const { return slot >= 0 && slot < static_cast<int>(kHeadSlots) ? head_drawn_[slot] : 0; }
    void picture_rect(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect, float target_aspect, float out_rect[4]) const;

private:
    enum ShaderId : uint32_t {
        SH_PRESENT_VS, SH_PRESENT_FS,
        SH_AMB_VS, SH_AMB_DOWN, SH_AMB_BLUR, SH_AMB_TEMP,
        SH_MESH_STATIC_VS, SH_MESH_SKINNED_VS, SH_MESH_FS, SH_MESH_FS_DEPTH,
        SH_UI_VS, SH_UI_FS, SH_UI_FS_DEPTH,
        SH_SHADOW_VOL_VS, SH_SHADOW_VOL_FS, SH_SHADOW_COMP_VS, SH_SHADOW_COMP_FS,
        SH_DOF_VS, SH_DOF_COC, SH_DOF_BOKEH, SH_DOF_COMP,
        SH_POST_VS, SH_POST_REFLEX, SH_POST_NOISE, SH_POST_INVERT,
        SH_COUNT
    };

    struct RenderTarget {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t width = 0, height = 0;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    };

    struct ReadbackBuf {
        VkBuffer buf = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        void* mapped = nullptr;
        uint32_t w = 0, h = 0;
        VkFormat fmt = VK_FORMAT_UNDEFINED;
    };

    bool create_descriptor_layouts_and_pools();
    bool create_render_passes();
    bool create_pipelines();
    bool create_ambient_resources();
    bool ensure_scene_targets(uint32_t w, uint32_t h, VkSampleCountFlagBits samples);
    void destroy_scene_targets();
    void destroy_target(RenderTarget& rt);
    bool create_target(RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt,
        VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    bool create_fb(VkRenderPass rp, const VkImageView* views, uint32_t count, uint32_t w, uint32_t h, VkFramebuffer& out);
    bool create_fs_pipeline(ShaderId vs, ShaderId fs, VkPipelineLayout layout, VkRenderPass rp,
        uint8_t blend_mode, VkSampleCountFlagBits samples, VkPipeline& out,
        const VkPipelineDepthStencilStateCreateInfo* ds = nullptr);

    enum class DrawType { StaticMesh, SkinnedMesh, UiTriangles, UiLines };
    VkPipeline Get_Draw_Pipeline(DrawType type, uint8_t blend_mode, bool depth_test, bool depth_write, uint32_t features);

    void transition_image(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
        VkImageLayout old_l, VkImageLayout new_l,
        VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s, VkAccessFlags src_a, VkAccessFlags dst_a);
    void transition_color(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l);
    void copy_scene_to(VkCommandBuffer cmd, VkImage dst);
    void copy_scene_color(VkCommandBuffer cmd) { copy_scene_to(cmd, scene_color_copy_.image); }

    VkDescriptorSet alloc_frame_set(uint32_t fi, VkDescriptorSetLayout layout);
    VkDescriptorSet get_tex_set(uint32_t fi, VkImageView view, VkSampler samp);
    VkDescriptorSet get_skinned_set(uint32_t fi, const CachedSkinnedMesh* cm);
    void erase_tex_sets(VkImageView view);
    void erase_skinned_sets(VkBuffer buf);
    void bind_textures(VkCommandBuffer cmd, uint32_t fi, VkPipelineLayout pl, VkDescriptorSetLayout layout,
        uint32_t set_idx, const VkDescriptorImageInfo* infos, uint32_t count);
    void draw_fullscreen(VkCommandBuffer cmd, VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h,
        VkPipeline pipe, VkPipelineLayout pl, const void* pc, uint32_t pc_sz, const VkRect2D* scissor = nullptr);

    void record_scene_commands(VkCommandBuffer cmd, uint32_t fi, const render::FramePair& pair,
        float interp_alpha, const host::RenderSettings& s);

    void compute_render_resolution(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect,
        const host::RenderSettings& s, uint32_t& out_w, uint32_t& out_h) const;
    void run_ambient_pass(VkCommandBuffer cmd, uint32_t fi, VkImageView src_view, const host::RenderSettings& s);
    void run_dof_pass(VkCommandBuffer cmd, uint32_t fi, const render::PostFxCmd& fx, const host::RenderSettings& s, VkImageView source, VkFramebuffer target);
    void run_post_fx_pass(VkCommandBuffer cmd, uint32_t fi, const render::PostFxCmd& fx, int ps2_w, int ps2_h);
    void run_noise_batch(VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, size_t first_idx, size_t count);
    void run_present_pass(VkCommandBuffer cmd, uint32_t fi, uint32_t image_index,
        VkImageView src_view, uint32_t src_w, uint32_t src_h,
        bool fixed_aspect, float target_aspect, const host::RenderSettings& s,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    bool create_readback(uint32_t w, uint32_t h, VkFormat fmt, ReadbackBuf& out);
    bool record_swapchain_readback(VkCommandBuffer cmd, uint32_t image_index, ReadbackBuf& out);
    void finish_readback(ReadbackBuf& rb, const std::string& path);
    void save_image_bmp(VkImage img, uint32_t w, uint32_t h, VkImageLayout cur_layout, const std::string& path);

    Context ctx_;
    Swapchain swapchain_;
    StagingRing staging_;
    AssetCache assets_;
    bool initialized_ = false, headless_ = false;
    uint64_t frame_counter_ = 0;
    VkCommandPool off_cmd_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer off_cmd_ = VK_NULL_HANDLE;
    VkFence off_fence_ = VK_NULL_HANDLE;

    VkDescriptorPool frame_pools_[kMaxFramesInFlight] {};
    VkDescriptorPool tex_desc_pool_ = VK_NULL_HANDLE;
    VkDescriptorPool mesh_desc_pool_ = VK_NULL_HANDLE;
    VkDescriptorPool imgui_pool_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_mesh_ubo_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_tex_[3] {}; // 1, 2, 3 combined samplers
    VkDescriptorSet static_mesh_sets_[kMaxFramesInFlight] {};
    VkDeviceSize ubo_align_ = 256, ssbo_align_ = 64;

    struct TexDescKey {
        VkImageView view;
        VkSampler samp;
        bool operator==(const TexDescKey& o) const { return view == o.view && samp == o.samp; }
    };
    struct SkinnedDescKey {
        VkBuffer inf, vert;
        bool operator==(const SkinnedDescKey& o) const { return inf == o.inf && vert == o.vert; }
    };
    // Hash of a key made of two handles.
    struct HandlePairHash {
        template <class K> size_t operator()(const K& k) const
        {
            const auto& [ha, hb] = k;
            uint64_t a = reinterpret_cast<uintptr_t>(ha), b = reinterpret_cast<uintptr_t>(hb);
            uint64_t h = (a * 0x9e3779b97f4a7c15ull) ^ (b * 0xbf58476d1ce4e5b9ull);
            return static_cast<size_t>(h ^ (h >> 33));
        }
    };
    std::unordered_map<TexDescKey, VkDescriptorSet, HandlePairHash> tex_desc_cache_;
    std::unordered_map<SkinnedDescKey, VkDescriptorSet, HandlePairHash> skinned_desc_cache_[kMaxFramesInFlight];

    // Per-frame scratch (members, so their storage is reused).
    render::InterpContext ictx_;
    std::vector<const CachedStaticMesh*> resolved_static_;
    std::vector<const CachedSkinnedMesh*> resolved_skinned_;
    std::vector<const CachedTexture*> static_tex_, skinned_tex_, dyn_tex_;
    std::vector<render::Mat4> interp_bones_;
    std::vector<ShadowVolumeVertex> shadow_verts_;
    std::vector<MeshBounds> shadow_receivers_;

    VkPipelineLayout pl_mesh_ = VK_NULL_HANDLE, pl_ui_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_shadow_vol_ = VK_NULL_HANDLE, pl_shadow_comp_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_dof_ = VK_NULL_HANDLE, pl_post_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ambient_ = VK_NULL_HANDLE, pl_present_ = VK_NULL_HANDLE;

    VkShaderModule shaders_[SH_COUNT] {};
    VkRenderPass rp_scene_clear_ = VK_NULL_HANDLE, rp_scene_load_ = VK_NULL_HANDLE, rp_scene_single_ = VK_NULL_HANDLE;
    VkRenderPass rp_post_1x_ = VK_NULL_HANDLE, rp_post_1x_blend_ = VK_NULL_HANDLE;

    uint32_t scene_w_ = 0, scene_h_ = 0;
    bool scene_drawn_ = false; // the scene target holds a picture (render_scene: holding it)
    VkSampleCountFlagBits scene_samples_ = VK_SAMPLE_COUNT_1_BIT;
    RenderTarget scene_color_msaa_, scene_color_1x_, scene_color_copy_, scene_depth_, scene_depth_1x_;
    // Feedback (SetReflex, fb_sample 3) reads the last game tick's picture: prev_scene_color_.
    // tick_scene_color_ is this tick's, kept from its first frame for the next.
    RenderTarget prev_scene_color_, tick_scene_color_;
    bool prev_scene_valid_ = false, tick_scene_kept_ = false;
    uint32_t kept_tick_id_ = 0, seen_tick_id_ = 0;
    uint64_t scene_frames_ = 0, prev_scene_wanted_ = ~0ull >> 1; // (frames recorded; the last that sampled the last tick's picture)
    VkImageView scene_depth_only_view_ = VK_NULL_HANDLE;
    VkFramebuffer fb_scene_ = VK_NULL_HANDLE, fb_scene_1x_ = VK_NULL_HANDLE;

    RenderTarget dof_coc_rt_, dof_bokeh_rt_;

    RenderTarget map_color_1x_, map_color_msaa_, map_depth_, map_depth_1x_; // (map_color_1x_ kept across scene rebuilds)
    VkFramebuffer fb_map_ = VK_NULL_HANDLE;
    bool map_drawn_ = false;
    RenderTarget heads_color_1x_, heads_color_msaa_, heads_depth_, heads_depth_1x_; // (heads_color_1x_ kept across scene rebuilds)
    VkFramebuffer fb_heads_ = VK_NULL_HANDLE;
    uint32_t head_size_ = kHeadSize;
    unsigned long long heads_frame_ = 0, head_drawn_[kHeadSlots] = {};
    bool heads_kept_ = false; // the heads picture's targets hold the last pass's slots (loaded, not cleared)
    VkFramebuffer fb_dof_copy_ = VK_NULL_HANDLE, fb_dof_coc_ = VK_NULL_HANDLE, fb_dof_bokeh_ = VK_NULL_HANDLE;

    static constexpr uint32_t kAmbW = 64, kAmbH = 36;
    RenderTarget amb_down_rt_, amb_ping_rt_, amb_prev_rt_, amb_curr_rt_;
    VkFramebuffer fb_amb_down_ = VK_NULL_HANDLE, fb_amb_ping_ = VK_NULL_HANDLE, fb_amb_curr_ = VK_NULL_HANDLE;
    bool amb_initialized_ = false;

    RenderTarget rgba_up_rt_;

    std::unordered_map<uint32_t, VkPipeline> mesh_pipelines_, ui_pipelines_;
    size_t pipelines_saved_ = 0, pipelines_seen_ = 0; // (render_scene: the cache file written after new ones)
    std::chrono::steady_clock::time_point pipelines_new_at_ {};
    // The mesh and UI pipelines' keys earlier runs used (vk_pipeline_keys.txt beside the cache): made
    // with the scene targets, not on first use mid-frame.
    std::set<uint32_t> known_mesh_keys_, known_ui_keys_;
    bool known_keys_loaded_ = false, known_keys_dirty_ = false;
    std::string pipeline_keys_path() const;
    void load_pipeline_keys();
    void save_pipeline_keys();
    void prewarm_pipelines();
    VkPipeline pipe_shadow_vol_ = VK_NULL_HANDLE, pipe_shadow_comp_ = VK_NULL_HANDLE, pipe_msaa_restore_ = VK_NULL_HANDLE;
    VkPipeline pipe_dof_coc_ = VK_NULL_HANDLE, pipe_dof_bokeh_ = VK_NULL_HANDLE, pipe_dof_comp_ = VK_NULL_HANDLE;
    VkPipeline pipe_post_reflex_[3] {}; // 0=alpha, 1=add, 2=sub
    VkPipeline pipe_post_noise_ = VK_NULL_HANDLE, pipe_post_invert_ = VK_NULL_HANDLE;
    VkPipeline pipe_amb_down_ = VK_NULL_HANDLE, pipe_amb_blur_ = VK_NULL_HANDLE, pipe_amb_temp_ = VK_NULL_HANDLE;
    VkPipeline pipe_present_ = VK_NULL_HANDLE;

    GpuBuffer dummy_ssbo_;
    std::string pending_screenshot_;
    RendererStats stats_;
};

} // namespace vk
