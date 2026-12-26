// Vulkan instance, device, allocator and pipeline cache.
#include "vk/vk_context.h"

#include "host/settings.h"
#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#ifdef IMOQ_VK_SDL
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace vk {

namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT sev, VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void*)
{
    if (sev >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        ps2_log("[vk:%s] %s", (sev >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "ERROR" : "WARN",
            (data && data->pMessage) ? data->pMessage : "(null)");
    }
    return VK_FALSE;
}

template <typename T, typename GetName>
bool has_name(const std::vector<T>& list, const char* name, GetName get)
{
    return std::any_of(list.begin(), list.end(), [&](const T& item) { return std::strcmp(get(item), name) == 0; });
}

bool Enabled(const char* name)
{
    const char* value = std::getenv(name);
    return value && *value && *value != '0';
}

} // namespace

Context::~Context() { shutdown(); }

bool Context::init(SDL_Window* window)
{
    if (device_) return true;
#ifdef IMOQ_VK_SDL
    if (window) {
        auto proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        if (!proc) { ps2_log("[vk] SDL_Vulkan_GetVkGetInstanceProcAddr failed: %s", SDL_GetError()); return false; }
        volkInitializeCustom(proc);
    } else
#endif
    {
        if (volkInitialize() != VK_SUCCESS) { ps2_log("[vk] volkInitialize failed (Vulkan loader unavailable)"); return false; }
    }

    bool selected = select_device(window);
#if !defined(_WIN32)
    // Turnip reads this at instance creation. Prefer sysmem at 1x.
    constexpr const char* option = "tu_autotune_algorithm";
    const char* tu_mode = std::getenv("IMOQ_TU_AUTOTUNE");
    const bool msaa_on = host::settings::get().msaa_samples > 1;
    const bool keep_default = (tu_mode && std::strcmp(tu_mode, "default") == 0) || (!tu_mode && msaa_on);
    const char* desired = (tu_mode && *tu_mode && !keep_default) ? tu_mode : "prefer_sysmem";
    if (selected && driver_id_ == VK_DRIVER_ID_MESA_TURNIP && !keep_default && !std::getenv(option) && setenv(option, desired, 0) == 0) {
        shutdown();
        selected = select_device(window);
        unsetenv(option);
    }
#endif
    if (!selected || !create_device() || !create_allocator()) {
        shutdown();
        return false;
    }

    VkCommandPoolCreateInfo pci { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
        VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, graphics_family_ };
    VkCommandBufferAllocateInfo cbai { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, VK_NULL_HANDLE, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
    VkFenceCreateInfo fci { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    if (vkCreateCommandPool(device_, &pci, nullptr, &imm_pool_) != VK_SUCCESS
        || ((cbai.commandPool = imm_pool_), vkAllocateCommandBuffers(device_, &cbai, &imm_cmd_) != VK_SUCCESS)
        || vkCreateFence(device_, &fci, nullptr, &imm_fence_) != VK_SUCCESS) {
        shutdown();
        return false;
    }

    const char* keeps = std::getenv("IMOQ_VK_DISCARD_DEPTH"); // 1 or 0: with or without PowerVR's workaround, on any GPU
    discard_keeps_depth_ = keeps && *keeps ? *keeps != '0' : props_.vendorID == 0x1010;
    if (discard_keeps_depth_) {
        ps2_log("[vk] cut-out textures write their own depth");
    }
    load_pipeline_cache();
    ps2_log("[vk] initialized on %s (Vulkan %u.%u.%u, validation=%s, aniso=%.0fx, dualSrc=%d)",
        gpu_name_.c_str(), VK_API_VERSION_MAJOR(api_version_), VK_API_VERSION_MINOR(api_version_), VK_API_VERSION_PATCH(api_version_),
        validation_enabled_ ? "on" : "off", has_anisotropy() ? max_anisotropy() : 1.0f, has_dual_src_blend() ? 1 : 0);
    return true;
}

void Context::release_surface()
{
#ifdef IMOQ_VK_SDL
    if (surface_ && instance_) { SDL_Vulkan_DestroySurface(instance_, surface_, nullptr); surface_ = VK_NULL_HANDLE; }
#endif
}

bool Context::remake_surface(SDL_Window* window)
{
#ifdef IMOQ_VK_SDL
    if (!surface_ && instance_ && !SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
        ps2_log("[vk] SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        surface_ = VK_NULL_HANDLE;
    }
#else
    (void)window;
#endif
    return surface_ != VK_NULL_HANDLE;
}

void Context::shutdown()
{
    if (device_) {
        vkDeviceWaitIdle(device_);
        if (pipeline_cache_) { vkDestroyPipelineCache(device_, pipeline_cache_, nullptr); pipeline_cache_ = VK_NULL_HANDLE; }
        if (imm_fence_) { vkDestroyFence(device_, imm_fence_, nullptr); imm_fence_ = VK_NULL_HANDLE; }
        if (imm_pool_) { vkDestroyCommandPool(device_, imm_pool_, nullptr); imm_pool_ = VK_NULL_HANDLE; imm_cmd_ = VK_NULL_HANDLE; }
        if (allocator_) { vmaDestroyAllocator(allocator_); allocator_ = VK_NULL_HANDLE; }
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE; graphics_queue_ = VK_NULL_HANDLE;
    }
    release_surface();
    if (debug_messenger_ && instance_ && vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(instance_, debug_messenger_, nullptr);
        debug_messenger_ = VK_NULL_HANDLE;
    }
    if (instance_) { vkDestroyInstance(instance_, nullptr); instance_ = VK_NULL_HANDLE; }
    physical_device_ = VK_NULL_HANDLE;
    has_memory_budget_ = false;
    modern_lighting_ = false;
    fast_shaders_ = false;
    dof_ = false;
    depth_resolve_ = false;
    create_render_pass_2_ = nullptr;
    msrtss_enabled_ = false;
    validation_enabled_ = false;
    driver_id_ = {};
}

bool Context::create_instance(SDL_Window* window)
{
    api_version_ = std::min(volkGetInstanceVersion(), uint32_t(VK_API_VERSION_1_3));
    if (api_version_ < VK_API_VERSION_1_0) {
        return false;
    }
    api_version_ = VK_MAKE_API_VERSION(0, 1, VK_API_VERSION_MINOR(api_version_), 0);

    uint32_t ec = 0, lc = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ec, nullptr);
    std::vector<VkExtensionProperties> avail_exts(ec);
    vkEnumerateInstanceExtensionProperties(nullptr, &ec, avail_exts.data());
    vkEnumerateInstanceLayerProperties(&lc, nullptr);
    std::vector<VkLayerProperties> avail_layers(lc);
    vkEnumerateInstanceLayerProperties(&lc, avail_layers.data());

    std::vector<const char*> exts, layers;
#ifdef IMOQ_VK_SDL
    if (window) {
        Uint32 n = 0;
        const char* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&n);
        if (!sdl_exts) { ps2_log("[vk] SDL_Vulkan_GetInstanceExtensions failed: %s", SDL_GetError()); return false; }
        exts.assign(sdl_exts, sdl_exts + n);
    }
#else
    (void)window;
#endif

    bool has_dbg_ext = has_name(avail_exts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME, [](const auto& e) { return e.extensionName; });
    if (Enabled("IMOQ_VK_DEBUG") && has_name(avail_layers, "VK_LAYER_KHRONOS_validation", [](const auto& l) { return l.layerName; })) {
        layers.push_back("VK_LAYER_KHRONOS_validation");
        validation_enabled_ = true;
        if (has_dbg_ext) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkApplicationInfo app { VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "Aura", VK_MAKE_API_VERSION(0, 1, 0, 0),
        "IMOQ Native Vulkan", VK_MAKE_API_VERSION(0, 1, 0, 0), api_version_ };
    VkDebugUtilsMessengerCreateInfoEXT dbg_ci { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT, nullptr, 0,
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        debug_callback, nullptr };
    VkInstanceCreateInfo ici { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, (validation_enabled_ && has_dbg_ext) ? &dbg_ci : nullptr, 0,
        &app, static_cast<uint32_t>(layers.size()), layers.data(), static_cast<uint32_t>(exts.size()), exts.data() };

    if (VkResult res = vkCreateInstance(&ici, nullptr, &instance_); res != VK_SUCCESS) {
        ps2_log("[vk] vkCreateInstance failed (%d)", static_cast<int>(res));
        return false;
    }
    volkLoadInstanceOnly(instance_);
    if (validation_enabled_ && vkCreateDebugUtilsMessengerEXT) vkCreateDebugUtilsMessengerEXT(instance_, &dbg_ci, nullptr, &debug_messenger_);
    return true;
}

bool Context::select_device(SDL_Window* window)
{
    if (!create_instance(window)) {
        return false;
    }
#ifdef IMOQ_VK_SDL
    if (window && !SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
        ps2_log("[vk] SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        return false;
    }
#endif
    uint32_t count = 0;
    if (vkEnumeratePhysicalDevices(instance_, &count, nullptr) != VK_SUCCESS || !count) {
        ps2_log("[vk] no Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    if (vkEnumeratePhysicalDevices(instance_, &count, devices.data()) != VK_SUCCESS) {
        return false;
    }

    bool driver_properties = false, compute = false;
    int best_score = -1;
    for (VkPhysicalDevice device : devices) {
        VkPhysicalDeviceProperties props {};
        vkGetPhysicalDeviceProperties(device, &props);
        if (props.apiVersion < VK_API_VERSION_1_0) {
            continue;
        }
        const int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
        if (score <= best_score) {
            continue;
        }

        uint32_t extension_count = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, nullptr);
        std::vector<VkExtensionProperties> extensions(extension_count);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, extensions.data());
        auto supports = [&](const char* name) {
            return has_name(extensions, name, [](const auto& extension) { return extension.extensionName; });
        };
        if (surface_ && !supports(VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            continue;
        }

        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, nullptr);
        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, families.data());
        uint32_t selected = family_count;
        for (uint32_t family = 0; family < family_count; ++family) {
            const auto flags = families[family].queueFlags;
            if (!(flags & VK_QUEUE_GRAPHICS_BIT)) {
                continue;
            }
            VkBool32 present = VK_TRUE;
            if (surface_ && (vkGetPhysicalDeviceSurfaceSupportKHR(device, family, surface_, &present) != VK_SUCCESS || !present)) {
                continue;
            }
            if (flags & VK_QUEUE_COMPUTE_BIT) {
                selected = family;
                break;
            }
            if (selected == family_count) {
                selected = family;
            }
        }
        if (selected != family_count) {
            const uint32_t api = std::min(props.apiVersion, api_version_);
            const bool core11 = api >= VK_API_VERSION_1_1;
            const bool core12 = api >= VK_API_VERSION_1_2;
            driver_properties = core12 || (core11 && supports(VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME));
            best_score = score;
            physical_device_ = device;
            props_ = props;
            graphics_family_ = selected;
            has_memory_budget_ = core11 && vkGetPhysicalDeviceMemoryProperties2 && supports(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
            depth_resolve_ = core12 || (core11 && supports(VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME) && supports(VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME));
            msrtss_enabled_ = depth_resolve_ && Enabled("IMOQ_MSRTSS") && supports(VK_EXT_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_EXTENSION_NAME);
            compute = (families[selected].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
            fast_shaders_ = core12 || (core11 && supports(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME));
        }
    }
    if (!physical_device_) {
        ps2_log("[vk] no suitable Vulkan GPU found");
        return false;
    }

    api_version_ = std::min(api_version_, props_.apiVersion);
    VkPhysicalDeviceSubgroupProperties subgroup { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
    VkPhysicalDeviceDriverProperties driver { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
    if (api_version_ >= VK_API_VERSION_1_1 && vkGetPhysicalDeviceProperties2) {
        subgroup.pNext = driver_properties ? &driver : nullptr;
        VkPhysicalDeviceProperties2 properties { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &subgroup };
        vkGetPhysicalDeviceProperties2(physical_device_, &properties);
    }
    driver_id_ = driver.driverID;
    gpu_name_ = props_.deviceName;
    constexpr auto stages = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    constexpr auto operations = VK_SUBGROUP_FEATURE_ARITHMETIC_BIT | VK_SUBGROUP_FEATURE_BALLOT_BIT;
    fast_shaders_ = fast_shaders_ && (subgroup.supportedStages & stages) == stages && (subgroup.supportedOperations & operations) == operations;

    const auto supports = [&](VkFormat format, VkFormatFeatureFlags flags, VkImageUsageFlags usage, VkImageType type = VK_IMAGE_TYPE_2D) {
        VkFormatProperties info {};
        vkGetPhysicalDeviceFormatProperties(physical_device_, format, &info);
        return (info.optimalTilingFeatures & flags) == flags && Image_Properties(format, usage, type).sampleCounts;
    };

    // Prefer D24S8 on Turnip to halve depth bandwidth and GMEM footprint.
    const char* ds_env = std::getenv("IMOQ_DEPTH_FORMAT");
    const bool force_d32 = ds_env && (std::strcmp(ds_env, "d32s8") == 0 || std::strcmp(ds_env, "D32S8") == 0);
    const bool force_d24 = ds_env && (std::strcmp(ds_env, "d24s8") == 0 || std::strcmp(ds_env, "D24S8") == 0);
    const bool prefer_d24 = force_d24 || (!force_d32 && driver_id_ == VK_DRIVER_ID_MESA_TURNIP);
    constexpr auto depth = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    constexpr auto sampled = VK_IMAGE_USAGE_SAMPLED_BIT;
    constexpr auto color = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | sampled;
    constexpr auto linear = VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    VkFormat formats[] { VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM_S8_UINT };
    if (prefer_d24) {
        std::swap(formats[0], formats[1]);
    }
    depth_stencil_format_ = VK_FORMAT_UNDEFINED;
    bool sampled_depth = false;
    for (VkFormat format : formats) {
        if (supports(format, 0, depth | sampled)) {
            depth_stencil_format_ = format;
            sampled_depth = true;
            break;
        }
        if (depth_stencil_format_ == VK_FORMAT_UNDEFINED && supports(format, 0, depth)) {
            depth_stencil_format_ = format;
        }
    }
    if (depth_stencil_format_ == VK_FORMAT_UNDEFINED) {
        ps2_log("[vk] no depth/stencil attachment format");
        return false;
    }
    dof_ = sampled_depth && supports(VK_FORMAT_R16G16B16A16_SFLOAT, linear, color);
    constexpr auto hdr = linear | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
    constexpr auto hdr_usage = color | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    hdr_color_format_ = supports(VK_FORMAT_B10G11R11_UFLOAT_PACK32, hdr, hdr_usage) ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 :
        supports(VK_FORMAT_R16G16B16A16_SFLOAT, hdr, hdr_usage) ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R8G8B8A8_UNORM;

    constexpr auto probe = sampled | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    constexpr auto moments = probe | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    wide_probes_ = !supports(VK_FORMAT_R16G16_SFLOAT, linear, moments) || !supports(VK_FORMAT_R8_UNORM, linear, probe, VK_IMAGE_TYPE_3D);
    const auto& limits = props_.limits;
    modern_lighting_ = compute && dof_ && hdr_color_format_ != VK_FORMAT_R8G8B8A8_UNORM &&
        std::min(limits.maxPerStageDescriptorStorageBuffers, limits.maxDescriptorSetStorageBuffers) >= kLightingStorageBuffers &&
        std::min(limits.maxPerStageDescriptorStorageImages, limits.maxDescriptorSetStorageImages) >= kLightingStorageImages &&
        supports(VK_FORMAT_D16_UNORM, 0, depth | sampled) && supports(VK_FORMAT_R32_SFLOAT, 0, color) &&
        (!wide_probes_ || supports(VK_FORMAT_R16G16B16A16_SFLOAT, linear, moments)) && supports(VK_FORMAT_R8G8B8A8_UNORM, linear, probe, VK_IMAGE_TYPE_3D) &&
        supports(VK_FORMAT_R16G16B16A16_SFLOAT, linear, probe, VK_IMAGE_TYPE_3D);
    return true;
}

bool Context::create_device()
{
    std::vector<const char*> exts;
    if (surface_) {
        exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }
    const auto required = static_cast<uint32_t>(exts.size());
    if (has_memory_budget_) {
        exts.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    }
    const bool core12 = api_version_ >= VK_API_VERSION_1_2;
    VkPhysicalDeviceFeatures2 available { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    VkPhysicalDeviceMultisampledRenderToSingleSampledFeaturesEXT msrtss {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_FEATURES_EXT
    };
    // Older lavapipe leaks both temporary MSAA attachments on every pass.
    const bool leaks_msaa = driver_id_ == VK_DRIVER_ID_MESA_LLVMPIPE && props_.driverVersion < VK_MAKE_API_VERSION(0, 25, 3, 0);
    if (msrtss_enabled_ && vkGetPhysicalDeviceFeatures2 && !leaks_msaa) {
        available.pNext = &msrtss;
    }
    VkPhysicalDeviceShaderFloat16Int8Features precision { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES, available.pNext };
    if (fast_shaders_ && vkGetPhysicalDeviceFeatures2) {
        available.pNext = &precision;
    }
    if (available.pNext) {
        vkGetPhysicalDeviceFeatures2(physical_device_, &available);
    }
    else {
        vkGetPhysicalDeviceFeatures(physical_device_, &available.features);
    }
    enabled_features_ = {};
    enabled_features_.samplerAnisotropy = available.features.samplerAnisotropy;
    enabled_features_.dualSrcBlend = available.features.dualSrcBlend;
    enabled_features_.depthClamp = available.features.depthClamp;

    msrtss_enabled_ = msrtss.multisampledRenderToSingleSampled;
    fast_shaders_ = precision.shaderFloat16;
    if (!core12 && depth_resolve_) {
        exts.push_back(VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME);
        exts.push_back(VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME);
    }
    if (!core12 && fast_shaders_) {
        exts.push_back(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
    }
    if (msrtss_enabled_) {
        exts.push_back(VK_EXT_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_EXTENSION_NAME);
    }

    precision.shaderInt8 = VK_FALSE;
    precision.pNext = msrtss_enabled_ ? &msrtss : nullptr;
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, graphics_family_, 1, &priority };
    VkDeviceCreateInfo dci { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, fast_shaders_ ? &precision : precision.pNext, 0, 1, &queue, 0, nullptr,
        static_cast<uint32_t>(exts.size()), exts.data(), &enabled_features_ };
    VkResult res = vkCreateDevice(physical_device_, &dci, nullptr, &device_);
    if (res != VK_SUCCESS && (dci.pNext || dci.enabledExtensionCount > required)) {
        ps2_log("[vk] retrying device creation without optional features (%d)", static_cast<int>(res));
        fast_shaders_ = msrtss_enabled_ = has_memory_budget_ = false;
        depth_resolve_ = core12;
        dci.pNext = nullptr;
        dci.enabledExtensionCount = required;
        res = vkCreateDevice(physical_device_, &dci, nullptr, &device_);
    }
    if (res != VK_SUCCESS) {
        device_ = VK_NULL_HANDLE;
        ps2_log("[vk] vkCreateDevice failed (%d)", static_cast<int>(res));
        return false;
    }
    volkLoadDevice(device_);
    if (depth_resolve_) {
        create_render_pass_2_ = core12 ? vkCreateRenderPass2 : vkCreateRenderPass2KHR;
    }
    vkGetDeviceQueue(device_, graphics_family_, 0, &graphics_queue_);
    return true;
}

bool Context::create_allocator()
{
    VmaVulkanFunctions funcs {};
    funcs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    funcs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci {};
    aci.physicalDevice = physical_device_; aci.device = device_; aci.instance = instance_;
    aci.vulkanApiVersion = api_version_; aci.pVulkanFunctions = &funcs;
    // Limit allocation stalls when streaming field meshes on Turnip.
    if (driver_id_ == VK_DRIVER_ID_MESA_TURNIP) {
        aci.preferredLargeHeapBlockSize = 4u * 1024u * 1024u;
    }
    if (has_memory_budget_) aci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    if (VkResult res = vmaCreateAllocator(&aci, &allocator_); res != VK_SUCCESS) {
        ps2_log("[vk] vmaCreateAllocator failed (%d)", static_cast<int>(res));
        return false;
    }
    return true;
}

bool Context::Create_Render_Pass_2(const VkRenderPassCreateInfo2& info, VkRenderPass& pass) const
{
    return create_render_pass_2_ && create_render_pass_2_(device_, &info, nullptr, &pass) == VK_SUCCESS;
}

VkImageFormatProperties Context::Image_Properties(VkFormat format, VkImageUsageFlags usage, VkImageType type) const
{
    VkImageFormatProperties image {};
    if (vkGetPhysicalDeviceImageFormatProperties(physical_device_, format, type, VK_IMAGE_TILING_OPTIMAL, usage, 0, &image) != VK_SUCCESS) {
        return {};
    }
    return image;
}

VkSampleCountFlags Context::Scene_Sample_Counts() const
{
    if (!create_render_pass_2_) {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    const auto& limits = props_.limits;
    VkSampleCountFlags counts = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts & limits.framebufferStencilSampleCounts;
    counts &= Image_Properties(depth_stencil_format_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT).sampleCounts;
    counts &= Image_Properties(VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT).sampleCounts;
    if (modern_lighting_) {
        counts &= Image_Properties(hdr_color_format_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT).sampleCounts;
    }
    return VK_SAMPLE_COUNT_1_BIT | (counts & (VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT));
}

bool Context::submit_immediate(const std::function<void(VkCommandBuffer)>& fn)
{
    std::lock_guard<std::mutex> lock(queue_mutex_);
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    if (vkResetFences(device_, 1, &imm_fence_) != VK_SUCCESS || vkResetCommandBuffer(imm_cmd_, 0) != VK_SUCCESS
        || vkBeginCommandBuffer(imm_cmd_, &bi) != VK_SUCCESS) return false;
    fn(imm_cmd_);
    VkSubmitInfo si { VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &imm_cmd_, 0, nullptr };
    return vkEndCommandBuffer(imm_cmd_) == VK_SUCCESS
        && vkQueueSubmit(graphics_queue_, 1, &si, imm_fence_) == VK_SUCCESS
        && vkWaitForFences(device_, 1, &imm_fence_, VK_TRUE, UINT64_MAX) == VK_SUCCESS;
}

VkShaderModule Context::create_shader_module(const unsigned char* spv, size_t size) const
{
    VkShaderModuleCreateInfo ci { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, size, reinterpret_cast<const uint32_t*>(spv) };
    VkShaderModule mod = VK_NULL_HANDLE;
    return vkCreateShaderModule(device_, &ci, nullptr, &mod) == VK_SUCCESS ? mod : VK_NULL_HANDLE;
}

MemoryTelemetry Context::memory_telemetry() const
{
    MemoryTelemetry t;
    if (!allocator_) return t;
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS] {};
    vmaGetHeapBudgets(allocator_, budgets);
    VkPhysicalDeviceMemoryProperties mp {};
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mp);
    for (uint32_t i = 0; i < mp.memoryHeapCount; i++) {
        if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            t.device_used_bytes += budgets[i].usage;
            t.device_budget_bytes += budgets[i].budget;
        }
        t.vma_allocated_bytes += budgets[i].statistics.allocationBytes;
        t.vma_block_bytes += budgets[i].statistics.blockBytes;
        t.vma_allocation_count += budgets[i].statistics.allocationCount;
    }
    return t;
}

std::string Context::pipeline_cache_path() const
{
    std::string dir = ps2::exe_dir();
    return dir.empty() ? "vk_pipeline_cache.bin" : (std::filesystem::u8path(dir) / "vk_pipeline_cache.bin").u8string();
}

void Context::load_pipeline_cache()
{
    std::vector<char> data;
    if (std::ifstream f(std::filesystem::u8path(pipeline_cache_path()), std::ios::binary | std::ios::ate); f.is_open()) {
        const std::streamsize sz = f.tellg();
        VkPipelineCacheHeaderVersionOne header {};
        f.seekg(0);
        if (sz >= static_cast<std::streamsize>(sizeof(header)) && sz <= 128 * 1024 * 1024 && f.read(reinterpret_cast<char*>(&header), sizeof(header)) &&
            header.headerSize == sizeof(header) && header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
            header.vendorID == props_.vendorID && header.deviceID == props_.deviceID && !std::memcmp(header.pipelineCacheUUID, props_.pipelineCacheUUID, VK_UUID_SIZE)) {
            data.resize(static_cast<size_t>(sz));
            f.seekg(0);
            if (!f.read(data.data(), sz)) {
                data.clear();
            }
        }
    }
    VkPipelineCacheCreateInfo ci { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, nullptr, 0, data.size(), data.empty() ? nullptr : data.data() };
    if (vkCreatePipelineCache(device_, &ci, nullptr, &pipeline_cache_) != VK_SUCCESS) {
        ci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
        if (data.empty() || vkCreatePipelineCache(device_, &ci, nullptr, &pipeline_cache_) != VK_SUCCESS) {
            pipeline_cache_ = VK_NULL_HANDLE;
        }
    }
}

void Context::save_pipeline_cache() const
{
    size_t sz = 0;
    if (!device_ || !pipeline_cache_ || vkGetPipelineCacheData(device_, pipeline_cache_, &sz, nullptr) != VK_SUCCESS || !sz) return;
    std::vector<char> data(sz);
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &sz, data.data()) != VK_SUCCESS) return;
    std::filesystem::path path = std::filesystem::u8path(pipeline_cache_path());
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    bool ok = false;
    if (std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f.is_open()) {
        f.write(data.data(), static_cast<std::streamsize>(sz));
        ok = static_cast<bool>(f);
    }
    std::error_code ec;
    if (ok) std::filesystem::rename(tmp, path, ec);
    if (!ok || ec) std::filesystem::remove(tmp, ec);
}

} // namespace vk
