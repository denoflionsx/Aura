#include "vk/vk_renderer.h"
#include "vk/shaders/lighting_constants.h"

#include "include/pc_timestep.h"
#include "include/pc_vk_render.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"

#ifdef IMOQ_VK_SDL
#include <SDL3/SDL.h>
#endif

#include "vk_shaders.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstring>
#include <vector>

namespace vk {

namespace {

struct BloomPush { float invSrc[2], threshold, knee, tint[4]; };
struct UberPush {
    float invScene[2], invVol[2], invDof[2], invShafts[2];
    float sunRimDir[4];
    float sunRimColor[4];
    float cameraProj[2];
    int32_t sceneSize[2];
    float bloomStrength, focusZ, farZ, maxRadius, dofStrength, projA, projB;
    int32_t dofMode;
};
static_assert(sizeof(BloomPush) == 32);
static_assert(sizeof(UberPush) == 112);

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

void layout_stage_access(VkImageLayout l, VkPipelineStageFlags& stage, VkAccessFlags& access)
{
    switch (l) {
    case VK_IMAGE_LAYOUT_UNDEFINED:                stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; access = 0; break;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        access = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; access = VK_ACCESS_SHADER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:     stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_READ_BIT; break;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:     stage = VK_PIPELINE_STAGE_TRANSFER_BIT; access = VK_ACCESS_TRANSFER_WRITE_BIT; break;
    case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:          stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT; access = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; break;
    default:                                       stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; access = 0; break;
    }
}

void Write_Mesh_Set(VkDevice device, VkDescriptorSet set, const VkDescriptorBufferInfo buffers[5])
{
    const VkWriteDescriptorSet writes[] {
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, buffers },
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, nullptr, buffers + 1 },
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 2, 0, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, buffers + 2 },
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 4, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, buffers + 4 }
    };
    vkUpdateDescriptorSets(device, std::size(writes), writes, 0, nullptr);
}

} // namespace

bool Renderer::Outside_View(const render::Mat4& matrix, const CachedStaticMesh& mesh, float padding)
{
    for (const auto& bounds : mesh.Bounds) {
        bool outside = false;
        for (int plane = 0; plane < 4; ++plane) {
            const int row = plane / 2;
            const float sign = (plane & 1) ? -1.0f : 1.0f;
            float distance = matrix[15] + sign * matrix[12 + row];
            for (int axis = 0; axis < 3; ++axis) {
                const float scale = matrix[axis * 4 + 3] + sign * matrix[axis * 4 + row];
                distance += scale * (scale > 0.0f ? bounds.High[axis] : bounds.Low[axis]);
            }
            if (distance < -padding) {
                outside = true;
                break;
            }
        }
        if (!outside) {
            return false;
        }
    }
    return !mesh.Bounds.empty();
}

Renderer::~Renderer() { shutdown(); }

bool Renderer::init(SDL_Window* window, uint32_t window_w, uint32_t window_h)
{
    if (initialized_) return true;
    headless_ = (window == nullptr);
    host::RenderSettings s = host::settings::get();
    if (!ctx_.init(window) || (!headless_ && !swapchain_.init(ctx_, window_w, window_h, s.vsync))
        || !staging_.init(ctx_) || !assets_.init(ctx_, staging_, !headless_)) {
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

    if (!dummy_ssbo_.Create(ctx_.allocator(), 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) {
        shutdown();
        return false;
    }

    ubo_align_ = std::max<VkDeviceSize>(256, ctx_.properties().limits.minUniformBufferOffsetAlignment);
    ssbo_align_ = std::max<VkDeviceSize>(64, ctx_.properties().limits.minStorageBufferOffsetAlignment);

    requested_scene_ = {};
    sample_counts_ = ctx_.Scene_Sample_Counts();
    const bool ready = create_descriptor_layouts_and_pools() && create_render_passes()
        && (headless_ || create_ambient_resources()) && create_pipelines() && Prepare_Pipelines(window);
    for (auto& module : shaders_) {
        vkDestroyShaderModule(ctx_.device(), module, nullptr);
        module = VK_NULL_HANDLE;
    }
    if (!ready) {
        shutdown();
        return false;
    }

    assets_.set_destroy_callbacks(
        [this](VkImageView v) { erase_tex_sets(v); },
        [this](VkBuffer b) { erase_skinned_sets(b); });

    host::settings::Set_Lighting_Default(ctx_.driver_id() == VK_DRIVER_ID_MESA_TURNIP ? host::LightingQuality::Low : host::LightingQuality::High);
    if (headless_) {
        ctx_.save_pipeline_cache();
    }
    else {
        Ensure_Window_Targets(host::settings::get(), false);
    }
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
    Destroy_Lighting();
    lighting_quality_ = 0;
    Destroy_Lighting_Pipelines();
    destroy_scene_targets();
    Destroy_Picture_Targets();
    destroy_target(rgba_up_rt_);

    auto release = [&](auto destroy, auto& handle) {
        if (handle) {
            destroy(dev, handle, nullptr);
            handle = VK_NULL_HANDLE;
        }
    };

    destroy_target(amb_down_rt_);
    destroy_target(amb_ping_rt_);

    for (auto& entry : draw_pipelines_) {
        release(vkDestroyPipeline, entry.second);
    }
    draw_pipelines_.clear();
    for (auto& pass : passes_) {
        release(vkDestroyPipeline, pass.ShadowVolume);
        release(vkDestroyPipeline, pass.ShadowComposite);
        for (auto& pipe : pass.Reflex) {
            release(vkDestroyPipeline, pipe);
        }
        release(vkDestroyRenderPass, pass.Clear);
        release(vkDestroyRenderPass, pass.Load);
        release(vkDestroyRenderPass, pass.Single);
    }
    release(vkDestroyRenderPass, rp_menu_3d_clear_depth_);
    for (auto& pipe : post_pipelines_) {
        release(vkDestroyPipeline, pipe);
    }
    for (auto& group : pipe_post_reflex_) {
        for (auto& pipe : group) {
            release(vkDestroyPipeline, pipe);
        }
    }
    for (auto* pipe : { &pipe_dof_coc_, &pipe_dof_bokeh_, &pipe_dof_paint_, &pipe_dof_comp_, &pipe_bloom_prefilter_, &pipe_bloom_down_, &pipe_bloom_up_,
            &pipe_post_noise_, &pipe_post_invert_, &pipe_amb_down_, &pipe_amb_blur_, &pipe_present_ }) {
        release(vkDestroyPipeline, *pipe);
    }

    for (auto* pass : { &rp_post_1x_, &rp_post_1x_blend_, &rp_rgba16f_, &rp_bloom_down_, &rp_bloom_up_ }) {
        release(vkDestroyRenderPass, *pass);
    }
    for (auto* layout : { &pl_mesh_, &pl_ui_, &pl_shadow_vol_, &pl_dof_, &pl_post_, &pl_bloom_, &pl_uber_, &pl_grass_draw_, &pl_ambient_, &pl_present_ }) {
        release(vkDestroyPipelineLayout, *layout);
    }
    for (auto* layout : { &set_layout_mesh_ubo_, &lighting_layout_, &set_layout_bloom_, &set_layout_uber_, &set_layout_grass_draw_ }) {
        release(vkDestroyDescriptorSetLayout, *layout);
    }
    for (auto& layout : set_layout_tex_) {
        release(vkDestroyDescriptorSetLayout, layout);
    }

    tex_desc_cache_.clear();
    for (auto& cache : skinned_desc_cache_) {
        cache.clear();
    }
    std::fill_n(static_mesh_sets_, kMaxFramesInFlight, VK_NULL_HANDLE);
    release(vkDestroyDescriptorPool, tex_desc_pool_);
    release(vkDestroyDescriptorPool, mesh_desc_pool_);
    for (auto& pool : frame_pools_) {
        release(vkDestroyDescriptorPool, pool);
    }
    release(vkDestroyDescriptorPool, imgui_pool_);
    release(vkDestroyFence, off_fence_);
    release(vkDestroyCommandPool, off_cmd_pool_);
    off_cmd_ = VK_NULL_HANDLE;
    dummy_ssbo_.Destroy(ctx_.allocator());

    assets_.shutdown();
    staging_.shutdown();
    if (!headless_) {
        swapchain_.shutdown();
    }
    ctx_.shutdown();
    requested_scene_ = {};
    initialized_ = headless_ = false;
}

bool Renderer::create_descriptor_layouts_and_pools()
{
    VkDevice dev = ctx_.device();
    auto layout = [&](VkDescriptorSetLayout& target, const auto& bindings, uint32_t count = 0) {
        if (!count) {
            count = static_cast<uint32_t>(std::size(bindings));
        }
        VkDescriptorSetLayoutCreateInfo info { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, count, bindings };
        return vkCreateDescriptorSetLayout(dev, &info, nullptr, &target) == VK_SUCCESS;
    };
    constexpr VkShaderStageFlags vertex = VK_SHADER_STAGE_VERTEX_BIT;
    constexpr VkShaderStageFlags fragment = VK_SHADER_STAGE_FRAGMENT_BIT;
    constexpr auto sampler = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorSetLayoutBinding mesh[] {
        { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, vertex | fragment },
        { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, vertex },
        { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, vertex },
        { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, vertex },
        { 4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, vertex | fragment }
    };
    VkDescriptorSetLayoutBinding lighting[13] {
        { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, vertex | fragment },
        { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, fragment }
    };
    for (uint32_t index = 2; index < std::size(lighting); ++index) {
        lighting[index] = { index, sampler, 1, fragment };
    }
    VkDescriptorSetLayoutBinding grass[9] {
        { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, vertex },
        { 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, vertex }
    };
    for (uint32_t index = 2; index < std::size(grass); ++index) {
        grass[index] = { index, sampler, 1, index == 8 ? fragment : vertex };
    }
    const VkDescriptorSetLayoutBinding bloom[] {
        { 0, sampler, 1, fragment }, { 1, sampler, 1, fragment },
        { 2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, fragment }
    };
    VkDescriptorSetLayoutBinding composite[8];
    for (uint32_t index = 0; index < 7; ++index) {
        composite[index] = { index, sampler, 1, fragment };
    }
    composite[7] = { 7, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, fragment };
    if (!layout(set_layout_mesh_ubo_, mesh) || !layout(lighting_layout_, lighting) || !layout(set_layout_grass_draw_, grass) ||
        !layout(set_layout_bloom_, bloom) || !layout(set_layout_uber_, composite)) {
        return false;
    }
    for (uint32_t index = 0; index < std::size(set_layout_tex_); ++index) {
        if (!layout(set_layout_tex_[index], composite, index + 1)) {
            return false;
        }
    }

    VkDescriptorPoolSize fsizes[] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 8192 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 4096 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8192 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 256 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 64 },
    };
    VkDescriptorPoolCreateInfo pci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 8192, static_cast<uint32_t>(std::size(fsizes)), fsizes };
    for (auto& pool : frame_pools_) if (vkCreateDescriptorPool(dev, &pci, nullptr, &pool) != VK_SUCCESS) return false;

    VkDescriptorPoolSize tsz { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096 };
    VkDescriptorPoolCreateInfo tpci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 4096, 1, &tsz };
    if (vkCreateDescriptorPool(dev, &tpci, nullptr, &tex_desc_pool_) != VK_SUCCESS) return false;

    VkDescriptorPoolSize msizes[] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2048 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1024 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2048 },
    };
    VkDescriptorPoolCreateInfo mpci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 1024, 3, msizes };
    if (vkCreateDescriptorPool(dev, &mpci, nullptr, &mesh_desc_pool_) != VK_SUCCESS) return false;

    for (uint32_t index = 0; index < kMaxFramesInFlight; ++index) {
        static_mesh_sets_[index] = Allocate_Set(mesh_desc_pool_, set_layout_mesh_ubo_);
        if (!static_mesh_sets_[index]) {
            return false;
        }
        Write_Ring_Mesh_Set(static_mesh_sets_[index], index, nullptr);
    }

    VkDescriptorPoolSize isz { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 128 };
    VkDescriptorPoolCreateInfo ipci { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 128, 1, &isz };
    return vkCreateDescriptorPool(dev, &ipci, nullptr, &imgui_pool_) == VK_SUCCESS;
}

