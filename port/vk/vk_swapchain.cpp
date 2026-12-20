// Vulkan swapchain with strict 2-frame-in-flight fence pacing.
#include "vk/vk_swapchain.h"

#include "ps2/ps2_log.h"

#include <algorithm>

namespace vk {

#ifdef __ANDROID__
constexpr bool kRemakeSuboptimal = false; // (every frame is, while the system turns the picture)
#else
constexpr bool kRemakeSuboptimal = true;
#endif

Swapchain::~Swapchain() { shutdown(); }

bool Swapchain::init(Context& ctx, uint32_t width, uint32_t height, bool vsync)
{
    ctx_ = &ctx;
    VkDevice dev = ctx_->device();
    for (auto& f : frames_) {
        VkCommandPoolCreateInfo pci { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
            VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, ctx_->graphics_family() };
        VkCommandBufferAllocateInfo cbai { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, VK_NULL_HANDLE, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
        VkSemaphoreCreateInfo sci { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VkFenceCreateInfo fci { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT };
        if (vkCreateCommandPool(dev, &pci, nullptr, &f.cmd_pool) != VK_SUCCESS
            || ((cbai.commandPool = f.cmd_pool), vkAllocateCommandBuffers(dev, &cbai, &f.cmd) != VK_SUCCESS)
            || vkCreateSemaphore(dev, &sci, nullptr, &f.image_available) != VK_SUCCESS
            || vkCreateFence(dev, &fci, nullptr, &f.in_flight) != VK_SUCCESS) return false;
    }
    return create_swapchain_resources(width, height, vsync);
}

void Swapchain::shutdown()
{
    if (!ctx_ || !ctx_->valid()) return;
    VkDevice dev = ctx_->device();
    vkDeviceWaitIdle(dev);
    destroy_swapchain_resources();
    if (render_pass_) { vkDestroyRenderPass(dev, render_pass_, nullptr); render_pass_ = VK_NULL_HANDLE; }
    for (auto& f : frames_) {
        if (f.in_flight) { vkDestroyFence(dev, f.in_flight, nullptr); f.in_flight = VK_NULL_HANDLE; }
        if (f.image_available) { vkDestroySemaphore(dev, f.image_available, nullptr); f.image_available = VK_NULL_HANDLE; }
        if (f.cmd_pool) { vkDestroyCommandPool(dev, f.cmd_pool, nullptr); f.cmd_pool = VK_NULL_HANDLE; f.cmd = VK_NULL_HANDLE; }
    }
    ctx_ = nullptr;
}

void Swapchain::release()
{
    if (!ctx_ || !ctx_->valid()) return;
    vkDeviceWaitIdle(ctx_->device());
    destroy_swapchain_resources();
}

void Swapchain::destroy_swapchain_resources()
{
    if (!ctx_ || !ctx_->valid()) return;
    VkDevice dev = ctx_->device();
    for (VkFramebuffer fb : framebuffers_) if (fb) vkDestroyFramebuffer(dev, fb, nullptr);
    for (VkImageView iv : views_) if (iv) vkDestroyImageView(dev, iv, nullptr);
    for (VkSemaphore s : render_finished_) if (s) vkDestroySemaphore(dev, s, nullptr);
    framebuffers_.clear(); views_.clear(); render_finished_.clear(); images_.clear();
    if (swapchain_) { vkDestroySwapchainKHR(dev, swapchain_, nullptr); swapchain_ = VK_NULL_HANDLE; }
}

bool Swapchain::create_swapchain_resources(uint32_t width, uint32_t height, bool vsync)
{
    VkPhysicalDevice pd = ctx_->physical_device();
    VkDevice dev = ctx_->device();
    VkSurfaceKHR surf = ctx_->surface();

    VkSurfaceCapabilitiesKHR caps {};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surf, &caps) != VK_SUCCESS) return false;
    extent_ = (caps.currentExtent.width != UINT32_MAX) ? caps.currentExtent
        : VkExtent2D { std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width),
                       std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height) };
    if (!extent_.width || !extent_.height) return false;

    uint32_t fc = 0, mc = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &fc, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fc);
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &fc, fmts.data());
    VkSurfaceFormatKHR chosen = fmts[0];
