// Vulkan swapchain with strict 2-frame-in-flight fence pacing.
#include "vk/vk_swapchain.h"

#include "ps2/ps2_log.h"

#include <algorithm>

namespace vk {

Swapchain::~Swapchain()
{
    shutdown();
}

bool Swapchain::init(Context& ctx, uint32_t width, uint32_t height, bool vsync)
{
    ctx_ = &ctx;
    VkDevice dev = ctx_->device();

    for (uint32_t i = 0; i < kMaxFramesInFlight; i++) {
        VkCommandPoolCreateInfo pci {};
        pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = ctx_->graphics_family();
        if (vkCreateCommandPool(dev, &pci, nullptr, &frames_[i].cmd_pool) != VK_SUCCESS) {
            return false;
        }

        VkCommandBufferAllocateInfo cbai {};
        cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbai.commandPool = frames_[i].cmd_pool;
        cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbai.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(dev, &cbai, &frames_[i].cmd) != VK_SUCCESS) {
            return false;
        }

        VkSemaphoreCreateInfo sci {};
        sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(dev, &sci, nullptr, &frames_[i].image_available) != VK_SUCCESS) {
            return false;
        }

        VkFenceCreateInfo fci {};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vkCreateFence(dev, &fci, nullptr, &frames_[i].in_flight) != VK_SUCCESS) {
            return false;
        }
    }

    return create_swapchain_resources(width, height, vsync);
}

void Swapchain::shutdown()
{
    if (!ctx_ || !ctx_->valid()) {
        return;
    }
    VkDevice dev = ctx_->device();
    vkDeviceWaitIdle(dev);
    destroy_swapchain_resources();

    if (render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(dev, render_pass_, nullptr);
        render_pass_ = VK_NULL_HANDLE;
    }

    for (uint32_t i = 0; i < kMaxFramesInFlight; i++) {
        if (frames_[i].in_flight != VK_NULL_HANDLE) {
            vkDestroyFence(dev, frames_[i].in_flight, nullptr);
            frames_[i].in_flight = VK_NULL_HANDLE;
        }
        if (frames_[i].image_available != VK_NULL_HANDLE) {
            vkDestroySemaphore(dev, frames_[i].image_available, nullptr);
            frames_[i].image_available = VK_NULL_HANDLE;
        }
        if (frames_[i].cmd_pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(dev, frames_[i].cmd_pool, nullptr);
            frames_[i].cmd_pool = VK_NULL_HANDLE;
            frames_[i].cmd = VK_NULL_HANDLE;
        }
    }
    ctx_ = nullptr;
}

