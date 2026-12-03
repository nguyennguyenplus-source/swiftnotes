#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "swiftnote/renderer.hpp"

namespace swiftnote {

enum class LinuxRendererMode : uint8_t {
    Auto = 0,
    Cairo = 1,
    GpuVulkan = 2,
};

struct LinuxGpuProbe {
    bool        vulkan_loader_found = false;
    bool        vulkan_device_found = false;
    bool        is_software_rasterizer = false;
    uint32_t    vulkan_api_version = 0;
    std::string device_name;
    bool        skia_compiled_in = false;
};

// Dynamically probes libvulkan.so.1 via dlopen (zero hard link dependency so VMs & headless
// systems never fail to launch). Safe to call in headless Xvfb/CI environments.
[[nodiscard]] LinuxGpuProbe probe_linux_vulkan_support() noexcept;

// Resolves effective Linux renderer mode from CLI override -> SWIFTNOTE_RENDERER env -> saved pref -> probe.
[[nodiscard]] LinuxRendererMode resolve_linux_renderer_mode(
    uint32_t saved_pref,
    const char* cli_override,
    const LinuxGpuProbe& probe
) noexcept;

// Human-readable short summary of the active backend (shown in diagnostics / tests).
[[nodiscard]] std::string format_linux_gpu_status(
    LinuxRendererMode active_mode,
    const LinuxGpuProbe& probe
);

// Optional Tier-2 compile-time Skia + Vulkan IGpuRenderer factory.
// Returns nullptr when built without -DSWIFTNOTE_SKIA_ROOT or when Vulkan device init fails,
// allowing transparent fallback to Tier-1 GTK4 GPU/Vulkan or Cairo.
[[nodiscard]] std::unique_ptr<IGpuRenderer> create_skia_vulkan_renderer(
    std::function<void()> on_async_ready
);

} // namespace swiftnote
