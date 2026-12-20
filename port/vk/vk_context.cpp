// Vulkan 1.2/1.3 instance, physical/logical device, VMA allocator, and pipeline cache.
#include "vk/vk_context.h"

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

// Phones with Vulkan 1.1 are common: the shaders are made for it there (CMakeLists.txt).
#ifdef __ANDROID__
constexpr uint32_t kLowest = VK_API_VERSION_1_1;
#else
constexpr uint32_t kLowest = VK_API_VERSION_1_2;
#endif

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

    if (!create_instance(window)) { shutdown(); return false; }
#ifdef IMOQ_VK_SDL
    if (window && !SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_)) {
        ps2_log("[vk] SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        shutdown();
        return false;
    }
#endif
    if (!pick_physical_device() || !create_device() || !create_allocator()) { shutdown(); return false; }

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
        save_pipeline_cache();
        if (pipeline_cache_) { vkDestroyPipelineCache(device_, pipeline_cache_, nullptr); pipeline_cache_ = VK_NULL_HANDLE; }
        if (imm_fence_) { vkDestroyFence(device_, imm_fence_, nullptr); imm_fence_ = VK_NULL_HANDLE; }
        if (imm_pool_) { vkDestroyCommandPool(device_, imm_pool_, nullptr); imm_pool_ = VK_NULL_HANDLE; imm_cmd_ = VK_NULL_HANDLE; }
        if (allocator_) { vmaDestroyAllocator(allocator_); allocator_ = VK_NULL_HANDLE; }
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE; graphics_queue_ = VK_NULL_HANDLE;
    }
#ifdef IMOQ_VK_SDL
    if (surface_ && instance_) { SDL_Vulkan_DestroySurface(instance_, surface_, nullptr); surface_ = VK_NULL_HANDLE; }
#endif
    if (debug_messenger_ && instance_ && vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(instance_, debug_messenger_, nullptr);
        debug_messenger_ = VK_NULL_HANDLE;
    }
    if (instance_) { vkDestroyInstance(instance_, nullptr); instance_ = VK_NULL_HANDLE; }
    physical_device_ = VK_NULL_HANDLE;
}

bool Context::create_instance(SDL_Window* window)
{
    api_version_ = std::clamp(volkGetInstanceVersion(), kLowest, uint32_t(VK_API_VERSION_1_3));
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

    const char* dbg = std::getenv("IMOQ_VK_DEBUG");
    bool has_dbg_ext = has_name(avail_exts, VK_EXT_DEBUG_UTILS_EXTENSION_NAME, [](const auto& e) { return e.extensionName; });
    if (dbg && *dbg && *dbg != '0' && has_name(avail_layers, "VK_LAYER_KHRONOS_validation", [](const auto& l) { return l.layerName; })) {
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

bool Context::pick_physical_device()
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance_, &count, nullptr);
    if (!count) { ps2_log("[vk] no Vulkan physical devices found"); return false; }
    std::vector<VkPhysicalDevice> devs(count);
    vkEnumeratePhysicalDevices(instance_, &count, devs.data());

    int best_score = -1;
    VkPhysicalDevice best_dev = VK_NULL_HANDLE;
    uint32_t best_family = UINT32_MAX;

    for (VkPhysicalDevice pd : devs) {
        VkPhysicalDeviceProperties props {};
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.apiVersion < kLowest) continue;

        uint32_t ec = 0, qc = 0;
        vkEnumerateDeviceExtensionProperties(pd, nullptr, &ec, nullptr);
        std::vector<VkExtensionProperties> exts(ec);
        vkEnumerateDeviceExtensionProperties(pd, nullptr, &ec, exts.data());
        if (surface_ && !has_name(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME, [](const auto& e) { return e.extensionName; })) continue;

        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, nullptr);
        std::vector<VkQueueFamilyProperties> qprops(qc);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, qprops.data());

        uint32_t fam = UINT32_MAX;
        for (uint32_t i = 0; i < qc; i++) {
            if (!(qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            VkBool32 present = VK_TRUE;
            if (surface_) vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, surface_, &present);
            if (present) { fam = i; break; }
        }
        if (fam == UINT32_MAX) continue;

        int score = 100 + (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000
                         : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 500 : 0);
        if (score > best_score) { best_score = score; best_dev = pd; best_family = fam; }
    }
    if (!best_dev) { ps2_log("[vk] no suitable Vulkan 1.%u+ GPU found", VK_API_VERSION_MINOR(kLowest)); return false; }

    physical_device_ = best_dev;
    graphics_family_ = best_family;
    vkGetPhysicalDeviceProperties(physical_device_, &props_);
    gpu_name_ = props_.deviceName;
    api_version_ = std::min(api_version_, props_.apiVersion);

    depth_stencil_format_ = VK_FORMAT_D32_SFLOAT_S8_UINT;
    for (VkFormat f : { VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT }) {
        VkFormatProperties fp {};
        vkGetPhysicalDeviceFormatProperties(physical_device_, f, &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) { depth_stencil_format_ = f; break; }
    }
    return true;
}

