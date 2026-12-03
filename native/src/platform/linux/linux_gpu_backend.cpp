#include "platform/linux/linux_gpu_backend.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>

namespace swiftnote {

namespace {

// Minimal Vulkan 1.0 ABI declarations for zero-dependency runtime probing via dlopen("libvulkan.so.1").
using VkResult = int32_t;
using VkInstance = void*;
using VkPhysicalDevice = void*;
using PFN_vkVoidFunction = void (*)();
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (*)(VkInstance, const char*);
using PFN_vkEnumerateInstanceVersion = VkResult (*)(uint32_t*);
using PFN_vkCreateInstance = VkResult (*)(const void*, const void*, VkInstance*);
using PFN_vkDestroyInstance = void (*)(VkInstance, const void*);
using PFN_vkEnumeratePhysicalDevices = VkResult (*)(VkInstance, uint32_t*, VkPhysicalDevice*);
using PFN_vkGetPhysicalDeviceProperties = void (*)(VkPhysicalDevice, void*);

struct MinVkApplicationInfo {
    uint32_t    sType;
    const void* pNext;
    const char* pApplicationName;
    uint32_t    applicationVersion;
    const char* pEngineName;
    uint32_t    engineVersion;
    uint32_t    apiVersion;
};

struct MinVkInstanceCreateInfo {
    uint32_t                    sType;
    const void*                 pNext;
    uint32_t                    flags;
    const MinVkApplicationInfo* pApplicationInfo;
    uint32_t                    enabledLayerCount;
    const char* const*          ppEnabledLayerNames;
    uint32_t                    enabledExtensionCount;
    const char* const*          ppEnabledExtensionNames;
};

struct MinVkPhysicalDeviceProperties {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    uint32_t deviceType; // 1=integrated, 2=discrete, 3=virtual, 4=cpu
    char     deviceName[256];
    uint8_t  padding[1024];
};

bool iequals_ascii(const char* a, const char* b) noexcept {
    if (!a || !b) return false;
    while (*a && *b) {
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool contains_ci(const std::string& hay, const char* needle) noexcept {
    if (!needle || !*needle) return false;
    std::string lo = hay;
    for (char& c : lo) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::string nd = needle;
    for (char& c : nd) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return lo.find(nd) != std::string::npos;
}

} // namespace

LinuxGpuProbe probe_linux_vulkan_support() noexcept {
    LinuxGpuProbe out{};
#ifdef SWIFTNOTE_WITH_SKIA_VULKAN
    out.skia_compiled_in = true;
#endif

    void* lib = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) {
        return out;
    }
    out.vulkan_loader_found = true;

    auto get_proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    if (!get_proc) {
        dlclose(lib);
        return out;
    }

    auto enum_ver = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(get_proc(nullptr, "vkEnumerateInstanceVersion"));
    if (enum_ver) {
        uint32_t ver = 0;
        if (enum_ver(&ver) == 0) {
            out.vulkan_api_version = ver;
        }
    } else {
        out.vulkan_api_version = (1u << 22);
    }

    auto create_inst = reinterpret_cast<PFN_vkCreateInstance>(get_proc(nullptr, "vkCreateInstance"));
    if (!create_inst) {
        dlclose(lib);
        return out;
    }

    MinVkApplicationInfo app_info{};
    app_info.sType = 0; // VK_STRUCTURE_TYPE_APPLICATION_INFO
    app_info.pApplicationName = "SwiftNoteS";
    app_info.applicationVersion = 1;
    app_info.pEngineName = "SwiftNoteS";
    app_info.engineVersion = 1;
    app_info.apiVersion = (1u << 22); // VK_API_VERSION_1_0

    MinVkInstanceCreateInfo ci{};
    ci.sType = 1; // VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO
    ci.pApplicationInfo = &app_info;

    VkInstance inst = nullptr;
    if (create_inst(&ci, nullptr, &inst) != 0 || !inst) {
        dlclose(lib);
        return out;
    }

    auto destroy_inst = reinterpret_cast<PFN_vkDestroyInstance>(get_proc(inst, "vkDestroyInstance"));
    auto enum_devs = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get_proc(inst, "vkEnumeratePhysicalDevices"));
    auto get_props = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get_proc(inst, "vkGetPhysicalDeviceProperties"));