void Swapchain::destroy_swapchain_resources()
{
    if (!ctx_ || !ctx_->valid()) {
        return;
    }
    VkDevice dev = ctx_->device();
    for (VkFramebuffer fb : framebuffers_) {
        if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(dev, fb, nullptr);
    }
    framebuffers_.clear();
    for (VkImageView iv : views_) {
        if (iv != VK_NULL_HANDLE) vkDestroyImageView(dev, iv, nullptr);
    }
    views_.clear();
    for (VkSemaphore s : render_finished_) {
        if (s != VK_NULL_HANDLE) vkDestroySemaphore(dev, s, nullptr);
    }
    render_finished_.clear();
    images_.clear();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(dev, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

bool Swapchain::create_swapchain_resources(uint32_t width, uint32_t height, bool vsync)
{
    VkPhysicalDevice pd = ctx_->physical_device();
    VkDevice dev = ctx_->device();
    VkSurfaceKHR surf = ctx_->surface();

    VkSurfaceCapabilitiesKHR caps {};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surf, &caps) != VK_SUCCESS) {
        return false;
    }

    if (caps.currentExtent.width == 0 || caps.currentExtent.height == 0) {
        if (width == 0 || height == 0) {
            return false;
        }
    }

    if (caps.currentExtent.width != UINT32_MAX) {
        extent_ = caps.currentExtent;
    }
    else {
        extent_.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent_.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent_.width == 0 || extent_.height == 0) {
        return false;
    }

    uint32_t fmt_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &fmt_count, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fmt_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &fmt_count, fmts.data());
    VkSurfaceFormatKHR chosen = fmts[0];
    for (const auto& f : fmts) {
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = f;
            break;
        }
    }
    bool format_changed = (render_pass_ == VK_NULL_HANDLE || chosen.format != format_);
    format_ = chosen.format;
    color_space_ = chosen.colorSpace;

    uint32_t pm_count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surf, &pm_count, nullptr);
    std::vector<VkPresentModeKHR> modes(pm_count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surf, &pm_count, modes.data());
    auto has_mode = [&](VkPresentModeKHR m) {
        return std::find(modes.begin(), modes.end(), m) != modes.end();
    };
    vsync_ = vsync;
    if (vsync) {
        // FIFO / FIFO_RELAXED caps GPU rate to monitor refresh (no 100% GPU spinning).
        present_mode_ = has_mode(VK_PRESENT_MODE_FIFO_RELAXED_KHR) ? VK_PRESENT_MODE_FIFO_RELAXED_KHR : VK_PRESENT_MODE_FIFO_KHR;
    }
    else {
        if (has_mode(VK_PRESENT_MODE_MAILBOX_KHR)) present_mode_ = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (has_mode(VK_PRESENT_MODE_IMMEDIATE_KHR)) present_mode_ = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    }

    uint32_t img_count = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) {
        img_count = caps.maxImageCount;
    }

    VkSwapchainKHR old_sc = swapchain_;
    VkSwapchainCreateInfoKHR sci {};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surf;
    sci.minImageCount = img_count;
    sci.imageFormat = format_;
    sci.imageColorSpace = color_space_;
    sci.imageExtent = extent_;
    sci.imageArrayLayers = 1;
    supports_transfer_src_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
        | (supports_transfer_src_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u);
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = present_mode_;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = old_sc;

    VkSwapchainKHR new_sc = VK_NULL_HANDLE;
    VkResult res = vkCreateSwapchainKHR(dev, &sci, nullptr, &new_sc);
    if (res != VK_SUCCESS) {
        ps2_log("[vk] vkCreateSwapchainKHR failed (%d)", static_cast<int>(res));
        return false;
    }

    // Clean up old views/framebuffers/swapchain
    for (VkFramebuffer fb : framebuffers_) vkDestroyFramebuffer(dev, fb, nullptr);
    framebuffers_.clear();
    for (VkImageView iv : views_) vkDestroyImageView(dev, iv, nullptr);
    views_.clear();
    for (VkSemaphore s : render_finished_) vkDestroySemaphore(dev, s, nullptr);
    render_finished_.clear();
    if (old_sc != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(dev, old_sc, nullptr);
    }
    swapchain_ = new_sc;

    uint32_t actual_count = 0;
    vkGetSwapchainImagesKHR(dev, swapchain_, &actual_count, nullptr);
    images_.resize(actual_count);
    vkGetSwapchainImagesKHR(dev, swapchain_, &actual_count, images_.data());

    if (format_changed) {
        if (render_pass_ != VK_NULL_HANDLE) {
            vkDestroyRenderPass(dev, render_pass_, nullptr);
            render_pass_ = VK_NULL_HANDLE;
        }
        VkAttachmentDescription color {};
        color.format = format_;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference color_ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub {};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color_ref;

        VkSubpassDependency dep {};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci {};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &color;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (vkCreateRenderPass(dev, &rpci, nullptr, &render_pass_) != VK_SUCCESS) {
            ps2_log("[vk] failed to create swapchain render pass");
            return false;
        }
    }

    views_.resize(actual_count, VK_NULL_HANDLE);
    framebuffers_.resize(actual_count, VK_NULL_HANDLE);
    render_finished_.resize(actual_count, VK_NULL_HANDLE);

    for (uint32_t i = 0; i < actual_count; i++) {
        VkImageViewCreateInfo ivci {};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = images_[i];
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = format_;
        ivci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(dev, &ivci, nullptr, &views_[i]) != VK_SUCCESS) {
            return false;
        }

        VkFramebufferCreateInfo fbci {};
        fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbci.renderPass = render_pass_;
        fbci.attachmentCount = 1;
        fbci.pAttachments = &views_[i];
        fbci.width = extent_.width;
        fbci.height = extent_.height;
        fbci.layers = 1;
        if (vkCreateFramebuffer(dev, &fbci, nullptr, &framebuffers_[i]) != VK_SUCCESS) {
            return false;
        }

        VkSemaphoreCreateInfo semci {};
        semci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(dev, &semci, nullptr, &render_finished_[i]) != VK_SUCCESS) {
            return false;
        }
    }

    dirty_ = false;
    return true;
}

