// Vulkan swapchain with strict 2-frame-in-flight fence pacing.
#include "vk/vk_swapchain.h"

#include "ps2/ps2_log.h"

#include <algorithm>

namespace vk {

#ifdef __ANDROID__
constexpr VkFormat kPreferredFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr bool kRemakeSuboptimal = false; // (every frame is, while the system turns the picture)
constexpr bool kPreferMailbox = false; // Pace to the display to save power.
#else
constexpr VkFormat kPreferredFormat = VK_FORMAT_B8G8R8A8_UNORM;
constexpr bool kRemakeSuboptimal = true;
constexpr bool kPreferMailbox = true;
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

    const auto enumerate = [](auto query, auto device, auto handle, auto& values) {
        uint32_t count = 0;
        if (query(device, handle, &count, nullptr) != VK_SUCCESS || !count) {
            return false;
        }
        values.resize(count);
        if (query(device, handle, &count, values.data()) != VK_SUCCESS) {
            return false;
        }
        values.resize(count);
        return count != 0;
    };
    std::vector<VkSurfaceFormatKHR> formats;
    if (!enumerate(vkGetPhysicalDeviceSurfaceFormatsKHR, pd, surf, formats)) {
        return false;
    }
    VkSurfaceFormatKHR chosen = formats.front();
    if (chosen.format == VK_FORMAT_UNDEFINED) {
        chosen.format = kPreferredFormat;
    }
    for (const auto& format : formats) {
        if (format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR && (format.format == VK_FORMAT_B8G8R8A8_UNORM || format.format == VK_FORMAT_R8G8B8A8_UNORM)) {
            chosen = format;
            if (format.format == kPreferredFormat) {
                break;
            }
        }
    }
    vsync_ = vsync;
    present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    std::vector<VkPresentModeKHR> modes;
    if ((!vsync || kPreferMailbox) && enumerate(vkGetPhysicalDeviceSurfacePresentModesKHR, pd, surf, modes)) {
        for (auto mode : modes) {
            if (!vsync && mode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
                present_mode_ = mode;
                break;
            }
            if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                present_mode_ = mode;
            }
        }
    }

    uint32_t img_count = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount > 0) img_count = std::min(img_count, caps.maxImageCount);
    supports_transfer_src_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;

    // A phone held sideways says its picture is turned: drawn upright, the system turns it.
    VkSurfaceTransformFlagBitsKHR transform = caps.currentTransform;
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
#ifdef __ANDROID__
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
#endif
    for (auto mode : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR }) {
        if (caps.supportedCompositeAlpha & mode) {
            alpha = mode;
            break;
        }
    }

    VkSwapchainKHR new_sc = VK_NULL_HANDLE;
    VkSwapchainCreateInfoKHR sci { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, nullptr, 0, surf, img_count, chosen.format, chosen.colorSpace,
        extent_, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (supports_transfer_src_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u),
        VK_SHARING_MODE_EXCLUSIVE, 0, nullptr, transform, alpha, present_mode_, VK_TRUE, swapchain_ };
    if (VkResult res = vkCreateSwapchainKHR(dev, &sci, nullptr, &new_sc); res != VK_SUCCESS) {
        destroy_swapchain_resources(); // The old swapchain is retired even on failure.
        ps2_log("[vk] vkCreateSwapchainKHR failed (%d)", static_cast<int>(res));
        return false;
    }

    destroy_swapchain_resources();
    swapchain_ = new_sc;
    dirty_ = true;

    if (!enumerate(vkGetSwapchainImagesKHR, dev, swapchain_, images_)) {
        return false;
    }
    const auto n = static_cast<uint32_t>(images_.size());
    ps2_log("[vk] swapchain %ux%u, %u images (asked for %u), present mode %d", extent_.width, extent_.height, n, img_count, static_cast<int>(present_mode_));

    if (!render_pass_ || format_ != chosen.format) {
        format_ = chosen.format;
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
    requested_ = { width, height };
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
    uint32_t& out_fi, VkCommandBuffer& out_cmd)
{
    if (!ctx_ || !ctx_->valid() || !ctx_->surface() || !window_w || !window_h) return false;
    if (dirty_ || !swapchain_ || vsync != vsync_ || window_w != requested_.width || window_h != requested_.height) {
        if (!recreate(window_w, window_h, vsync)) { log_fail("the swapchain wasn't remade", VK_SUCCESS); return false; }
    }

    out_fi = current_frame_;
    return Begin_Commands(out_fi, out_cmd);
}