    if (enum_devs && get_props) {
        uint32_t count = 0;
        if (enum_devs(inst, &count, nullptr) == 0 && count > 0) {
            const uint32_t capped = std::min<uint32_t>(count, 8u);
            VkPhysicalDevice devs[8]{};
            uint32_t n = capped;
            if (enum_devs(inst, &n, devs) == 0 && n > 0) {
                // Prefer discrete/integrated hardware GPUs over CPU software rasterizers (llvmpipe/lavapipe)
                bool found_hw = false;
                for (uint32_t i = 0; i < n; ++i) {
                    MinVkPhysicalDeviceProperties props{};
                    get_props(devs[i], &props);
                    props.deviceName[255] = '\0';
                    const std::string name(props.deviceName);
                    const bool is_sw = (props.deviceType == 4u) ||
                                       contains_ci(name, "llvmpipe") ||
                                       contains_ci(name, "lavapipe") ||
                                       contains_ci(name, "swiftshader");
                    if (!is_sw) {
                        out.vulkan_device_found = true;
                        out.is_software_rasterizer = false;
                        out.device_name = name;
                        if (props.apiVersion > out.vulkan_api_version) {
                            out.vulkan_api_version = props.apiVersion;
                        }
                        found_hw = true;
                        break;
                    }
                    if (out.device_name.empty()) {
                        out.device_name = name;
                        out.is_software_rasterizer = true;
                    }
                }
                if (!found_hw && !out.device_name.empty()) {
                    out.vulkan_device_found = false;
                    out.is_software_rasterizer = true;
                }
            }
        }
    }

    if (destroy_inst) destroy_inst(inst, nullptr);
    dlclose(lib);
    return out;
}

LinuxRendererMode resolve_linux_renderer_mode(
    uint32_t saved_pref,
    const char* cli_override,
    const LinuxGpuProbe& probe
) noexcept {
    auto parse_str = [](const char* s, LinuxRendererMode& out) -> bool {
        if (!s || !*s) return false;
        if (iequals_ascii(s, "cairo") || iequals_ascii(s, "cpu")) {
            out = LinuxRendererMode::Cairo;
            return true;
        }
        if (iequals_ascii(s, "vulkan") || iequals_ascii(s, "gpu") || iequals_ascii(s, "skia")) {
            out = LinuxRendererMode::GpuVulkan;
            return true;
        }
        if (iequals_ascii(s, "auto")) {
            out = LinuxRendererMode::Auto;
            return true;
        }
        return false;
    };

    LinuxRendererMode requested = LinuxRendererMode::Auto;
    if (!parse_str(cli_override, requested)) {
        const char* env_val = std::getenv("SWIFTNOTE_RENDERER");
        if (!parse_str(env_val, requested)) {
            if (saved_pref == 1u) requested = LinuxRendererMode::Cairo;
            else if (saved_pref == 2u) requested = LinuxRendererMode::GpuVulkan;
            else requested = LinuxRendererMode::Auto;
        }
    }

    if (requested == LinuxRendererMode::Cairo) {
        return LinuxRendererMode::Cairo;
    }
    if (requested == LinuxRendererMode::GpuVulkan) {
        return probe.vulkan_device_found ? LinuxRendererMode::GpuVulkan : LinuxRendererMode::Cairo;
    }
    // Auto: engage hardware Vulkan GPU compositing whenever a non-software Vulkan device is present
    return (probe.vulkan_device_found && !probe.is_software_rasterizer)
        ? LinuxRendererMode::GpuVulkan
        : LinuxRendererMode::Cairo;
}

std::string format_linux_gpu_status(LinuxRendererMode active_mode, const LinuxGpuProbe& probe) {
    char buf[256]{};
    const uint32_t maj = (probe.vulkan_api_version >> 22) & 0x7Fu;
    const uint32_t min = (probe.vulkan_api_version >> 12) & 0x3FFu;
    if (active_mode == LinuxRendererMode::GpuVulkan) {
        std::snprintf(
            buf,
            sizeof(buf),
            "GPU Vulkan %u.%u (%s)%s",
            maj,
            min,
            probe.device_name.empty() ? "Hardware GPU" : probe.device_name.c_str(),
            probe.skia_compiled_in ? " [Skia]" : " [GTK4 GskVulkan]"
        );
        return buf;
    }
    if (probe.is_software_rasterizer) {
        return "Cairo (VM / Software GPU fallback)";
    }
    return "Cairo (O(1) incremental backing surface)";
}

#ifndef SWIFTNOTE_WITH_SKIA_VULKAN
std::unique_ptr<IGpuRenderer> create_skia_vulkan_renderer(std::function<void()> /*on_async_ready*/) {
    return nullptr;
}
#endif

} // namespace swiftnote