bool Renderer::Create_Color_Pass(VkRenderPass& pass, VkFormat format, VkAttachmentLoadOp load)
{
    VkAttachmentDescription color { 0, format, VK_SAMPLE_COUNT_1_BIT, load,
        VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &ref };
    VkRenderPassCreateInfo info { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &color, 1, &sub };
    return vkCreateRenderPass(ctx_.device(), &info, nullptr, &pass) == VK_SUCCESS;
}

bool Renderer::create_render_passes()
{
    const VkFormat hdr = ctx_.hdr_color_format();
    if (!Create_Color_Pass(rp_post_1x_, VK_FORMAT_R8G8B8A8_UNORM) ||
        !Create_Color_Pass(rp_post_1x_blend_, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_LOAD) ||
        !Create_Color_Pass(rp_rgba16f_, VK_FORMAT_R16G16B16A16_SFLOAT) ||
        !Create_Color_Pass(rp_bloom_down_, hdr) || !Create_Color_Pass(rp_bloom_up_, hdr, VK_ATTACHMENT_LOAD_OP_LOAD)) {
        return false;
    }

    // Keep the composite and UI in one tile pass.
    VkAttachmentReference ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentDescription ucol { 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription usubs[2] = {
        { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &ref, nullptr, nullptr, 0, nullptr },
        { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &ref, nullptr, nullptr, 0, nullptr }
    };
    VkSubpassDependency udeps[2] = {
        { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, VK_DEPENDENCY_BY_REGION_BIT },
        { 0, 1, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
          VK_DEPENDENCY_BY_REGION_BIT }
    };
    VkRenderPassCreateInfo uci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &ucol, 2, usubs, 2, udeps };
    return vkCreateRenderPass(ctx_.device(), &uci, nullptr, &passes_[UberUi].Clear) == VK_SUCCESS;
}

bool Renderer::create_target(RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt,
    VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t depth, VkImageCreateFlags create_flags, uint32_t mips)
{
    VkImageCreateInfo image { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    image.flags = create_flags;
    image.imageType = depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    image.format = fmt;
    image.extent = { w, h, depth };
    image.mipLevels = mips;
    image.arrayLayers = 1;
    image.samples = samples;
    image.usage = usage;
    VmaAllocationCreateInfo allocation {};
    const bool transient = (usage & VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT) != 0u;
    allocation.usage = transient ? VMA_MEMORY_USAGE_GPU_LAZILY_ALLOCATED : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    allocation.flags = transient ? 0u : VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
    VkResult res = vmaCreateImage(ctx_.allocator(), &image, &allocation, &rt.image, &rt.alloc, nullptr);
    if (res != VK_SUCCESS && transient) {
        allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocation.flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
        res = vmaCreateImage(ctx_.allocator(), &image, &allocation, &rt.image, &rt.alloc, nullptr);
    }
    if (res != VK_SUCCESS) {
        return false;
    }

    VkImageViewCreateInfo view { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    view.image = rt.image;
    view.viewType = depth > 1 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
    view.format = fmt;
    view.subresourceRange = { aspect, 0, mips, 0, 1 };
    if (vkCreateImageView(ctx_.device(), &view, nullptr, &rt.view) != VK_SUCCESS) {
        destroy_target(rt);
        return false;
    }
    rt.width = w;
    rt.height = h;
    return true;
}

bool Renderer::Create_Filter_Target(RenderTarget& target, uint32_t width, uint32_t height, VkRenderPass pass, VkFormat format, VkImageUsageFlags extra)
{
    const auto usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extra;
    return create_target(target, width, height, format, VK_SAMPLE_COUNT_1_BIT, usage, VK_IMAGE_ASPECT_COLOR_BIT)
        && create_fb(pass, &target.view, 1, width, height, target.framebuffer);
}

void Renderer::destroy_target(RenderTarget& rt)
{
    if (!ctx_.valid()) {
        return;
    }
    Destroy_Framebuffer(rt.framebuffer);
    erase_tex_sets(rt.view);
    vkDestroyImageView(ctx_.device(), rt.view, nullptr);
    if (rt.image) {
        vmaDestroyImage(ctx_.allocator(), rt.image, rt.alloc);
    }
    rt = {};
}

void Renderer::Destroy_Framebuffer(VkFramebuffer& framebuffer)
{
    if (framebuffer) {
        vkDestroyFramebuffer(ctx_.device(), framebuffer, nullptr);
        framebuffer = VK_NULL_HANDLE;
    }
}

bool Renderer::create_fb(VkRenderPass rp, const VkImageView* views, uint32_t count, uint32_t w, uint32_t h, VkFramebuffer& out)
{
    VkFramebufferCreateInfo ci { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, rp, count, views, w, h, 1 };
    return vkCreateFramebuffer(ctx_.device(), &ci, nullptr, &out) == VK_SUCCESS;
}

bool Renderer::Create_Reflex_Pipelines(ReflexPipelines& pipelines, ReflexSpace space, VkRenderPass pass, VkSampleCountFlagBits samples)
{
    VkPipelineDepthStencilStateCreateInfo depth { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    for (uint8_t index = 0; index < std::size(pipelines); ++index) {
        if (!Create_Fullscreen_Pipeline(SH_POST_REFLEX, pl_post_, pass, index + 1, pipelines[index], space, samples, &depth)) {
            return false;
        }
    }
    return true;
}

bool Renderer::Create_Fullscreen_Pipeline(
    ShaderId shader, VkPipelineLayout layout, VkRenderPass pass, uint8_t blend, VkPipeline& pipeline,
    uint32_t flags, VkSampleCountFlagBits samples, const VkPipelineDepthStencilStateCreateInfo* depth
)
{
    const VkSpecializationMapEntry entry { 0, 0, sizeof(flags) };
    const VkSpecializationInfo spec { 1, &entry, sizeof(flags), &flags };
    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[SH_FULLSCREEN_VS], "main", nullptr },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[shader], "main", flags ? &spec : nullptr },
    };
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    const auto raster = Rasterization();
    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, samples, VK_FALSE, 1.0f };
    VkPipelineColorBlendAttachmentState cba = make_blend_state(blend);
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
    const VkGraphicsPipelineCreateInfo pci {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, st, &vi, &kTriangles, nullptr, &kViewport, &raster, &ms,
        depth, &cb, &kDynamicViewport, layout, pass
    };
    return vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pci, nullptr, &pipeline) == VK_SUCCESS;
}

void Renderer::destroy_scene_targets()
{
    if (!ctx_.valid()) return;
    VkDevice dev = ctx_.device();
    Destroy_Lighting_Targets();
    for (auto* framebuffer : { &fb_scene_, &fb_scene_1x_, &fb_scene_hdr_, &fb_scene_hdr_1x_,
            &fb_scene_hdr_color_1x_, &fb_ldr_1x_depth_, &fb_uber_ui_, &fb_dof_copy_ }) {
        Destroy_Framebuffer(*framebuffer);
    }
    for (auto& target : bloom_rt_) {
        destroy_target(target);
    }
    for (auto* view : { &scene_depth_only_view_, &scene_stencil_only_view_ }) {
        if (*view) {
            vkDestroyImageView(dev, *view, nullptr);
            *view = VK_NULL_HANDLE;
        }
    }
    for (RenderTarget* t : { &scene_color_msaa_, &scene_color_1x_, &scene_color_copy_, &scene_hdr_msaa_, &scene_hdr_1x_, &scene_hdr_copy_,
            &prev_scene_color_, &tick_scene_color_, &scene_depth_, &scene_depth_1x_, &post_scratch_, &dof_bokeh_rt_ }) {
        destroy_target(*t);
    }
    scene_w_ = scene_h_ = 0;
    prev_scene_valid_ = tick_scene_kept_ = false;
}

void Renderer::Destroy_Picture_Targets()
{
    Destroy_Framebuffer(fb_map_);
    Destroy_Framebuffer(fb_heads_);
    destroy_target(map_depth_);
    destroy_target(heads_depth_);
    destroy_target(map_color_1x_);
    destroy_target(heads_color_1x_);
    heads_kept_ = false;
}

bool Renderer::Ensure_Window_Targets(const host::RenderSettings& settings, bool fixed_aspect)
{
    VkExtent2D swap_ext = swapchain_.extent();
    float rect[4];
    picture_rect(swap_ext.width, swap_ext.height, fixed_aspect, 4.0f / 3.0f, rect);
    const auto width = static_cast<uint32_t>(std::round(swap_ext.width * rect[2]));
    const auto height = static_cast<uint32_t>(std::round(swap_ext.height * rect[3]));
    const auto& limits = ctx_.properties().limits;
    const auto max_width = std::min({ limits.maxImageDimension2D, limits.maxFramebufferWidth, limits.maxViewportDimensions[0] });
    const auto max_height = std::min({ limits.maxImageDimension2D, limits.maxFramebufferHeight, limits.maxViewportDimensions[1] });
    const auto [rw, rh] = host::settings::Render_Size(settings, width, height, max_width, max_height);
    if (!Ensure_Scene_Targets(rw, rh, settings.msaa_samples)) {
        return false;
    }
    Configure_Lighting(settings);
    return true;
}

