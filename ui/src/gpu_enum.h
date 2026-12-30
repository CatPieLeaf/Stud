#pragma once

#include "stud/settings.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>


namespace stud::ui {

struct GpuInfo {
    uint32_t device_index = 0;  // the DRM card number
    std::string name;
    // Picks the GPU selection variable: PRIME offload for NVIDIA, DRI_PRIME for Mesa.
    uint32_t vendor_id = 0;
    bool discrete = false;
    // "pci-<address>", stable when card numbers change.
    std::string uuid;
    // The kernel driver bound to the card: "nvidia" for NVIDIA's own, "nouveau" under NVK.
    std::string kernel_driver;
};

// The kernel's GPUs, named from the PCI ID database; read once per process.
std::vector<GpuInfo> enumerate_gpus();

// llvmpipe, Mesa's Vulkan on the CPU, when its driver is installed. The kernel lists no card for
// it, so it isn't in enumerate_gpus() and is never the default: only Settings' choice runs it.
inline constexpr uint32_t kSoftwareGpuIndex = UINT32_MAX;
std::optional<GpuInfo> software_gpu();

// The manifest of a Vulkan driver ("nvidia", "lvp"), or empty. Searched where the Vulkan loader
// searches, plus NixOS's driver directory, which its own loader adds.
std::string vulkan_driver_file(const std::string& driver);

// The version in the text of /proc/driver/nvidia/version, such as "580.95.05", or empty.
std::string nvidia_driver_version(const std::string& text);

// Whether any Vulkan driver is installed; without one Roblox runs on OpenGL.
// Whether Vulkan runs on a real GPU; with a vendor, on one of that vendor's. A
// driver that doesn't start leaves its GPU out while the others still work.
bool vulkan_available(uint32_t vendor_id = 0);

// Every device Vulkan offers with its driver's version, or why it offers none.
std::string vulkan_devices();

// A /dev/dri render node and whether this user can open it.
struct RenderNode {
    std::string path;
    int error = 0;      // errno from opening it; 0 when it opened
    std::string group;  // its owner group, when the open was refused
};
std::vector<RenderNode> render_nodes();

inline constexpr uint32_t kVendorNvidia = 0x10de;
// Shown on the About cube's tenth click and the welcome page, on NVIDIA.
inline constexpr const char* kNvidiaNote =
    "This GPU model may experience stability due to a decent Vulkan memory allocator in its driver. "
    "It's recommended you use Vulkan if you experience stability.";

// Card order isn't a ranking. Prefers the GPU that didn't boot the display, else 0.
uint32_t default_gpu_index();

// The PCI address decides and the index is a fallback. Nothing saved, or a choice
// from the old Vulkan list, means default_gpu_index().
uint32_t chosen_gpu_index(const stud::config::GpuSelection& selection);

}  // namespace stud::ui
