// Vulkan instance, device, allocator and pipeline cache.
#pragma once

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>
#include <vk_mem_alloc.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

struct SDL_Window;

namespace vk {

// Peak descriptors across the GI passes.
constexpr uint32_t kLightingStorageBuffers = 8;
constexpr uint32_t kLightingStorageImages = 3;

struct MemoryTelemetry {
    uint64_t device_used_bytes = 0;
    uint64_t device_budget_bytes = 0;
    uint64_t vma_allocated_bytes = 0;
    uint64_t vma_block_bytes = 0;
    uint32_t vma_allocation_count = 0;
};

class Context {
public:
    Context() = default;
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // Initialize Volk, Vulkan instance, surface (if window != nullptr), physical & logical device,
    // VMA allocator, and persistent VkPipelineCache.
    bool init(SDL_Window* window);
    void shutdown();

    bool valid() const { return device_ != VK_NULL_HANDLE; }

    VkInstance instance() const { return instance_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkPhysicalDevice physical_device() const { return physical_device_; }
    VkDevice device() const { return device_; }
    VkQueue graphics_queue() const { return graphics_queue_; }
    uint32_t graphics_family() const { return graphics_family_; }
    VmaAllocator allocator() const { return allocator_; }
    VkPipelineCache pipeline_cache() const { return pipeline_cache_; }

    const VkPhysicalDeviceProperties& properties() const { return props_; }
    const VkPhysicalDeviceFeatures& enabled_features() const { return enabled_features_; }
    bool has_memory_budget() const { return has_memory_budget_; }
    // Android takes the window's surface away while the app is in the background.
    void release_surface();
    bool remake_surface(SDL_Window* window);
    bool discard_keeps_depth() const { return discard_keeps_depth_; } // (a driver's fault: material.slang, DepthOut)
    bool has_dual_src_blend() const { return enabled_features_.dualSrcBlend == VK_TRUE; }
    bool has_anisotropy() const { return enabled_features_.samplerAnisotropy == VK_TRUE; }
    VkDriverId driver_id() const { return driver_id_; }
    bool has_modern_lighting_caps() const { return modern_lighting_; }
    bool has_fast_shaders() const { return fast_shaders_; }
    bool wide_probes() const { return wide_probes_; }
    bool has_dof() const { return dof_; }
    bool has_dynamic_depth() const { return api_version_ >= VK_API_VERSION_1_3 && vkCmdSetDepthTestEnable && vkCmdSetDepthWriteEnable; }
    bool has_msrtss() const { return msrtss_enabled_; }
    float max_anisotropy() const { return props_.limits.maxSamplerAnisotropy; }
    VkImageFormatProperties Image_Properties(VkFormat format, VkImageUsageFlags usage, VkImageType type = VK_IMAGE_TYPE_2D) const;
    VkSampleCountFlags Scene_Sample_Counts() const;
    bool Create_Render_Pass_2(const VkRenderPassCreateInfo2& info, VkRenderPass& pass) const;
    VkFormat depth_stencil_format() const { return depth_stencil_format_; }
    VkFormat hdr_color_format() const { return hdr_color_format_; }

    const std::string& gpu_name() const { return gpu_name_; }
    uint32_t api_version() const { return api_version_; }
    bool validation_enabled() const { return validation_enabled_; }

    // Synchronized immediate command buffer submission (for initialization / one-off uploads).
    bool submit_immediate(const std::function<void(VkCommandBuffer)>& fn);

    // Helper to create VkShaderModule from embedded SPIR-V bytes.
    VkShaderModule create_shader_module(const unsigned char* spv, size_t size) const;

    // Live VMA + VK_EXT_memory_budget telemetry.
    MemoryTelemetry memory_telemetry() const;

    // Flush pipeline cache to disk.
    void save_pipeline_cache() const;
    std::string pipeline_cache_path() const; // (UTF-8)

    // Queue mutex for thread-safe submission.
    std::mutex& queue_mutex() { return queue_mutex_; }

private:
    bool create_instance(SDL_Window* window);
    bool select_device(SDL_Window* window);
    bool create_device();
    bool create_allocator();
    void load_pipeline_cache();

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphics_queue_ = VK_NULL_HANDLE;
    uint32_t graphics_family_ = UINT32_MAX;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkPipelineCache pipeline_cache_ = VK_NULL_HANDLE;

    VkCommandPool imm_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer imm_cmd_ = VK_NULL_HANDLE;
    VkFence imm_fence_ = VK_NULL_HANDLE;

    VkPhysicalDeviceProperties props_ {};
    VkDriverId driver_id_ {};
    VkPhysicalDeviceFeatures enabled_features_ {};
    VkFormat depth_stencil_format_ = VK_FORMAT_D32_SFLOAT_S8_UINT;
    VkFormat hdr_color_format_ = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    bool has_memory_budget_ = false, discard_keeps_depth_ = false;
    bool modern_lighting_ = false;
    bool fast_shaders_ = false;
    bool wide_probes_ = false;
    bool dof_ = false;
    bool depth_resolve_ = false;
    PFN_vkCreateRenderPass2 create_render_pass_2_ = nullptr;
    bool msrtss_enabled_ = false;
    bool validation_enabled_ = false;
    uint32_t api_version_ = VK_API_VERSION_1_0;
    std::string gpu_name_;
    std::mutex queue_mutex_;
};

} // namespace vk
