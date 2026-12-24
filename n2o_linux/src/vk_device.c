/* Instance, device and swapchain. */
#include "render_vk.h"
#include "n2o/platform.h"

#include <SDL3/SDL_vulkan.h>
#include <stdlib.h>
#include <string.h>

static uint32_t validation_errors;

uint32_t rdvk_validation_errors(void) { return validation_errors; }

bool vk_ok(VkResult result, const char* what)
{
    if (result == VK_SUCCESS)
        return true;
    if (result == VK_ERROR_DEVICE_LOST)
        vk.lost = true;
    plat_log("vulkan: %s failed (%d)", what, (int)result);
    return false;
}

void vk_wait_idle(void)
{
    if (!vk.idle && vk.device)
        vk_ok(vkDeviceWaitIdle(vk.device), "vkDeviceWaitIdle");
    vk.idle = true;
}

static VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type, const VkDebugUtilsMessengerCallbackDataEXT* data, void* user)
{
    (void)user;
    if (type & ~(VkDebugUtilsMessageTypeFlagsEXT)VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT) {
        validation_errors++;            /* warnings count too: the goal is silence */
        plat_log("validation %s: %s", severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "error" : "warning",
                 data->pMessage);
    }
    return VK_FALSE;
}

static bool has_layer(const char* name)
{
    VkLayerProperties layers[64];
    uint32_t count = 64;
    vkEnumerateInstanceLayerProperties(&count, layers);
    for (uint32_t i = 0; i < count; i++)
        if (!strcmp(layers[i].layerName, name))
            return true;
    return false;
}

static bool create_instance(void)
{
    const char* extensions[16];
    uint32_t extension_count = 0;
    if (vk.window) {
        uint32_t needed = 0;
        const char* const* names = SDL_Vulkan_GetInstanceExtensions(&needed);
        if (!names || needed > 14) {
            plat_log("vulkan: SDL reports no surface support: %s", SDL_GetError());
            return false;
        }
        for (; extension_count < needed; extension_count++)
            extensions[extension_count] = names[extension_count];
    }
    static const char layer[] = "VK_LAYER_KHRONOS_validation";
    const char* layers[1] = { layer };
    const char* wanted = getenv("N2O_VALIDATION");
    const bool validate = wanted && *wanted && strcmp(wanted, "0") != 0;
    if (validate && !has_layer(layer)) {
        plat_log("vulkan: N2O_VALIDATION is set but %s is not installed", layer);
        return false;
    }
    const VkDebugUtilsMessengerCreateInfoEXT messenger = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = on_message,
    };
    static const VkValidationFeatureEnableEXT sync = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    const VkValidationFeaturesEXT features = { .sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT, .pNext = &messenger,
        .enabledValidationFeatureCount = 1, .pEnabledValidationFeatures = &sync };
    if (validate) {
        extensions[extension_count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        extensions[extension_count++] = VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
    }
    const VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "n2o", .apiVersion = VK_API_VERSION_1_3 };
    const VkInstanceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pNext = validate ? &features : NULL,
        .pApplicationInfo = &app,
        .enabledLayerCount = validate ? 1 : 0, .ppEnabledLayerNames = layers,
        .enabledExtensionCount = extension_count, .ppEnabledExtensionNames = extensions,
    };
    if (!vk_ok(vkCreateInstance(&info, NULL, &vk.instance), "vkCreateInstance"))
        return false;
    if (validate) {
        const PFN_vkCreateDebugUtilsMessengerEXT create = (PFN_vkCreateDebugUtilsMessengerEXT)
            vkGetInstanceProcAddr(vk.instance, "vkCreateDebugUtilsMessengerEXT");
        if (!create || !vk_ok(create(vk.instance, &messenger, NULL, &vk.messenger), "debug messenger"))
            return false;
        plat_log("vulkan: validation on");
    }
    return true;
}

