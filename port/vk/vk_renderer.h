// Native PC Vulkan Renderer: scene rendering, shadows, water refraction, CoC Bokeh DoF,
// Ambient Mode framing, Sharp Bilinear presentation, and ImGui Vulkan integration.
#pragma once

#include "host/settings.h"
#include "render/interp.h"
#include "render/scene_capture.h"
#include "render/scene_ir.h"
#include "vk/vk_assets.h"
#include "vk/vk_context.h"
#include "vk/vk_staging.h"
#include "vk/vk_swapchain.h"

#include <cstdint>
#include <functional>
#include <string>

struct SDL_Window;

namespace vk {

struct RendererStats {
    std::string gpu_name;
    uint32_t render_w = 0;
    uint32_t render_h = 0;
    uint32_t swap_w = 0;
    uint32_t swap_h = 0;
    int msaa_samples = 1;
    uint32_t draw_calls = 0;
    uint32_t static_draws = 0;
    uint32_t skinned_draws = 0;
    uint32_t shadow_draws = 0;
    uint32_t ui_draws = 0;
    size_t cached_static_meshes = 0;
    size_t cached_skinned_meshes = 0;
    size_t cached_textures = 0;
    uint64_t tex_vram_bytes = 0;
    MemoryTelemetry mem;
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

    // Notify of window resize.
    void on_resize() { swapchain_.mark_dirty(); }

    // Request saving the next rendered frame to a BMP file (for IMOQ_SCREENSHOT).
    void request_screenshot(const std::string& path) { pending_screenshot_ = path; }

