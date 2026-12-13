// Native PC Vulkan Renderer: 3D static/skinned, stencil shadows, water refraction,
// half-res CoC Bokeh DoF, Post-FX, Ambient Mode, Sharp Bilinear present, and ImGui.
#include "vk/vk_renderer.h"

#include "include/pc_timestep.h"
#include "include/pc_vk_render.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef IMOQ_VK_SDL
#include <SDL3/SDL.h>
#endif

#include "vk_ambient_fs_blur.h"
#include "vk_ambient_fs_downsample.h"
#include "vk_ambient_fs_temporal.h"
#include "vk_ambient_vs_main.h"
#include "vk_dof_fs_bokeh.h"
#include "vk_dof_fs_coc_down.h"
#include "vk_dof_fs_composite.h"
#include "vk_dof_vs_main.h"
#include "vk_mesh_fs_main.h"
#include "vk_mesh_vs_skinned.h"
#include "vk_mesh_vs_static.h"
#include "vk_post_fx_fs_invert.h"
#include "vk_post_fx_fs_noise.h"
#include "vk_post_fx_fs_reflex.h"
#include "vk_post_fx_vs_main.h"
#include "vk_present_fs_main.h"
#include "vk_present_vs_main.h"
#include "vk_shadow_fs_composite.h"
#include "vk_shadow_fs_volume.h"
#include "vk_shadow_vs_composite.h"
#include "vk_shadow_vs_volume.h"
#include "vk_ui_fs_main.h"
#include "vk_ui_vs_main.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace vk {

namespace {

struct PresentPush { float dstRect[4], srcSize[2], dstSize[2]; int32_t filterMode, backdropMode; float antiFlicker, ambientGain; };
struct AmbientPush { float direction[2], param0, param1; };
struct DrawUniforms {
    float mvp[16], lightNormal[16], lightColor[16];
    float fogParams[4], fogColor[4], matParams[4], texSize[4], blendParams[4], regionClamp[4];
    uint32_t flags, boneOffset, infOffset, vertOffset;
};
struct UiPush { float texSize[2], dstSize[2]; int32_t filterMode; uint32_t flags; float aref, fixAlpha, regionClamp[4]; };
struct ShadowVolumePush { float mvp[16], extrudeVec[4]; };
struct ShadowCompositePush { float shadowColor[4]; };
struct DofPush { float invRes[2], focusZ, farZ, maxRadius, strength, projA, projB; int32_t mode, pad0; };
struct PostPush { float color[4], params0[4], params1[4]; };

inline void decode_gs_clamp(uint64_t r, float rc[4], uint32_t& wms, uint32_t& wmt)
{
    wms = static_cast<uint32_t>(r & 3u);
    wmt = static_cast<uint32_t>((r >> 2) & 3u);
    rc[0] = static_cast<float>((r >> 4) & 0x3FFu);
    rc[1] = static_cast<float>((r >> 14) & 0x3FFu);
    rc[2] = static_cast<float>((r >> 24) & 0x3FFu);
    rc[3] = static_cast<float>((r >> 34) & 0x3FFu);
}

// Map GS ALPHA_1 (A, B, C, D, FIX) + PRIM.ABE:
// 0=opaque, 1=alpha, 2=add, 3=sub, 4=Cd*F+Cs (0x09), 5=noop, 6=(Cs-Cd)*F.
uint8_t decode_gs_blend(uint32_t prim, uint64_t alpha_reg, bool& use_fix, float& fix_alpha)
{
    use_fix = false;
    fix_alpha = 1.0f;
    if (((prim >> 6) & 1u) == 0) return 0;
    uint32_t a = static_cast<uint32_t>(alpha_reg & 3u), b = static_cast<uint32_t>((alpha_reg >> 2) & 3u);
    uint32_t c = static_cast<uint32_t>((alpha_reg >> 4) & 3u), d = static_cast<uint32_t>((alpha_reg >> 6) & 3u);
    uint32_t fix = static_cast<uint32_t>((alpha_reg >> 32) & 0xFFu);
    if (c == 2) { use_fix = true; fix_alpha = std::clamp(fix / 128.0f, 0.0f, 1.0f); }
    if (a == b) { if (d == 0) return 0; if (d == 1) return 5; }
    if (a == 0 && b == 2 && d == 1) return 2;
    if ((a == 2 && b == 0 && d == 1) || (a == 1 && b == 0 && d == 2)) return 3;
    if (a == 1 && b == 2 && d == 0) return 4;
    if (a == 0 && b == 1 && d == 2) return 6;
    if (a == 0 && b == 1 && d == 1 && use_fix && fix >= 0x80) return 0;
    return 1;
}

struct AlphaTestPlan { bool pass1_ate = false, pass1_zw = false, need_pass2 = false, skip_zero_alpha_p2 = false; };

AlphaTestPlan plan_gs_alpha_test(uint64_t test_reg, bool orig_zw, uint8_t blend, bool use_fix)
{
    bool ate = (test_reg & 1u) != 0;
    uint32_t atst = static_cast<uint32_t>((test_reg >> 1) & 7u), afail = static_cast<uint32_t>((test_reg >> 12) & 3u);
    if (!ate) return { false, orig_zw, false, false };
    if (afail == 1u || afail == 3u) { // FB_ONLY / RGB_ONLY: failing pixels write color, suppress Z
        if (atst == 0u) return { false, false, false, false };
        if (atst == 1u || !orig_zw) return { false, orig_zw, false, false };
        return { true, true, true, !use_fix && (blend == 1 || blend == 2 || blend == 3) };
    }
    return { true, orig_zw, false, false };
}

bool Modulates_Texture(const render::MaterialState& material)
{
    return (material.prim & 0x10u) && !material.fb_sample && ((material.tex0 >> 34) & 7u) == 1u;
}

uint32_t Fragment_Features(const render::MaterialState& material, bool alpha_test, bool use_fix, bool sharp_effect = false)
{
    const bool region = (material.clamp & 0xAu) != 0;
    const bool modulate = Modulates_Texture(material) && !region && !use_fix && (!alpha_test || ((material.test >> 1) & 7u) == 5);
    return (alpha_test ? 0u : 1u) | (modulate ? 2u : 0u) | (modulate && sharp_effect ? 4u : 0u);
}

bool Tests_Modulated_Alpha(const render::MaterialState& material)
{
    const uint32_t comparison = (material.test >> 1) & 7u;
    return (comparison == 5 || comparison == 6) && Modulates_Texture(material);
}

uint32_t Alpha_Threshold(const render::MaterialState& material)
{
    return ((material.test >> 4) & 0xFFu) + (((material.test >> 1) & 7u) == 6);
}

bool Always_Passes_Alpha_Test(const render::MaterialState& material, const CachedTexture& texture, uint8_t vertex_alpha)
{
    if (!Tests_Modulated_Alpha(material) || !vertex_alpha || !texture.MinAlpha || texture.MinAlpha != texture.MaxAlpha) {
        return false;
    }

    // Leave one alpha step on each input for filtering and interpolation.
    const uint32_t reference = Alpha_Threshold(material);
    const float alpha = (texture.MinAlpha - 1) * (vertex_alpha - 1) * material.transparency;
    return reference <= 255 && std::isfinite(alpha) && alpha >= reference * 128u;
}

// GS MODULATE divides by 128. Allow one step per input before rounding the result to a byte.
bool May_Pass_Alpha_Test(const render::MaterialState& material, const CachedTexture& texture, uint32_t vertex_alpha, float transparency)
{
    const uint32_t reference = Alpha_Threshold(material);
    const float alpha = (texture.MaxAlpha + 1u) * (vertex_alpha + 1u) * transparency;
    return !std::isfinite(alpha) || alpha + 64.0f >= reference * 128u;
}

bool May_Pass_Alpha_Test(const render::DynamicPrimCmd& draw, const render::UiVertex* vertices, const CachedTexture& texture)
{
    const auto& material = draw.mat;
    if (!Tests_Modulated_Alpha(material) || texture.MaxAlpha >= 128) {
        return true;
    }

    uint32_t alpha = vertices[draw.first_vert].rgba >> 24;
    for (uint32_t index = 1; index < draw.vert_count; ++index) {
        if ((vertices[draw.first_vert + index].rgba >> 24) != alpha) {
            return true;
        }
    }
    return May_Pass_Alpha_Test(material, texture, alpha, 1.0f);
}

VkPipelineColorBlendAttachmentState make_blend_state(uint8_t mode)
{
    constexpr VkColorComponentFlags kAll = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    switch (mode) {
    case 0: return { VK_FALSE, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, kAll };
    case 2: return { VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, kAll };
    case 3: return { VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_REVERSE_SUBTRACT, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, kAll };
    case 4: return { VK_TRUE, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, kAll };
    case 5: return { VK_TRUE, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, kAll };
    case 6: return { VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_OP_SUBTRACT, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, kAll };
    default: return { VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, kAll };
    }
}

MeshBounds Receiver_Bounds(const MeshBounds& local, const render::Mat4& world)
{
    constexpr float padding = 4.0f;
    MeshBounds box {};
    for (int axis = 0; axis < 3; ++axis) {
        box.Low[axis] = world[12 + axis] - padding;
        box.High[axis] = world[12 + axis] + padding;
        for (int column = 0; column < 3; ++column) {
            const float a = world[column * 4 + axis] * local.Low[column];
            const float b = world[column * 4 + axis] * local.High[column];
            box.Low[axis] += std::min(a, b);
            box.High[axis] += std::max(a, b);
        }
    }
    return box;
}

VkRect2D map_scissor(const render::ScissorRect& sc, int ps2_w, int ps2_h, uint32_t rt_w, uint32_t rt_h)
{
    float sx = static_cast<float>(rt_w) / std::max(1, ps2_w), sy = static_cast<float>(rt_h) / std::max(1, ps2_h);
    int32_t x0 = std::clamp(static_cast<int32_t>(std::floor(sc.x0 * sx)), 0, static_cast<int32_t>(rt_w));
    int32_t y0 = std::clamp(static_cast<int32_t>(std::floor(sc.y0 * sy)), 0, static_cast<int32_t>(rt_h));
    int32_t x1 = std::clamp(static_cast<int32_t>(std::ceil(sc.x1 * sx)), x0, static_cast<int32_t>(rt_w));
    int32_t y1 = std::clamp(static_cast<int32_t>(std::ceil(sc.y1 * sy)), y0, static_cast<int32_t>(rt_h));
    return { { x0, y0 }, { static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) } };
}

// A post-fx scissor: mapped when non-empty, else the whole target.
VkRect2D fx_scissor(const render::ScissorRect& sc, int ps2_w, int ps2_h, uint32_t rt_w, uint32_t rt_h)
{
    return (sc.x1 > sc.x0 && sc.y1 > sc.y0) ? map_scissor(sc, ps2_w, ps2_h, rt_w, rt_h) : VkRect2D { {}, { rt_w, rt_h } };
}

// GS alpha (0x80 = 1.0) of an RGBA, clamped to 0..1.
float gs_alpha(uint32_t rgba) { return std::clamp(((rgba >> 24) & 0xFFu) / 128.0f, 0.0f, 1.0f); }

void layout_stage_access(VkImageLayout l, VkPipelineStageFlags& stage, VkAccessFlags& access)
{
    switch (l) {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL: stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; access = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; access = VK_ACCESS_SHADER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:     stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:     stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:          stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; access = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; break;
    default:                                       stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; access = 0; break;
    }
}

uint64_t promote_unit_clamp(uint64_t clamp, bool unit_u, bool unit_v, const float uv_off[2])
{
    if ((clamp & 3ull) == 0 && unit_u && std::fabs(uv_off[0]) < 1e-5f) clamp |= 1ull;
    if (((clamp >> 2) & 3ull) == 0 && unit_v && std::fabs(uv_off[1]) < 1e-5f) clamp |= (1ull << 2);
    return clamp;
}

// Writes the four bindings of a mesh set 0 (UBO, bones, influences, vertices).
void write_mesh_set(VkDevice dev, VkDescriptorSet ds, const VkDescriptorBufferInfo bi[4])
{
    static constexpr VkDescriptorType kTypes[4] = { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER };
    VkWriteDescriptorSet w[4] {};
    for (uint32_t i = 0; i < 4; i++) w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, i, 0, 1, kTypes[i], nullptr, &bi[i], nullptr };
    vkUpdateDescriptorSets(dev, 4, w, 0, nullptr);
}

} // namespace

Renderer::~Renderer() { shutdown(); }