/* 0: unusable. Sets *family. */
static int score_device(VkPhysicalDevice device, uint32_t* family)
{
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(device, &p);
    if (p.apiVersion < VK_API_VERSION_1_3)
        return 0;
    VkFormatProperties depth;
    vkGetPhysicalDeviceFormatProperties(device, DEPTH_FORMAT, &depth);
    if (!(depth.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
        return 0;
    VkQueueFamilyProperties families[16];
    uint32_t count = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families);
    for (uint32_t i = 0; i < count; i++) {
        VkBool32 present = VK_TRUE;
        if (vk.surface && vkGetPhysicalDeviceSurfaceSupportKHR(device, i, vk.surface, &present) != VK_SUCCESS)
            present = VK_FALSE;
        if (!(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) || !present)
            continue;
        *family = i;
        return p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4
             : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3
             : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 1 : 2;
    }
    return 0;
}

static bool pick_device(void)
{
    VkPhysicalDevice devices[16];
    uint32_t count = 16;
    const VkResult r = vkEnumeratePhysicalDevices(vk.instance, &count, devices);
    if (r != VK_INCOMPLETE && !vk_ok(r, "vkEnumeratePhysicalDevices"))
        return false;
    int best = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t family = 0;
        const int score = score_device(devices[i], &family);
        if (score > best) {
            best = score;
            vk.physical = devices[i];
            vk.family = family;
        }
    }
    if (!best) {
        plat_log("vulkan: no Vulkan 1.3 device%s", vk.surface ? " can draw to this window" : "");
        return false;
    }
    vkGetPhysicalDeviceProperties(vk.physical, &vk.properties);
    vkGetPhysicalDeviceMemoryProperties(vk.physical, &vk.memory);
    const VkSampleCountFlags counts = vk.properties.limits.framebufferColorSampleCounts &
                                      vk.properties.limits.framebufferDepthSampleCounts;
    vk.samples = counts & VK_SAMPLE_COUNT_4_BIT ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT;
    plat_log("vulkan: %s, %dx MSAA", vk.properties.deviceName, (int)vk.samples);
    return true;
}

bool vk_device_create(void)
{
    if (!create_instance())
        return false;
    if (vk.window && !SDL_Vulkan_CreateSurface(vk.window, vk.instance, NULL, &vk.surface)) {
        plat_log("vulkan: no surface: %s", SDL_GetError());
        return false;
    }
    if (!pick_device())
        return false;

    VkPhysicalDeviceFeatures have;
    vkGetPhysicalDeviceFeatures(vk.physical, &have);
    VkPhysicalDeviceVulkan13Features features13 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .dynamicRendering = VK_TRUE, .synchronization2 = VK_TRUE,
        .shaderTerminateInvocation = VK_TRUE, .shaderDemoteToHelperInvocation = VK_TRUE,    /* `discard` in SPIR-V 1.6 */
    };
    const VkPhysicalDeviceFeatures2 features = { .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = &features13, .features = { .samplerAnisotropy = have.samplerAnisotropy } };
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = vk.family, .queueCount = 1, .pQueuePriorities = &priority };
    const char* extensions[1] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    const VkDeviceCreateInfo info = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &features,
        .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
        .enabledExtensionCount = vk.surface ? 1 : 0, .ppEnabledExtensionNames = extensions };
    if (!vk_ok(vkCreateDevice(vk.physical, &info, NULL, &vk.device), "vkCreateDevice"))
        return false;
    vkGetDeviceQueue(vk.device, vk.family, 0, &vk.queue);

    for (int i = 0; i < 4; i++) {
        const bool plain = i >= 2;
        const VkFilter filter = plain ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        const VkSamplerAddressMode address = i & 1 ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        const float limit = vk.properties.limits.maxSamplerAnisotropy;
        const VkSamplerCreateInfo sampler = { .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter = filter, .minFilter = filter, .mipmapMode = plain ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = address, .addressModeV = address, .addressModeW = address,
            .anisotropyEnable = have.samplerAnisotropy && !plain, .maxAnisotropy = limit < 16.0f ? limit : 16.0f,
            .maxLod = plain ? 0.0f : VK_LOD_CLAMP_NONE };
        if (!vk_ok(vkCreateSampler(vk.device, &sampler, NULL, &vk.samplers[i]), "vkCreateSampler"))
            return false;
    }
    vk.idle = true;
    vk.swap_dirty = true;
    return true;
}

