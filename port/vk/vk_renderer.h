#pragma once

#include "host/settings.h"
#include "render/interp.h"
#include "render/material.h"
#include "render/post_fx.h"
#include "render/scene_capture.h"
#include "render/scene_ir.h"
#include "vk/vk_assets.h"
#include "vk/vk_context.h"
#include "vk/vk_staging.h"
#include "vk/vk_swapchain.h"

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <unordered_map>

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

    bool Keep_Picture(const render::RenderFrame& frame);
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
    VkImageView map_view() const { return map_.Color.view; }
    bool map_drawn() const { return map_drawn_; }
    // UI mods' portraits: the party's heads (port/game/heads.cpp) drawn alone into kHeadSlots squares
    // of kHeadSize side by side (the heads layer's slots on the screen fill them), sampled by the
    // overlay. As the map's, the image lives as long as the renderer; heads_drawn: since when (the
    // frame count) each slot was last drawn, 0 never.
    static constexpr uint32_t kHeadSize = 256, kHeadSlots = 4;
    uint32_t head_size() const { return heads_.Color.height ? heads_.Color.height : kHeadSize; }
    VkImageView heads_view() const { return heads_.Color.view; }
    unsigned long long heads_frame() const { return heads_frame_; }
    unsigned long long head_drawn(int slot) const { return slot >= 0 && slot < static_cast<int>(kHeadSlots) ? head_drawn_[slot] : 0; }
    void picture_rect(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect, float target_aspect, float out_rect[4]) const;

    void (*ShaderProgress)(VkCommandBuffer, unsigned, float) = nullptr;

