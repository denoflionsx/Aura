// Vulkan 1.2/1.3 instance, physical/logical device, VMA allocator, and pipeline cache.
#include "vk/vk_context.h"

#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace vk {

namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data,
    void*)
{
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        const char* tag = (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "ERROR" : "WARN";
        ps2_log("[vk:%s] %s", tag, data && data->pMessage ? data->pMessage : "(null)");
    }
    return VK_FALSE;
}

bool has_extension(const std::vector<VkExtensionProperties>& exts, const char* name)
{
    for (const auto& e : exts) {
        if (std::strcmp(e.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

bool has_layer(const std::vector<VkLayerProperties>& layers, const char* name)
{
    for (const auto& l : layers) {
        if (std::strcmp(l.layerName, name) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

Context::~Context()
{
    shutdown();
}

bool Context::init(SDL_Window* window)
{
    if (device_ != VK_NULL_HANDLE) {
        return true;
    }

    auto proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!proc) {
        ps2_log("[vk] SDL_Vulkan_GetVkGetInstanceProcAddr failed: %s", SDL_GetError());
        return false;
    }
    volkInitializeCustom(proc);

    if (!create_instance(window)) {
        shutdown();
        return false;
    }

    if (window) {
        if (!SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
            ps2_log("[vk] SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
            shutdown();
            return false;
        }
    }

    if (!pick_physical_device() || !create_device() || !create_allocator()) {
        shutdown();
        return false;
    }

    // Immediate submission pool + fence
    VkCommandPoolCreateInfo pci {};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pci.queueFamilyIndex = graphics_family_;
    if (vkCreateCommandPool(device_, &pci, nullptr, &imm_pool_) != VK_SUCCESS) {
        ps2_log("[vk] failed to create immediate command pool");
        shutdown();
        return false;
    }

    VkCommandBufferAllocateInfo cbai {};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = imm_pool_;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device_, &cbai, &imm_cmd_) != VK_SUCCESS) {
        ps2_log("[vk] failed to allocate immediate command buffer");
        shutdown();
        return false;
    }

    VkFenceCreateInfo fci {};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (vkCreateFence(device_, &fci, nullptr, &imm_fence_) != VK_SUCCESS) {
        ps2_log("[vk] failed to create immediate fence");
        shutdown();
        return false;
    }

    load_pipeline_cache();

    ps2_log("[vk] initialized on %s (Vulkan %u.%u.%u, validation=%s, aniso=%.0fx, dualSrc=%d)",
        gpu_name_.c_str(),
        VK_API_VERSION_MAJOR(api_version_),
        VK_API_VERSION_MINOR(api_version_),
        VK_API_VERSION_PATCH(api_version_),
        validation_enabled_ ? "on" : "off",
        has_anisotropy() ? max_anisotropy() : 1.0f,
        has_dual_src_blend() ? 1 : 0);
    return true;
}

void Context::shutdown()
{
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
        save_pipeline_cache();
        if (pipeline_cache_ != VK_NULL_HANDLE) {
            vkDestroyPipelineCache(device_, pipeline_cache_, nullptr);
            pipeline_cache_ = VK_NULL_HANDLE;
        }
        if (imm_fence_ != VK_NULL_HANDLE) {
            vkDestroyFence(device_, imm_fence_, nullptr);
            imm_fence_ = VK_NULL_HANDLE;
        }
        if (imm_pool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, imm_pool_, nullptr);
            imm_pool_ = VK_NULL_HANDLE;
            imm_cmd_ = VK_NULL_HANDLE;
        }
        if (allocator_ != VK_NULL_HANDLE) {
            vmaDestroyAllocator(allocator_);
            allocator_ = VK_NULL_HANDLE;
        }
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
        graphics_queue_ = VK_NULL_HANDLE;
    }
    if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
        SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    if (debug_messenger_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE && vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(instance_, debug_messenger_, nullptr);
        debug_messenger_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
    physical_device_ = VK_NULL_HANDLE;
}

bool Context::create_instance(SDL_Window* window)
{
    uint32_t loader_ver = volkGetInstanceVersion();
    api_version_ = (loader_ver >= VK_API_VERSION_1_3) ? VK_API_VERSION_1_3 : VK_API_VERSION_1_2;

    uint32_t ext_count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> avail_exts(ext_count);
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, avail_exts.data());

    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> avail_layers(layer_count);
    vkEnumerateInstanceLayerProperties(&layer_count, avail_layers.data());

    std::vector<const char*> exts;
    if (window) {
        Uint32 sdl_count = 0;
        const char* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_count);
        if (!sdl_exts) {
            ps2_log("[vk] SDL_Vulkan_GetInstanceExtensions failed: %s", SDL_GetError());
            return false;
        }
        for (Uint32 i = 0; i < sdl_count; i++) {
            exts.push_back(sdl_exts[i]);
        }
    }

    const char* dbg_env = std::getenv("IMOQ_VK_DEBUG");
    bool want_debug = dbg_env && *dbg_env && *dbg_env != '0';
    std::vector<const char*> layers;
    if (want_debug && has_layer(avail_layers, "VK_LAYER_KHRONOS_validation")) {
        layers.push_back("VK_LAYER_KHRONOS_validation");
        validation_enabled_ = true;
        if (has_extension(avail_exts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
            exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
    }

    VkApplicationInfo app {};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "IMOQ_Recomp";
    app.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
    app.pEngineName = "IMOQ Native Vulkan";
    app.engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
    app.apiVersion = api_version_;

    VkInstanceCreateInfo ici {};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledLayerCount = static_cast<uint32_t>(layers.size());
    ici.ppEnabledLayerNames = layers.data();
    ici.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    ici.ppEnabledExtensionNames = exts.data();

    VkDebugUtilsMessengerCreateInfoEXT dbg_ci {};
    if (validation_enabled_ && has_extension(avail_exts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
        dbg_ci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        dbg_ci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        dbg_ci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
            | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        dbg_ci.pfnUserCallback = debug_callback;
        ici.pNext = &dbg_ci;
    }

    VkResult res = vkCreateInstance(&ici, nullptr, &instance_);
    if (res != VK_SUCCESS) {
        ps2_log("[vk] vkCreateInstance failed (%d)", static_cast<int>(res));
        return false;
    }

    volkLoadInstanceOnly(instance_);

    if (validation_enabled_ && vkCreateDebugUtilsMessengerEXT) {
        vkCreateDebugUtilsMessengerEXT(instance_, &dbg_ci, nullptr, &debug_messenger_);
    }
    return true;
}

bool Context::pick_physical_device()
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance_, &count, nullptr);
    if (count == 0) {
        ps2_log("[vk] no Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> devs(count);
    vkEnumeratePhysicalDevices(instance_, &count, devs.data());

    int best_score = -1;
    VkPhysicalDevice best_dev = VK_NULL_HANDLE;
    uint32_t best_family = UINT32_MAX;

    for (VkPhysicalDevice pd : devs) {
        VkPhysicalDeviceProperties props {};
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.apiVersion < VK_API_VERSION_1_2) {
            continue;
        }

        uint32_t ext_count = 0;
        vkEnumerateDeviceExtensionProperties(pd, nullptr, &ext_count, nullptr);
        std::vector<VkExtensionProperties> exts(ext_count);
        vkEnumerateDeviceExtensionProperties(pd, nullptr, &ext_count, exts.data());
        if (surface_ != VK_NULL_HANDLE && !has_extension(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            continue;
        }

        uint32_t qcount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qcount, nullptr);
        std::vector<VkQueueFamilyProperties> qprops(qcount);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qcount, qprops.data());

        uint32_t family = UINT32_MAX;
        for (uint32_t i = 0; i < qcount; i++) {
            if (!(qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                continue;
            }
            if (surface_ != VK_NULL_HANDLE) {
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, surface_, &present);
                if (!present) {
                    continue;
                }
            }
            family = i;
            break;
        }
        if (family == UINT32_MAX) {
            continue;
        }

        int score = 100;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            score += 1000;
        }
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            score += 500;
        }
        if (score > best_score) {
            best_score = score;
            best_dev = pd;
            best_family = family;
        }
    }

    if (best_dev == VK_NULL_HANDLE) {
        ps2_log("[vk] no suitable Vulkan 1.2+ GPU found");
        return false;
    }

    physical_device_ = best_dev;
    graphics_family_ = best_family;
    vkGetPhysicalDeviceProperties(physical_device_, &props_);
    gpu_name_ = props_.deviceName;
    api_version_ = std::min(api_version_, props_.apiVersion);

    // Choose best depth/stencil format (prefer D32_SFLOAT_S8_UINT for reverse-Z + full-res stencil shadows).
    const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT };
    depth_stencil_format_ = VK_FORMAT_D32_SFLOAT_S8_UINT;
    for (VkFormat f : candidates) {
        VkFormatProperties fp {};
        vkGetPhysicalDeviceFormatProperties(physical_device_, f, &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            depth_stencil_format_ = f;
            break;
        }
    }
    return true;
}