#ifdef __ANDROID__
    constexpr VkFormat kWanted = VK_FORMAT_R8G8B8A8_UNORM;
#else
    constexpr VkFormat kWanted = VK_FORMAT_B8G8R8A8_UNORM;
#endif
    for (const auto& f : fmts) {
        if (f.format == kWanted && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = f; break; }
    }
    bool format_changed = (!render_pass_ || chosen.format != format_);
    format_ = chosen.format; color_space_ = chosen.colorSpace;

    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surf, &mc, nullptr);
    std::vector<VkPresentModeKHR> modes(mc);
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surf, &mc, modes.data());
    auto has_mode = [&](VkPresentModeKHR m) { return std::find(modes.begin(), modes.end(), m) != modes.end(); };
    vsync_ = vsync;
    // Prefer MAILBOX for VSync: tear-free without blocking the 60 Hz EE vblank loop.
    present_mode_ = vsync
        ? (has_mode(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR
           : has_mode(VK_PRESENT_MODE_FIFO_RELAXED_KHR) ? VK_PRESENT_MODE_FIFO_RELAXED_KHR : VK_PRESENT_MODE_FIFO_KHR)
        : (has_mode(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR
           : has_mode(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR : VK_PRESENT_MODE_FIFO_KHR);

    uint32_t img_count = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount > 0) img_count = std::min(img_count, caps.maxImageCount);
    supports_transfer_src_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;

    // A phone held sideways says its picture is turned: drawn upright, the system turns it.
    VkSurfaceTransformFlagBitsKHR transform = caps.currentTransform;
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
#ifdef __ANDROID__
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & alpha)) alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
#endif

    VkSwapchainKHR old_sc = swapchain_, new_sc = VK_NULL_HANDLE;
    VkSwapchainCreateInfoKHR sci { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, nullptr, 0, surf, img_count, format_, color_space_,
        extent_, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (supports_transfer_src_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u),
        VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, transform, alpha, present_mode_, VK_TRUE, old_sc };
    if (VkResult res = vkCreateSwapchainKHR(dev, &sci, nullptr, &new_sc); res != VK_SUCCESS) {
        ps2_log("[vk] vkCreateSwapchainKHR failed (%d)", static_cast<int>(res));
        return false;
    }

    destroy_swapchain_resources();
    swapchain_ = new_sc;

    uint32_t n = 0;
    vkGetSwapchainImagesKHR(dev, swapchain_, &n, nullptr);
    images_.resize(n);
    vkGetSwapchainImagesKHR(dev, swapchain_, &n, images_.data());

    ps2_log("[vk] swapchain %ux%u, %u images (asked for %u), present mode %d", extent_.width, extent_.height, n, img_count, static_cast<int>(present_mode_));

    if (format_changed) {
        if (render_pass_) { vkDestroyRenderPass(dev, render_pass_, nullptr); render_pass_ = VK_NULL_HANDLE; }
        VkAttachmentDescription col { 0, format_, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
            VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR };
        VkAttachmentReference ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, nullptr, 1, &ref, nullptr, nullptr, 0, nullptr };
        VkSubpassDependency dep { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0 };
        VkRenderPassCreateInfo rpci { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &col, 1, &sub, 1, &dep };
        if (vkCreateRenderPass(dev, &rpci, nullptr, &render_pass_) != VK_SUCCESS) return false;
    }

    views_.assign(n, VK_NULL_HANDLE);
    framebuffers_.assign(n, VK_NULL_HANDLE);
    render_finished_.assign(n, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < n; i++) {
        VkImageViewCreateInfo ivci { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, images_[i], VK_IMAGE_VIEW_TYPE_2D, format_, {}, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
        VkFramebufferCreateInfo fbci { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, render_pass_, 1, &views_[i], extent_.width, extent_.height, 1 };
        VkSemaphoreCreateInfo semci { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        if (vkCreateImageView(dev, &ivci, nullptr, &views_[i]) != VK_SUCCESS
            || vkCreateFramebuffer(dev, &fbci, nullptr, &framebuffers_[i]) != VK_SUCCESS
            || vkCreateSemaphore(dev, &semci, nullptr, &render_finished_[i]) != VK_SUCCESS) return false;
    }
    dirty_ = false;
    return true;
}

bool Swapchain::recreate(uint32_t width, uint32_t height, bool vsync)
{
    if (!ctx_ || !ctx_->valid() || !width || !height) return false;
    vkDeviceWaitIdle(ctx_->device());
    return create_swapchain_resources(width, height, vsync);
}

namespace {
// Frames that didn't reach the window, and why: each kind logged at its first and every 600th
// time (a window that keeps its last picture while the game runs: mmo-server gap 6's Gorre run)
void log_fail(const char* what, VkResult res)
{
    static uint64_t count;
    count++;
    if (count == 1 || count % 600 == 0) {
        ps2_log("[vk] frame not shown: %s (%d), %llu so far", what, static_cast<int>(res), static_cast<unsigned long long>(count));
    }
}
} // namespace

uint64_t g_vk_presents; // (frames presented: IMOQ_PERF_LOG's [vk] line, vk_renderer.cpp)

bool Swapchain::begin_frame(uint32_t window_w, uint32_t window_h, bool vsync,
    uint32_t& out_fi, uint32_t& out_img, VkCommandBuffer& out_cmd)
{
    if (!ctx_ || !ctx_->valid() || !ctx_->surface() || !window_w || !window_h) return false;
    if (dirty_ || !swapchain_ || vsync != vsync_ || window_w != extent_.width || window_h != extent_.height) {
        if (!recreate(window_w, window_h, vsync)) { log_fail("the swapchain wasn't remade", VK_SUCCESS); return false; }
    }

    VkDevice dev = ctx_->device();
    uint32_t fi = current_frame_;
    FrameSync& f = frames_[fi];
    vkWaitForFences(dev, 1, &f.in_flight, VK_TRUE, UINT64_MAX);

    uint32_t img_idx = 0;
    VkResult res = vkAcquireNextImageKHR(dev, swapchain_, UINT64_MAX, f.image_available, VK_NULL_HANDLE, &img_idx);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) { log_fail("out of date at acquire", res); recreate(window_w, window_h, vsync); return false; }
    if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) { log_fail("acquire failed", res); return false; }
    if (res == VK_SUBOPTIMAL_KHR && kRemakeSuboptimal) dirty_ = true;

    vkResetFences(dev, 1, &f.in_flight);
    vkResetCommandPool(dev, f.cmd_pool, 0);
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (vkBeginCommandBuffer(f.cmd, &bi) != VK_SUCCESS) return false;

    out_fi = fi; out_img = img_idx; out_cmd = f.cmd;
    return true;
}

