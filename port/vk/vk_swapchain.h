// Vulkan swapchain with strict 2-frame-in-flight fence pacing (eliminates unbounded staging leaks).
#pragma once

#include "vk/vk_context.h"

#include <cstdint>
#include <vector>

namespace vk {

constexpr uint32_t kMaxFramesInFlight = 2;

struct FrameSync {
    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore image_available = VK_NULL_HANDLE;
    VkFence in_flight = VK_NULL_HANDLE;
};

class Swapchain {
public:
    Swapchain() = default;
    ~Swapchain();

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    bool init(Context& ctx, uint32_t width, uint32_t height, bool vsync);
    void shutdown();
    void release(); // the images, before the surface goes (Android); the next frame makes them again

    bool recreate(uint32_t width, uint32_t height, bool vsync);
    void mark_dirty() { dirty_ = true; }
    bool is_dirty() const { return dirty_; }

    bool begin_frame(uint32_t window_w, uint32_t window_h, bool vsync, uint32_t& frame_index, VkCommandBuffer& command);
    bool Acquire(uint32_t frame_index, uint32_t& image_index);
    void Progress(void (*draw)(VkCommandBuffer, unsigned, float), unsigned count, float seconds);

    // Submit recorded command buffer and present acquired image.
    bool end_frame(uint32_t frame_index, uint32_t image_index);

    VkSwapchainKHR handle() const { return swapchain_; }
    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    uint32_t image_count() const { return static_cast<uint32_t>(images_.size()); }
    VkImage image(uint32_t idx) const { return images_[idx]; }
    VkImageView image_view(uint32_t idx) const { return views_[idx]; }
    VkRenderPass render_pass() const { return render_pass_; }
    VkFramebuffer framebuffer(uint32_t idx) const { return framebuffers_[idx]; }
    VkPresentModeKHR present_mode() const { return present_mode_; }
    bool vsync() const { return vsync_; }
    bool supports_transfer_src() const { return supports_transfer_src_; }

private:
    bool Check_Surface(VkResult result, const char* action);
    bool Begin_Commands(uint32_t frame_index, VkCommandBuffer& command);
    bool create_swapchain_resources(uint32_t width, uint32_t height, bool vsync);
    void destroy_swapchain_resources();

    Context* ctx_ = nullptr;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D extent_ { 0, 0 };
    VkExtent2D requested_ {};
    VkPresentModeKHR present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    bool vsync_ = true;
    bool dirty_ = false;
    bool supports_transfer_src_ = false;

    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkSemaphore> render_finished_; // per swapchain image (avoids reuse hazard)
    VkRenderPass render_pass_ = VK_NULL_HANDLE;

    FrameSync frames_[kMaxFramesInFlight] {};
    uint32_t current_frame_ = 0;
};

} // namespace vk