bool Swapchain::Begin_Commands(uint32_t fi, VkCommandBuffer& out_cmd)
{
    VkDevice dev = ctx_->device();
    FrameSync& f = frames_[fi];
    if (vkWaitForFences(dev, 1, &f.in_flight, VK_TRUE, UINT64_MAX) != VK_SUCCESS || vkResetCommandPool(dev, f.cmd_pool, 0) != VK_SUCCESS) {
        return false;
    }
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    out_cmd = f.cmd;
    return vkBeginCommandBuffer(f.cmd, &bi) == VK_SUCCESS;
}

bool Swapchain::Check_Surface(VkResult result, const char* action)
{
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_SURFACE_LOST_KHR || (result == VK_SUBOPTIMAL_KHR && kRemakeSuboptimal)) {
        dirty_ = true;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        log_fail(action, result);
        return false;
    }
    return true;
}

bool Swapchain::Acquire(uint32_t fi, uint32_t& img_idx)
{
    if (!swapchain_ || !ctx_->surface()) {
        return false;
    }
    const auto result = vkAcquireNextImageKHR(ctx_->device(), swapchain_, UINT64_MAX, frames_[fi].image_available, VK_NULL_HANDLE, &img_idx);
    return Check_Surface(result, "acquire failed");
}

void Swapchain::Progress(void (*draw)(VkCommandBuffer, unsigned, float), unsigned count, float seconds)
{
    // The scene command buffer is still recording. Borrow the previous slot.
    const uint32_t slot = (current_frame_ + kMaxFramesInFlight - 1) % kMaxFramesInFlight;
    uint32_t image;
    VkCommandBuffer command;
    if (dirty_ || !Begin_Commands(slot, command) || !Acquire(slot, image)) {
        return;
    }
    const VkClearValue clear {};
    const VkRenderPassBeginInfo pass {
        VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, render_pass(), framebuffer(image), { {}, extent_ }, 1, &clear
    };
    vkCmdBeginRenderPass(command, &pass, VK_SUBPASS_CONTENTS_INLINE);
    draw(command, count, seconds);
    vkCmdEndRenderPass(command);
    end_frame(slot, image);
}

bool Swapchain::end_frame(uint32_t fi, uint32_t img_idx)
{
    FrameSync& f = frames_[fi];
    if (VkResult result = vkEndCommandBuffer(f.cmd); result != VK_SUCCESS) {
        log_fail("vkEndCommandBuffer failed", result);
        return false;
    }

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    // A surface change can cancel presentation after uploads have been recorded.
    const uint32_t present = img_idx != UINT32_MAX;
    const auto* signal = present ? &render_finished_[img_idx] : nullptr;
    VkSubmitInfo submit { VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, present, &f.image_available, &wait_stage, 1, &f.cmd, present, signal };
    std::lock_guard lock(ctx_->queue_mutex());
    if (vkResetFences(ctx_->device(), 1, &f.in_flight) != VK_SUCCESS) {
        return false;
    }
    if (VkResult result = vkQueueSubmit(ctx_->graphics_queue(), 1, &submit, f.in_flight); result != VK_SUCCESS) {
        log_fail("vkQueueSubmit failed", result);
        return false;
    }
    current_frame_ = (fi + 1) % kMaxFramesInFlight;
    if (!present) {
        return false;
    }
    VkPresentInfoKHR info { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, signal, 1, &swapchain_, &img_idx, nullptr };
    if (Check_Surface(vkQueuePresentKHR(ctx_->graphics_queue(), &info), "present failed")) {
        g_vk_presents++;
    }
    return true;
}

} // namespace vk