bool Renderer::Ensure_Scene_Targets(uint32_t w, uint32_t h, int msaa_samples)
{
    auto samples = msaa_samples >= 4 ? VK_SAMPLE_COUNT_4_BIT : msaa_samples >= 2 ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    while (!(sample_counts_ & samples) && samples != VK_SAMPLE_COUNT_1_BIT) {
        samples = static_cast<VkSampleCountFlagBits>(samples >> 1);
    }
    if (requested_scene_.width == w && requested_scene_.height == h && scene_samples_ == samples) {
        return fb_scene_ != VK_NULL_HANDLE;
    }
    if (!w || !h || vkDeviceWaitIdle(ctx_.device()) != VK_SUCCESS) {
        return false;
    }

    destroy_scene_targets();
    requested_scene_ = { w, h };
    scene_samples_ = samples;
    scene_ldr_ = samples == VK_SAMPLE_COUNT_4_BIT ? Ldr4x : samples == VK_SAMPLE_COUNT_2_BIT ? Ldr2x : Ldr1x;
    scene_hdr_ = samples == VK_SAMPLE_COUNT_4_BIT ? Hdr4x : samples == VK_SAMPLE_COUNT_2_BIT ? Hdr2x : Hdr1x;
    vmaSetCurrentFrameIndex(ctx_.allocator(), static_cast<uint32_t>(frame_counter_));
    if (Create_Scene_Targets(w, h, samples)) {
        return true;
    }
    destroy_scene_targets();
    ps2_log("[vk] failed to create %ux%u scene targets (%ux MSAA)", w, h, static_cast<unsigned>(samples));
    if (!headless_ && w > 1 && h > 1) {
        if (Create_Scene_Targets(w / 2, h / 2, samples)) {
            ps2_log("[vk] using %ux%u until render settings change", scene_w_, scene_h_);
            return true;
        }
        destroy_scene_targets();
    }
    return false;
}