bool Context::create_device()
{
    uint32_t ext_count = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> avail(ext_count);
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, avail.data());

    std::vector<const char*> exts;
    if (surface_ != VK_NULL_HANDLE) {
        exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }
    if (has_extension(avail, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME)) {
        exts.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        has_memory_budget_ = true;
    }

    VkPhysicalDeviceFeatures supported {};
    vkGetPhysicalDeviceFeatures(physical_device_, &supported);
    enabled_features_ = {};
    if (supported.samplerAnisotropy) enabled_features_.samplerAnisotropy = VK_TRUE;
    if (supported.dualSrcBlend) enabled_features_.dualSrcBlend = VK_TRUE;
    if (supported.independentBlend) enabled_features_.independentBlend = VK_TRUE;
    if (supported.fillModeNonSolid) enabled_features_.fillModeNonSolid = VK_TRUE;
    if (supported.depthClamp) enabled_features_.depthClamp = VK_TRUE;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci {};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = graphics_family_;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    VkPhysicalDeviceVulkan11Features vk11 {};
    vk11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    vk11.shaderDrawParameters = VK_TRUE; // Required for Slang SV_VertexID (SPIR-V DrawParameters capability)

    VkDeviceCreateInfo dci {};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = &vk11;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    dci.ppEnabledExtensionNames = exts.data();
    dci.pEnabledFeatures = &enabled_features_;

    VkResult res = vkCreateDevice(physical_device_, &dci, nullptr, &device_);
    if (res != VK_SUCCESS) {
        ps2_log("[vk] vkCreateDevice failed (%d)", static_cast<int>(res));
        return false;
    }

    volkLoadDevice(device_);
    vkGetDeviceQueue(device_, graphics_family_, 0, &graphics_queue_);
    return true;
}