bool Swapchain::recreate(uint32_t width, uint32_t height, bool vsync)
{
    if (!ctx_ || !ctx_->valid() || width == 0 || height == 0) {
        return false;
    }
    vkDeviceWaitIdle(ctx_->device());
    return create_swapchain_resources(width, height, vsync);
}

bool Swapchain::begin_frame(uint32_t window_w, uint32_t window_h, bool vsync,
    uint32_t& out_frame_index, uint32_t& out_image_index, VkCommandBuffer& out_cmd)
{
    if (!ctx_ || !ctx_->valid() || window_w == 0 || window_h == 0) {
        return false;
    }
    if (dirty_ || swapchain_ == VK_NULL_HANDLE || vsync != vsync_
        || window_w != extent_.width || window_h != extent_.height) {
        if (!recreate(window_w, window_h, vsync)) {
            return false;
        }
    }

    VkDevice dev = ctx_->device();
    uint32_t fi = current_frame_;
    FrameSync& f = frames_[fi];

    // Strict backpressure: wait until the GPU finishes the previous frame using this slot.
    vkWaitForFences(dev, 1, &f.in_flight, VK_TRUE, UINT64_MAX);

    uint32_t img_idx = 0;
    VkResult res = vkAcquireNextImageKHR(dev, swapchain_, UINT64_MAX, f.image_available, VK_NULL_HANDLE, &img_idx);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        recreate(window_w, window_h, vsync);
        return false;
    }
    if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) {
        return false;
    }
    if (res == VK_SUBOPTIMAL_KHR) {
        dirty_ = true;
    }

    vkResetFences(dev, 1, &f.in_flight);
    vkResetCommandPool(dev, f.cmd_pool, 0);

    VkCommandBufferBeginInfo bi {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(f.cmd, &bi) != VK_SUCCESS) {
        return false;
    }

    out_frame_index = fi;
    out_image_index = img_idx;
    out_cmd = f.cmd;
    return true;
}

bool Swapchain::end_frame(uint32_t frame_index, uint32_t image_index)
{
    FrameSync& f = frames_[frame_index];
    if (vkEndCommandBuffer(f.cmd) != VK_SUCCESS) {
        return false;
    }

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphore signal_sem = render_finished_[image_index];

    VkSubmitInfo si {};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &f.image_available;
    si.pWaitDstStageMask = &wait_stage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &f.cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &signal_sem;

    {
        std::lock_guard<std::mutex> lock(ctx_->queue_mutex());
        if (vkQueueSubmit(ctx_->graphics_queue(), 1, &si, f.in_flight) != VK_SUCCESS) {
            return false;
        }
        VkPresentInfoKHR pi {};
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &signal_sem;
        pi.swapchainCount = 1;
        pi.pSwapchains = &swapchain_;
        pi.pImageIndices = &image_index;
        VkResult pres = vkQueuePresentKHR(ctx_->graphics_queue(), &pi);
        if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR) {
            dirty_ = true;
        }
    }

    current_frame_ = (current_frame_ + 1) % kMaxFramesInFlight;
    return true;
}

} // namespace vk