bool Swapchain::end_frame(uint32_t fi, uint32_t img_idx)
{
    FrameSync& f = frames_[fi];
    if (vkEndCommandBuffer(f.cmd) != VK_SUCCESS) { log_fail("vkEndCommandBuffer failed", VK_SUCCESS); return false; }

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphore sig = render_finished_[img_idx];
    VkSubmitInfo si { VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &f.image_available, &wait_stage, 1, &f.cmd, 1, &sig };
    VkPresentInfoKHR pi { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &sig, 1, &swapchain_, &img_idx, nullptr };
    {
        std::lock_guard<std::mutex> lock(ctx_->queue_mutex());
        VkResult sub = vkQueueSubmit(ctx_->graphics_queue(), 1, &si, f.in_flight);
        if (sub != VK_SUCCESS) { log_fail("vkQueueSubmit failed", sub); return false; }
        VkResult pres = vkQueuePresentKHR(ctx_->graphics_queue(), &pi);
        if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_ERROR_SURFACE_LOST_KHR || (pres == VK_SUBOPTIMAL_KHR && kRemakeSuboptimal)) dirty_ = true;
        if (pres == VK_SUCCESS || pres == VK_SUBOPTIMAL_KHR) {
            g_vk_presents++;
        } else {
            log_fail("present failed", pres);
        }
    }
    current_frame_ = (current_frame_ + 1) % kMaxFramesInFlight;
    return true;
}

} // namespace vk