bool Renderer::init(SDL_Window* window, uint32_t window_w, uint32_t window_h)
{
    if (initialized_) return true;
    headless_ = (window == nullptr);
    host::RenderSettings s = host::settings::get();
    if (!ctx_.init(window) || (!headless_ && !swapchain_.init(ctx_, window_w, window_h, s.vsync))
        || !staging_.init(ctx_) || !assets_.init(ctx_, staging_)) {
        shutdown();
        return false;
    }

    if (headless_) {
        VkDevice dev = ctx_.device();
        VkCommandPoolCreateInfo pci { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, ctx_.graphics_family() };
        VkCommandBufferAllocateInfo cbai { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, VK_NULL_HANDLE, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
        VkFenceCreateInfo fci { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        if (vkCreateCommandPool(dev, &pci, nullptr, &off_cmd_pool_) != VK_SUCCESS
            || ((cbai.commandPool = off_cmd_pool_), vkAllocateCommandBuffers(dev, &cbai, &off_cmd_) != VK_SUCCESS)
            || vkCreateFence(dev, &fci, nullptr, &off_fence_) != VK_SUCCESS) {
            shutdown();
            return false;
        }
    }

    VkBufferCreateInfo bci { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = 64; bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci {}; aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateBuffer(ctx_.allocator(), &bci, &aci, &dummy_ssbo_.buffer, &dummy_ssbo_.alloc, nullptr) != VK_SUCCESS) {
        shutdown();
        return false;
    }
    dummy_ssbo_.size = 64;

    ubo_align_ = std::max<VkDeviceSize>(256, ctx_.properties().limits.minUniformBufferOffsetAlignment);
    ssbo_align_ = std::max<VkDeviceSize>(64, ctx_.properties().limits.minStorageBufferOffsetAlignment);

    if (!create_descriptor_layouts_and_pools() || !create_render_passes()
        || (!headless_ && !create_ambient_resources()) || !create_pipelines()) {
        shutdown();
        return false;
    }

    assets_.set_destroy_callbacks(
        [this](VkImageView v) { erase_tex_sets(v); },
        [this](VkBuffer b) { erase_skinned_sets(b); });

    stats_.gpu_name = ctx_.gpu_name();
    initialized_ = true;
    if (headless_) ps2_log("[vk] native Vulkan renderer ready (headless offscreen)");
    else ps2_log("[vk] native Vulkan renderer ready (%ux%u)", swapchain_.extent().width, swapchain_.extent().height);
    return true;
}

void Renderer::shutdown()
{
    if (!ctx_.valid()) return;
    VkDevice dev = ctx_.device();
    vkDeviceWaitIdle(dev);

    assets_.set_destroy_callbacks({}, {});
    destroy_scene_targets();
    destroy_target(rgba_up_rt_);
    destroy_target(map_color_1x_);
    destroy_target(heads_color_1x_);

    auto kill_fb = [&](VkFramebuffer& f) { if (f) { vkDestroyFramebuffer(dev, f, nullptr); f = VK_NULL_HANDLE; } };
    auto kill_pipe = [&](VkPipeline& p) { if (p) { vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; } };
    auto kill_rp = [&](VkRenderPass& r) { if (r) { vkDestroyRenderPass(dev, r, nullptr); r = VK_NULL_HANDLE; } };
    auto kill_pl = [&](VkPipelineLayout& l) { if (l) { vkDestroyPipelineLayout(dev, l, nullptr); l = VK_NULL_HANDLE; } };
    auto kill_dsl = [&](VkDescriptorSetLayout& d) { if (d) { vkDestroyDescriptorSetLayout(dev, d, nullptr); d = VK_NULL_HANDLE; } };

    for (VkFramebuffer* f : { &fb_amb_down_, &fb_amb_ping_, &fb_amb_curr_ }) kill_fb(*f);
    for (RenderTarget* t : { &amb_down_rt_, &amb_ping_rt_, &amb_prev_rt_, &amb_curr_rt_ }) destroy_target(*t);

    for (VkPipeline* p : { &pipe_dof_coc_, &pipe_dof_bokeh_, &pipe_dof_comp_,
            &pipe_post_reflex_[0], &pipe_post_reflex_[1], &pipe_post_reflex_[2],
            &pipe_post_noise_, &pipe_post_invert_, &pipe_amb_down_, &pipe_amb_blur_, &pipe_amb_temp_, &pipe_present_ })
        kill_pipe(*p);

    for (VkRenderPass* r : { &rp_scene_clear_, &rp_scene_load_, &rp_scene_single_, &rp_post_1x_, &rp_post_1x_blend_ }) kill_rp(*r);
    for (VkShaderModule& m : shaders_) if (m) { vkDestroyShaderModule(dev, m, nullptr); m = VK_NULL_HANDLE; }
    for (VkPipelineLayout* l : { &pl_mesh_, &pl_ui_, &pl_shadow_vol_, &pl_shadow_comp_, &pl_dof_, &pl_post_, &pl_ambient_, &pl_present_ }) kill_pl(*l);
    kill_dsl(set_layout_mesh_ubo_);
    for (auto& d : set_layout_tex_) kill_dsl(d);

    tex_desc_cache_.clear();
    for (auto& m : skinned_desc_cache_) m.clear();
    for (auto& s : static_mesh_sets_) s = VK_NULL_HANDLE;
    if (tex_desc_pool_) { vkDestroyDescriptorPool(dev, tex_desc_pool_, nullptr); tex_desc_pool_ = VK_NULL_HANDLE; }
    if (mesh_desc_pool_) { vkDestroyDescriptorPool(dev, mesh_desc_pool_, nullptr); mesh_desc_pool_ = VK_NULL_HANDLE; }
    for (auto& pool : frame_pools_) if (pool) { vkDestroyDescriptorPool(dev, pool, nullptr); pool = VK_NULL_HANDLE; }
    if (imgui_pool_) { vkDestroyDescriptorPool(dev, imgui_pool_, nullptr); imgui_pool_ = VK_NULL_HANDLE; }
    if (off_fence_) { vkDestroyFence(dev, off_fence_, nullptr); off_fence_ = VK_NULL_HANDLE; }
    if (off_cmd_pool_) { vkDestroyCommandPool(dev, off_cmd_pool_, nullptr); off_cmd_pool_ = VK_NULL_HANDLE; off_cmd_ = VK_NULL_HANDLE; }
    if (dummy_ssbo_.buffer) { vmaDestroyBuffer(ctx_.allocator(), dummy_ssbo_.buffer, dummy_ssbo_.alloc); dummy_ssbo_ = {}; }

    assets_.shutdown(); staging_.shutdown();
    if (!headless_) swapchain_.shutdown();
    ctx_.shutdown();
    initialized_ = headless_ = false;
}

bool Renderer::create_descriptor_layouts_and_pools()
{
    VkDevice dev = ctx_.device();
    VkDescriptorSetLayoutBinding mb[4] = {
        { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr },
        { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr },
        { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr },
    };
    VkDescriptorSetLayoutCreateInfo mci { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 4, mb };
    if (vkCreateDescriptorSetLayout(dev, &mci, nullptr, &set_layout_mesh_ubo_) != VK_SUCCESS) return false;

    for (uint32_t n = 1; n <= 3; n++) {
        VkDescriptorSetLayoutBinding tb[3] {};
        for (uint32_t i = 0; i < n; i++) tb[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo ci { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, n, tb };
        if (vkCreateDescriptorSetLayout(dev, &ci, nullptr, &set_layout_tex_[n - 1]) != VK_SUCCESS) return false;
    }

    VkDescriptorPoolSize fsizes[] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 4096 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 4096 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8192 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192 },
    };
    VkDescriptorPoolCreateInfo pci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 8192, 4, fsizes };
    for (auto& pool : frame_pools_) if (vkCreateDescriptorPool(dev, &pci, nullptr, &pool) != VK_SUCCESS) return false;

    VkDescriptorPoolSize tsz { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096 };
    VkDescriptorPoolCreateInfo tpci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 4096, 1, &tsz };
    if (vkCreateDescriptorPool(dev, &tpci, nullptr, &tex_desc_pool_) != VK_SUCCESS) return false;

    VkDescriptorPoolSize msizes[] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1024 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1024 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2048 },
    };
    VkDescriptorPoolCreateInfo mpci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 1024, 3, msizes };
    if (vkCreateDescriptorPool(dev, &mpci, nullptr, &mesh_desc_pool_) != VK_SUCCESS) return false;

    // Pre-allocate 1 persistent descriptor set per frame-in-flight for all static mesh draws.
    for (uint32_t fi = 0; fi < kMaxFramesInFlight; fi++) {
        VkDescriptorSetAllocateInfo ai { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, mesh_desc_pool_, 1, &set_layout_mesh_ubo_ };
        if (vkAllocateDescriptorSets(dev, &ai, &static_mesh_sets_[fi]) != VK_SUCCESS) return false;
        VkDescriptorBufferInfo bi[4] = {
            { staging_.ring_buffer(fi), 0, sizeof(DrawUniforms) },
            { staging_.ring_buffer(fi), 0, StagingRing::kTailGuard },
            { dummy_ssbo_.buffer, 0, 64 },
            { dummy_ssbo_.buffer, 0, 64 },
        };
        write_mesh_set(dev, static_mesh_sets_[fi], bi);
    }

    VkDescriptorPoolSize isz { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 128 };
    VkDescriptorPoolCreateInfo ipci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 128, 1, &isz };
    return vkCreateDescriptorPool(dev, &ipci, nullptr, &imgui_pool_) == VK_SUCCESS;
}

bool Renderer::create_render_passes()
{
    VkAttachmentDescription col { 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &ref, nullptr, nullptr, 0, nullptr };
    VkRenderPassCreateInfo ci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &col, 1, &sub, 0, nullptr };
    if (vkCreateRenderPass(ctx_.device(), &ci, nullptr, &rp_post_1x_) != VK_SUCCESS) return false;
    col.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    return vkCreateRenderPass(ctx_.device(), &ci, nullptr, &rp_post_1x_blend_) == VK_SUCCESS;
}

bool Renderer::create_target(RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt,
    VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
    VkImageCreateInfo ici { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = fmt; ici.extent = { w, h, 1 };
    ici.mipLevels = 1; ici.arrayLayers = 1; ici.samples = samples; ici.tiling = VK_IMAGE_TILING_OPTIMAL; ici.usage = usage;
    VmaAllocationCreateInfo aci {}; aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(ctx_.allocator(), &ici, &aci, &rt.image, &rt.alloc, nullptr) != VK_SUCCESS) return false;

    VkImageViewCreateInfo ivci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, rt.image, VK_IMAGE_VIEW_TYPE_2D, fmt, {}, { aspect, 0, 1, 0, 1 } };
    if (vkCreateImageView(ctx_.device(), &ivci, nullptr, &rt.view) != VK_SUCCESS) { destroy_target(rt); return false; }
    rt.format = fmt; rt.width = w; rt.height = h; rt.samples = samples;
    return true;
}

void Renderer::destroy_target(RenderTarget& rt)
{
    if (!ctx_.valid()) return;
    if (rt.view) { vkDestroyImageView(ctx_.device(), rt.view, nullptr); rt.view = VK_NULL_HANDLE; }
    if (rt.image) { vmaDestroyImage(ctx_.allocator(), rt.image, rt.alloc); rt.image = VK_NULL_HANDLE; rt.alloc = VK_NULL_HANDLE; }
    rt.width = rt.height = 0;
}

bool Renderer::create_fb(VkRenderPass rp, const VkImageView* views, uint32_t count, uint32_t w, uint32_t h, VkFramebuffer& out)
{
    VkFramebufferCreateInfo ci { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, rp, count, views, w, h, 1 };
    return vkCreateFramebuffer(ctx_.device(), &ci, nullptr, &out) == VK_SUCCESS;
}

bool Renderer::create_fs_pipeline(ShaderId vs, ShaderId fs, VkPipelineLayout layout, VkRenderPass rp,
    uint8_t blend_mode, VkSampleCountFlagBits samples, VkPipeline& out, const VkPipelineDepthStencilStateCreateInfo* ds)
{
    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[vs], "main", nullptr },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[fs], "main", nullptr },
    };
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
    VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
    VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, samples, VK_FALSE, 1.0f };
    VkPipelineColorBlendAttachmentState cba = make_blend_state(blend_mode);
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn };
    VkGraphicsPipelineCreateInfo pci { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, st, &vi, &ia, nullptr, &vp, &rs, &ms, ds, &cb, &dy, layout, rp, 0, VK_NULL_HANDLE, -1 };
    return vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pci, nullptr, &out) == VK_SUCCESS;
}

void Renderer::destroy_scene_targets()
{
    if (!ctx_.valid()) return;
    VkDevice dev = ctx_.device();
    for (auto& [k, p] : mesh_pipelines_) if (p) vkDestroyPipeline(dev, p, nullptr);
    mesh_pipelines_.clear();
    for (auto& [k, p] : ui_pipelines_) if (p) vkDestroyPipeline(dev, p, nullptr);
    ui_pipelines_.clear();
    for (VkPipeline* p : { &pipe_shadow_vol_, &pipe_shadow_comp_, &pipe_msaa_restore_ }) if (*p) { vkDestroyPipeline(dev, *p, nullptr); *p = VK_NULL_HANDLE; }
    for (VkFramebuffer* framebuffer : { &fb_scene_, &fb_scene_1x_, &fb_dof_copy_, &fb_dof_coc_, &fb_dof_bokeh_, &fb_map_, &fb_heads_ }) {
        if (*framebuffer) {
            vkDestroyFramebuffer(dev, *framebuffer, nullptr);
            *framebuffer = VK_NULL_HANDLE;
        }
    }
    for (RenderTarget* t : { &map_color_msaa_, &map_depth_, &map_depth_1x_, &heads_color_msaa_, &heads_depth_, &heads_depth_1x_ }) destroy_target(*t);
    if (scene_depth_only_view_) { vkDestroyImageView(dev, scene_depth_only_view_, nullptr); scene_depth_only_view_ = VK_NULL_HANDLE; }
    for (RenderTarget* t : { &scene_color_msaa_, &scene_color_1x_, &scene_color_copy_, &prev_scene_color_, &tick_scene_color_, &scene_depth_, &scene_depth_1x_, &dof_coc_rt_, &dof_bokeh_rt_ }) {
        if (t->view) erase_tex_sets(t->view);
        destroy_target(*t);
    }
    for (VkRenderPass* r : { &rp_scene_clear_, &rp_scene_load_, &rp_scene_single_ }) if (*r) { vkDestroyRenderPass(dev, *r, nullptr); *r = VK_NULL_HANDLE; }
    scene_w_ = scene_h_ = 0;
    prev_scene_valid_ = tick_scene_kept_ = false;
}