void vk_device_destroy(void)
{
    if (vk.device) {
        vk_swapchain_destroy();
        for (int i = 0; i < 4; i++)
            vkDestroySampler(vk.device, vk.samplers[i], NULL);
        vkDestroyDevice(vk.device, NULL);
    }
    if (vk.surface)
        vkDestroySurfaceKHR(vk.instance, vk.surface, NULL);
    if (vk.messenger) {
        const PFN_vkDestroyDebugUtilsMessengerEXT destroy = (PFN_vkDestroyDebugUtilsMessengerEXT)
            vkGetInstanceProcAddr(vk.instance, "vkDestroyDebugUtilsMessengerEXT");
        destroy(vk.instance, vk.messenger, NULL);
    }
    if (vk.instance)
        vkDestroyInstance(vk.instance, NULL);
}

void vk_swapchain_destroy(void)
{
    vk_wait_idle();
    for (uint32_t i = 0; i < vk.swap_count; i++)
        vkDestroySemaphore(vk.device, vk.swap_ready[i], NULL);
    vk.swap_count = 0;
    if (vk.swapchain)
        vkDestroySwapchainKHR(vk.device, vk.swapchain, NULL);
    vk.swapchain = VK_NULL_HANDLE;
}

/* The picture is copied in, already in display gamma, so an sRGB format would encode it twice. */
static bool pick_surface_format(VkSurfaceFormatKHR* out)
{
    VkSurfaceFormatKHR formats[64];
    uint32_t count = 64;
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(vk.physical, vk.surface, &count, formats) < 0)
        return false;
    static const VkFormat wanted[] = { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
        VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_A2R10G10B10_UNORM_PACK32 };
    for (size_t w = 0; w < sizeof wanted / sizeof *wanted; w++)
        for (uint32_t i = 0; i < count; i++)
            if (formats[i].format == wanted[w] && formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                *out = formats[i];
                return true;
            }
    return false;
}

bool vk_swapchain_build(void)
{
    VkSurfaceCapabilitiesKHR caps;
    VkSurfaceFormatKHR format;
    vk_wait_idle();
    if (!vk_ok(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.physical, vk.surface, &caps), "surface capabilities"))
        return false;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)         /* Wayland: the window takes the swapchain's size */
        extent = (VkExtent2D){ (uint32_t)vk.width, (uint32_t)vk.height };
    if (!extent.width || !extent.height) {  /* minimised */
        vk_swapchain_destroy();
        return false;
    }
    if (!pick_surface_format(&format) || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        plat_log("vulkan: the window has no usable surface format");
        vk.lost = true;
        return false;
    }
    uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount && count > caps.maxImageCount)
        count = caps.maxImageCount;
    const VkSwapchainKHR old = vk.swapchain;
    const VkSwapchainCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = vk.surface,
        .minImageCount = count, .imageFormat = format.format, .imageColorSpace = format.colorSpace,
        .imageExtent = extent, .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = caps.currentTransform,
        .compositeAlpha = caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                        ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE, .oldSwapchain = old,
    };
    VkSwapchainKHR created = VK_NULL_HANDLE;
    const bool made = vk_ok(vkCreateSwapchainKHR(vk.device, &info, NULL, &created), "vkCreateSwapchainKHR");
    vk_swapchain_destroy();
    if (!made)
        return false;
    vk.swapchain = created;
    vk.swap_extent = extent;
    count = MAX_SWAP_IMAGES;
    /* VK_INCOMPLETE would leave images we cannot name, so it is a failure too. */
    if (!vk_ok(vkGetSwapchainImagesKHR(vk.device, created, &count, vk.swap_images), "swapchain images")) {
        vk_swapchain_destroy();
        return false;
    }
    const VkSemaphoreCreateInfo semaphore = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (; vk.swap_count < count; vk.swap_count++)
        if (!vk_ok(vkCreateSemaphore(vk.device, &semaphore, NULL, &vk.swap_ready[vk.swap_count]), "vkCreateSemaphore")) {
            vk_swapchain_destroy();
            return false;
        }
    vk.swap_dirty = false;
    return true;
}