    // Render the latest captured RenderFrame (with interpolation factor `alpha`), post-FX,
    // Ambient Mode backdrop if fixed-aspect, Sharp Bilinear present, and ImGui callback.
    bool render_scene(uint32_t window_w, uint32_t window_h,
        const render::FramePair& pair, float interp_alpha,
        bool fixed_aspect, float fixed_aspect_ratio,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    // Present raw RGBA8 pixels (FMVs, status screens, or legacy fallback) with Ambient Mode +
    // Sharp Bilinear + ImGui callback.
    bool present_rgba(const uint32_t* pixels, int width, int height,
        uint32_t window_w, uint32_t window_h,
        float content_aspect, bool force_fixed_aspect,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    RendererStats stats() const { return stats_; }

    // Compute normalized picture rect [x, y, w, h] in swapchain coordinates for HUD overlay alignment.
    void picture_rect(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect, float target_aspect,
        float out_rect[4]) const;

private:
    struct RenderTarget {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t width = 0;
        uint32_t height = 0;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    };

    struct BlendKey {
        uint8_t blend_mode; // 0=opaque, 1=alpha, 2=additive, 3=subtractive, 4=rev_sub, 5=noop, 6=src_minus_dst
        uint8_t depth_test; // 0=off, 1=gequal
        uint8_t depth_write;// 0=off, 1=on
        uint8_t is_skinned; // 0=static, 1=skinned

        bool operator==(const BlendKey& o) const
        {
            return blend_mode == o.blend_mode && depth_test == o.depth_test
                && depth_write == o.depth_write && is_skinned == o.is_skinned;
        }
    };
    struct BlendKeyHash {
        size_t operator()(const BlendKey& k) const
        {
            return (k.blend_mode) | (k.depth_test << 4) | (k.depth_write << 5) | (k.is_skinned << 6);
        }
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

    VkPipeline get_mesh_pipeline(BlendKey key);
    VkPipeline get_ui_pipeline(uint8_t blend_mode, bool is_lines, bool depth_test, bool depth_write, bool post_1x = false);

    void transition_image(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
        VkImageLayout old_l, VkImageLayout new_l,
        VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s,
        VkAccessFlags src_a, VkAccessFlags dst_a);

    void compute_render_resolution(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect,
        const host::RenderSettings& s, uint32_t& out_w, uint32_t& out_h) const;

    void run_ambient_pass(VkCommandBuffer cmd, uint32_t frame_index, VkImageView src_view,
        const host::RenderSettings& s);
    void run_dof_pass(VkCommandBuffer cmd, uint32_t frame_index, const render::PostFxCmd& fx,
        const host::RenderSettings& s);
    void run_post_fx_pass(VkCommandBuffer cmd, uint32_t frame_index, const render::PostFxCmd& fx);
    void run_present_pass(VkCommandBuffer cmd, uint32_t frame_index, uint32_t image_index,
        VkImageView src_view, uint32_t src_w, uint32_t src_h,
        bool fixed_aspect, float target_aspect, const host::RenderSettings& s,
        const std::function<void(VkCommandBuffer)>& draw_imgui);

    VkDescriptorSet alloc_frame_set(uint32_t frame_index, VkDescriptorSetLayout layout);

    Context ctx_;
    Swapchain swapchain_;
    StagingRing staging_;
    AssetCache assets_;
    bool initialized_ = false;
    uint64_t frame_counter_ = 0;

    // Descriptor pools (per-frame transient pool reset every frame + dedicated ImGui pool)
    VkDescriptorPool frame_pools_[kMaxFramesInFlight] {};
    VkDescriptorPool imgui_pool_ = VK_NULL_HANDLE;

    // Descriptor set layouts
    VkDescriptorSetLayout set_layout_mesh_ubo_ = VK_NULL_HANDLE; // binding 0 UBO, 1..3 SSBO
    VkDescriptorSetLayout set_layout_1tex_ = VK_NULL_HANDLE;     // binding 0 combined sampler
    VkDescriptorSetLayout set_layout_2tex_ = VK_NULL_HANDLE;     // binding 0,1 combined samplers
    VkDescriptorSetLayout set_layout_3tex_ = VK_NULL_HANDLE;     // binding 0,1,2 combined samplers

    // Pipeline layouts
    VkPipelineLayout pl_mesh_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ui_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_shadow_vol_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_shadow_comp_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_dof_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_post_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ambient_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_present_ = VK_NULL_HANDLE;

    // Shader modules
    VkShaderModule sm_present_vs_ = VK_NULL_HANDLE, sm_present_fs_ = VK_NULL_HANDLE;
    VkShaderModule sm_ambient_vs_ = VK_NULL_HANDLE, sm_ambient_down_ = VK_NULL_HANDLE,
                   sm_ambient_blur_ = VK_NULL_HANDLE, sm_ambient_temp_ = VK_NULL_HANDLE;
    VkShaderModule sm_mesh_static_vs_ = VK_NULL_HANDLE, sm_mesh_skinned_vs_ = VK_NULL_HANDLE, sm_mesh_fs_ = VK_NULL_HANDLE;
    VkShaderModule sm_ui_vs_ = VK_NULL_HANDLE, sm_ui_fs_ = VK_NULL_HANDLE;
    VkShaderModule sm_shadow_vol_vs_ = VK_NULL_HANDLE, sm_shadow_vol_fs_ = VK_NULL_HANDLE,
                   sm_shadow_comp_vs_ = VK_NULL_HANDLE, sm_shadow_comp_fs_ = VK_NULL_HANDLE;
    VkShaderModule sm_dof_vs_ = VK_NULL_HANDLE, sm_dof_coc_ = VK_NULL_HANDLE,
                   sm_dof_bokeh_ = VK_NULL_HANDLE, sm_dof_comp_ = VK_NULL_HANDLE;
    VkShaderModule sm_post_vs_ = VK_NULL_HANDLE, sm_post_reflex_ = VK_NULL_HANDLE,
                   sm_post_noise_ = VK_NULL_HANDLE, sm_post_invert_ = VK_NULL_HANDLE;

    // Render passes
    VkRenderPass rp_scene_clear_ = VK_NULL_HANDLE;
    VkRenderPass rp_scene_load_ = VK_NULL_HANDLE;
    VkRenderPass rp_post_1x_ = VK_NULL_HANDLE; // Single color attachment (1x RGBA8)
    VkRenderPass rp_post_1x_blend_ = VK_NULL_HANDLE;

    // Scene offscreen targets
    uint32_t scene_w_ = 0, scene_h_ = 0;
    VkSampleCountFlagBits scene_samples_ = VK_SAMPLE_COUNT_1_BIT;
    RenderTarget scene_color_msaa_; // Used when samples > 1
    RenderTarget scene_color_1x_;   // Resolved 1x scene color
    RenderTarget scene_color_copy_; // Copy for water refraction / DoF / Post-FX
    RenderTarget scene_depth_;      // D32_SFLOAT_S8_UINT (MSAA if samples > 1)
    RenderTarget scene_depth_1x_;   // Resolved or copied 1x D32_SFLOAT for DoF sampling
    VkImageView scene_depth_only_view_ = VK_NULL_HANDLE;
    VkFramebuffer fb_scene_ = VK_NULL_HANDLE;
    VkFramebuffer fb_scene_1x_ = VK_NULL_HANDLE;

    // Half-res DoF targets
    RenderTarget dof_coc_rt_;
    RenderTarget dof_bokeh_rt_;
    VkFramebuffer fb_dof_coc_ = VK_NULL_HANDLE;
    VkFramebuffer fb_dof_bokeh_ = VK_NULL_HANDLE;

    // 64x36 Ambient Mode targets
    static constexpr uint32_t kAmbW = 64;
    static constexpr uint32_t kAmbH = 36;
    RenderTarget amb_down_rt_;
    RenderTarget amb_ping_rt_;
    RenderTarget amb_prev_rt_;
    RenderTarget amb_curr_rt_;
    VkFramebuffer fb_amb_down_ = VK_NULL_HANDLE;
    VkFramebuffer fb_amb_ping_ = VK_NULL_HANDLE;
    VkFramebuffer fb_amb_curr_ = VK_NULL_HANDLE;
    bool amb_initialized_ = false;

    // CPU / Movie RGBA upload texture
    RenderTarget rgba_up_rt_;

    // Pipelines
    std::unordered_map<BlendKey, VkPipeline, BlendKeyHash> mesh_pipelines_;
    std::unordered_map<uint32_t, VkPipeline> ui_pipelines_;
    VkPipeline pipe_shadow_vol_ = VK_NULL_HANDLE;
    VkPipeline pipe_shadow_comp_ = VK_NULL_HANDLE;
    VkPipeline pipe_msaa_restore_ = VK_NULL_HANDLE;
    VkPipeline pipe_dof_coc_ = VK_NULL_HANDLE;
    VkPipeline pipe_dof_bokeh_ = VK_NULL_HANDLE;
    VkPipeline pipe_dof_comp_ = VK_NULL_HANDLE;
    VkPipeline pipe_post_reflex_ = VK_NULL_HANDLE;
    VkPipeline pipe_post_noise_ = VK_NULL_HANDLE;
    VkPipeline pipe_post_invert_ = VK_NULL_HANDLE;
    VkPipeline pipe_amb_down_ = VK_NULL_HANDLE;
    VkPipeline pipe_amb_blur_ = VK_NULL_HANDLE;
    VkPipeline pipe_amb_temp_ = VK_NULL_HANDLE;
    VkPipeline pipe_present_ = VK_NULL_HANDLE;

    // Dummy 64-byte SSBO bound when rendering static meshes (satisfies descriptor validation)
    GpuBuffer dummy_ssbo_;

    std::string pending_screenshot_;
    struct SwapReadback {
        VkBuffer buf = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        void* mapped = nullptr;
        uint32_t w = 0, h = 0;
        VkFormat fmt = VK_FORMAT_UNDEFINED;
    };
    bool record_swapchain_readback(VkCommandBuffer cmd, uint32_t image_index, SwapReadback& out);
    void finish_swapchain_readback(SwapReadback& rb, const std::string& path);
    void save_image_bmp(VkImage img, uint32_t w, uint32_t h, VkImageLayout cur_layout, const std::string& path);

    RendererStats stats_;
};

} // namespace vk