bool Context::create_device()
{
    uint32_t ec = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ec, nullptr);
    std::vector<VkExtensionProperties> avail(ec);
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ec, avail.data());

    std::vector<const char*> exts;
    if (surface_) exts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    if (has_name(avail, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME, [](const auto& e) { return e.extensionName; })) {
        exts.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        has_memory_budget_ = true;
    }

    VkPhysicalDeviceFeatures sup {};
    vkGetPhysicalDeviceFeatures(physical_device_, &sup);
    enabled_features_ = {};
    enabled_features_.samplerAnisotropy = sup.samplerAnisotropy;
    enabled_features_.dualSrcBlend = sup.dualSrcBlend;
    enabled_features_.independentBlend = sup.independentBlend;
    enabled_features_.fillModeNonSolid = sup.fillModeNonSolid;
    enabled_features_.depthClamp = sup.depthClamp;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, graphics_family_, 1, &prio };
    VkPhysicalDeviceVulkan11Features vk11 { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES };
    vk11.shaderDrawParameters = VK_TRUE;
    VkDeviceCreateInfo dci { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &vk11, 0, 1, &qci, 0, nullptr,
        static_cast<uint32_t>(exts.size()), exts.data(), &enabled_features_ };

    if (VkResult res = vkCreateDevice(physical_device_, &dci, nullptr, &device_); res != VK_SUCCESS) {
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
    aci.physicalDevice = physical_device_; aci.device = device_; aci.instance = instance_;
    aci.vulkanApiVersion = api_version_; aci.pVulkanFunctions = &funcs;
    if (has_memory_budget_) aci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    if (VkResult res = vmaCreateAllocator(&aci, &allocator_); res != VK_SUCCESS) {
        ps2_log("[vk] vmaCreateAllocator failed (%d)", static_cast<int>(res));
        return false;
    }
    return true;
}

VkSampleCountFlagBits Context::max_msaa_samples() const
{
    VkSampleCountFlags c = props_.limits.framebufferColorSampleCounts & props_.limits.framebufferDepthSampleCounts;
    if (api_version_ < VK_API_VERSION_1_2) return VK_SAMPLE_COUNT_1_BIT; // (it resolves the depth too, 1.2's)
    return (c & VK_SAMPLE_COUNT_4_BIT) ? VK_SAMPLE_COUNT_4_BIT : (c & VK_SAMPLE_COUNT_2_BIT) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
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
        std::streamsize sz = f.tellg();
        if (sz > 0 && sz < 64 * 1024 * 1024) {
            data.resize(static_cast<size_t>(sz));
            f.seekg(0);
            if (!f.read(data.data(), sz)) data.clear();
        }
    }
    VkPipelineCacheCreateInfo ci { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, nullptr, 0, data.size(), data.empty() ? nullptr : data.data() };
    vkCreatePipelineCache(device_, &ci, nullptr, &pipeline_cache_);
}

void Context::save_pipeline_cache() const
{
    size_t sz = 0;
    if (!device_ || !pipeline_cache_ || vkGetPipelineCacheData(device_, pipeline_cache_, &sz, nullptr) != VK_SUCCESS || !sz) return;
    std::vector<char> data(sz);
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &sz, data.data()) != VK_SUCCESS) return;
    // (written aside and renamed into place: also saved during play, and a crash mid-write
    //  shouldn't leave half a file)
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