private:
    struct alignas(16) DrawUniforms {
        render::Mat4 Mvp;
        render::Mat4 World;
        float LightDir[3][4], ActorCenter[4];
        render::Mat4 LightColor;
        render::MeshMaterial Material;
        uint32_t LightingTags;
    };
    static_assert(sizeof(DrawUniforms) == 320);

    struct CameraUniforms {
        render::Mat4 ViewProj;
        float FogParams[4], FogColor[4], Viewport[4];
    };
    static_assert(sizeof(CameraUniforms) == 112);

    enum ShaderId : uint32_t {
        SH_FULLSCREEN_VS, SH_PRESENT_FS,
        SH_AMB_DOWN, SH_AMB_BLUR,
        SH_MESH_STATIC_VS, SH_MESH_SKINNED_VS, SH_MESH_FS, SH_MESH_FS_DEPTH,
        SH_GRASS_CULL, SH_GRASS_VS, SH_GRASS_FS,
        SH_LIT_STATIC, SH_LIT_SKINNED, SH_LIT_FRAGMENT, SH_LIT_DEPTH,
        SH_SUN_STATIC, SH_SUN_SKINNED, SH_SUN_DYNAMIC, SH_SUN_CUTOUT, SH_CUTOUT_DEPTH, SH_SHADOW_DEPTH,
        SH_CS_BAKE_SURFELS, SH_CS_BAKE_PROBES, SH_CS_RELIGHT_SURFELS, SH_CS_BOUNCE_SURFELS, SH_CS_GATHER_PROBES, SH_CS_BAKE_SHAFTS,
        SH_VOL_HIZ_DOWN, SH_VOL_SSILVB, SH_VOL_GODRAYS, SH_VOL_BILATERAL,
        SH_BLOOM_PREFILTER, SH_BLOOM_DOWN, SH_BLOOM_UP,
        SH_UBER_POST,
        SH_UI_VS, SH_UI_FS, SH_UI_FS_DEPTH,
        SH_SHADOW_VOL_VS, SH_SHADOW_VOL_FS, SH_SHADOW_COMP_FS,
        SH_DOF_COC, SH_DOF_BOKEH, SH_DOF_PAINT, SH_DOF_COMP,
        SH_POST_REFLEX, SH_POST_NOISE, SH_POST_INVERT, SH_RESTORE,
        SH_COUNT
    };

    struct RenderTarget {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        uint32_t width = 0, height = 0;
    };

    struct ReadbackBuf {
        VkBuffer buf = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        void* mapped = nullptr;
        uint32_t w = 0, h = 0;
        VkFormat fmt = VK_FORMAT_UNDEFINED;
    };

    void Reset_Frame(uint32_t frame_index);

    bool create_descriptor_layouts_and_pools();
    bool Create_Color_Pass(VkRenderPass& pass, VkFormat format, VkAttachmentLoadOp load = VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    bool create_render_passes();
    VkShaderModule Shader(ShaderId id);
    bool Create_Pipeline_Layouts();
    bool Compile(VkPipeline& pipeline, const VkGraphicsPipelineCreateInfo& info);
    bool Compile(const std::function<bool()>& build);
    void Disable(bool& capability, const char* feature);
    bool Ensure_Dof(bool paint, bool hdr);
    bool create_ambient_resources();
    struct ComputeLayout {
        static constexpr uint32_t kCapacity = 15;
        VkDescriptorSetLayout Set = VK_NULL_HANDLE;
        VkPipelineLayout Pipeline = VK_NULL_HANDLE;
        VkDescriptorSetLayoutBinding Bindings[kCapacity] {};
        uint32_t Count = 0, BufferCount = 0;
        bool Create(VkDevice device, std::initializer_list<uint32_t> slots, uint32_t buffers = 14, uint32_t samplers = 1);
        void Write(VkDevice device, VkDescriptorSet set, const VkDescriptorBufferInfo* buffers, const VkDescriptorImageInfo* images) const;
    };
    bool Create_Lighting_Layouts();
    bool Shadow_Pipeline(VkPipeline& pipeline, ShaderId shader, bool cutout);
    bool Compute_Pipeline(VkPipeline& pipeline, ShaderId shader, const ComputeLayout& layout, uint32_t flags = 0);
    void Destroy_Lighting_Pipelines();
    void Configure_Lighting(const host::RenderSettings& settings, bool has_camera);
    bool Create_Lighting(uint32_t sun_static_size, uint32_t sun_dynamic_size, uint32_t local_face_size);
    void Destroy_Lighting();
    VkImageView Update_Lighting_Textures(const render::RenderFrame& frame, uint32_t shadow_quality);
    bool Update_Shadow_Casters(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, bool bake);
    void Begin_Shadow(VkCommandBuffer command, const RenderTarget& target);
    void End_Shadow(VkCommandBuffer command, const RenderTarget& target);
    struct ShadowView;
    void Draw_Shadow_World(VkCommandBuffer command, const ShadowView& view, const render::SceneGeometry& geometry);
    void Draw_Shadow_Casters(
        VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings, const ShadowView& view
    );
    void Draw_Lighting_Shadows(
        VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings, uint32_t shadow_count
    );
    bool Upload_Bake_Geometry(VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene, bool bvh_only);
    bool Upload_Cached_Bake(VkCommandBuffer command, uint32_t frame_index);
    bool Bake_Visibility(VkCommandBuffer command, uint32_t frame_index, VkDescriptorSet set, bool write_disk);
    struct LightingDispatch;
    VkDescriptorSet Compute_Set(uint32_t frame_index, LightingDispatch& dispatch, const ComputeLayout& layout, bool reverse = false);
    bool Bake_Scene(VkCommandBuffer command, uint32_t frame_index, const render::Lighting& scene, LightingDispatch& dispatch, bool allow_disk);
    void Relight_Probes(VkCommandBuffer command, VkDescriptorSet direct, VkDescriptorSet input, VkDescriptorSet output, uint32_t bounces);
    VkDescriptorSet Create_Lighting_Set(uint32_t frame_index);
    VkDescriptorSet Prepare_Lighting(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame, const host::RenderSettings& settings);
    bool Bind_Mesh(VkCommandBuffer command, uint32_t frame_index, const DrawUniforms& uniforms, const CameraUniforms& camera,
                   const CachedSkinnedMesh* mesh = nullptr, const StagingSlice& bones = {}, VkDeviceSize bone_bytes = 0);
    StagingSlice Stage_Camera(uint32_t frame_index, const CameraUniforms& camera);
    static bool Outside_View(const render::Mat4& matrix, const CachedStaticMesh& mesh, float padding = 1.0f);
    StagingSlice Stage_Bones(uint32_t frame_index, const render::RenderFrame& frame, size_t index);
    struct VolOutput {
        const RenderTarget* Shafts = nullptr;
        VkImageView Ssilvb = VK_NULL_HANDLE;
        VkImageView DepthView = VK_NULL_HANDLE;
        uint32_t Width = 0;
        uint32_t Height = 0;
    };

    enum TargetPass : uint8_t { Ldr1x, Hdr1x, Ldr2x, Hdr2x, Ldr4x, Hdr4x, UberUi, PassCount };
    enum ReflexSpace : uint32_t { ReflexLdr, ReflexSrgbToHdr, ReflexHdr, ReflexCount };
    using ReflexPipelines = VkPipeline[3]; // alpha, add, subtract

    struct ScenePass {
        VkSampleCountFlagBits Samples;
        bool Hdr;
        VkRenderPass Clear = VK_NULL_HANDLE;
        VkRenderPass Load = VK_NULL_HANDLE;
        VkRenderPass Single = VK_NULL_HANDLE;
        VkRenderPass ClearDepth = VK_NULL_HANDLE;
        VkPipeline Restore = VK_NULL_HANDLE;
        VkPipeline ShadowVolume = VK_NULL_HANDLE;
        VkPipeline ShadowComposite = VK_NULL_HANDLE;
        ReflexPipelines Reflex {};
    };

    bool Create_Scene_Pass(ScenePass& pass);
    bool Create_Shadow_Pipelines(ScenePass& pass);

    static constexpr VkPipelineInputAssemblyStateCreateInfo kTriangles {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST
    };
    static constexpr VkPipelineViewportStateCreateInfo kViewport { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1 };
    static constexpr VkDynamicState kDynamicStates[] { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    static constexpr VkPipelineDynamicStateCreateInfo kDynamicViewport { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, kDynamicStates };
    static VkPipelineRasterizationStateCreateInfo Rasterization(VkBool32 depth_clamp = VK_FALSE);

    void Dispatch_Grass_Cull(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame,
                             const host::RenderSettings& settings);
    void Draw_Grass(VkCommandBuffer command, uint32_t frame_index, const render::RenderFrame& frame,
                    const host::RenderSettings& settings, TargetPass pass_kind, uint32_t& draws);
    bool Lighting_Suppresses_Stencils() const;
    void Lighting_Actor_Rim_Params(const render::RenderFrame& frame, float out_dir[4], float out_color[4]) const;
    void Set_Cloud_Offset(DrawUniforms& draw, const render::Lighting& scene, const render::Mat4& world) const;
    VolOutput Run_Lighting_Post_Passes(VkCommandBuffer command, uint32_t frame_index, const host::RenderSettings& settings);
    VkDescriptorBufferInfo Lighting_Header_Buffer() const;
    uint32_t Lookup_Mesh_Lighting_Tags(uint32_t packed, const void* instance_id, const CachedSkinnedMesh* skinned, const float* world_pos, bool toon) const;
    bool Get_Scene_Fog(float out_params[4], uint32_t& out_color) const;
    void Reorient_Stencil_Shadow(const render::RenderFrame& frame, const render::Mat4& world, float light_normal[4], float shadow_vector[4], int& shadow_alpha) const;
    bool Ensure_Window_Targets(host::RenderSettings& settings, bool fixed_aspect);
    bool Ensure_Scene_Targets(uint32_t w, uint32_t h, host::RenderSettings& settings);
    bool Create_Scene_Targets(uint32_t w, uint32_t h, VkSampleCountFlagBits samples);
    void destroy_scene_targets();
    void Destroy_Picture_Targets(bool keep_color = false);
    bool Create_Depth_Pyramid(uint32_t width, uint32_t height);
    void Destroy_Lighting_Targets();
    void destroy_target(RenderTarget& rt);
    bool create_target(RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt,
        VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t depth = 1, VkImageCreateFlags create_flags = 0, uint32_t mips = 1);
    bool Create_Filter_Target(RenderTarget& target, uint32_t width, uint32_t height, VkRenderPass pass, VkFormat format, VkImageUsageFlags extra = 0);
    void Destroy_Framebuffer(VkFramebuffer& framebuffer);
    bool create_fb(VkRenderPass rp, const VkImageView* views, uint32_t count, uint32_t w, uint32_t h, VkFramebuffer& out);
    bool Create_Fullscreen_Pipeline(
        ShaderId shader, VkPipelineLayout layout, VkRenderPass pass, uint8_t blend, VkPipeline& pipeline,
        uint32_t flags = 0, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT, const VkPipelineDepthStencilStateCreateInfo* depth = nullptr
    );

    enum class DrawType { StaticMesh, SkinnedMesh, UiTriangles, UiLines };
    static uint32_t Lighting_Features(const host::RenderSettings& settings, bool field);
    bool Dynamic_Depth(uint32_t features, TargetPass pass) const;
    uint32_t Draw_Key(DrawType type, uint8_t blend_mode, bool depth_test, bool depth_write, uint32_t features, TargetPass pass) const;
    VkPipeline Create_Draw_Pipeline(uint32_t key);
    VkPipeline Get_Draw_Pipeline(DrawType type, uint8_t blend_mode, bool depth_test, bool depth_write, uint32_t features, TargetPass pass);

    void transition_image(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
        VkImageLayout old_l, VkImageLayout new_l,
        VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s, VkAccessFlags src_a, VkAccessFlags dst_a, uint32_t mip = 0);
    void transition_color(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, uint32_t mip = 0);
    void Copy_Color(VkCommandBuffer command, VkImage source, VkImage destination);

    VkDescriptorSet Allocate_Set(VkDescriptorPool pool, VkDescriptorSetLayout layout);
    void Write_Ring_Mesh_Set(VkDescriptorSet set, uint32_t frame_index, const CachedSkinnedMesh* mesh);
    VkDescriptorSet alloc_frame_set(uint32_t fi, VkDescriptorSetLayout layout);
    VkDescriptorSet get_tex_set(uint32_t fi, VkImageView view, VkSampler samp);
    VkDescriptorSet get_skinned_set(uint32_t fi, const CachedSkinnedMesh* cm);
    void erase_tex_sets(VkImageView view);
    void erase_skinned_sets(VkBuffer buf);
    // Separate writes avoid a driver bug on Adreno when a write spans bindings.
    static void Write_Images(VkDescriptorSet set, VkWriteDescriptorSet* writes, const VkDescriptorImageInfo* images, uint32_t count, uint32_t first = 0)
    {
        for (uint32_t index = 0; index < count; ++index) {
            const auto type = images[index].sampler ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            writes[first + index] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, first + index, 0, 1, type, images + index };
        }
    }
    bool Bind_Textures(VkCommandBuffer cmd, uint32_t fi, VkPipelineLayout layout, const VkDescriptorImageInfo* images, uint32_t count);
    void draw_fullscreen(VkCommandBuffer cmd, VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h,
        VkPipeline pipe, VkPipelineLayout pl, const void* pc, uint32_t pc_sz, const VkRect2D* scissor = nullptr);

    struct Scene;

    struct SceneReads {
        bool SamplesScene = false;
        bool ReadsCurrent = false;
    };
    SceneReads Prepare_Meshes(VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, bool toon);
    void record_scene_commands(VkCommandBuffer cmd, uint32_t fi, const render::FramePair& pair,
        float interp_alpha, const host::RenderSettings& s);

    void run_ambient_pass(VkCommandBuffer cmd, uint32_t fi, VkImageView src_view, const host::RenderSettings& s);
    void Transition_Scene_Depth(VkCommandBuffer command, bool sample);
    void run_dof_pass(VkCommandBuffer cmd, uint32_t fi, render::DofPush pc, VkImageView source, VkFramebuffer target);
    void Composite_Scene(
        VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, const VolOutput& volume,
        const render::DofPush* dof, bool bloom, bool actor_rim
    );
    bool run_bloom_pass(VkCommandBuffer cmd, uint32_t fi);
    bool run_present_pass(VkCommandBuffer cmd, uint32_t fi, uint32_t& image_index,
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
    VkDescriptorSetLayout lighting_layout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_tex_[3] {}; // 1, 2, 3 combined samplers
    VkDescriptorSetLayout set_layout_bloom_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_uber_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_grass_draw_ = VK_NULL_HANDLE;
    VkDescriptorSet static_mesh_sets_[kMaxFramesInFlight] {};
    VkDeviceSize ubo_align_ = 256, ssbo_align_ = 64;

    struct TextureSet {
        VkSampler Sampler;
        VkDescriptorSet Set;
    };
    std::unordered_multimap<VkImageView, TextureSet> tex_desc_cache_;
    std::unordered_map<VkBuffer, VkDescriptorSet> skinned_desc_cache_[kMaxFramesInFlight];

    // Per-frame scratch (members, so their storage is reused).
    render::InterpContext ictx_;
    std::vector<const CachedStaticMesh*> resolved_static_;
    std::vector<const CachedSkinnedMesh*> resolved_skinned_;
    std::vector<const CachedTexture*> static_tex_, skinned_tex_, dyn_tex_;
    std::vector<render::Mat4> interp_bones_;
    std::vector<StagingSlice> staged_bones_;
    std::vector<ShadowVolumeVertex> shadow_verts_;
    std::vector<MeshBounds> shadow_receivers_;

    VkPipelineLayout pl_mesh_ = VK_NULL_HANDLE, pl_ui_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_shadow_vol_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_dof_ = VK_NULL_HANDLE, pl_post_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_bloom_ = VK_NULL_HANDLE, pl_uber_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_grass_draw_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ambient_ = VK_NULL_HANDLE, pl_present_ = VK_NULL_HANDLE;

    VkShaderModule shaders_[SH_COUNT] {};
    ScenePass passes_[PassCount] {
        { VK_SAMPLE_COUNT_1_BIT, false }, { VK_SAMPLE_COUNT_1_BIT, true },
        { VK_SAMPLE_COUNT_2_BIT, false }, { VK_SAMPLE_COUNT_2_BIT, true },
        { VK_SAMPLE_COUNT_4_BIT, false }, { VK_SAMPLE_COUNT_4_BIT, true },
        { VK_SAMPLE_COUNT_1_BIT, false }
    };
    TargetPass scene_ldr_ = Ldr1x;
    TargetPass scene_hdr_ = Hdr1x;
    VkRenderPass rp_bloom_down_ = VK_NULL_HANDLE, rp_bloom_up_ = VK_NULL_HANDLE;
    VkRenderPass rp_post_1x_ = VK_NULL_HANDLE, rp_post_1x_blend_ = VK_NULL_HANDLE, rp_rgba16f_ = VK_NULL_HANDLE;

    VkExtent2D requested_scene_ {};
    uint32_t scene_w_ = 0, scene_h_ = 0;
    bool scene_modern_ = false, scene_dof_ = false;
    bool scene_drawn_ = false; // the scene target holds a picture (render_scene: holding it)
    host::GraphicsCaps caps_;
    unsigned compiled_ = 0;
    float compile_time_ = 0, next_progress_ = 0;
    VkSampleCountFlagBits scene_samples_ = VK_SAMPLE_COUNT_1_BIT;
    RenderTarget scene_color_msaa_, scene_color_1x_, scene_color_copy_, scene_depth_, scene_depth_1x_;
    RenderTarget scene_hdr_msaa_, scene_hdr_1x_, scene_hdr_copy_;
    static constexpr uint32_t kBloomMips = 4;
    RenderTarget bloom_rt_[kBloomMips] {};
    // Feedback (SetReflex, fb_sample 3) reads the last game tick's picture: prev_scene_color_.
    // tick_scene_color_ is this tick's, kept from its first frame for the next.
    RenderTarget prev_scene_color_, tick_scene_color_;
    bool prev_scene_valid_ = false, tick_scene_kept_ = false;
    uint32_t kept_tick_id_ = 0, seen_tick_id_ = 0;
    uint64_t scene_frames_ = 0, prev_scene_wanted_ = ~0ull >> 1; // (frames recorded; the last that sampled the last tick's picture)
    VkImageView scene_depth_only_view_ = VK_NULL_HANDLE;
    VkImageView scene_stencil_only_view_ = VK_NULL_HANDLE;
    VkFramebuffer fb_scene_ = VK_NULL_HANDLE, fb_scene_1x_ = VK_NULL_HANDLE;
    VkFramebuffer fb_scene_hdr_ = VK_NULL_HANDLE, fb_scene_hdr_color_1x_ = VK_NULL_HANDLE;
    VkFramebuffer fb_uber_ui_ = VK_NULL_HANDLE;

    RenderTarget post_scratch_, dof_bokeh_rt_;

    struct Picture {
        RenderTarget Color, Depth, Multisample, Resolve;
    };
    Picture map_, heads_;
    bool map_drawn_ = false;
    unsigned long long heads_frame_ = 0, head_drawn_[kHeadSlots] = {};
    bool heads_kept_ = false; // the heads picture's targets hold the last pass's slots (loaded, not cleared)
    VkFramebuffer fb_dof_copy_ = VK_NULL_HANDLE;

    static constexpr uint32_t kAmbW = 64, kAmbH = 36;
    RenderTarget amb_down_rt_, amb_ping_rt_;

    struct LightingPipelines {
        VkRenderPass DepthPass = VK_NULL_HANDLE;
        VkPipelineLayout PlSunStatic = VK_NULL_HANDLE;
        VkPipeline SunStaticPipe = VK_NULL_HANDLE;
        VkPipeline SunSkinnedPipe = VK_NULL_HANDLE;
        VkPipeline SunSkinnedCutoutPipe = VK_NULL_HANDLE;
        VkPipeline SunDynamicPipe = VK_NULL_HANDLE;
        VkPipeline SunCutoutPipe = VK_NULL_HANDLE;
        VkSampler ShadowSampler = VK_NULL_HANDLE;

        ComputeLayout Bake, Direct, Bounce, Grass;
        VkPipeline CsBakeSurfels[2] {};
        VkPipeline CsBakeProbes[3] {};
        VkPipeline CsRelightSurfels = VK_NULL_HANDLE;
        VkPipeline CsBounceSurfels = VK_NULL_HANDLE;
        VkPipeline CsGatherProbes = VK_NULL_HANDLE;
        VkPipeline CsBakeShafts = VK_NULL_HANDLE;

        VkPipeline CsCullGrass = VK_NULL_HANDLE;
        VkDescriptorSetLayout VolLayout = VK_NULL_HANDLE;
        VkPipelineLayout PlVol = VK_NULL_HANDLE;
        VkRenderPass VolHizPass = VK_NULL_HANDLE;
        VkPipeline PipeHizDown = VK_NULL_HANDLE;
        VkPipeline PipeSsilvb = VK_NULL_HANDLE;
        VkPipeline PipeGodrays = VK_NULL_HANDLE;
        VkPipeline PipeBilateral = VK_NULL_HANDLE;
    } lighting_pipelines_;
    struct LightingState;
    LightingState* lighting_state_ = nullptr;
    uint32_t lighting_quality_ = 0;
    struct MeshLighting {
        uint32_t Flags = 0;
        int32_t HeadBone = -1;
        const render::Lighting::Face* Face = nullptr;
    };
    std::unordered_map<const void*, MeshLighting> mesh_tags_;
    MeshLighting Mesh_Lighting(const void* key) const;

    RenderTarget rgba_up_rt_;

    std::unordered_map<uint32_t, VkPipeline> draw_pipelines_;
    VkPipeline pipe_dof_coc_ = VK_NULL_HANDLE, pipe_dof_bokeh_ = VK_NULL_HANDLE, pipe_dof_paint_ = VK_NULL_HANDLE, pipe_dof_comp_ = VK_NULL_HANDLE;
    VkPipeline pipe_bloom_prefilter_ = VK_NULL_HANDLE, pipe_bloom_down_ = VK_NULL_HANDLE, pipe_bloom_up_ = VK_NULL_HANDLE;
    VkPipeline post_pipelines_[PostFeature::SampleZero * 2] {};
    ReflexPipelines pipe_post_reflex_[ReflexCount] {};
    VkPipeline pipe_post_noise_ = VK_NULL_HANDLE, pipe_post_invert_ = VK_NULL_HANDLE;
    VkPipeline pipe_amb_down_ = VK_NULL_HANDLE, pipe_amb_blur_ = VK_NULL_HANDLE;
    VkPipeline pipe_present_ = VK_NULL_HANDLE;

    struct OpaqueRunItem {
        size_t cmd_index;
        VkImageView tex_view;
        uint8_t bin;
    };
    std::vector<OpaqueRunItem> opaque_run_;
    CameraUniforms last_cam_ubo_ {};
    StagingSlice last_cam_slice_ {};
    bool last_cam_valid_ = false;
    GpuBuffer dummy_ssbo_;
    std::string pending_screenshot_;
    RendererStats stats_;
};

} // namespace vk