bool Renderer::ensure_scene_targets(uint32_t w, uint32_t h, VkSampleCountFlagBits samples)
{
    if (w == 0 || h == 0) return false;
    samples = std::min(samples, ctx_.max_msaa_samples());
    if (scene_w_ == w && scene_h_ == h && scene_samples_ == samples && fb_scene_) return true;

    VkDevice dev = ctx_.device();
    vkDeviceWaitIdle(dev);
    destroy_scene_targets();

    scene_w_ = w; scene_h_ = h; scene_samples_ = samples;
    bool msaa = (samples != VK_SAMPLE_COUNT_1_BIT);
    VkFormat ds_fmt = ctx_.depth_stencil_format();
    constexpr VkImageUsageFlags kColSamp = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

    if (!create_target(scene_color_1x_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_color_copy_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(prev_scene_color_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(tick_scene_color_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_depth_, w, h, ds_fmt, samples,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (msaa ? 0u : VK_IMAGE_USAGE_SAMPLED_BIT),
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) return false;

    if (msaa && (!create_target(scene_color_msaa_, w, h, VK_FORMAT_R8G8B8A8_UNORM, samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_depth_1x_, w, h, ds_fmt, VK_SAMPLE_COUNT_1_BIT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))) return false;

    VkImageViewCreateInfo dvci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,
        msaa ? scene_depth_1x_.image : scene_depth_.image, VK_IMAGE_VIEW_TYPE_2D, ds_fmt, {}, { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 } };
    if (vkCreateImageView(dev, &dvci, nullptr, &scene_depth_only_view_) != VK_SUCCESS) return false;

    uint32_t hw = std::max(1u, w / 2), hh = std::max(1u, h / 2);
    if (!create_target(dof_coc_rt_, hw, hh, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, kColSamp, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(dof_bokeh_rt_, hw, hh, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, kColSamp, VK_IMAGE_ASPECT_COLOR_BIT)) return false;

    VkResolveModeFlagBits stencil_resolve = VK_RESOLVE_MODE_NONE;
    if (msaa) {
        VkPhysicalDeviceDepthStencilResolveProperties resolve { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES };
        VkPhysicalDeviceProperties2 properties { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &resolve };
        vkGetPhysicalDeviceProperties2(ctx_.physical_device(), &properties);
        if (!resolve.independentResolveNone) {
            stencil_resolve = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        }
    }

    // Single-pass scenes only need the final color outside tile memory.
    auto make_scene_rp = [&](bool clear, VkAttachmentStoreOp store, VkRenderPass& out_rp) -> bool {
        VkAttachmentLoadOp lo = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        VkImageLayout c_init = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkImageLayout d_init = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        if (!msaa) {
            VkAttachmentDescription atts[2] = {
                { 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, lo, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, c_init, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
                { 0, ds_fmt, VK_SAMPLE_COUNT_1_BIT, lo, store, lo, store, d_init, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL },
            };
            VkAttachmentReference cref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dref { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
            VkSubpassDescription sub { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &cref, nullptr, &dref, 0, nullptr };
            VkRenderPassCreateInfo ci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 2, atts, 1, &sub, 0, nullptr };
            return vkCreateRenderPass(dev, &ci, nullptr, &out_rp) == VK_SUCCESS;
        }
        VkAttachmentDescription2 atts[4] = {
            { VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, VK_FORMAT_R8G8B8A8_UNORM, samples, lo, store, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, c_init, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, ds_fmt, samples, lo, store, lo, store, d_init, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL },
            { VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, nullptr, 0, ds_fmt, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, store, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL },
        };
        VkAttachmentReference2 cref { VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT };
        VkAttachmentReference2 dref { VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT };
        VkAttachmentReference2 rref { VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT };
        VkAttachmentReference2 drref { VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, nullptr, 3, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT };
        VkSubpassDescriptionDepthStencilResolve ds_res { VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE, nullptr, VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, stencil_resolve, &drref };
        VkSubpassDescription2 sub { VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2, &ds_res, 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, nullptr, 1, &cref, &rref, &dref, 0, nullptr };
        VkRenderPassCreateInfo2 ci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2, nullptr, 0, 4, atts, 1, &sub, 0, nullptr, 0, nullptr };
        return vkCreateRenderPass2(dev, &ci, nullptr, &out_rp) == VK_SUCCESS;
    };
    if (!make_scene_rp(true, VK_ATTACHMENT_STORE_OP_STORE, rp_scene_clear_)
        || !make_scene_rp(false, VK_ATTACHMENT_STORE_OP_STORE, rp_scene_load_)
        || !make_scene_rp(true, VK_ATTACHMENT_STORE_OP_DONT_CARE, rp_scene_single_)) {
        return false;
    }

    VkImageView scene_views[4] = { msaa ? scene_color_msaa_.view : scene_color_1x_.view, scene_depth_.view, scene_color_1x_.view, scene_depth_1x_.view };
    if (!create_fb(rp_scene_clear_, scene_views, msaa ? 4u : 2u, w, h, fb_scene_)
        || !create_fb(rp_post_1x_, &scene_color_1x_.view, 1, w, h, fb_scene_1x_)
        || !create_fb(rp_post_1x_, &scene_color_copy_.view, 1, w, h, fb_dof_copy_)
        || !create_fb(rp_post_1x_, &dof_coc_rt_.view, 1, hw, hh, fb_dof_coc_)
        || !create_fb(rp_post_1x_, &dof_bokeh_rt_.view, 1, hw, hh, fb_dof_bokeh_)) return false;

    // The map picture's targets: as the scene's (the same render passes, so the same pipelines), at
    // the picture's size; its resolved colour image is made once.
    {
        constexpr uint32_t m = kMapSize;
        bool first = !map_color_1x_.image;
        if (first && !create_target(map_color_1x_, m, m, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
        if (!create_target(map_depth_, m, m, ds_fmt, samples, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) return false;
        if (msaa && (!create_target(map_color_msaa_, m, m, VK_FORMAT_R8G8B8A8_UNORM, samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
            || !create_target(map_depth_1x_, m, m, ds_fmt, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))) return false;
        VkImageView map_views[4] = { msaa ? map_color_msaa_.view : map_color_1x_.view, map_depth_.view, map_color_1x_.view, map_depth_1x_.view };
        if (!create_fb(rp_scene_single_, map_views, msaa ? 4u : 2u, m, m, fb_map_)) return false;
        if (first) {
            ctx_.submit_immediate([&](VkCommandBuffer c) {
                VkClearColorValue none {{ 0, 0, 0, 0 }};
                VkImageSubresourceRange rng { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                transition_color(c, map_color_1x_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                vkCmdClearColorImage(c, map_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &none, 1, &rng);
                transition_color(c, map_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            });
        }
    }

    // The portraits' targets (the party's heads): as the map's, kHeadSlots squares side by side.
    {
        constexpr uint32_t hw = kHeadSize * kHeadSlots, hh = kHeadSize;
        bool first = !heads_color_1x_.image;
        if (first && !create_target(heads_color_1x_, hw, hh, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
        if (!create_target(heads_depth_, hw, hh, ds_fmt, samples, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) return false;
        if (msaa && (!create_target(heads_color_msaa_, hw, hh, VK_FORMAT_R8G8B8A8_UNORM, samples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
            || !create_target(heads_depth_1x_, hw, hh, ds_fmt, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))) return false;
        VkImageView head_views[4] = { msaa ? heads_color_msaa_.view : heads_color_1x_.view, heads_depth_.view, heads_color_1x_.view, heads_depth_1x_.view };
        if (!create_fb(rp_scene_clear_, head_views, msaa ? 4u : 2u, hw, hh, fb_heads_)) return false;
        heads_kept_ = false; // (new targets: the next pass clears them all)
        if (first) {
            ctx_.submit_immediate([&](VkCommandBuffer c) {
                VkClearColorValue none {{ 0, 0, 0, 0 }};
                VkImageSubresourceRange rng { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                transition_color(c, heads_color_1x_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                vkCmdClearColorImage(c, heads_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &none, 1, &rng);
                transition_color(c, heads_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            });
        }
    }

    // Shadow volume pipeline (Carmack's Reverse with Reverse-Z: LESS means behind scene surface)
    {
        VkPipelineShaderStageCreateInfo st[2] = {
            { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[SH_SHADOW_VOL_VS], "main", nullptr },
            { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[SH_SHADOW_VOL_FS], "main", nullptr },
        };
        VkVertexInputBindingDescription bind { 0, sizeof(ShadowVolumeVertex), VK_VERTEX_INPUT_RATE_VERTEX };
        VkVertexInputAttributeDescription attrs[2] = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32_SFLOAT, 12 } };
        VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &bind, 2, attrs };
        VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
        VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
        VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.depthClampEnable = ctx_.enabled_features().depthClamp; rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, samples, VK_FALSE, 1.0f };
        VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        ds.depthTestEnable = VK_TRUE; ds.depthCompareOp = VK_COMPARE_OP_LESS; ds.stencilTestEnable = VK_TRUE;
        ds.front = { VK_STENCIL_OP_KEEP, VK_STENCIL_OP_DECREMENT_AND_WRAP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, 0xFF, 0xFF, 0 };
        ds.back  = { VK_STENCIL_OP_KEEP, VK_STENCIL_OP_INCREMENT_AND_WRAP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, 0xFF, 0xFF, 0 };
        VkPipelineColorBlendAttachmentState cba {};
        VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
        VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn };
        VkGraphicsPipelineCreateInfo pci { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, st, &vi, &ia, nullptr, &vp, &rs, &ms, &ds, &cb, &dy, pl_shadow_vol_, rp_scene_load_, 0, VK_NULL_HANDLE, -1 };
        if (vkCreateGraphicsPipelines(dev, ctx_.pipeline_cache(), 1, &pci, nullptr, &pipe_shadow_vol_) != VK_SUCCESS) return false;
    }

    VkPipelineDepthStencilStateCreateInfo comp_ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    comp_ds.stencilTestEnable = VK_TRUE;
    comp_ds.front = comp_ds.back = { VK_STENCIL_OP_ZERO, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_ZERO, VK_COMPARE_OP_NOT_EQUAL, 0xFF, 0xFF, 0 };
    if (!create_fs_pipeline(SH_SHADOW_COMP_VS, SH_SHADOW_COMP_FS, pl_shadow_comp_, rp_scene_load_, 1, samples, pipe_shadow_comp_, &comp_ds)) return false;

    if (msaa) {
        VkPipelineDepthStencilStateCreateInfo no_ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        if (!create_fs_pipeline(SH_POST_VS, SH_POST_REFLEX, pl_post_, rp_scene_load_, 0, samples, pipe_msaa_restore_, &no_ds)) return false;
    }

    ctx_.submit_immediate([&](VkCommandBuffer c) {
        VkClearColorValue black {{ 0, 0, 0, 1 }};
        VkImageSubresourceRange rng { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        for (VkImage img : { scene_color_copy_.image, prev_scene_color_.image, tick_scene_color_.image }) {
            transition_color(c, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            vkCmdClearColorImage(c, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
            transition_color(c, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    });
    prewarm_pipelines();
    return true;
}

std::string Renderer::pipeline_keys_path() const
{
    std::filesystem::path p = std::filesystem::u8path(ctx_.pipeline_cache_path());
    return (p.parent_path() / "vk_pipeline_keys.txt").u8string();
}

void Renderer::load_pipeline_keys()
{
    known_keys_loaded_ = true;
    std::ifstream f(std::filesystem::u8path(pipeline_keys_path()));
    char kind;
    uint32_t key;
    while (f >> kind >> key) {
        if ((kind == 'm' && key < 512u) || (kind == 'u' && key < 1024u)) {
            (kind == 'm' ? known_mesh_keys_ : known_ui_keys_).insert(key);
        }
    }
}

void Renderer::save_pipeline_keys()
{
    if (!known_keys_dirty_) return;
    known_keys_dirty_ = false;
    std::filesystem::path path = std::filesystem::u8path(pipeline_keys_path()), tmp = path;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        for (uint32_t k : known_mesh_keys_) f << "m " << k << "\n";
        for (uint32_t k : known_ui_keys_) f << "u " << k << "\n";
        if (!f) return;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
    }
}

// The pipelines earlier runs used, made now (from the pipeline cache: fast once it has them).
void Renderer::prewarm_pipelines()
{
    if (!known_keys_loaded_) load_pipeline_keys();
    auto t0 = std::chrono::steady_clock::now();
    std::set<uint32_t> mesh = known_mesh_keys_, ui = known_ui_keys_;
    for (uint32_t key : mesh) {
        get_mesh_pipeline(static_cast<uint8_t>(key & 15), (key & 16) != 0, (key & 32) != 0, (key & 64) != 0, key >> 7);
    }
    for (uint32_t key : ui) {
        get_ui_pipeline(static_cast<uint8_t>(key & 15), (key & 16) != 0, (key & 32) != 0, (key & 64) != 0, key >> 7);
    }
    if (!mesh.empty() || !ui.empty()) {
        ps2_log("[vk] %zu pipelines made ahead (%.1f ms)", mesh.size() + ui.size(),
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
}

bool Renderer::create_ambient_resources()
{
    constexpr VkImageUsageFlags u = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    for (RenderTarget* t : { &amb_down_rt_, &amb_ping_rt_, &amb_prev_rt_, &amb_curr_rt_ }) {
        if (!create_target(*t, kAmbW, kAmbH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, u, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
    }
    if (!create_fb(rp_post_1x_, &amb_down_rt_.view, 1, kAmbW, kAmbH, fb_amb_down_)
        || !create_fb(rp_post_1x_, &amb_ping_rt_.view, 1, kAmbW, kAmbH, fb_amb_ping_)
        || !create_fb(rp_post_1x_, &amb_curr_rt_.view, 1, kAmbW, kAmbH, fb_amb_curr_)) return false;

    ctx_.submit_immediate([&](VkCommandBuffer cmd) {
        VkClearColorValue black {{ 0, 0, 0, 1 }};
        VkImageSubresourceRange rng { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        for (VkImage img : { amb_down_rt_.image, amb_ping_rt_.image, amb_prev_rt_.image, amb_curr_rt_.image }) {
            transition_color(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
            transition_color(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    });
    amb_initialized_ = false;
    return true;
}

bool Renderer::create_pipelines()
{
    struct Blob { ShaderId id; const unsigned char* data; size_t size; };
    const Blob blobs[] = {
        { SH_PRESENT_VS, kVk_present_vs_main, sizeof(kVk_present_vs_main) },
        { SH_PRESENT_FS, kVk_present_fs_main, sizeof(kVk_present_fs_main) },
        { SH_AMB_VS, kVk_ambient_vs_main, sizeof(kVk_ambient_vs_main) },
        { SH_AMB_DOWN, kVk_ambient_fs_downsample, sizeof(kVk_ambient_fs_downsample) },
        { SH_AMB_BLUR, kVk_ambient_fs_blur, sizeof(kVk_ambient_fs_blur) },
        { SH_AMB_TEMP, kVk_ambient_fs_temporal, sizeof(kVk_ambient_fs_temporal) },
        { SH_MESH_STATIC_VS, kVk_mesh_vs_static, sizeof(kVk_mesh_vs_static) },
        { SH_MESH_SKINNED_VS, kVk_mesh_vs_skinned, sizeof(kVk_mesh_vs_skinned) },
        { SH_MESH_FS, kVk_mesh_fs_main, sizeof(kVk_mesh_fs_main) },
        { SH_UI_VS, kVk_ui_vs_main, sizeof(kVk_ui_vs_main) },
        { SH_UI_FS, kVk_ui_fs_main, sizeof(kVk_ui_fs_main) },
        { SH_SHADOW_VOL_VS, kVk_shadow_vs_volume, sizeof(kVk_shadow_vs_volume) },
        { SH_SHADOW_VOL_FS, kVk_shadow_fs_volume, sizeof(kVk_shadow_fs_volume) },
        { SH_SHADOW_COMP_VS, kVk_shadow_vs_composite, sizeof(kVk_shadow_vs_composite) },
        { SH_SHADOW_COMP_FS, kVk_shadow_fs_composite, sizeof(kVk_shadow_fs_composite) },
        { SH_DOF_VS, kVk_dof_vs_main, sizeof(kVk_dof_vs_main) },
        { SH_DOF_COC, kVk_dof_fs_coc_down, sizeof(kVk_dof_fs_coc_down) },
        { SH_DOF_BOKEH, kVk_dof_fs_bokeh, sizeof(kVk_dof_fs_bokeh) },
        { SH_DOF_COMP, kVk_dof_fs_composite, sizeof(kVk_dof_fs_composite) },
        { SH_POST_VS, kVk_post_fx_vs_main, sizeof(kVk_post_fx_vs_main) },
        { SH_POST_REFLEX, kVk_post_fx_fs_reflex, sizeof(kVk_post_fx_fs_reflex) },
        { SH_POST_NOISE, kVk_post_fx_fs_noise, sizeof(kVk_post_fx_fs_noise) },
        { SH_POST_INVERT, kVk_post_fx_fs_invert, sizeof(kVk_post_fx_fs_invert) },
    };
    for (const auto& b : blobs) {
        shaders_[b.id] = ctx_.create_shader_module(b.data, b.size);
        if (!shaders_[b.id]) { ps2_log("[vk] failed to create Slang shader module %u", b.id); return false; }
    }

    auto make_pl = [&](const VkDescriptorSetLayout* sets, uint32_t cnt, uint32_t pc_sz, VkShaderStageFlags stages, VkPipelineLayout& out) {
        VkPushConstantRange pcr { stages, 0, pc_sz };
        VkPipelineLayoutCreateInfo ci { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, cnt, sets, pc_sz ? 1u : 0u, pc_sz ? &pcr : nullptr };
        return vkCreatePipelineLayout(ctx_.device(), &ci, nullptr, &out) == VK_SUCCESS;
    };
    VkDescriptorSetLayout mesh_sets[2] = { set_layout_mesh_ubo_, set_layout_tex_[0] };
    if (!make_pl(mesh_sets, 2, 0, 0, pl_mesh_)
        || !make_pl(&set_layout_tex_[0], 1, sizeof(UiPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_ui_)
        || !make_pl(nullptr, 0, sizeof(ShadowVolumePush), VK_SHADER_STAGE_VERTEX_BIT, pl_shadow_vol_)
        || !make_pl(nullptr, 0, sizeof(ShadowCompositePush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_shadow_comp_)
        || !make_pl(&set_layout_tex_[2], 1, sizeof(DofPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_dof_)
        || !make_pl(&set_layout_tex_[0], 1, sizeof(PostPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_post_)
        || !make_pl(&set_layout_tex_[1], 1, sizeof(AmbientPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_ambient_)
        || !make_pl(&set_layout_tex_[1], 1, sizeof(PresentPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_present_)) return false;

    if (!headless_) {
        if (!create_fs_pipeline(SH_PRESENT_VS, SH_PRESENT_FS, pl_present_, swapchain_.render_pass(), 0, VK_SAMPLE_COUNT_1_BIT, pipe_present_)
            || !create_fs_pipeline(SH_AMB_VS, SH_AMB_DOWN, pl_ambient_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_amb_down_)
            || !create_fs_pipeline(SH_AMB_VS, SH_AMB_BLUR, pl_ambient_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_amb_blur_)
            || !create_fs_pipeline(SH_AMB_VS, SH_AMB_TEMP, pl_ambient_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_amb_temp_))
            return false;
    }
    return create_fs_pipeline(SH_DOF_VS, SH_DOF_COC, pl_dof_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_dof_coc_)
        && create_fs_pipeline(SH_DOF_VS, SH_DOF_BOKEH, pl_dof_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_dof_bokeh_)
        && create_fs_pipeline(SH_DOF_VS, SH_DOF_COMP, pl_dof_, rp_post_1x_, 0, VK_SAMPLE_COUNT_1_BIT, pipe_dof_comp_)
        && create_fs_pipeline(SH_POST_VS, SH_POST_REFLEX, pl_post_, rp_post_1x_blend_, 1, VK_SAMPLE_COUNT_1_BIT, pipe_post_reflex_[0])
        && create_fs_pipeline(SH_POST_VS, SH_POST_REFLEX, pl_post_, rp_post_1x_blend_, 2, VK_SAMPLE_COUNT_1_BIT, pipe_post_reflex_[1])
        && create_fs_pipeline(SH_POST_VS, SH_POST_REFLEX, pl_post_, rp_post_1x_blend_, 3, VK_SAMPLE_COUNT_1_BIT, pipe_post_reflex_[2])
        && create_fs_pipeline(SH_POST_VS, SH_POST_NOISE, pl_post_, rp_post_1x_blend_, 1, VK_SAMPLE_COUNT_1_BIT, pipe_post_noise_)
        && create_fs_pipeline(SH_POST_VS, SH_POST_INVERT, pl_post_, rp_post_1x_blend_, 1, VK_SAMPLE_COUNT_1_BIT, pipe_post_invert_);
}

VkPipeline Renderer::get_mesh_pipeline(uint8_t blend_mode, bool depth_test, bool depth_write, bool is_skinned, uint32_t features)
{
    uint32_t key = blend_mode | (depth_test ? 16u : 0u) | (depth_write ? 32u : 0u) | (is_skinned ? 64u : 0u) | (features << 7);
    if (auto it = mesh_pipelines_.find(key); it != mesh_pipelines_.end()) return it->second;

    const VkSpecializationMapEntry entry { 0, 0, sizeof(features) };
    const VkSpecializationInfo specialization { 1, &entry, sizeof(features), &features };

    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[is_skinned ? SH_MESH_SKINNED_VS : SH_MESH_STATIC_VS], "main", nullptr },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[SH_MESH_FS], "main", &specialization },
    };
    VkVertexInputBindingDescription bind { 0, sizeof(render::StaticVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription attrs[4] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24 },  { 3, 0, VK_FORMAT_R32G32_SFLOAT, 28 },
    };
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0,
        is_skinned ? 0u : 1u, is_skinned ? nullptr : &bind, is_skinned ? 0u : 4u, is_skinned ? nullptr : attrs };
    VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
    VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
    VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, scene_samples_, VK_FALSE, 1.0f };
    VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = depth_test ? VK_TRUE : VK_FALSE; ds.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE; ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState cba = make_blend_state(blend_mode);
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn };
    VkGraphicsPipelineCreateInfo pci { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, st, &vi, &ia, nullptr, &vp, &rs, &ms, &ds, &cb, &dy, pl_mesh_, rp_scene_load_, 0, VK_NULL_HANDLE, -1 };

    VkPipeline pipe = VK_NULL_HANDLE;
    vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pci, nullptr, &pipe);
    if (pipe && blend_mode < 16 && known_mesh_keys_.insert(key).second) known_keys_dirty_ = true;
    return mesh_pipelines_[key] = pipe;
}

VkPipeline Renderer::get_ui_pipeline(uint8_t blend_mode, bool is_lines, bool depth_test, bool depth_write, uint32_t features)
{
    uint32_t key = blend_mode | (is_lines ? 16u : 0u) | (depth_test ? 32u : 0u) | (depth_write ? 64u : 0u) | (features << 7);
    if (auto it = ui_pipelines_.find(key); it != ui_pipelines_.end()) return it->second;

    const VkSpecializationMapEntry entry { 0, 0, sizeof(features) };
    const VkSpecializationInfo specialization { 1, &entry, sizeof(features), &features };

    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[SH_UI_VS], "main", nullptr },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[SH_UI_FS], "main", &specialization },
    };
    VkVertexInputBindingDescription bind { 0, sizeof(render::UiVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription attrs[4] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 12 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20 },  { 3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 },
    };
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &bind, 4, attrs };
    VkPipelineInputAssemblyStateCreateInfo ia { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0,
        is_lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
    VkPipelineViewportStateCreateInfo vp { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
    VkPipelineRasterizationStateCreateInfo rs { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, scene_samples_, VK_FALSE, 1.0f };
    VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = depth_test ? VK_TRUE : VK_FALSE; ds.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE; ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState cba = make_blend_state(blend_mode);
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dyn };
    VkGraphicsPipelineCreateInfo pci { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, st, &vi, &ia, nullptr, &vp, &rs, &ms, &ds, &cb, &dy, pl_ui_, rp_scene_load_, 0, VK_NULL_HANDLE, -1 };

    VkPipeline pipe = VK_NULL_HANDLE;
    vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pci, nullptr, &pipe);
    if (pipe && blend_mode < 16 && known_ui_keys_.insert(key).second) known_keys_dirty_ = true;
    return ui_pipelines_[key] = pipe;
}

void Renderer::transition_image(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
    VkImageLayout old_l, VkImageLayout new_l,
    VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s, VkAccessFlags src_a, VkAccessFlags dst_a)
{
    VkImageMemoryBarrier b { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, src_a, dst_a, old_l, new_l,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img, { aspect, 0, 1, 0, 1 } };
    vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void Renderer::transition_color(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l)
{
    VkPipelineStageFlags ss, ds; VkAccessFlags sa, da;
    layout_stage_access(old_l, ss, sa);
    layout_stage_access(new_l, ds, da);
    if (new_l == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) { ds = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT; da = 0; }
    transition_image(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, old_l, new_l, ss, ds, sa, da);
}

void Renderer::copy_scene_to(VkCommandBuffer cmd, VkImage dst)
{
    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    transition_color(cmd, dst, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy cp { { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { scene_w_, scene_h_, 1 } };
    vkCmdCopyImage(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    transition_color(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
}

VkDescriptorSet Renderer::alloc_frame_set(uint32_t fi, VkDescriptorSetLayout layout)
{
    VkDescriptorSetAllocateInfo ai { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, frame_pools_[fi], 1, &layout };
    VkDescriptorSet ds = VK_NULL_HANDLE;
    vkAllocateDescriptorSets(ctx_.device(), &ai, &ds);
    return ds;
}

VkDescriptorSet Renderer::get_tex_set(uint32_t fi, VkImageView view, VkSampler samp)
{
    TexDescKey key { view, samp };
    if (auto it = tex_desc_cache_.find(key); it != tex_desc_cache_.end()) return it->second;

    VkDescriptorSet ds = VK_NULL_HANDLE;
    if (tex_desc_cache_.size() < 4000) { // (the pool exists: init fails without it)
        VkDescriptorSetAllocateInfo ai { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, tex_desc_pool_, 1, &set_layout_tex_[0] };
        if (vkAllocateDescriptorSets(ctx_.device(), &ai, &ds) == VK_SUCCESS) tex_desc_cache_.emplace(key, ds);
    }
    if (!ds) ds = alloc_frame_set(fi, set_layout_tex_[0]);
    VkDescriptorImageInfo ii { samp, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii, nullptr, nullptr };
    vkUpdateDescriptorSets(ctx_.device(), 1, &w, 0, nullptr);
    return ds;
}

VkDescriptorSet Renderer::get_skinned_set(uint32_t fi, const CachedSkinnedMesh* cm)
{
    SkinnedDescKey key { cm->inf_ssbo.buffer, cm->vert_ssbo.buffer };
    auto& cache = skinned_desc_cache_[fi];
    if (auto it = cache.find(key); it != cache.end()) return it->second;

    VkDescriptorSet ds = VK_NULL_HANDLE;
    if (cache.size() < 480) { // (the pool exists: init fails without it)
        VkDescriptorSetAllocateInfo ai { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, mesh_desc_pool_, 1, &set_layout_mesh_ubo_ };
        if (vkAllocateDescriptorSets(ctx_.device(), &ai, &ds) == VK_SUCCESS) cache.emplace(key, ds);
    }
    if (!ds) ds = alloc_frame_set(fi, set_layout_mesh_ubo_);
    VkDescriptorBufferInfo bi[4] = {
        { staging_.ring_buffer(fi), 0, sizeof(DrawUniforms) },
        { staging_.ring_buffer(fi), 0, StagingRing::kTailGuard },
        { cm->inf_ssbo.buffer, 0, cm->inf_ssbo.size },
        { cm->vert_ssbo.buffer, 0, cm->vert_ssbo.size },
    };
    write_mesh_set(ctx_.device(), ds, bi);
    return ds;
}

void Renderer::erase_tex_sets(VkImageView view)
{
    if (!tex_desc_pool_ || !view || tex_desc_cache_.empty()) return;
    VkDevice dev = ctx_.device();
    for (auto it = tex_desc_cache_.begin(); it != tex_desc_cache_.end();) {
        if (it->first.view == view) {
            vkFreeDescriptorSets(dev, tex_desc_pool_, 1, &it->second);
            it = tex_desc_cache_.erase(it);
        } else {
            ++it;
        }
    }
}

void Renderer::erase_skinned_sets(VkBuffer buf)
{
    if (!mesh_desc_pool_ || !buf) return;
    VkDevice dev = ctx_.device();
    for (auto& cache : skinned_desc_cache_) {
        for (auto it = cache.begin(); it != cache.end();) {
            if (it->first.inf == buf || it->first.vert == buf) {
                vkFreeDescriptorSets(dev, mesh_desc_pool_, 1, &it->second);
                it = cache.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void Renderer::bind_textures(VkCommandBuffer cmd, uint32_t fi, VkPipelineLayout pl, VkDescriptorSetLayout layout,
    uint32_t set_idx, const VkDescriptorImageInfo* infos, uint32_t count)
{
    if (count == 1 && layout == set_layout_tex_[0] && infos[0].imageLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        VkDescriptorSet ds = get_tex_set(fi, infos[0].imageView, infos[0].sampler);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, set_idx, 1, &ds, 0, nullptr);
        return;
    }
    VkDescriptorSet ds = alloc_frame_set(fi, layout);
    VkWriteDescriptorSet w[3] {};
    for (uint32_t i = 0; i < count; i++) {
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, i, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &infos[i], nullptr, nullptr };
    }
    vkUpdateDescriptorSets(ctx_.device(), count, w, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, set_idx, 1, &ds, 0, nullptr);
}

void Renderer::draw_fullscreen(VkCommandBuffer cmd, VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h,
    VkPipeline pipe, VkPipelineLayout pl, const void* pc, uint32_t pc_sz, const VkRect2D* scissor)
{
    VkRect2D sc = scissor ? *scissor : VkRect2D { {}, { w, h } };
    VkViewport vp { 0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1 };
    VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rp, fb, sc, 0, nullptr };
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    if (pc && pc_sz) vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, pc_sz, pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);
}

void Renderer::picture_rect(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect, float target_aspect, float out_rect[4]) const
{
    if (!swap_w || !swap_h) { out_rect[0] = out_rect[1] = 0; out_rect[2] = out_rect[3] = 1; return; }
    host::RenderSettings s = host::settings::get();
    float win_a = static_cast<float>(swap_w) / swap_h, want_a = win_a;
    if (fixed_aspect) want_a = (target_aspect > 0.01f) ? target_aspect : (4.0f / 3.0f);
    else if (s.aspect_mode == host::AspectMode::Ratio16x9) want_a = 16.0f / 9.0f;
    else if (s.aspect_mode == host::AspectMode::Ratio4x3) want_a = 4.0f / 3.0f;

    if (std::fabs(win_a - want_a) < 0.005f) { out_rect[0] = out_rect[1] = 0; out_rect[2] = out_rect[3] = 1; return; }
    if (win_a > want_a) { float w = want_a / win_a; out_rect[0] = 0.5f * (1 - w); out_rect[1] = 0; out_rect[2] = w; out_rect[3] = 1; }
    else { float h = win_a / want_a; out_rect[0] = 0; out_rect[1] = 0.5f * (1 - h); out_rect[2] = 1; out_rect[3] = h; }
}

void Renderer::compute_render_resolution(uint32_t swap_w, uint32_t swap_h, bool fixed_aspect,
    const host::RenderSettings& s, uint32_t& out_w, uint32_t& out_h) const
{
    float rect[4];
    picture_rect(swap_w, swap_h, fixed_aspect, 4.0f / 3.0f, rect);
    uint32_t pw = std::max(1u, static_cast<uint32_t>(std::round(swap_w * rect[2])));
    uint32_t ph = std::max(1u, static_cast<uint32_t>(std::round(swap_h * rect[3])));
    if (s.resolution_mode == host::ResolutionMode::MatchWindow) { out_w = pw; out_h = ph; }
    else if (s.resolution_mode == host::ResolutionMode::ScalePercent) {
        float sc = s.resolution_percent / 100.0f;
        out_w = static_cast<uint32_t>(std::round(pw * sc)); out_h = static_cast<uint32_t>(std::round(ph * sc));
    } else {
        out_h = 448u * static_cast<uint32_t>(std::clamp(s.ps2_scale, 1, 8));
        out_w = static_cast<uint32_t>(std::round(out_h * (static_cast<float>(pw) / ph)));
    }
    uint32_t max_dim = std::min(ctx_.properties().limits.maxImageDimension2D, 7680u);
    out_w = std::clamp(out_w, 64u, max_dim); out_h = std::clamp(out_h, 64u, max_dim);
}

void Renderer::run_ambient_pass(VkCommandBuffer cmd, uint32_t fi, VkImageView src_view, const host::RenderSettings& s)
{
    VkSampler samp = assets_.linear_clamp_sampler();
    auto step = [&](RenderTarget& dst, VkFramebuffer fb, VkPipeline pipe, VkImageView v0, VkImageView v1, AmbientPush pc) {
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkDescriptorImageInfo ii[2] = { { samp, v0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, { samp, v1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
        bind_textures(cmd, fi, pl_ambient_, set_layout_tex_[1], 0, ii, 2);
        draw_fullscreen(cmd, rp_post_1x_, fb, kAmbW, kAmbH, pipe, pl_ambient_, &pc, sizeof(pc));
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    };

    step(amb_down_rt_, fb_amb_down_, pipe_amb_down_, src_view, amb_prev_rt_.view, { { 1.0f / kAmbW, 1.0f / kAmbH }, 0.0f, 1.25f });
    for (int i = 0; i < 2; i++) {
        float rad = s.ambient_blur * (i == 0 ? 1.2f : 2.0f);
        step(amb_ping_rt_, fb_amb_ping_, pipe_amb_blur_, amb_down_rt_.view, amb_prev_rt_.view, { { 1.0f / kAmbW, 0.0f }, rad, 0.0f });
        step(amb_down_rt_, fb_amb_down_, pipe_amb_blur_, amb_ping_rt_.view, amb_prev_rt_.view, { { 0.0f, 1.0f / kAmbH }, rad, 0.0f });
    }

    float ta = amb_initialized_ ? PC_DampFactor(0.08f, ps2::timestep_dynamic_enabled() ? PC_Dt60() : 1.0f) : 1.0f;
    amb_initialized_ = true;
    transition_color(cmd, amb_curr_rt_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkDescriptorImageInfo ti[2] = { { samp, amb_down_rt_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, { samp, amb_prev_rt_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
    bind_textures(cmd, fi, pl_ambient_, set_layout_tex_[1], 0, ti, 2);
    AmbientPush tpc { { 0, 0 }, ta, 0 };
    draw_fullscreen(cmd, rp_post_1x_, fb_amb_curr_, kAmbW, kAmbH, pipe_amb_temp_, pl_ambient_, &tpc, sizeof(tpc));

    transition_color(cmd, amb_curr_rt_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    transition_color(cmd, amb_prev_rt_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy cp { { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { kAmbW, kAmbH, 1 } };
    vkCmdCopyImage(cmd, amb_curr_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, amb_prev_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    transition_color(cmd, amb_prev_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition_color(cmd, amb_curr_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void Renderer::run_dof_pass(VkCommandBuffer cmd, uint32_t fi, const render::PostFxCmd& fx, const host::RenderSettings& s, VkImageView source, VkFramebuffer target)
{
    VkImage depth_img = (scene_samples_ != VK_SAMPLE_COUNT_1_BIT) ? scene_depth_1x_.image : scene_depth_.image;
    transition_image(cmd, depth_img, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

    uint32_t hw = dof_coc_rt_.width, hh = dof_coc_rt_.height;
    float pa = fx.proj_a, pb = fx.proj_b;
    if (pa > 0.5f && pb < 0.5f) std::swap(pa, pb);
    float focus = std::max(100.0f, fx.z_pos);
    float res_scale = std::clamp(hh / 224.0f, 1.0f, 4.0f);
    DofPush pc {
        { 1.0f / hw, 1.0f / hh }, focus, focus * 2.5f,
        ((s.dof_mode == host::DofMode::Classic) ? 4.0f : 6.0f) * res_scale,
        gs_alpha(fx.color),
        pa, pb, (s.dof_mode == host::DofMode::Classic) ? 1 : 0, 0
    };

    VkSampler lin = assets_.linear_clamp_sampler(), nst = assets_.nearest_clamp_sampler();
    auto pass = [&](VkFramebuffer fb, uint32_t w, uint32_t h, VkPipeline pipe, VkImageView c0, VkImageView b2) {
        VkDescriptorImageInfo ii[3] = {
            { lin, c0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { nst, scene_depth_only_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            { lin, b2, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        };
        bind_textures(cmd, fi, pl_dof_, set_layout_tex_[2], 0, ii, 3);
        draw_fullscreen(cmd, rp_post_1x_, fb, w, h, pipe, pl_dof_, &pc, sizeof(pc));
    };

    transition_color(cmd, dof_coc_rt_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    pass(fb_dof_coc_, hw, hh, pipe_dof_coc_, source, source);
    transition_color(cmd, dof_coc_rt_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    transition_color(cmd, dof_bokeh_rt_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    pass(fb_dof_bokeh_, hw, hh, pipe_dof_bokeh_, dof_coc_rt_.view, dof_coc_rt_.view);
    transition_color(cmd, dof_bokeh_rt_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    pass(target, scene_w_, scene_h_, pipe_dof_comp_, source, dof_bokeh_rt_.view);

    transition_image(cmd, depth_img, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
}

void Renderer::run_post_fx_pass(VkCommandBuffer cmd, uint32_t fi, const render::PostFxCmd& fx, int ps2_w, int ps2_h)
{
    if (fx.kind == 0) { copy_scene_color(cmd); return; } // PC_VK_POSTFX_SCENE_COPY

    VkRect2D sc = fx_scissor(fx.scissor, ps2_w, ps2_h, scene_w_, scene_h_);
    if (!sc.extent.width || !sc.extent.height) return;

    // SetReflex blends the last tick's picture: the feedback runs once a tick at any frame rate, as on the PS2.
    if (fx.kind == 2 && fx.page != 0) prev_scene_wanted_ = scene_frames_;
    bool use_prev = (fx.kind == 2 && fx.page != 0 && prev_scene_valid_);
    if (!use_prev) copy_scene_color(cmd);

    VkPipeline pipe = pipe_post_invert_;
    if (fx.kind == 2) {
        int bidx = (fx.blend_type == 1) ? 1 : (fx.blend_type == 2) ? 2 : 0;
        pipe = pipe_post_reflex_[bidx];
    }

    PostPush pc {
        { (fx.color & 0xFFu) / 255.0f, ((fx.color >> 8) & 0xFFu) / 255.0f, ((fx.color >> 16) & 0xFFu) / 255.0f, gs_alpha(fx.color) },
        {}, {}
    };
    if (fx.kind == 2) {
        pc.params0[0] = 0.5f + fx.cx * 0.5f; pc.params0[1] = 0.5f + fx.cy * 0.5f;
        pc.params0[2] = std::fabs(fx.sx) > 1e-4f ? fx.sx : 1.0f; pc.params0[3] = std::fabs(fx.sy) > 1e-4f ? fx.sy : 1.0f;
        pc.params1[0] = std::sin(fx.roll); pc.params1[1] = std::cos(fx.roll);
        pc.params1[2] = fx.ox / 512.0f; pc.params1[3] = fx.oy / 448.0f;
    }

    VkDescriptorImageInfo ii { assets_.linear_clamp_sampler(), use_prev ? prev_scene_color_.view : scene_color_copy_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    bind_textures(cmd, fi, pl_post_, set_layout_tex_[0], 0, &ii, 1);
    draw_fullscreen(cmd, rp_post_1x_blend_, fb_scene_1x_, scene_w_, scene_h_, pipe, pl_post_, &pc, sizeof(pc), &sc);
}

void Renderer::run_noise_batch(VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, size_t first_idx, size_t count)
{
    copy_scene_color(cmd);
    VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rp_post_1x_blend_, fb_scene_1x_, { {}, { scene_w_, scene_h_ } }, 0, nullptr };
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp { 0, 0, static_cast<float>(scene_w_), static_cast<float>(scene_h_), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkDescriptorImageInfo ii { assets_.linear_clamp_sampler(), scene_color_copy_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    bind_textures(cmd, fi, pl_post_, set_layout_tex_[0], 0, &ii, 1);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_post_noise_);

    // A new noise pattern each tick under the dynamic timestep; each frame drawn with it off.
    const float seed = static_cast<float>((ps2::timestep_dynamic_enabled() ? curr.tick_id : static_cast<uint32_t>(frame_counter_)) & 0xFFFFu);
    for (size_t k = 0; k < count; k++) {
        const auto& fx = curr.post_fx[curr.commands[first_idx + k].index];
        VkRect2D sc = fx_scissor(fx.scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
        if (!sc.extent.width || !sc.extent.height) continue;
        PostPush pc {
            { (fx.color & 0xFFu) / 255.0f, ((fx.color >> 8) & 0xFFu) / 255.0f, ((fx.color >> 16) & 0xFFu) / 255.0f, gs_alpha(fx.color) },
            { seed, (fx.ox > 1e-4f) ? fx.ox : 0.025f, fx.oy, 0.0f }, {}
        };
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdPushConstants(cmd, pl_post_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
    }
    vkCmdEndRenderPass(cmd);
}

void Renderer::run_present_pass(VkCommandBuffer cmd, uint32_t fi, uint32_t image_index,
    VkImageView src_view, uint32_t src_w, uint32_t src_h, bool fixed_aspect, float target_aspect,
    const host::RenderSettings& s, const std::function<void(VkCommandBuffer)>& draw_imgui)
{
    VkExtent2D ext = swapchain_.extent();
    float rect[4];
    picture_rect(ext.width, ext.height, fixed_aspect, target_aspect, rect);
    if ((rect[2] < 0.999f || rect[3] < 0.999f) && s.fixed_aspect_backdrop == host::FixedAspectBackdrop::AmbientMode) {
        run_ambient_pass(cmd, fi, src_view, s);
    }

    VkClearValue clear { { { 0, 0, 0, 1 } } };
    VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, swapchain_.render_pass(), swapchain_.framebuffer(image_index), { {}, ext }, 1, &clear };
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp { 0, 0, static_cast<float>(ext.width), static_cast<float>(ext.height), 0, 1 };
    VkRect2D sc { {}, ext };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);

    VkSampler lin = assets_.linear_clamp_sampler();
    VkDescriptorImageInfo ii[2] = { { lin, src_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, { lin, amb_curr_rt_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
    bind_textures(cmd, fi, pl_present_, set_layout_tex_[1], 0, ii, 2);

    PresentPush pc { { rect[0], rect[1], rect[2], rect[3] }, { static_cast<float>(src_w), static_cast<float>(src_h) },
        { ext.width * rect[2], ext.height * rect[3] }, static_cast<int32_t>(s.upscale_filter),
        static_cast<int32_t>(s.fixed_aspect_backdrop), s.ps2_anti_flicker ? 1.0f : 0.0f, s.ambient_brightness };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_present_);
    vkCmdPushConstants(cmd, pl_present_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    if (draw_imgui) draw_imgui(cmd);
    vkCmdEndRenderPass(cmd);
}

bool Renderer::present_rgba(const uint32_t* pixels, int width, int height, uint32_t window_w, uint32_t window_h,
    float content_aspect, bool force_fixed_aspect, const std::function<void(VkCommandBuffer)>& draw_imgui)
{
    if (!initialized_ || !pixels || width <= 0 || height <= 0) return false;
    host::RenderSettings s = host::settings::get();
    uint32_t fi = 0, img_idx = 0; VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (!swapchain_.begin_frame(window_w, window_h, s.vsync, fi, img_idx, cmd)) return false;

    frame_counter_++;
    staging_.reset(fi);
    vkResetDescriptorPool(ctx_.device(), frame_pools_[fi], 0);
    assets_.begin_frame(fi, frame_counter_);

    uint32_t uw = static_cast<uint32_t>(width), uh = static_cast<uint32_t>(height);
    if (rgba_up_rt_.width != uw || rgba_up_rt_.height != uh) {
        vkDeviceWaitIdle(ctx_.device());
        destroy_target(rgba_up_rt_);
        if (!create_target(rgba_up_rt_, uw, uh, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
    }

    VkDeviceSize bytes = static_cast<VkDeviceSize>(uw) * uh * 4;
    if (StagingSlice slice = staging_.alloc(fi, bytes, 16); slice.mapped) {
        std::memcpy(slice.mapped, pixels, static_cast<size_t>(bytes));
        transition_color(cmd, rgba_up_rt_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy cp { slice.offset, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { uw, uh, 1 } };
        vkCmdCopyBufferToImage(cmd, slice.buffer, rgba_up_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        transition_color(cmd, rgba_up_rt_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    run_present_pass(cmd, fi, img_idx, rgba_up_rt_.view, uw, uh, force_fixed_aspect, content_aspect, s, draw_imgui);

    ReadbackBuf rb {};
    bool want_shot = !pending_screenshot_.empty();
    bool has_rb = want_shot && record_swapchain_readback(cmd, img_idx, rb);
    swapchain_.end_frame(fi, img_idx);

    if (want_shot) {
        std::string path = std::move(pending_screenshot_);
        pending_screenshot_.clear();
        if (has_rb) finish_readback(rb, path);
#ifdef IMOQ_VK_SDL
        else if (SDL_Surface* surf = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, const_cast<uint32_t*>(pixels), width * 4)) {
            SDL_SaveBMP(surf, path.c_str());
            SDL_DestroySurface(surf);
        }
#endif
    }

    stats_.swap_w = swapchain_.extent().width; stats_.swap_h = swapchain_.extent().height;
    return true;
}

void Renderer::record_scene_commands(VkCommandBuffer cmd, uint32_t fi, const render::FramePair& pair, float interp_alpha, const host::RenderSettings& s)
{
    const render::RenderFrame& curr = *pair.curr;
    assets_.apply_frame_invalidations(curr.frame_id, curr.invalidated_meshes);
    scene_frames_++;
    if (curr.tick_id != seen_tick_id_) {
        seen_tick_id_ = curr.tick_id;
        if (tick_scene_kept_ && kept_tick_id_ != curr.tick_id) {
            std::swap(prev_scene_color_, tick_scene_color_);
            prev_scene_valid_ = true;
            tick_scene_kept_ = false;
        }
        else if (!tick_scene_kept_) {
            prev_scene_valid_ = false; // (no copy kept last tick: what's there is older)
        }
    }
    map_drawn_ = false; // (the map picture: drawn again below when this frame has the map)
    render::build_interp_context(pair.prev.get(), curr, interp_alpha, s.interpolation && !ps2::timestep_dynamic_enabled(), ictx_);

    // Pre-upload new meshes & textures before entering the render pass (reusing scratch vectors).
    resolved_static_.assign(curr.static_meshes.size(), nullptr);
    resolved_skinned_.assign(curr.skinned_meshes.size(), nullptr);
    static_tex_.assign(curr.static_meshes.size(), &assets_.white_texture());
    skinned_tex_.assign(curr.skinned_meshes.size(), &assets_.white_texture());
    dyn_tex_.assign(curr.dynamic_prims.size(), &assets_.white_texture());

    bool samples_scene = false;
    bool split_scene = false;
    for (size_t i = 0; i < curr.static_meshes.size(); i++) {
        const auto& m = curr.static_meshes[i];
        samples_scene |= m.mat.fb_sample != 0;
        split_scene |= m.mat.fb_sample == 2u;
        if (!m.dynamic_verts) resolved_static_[i] = assets_.get_static_mesh(cmd, fi, m);
        if ((m.mat.prim & 0x10u) && m.mat.fb_sample == 0) static_tex_[i] = &assets_.get_texture(cmd, fi, m.mat);
    }
    for (size_t i = 0; i < curr.skinned_meshes.size(); i++) {
        samples_scene |= curr.skinned_meshes[i].mat.fb_sample != 0;
        resolved_skinned_[i] = assets_.get_skinned_mesh(cmd, fi, curr.skinned_meshes[i]);
        if ((curr.skinned_meshes[i].mat.prim & 0x10u) && curr.skinned_meshes[i].mat.fb_sample == 0)
            skinned_tex_[i] = &assets_.get_texture(cmd, fi, curr.skinned_meshes[i].mat);
    }
    for (size_t i = 0; i < curr.dynamic_prims.size(); i++) {
        samples_scene |= curr.dynamic_prims[i].mat.fb_sample != 0;
        split_scene |= curr.dynamic_prims[i].mat.fb_sample == 2u;
        if ((curr.dynamic_prims[i].mat.prim & 0x10u) && curr.dynamic_prims[i].mat.fb_sample == 0)
            dyn_tex_[i] = &assets_.get_texture(cmd, fi, curr.dynamic_prims[i].mat);
    }

    auto breaks_scene = [&](const render::PostFxCmd& fx) {
        if (fx.kind == PC_VK_POSTFX_SCENE_COPY) {
            return samples_scene;
        }
        return fx.kind != PC_VK_POSTFX_SHADOW_END && (fx.kind != PC_VK_POSTFX_DOF || s.dof_mode != host::DofMode::Off);
    };
    split_scene |= std::any_of(curr.post_fx.begin(), curr.post_fx.end(), breaks_scene);

    auto upload_slice = [&](const void* ptr, VkDeviceSize bytes) -> StagingSlice {
        if (!bytes) return {};
        StagingSlice sl = staging_.alloc(fi, bytes, 16);
        if (sl.mapped) std::memcpy(sl.mapped, ptr, static_cast<size_t>(bytes));
        return sl;
    };
    StagingSlice dyn_vbo = upload_slice(curr.dynamic_verts.data(), curr.dynamic_verts.size() * sizeof(render::StaticVertex));
    StagingSlice ui_vbo = upload_slice(curr.ui_verts.data(), curr.ui_verts.size() * sizeof(render::UiVertex));

    // Per-render-pass state dedup to minimize Vulkan driver CPU overhead.
    struct BindState {
        VkPipeline pipe = VK_NULL_HANDLE;
        VkRect2D sc { { -1, -1 }, { 0, 0 } };
        VkBuffer vbo = VK_NULL_HANDLE;
        VkDeviceSize vbo_off = UINT64_MAX;
        VkDescriptorSet mesh_tex = VK_NULL_HANDLE, ui_tex = VK_NULL_HANDLE;
    } bound;
    auto bind_pipe = [&](VkPipeline p) {
        if (bound.pipe != p) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p); bound.pipe = p; }
    };
    auto set_scissor = [&](const VkRect2D& sc) {
        if (bound.sc.offset.x != sc.offset.x || bound.sc.offset.y != sc.offset.y
            || bound.sc.extent.width != sc.extent.width || bound.sc.extent.height != sc.extent.height) {
            vkCmdSetScissor(cmd, 0, 1, &sc);
            bound.sc = sc;
        }
    };
    auto bind_vbo = [&](VkBuffer buf, VkDeviceSize off) {
        if (bound.vbo != buf || bound.vbo_off != off) {
            vkCmdBindVertexBuffers(cmd, 0, 1, &buf, &off);
            bound.vbo = buf; bound.vbo_off = off;
        }
    };

    bool in_scene_rp = false, msaa_needs_restore = false;
    // The portraits' pass (below): the party's heads into their own picture. Meanwhile the scene's
    // render pass stays shut, and scissors map the heads layer's rectangle over the picture.
    bool heads_pass = false;
    render::ScissorRect head_frame {}; // (the draw's slot's frame on the screen, and its slot)
    int head_slot = 0;
    auto head_pic_scissor = [&](const render::ScissorRect& r) -> VkRect2D {
        const render::ScissorRect& m = head_frame;
        const float t = static_cast<float>(kHeadSize);
        float kx = t / std::max(1, m.x1 - m.x0), ky = t / std::max(1, m.y1 - m.y0);
        int x0 = std::clamp(static_cast<int>((r.x0 - m.x0) * kx), 0, static_cast<int>(t));
        int y0 = std::clamp(static_cast<int>((r.y0 - m.y0) * ky), 0, static_cast<int>(t));
        int x1 = std::clamp(static_cast<int>((r.x1 - m.x0) * kx + 0.999f), 0, static_cast<int>(t));
        int y1 = std::clamp(static_cast<int>((r.y1 - m.y0) * ky + 0.999f), 0, static_cast<int>(t));
        int base = head_slot * static_cast<int>(kHeadSize);
        return { { base + x0, y0 }, { static_cast<uint32_t>(std::max(0, x1 - x0)), static_cast<uint32_t>(std::max(0, y1 - y0)) } };
    };
    auto end_scene_rp = [&]() {
        if (in_scene_rp) {
            vkCmdEndRenderPass(cmd);
            in_scene_rp = false;
            bound = {};
        }
    };
    auto begin_scene_rp = [&](bool clear, bool snapshot = false) {
        if (heads_pass || (in_scene_rp && !snapshot)) {
            return;
        }
        if (snapshot) {
            end_scene_rp();
        }
        bool restore = !clear && msaa_needs_restore && scene_samples_ != VK_SAMPLE_COUNT_1_BIT && pipe_msaa_restore_;
        if (restore || snapshot) {
            copy_scene_color(cmd);
        }

        VkClearValue clears[2] {};
        clears[0].color = {{ (curr.clear_rgba & 0xFFu) / 255.0f, ((curr.clear_rgba >> 8) & 0xFFu) / 255.0f, ((curr.clear_rgba >> 16) & 0xFFu) / 255.0f, 1.0f }};
        clears[1].depthStencil = { 0.0f, 0 };
        VkRenderPass first_pass = split_scene ? rp_scene_clear_ : rp_scene_single_;
        VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, clear ? first_pass : rp_scene_load_,
            fb_scene_, { {}, { scene_w_, scene_h_ } }, clear ? 2u : 0u, clear ? clears : nullptr };
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp { 0, 0, static_cast<float>(scene_w_), static_cast<float>(scene_h_), 0, 1 };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        in_scene_rp = true;

        if (restore) { // (raw binds: bound stays reset)
            VkRect2D full_sc { {}, { scene_w_, scene_h_ } };
            vkCmdSetScissor(cmd, 0, 1, &full_sc);
            VkDescriptorImageInfo ii { assets_.nearest_clamp_sampler(), scene_color_copy_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            bind_textures(cmd, fi, pl_post_, set_layout_tex_[0], 0, &ii, 1);
            PostPush pc { { 0.5f, 0.5f, 0.5f, 1.0f }, { 0.5f, 0.5f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 0.0f } };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_msaa_restore_);
            vkCmdPushConstants(cmd, pl_post_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            msaa_needs_restore = false;
        }
    };

    begin_scene_rp(true);

    uint32_t draws = 0, st_draws = 0, sk_draws = 0, sh_draws = 0, ui_draws = 0;
    bool shadows_accumulated = false;
    int batch_shadow_alpha = 0;

    auto flush_shadows = [&](int alpha, const render::ScissorRect* opt_sc = nullptr) {
        if (!shadows_accumulated || s.shadow_mode == host::ShadowMode::Off) return;
        begin_scene_rp(false);
        VkRect2D sc = opt_sc ? fx_scissor(*opt_sc, curr.screen_w, curr.screen_h, scene_w_, scene_h_) : VkRect2D { {}, { scene_w_, scene_h_ } };
        set_scissor(sc);
        bind_pipe(pipe_shadow_comp_);
        ShadowCompositePush cp { { 0, 0, 0, std::clamp(alpha / 288.0f, 0.0f, 0.65f) } };
        vkCmdPushConstants(cmd, pl_shadow_comp_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(cp), &cp);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        shadows_accumulated = false;
        batch_shadow_alpha = 0;
        draws++;
    };

    VkBuffer ring_buf = staging_.ring_buffer(fi);

    // Shared 3D mesh draw emitter for both StaticMesh and SkinnedMesh (dynamic UBO/SSBO + cached descriptors).
    auto draw_3d_mesh = [&](const CachedSkinnedMesh* sk_cm, const StagingSlice& bone_slice, VkDeviceSize bone_bytes,
                            const render::Mat4& mvp, const render::Mat4& ln, const render::Mat4& lc,
                            const float fog[4], uint32_t fog_col, const render::MaterialState& mat, const render::ScissorRect& scissor,
                            const CachedTexture* tex, uint32_t extra_flags, uint8_t vertex_alpha, bool uv_u, bool uv_v, auto&& emit_geom) {
        const bool is_skinned = sk_cm != nullptr;
        DrawUniforms u {};
        std::memcpy(u.mvp, mvp.data(), 64); std::memcpy(u.lightNormal, ln.data(), 64); std::memcpy(u.lightColor, lc.data(), 64);
        std::memcpy(u.fogParams, fog, 16);
        u.fogColor[0] = (fog_col & 0xFFu) / 255.0f; u.fogColor[1] = ((fog_col >> 8) & 0xFFu) / 255.0f;
        u.fogColor[2] = ((fog_col >> 16) & 0xFFu) / 255.0f; u.fogColor[3] = ((mat.prim >> 5) & 1u) ? 1.0f : 0.0f;
        u.matParams[0] = mat.transparency; u.matParams[1] = ((mat.test >> 4) & 0xFFu) / 255.0f;
        u.matParams[2] = mat.uv_offset[0]; u.matParams[3] = mat.uv_offset[1];
        u.texSize[0] = static_cast<float>(mat.fb_sample ? scene_w_ : tex->width);
        u.texSize[1] = static_cast<float>(mat.fb_sample ? scene_h_ : tex->height);
        u.texSize[2] = static_cast<float>(scene_w_); u.texSize[3] = static_cast<float>(scene_h_);

        bool use_fix = false; float fix_alpha = 1.0f;
        uint8_t blend = decode_gs_blend(mat.prim, mat.alpha, use_fix, fix_alpha);
        uint32_t wms = 0, wmt = 0;
        decode_gs_clamp(mat.clamp, u.regionClamp, wms, wmt);
        bool z_test = ((mat.test >> 16) & 1u) != 0 && (((mat.test >> 17) & 3u) != 1u);
        bool z_write = ((mat.zbuf >> 32) & 1u) == 0;
        AlphaTestPlan atp = plan_gs_alpha_test(mat.test, z_write, blend, use_fix);
        if (atp.need_pass2 && Always_Passes_Alpha_Test(mat, *tex, vertex_alpha)) {
            atp = { false, z_write };
        }

        uint32_t flags = extra_flags | ((mat.prim & 0x10u) ? (1u << 1) : 0u)
            | (static_cast<uint32_t>((mat.tex0 >> 35) & 3u) << 2)
            | (mat.fb_sample == 1u ? (1u << 4) : 0u)
            | (static_cast<uint32_t>((mat.test >> 1) & 7u) << 7)
            | (atp.pass1_ate ? (1u << 11) : 0u) | (((mat.tex0 >> 34) & 1u) ? (1u << 12) : 0u)
            | (use_fix ? (1u << 14) : 0u) | (wms << 15) | (wmt << 17);
        if (use_fix) u.blendParams[0] = fix_alpha;

        if (mat.fb_sample == 3u) prev_scene_wanted_ = scene_frames_;
        VkImageView tv = (mat.fb_sample == 3u && prev_scene_valid_) ? prev_scene_color_.view
                       : (mat.fb_sample != 0u) ? scene_color_copy_.view : tex->view;
        VkSampler ts = (mat.fb_sample != 0u) ? assets_.linear_clamp_sampler()
            : assets_.get_sampler(s.texture_filter, promote_unit_clamp(mat.clamp, uv_u, uv_v, mat.uv_offset), mat.tex1);
        VkDescriptorSet tex_ds = get_tex_set(fi, tv, ts);
        VkRect2D sc = heads_pass ? head_pic_scissor(scissor) : map_scissor(scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
        set_scissor(sc);

        const uint32_t features = Fragment_Features(mat, atp.pass1_ate, use_fix);
        auto pass = [&](uint32_t pflags, bool pzw) {
            u.flags = pflags;
            StagingSlice ubo = staging_.alloc(fi, sizeof(DrawUniforms), ubo_align_);
            if (!ubo.mapped) return;
            std::memcpy(ubo.mapped, &u, sizeof(u));

            if (ubo.buffer == ring_buf && (!is_skinned || (bone_slice.buffer == ring_buf && bone_bytes <= StagingRing::kTailGuard))) {
                VkDescriptorSet ds0 = is_skinned ? get_skinned_set(fi, sk_cm) : static_mesh_sets_[fi];
                uint32_t dyn_offs[2] = { static_cast<uint32_t>(ubo.offset), is_skinned ? static_cast<uint32_t>(bone_slice.offset) : 0u };
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_mesh_, 0, 1, &ds0, 2, dyn_offs);
            } else {
                VkDescriptorSet ds0 = alloc_frame_set(fi, set_layout_mesh_ubo_);
                VkDescriptorBufferInfo bi[4] = {
                    { ubo.buffer, ubo.offset, sizeof(DrawUniforms) },
                    is_skinned ? VkDescriptorBufferInfo { bone_slice.buffer, bone_slice.offset, bone_bytes } : VkDescriptorBufferInfo { dummy_ssbo_.buffer, 0, 64 },
                    is_skinned ? VkDescriptorBufferInfo { sk_cm->inf_ssbo.buffer, 0, sk_cm->inf_ssbo.size } : VkDescriptorBufferInfo { dummy_ssbo_.buffer, 0, 64 },
                    is_skinned ? VkDescriptorBufferInfo { sk_cm->vert_ssbo.buffer, 0, sk_cm->vert_ssbo.size } : VkDescriptorBufferInfo { dummy_ssbo_.buffer, 0, 64 },
                };
                write_mesh_set(ctx_.device(), ds0, bi);
                uint32_t zeros[2] = { 0, 0 };
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_mesh_, 0, 1, &ds0, 2, zeros);
            }
            // Set 1 after set 0: set 0 last bound with another layout (UI, post) disturbs set 1 when rebound.
            if (bound.mesh_tex != tex_ds) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_mesh_, 1, 1, &tex_ds, 0, nullptr);
                bound.mesh_tex = tex_ds;
                bound.ui_tex = VK_NULL_HANDLE;
            }

            bind_pipe(get_mesh_pipeline(blend, z_test, pzw, is_skinned, features));
            emit_geom();
            draws++;
            (is_skinned ? sk_draws : st_draws)++;
        };

        if (!atp.need_pass2 || !vertex_alpha || !Tests_Modulated_Alpha(mat) || May_Pass_Alpha_Test(mat, *tex, vertex_alpha, mat.transparency)) {
            pass(flags, atp.pass1_zw);
        }
        if (atp.need_pass2) pass(flags | (1u << 10) | (atp.skip_zero_alpha_p2 ? (1u << 19) : 0u), false);
    };

    // A dynamic prim (sprites, fonts, the 2D UI): into the scene, or into the map picture (to_map:
    // the viewport and scissors put the map's screen rectangle over the whole picture).
    VkViewport map_vp {};
    auto map_pic_scissor = [&](const render::ScissorRect& r) -> VkRect2D {
        const render::ScissorRect& m = curr.map_rect;
        float kx = static_cast<float>(kMapSize) / std::max(1, m.x1 - m.x0), ky = static_cast<float>(kMapSize) / std::max(1, m.y1 - m.y0);
        int x0 = std::clamp(static_cast<int>((r.x0 - m.x0) * kx), 0, static_cast<int>(kMapSize));
        int y0 = std::clamp(static_cast<int>((r.y0 - m.y0) * ky), 0, static_cast<int>(kMapSize));
        int x1 = std::clamp(static_cast<int>((r.x1 - m.x0) * kx + 0.999f), 0, static_cast<int>(kMapSize));
        int y1 = std::clamp(static_cast<int>((r.y1 - m.y0) * ky + 0.999f), 0, static_cast<int>(kMapSize));
        return { { x0, y0 }, { static_cast<uint32_t>(std::max(0, x1 - x0)), static_cast<uint32_t>(std::max(0, y1 - y0)) } };
    };
    auto draw_dyn = [&](const render::DynamicPrimCmd& dp, uint32_t index, bool to_map) {
            const CachedTexture* tex = dyn_tex_[index];
            if (dp.mat.fb_sample == 3u) prev_scene_wanted_ = scene_frames_;
            VkImageView tv = (dp.mat.fb_sample == 3u && prev_scene_valid_) ? prev_scene_color_.view
                           : (dp.mat.fb_sample != 0u) ? scene_color_copy_.view : tex->view;
            VkSampler ts = (dp.mat.fb_sample != 0u) ? assets_.linear_clamp_sampler()
                : assets_.get_ui_sampler(dp.mat.clamp, s.upscale_filter == host::UpscaleFilter::Nearest);
            VkDescriptorSet ui_ds = get_tex_set(fi, tv, ts);
            if (bound.ui_tex != ui_ds) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_ui_, 0, 1, &ui_ds, 0, nullptr);
                bound.ui_tex = ui_ds;
                bound.mesh_tex = VK_NULL_HANDLE;
            }

            bool use_fix = false; float fix_alpha = 1.0f;
            uint8_t blend = decode_gs_blend(dp.mat.prim, dp.mat.alpha, use_fix, fix_alpha);
            bool z_test = ((dp.mat.test >> 16) & 1u) != 0 && (((dp.mat.test >> 17) & 3u) != 1u);
            AlphaTestPlan atp = plan_gs_alpha_test(dp.mat.test, z_test && (((dp.mat.zbuf >> 32) & 1u) == 0), blend, use_fix);

            uint32_t wms = 0, wmt = 0;
            UiPush up { { static_cast<float>(dp.mat.fb_sample ? scene_w_ : tex->width),
                          static_cast<float>(dp.mat.fb_sample ? scene_h_ : tex->height) },
                { to_map ? map_vp.width : static_cast<float>(scene_w_), to_map ? map_vp.height : static_cast<float>(scene_h_) }, static_cast<int32_t>(s.upscale_filter),
                0, ((dp.mat.test >> 4) & 0xFFu) / 255.0f, fix_alpha, {} };
            decode_gs_clamp(dp.mat.clamp, up.regionClamp, wms, wmt);
            up.flags = ((dp.mat.prim & 0x10u) ? 1u : 0u) | (static_cast<uint32_t>((dp.mat.tex0 >> 35) & 3u) << 1)
                | (((dp.mat.tex0 >> 34) & 1u) ? (1u << 3) : 0u) | (atp.pass1_ate ? (1u << 4) : 0u)
                | (static_cast<uint32_t>((dp.mat.test >> 1) & 7u) << 5) | (use_fix ? (1u << 8) : 0u) | (wms << 9) | (wmt << 11);

            VkRect2D sc = to_map ? map_pic_scissor(dp.scissor) : map_scissor(dp.scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
            if (!sc.extent.width || !sc.extent.height) return;
            set_scissor(sc);
            VkDeviceSize off = ui_vbo.offset + static_cast<VkDeviceSize>(dp.first_vert) * sizeof(render::UiVertex);
            bind_vbo(ui_vbo.buffer, off);

            const bool draw_first = !atp.need_pass2 || May_Pass_Alpha_Test(dp, curr.ui_verts.data(), *tex);
            // Only fixed UVs (FST) have sprite bounds.
            const bool sharp_effect = !(dp.mat.prim & 0x100u) && s.upscale_filter == host::UpscaleFilter::SharpBilinear && tex->width > 1 && tex->height > 1;
            const uint32_t features = Fragment_Features(dp.mat, draw_first && atp.pass1_ate, use_fix, sharp_effect);
            auto draw_ui = [&](const UiPush& p, bool pzw) {
                bind_pipe(get_ui_pipeline(blend, dp.is_lines, z_test, pzw, features));
                vkCmdPushConstants(cmd, pl_ui_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(p), &p);
                vkCmdDraw(cmd, dp.vert_count, 1, 0, 0);
                if (!to_map) { draws++; ui_draws++; }
            };
            if (draw_first) {
                draw_ui(up, atp.pass1_zw);
            }
            if (atp.need_pass2) {
                up.flags |= (1u << 13) | (atp.skip_zero_alpha_p2 ? (1u << 14) : 0u);
                draw_ui(up, false);
            }
    };

    // An instance's local-to-world, between last frame's and this one's when interpolating.
    auto object_matrix = [&](const auto& prev_cmds, const auto& c) -> render::Mat4 {
        if (!ictx_.enabled) return c.local_world;
        auto pit = prev_cmds.find(c.instance_id);
        return render::resolve_object_matrix(ictx_, c.instance_id, c.local_world, pit != prev_cmds.end() ? &pit->second->local_world : nullptr, c.camera_id);
    };

    // Only static geometry drawn before the shadows can receive a shortened volume.
    shadow_receivers_.clear();
    size_t scanned = 0;
    bool static_receivers = true;
    MeshBounds search {};
    const void* search_camera = nullptr;
    uint32_t search_draws = 0;
    float bottom = 0.0f, top = 0.0f;
    auto trim_shadow = [&](size_t position, const render::ShadowVolumeCmd& shadow, const render::Mat4& world, const render::Mat4& mvp, const CachedShadowMesh& caster) {
        if (!static_receivers || !st_draws || sk_draws || ui_draws || (scanned && search_camera != shadow.camera_id)) {
            return;
        }
        auto transform = [&](const render::Mat4& matrix, int axis, float x, float y, float z) {
            return shadow.vertex_scale * (matrix[axis] * x + matrix[axis + 4] * y + matrix[axis + 8] * z);
        };
        auto offset = [&](const render::Mat4& matrix, int axis) {
            return transform(matrix, axis, shadow.shadow_vector[0], shadow.shadow_vector[1], shadow.shadow_vector[2]);
        };
        // Distant volumes cover too few pixels to repay the search.
        const float drop = -offset(world, 2);
        if (!(drop > 0.0f) || mvp[15] > 3.0f * drop) {
            return;
        }

        MeshBounds volume {};
        const float far_clip = mvp[14] + std::min(0.0f, offset(mvp, 2));
        for (const auto& [x, y, z] : caster.Points) {
            if (far_clip + transform(mvp, 2, x, y, z) <= 0.0f) {
                return;
            }
            for (int axis = 0; axis < 3; ++axis) {
                const float point = transform(world, axis, x, y, z);
                volume.Low[axis] = std::min(volume.Low[axis], point);
                volume.High[axis] = std::max(volume.High[axis], point);
            }
        }
        for (int axis = 0; axis < 3; ++axis) {
            const float length = offset(world, axis);
            volume.Low[axis] += world[12 + axis] + std::min(length, 0.0f);
            volume.High[axis] += world[12 + axis] + std::max(length, 0.0f);
        }

        // Nearby body parts can reuse the same receiver heights.
        bool reuse = search_draws == st_draws;
        for (int axis = 0; axis < 3; ++axis) {
            reuse &= search.Low[axis] <= volume.Low[axis] && volume.High[axis] <= search.High[axis];
        }
        if (!reuse) {
            const float margin = drop < 1024.0f ? 192.0f : 0.0f;
            for (int axis = 0; axis < 3; ++axis) {
                search.Low[axis] = volume.Low[axis] - margin;
                search.High[axis] = volume.High[axis] + margin;
            }
            bottom = search.High[2];
            top = search.Low[2];
            for (; scanned < position; ++scanned) {
                const auto& command = curr.commands[scanned];
                if (command.kind != render::CommandKind::StaticMesh) {
                    continue;
                }
                const auto& mesh = curr.static_meshes[command.index];
                if (mesh.camera_id != shadow.camera_id) {
                    static_receivers = false;
                    return;
                }
                const auto* cached = resolved_static_[command.index];
                if (!cached) {
                    continue;
                }
                const auto matrix = object_matrix(ictx_.prev_static, mesh);
                for (const auto& box : cached->Bounds) {
                    shadow_receivers_.push_back(Receiver_Bounds(box, matrix));
                }
            }
            for (const auto& box : shadow_receivers_) {
                if (box.High[0] < search.Low[0] || box.Low[0] > search.High[0]
                    || box.High[1] < search.Low[1] || box.Low[1] > search.High[1]
                    || box.High[2] < search.Low[2] || box.Low[2] > search.High[2]) {
                    continue;
                }
                bottom = std::min(bottom, box.Low[2]);
                top = std::max(top, box.High[2]);
            }
            search_draws = st_draws;
            search_camera = shadow.camera_id;
        }

        // Move a cap along the light rays only if the entire cap clears the receivers.
        const float near_min = volume.Low[2] + drop, far_max = volume.High[2] - drop;
        const bool trim_near = near_min > top && far_max < top;
        const bool trim_far = far_max < bottom && near_min > bottom;
        if (bottom > top || (!trim_near && !trim_far)) {
            return;
        }
        for (auto& vertex : shadow_verts_) {
            if (vertex.extrude ? trim_far : trim_near) {
                const float height = world[14] + transform(world, 2, vertex.px, vertex.py, vertex.pz);
                vertex.extrude = (height - (vertex.extrude ? bottom : top)) / drop;
            }
        }
    };

    auto draw_static = [&](const render::DrawCommand& dc) {
            const auto& m = curr.static_meshes[dc.index];
            VkBuffer vbo = VK_NULL_HANDLE; VkDeviceSize voff = 0; uint32_t vcnt = 0; bool uu = false, uv = false;
            uint8_t vertex_alpha = 0;
            if (m.dynamic_verts) {
                static_receivers = false;
                if (!dyn_vbo.buffer || !m.dynamic_vert_count) return;
                if (m.model_type & 0x201u) {
                    vertex_alpha = 128;
                }
                vbo = dyn_vbo.buffer; voff = dyn_vbo.offset + static_cast<VkDeviceSize>(m.dynamic_first_vert) * sizeof(render::StaticVertex);
                vcnt = m.dynamic_vert_count; uu = m.dyn_uv_unit_u; uv = m.dyn_uv_unit_v;
            } else {
                const CachedStaticMesh* cm = resolved_static_[dc.index];
                if (!cm || !cm->vertex_count) return;
                vertex_alpha = cm->UniformAlpha;
                vbo = cm->vbo.buffer; vcnt = cm->vertex_count; uu = cm->uv_unit_u; uv = cm->uv_unit_v;
            }
            const render::Mat4* cam_vp = ictx_.find_camera_vp(m.camera_id);
            if (!cam_vp) return;
            begin_scene_rp(false, m.mat.fb_sample == 2u);
            render::Mat4 mvp = render::mul_mat4(*cam_vp, object_matrix(ictx_.prev_static, m));
            uint32_t ef = ((m.model_type & 1u) ? 1u : 0u) | ((m.model_type & 0x200u) ? (1u << 6) : 0u);
            draw_3d_mesh(nullptr, {}, 0, mvp, m.light_normal, m.light_color, m.fog, m.fog_color, m.mat, m.scissor, static_tex_[dc.index], ef, vertex_alpha, uu, uv, [&] {
                bind_vbo(vbo, voff);
                vkCmdDraw(cmd, vcnt, 1, 0, 0);
            });
        };

    auto draw_skinned = [&](const render::DrawCommand& dc) {
            const auto& sk = curr.skinned_meshes[dc.index];
            const CachedSkinnedMesh* cm = resolved_skinned_[dc.index];
            const render::Mat4* cam_vp = ictx_.find_camera_vp(sk.camera_id);
            if (!cm || !cm->index_count || !cam_vp) return;

            static constexpr render::Mat4 kIdentityMat { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
            const render::Mat4* bone_ptr = &kIdentityMat; // (no bones: one identity)
            const uint32_t bone_cnt = std::max(sk.bone_count, 1u);
            if (sk.bone_count && ictx_.enabled) {
                render::resolve_bones(ictx_, sk, curr, interp_bones_);
                bone_ptr = interp_bones_.data();
            } else if (sk.bone_count) {
                bone_ptr = &curr.bone_pool[sk.bone_first];
            }
            VkDeviceSize bbytes = static_cast<VkDeviceSize>(bone_cnt) * sizeof(render::Mat4);
            StagingSlice bslice = staging_.alloc(fi, bbytes, ssbo_align_);
            if (!bslice.mapped) return;
            std::memcpy(bslice.mapped, bone_ptr, static_cast<size_t>(bbytes));

            begin_scene_rp(false);
            render::Mat4 mvp = render::mul_mat4(*cam_vp, object_matrix(ictx_.prev_skinned, sk));
            uint32_t ef = (1u << 0) | (1u << 13) | (sk.bone_flag ? (1u << 5) : 0u);
            draw_3d_mesh(cm, bslice, bbytes, mvp, sk.light_normal, sk.light_color, sk.fog, sk.fog_color, sk.mat, sk.scissor,
                skinned_tex_[dc.index], ef, 128, cm->uv_unit_u, cm->uv_unit_v, [&] {
                    vkCmdBindIndexBuffer(cmd, cm->ibo.buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, cm->index_count, 1, 0, 0, 0);
                }
            );
        };

    for (size_t cmd_i = 0; cmd_i < curr.commands.size(); cmd_i++) {
        const auto& dc = curr.commands[cmd_i];
        if (dc.kind == render::CommandKind::StaticMesh) {
            if (curr.static_meshes[dc.index].head >= 0) continue; // (a portrait's: the heads pass below)
            draw_static(dc);
        }
        else if (dc.kind == render::CommandKind::SkinnedMesh) {
            if (curr.skinned_meshes[dc.index].head >= 0) continue;
            draw_skinned(dc);
        }
        else if (dc.kind == render::CommandKind::ShadowVolume) {
            if (s.shadow_mode == host::ShadowMode::Off) continue;
            const auto& sh = curr.shadow_volumes[dc.index];
            const CachedShadowMesh* sm = assets_.get_shadow_mesh(sh);
            const render::Mat4* cam_vp = ictx_.find_camera_vp(sh.camera_id);
            if (!sm || !cam_vp) continue;

            render::Mat4 lw = object_matrix(ictx_.prev_shadow, sh);
            float det = lw[0] * (lw[5] * lw[10] - lw[6] * lw[9]) - lw[4] * (lw[1] * lw[10] - lw[2] * lw[9]) + lw[8] * (lw[1] * lw[6] - lw[2] * lw[5]);
            shadow_verts_.clear();
            AssetCache::build_shadow_vertices(*sm, sh.light_normal, det < 0.0f, shadow_verts_);
            if (shadow_verts_.empty()) continue;

            const auto mvp = render::mul_mat4(*cam_vp, lw);
            trim_shadow(cmd_i, sh, lw, mvp, *sm);
            StagingSlice sl = upload_slice(shadow_verts_.data(), shadow_verts_.size() * sizeof(ShadowVolumeVertex));
            if (!sl.mapped) continue;

            begin_scene_rp(false);
            VkRect2D sc = map_scissor(sh.scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
            set_scissor(sc);
            bind_pipe(pipe_shadow_vol_);
            ShadowVolumePush sp {};
            std::memcpy(sp.mvp, mvp.data(), 64);
            sp.extrudeVec[0] = sh.shadow_vector[0] * sh.vertex_scale; sp.extrudeVec[1] = sh.shadow_vector[1] * sh.vertex_scale;
            sp.extrudeVec[2] = sh.shadow_vector[2] * sh.vertex_scale; sp.extrudeVec[3] = sh.vertex_scale;
            vkCmdPushConstants(cmd, pl_shadow_vol_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(sp), &sp);
            bind_vbo(sl.buffer, sl.offset);
            vkCmdDraw(cmd, static_cast<uint32_t>(shadow_verts_.size()), 1, 0, 0);
            shadows_accumulated = true;
            batch_shadow_alpha = std::max(batch_shadow_alpha, sh.shadow_alpha);
            draws++; sh_draws++;
        }
        else if (dc.kind == render::CommandKind::DynamicPrim) {
            const auto& dp = curr.dynamic_prims[dc.index];
            if (!ui_vbo.buffer || !dp.vert_count) continue;
            if (dp.map && curr.map_offscreen) continue; // (a UI mod draws the map picture instead)
            if (shadows_accumulated && dp.is_2d) flush_shadows(batch_shadow_alpha);
            begin_scene_rp(false, dp.mat.fb_sample == 2u);
            draw_dyn(dp, dc.index, false);
        }
        else if (dc.kind == render::CommandKind::PostFx) {
            const auto& fx = curr.post_fx[dc.index];
            if (fx.kind == PC_VK_POSTFX_SHADOW_END) {
                flush_shadows(fx.color > 0 ? static_cast<int>(fx.color) : batch_shadow_alpha, &fx.scissor);
                continue;
            }
            if (shadows_accumulated) flush_shadows(batch_shadow_alpha);
            if (!breaks_scene(fx)) {
                continue;
            }
            end_scene_rp();
            if (fx.kind == PC_VK_POSTFX_DOF) {
                auto next_dof = [&]() -> const render::PostFxCmd* {
                    if (cmd_i + 1 >= curr.commands.size() || curr.commands[cmd_i + 1].kind != render::CommandKind::PostFx) {
                        return nullptr;
                    }
                    const auto& next = curr.post_fx[curr.commands[cmd_i + 1].index];
                    return next.kind == PC_VK_POSTFX_DOF ? &next : nullptr;
                };
                auto merge_dof = [&](render::PostFxCmd merged) {
                    float alpha = gs_alpha(merged.color);
                    while (const auto* next = next_dof()) {
                        if (next->z_pos != merged.z_pos || next->proj_a != merged.proj_a || next->proj_b != merged.proj_b) {
                            break;
                        }
                        cmd_i++;
                        alpha = std::min(1.0f, alpha + gs_alpha(next->color) * (1.0f - alpha));
                    }
                    merged.color = (merged.color & 0x00FFFFFFu) | (static_cast<uint32_t>(std::round(alpha * 128.0f)) << 24);
                    return merged;
                };

                // Distinct blur depths can alternate targets without either full-screen copy.
                auto merged = merge_dof(fx);
                if (const auto* next = next_dof()) {
                    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    transition_color(cmd, scene_color_copy_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                    run_dof_pass(cmd, fi, merged, s, scene_color_1x_.view, fb_dof_copy_);
                    transition_color(cmd, scene_color_copy_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                    cmd_i++;
                    merged = merge_dof(*next);
                }
                else {
                    copy_scene_color(cmd);
                }
                run_dof_pass(cmd, fi, merged, s, scene_color_copy_.view, fb_scene_1x_);
                msaa_needs_restore = scene_samples_ != VK_SAMPLE_COUNT_1_BIT;
            } else if (fx.kind == 3) {
                // Batch consecutive scanline noise bands (ccRasterNoizeSDM emits 8 bands/frame) into 1 copy + 1 render pass.
                size_t cnt = 1;
                while (cmd_i + cnt < curr.commands.size() && curr.commands[cmd_i + cnt].kind == render::CommandKind::PostFx
                    && curr.post_fx[curr.commands[cmd_i + cnt].index].kind == 3) {
                    cnt++;
                }
                run_noise_batch(cmd, fi, curr, cmd_i, cnt);
                cmd_i += cnt - 1;
                if (scene_samples_ != VK_SAMPLE_COUNT_1_BIT) msaa_needs_restore = true;
            } else {
                run_post_fx_pass(cmd, fi, fx, curr.screen_w, curr.screen_h);
                if (fx.kind != 0 && scene_samples_ != VK_SAMPLE_COUNT_1_BIT) msaa_needs_restore = true;
            }
        }
    }

    if (shadows_accumulated) flush_shadows(batch_shadow_alpha);
    end_scene_rp();

    // (kept only while something samples the last tick's picture, or did in the last couple of
    //  seconds: otherwise a full-resolution copy each tick that nothing reads)
    if (!tick_scene_kept_ && scene_frames_ - prev_scene_wanted_ < 120) {
        copy_scene_to(cmd, tick_scene_color_.image);
        tick_scene_kept_ = true;
        kept_tick_id_ = curr.tick_id;
    }

    // UI mods' portraits: the heads layers' meshes, alone, into their own picture: each slot's draws
    // (their scissor: the slot's frame on the screen) fill its square; the slots drawn are marked.
    // (frames counted only while heads are drawn: once no mod wants them, the last picture stays
    //  ready, and a mod showing the 2D faces doesn't keep them drawn)
    if (curr.has_heads && fb_heads_) {
        heads_frame_++;
        end_scene_rp();
        // The game redraws a slot at a time (heads.cpp): the others keep their last picture, so the
        // pass loads the targets and clears only the slots drawn now (the first pass clears them all).
        bool drawn_now[kHeadSlots] = {};
        for (const auto& dc : curr.commands) {
            int slot = dc.kind == render::CommandKind::StaticMesh ? curr.static_meshes[dc.index].head
                : dc.kind == render::CommandKind::SkinnedMesh ? curr.skinned_meshes[dc.index].head : -1;
            if (slot >= 0 && slot < static_cast<int>(kHeadSlots)) {
                drawn_now[slot] = true;
            }
        }
        bool keep = heads_kept_;
        if (keep && scene_samples_ == VK_SAMPLE_COUNT_1_BIT) { // (the picture is the target itself: back from being read)
            transition_color(cmd, heads_color_1x_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        }
        VkClearValue clears[2] {};
        clears[0].color = {{ 0, 0, 0, 0 }};
        clears[1].depthStencil = { 0.0f, 0 };
        VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, keep ? rp_scene_load_ : rp_scene_clear_, fb_heads_, { {}, { kHeadSize * kHeadSlots, kHeadSize } }, 2u, clears };
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        if (keep) {
            VkClearAttachment ca[2] = { { VK_IMAGE_ASPECT_COLOR_BIT, 0, clears[0] }, { VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, clears[1] } };
            VkClearRect rects[kHeadSlots];
            uint32_t nr = 0;
            for (uint32_t s = 0; s < kHeadSlots; s++) {
                if (drawn_now[s]) {
                    rects[nr++] = { { { static_cast<int32_t>(s * kHeadSize), 0 }, { kHeadSize, kHeadSize } }, 0, 1 };
                }
            }
            if (nr) {
                vkCmdClearAttachments(cmd, 2, ca, nr, rects);
            }
        }
        heads_kept_ = true;
        bound = {};
        heads_pass = true;
        int vp_slot = -1;
        render::ScissorRect vp_frame {};
        for (const auto& dc : curr.commands) {
            const render::ScissorRect* sc = nullptr;
            int slot = -1;
            if (dc.kind == render::CommandKind::StaticMesh && curr.static_meshes[dc.index].head >= 0) {
                sc = &curr.static_meshes[dc.index].scissor;
                slot = curr.static_meshes[dc.index].head;
            }
            else if (dc.kind == render::CommandKind::SkinnedMesh && curr.skinned_meshes[dc.index].head >= 0) {
                sc = &curr.skinned_meshes[dc.index].scissor;
                slot = curr.skinned_meshes[dc.index].head;
            }
            if (!sc || slot >= static_cast<int>(kHeadSlots) || sc->x1 <= sc->x0 || sc->y1 <= sc->y0) {
                continue;
            }
            head_frame = *sc;
            head_slot = slot;
            if (slot != vp_slot || std::memcmp(&vp_frame, sc, sizeof vp_frame) != 0) {
                const float t = static_cast<float>(kHeadSize);
                float kx = t / (sc->x1 - sc->x0), ky = t / (sc->y1 - sc->y0);
                VkViewport hvp { slot * t - sc->x0 * kx, -sc->y0 * ky, curr.screen_w * kx, curr.screen_h * ky, 0, 1 };
                vkCmdSetViewport(cmd, 0, 1, &hvp);
                vp_slot = slot;
                vp_frame = *sc;
            }
            if (dc.kind == render::CommandKind::StaticMesh) {
                draw_static(dc);
            }
            else {
                draw_skinned(dc);
            }
            head_drawn_[slot] = heads_frame_;
        }
        heads_pass = false;
        vkCmdEndRenderPass(cmd);
        bound = {};
        transition_color(cmd, heads_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    // UI mods' map picture: the map layer's prims again, alone, into their own square.
    if (curr.has_map && ui_vbo.buffer && fb_map_ && render::map_wanted()) {
        const render::ScissorRect& m = curr.map_rect;
        float kx = static_cast<float>(kMapSize) / std::max(1, m.x1 - m.x0), ky = static_cast<float>(kMapSize) / std::max(1, m.y1 - m.y0);
        map_vp = { -m.x0 * kx, -m.y0 * ky, curr.screen_w * kx, curr.screen_h * ky, 0, 1 };
        VkClearValue clears[2] {};
        clears[0].color = {{ 0, 0, 0, 0 }};
        clears[1].depthStencil = { 0.0f, 0 };
        VkRenderPassBeginInfo bi { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, rp_scene_single_, fb_map_, { {}, { kMapSize, kMapSize } }, 2u, clears };
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &map_vp);
        for (const auto& dc : curr.commands) {
            if (dc.kind != render::CommandKind::DynamicPrim) continue;
            const auto& dp = curr.dynamic_prims[dc.index];
            if (dp.map && dp.vert_count && dp.mat.fb_sample == 0) draw_dyn(dp, dc.index, true);
        }
        vkCmdEndRenderPass(cmd);
        transition_color(cmd, map_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        map_drawn_ = true;
    }

    stats_.render_w = scene_w_; stats_.render_h = scene_h_;
    stats_.msaa_samples = static_cast<int>(scene_samples_);
    stats_.draw_calls = draws; stats_.static_draws = st_draws; stats_.skinned_draws = sk_draws; stats_.shadow_draws = sh_draws; stats_.ui_draws = ui_draws;
    stats_.cached_static_meshes = assets_.cached_static_count(); stats_.cached_skinned_meshes = assets_.cached_skinned_count();
    stats_.cached_textures = assets_.cached_texture_count(); stats_.tex_vram_bytes = assets_.texture_vram_bytes();
}

bool Renderer::render_scene(uint32_t window_w, uint32_t window_h, const render::FramePair& pair, float interp_alpha,
    bool fixed_aspect, float fixed_aspect_ratio, const std::function<void(VkCommandBuffer)>& draw_imgui)
{
    if (!initialized_ || headless_ || !pair.curr) return false;
    // IMOQ_PERF_LOG: once a second, frames presented and new game frames drawn among them (a
    // window keeping its picture: no presents, or presents of the same game frame)
    static const bool perf_log = std::getenv("IMOQ_PERF_LOG") != nullptr;
    if (perf_log) {
        extern uint64_t g_vk_presents;
        static const void* last_frame;
        static uint64_t calls, fresh, last_presents;
        static auto t0 = std::chrono::steady_clock::now();
        calls++;
        if (static_cast<const void*>(pair.curr.get()) != last_frame) {
            last_frame = pair.curr.get();
            fresh++;
        }
        auto t = std::chrono::steady_clock::now();
        if (t - t0 >= std::chrono::seconds(1)) {
            ps2_log("[vk] %llu presents, %llu draws, %llu new game frames", static_cast<unsigned long long>(g_vk_presents - last_presents),
                static_cast<unsigned long long>(calls), static_cast<unsigned long long>(fresh));
            last_presents = g_vk_presents;
            calls = fresh = 0;
            t0 = t;
        }
    }
    host::RenderSettings s = host::settings::get();
    uint32_t fi = 0, img_idx = 0; VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (!swapchain_.begin_frame(window_w, window_h, s.vsync, fi, img_idx, cmd)) return false;

    frame_counter_++;
    staging_.reset(fi);
    vkResetDescriptorPool(ctx_.device(), frame_pools_[fi], 0);
    assets_.begin_frame(fi, frame_counter_);

    VkExtent2D swap_ext = swapchain_.extent();
    uint32_t rw = 0, rh = 0;
    compute_render_resolution(swap_ext.width, swap_ext.height, fixed_aspect, s, rw, rh);
    VkSampleCountFlagBits samples = (s.msaa_samples >= 4) ? VK_SAMPLE_COUNT_4_BIT : (s.msaa_samples >= 2) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    if (!ensure_scene_targets(rw, rh, samples)) { swapchain_.end_frame(fi, img_idx); return false; }

    record_scene_commands(cmd, fi, pair, interp_alpha, s);

    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    run_present_pass(cmd, fi, img_idx, scene_color_1x_.view, scene_w_, scene_h_, fixed_aspect, fixed_aspect_ratio, s, draw_imgui);
    transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    ReadbackBuf rb {};
    bool want_shot = !pending_screenshot_.empty();
    bool has_rb = want_shot && record_swapchain_readback(cmd, img_idx, rb);
    swapchain_.end_frame(fi, img_idx);

    if (want_shot) {
        std::string path = std::move(pending_screenshot_);
        pending_screenshot_.clear();
        if (has_rb) finish_readback(rb, path);
        else save_image_bmp(scene_color_1x_.image, scene_w_, scene_h_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, path);
    }

    stats_.swap_w = swap_ext.width; stats_.swap_h = swap_ext.height;

    // Pipelines made during play go to the cache file a few seconds after the last new one, not only
    // at a clean exit: after a crash, or when the game is closed some other way, the next launch made
    // them again mid-frame (up to a few milliseconds each).
    size_t made = mesh_pipelines_.size() + ui_pipelines_.size();
    if (made != pipelines_saved_) {
        auto now = std::chrono::steady_clock::now();
        if (made != pipelines_seen_) {
            pipelines_seen_ = made;
            pipelines_new_at_ = now;
        }
        else if (now - pipelines_new_at_ > std::chrono::seconds(5)) {
            ctx_.save_pipeline_cache();
            save_pipeline_keys();
            pipelines_saved_ = made;
        }
    }
    return true;
}

bool Renderer::render_scene_offscreen(const render::FramePair& pair, std::vector<uint32_t>* out_rgba, int& out_w, int& out_h)
{
    if (!initialized_ || !pair.curr || !off_cmd_pool_) return false;
    host::RenderSettings s = host::settings::get();
    s.interpolation = false;

    uint32_t scale = (s.resolution_mode == host::ResolutionMode::Ps2Multiple) ? static_cast<uint32_t>(std::clamp(s.ps2_scale, 1, 8)) : 1u;
    uint32_t rw = static_cast<uint32_t>(std::max(1, pair.curr->screen_w)) * scale;
    uint32_t rh = static_cast<uint32_t>(std::max(1, pair.curr->screen_h)) * scale;
    VkSampleCountFlagBits samples = (s.msaa_samples >= 4) ? VK_SAMPLE_COUNT_4_BIT : (s.msaa_samples >= 2) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    if (!ensure_scene_targets(rw, rh, samples)) return false;

    VkDevice dev = ctx_.device();
    vkResetFences(dev, 1, &off_fence_);
    vkResetCommandPool(dev, off_cmd_pool_, 0);
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (vkBeginCommandBuffer(off_cmd_, &bi) != VK_SUCCESS) return false;

    frame_counter_++;
    staging_.reset(0);
    vkResetDescriptorPool(dev, frame_pools_[0], 0);
    assets_.begin_frame(0, frame_counter_);

    record_scene_commands(off_cmd_, 0, pair, 1.0f, s);

    ReadbackBuf rb {};
    bool do_read = out_rgba && create_readback(scene_w_, scene_h_, VK_FORMAT_R8G8B8A8_UNORM, rb);
    if (do_read) {
        transition_color(off_cmd_, scene_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy cp { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { scene_w_, scene_h_, 1 } };
        vkCmdCopyImageToBuffer(off_cmd_, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &cp);
        transition_color(off_cmd_, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }

    if (vkEndCommandBuffer(off_cmd_) != VK_SUCCESS) {
        if (rb.buf) vmaDestroyBuffer(ctx_.allocator(), rb.buf, rb.alloc);
        return false;
    }
    VkSubmitInfo si { VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &off_cmd_, 0, nullptr };
    {
        std::lock_guard<std::mutex> lock(ctx_.queue_mutex());
        if (vkQueueSubmit(ctx_.graphics_queue(), 1, &si, off_fence_) != VK_SUCCESS) {
            if (rb.buf) vmaDestroyBuffer(ctx_.allocator(), rb.buf, rb.alloc);
            return false;
        }
    }
    vkWaitForFences(dev, 1, &off_fence_, VK_TRUE, UINT64_MAX);

    out_w = static_cast<int>(scene_w_); out_h = static_cast<int>(scene_h_);
    if (do_read) {
        VkDeviceSize bytes = static_cast<VkDeviceSize>(rb.w) * rb.h * 4;
        vmaInvalidateAllocation(ctx_.allocator(), rb.alloc, 0, bytes);
        out_rgba->resize(static_cast<size_t>(rb.w) * rb.h);
        if (rb.mapped) std::memcpy(out_rgba->data(), rb.mapped, static_cast<size_t>(bytes));
        vmaDestroyBuffer(ctx_.allocator(), rb.buf, rb.alloc);
    }
    return true;
}

bool Renderer::read_scene_rgba(std::vector<uint32_t>& out_rgba, int& out_w, int& out_h)
{
    if (!initialized_ || !scene_color_1x_.image || !scene_w_ || !scene_h_) return false;
    ReadbackBuf rb {};
    if (!create_readback(scene_w_, scene_h_, VK_FORMAT_R8G8B8A8_UNORM, rb)) return false;
    vkDeviceWaitIdle(ctx_.device());
    ctx_.submit_immediate([&](VkCommandBuffer c) {
        transition_color(c, scene_color_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy cp { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { scene_w_, scene_h_, 1 } };
        vkCmdCopyImageToBuffer(c, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &cp);
        transition_color(c, scene_color_1x_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    });
    VkDeviceSize bytes = static_cast<VkDeviceSize>(rb.w) * rb.h * 4;
    vmaInvalidateAllocation(ctx_.allocator(), rb.alloc, 0, bytes);
    out_rgba.resize(static_cast<size_t>(rb.w) * rb.h);
    if (rb.mapped) std::memcpy(out_rgba.data(), rb.mapped, static_cast<size_t>(bytes));
    out_w = static_cast<int>(rb.w); out_h = static_cast<int>(rb.h);
    vmaDestroyBuffer(ctx_.allocator(), rb.buf, rb.alloc);
    return true;
}

bool Renderer::create_readback(uint32_t w, uint32_t h, VkFormat fmt, ReadbackBuf& out)
{
    out = {};
    VkBufferCreateInfo bci { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bci.size = static_cast<VkDeviceSize>(w) * h * 4; bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo aci {}; aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info {};
    if (vmaCreateBuffer(ctx_.allocator(), &bci, &aci, &out.buf, &out.alloc, &info) != VK_SUCCESS) return false;
    out.mapped = info.pMappedData; out.w = w; out.h = h; out.fmt = fmt;
    return true;
}

bool Renderer::record_swapchain_readback(VkCommandBuffer cmd, uint32_t image_index, ReadbackBuf& out)
{
    VkExtent2D ext = swapchain_.extent();
    VkImage img = swapchain_.image(image_index);
    if (!swapchain_.supports_transfer_src() || !img || !ext.width || !ext.height) return false;
    if (!create_readback(ext.width, ext.height, swapchain_.format(), out)) return false;

    transition_color(cmd, img, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy cp { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { ext.width, ext.height, 1 } };
    vkCmdCopyImageToBuffer(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.buf, 1, &cp);
    transition_color(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    return true;
}

void Renderer::finish_readback(ReadbackBuf& rb, const std::string& path)
{
    if (!rb.buf) return;
    vkDeviceWaitIdle(ctx_.device());
    vmaInvalidateAllocation(ctx_.allocator(), rb.alloc, 0, static_cast<VkDeviceSize>(rb.w) * rb.h * 4);
#ifdef IMOQ_VK_SDL
    if (rb.mapped) {
        bool bgra = (rb.fmt == VK_FORMAT_B8G8R8A8_UNORM || rb.fmt == VK_FORMAT_B8G8R8A8_SRGB);
        if (SDL_Surface* surf = SDL_CreateSurfaceFrom(static_cast<int>(rb.w), static_cast<int>(rb.h),
                bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32, rb.mapped, static_cast<int>(rb.w * 4))) {
            SDL_SaveBMP(surf, path.c_str());
            SDL_DestroySurface(surf);
        }
    }
#else
    (void)path;
#endif
    vmaDestroyBuffer(ctx_.allocator(), rb.buf, rb.alloc);
    rb = {};
}

void Renderer::save_image_bmp(VkImage img, uint32_t w, uint32_t h, VkImageLayout cur_layout, const std::string& path)
{
    ReadbackBuf rb {};
    if (!img || !w || !h || !create_readback(w, h, VK_FORMAT_R8G8B8A8_UNORM, rb)) return;
    vkDeviceWaitIdle(ctx_.device());
    ctx_.submit_immediate([&](VkCommandBuffer c) {
        transition_color(c, img, cur_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy cp { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { w, h, 1 } };
        vkCmdCopyImageToBuffer(c, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &cp);
        transition_color(c, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, cur_layout);
    });
    finish_readback(rb, path);
}

} // namespace vk