bool Context::create_allocator()
{
    VmaVulkanFunctions funcs {};
    funcs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    funcs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo aci {};
    aci.physicalDevice = physical_device_;
    aci.device = device_;
    aci.instance = instance_;
    aci.vulkanApiVersion = api_version_;
    aci.pVulkanFunctions = &funcs;
    if (has_memory_budget_) {
        aci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    }

    VkResult res = vmaCreateAllocator(&aci, &allocator_);
    if (res != VK_SUCCESS) {
        ps2_log("[vk] vmaCreateAllocator failed (%d)", static_cast<int>(res));
        return false;
    }
    return true;
}

VkSampleCountFlagBits Context::max_msaa_samples() const
{
    VkSampleCountFlags counts = props_.limits.framebufferColorSampleCounts & props_.limits.framebufferDepthSampleCounts;
    if (counts & VK_SAMPLE_COUNT_4_BIT) return VK_SAMPLE_COUNT_4_BIT;
    if (counts & VK_SAMPLE_COUNT_2_BIT) return VK_SAMPLE_COUNT_2_BIT;
    return VK_SAMPLE_COUNT_1_BIT;
}

bool Context::submit_immediate(const std::function<void(VkCommandBuffer)>& fn)
{
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (vkResetFences(device_, 1, &imm_fence_) != VK_SUCCESS) {
        return false;
    }
    if (vkResetCommandBuffer(imm_cmd_, 0) != VK_SUCCESS) {
        return false;
    }
    VkCommandBufferBeginInfo bi {};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(imm_cmd_, &bi) != VK_SUCCESS) {
        return false;
    }

    fn(imm_cmd_);

    if (vkEndCommandBuffer(imm_cmd_) != VK_SUCCESS) {
        return false;
    }
    VkSubmitInfo si {};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &imm_cmd_;
    if (vkQueueSubmit(graphics_queue_, 1, &si, imm_fence_) != VK_SUCCESS) {
        return false;
    }
    return vkWaitForFences(device_, 1, &imm_fence_, VK_TRUE, UINT64_MAX) == VK_SUCCESS;
}

VkShaderModule Context::create_shader_module(const unsigned char* spv, size_t size) const
{
    VkShaderModuleCreateInfo ci {};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = size;
    ci.pCode = reinterpret_cast<const uint32_t*>(spv);
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device_, &ci, nullptr, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

MemoryTelemetry Context::memory_telemetry() const
{
    MemoryTelemetry t;
    if (allocator_ == VK_NULL_HANDLE) {
        return t;
    }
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
    if (dir.empty()) {
        return "vk_pipeline_cache.bin";
    }
    return (std::filesystem::u8path(dir) / "vk_pipeline_cache.bin").u8string();
}

void Context::load_pipeline_cache()
{
    std::vector<char> data;
    std::ifstream f(std::filesystem::u8path(pipeline_cache_path()), std::ios::binary | std::ios::ate);
    if (f.is_open()) {
        std::streamsize sz = f.tellg();
        if (sz > 0 && sz < 64 * 1024 * 1024) {
            data.resize(static_cast<size_t>(sz));
            f.seekg(0, std::ios::beg);
            if (!f.read(data.data(), sz)) {
                data.clear();
            }
        }
    }
    VkPipelineCacheCreateInfo ci {};
    ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    ci.initialDataSize = data.size();
    ci.pInitialData = data.empty() ? nullptr : data.data();
    vkCreatePipelineCache(device_, &ci, nullptr, &pipeline_cache_);
}

void Context::save_pipeline_cache() const
{
    if (device_ == VK_NULL_HANDLE || pipeline_cache_ == VK_NULL_HANDLE) {
        return;
    }
    size_t sz = 0;
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &sz, nullptr) != VK_SUCCESS || sz == 0) {
        return;
    }
    std::vector<char> data(sz);
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &sz, data.data()) != VK_SUCCESS) {
        return;
    }
    std::ofstream f(std::filesystem::u8path(pipeline_cache_path()), std::ios::binary | std::ios::trunc);
    if (f.is_open()) {
        f.write(data.data(), static_cast<std::streamsize>(sz));
    }
}

} // namespace vk