bool Renderer::Create_Scene_Targets(uint32_t w, uint32_t h, VkSampleCountFlagBits samples)
{
    VkDevice dev = ctx_.device();
    const auto [hw, hh] = render::Dof_Target_Size(w, h);
    scene_w_ = w;
    scene_h_ = h;
    scene_drawn_ = false;
    const bool msaa = (samples != VK_SAMPLE_COUNT_1_BIT);
    const bool use_msrtss = msaa && ctx_.has_msrtss();
    const bool explicit_msaa = msaa && !use_msrtss;
    const VkFormat ds_fmt = ctx_.depth_stencil_format();
    const VkFormat hdr_fmt = ctx_.hdr_color_format();
    constexpr VkImageUsageFlags kColSamp = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    constexpr VkImageUsageFlags kTransientCol = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    constexpr VkImageUsageFlags kTransientDs = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    const VkImageCreateFlags msrtss_flags = use_msrtss ? VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT : 0u;

    if (!create_target(scene_color_1x_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, msrtss_flags)
        || !create_target(scene_color_copy_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_hdr_1x_, w, h, hdr_fmt, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, msrtss_flags)
        || !create_target(scene_hdr_copy_, w, h, hdr_fmt, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(prev_scene_color_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(tick_scene_color_, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
            kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_depth_, w, h, ds_fmt, explicit_msaa ? samples : VK_SAMPLE_COUNT_1_BIT,
            explicit_msaa ? kTransientDs : (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 1, explicit_msaa ? 0u : msrtss_flags)) return false;

    if (explicit_msaa && (!create_target(scene_color_msaa_, w, h, VK_FORMAT_R8G8B8A8_UNORM, samples, kTransientCol, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_hdr_msaa_, w, h, hdr_fmt, samples, kTransientCol, VK_IMAGE_ASPECT_COLOR_BIT)
        || !create_target(scene_depth_1x_, w, h, ds_fmt, VK_SAMPLE_COUNT_1_BIT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))) return false;

    const RenderTarget& depth_1x = explicit_msaa ? scene_depth_1x_ : scene_depth_;
    VkImageViewCreateInfo dvci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,
        depth_1x.image, VK_IMAGE_VIEW_TYPE_2D, ds_fmt, {}, { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 } };
    VkImageViewCreateInfo svci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,
        depth_1x.image, VK_IMAGE_VIEW_TYPE_2D, ds_fmt, {}, { VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1 } };
    if (vkCreateImageView(dev, &dvci, nullptr, &scene_depth_only_view_) != VK_SUCCESS
        || vkCreateImageView(dev, &svci, nullptr, &scene_stencil_only_view_) != VK_SUCCESS) return false;

    if (!Create_Filter_Target(post_scratch_, hw, hh, rp_rgba16f_, VK_FORMAT_R16G16B16A16_SFLOAT)
        || !Create_Filter_Target(dof_bokeh_rt_, hw, hh, rp_rgba16f_, VK_FORMAT_R16G16B16A16_SFLOAT)) {
        return false;
    }
    for (uint32_t mip = 0; mip < kBloomMips; ++mip) {
        const uint32_t width = std::max(1u, w >> (mip + 1));
        const uint32_t height = std::max(1u, h >> (mip + 1));
        if (!Create_Filter_Target(bloom_rt_[mip], width, height, rp_bloom_down_, hdr_fmt)) {
            return false;
        }
    }

    constexpr auto stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkImageView scene_views[4] = { explicit_msaa ? scene_color_msaa_.view : scene_color_1x_.view, scene_depth_.view, scene_color_1x_.view, scene_depth_1x_.view };
    VkImageView hdr_views[4] = { explicit_msaa ? scene_hdr_msaa_.view : scene_hdr_1x_.view, scene_depth_.view, scene_hdr_1x_.view, scene_depth_1x_.view };
    VkImageView hdr_1x_views[2] = { scene_hdr_1x_.view, depth_1x.view };
    VkImageView ldr_1x_views[2] = { scene_color_1x_.view, depth_1x.view };
    if (!create_fb(passes_[scene_ldr_].Clear, scene_views, explicit_msaa ? 4u : 2u, w, h, fb_scene_)
        || !create_fb(passes_[scene_hdr_].Clear, hdr_views, explicit_msaa ? 4u : 2u, w, h, fb_scene_hdr_)
        || !create_fb(passes_[Hdr1x].Load, hdr_1x_views, 2u, w, h, fb_scene_hdr_1x_)
        || !create_fb(rp_bloom_up_, &scene_hdr_1x_.view, 1u, w, h, fb_scene_hdr_color_1x_)
        || !create_fb(passes_[Ldr1x].Load, ldr_1x_views, 2u, w, h, fb_ldr_1x_depth_)
        || !create_fb(passes_[UberUi].Clear, &scene_color_1x_.view, 1u, w, h, fb_uber_ui_)
        || !create_fb(rp_post_1x_, &scene_color_1x_.view, 1, w, h, fb_scene_1x_)
        || !create_fb(rp_post_1x_, &scene_color_copy_.view, 1, w, h, fb_dof_copy_)) {
        return false;
    }

    const bool first = !fb_map_;
    auto create_picture = [&](uint32_t width, uint32_t height, RenderTarget& color, RenderTarget& depth, VkFramebuffer& framebuffer) {
        constexpr auto aspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        constexpr auto usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        constexpr auto format = VK_FORMAT_R8G8B8A8_UNORM;
        if (!create_target(depth, width, height, ds_fmt, VK_SAMPLE_COUNT_1_BIT, usage, aspects)
            || !create_target(color, width, height, format, VK_SAMPLE_COUNT_1_BIT, kColSamp | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) {
            return false;
        }
        VkImageView views[2] = { color.view, depth.view };
        return create_fb(passes_[Ldr1x].Clear, views, 2u, width, height, framebuffer);
    };
    const bool ready = !first || (create_picture(kMapSize, kMapSize, map_color_1x_, map_depth_, fb_map_)
        && create_picture(kHeadSize * kHeadSlots, kHeadSize, heads_color_1x_, heads_depth_, fb_heads_));
    if (!ready || !ctx_.submit_immediate([&](VkCommandBuffer command) {
        auto clear = [&](VkImage image, float alpha) {
            VkClearColorValue black {{ 0, 0, 0, alpha }};
            VkImageSubresourceRange range { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            transition_color(command, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            vkCmdClearColorImage(command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
            transition_color(command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        };
        clear(scene_color_copy_.image, 1);
        clear(scene_hdr_copy_.image, 1);
        clear(prev_scene_color_.image, 1);
        clear(tick_scene_color_.image, 1);
        if (first) {
            clear(map_color_1x_.image, 0);
            clear(heads_color_1x_.image, 0);
        }
        transition_image(command, depth_1x.image, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, stages, 0, writes);
    })) {
        if (first) {
            Destroy_Picture_Targets();
        }
        return false;
    }
    return true;
}

VkPipelineRasterizationStateCreateInfo Renderer::Rasterization(VkBool32 depth_clamp)
{
    VkPipelineRasterizationStateCreateInfo state { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    state.depthClampEnable = depth_clamp;
    state.polygonMode = VK_POLYGON_MODE_FILL;
    state.cullMode = VK_CULL_MODE_NONE;
    state.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    state.lineWidth = 1.0f;
    return state;
}

bool Renderer::Create_Scene_Pass(ScenePass& pass)
{
    VkDevice dev = ctx_.device();
    const auto samples = pass.Samples;
    const bool msaa = samples != VK_SAMPLE_COUNT_1_BIT;
    const bool explicit_msaa = msaa && !ctx_.has_msrtss();
    const VkFormat color = pass.Hdr ? ctx_.hdr_color_format() : VK_FORMAT_R8G8B8A8_UNORM;
    const VkFormat depth = ctx_.depth_stencil_format();
    constexpr auto color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr auto depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    constexpr auto clear = VK_ATTACHMENT_LOAD_OP_CLEAR;
    constexpr auto load = VK_ATTACHMENT_LOAD_OP_LOAD;
    constexpr auto discard_load = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    constexpr auto store = VK_ATTACHMENT_STORE_OP_STORE;
    constexpr auto discard_store = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    // Shared attachments can still have pending stores from the previous pass.
    constexpr auto stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    constexpr VkAccessFlags access = writes | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;

    auto create = [&](VkRenderPass& result, VkAttachmentLoadOp color_load, VkAttachmentLoadOp depth_load, VkAttachmentStoreOp depth_store) {
        const auto initial_color = color_load == load ? color_layout : VK_IMAGE_LAYOUT_UNDEFINED;
        const auto initial_depth = depth_load == load ? depth_layout : VK_IMAGE_LAYOUT_UNDEFINED;
        if (!msaa) {
            // Vulkan 1.1 devices can use this path without RenderPass2.
            const VkAttachmentDescription attachments[] = {
                { 0, color, samples, color_load, store, discard_load, discard_store, initial_color, color_layout },
                { 0, depth, samples, depth_load, depth_store, depth_load, depth_store, initial_depth, depth_layout }
            };
            const VkAttachmentReference target { 0, color_layout }, stencil { 1, depth_layout };
            const VkSubpassDescription subpass { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &target, nullptr, &stencil };
            const VkSubpassDependency dependency { VK_SUBPASS_EXTERNAL, 0, stages, stages, writes, access, VK_DEPENDENCY_BY_REGION_BIT };
            const VkRenderPassCreateInfo info { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 2, attachments, 1, &subpass, 1, &dependency };
            return vkCreateRenderPass(dev, &info, nullptr, &result) == VK_SUCCESS;
        }

        constexpr auto description = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        constexpr auto reference = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
        constexpr auto aspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        constexpr auto single = VK_SAMPLE_COUNT_1_BIT;
        // Discarding multisample D32S8 can corrupt the resolved depth on NVIDIA.
        const bool keep_depth = ctx_.driver_id() == VK_DRIVER_ID_NVIDIA_PROPRIETARY && depth == VK_FORMAT_D32_SFLOAT_S8_UINT;
        const auto resolved_depth_load = explicit_msaa ? discard_load : depth_load;
        const VkAttachmentDescription2 attachments[] = {
            { description, nullptr, 0, color, samples, clear, discard_store, discard_load, discard_store, VK_IMAGE_LAYOUT_UNDEFINED, color_layout },
            { description, nullptr, 0, depth, samples, clear, keep_depth ? store : discard_store, clear, discard_store, VK_IMAGE_LAYOUT_UNDEFINED, depth_layout },
            { description, nullptr, 0, color, single, explicit_msaa ? discard_load : color_load, store, discard_load, discard_store, initial_color, color_layout },
            { description, nullptr, 0, depth, single, resolved_depth_load, depth_store, resolved_depth_load, depth_store,
              explicit_msaa ? depth_layout : initial_depth, depth_layout }
        };
        const VkAttachmentReference2 target { reference, nullptr, 0, color_layout, VK_IMAGE_ASPECT_COLOR_BIT };
        const VkAttachmentReference2 stencil { reference, nullptr, 1, depth_layout, aspects };
        const VkAttachmentReference2 color_resolve { reference, nullptr, 2, color_layout, VK_IMAGE_ASPECT_COLOR_BIT };
        const VkAttachmentReference2 depth_resolve { reference, nullptr, 3, depth_layout, aspects };
        // The implicit path uses only the two single-sample attachments.
        const VkSubpassDescriptionDepthStencilResolve resolve {
            VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE, nullptr, VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, VK_RESOLVE_MODE_SAMPLE_ZERO_BIT,
            explicit_msaa ? &depth_resolve : nullptr
        };
        const VkMultisampledRenderToSingleSampledInfoEXT multisample {
            VK_STRUCTURE_TYPE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_INFO_EXT, &resolve, VK_TRUE, samples
        };
        VkSubpassDescription2 subpass {
            VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2, &resolve, 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, nullptr, 1, &target, &color_resolve, &stencil
        };
        if (!explicit_msaa) {
            subpass.pNext = &multisample;
            subpass.pResolveAttachments = nullptr;
        }
        const VkSubpassDependency2 dependency {
            VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2, nullptr, VK_SUBPASS_EXTERNAL, 0, stages, stages, writes, access, VK_DEPENDENCY_BY_REGION_BIT, 0
        };
        const VkRenderPassCreateInfo2 info {
            VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2, nullptr, 0, explicit_msaa ? 4u : 2u, explicit_msaa ? attachments : attachments + 2, 1, &subpass, 1, &dependency
        };
        return vkCreateRenderPass2(dev, &info, nullptr, &result) == VK_SUCCESS;
    };

    // After an explicit resolve, drawing always resumes on the 1x target.
    if (!create(pass.Clear, clear, clear, store) || (!explicit_msaa && !create(pass.Load, load, load, store))
        || (!pass.Hdr && !create(pass.Single, clear, clear, discard_store))
        || (!msaa && !pass.Hdr && !create(rp_menu_3d_clear_depth_, load, clear, store))) {
        return false;
    }

    return Create_Shadow_Pipelines(pass)
        && (!pass.Hdr || !ctx_.has_modern_lighting_caps() || Create_Reflex_Pipelines(pass.Reflex, ReflexSrgbToHdr, pass.Clear, samples));
}

bool Renderer::Create_Shadow_Pipelines(ScenePass& pass)
{
    const uint32_t mask = pass.Hdr ? (1u << kShadowBits) - 1u : 0x7fu;
    const VkPipelineShaderStageCreateInfo stages[] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[SH_SHADOW_VOL_VS], "main" },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[SH_SHADOW_VOL_FS], "main" }
    };
    const VkVertexInputBindingDescription binding { 0, sizeof(ShadowVolumeVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    const VkVertexInputAttributeDescription attributes[] = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32_SFLOAT, 12 } };
    const VkPipelineVertexInputStateCreateInfo input { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &binding, 2, attributes };
    const auto raster = Rasterization(ctx_.enabled_features().depthClamp);
    const VkPipelineMultisampleStateCreateInfo samples { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, pass.Samples, VK_FALSE, 1.0f };

    VkPipelineDepthStencilStateCreateInfo volume { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    volume.depthTestEnable = VK_TRUE;
    volume.depthCompareOp = VK_COMPARE_OP_LESS;
    volume.stencilTestEnable = VK_TRUE;
    volume.front = { VK_STENCIL_OP_KEEP, VK_STENCIL_OP_DECREMENT_AND_WRAP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, mask, mask, 0 };
    volume.back = { VK_STENCIL_OP_KEEP, VK_STENCIL_OP_INCREMENT_AND_WRAP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, mask, mask, 0 };
    const VkPipelineColorBlendAttachmentState no_color {};
    const VkPipelineColorBlendStateCreateInfo blend { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &no_color };
    const VkGraphicsPipelineCreateInfo pipeline {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, 2, stages, &input, &kTriangles, nullptr, &kViewport, &raster, &samples,
        &volume, &blend, &kDynamicViewport, pl_shadow_vol_, pass.Clear
    };
    if (vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pipeline, nullptr, &pass.ShadowVolume) != VK_SUCCESS) {
        return false;
    }

    VkPipelineDepthStencilStateCreateInfo composite { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    composite.stencilTestEnable = VK_TRUE;
    composite.front = composite.back = { VK_STENCIL_OP_ZERO, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_ZERO, VK_COMPARE_OP_NOT_EQUAL, mask, mask, 0 };
    return Create_Fullscreen_Pipeline(SH_SHADOW_COMP_FS, pl_post_, pass.Clear, 1, pass.ShadowComposite, 0, pass.Samples, &composite);
}

uint32_t Renderer::Lighting_Features(const host::RenderSettings& settings, bool field)
{
    if (settings.lighting_gi <= host::LightingQuality::Low) {
        return settings.lighting_shadows <= host::LightingQuality::Low ? DrawFeature::Compact : DrawFeature::SimpleProbes;
    }
    return field ? DrawFeature::SimpleProbes : 0u;
}

bool Renderer::Prepare_Pipelines([[maybe_unused]] SDL_Window* window)
{
#ifdef IMOQ_VK_SDL
    const auto start = std::chrono::steady_clock::now();
#endif
    const bool modern = ctx_.has_modern_lighting_caps();
    if (modern) {
        if (!Create_Lighting_Pipelines()) {
            return false;
        }
        for (uint32_t flags = 0; flags < std::size(post_pipelines_); ++flags) {
            if (!(flags & PostFeature::Dof) && (flags & (PostFeature::Painterly | PostFeature::SampleZero))) {
                continue;
            }
            if (!Create_Fullscreen_Pipeline(SH_UBER_POST, pl_uber_, passes_[UberUi].Clear, 0, post_pipelines_[flags], flags)) {
                return false;
            }
        }
    }

    std::vector<decltype(draw_pipelines_)::value_type*> pending;
    auto add = [&](uint32_t key) {
        auto [entry, inserted] = draw_pipelines_.try_emplace(key, VK_NULL_HANDLE);
        if (inserted) {
            pending.push_back(&*entry);
        }
    };
    for (auto pass : { Ldr1x, Hdr1x, Ldr2x, Hdr2x, Ldr4x, Hdr4x, UberUi }) {
        auto& target = passes_[pass];
        if (pass != UberUi) {
            if (!(sample_counts_ & target.Samples)) {
                continue;
            }
            if (!Create_Scene_Pass(target)) {
                return false;
            }
        }
        if (!modern && (target.Hdr || pass == UberUi)) {
            continue;
        }
        const bool light = modern && (target.Hdr || pass == Ldr1x);
        for (uint8_t blend = 0; blend <= 6; ++blend) {
            for (unsigned depth = 0; depth < 3; ++depth) {
                const bool test = depth != 0;
                const bool write = depth == 2;
                if (pass == UberUi && test) {
                    continue;
                }
                add(Draw_Key(DrawType::UiLines, blend, test, write, 0, pass));
                add(Draw_Key(DrawType::UiTriangles, blend, test, write, 0, pass));
                add(Draw_Key(DrawType::UiTriangles, blend, test, write, DrawFeature::Modulate | DrawFeature::NoTest, pass));
                add(Draw_Key(DrawType::UiTriangles, blend, test, write, DrawFeature::Modulate | DrawFeature::NoTest | DrawFeature::SharpEffect, pass));
                if (pass == UberUi) {
                    continue;
                }
                for (auto type : { DrawType::StaticMesh, DrawType::SkinnedMesh }) {
                    auto material = [&](uint32_t features) {
                        // The general shader handles every GS material. Specialize the frequent texture paths.
                        for (uint32_t texture : { 0u, DrawFeature::Modulate, DrawFeature::Modulate | DrawFeature::NoTest }) {
                            add(Draw_Key(type, blend, test, write, features | texture, pass));
                        }
                    };
                    material(0);
                    if (!light || !test) {
                        continue;
                    }
                    for (uint32_t lit : { DrawFeature::Lit, DrawFeature::Lit | DrawFeature::HeightFog }) {
                        material(lit | DrawFeature::FogOnly);
                        if (blend > 1) {
                            continue;
                        }
                        for (uint32_t quality : { 0u, DrawFeature::SimpleProbes, DrawFeature::Compact }) {
                            material(lit | quality);
                            if (type == DrawType::StaticMesh) {
                                material(lit | quality | DrawFeature::Scenery);
                            }
                        }
                        material(lit | DrawFeature::ToonActor);
                        material(lit | DrawFeature::ToonActor | DrawFeature::Compact);
                    }
                }
            }
        }
        if (pass != UberUi) {
            add(Draw_Key(DrawType::StaticMesh, 0, true, true, DrawFeature::DepthOnly, pass));
        }
        if (light) {
            add(Draw_Key(DrawType::StaticMesh, 0, true, true, DrawFeature::CutoutDepth, pass));
            add(Draw_Key(DrawType::SkinnedMesh, 0, true, true, DrawFeature::CutoutDepth, pass));
            for (uint32_t bucket = 0; bucket < kGrassBuckets; ++bucket) {
                add(Draw_Key(DrawType::StaticMesh, 0, true, true, DrawFeature::Grass | (bucket << kGrassBucketShift), pass));
            }
            add(Draw_Key(DrawType::StaticMesh, 1, true, false, DrawFeature::Grass | (kGrassAir << kGrassBucketShift), pass));
        }
    }

    std::atomic<size_t> next { 0 };
    auto compile = [&]([[maybe_unused]] SDL_Window* progress) {
#ifdef IMOQ_VK_SDL
        const std::string title = progress ? SDL_GetWindowTitle(progress) : "";
        auto update = start + std::chrono::milliseconds(400);
#endif
        for (size_t index = next++; index < pending.size(); index = next++) {
            auto& entry = *pending[index];
            entry.second = Create_Draw_Pipeline(entry.first);
#ifdef IMOQ_VK_SDL
            if (progress && std::chrono::steady_clock::now() >= update) {
                SDL_SetWindowTitle(progress, (title + " - Compiling shaders " + std::to_string(index * 100 / pending.size()) + "%").c_str());
                SDL_PumpEvents();
                update = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
            }
#endif
        }
#ifdef IMOQ_VK_SDL
        if (progress) {
            SDL_SetWindowTitle(progress, title.c_str());
        }
#endif
    };
    const auto count = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    std::vector<std::thread> workers;
    for (unsigned index = 1; index < count; ++index) {
        workers.emplace_back(compile, nullptr);
    }
    compile(window);
    for (auto& worker : workers) {
        worker.join();
    }
    for (const auto* entry : pending) {
        if (!entry->second) {
            ps2_log("[vk] Draw pipeline creation failed (0x%x)", entry->first);
            return false;
        }
    }
    return true;
}

bool Renderer::create_ambient_resources()
{
    for (auto* target : { &amb_down_rt_, &amb_ping_rt_ }) {
        if (!Create_Filter_Target(*target, kAmbW, kAmbH, rp_post_1x_, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
            return false;
        }
    }
    return ctx_.submit_immediate([&](VkCommandBuffer cmd) {
        VkClearColorValue black {{ 0, 0, 0, 1 }};
        VkImageSubresourceRange rng { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        for (VkImage img : { amb_down_rt_.image, amb_ping_rt_.image }) {
            transition_color(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
            transition_color(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    });
}

bool Renderer::Load_Shaders()
{
    bool ready = true;
    const auto load = [&](ShaderId id, const auto& code) {
        shaders_[id] = ctx_.create_shader_module(code, sizeof(code));
        if (!shaders_[id]) {
            ps2_log("[vk] failed to create shader module %u", id);
            ready = false;
        }
    };

    load(SH_FULLSCREEN_VS, kVk_fullscreen_vs_main);
    load(SH_PRESENT_FS, kVk_present_fs_main);
    load(SH_AMB_DOWN, kVk_ambient_fs_downsample);
    load(SH_AMB_BLUR, kVk_ambient_fs_blur);
    load(SH_MESH_STATIC_VS, kVk_mesh_vs_static);
    load(SH_SUN_STATIC, kVk_lighting_vs_sun);
    load(SH_MESH_SKINNED_VS, kVk_mesh_vs_skinned);
    load(SH_UI_VS, kVk_ui_vs_main);
    load(SH_MESH_FS_DEPTH, kVk_mesh_fs_depth_fp32);
    load(SH_UI_FS_DEPTH, kVk_ui_fs_depth_fp32);
    load(SH_SHADOW_VOL_VS, kVk_shadow_vs_volume);
    load(SH_SHADOW_VOL_FS, kVk_shadow_fs_volume);
    load(SH_SHADOW_COMP_FS, kVk_post_fx_fs_shadow);
    load(SH_DOF_BOKEH, kVk_dof_fs_bokeh);
    load(SH_DOF_PAINT, kVk_dof_fs_paint);
    load(SH_DOF_COMP, kVk_dof_fs_composite);
    load(SH_POST_NOISE, kVk_post_fx_fs_noise);
    load(SH_POST_INVERT, kVk_post_fx_fs_invert);
    if (!ctx_.has_modern_lighting_caps()) {
        load(SH_MESH_FS, kVk_mesh_fs_main_fp32);
        load(SH_UI_FS, kVk_ui_fs_main_fp32);
        load(SH_DOF_COC, kVk_dof_fs_coc_down_fp32);
        load(SH_POST_REFLEX, kVk_post_fx_fs_reflex_fp32);
        return ready;
    }

    load(SH_MESH_FS, kVk_mesh_fs_main);
    load(SH_UI_FS, kVk_ui_fs_main);
    load(SH_DOF_COC, kVk_dof_fs_coc_down);
    load(SH_POST_REFLEX, kVk_post_fx_fs_reflex);
    load(SH_GRASS_CULL, kVk_grass_cull_cs_cull_grass);
    load(SH_GRASS_VS, kVk_grass_vs_main);
    load(SH_GRASS_FS, kVk_grass_fs_main);
    load(SH_LIT_STATIC, kVk_lighting_vs_static);
    load(SH_LIT_SKINNED, kVk_lighting_vs_skinned);
    load(SH_LIT_FRAGMENT, kVk_lighting_fs_main);
    load(SH_LIT_DEPTH, kVk_lighting_fs_depth);
    load(SH_CUTOUT_DEPTH, kVk_lighting_fs_cutout_depth);
    load(SH_SHADOW_DEPTH, kVk_lighting_fs_shadow_depth);
    load(SH_SUN_SKINNED, kVk_lighting_vs_sun_skinned);
    load(SH_SUN_DYNAMIC, kVk_lighting_vs_sun_dynamic);
    load(SH_SUN_CUTOUT, kVk_lighting_fs_sun_cutout);
    load(SH_CS_BAKE_SURFELS, kVk_lighting_compute_cs_bake_surfels);
    load(SH_CS_BAKE_PROBES, kVk_lighting_compute_cs_bake_probes);
    load(SH_CS_RELIGHT_SURFELS, kVk_lighting_compute_cs_relight_surfels);
    load(SH_CS_BOUNCE_SURFELS, kVk_lighting_compute_cs_bounce_surfels);
    load(SH_CS_GATHER_PROBES, kVk_lighting_compute_cs_gather_probes);
    load(SH_CS_BAKE_SHAFTS, kVk_lighting_compute_cs_bake_shafts);
    load(SH_VOL_HIZ_DOWN, kVk_volumetrics_fs_hiz_down);
    load(SH_VOL_SSILVB, kVk_volumetrics_fs_ssilvb);
    load(SH_VOL_GODRAYS, kVk_volumetrics_fs_godrays);
    load(SH_VOL_BILATERAL, kVk_volumetrics_fs_bilateral);
    load(SH_BLOOM_PREFILTER, kVk_bloom_fs_prefilter);
    load(SH_BLOOM_DOWN, kVk_bloom_fs_down);
    load(SH_BLOOM_UP, kVk_bloom_fs_up);
    load(SH_UBER_POST, kVk_uber_post_fs_uber_post);
    return ready;
}

bool Renderer::create_pipelines()
{
    if (!Load_Shaders()) {
        return false;
    }
    auto make_pl = [&](const VkDescriptorSetLayout* sets, uint32_t count, uint32_t size, VkShaderStageFlags stages, VkPipelineLayout& out) {
        VkPushConstantRange pcr { stages, 0, size };
        VkPipelineLayoutCreateInfo ci { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, count, sets, 1, &pcr };
        return vkCreatePipelineLayout(ctx_.device(), &ci, nullptr, &out) == VK_SUCCESS;
    };
    VkDescriptorSetLayout mesh_sets[] = { set_layout_mesh_ubo_, set_layout_tex_[0], lighting_layout_, set_layout_tex_[0] };
    if (!make_pl(mesh_sets, std::size(mesh_sets), sizeof(render::Mat4) + 16 * sizeof(float), VK_SHADER_STAGE_VERTEX_BIT, pl_mesh_)
        || !make_pl(&set_layout_tex_[0], 1, sizeof(render::UiPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_ui_)
        || !make_pl(nullptr, 0, sizeof(render::ShadowVolumePush), VK_SHADER_STAGE_VERTEX_BIT, pl_shadow_vol_)
        || !make_pl(&set_layout_tex_[2], 1, sizeof(render::DofPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_dof_)
        || !make_pl(&set_layout_tex_[0], 1, sizeof(render::PostPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_post_)
        || !make_pl(&set_layout_bloom_, 1, sizeof(BloomPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_bloom_)
        || !make_pl(&set_layout_uber_, 1, sizeof(UberPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_uber_)
        || !make_pl(&set_layout_grass_draw_, 1, 128u, VK_SHADER_STAGE_VERTEX_BIT, pl_grass_draw_)
        || !make_pl(&set_layout_tex_[0], 1, sizeof(render::AmbientPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_ambient_)
        || !make_pl(&set_layout_tex_[1], 1, sizeof(render::PresentPush), VK_SHADER_STAGE_FRAGMENT_BIT, pl_present_)) {
        return false;
    }

    if (!headless_ && (!Create_Fullscreen_Pipeline(SH_PRESENT_FS, pl_present_, swapchain_.render_pass(), 0, pipe_present_)
        || !Create_Fullscreen_Pipeline(SH_AMB_DOWN, pl_ambient_, rp_post_1x_, 0, pipe_amb_down_)
        || !Create_Fullscreen_Pipeline(SH_AMB_BLUR, pl_ambient_, rp_post_1x_, 0, pipe_amb_blur_))) {
        return false;
    }
    if (ctx_.has_modern_lighting_caps() && (!Create_Fullscreen_Pipeline(SH_BLOOM_PREFILTER, pl_bloom_, rp_bloom_down_, 0, pipe_bloom_prefilter_)
        || !Create_Fullscreen_Pipeline(SH_BLOOM_DOWN, pl_bloom_, rp_bloom_down_, 0, pipe_bloom_down_)
        || !Create_Fullscreen_Pipeline(SH_BLOOM_UP, pl_bloom_, rp_bloom_up_, 2, pipe_bloom_up_)
        || !Create_Reflex_Pipelines(pipe_post_reflex_[ReflexSrgbToHdr], ReflexSrgbToHdr, rp_bloom_up_)
        || !Create_Reflex_Pipelines(pipe_post_reflex_[ReflexHdr], ReflexHdr, rp_bloom_up_))) {
        return false;
    }
    return Create_Fullscreen_Pipeline(SH_DOF_COC, pl_dof_, rp_rgba16f_, 0, pipe_dof_coc_)
        && Create_Fullscreen_Pipeline(SH_DOF_BOKEH, pl_dof_, rp_rgba16f_, 0, pipe_dof_bokeh_)
        && Create_Fullscreen_Pipeline(SH_DOF_PAINT, pl_dof_, rp_post_1x_blend_, 1, pipe_dof_paint_)
        && Create_Fullscreen_Pipeline(SH_DOF_COMP, pl_dof_, rp_post_1x_, 0, pipe_dof_comp_)
        && Create_Reflex_Pipelines(pipe_post_reflex_[ReflexLdr], ReflexLdr, rp_post_1x_blend_)
        && Create_Fullscreen_Pipeline(SH_POST_NOISE, pl_post_, rp_post_1x_blend_, 1, pipe_post_noise_)
        && Create_Fullscreen_Pipeline(SH_POST_INVERT, pl_post_, rp_post_1x_blend_, 1, pipe_post_invert_);
}

bool Renderer::Dynamic_Depth(uint32_t features, TargetPass pass) const
{
    return ctx_.api_version() >= VK_API_VERSION_1_3 && !(features & (DrawFeature::ToonActor | DrawFeature::DepthOnly | DrawFeature::Grass)) && pass != UberUi;
}

uint32_t Renderer::Draw_Key(DrawType type, uint8_t blend_mode, bool depth_test, bool depth_write, uint32_t features, TargetPass pass) const
{
    if (pass == UberUi) {
        depth_test = false;
    }
    depth_write = depth_test && depth_write;
    const bool hdr = passes_[pass].Hdr;
    if (type == DrawType::UiTriangles || type == DrawType::UiLines) {
        if (type == DrawType::UiLines || depth_write || (blend_mode != 1 && blend_mode != 2) || !(features & DrawFeature::NoTest) || !(features & DrawFeature::Modulate)) {
            features = 0;
        }
    }
    else if (!(features & DrawFeature::Grass)) {
        const bool modulated = depth_test && (features & DrawFeature::Modulate) && (!(features & DrawFeature::Lit) || hdr);
        const bool common = (features & DrawFeature::NoTest)
            ? (blend_mode <= 1 && depth_write) || (blend_mode == 2 && !depth_write) || blend_mode == 3
            : blend_mode == 1 || (blend_mode == 0 && (features & DrawFeature::ToonActor) && depth_write);
        if (!modulated || !common) {
            features &= ~(DrawFeature::NoTest | DrawFeature::Modulate);
        }
    }
    if (Dynamic_Depth(features, pass)) {
        depth_test = depth_write = false;
    }
    if (hdr && !(features & DrawFeature::DepthOnly)) {
        features |= DrawFeature::HdrTarget;
        if (blend_mode == 2 || blend_mode == 6) {
            features |= DrawFeature::HdrAdditive;
        }
        else if (blend_mode == 3) {
            features |= DrawFeature::HdrLinearBlend;
        }
        else if (blend_mode == 1) {
            features |= DrawFeature::HdrAlphaBlend;
        }
    }
    return features | (static_cast<uint32_t>(blend_mode) << 18) | (depth_test << 21) | (depth_write << 22)
        | (static_cast<uint32_t>(type) << 24) | (static_cast<uint32_t>(pass) << 26);
}

VkPipeline Renderer::Get_Draw_Pipeline(DrawType type, uint8_t blend_mode, bool depth_test, bool depth_write, uint32_t features, TargetPass pass) const
{
    return draw_pipelines_.at(Draw_Key(type, blend_mode, depth_test, depth_write, features, pass));
}

VkPipeline Renderer::Create_Draw_Pipeline(uint32_t key)
{
    uint32_t features = key & 0x3ffffu;
    uint8_t blend_mode = (key >> 18) & 7u;
    const bool depth_test = key & (1u << 21);
    const bool depth_write = key & (1u << 22);
    const bool write_actor_stencil = depth_write && (features & DrawFeature::ToonActor) && (features & DrawFeature::HdrTarget);
    const auto type = static_cast<DrawType>((key >> 24) & 3u);
    const auto pass = static_cast<TargetPass>(key >> 26);
    const bool skinned = type == DrawType::SkinnedMesh;
    const bool lines = type == DrawType::UiLines;
    const bool ui = lines || type == DrawType::UiTriangles;
    const bool grass = !ui && (features & DrawFeature::Grass);
    const bool lit = !ui && (features & DrawFeature::Lit);
    const bool depth_only = !ui && features == DrawFeature::DepthOnly;
    const bool cutout_depth = features == DrawFeature::CutoutDepth;
    const ShaderId cutout_vertex = skinned ? SH_SUN_SKINNED : SH_SUN_DYNAMIC;
    const ShaderId vertex = depth_only ? SH_SUN_STATIC : cutout_depth ? cutout_vertex : ui ? SH_UI_VS : grass ? SH_GRASS_VS
        : lit ? (skinned ? SH_LIT_SKINNED : SH_LIT_STATIC) : skinned ? SH_MESH_SKINNED_VS : SH_MESH_STATIC_VS;
    const bool explicit_depth = ctx_.discard_keeps_depth() && !(features & DrawFeature::NoTest) && blend_mode <= 3 && !grass && !depth_only;
    ShaderId fragment = cutout_depth ? SH_SUN_CUTOUT : ui ? SH_UI_FS : grass ? SH_GRASS_FS : lit ? SH_LIT_FRAGMENT : SH_MESH_FS;
    if (explicit_depth) {
        fragment = cutout_depth ? SH_CUTOUT_DEPTH : ui ? SH_UI_FS_DEPTH : lit ? SH_LIT_DEPTH : SH_MESH_FS_DEPTH;
        if (!cutout_depth && blend_mode == 0) {
            features |= DrawFeature::Opaque;
            blend_mode = 1;
        }
    }
    const VkSpecializationMapEntry entry { 0, 0, sizeof(features) };
    const VkSpecializationInfo specialization { 1, &entry, sizeof(features), &features };
    const auto* vertex_info = grass || lit ? &specialization : nullptr;
    const auto* fragment_info = cutout_depth ? nullptr : &specialization;
    const VkPipelineShaderStageCreateInfo stages[] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shaders_[vertex], "main", vertex_info },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shaders_[fragment], "main", fragment_info },
    };
    static constexpr VkVertexInputAttributeDescription mesh_attributes[] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24 },
        { 3, 0, VK_FORMAT_R32G32_SFLOAT, 28 },   { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12 },
    };
    static constexpr VkVertexInputAttributeDescription ui_attributes[] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 12 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20 },  { 3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 },
    };
    const uint32_t stride = ui ? sizeof(render::UiVertex) : sizeof(render::StaticVertex);
    const VkVertexInputBindingDescription binding { 0, stride, VK_VERTEX_INPUT_RATE_VERTEX };
    VkPipelineVertexInputStateCreateInfo vi { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    if (!skinned && !grass) {
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = depth_only ? 1 : cutout_depth ? 3 : 4;
        vi.pVertexAttributeDescriptions = ui ? ui_attributes : mesh_attributes;
    }
    auto assembly = kTriangles;
    if (lines) {
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    }
    const auto raster = Rasterization();

    const auto& target = passes_[pass];
    const uint32_t subpass = pass == UberUi ? 1u : 0u;

    VkPipelineMultisampleStateCreateInfo ms { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, target.Samples, VK_FALSE, 1.0f };
    VkPipelineDepthStencilStateCreateInfo ds { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = depth_test;
    ds.depthWriteEnable = depth_write;
    ds.depthCompareOp = grass ? VK_COMPARE_OP_GREATER : VK_COMPARE_OP_GREATER_OR_EQUAL;
    if (write_actor_stencil) {
        ds.stencilTestEnable = VK_TRUE;
        ds.front = ds.back = { VK_STENCIL_OP_KEEP, VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, 0, kInkMax << kShadowBits, 0 };
    }
    VkPipelineColorBlendAttachmentState cba = make_blend_state(blend_mode);
    VkPipelineColorBlendStateCreateInfo cb { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {} };
    VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE };
    const uint32_t count = Dynamic_Depth(features, pass) ? 4u : write_actor_stencil ? 3u : 2u;
    if (write_actor_stencil) {
        dyn[2] = VK_DYNAMIC_STATE_STENCIL_REFERENCE;
    }
    VkPipelineDynamicStateCreateInfo dy { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, count, dyn };
    if (depth_only || cutout_depth) {
        cba.colorWriteMask = 0;
    }
    const VkPipelineLayout layout = ui ? pl_ui_ : grass ? pl_grass_draw_ : pl_mesh_;
    const VkGraphicsPipelineCreateInfo pci {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, nullptr, 0, depth_only ? 1u : 2u, stages, &vi, &assembly, nullptr, &kViewport, &raster, &ms,
        pass == UberUi ? nullptr : &ds, &cb, &dy, layout, target.Clear, subpass
    };

    VkPipeline pipe = VK_NULL_HANDLE;
    vkCreateGraphicsPipelines(ctx_.device(), ctx_.pipeline_cache(), 1, &pci, nullptr, &pipe);
    return pipe;
}

void Renderer::transition_image(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
    VkImageLayout old_l, VkImageLayout new_l,
    VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s, VkAccessFlags src_a, VkAccessFlags dst_a, uint32_t mip)
{
    VkImageMemoryBarrier b { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, src_a, dst_a, old_l, new_l,
        VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img, { aspect, mip, 1, 0, 1 } };
    vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void Renderer::transition_color(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, uint32_t mip)
{
    VkPipelineStageFlags ss, ds; VkAccessFlags sa, da;
    layout_stage_access(old_l, ss, sa);
    layout_stage_access(new_l, ds, da);
    if (new_l == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) { ds = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT; da = 0; }
    transition_image(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, old_l, new_l, ss, ds, sa, da, mip);
}

void Renderer::Copy_Color(VkCommandBuffer command, VkImage source, VkImage destination)
{
    transition_color(command, source, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    transition_color(command, destination, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy region { { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, {}, { scene_w_, scene_h_, 1 } };
    vkCmdCopyImage(command, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    transition_color(command, destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition_color(command, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
}

VkDescriptorSet Renderer::Allocate_Set(VkDescriptorPool pool, VkDescriptorSetLayout layout)
{
    const VkDescriptorSetAllocateInfo info { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 1, &layout };
    VkDescriptorSet set;
    return vkAllocateDescriptorSets(ctx_.device(), &info, &set) == VK_SUCCESS ? set : VK_NULL_HANDLE;
}

VkDescriptorSet Renderer::alloc_frame_set(uint32_t frame_index, VkDescriptorSetLayout layout)
{
    return Allocate_Set(frame_pools_[frame_index], layout);
}

VkDescriptorSet Renderer::get_tex_set(uint32_t frame_index, VkImageView view, VkSampler sampler)
{
    const auto [first, last] = tex_desc_cache_.equal_range(view);
    for (auto entry = first; entry != last; ++entry) {
        if (entry->second.Sampler == sampler) {
            return entry->second.Set;
        }
    }
    const auto layout = set_layout_tex_[0];
    auto set = tex_desc_cache_.size() < 4000 ? Allocate_Set(tex_desc_pool_, layout) : VK_NULL_HANDLE;
    if (set) {
        tex_desc_cache_.emplace(view, TextureSet { sampler, set });
    }
    else {
        set = alloc_frame_set(frame_index, layout);
        if (!set) {
            return VK_NULL_HANDLE;
        }
    }
    const VkDescriptorImageInfo image { sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkWriteDescriptorSet write { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &image };
    vkUpdateDescriptorSets(ctx_.device(), 1, &write, 0, nullptr);
    return set;
}

void Renderer::Write_Ring_Mesh_Set(VkDescriptorSet set, uint32_t frame_index, const CachedSkinnedMesh* mesh)
{
    const auto ring = staging_.ring_buffer(frame_index);
    const VkDescriptorBufferInfo buffers[] {
        { ring, 0, sizeof(DrawUniforms) },
        { ring, 0, StagingRing::kTailGuard },
        (mesh ? mesh->inf_ssbo : dummy_ssbo_).Descriptor(),
        (mesh ? mesh->vert_ssbo : dummy_ssbo_).Descriptor(),
        { ring, 0, sizeof(CameraUniforms) }
    };
    Write_Mesh_Set(ctx_.device(), set, buffers);
}

VkDescriptorSet Renderer::get_skinned_set(uint32_t frame_index, const CachedSkinnedMesh* mesh)
{
    // Influence and vertex buffers are always allocated and retired together.
    const auto key = mesh->inf_ssbo.buffer;
    auto& cache = skinned_desc_cache_[frame_index];
    if (auto entry = cache.find(key); entry != cache.end()) {
        return entry->second;
    }
    auto set = cache.size() < 480 ? Allocate_Set(mesh_desc_pool_, set_layout_mesh_ubo_) : VK_NULL_HANDLE;
    if (set) {
        cache.emplace(key, set);
    }
    else {
        set = alloc_frame_set(frame_index, set_layout_mesh_ubo_);
        if (!set) {
            return VK_NULL_HANDLE;
        }
    }
    Write_Ring_Mesh_Set(set, frame_index, mesh);
    return set;
}

void Renderer::erase_tex_sets(VkImageView view)
{
    const auto [first, last] = tex_desc_cache_.equal_range(view);
    for (auto entry = first; entry != last; ++entry) {
        vkFreeDescriptorSets(ctx_.device(), tex_desc_pool_, 1, &entry->second.Set);
    }
    tex_desc_cache_.erase(first, last);
}

void Renderer::erase_skinned_sets(VkBuffer buffer)
{
    for (auto& cache : skinned_desc_cache_) {
        if (auto entry = cache.find(buffer); entry != cache.end()) {
            vkFreeDescriptorSets(ctx_.device(), mesh_desc_pool_, 1, &entry->second);
            cache.erase(entry);
        }
    }
}

bool Renderer::Bind_Textures(VkCommandBuffer cmd, uint32_t fi, VkPipelineLayout layout, const VkDescriptorImageInfo* images, uint32_t count)
{
    VkDescriptorSet set;
    if (count == 1 && images->imageLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        set = get_tex_set(fi, images->imageView, images->sampler);
        if (!set) {
            return false;
        }
    }
    else {
        set = alloc_frame_set(fi, set_layout_tex_[count - 1]);
        if (!set) {
            return false;
        }
        VkWriteDescriptorSet write { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, count, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, images };
        vkUpdateDescriptorSets(ctx_.device(), 1, &write, 0, nullptr);
    }
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    return true;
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
    float win_a = static_cast<float>(swap_w) / swap_h;
    float want_a = std::clamp(win_a, 4.0f / 3.0f, 4.0f); // (the game's own limits: ps2::active_aspect)
    if (fixed_aspect) want_a = (target_aspect > 0.01f) ? target_aspect : (4.0f / 3.0f);
    else if (s.aspect_mode == host::AspectMode::Ratio16x9) want_a = 16.0f / 9.0f;
    else if (s.aspect_mode == host::AspectMode::Ratio4x3) want_a = 4.0f / 3.0f;

    if (std::fabs(win_a - want_a) < 0.005f) { out_rect[0] = out_rect[1] = 0; out_rect[2] = out_rect[3] = 1; return; }
    if (win_a > want_a) { float w = want_a / win_a; out_rect[0] = 0.5f * (1 - w); out_rect[1] = 0; out_rect[2] = w; out_rect[3] = 1; }
    else { float h = win_a / want_a; out_rect[0] = 0; out_rect[1] = 0.5f * (1 - h); out_rect[2] = 1; out_rect[3] = h; }
}

void Renderer::run_ambient_pass(VkCommandBuffer cmd, uint32_t fi, VkImageView src_view, const host::RenderSettings& s)
{
    VkSampler samp = assets_.linear_clamp_sampler();
    auto step = [&](const RenderTarget& dst, VkPipeline pipe, VkImageView v0, render::AmbientPush pc) {
        VkDescriptorImageInfo ii { samp, v0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        if (!Bind_Textures(cmd, fi, pl_ambient_, &ii, 1)) {
            return;
        }
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        draw_fullscreen(cmd, rp_post_1x_, dst.framebuffer, kAmbW, kAmbH, pipe, pl_ambient_, &pc, sizeof(pc));
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    };

    step(amb_down_rt_, pipe_amb_down_, src_view, { { 1.0f / kAmbW, 1.0f / kAmbH }, 0.0f, 1.25f });
    for (int i = 0; i < 2; i++) {
        float rad = s.ambient_blur * (i == 0 ? 1.2f : 2.0f);
        step(amb_ping_rt_, pipe_amb_blur_, amb_down_rt_.view, { { 1.0f / kAmbW, 0.0f }, rad, 0.0f });
        step(amb_down_rt_, pipe_amb_blur_, amb_ping_rt_.view, { { 0.0f, 1.0f / kAmbH }, rad, 0.0f });
    }
}

void Renderer::Transition_Scene_Depth(VkCommandBuffer command, bool sample)
{
    const bool explicit_msaa = scene_depth_1x_.image != VK_NULL_HANDLE;
    const VkImage image = explicit_msaa ? scene_depth_1x_.image : scene_depth_.image;
    constexpr auto aspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    constexpr auto tests = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    // Depth resolve writes at color output.
    const auto stages = tests | (explicit_msaa ? VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT : 0u);
    const auto writes = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | (explicit_msaa ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : 0u);
    if (sample) {
        transition_image(command, image, aspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
            stages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, writes, VK_ACCESS_SHADER_READ_BIT);
    }
    else {
        transition_image(command, image, aspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, stages, VK_ACCESS_SHADER_READ_BIT, writes | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    }
}

void Renderer::run_dof_pass(VkCommandBuffer cmd, uint32_t fi, render::DofPush pc, VkImageView source, VkFramebuffer target)
{
    // HDR composites in the final post pass with depth already readable.
    const bool hdr = target == VK_NULL_HANDLE;
    pc.SampleZero = (scene_samples_ != VK_SAMPLE_COUNT_1_BIT ? 1u : 0u) | (hdr ? 2u : 0u);
    if (!hdr) {
        Transition_Scene_Depth(cmd, true);
    }

    VkSampler lin = assets_.linear_clamp_sampler(), nst = assets_.nearest_clamp_sampler();
    auto pass = [&](VkRenderPass rp, VkFramebuffer fb, uint32_t w, uint32_t h, VkPipeline pipe, VkImageView c0, VkImageView b2) {
        VkDescriptorImageInfo ii[3] = {
            { lin, c0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { nst, scene_depth_only_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
            { lin, b2, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        };
        if (Bind_Textures(cmd, fi, pl_dof_, ii, 3)) {
            draw_fullscreen(cmd, rp, fb, w, h, pipe, pl_dof_, &pc, sizeof(pc));
        }
    };

    auto filter = [&](const RenderTarget& dst, VkPipeline pipe, VkImageView input) {
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        pass(rp_rgba16f_, dst.framebuffer, dst.width, dst.height, pipe, input, input);
        transition_color(cmd, dst.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return dst.view;
    };
    auto image = filter(post_scratch_, pipe_dof_coc_, source);
    image = filter(dof_bokeh_rt_, pipe_dof_bokeh_, image);
    if (!hdr) {
        if (pc.Mode == host::DofMode::Painterly) {
            transition_color(cmd, scene_color_1x_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            pass(rp_post_1x_blend_, target, scene_w_, scene_h_, pipe_dof_paint_, image, image);
        }
        else {
            pass(rp_post_1x_, target, scene_w_, scene_h_, pipe_dof_comp_, source, image);
        }
        Transition_Scene_Depth(cmd, false);
    }
}

bool Renderer::run_bloom_pass(VkCommandBuffer cmd, uint32_t fi)
{
    const VkDescriptorBufferInfo header = Lighting_Header_Buffer();
    if (scene_w_ < 16 || scene_h_ < 16 || !bloom_rt_[0].view || !header.buffer || !scene_depth_only_view_) {
        return false;
    }

    auto draw = [&](const RenderTarget& source, uint32_t mip, VkPipeline pipeline, BloomPush push) {
        VkDescriptorSet set = alloc_frame_set(fi, set_layout_bloom_);
        if (!set) {
            return false;
        }
        const VkDescriptorImageInfo images[] {
            { assets_.linear_clamp_sampler(), source.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { assets_.nearest_clamp_sampler(), scene_depth_only_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL }
        };
        const VkWriteDescriptorSet writes[] {
            { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, images },
            { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 2, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &header }
        };
        vkUpdateDescriptorSets(ctx_.device(), std::size(writes), writes, 0, nullptr);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_bloom_, 0, 1, &set, 0, nullptr);

        const auto& target = bloom_rt_[mip];
        const bool additive = pipeline == pipe_bloom_up_;
        const auto pass = additive ? rp_bloom_up_ : rp_bloom_down_;
        push.invSrc[0] = 1.0f / static_cast<float>(source.width);
        push.invSrc[1] = 1.0f / static_cast<float>(source.height);
        transition_color(cmd, target.image, additive ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        draw_fullscreen(cmd, pass, target.framebuffer, target.width, target.height, pipeline, pl_bloom_, &push, sizeof(push));
        transition_color(cmd, target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return true;
    };

    bool ready = draw(scene_hdr_1x_, 0, pipe_bloom_prefilter_, { {}, 1.15f, 0.25f, { 1, 1, 1, 1 } });
    for (uint32_t mip = 1; ready && mip < kBloomMips; ++mip) {
        ready = draw(bloom_rt_[mip - 1], mip, pipe_bloom_down_, { {}, 0, 0, { 1, 1, 1, 1 } });
    }
    // The composite samples mip 1. Tint the coarser levels on the way back.
    static constexpr BloomPush halation[] {
        { {}, 0, 0, { 1.05f, 0.97f, 0.92f, 0.50f } },
        { {}, 0, 0, { 1.08f, 0.95f, 0.88f, 0.50f } }
    };
    static_assert(std::size(halation) == kBloomMips - 2);
    for (uint32_t mip = kBloomMips - 2; ready && mip > 0; --mip) {
        ready = draw(bloom_rt_[mip + 1], mip, pipe_bloom_up_, halation[mip - 1]);
    }
    return ready;
}

void Renderer::Composite_Scene(
    VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, const VolOutput& volume,
    const render::DofPush* dof, bool bloom, bool actor_rim
)
{
    VkRect2D full_sc { {}, { scene_w_, scene_h_ } };
    vkCmdSetScissor(cmd, 0, 1, &full_sc);

    VkSampler lin = assets_.linear_clamp_sampler();
    VkSampler nst = assets_.nearest_clamp_sampler();
    VkImageView dummy_view = assets_.white_texture().view;
    VkDescriptorSet uber_ds = alloc_frame_set(fi, set_layout_uber_);
    if (!uber_ds) {
        return;
    }
    VkDescriptorImageInfo infos[8] = {
        { lin, scene_hdr_1x_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { nst, scene_depth_only_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
        { lin, volume.Shafts ? volume.Shafts->view : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lin, bloom ? bloom_rt_[1].view : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lin, dof ? dof_bokeh_rt_.view : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { lin, volume.Ssilvb ? volume.Ssilvb : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { nst, volume.DepthView ? volume.DepthView : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { VK_NULL_HANDLE, scene_stencil_only_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
    };
    const VkWriteDescriptorSet writes[] {
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, uber_ds, 0, 0, 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, infos },
        { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, uber_ds, 7, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &infos[7] }
    };
    vkUpdateDescriptorSets(ctx_.device(), std::size(writes), writes, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_uber_, 0, 1, &uber_ds, 0, nullptr);

    UberPush up {};
    up.invScene[0] = 1.0f / static_cast<float>(scene_w_);
    up.invScene[1] = 1.0f / static_cast<float>(scene_h_);
    up.invVol[0] = volume.Width ? (1.0f / static_cast<float>(volume.Width)) : up.invScene[0];
    up.invVol[1] = volume.Height ? (1.0f / static_cast<float>(volume.Height)) : up.invScene[1];
    if (volume.Shafts) {
        up.invShafts[0] = 1.0f / static_cast<float>(volume.Shafts->width);
        up.invShafts[1] = 1.0f / static_cast<float>(volume.Shafts->height);
    }
    up.bloomStrength = bloom ? 0.065f : 0.0f;
    const uint32_t uber_flags = (volume.Ssilvb ? PostFeature::Contact : 0u) | (dof ? PostFeature::Dof : 0u)
        | (dof && dof->Mode == host::DofMode::Painterly ? PostFeature::Painterly : 0u)
        | (dof && scene_samples_ != VK_SAMPLE_COUNT_1_BIT ? PostFeature::SampleZero : 0u);
    if (dof) {
        std::copy_n(dof->InvRes, 2, up.invDof);
        up.focusZ = dof->FocusZ;
        up.farZ = dof->FarZ;
        up.maxRadius = dof->MaxRadius;
        up.dofStrength = dof->Strength;
        up.projA = dof->ProjA;
        up.projB = dof->ProjB;
        up.dofMode = static_cast<int32_t>(dof->Mode);
    }
    up.sceneSize[0] = static_cast<int32_t>(scene_w_);
    up.sceneSize[1] = static_cast<int32_t>(scene_h_);
    const auto& inverse = ictx_.inverse_view_projection;
    if (inverse[11] > 0.0f) {
        // The inverse projection maps depth to 1 / view Z.
        up.cameraProj[0] = -inverse[15] / inverse[11];
        up.cameraProj[1] = 1.0f / inverse[11];
    }
    if (actor_rim && scene_stencil_only_view_) {
        Lighting_Actor_Rim_Params(curr, up.sunRimDir, up.sunRimColor);
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, post_pipelines_[uber_flags]);
    vkCmdPushConstants(cmd, pl_uber_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(up), &up);
    vkCmdDraw(cmd, 3, 1, 0, 0);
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
    VkDescriptorImageInfo ii[2] = { { lin, src_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, { lin, amb_down_rt_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
    if (!Bind_Textures(cmd, fi, pl_present_, ii, 2)) {
        vkCmdEndRenderPass(cmd);
        return;
    }

    render::PresentPush pc { { rect[0], rect[1], rect[2], rect[3] }, { static_cast<float>(src_w), static_cast<float>(src_h) },
        { ext.width * rect[2], ext.height * rect[3] }, static_cast<int32_t>(s.upscale_filter),
        static_cast<int32_t>(s.fixed_aspect_backdrop), s.ps2_anti_flicker ? 1.0f : 0.0f, s.ambient_brightness };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_present_);
    vkCmdPushConstants(cmd, pl_present_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    if (draw_imgui) draw_imgui(cmd);
    vkCmdEndRenderPass(cmd);
}

void Renderer::Reset_Frame(uint32_t frame_index)
{
    staging_.reset(frame_index);
    vkResetDescriptorPool(ctx_.device(), frame_pools_[frame_index], 0);
    assets_.begin_frame(++frame_counter_);
}

bool Renderer::present_rgba(const uint32_t* pixels, int width, int height, uint32_t window_w, uint32_t window_h,
    float content_aspect, bool force_fixed_aspect, const std::function<void(VkCommandBuffer)>& draw_imgui)
{
    if (!initialized_ || !pixels || width <= 0 || height <= 0) return false;
    host::RenderSettings s = host::settings::get();
    uint32_t fi = 0, img_idx = 0; VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (!swapchain_.begin_frame(window_w, window_h, s.vsync, fi, img_idx, cmd)) return false;

    Reset_Frame(fi);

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

StagingSlice Renderer::Stage_Camera(uint32_t frame_index, const CameraUniforms& camera)
{
    if (last_cam_valid_ && last_cam_slice_.buffer == staging_.ring_buffer(frame_index)
        && std::memcmp(&last_cam_ubo_, &camera, sizeof(camera)) == 0) {
        return last_cam_slice_;
    }
    const auto slice = staging_.alloc(frame_index, sizeof(camera), ubo_align_);
    if (slice.mapped) {
        std::memcpy(slice.mapped, &camera, sizeof(camera));
        last_cam_ubo_ = camera;
        last_cam_slice_ = slice;
        last_cam_valid_ = true;
    }
    return slice;
}

bool Renderer::Bind_Mesh(VkCommandBuffer command, uint32_t frame_index, const DrawUniforms& uniforms, const CameraUniforms& camera,
                         const CachedSkinnedMesh* mesh, const StagingSlice& bones, VkDeviceSize bone_bytes)
{
    const auto upload = staging_.alloc(frame_index, sizeof(uniforms), ubo_align_);
    const auto cam_slice = Stage_Camera(frame_index, camera);
    if (!upload.mapped || !cam_slice.mapped) {
        return false;
    }
    std::memcpy(upload.mapped, &uniforms, sizeof(uniforms));
    const auto ring = staging_.ring_buffer(frame_index);
    uint32_t offsets[3] {};
    VkDescriptorSet set;
    if (upload.buffer == ring && cam_slice.buffer == ring && (!mesh || (bones.buffer == ring && bone_bytes <= StagingRing::kTailGuard))) {
        set = mesh ? get_skinned_set(frame_index, mesh) : static_mesh_sets_[frame_index];
        if (!set) {
            return false;
        }
        offsets[0] = static_cast<uint32_t>(upload.offset);
        offsets[1] = static_cast<uint32_t>(bones.offset);
        offsets[2] = static_cast<uint32_t>(cam_slice.offset);
    }
    else {
        set = alloc_frame_set(frame_index, set_layout_mesh_ubo_);
        if (!set) {
            return false;
        }
        const auto dummy = dummy_ssbo_.Descriptor();
        const VkDescriptorBufferInfo buffers[5] = {
            { upload.buffer, upload.offset, sizeof(uniforms) },
            mesh ? VkDescriptorBufferInfo { bones.buffer, bones.offset, bone_bytes } : dummy,
            mesh ? mesh->inf_ssbo.Descriptor() : dummy,
            mesh ? mesh->vert_ssbo.Descriptor() : dummy,
            { cam_slice.buffer, cam_slice.offset, sizeof(camera) }
        };
        Write_Mesh_Set(ctx_.device(), set, buffers);
    }
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_mesh_, 0, 1, &set, 3, offsets);
    return true;
}

StagingSlice Renderer::Stage_Bones(uint32_t frame_index, const render::RenderFrame& frame, size_t index)
{
    auto& slice = staged_bones_[index];
    if (slice.mapped) {
        return slice;
    }
    static constexpr render::Mat4 identity { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const auto& mesh = frame.skinned_meshes[index];
    const render::Mat4* bones = mesh.bone_count ? &frame.bone_pool[mesh.bone_first] : &identity;
    if (mesh.bone_count && ictx_.enabled) {
        render::resolve_bones(ictx_, mesh, frame, interp_bones_);
        bones = interp_bones_.data();
    }
    const size_t size = std::max(mesh.bone_count, 1u) * sizeof(render::Mat4);
    slice = staging_.alloc(frame_index, size, ssbo_align_);
    if (slice.mapped) {
        std::memcpy(slice.mapped, bones, size);
    }
    return slice;
}

// Quick room changes keep the last picture on screen. Presenting it again would pace each hidden update to vsync.
bool Renderer::Keep_Picture(const render::RenderFrame& frame)
{
    if (!scene_drawn_ || swapchain_.is_dirty() || !pending_screenshot_.empty()) {
        return false;
    }
    assets_.apply_frame_invalidations(frame.frame_id, frame.invalidated_meshes);
    return true;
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

    Reset_Frame(fi);

    VkExtent2D swap_ext = swapchain_.extent();
    if (!Ensure_Window_Targets(s, fixed_aspect)) {
        // Keep the settings UI available even if no scene fits.
        const VkClearValue clear {};
        const VkRenderPassBeginInfo begin {
            VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, swapchain_.render_pass(), swapchain_.framebuffer(img_idx), { {}, swap_ext }, 1, &clear
        };
        vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
        if (draw_imgui) {
            draw_imgui(cmd);
        }
        vkCmdEndRenderPass(cmd);
        return swapchain_.end_frame(fi, img_idx);
    }

    // Recreating scene targets clears scene_drawn_, ending a room transition hold.
    if (render::picture_held() && scene_drawn_) {
        stats_.draw_calls = stats_.static_draws = stats_.skinned_draws = 0;
        stats_.shadow_draws = stats_.ui_draws = 0;
        assets_.apply_frame_invalidations(pair.curr->frame_id, pair.curr->invalidated_meshes);
    }
    else {
        record_scene_commands(cmd, fi, pair, interp_alpha, s);
        scene_drawn_ = true;
    }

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
    if (!Ensure_Scene_Targets(rw, rh, s.msaa_samples)) {
        return false;
    }
    Configure_Lighting(s);

    VkDevice dev = ctx_.device();
    vkResetFences(dev, 1, &off_fence_);
    vkResetCommandPool(dev, off_cmd_pool_, 0);
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (vkBeginCommandBuffer(off_cmd_, &bi) != VK_SUCCESS) return false;

    Reset_Frame(0);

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
