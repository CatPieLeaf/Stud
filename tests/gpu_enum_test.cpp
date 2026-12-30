// GPU enumeration from the kernel and the PCI ID database; skipped without a GPU.

#include "gpu_enum.h"
#include "check.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

int main() {
    auto gpus = stud::ui::enumerate_gpus();

    if (gpus.empty()) {
        std::printf("no GPU on this machine\n");
        return kSkipped;
    }

    for (const auto& gpu : gpus) {
        check(!gpu.name.empty(), "enumerated GPU has a real, non-empty device name");
        std::printf("  found GPU %u: %s\n", gpu.device_index, gpu.name.c_str());
    }

    // DRM card numbers: rising, with gaps where a card number has no GPU.
    for (size_t i = 0; i < gpus.size(); ++i) {
        check(gpus[i].device_index >= static_cast<uint32_t>(i),
              "device_index is the DRM card number");
        if (i > 0) {
            check(gpus[i].device_index > gpus[i - 1].device_index,
                  "device_index values rise in enumeration order");
        }
    }

    // No GPU twice, by UUID.
    for (size_t i = 0; i < gpus.size(); ++i) {
        for (size_t j = i + 1; j < gpus.size(); ++j) {
            check(gpus[i].uuid.empty() || gpus[i].uuid != gpus[j].uuid,
                  "no two entries are the same device");
        }
    }

    // A driver that didn't start leaves its vendor out, however many others work.
    check(!stud::ui::vulkan_available(0xffffffff), "a vendor with no working driver has no Vulkan");

    // The UUID decides; the index stands in without one.
    using stud::config::GpuSelection;
    using stud::ui::chosen_gpu_index;
    const auto& last = gpus.back();
    check(chosen_gpu_index(GpuSelection{}) == stud::ui::default_gpu_index(),
          "nothing chosen yet gets the default device");
    bool listed = false;
    for (const auto& gpu : gpus) listed = listed || gpu.device_index == stud::ui::default_gpu_index();
    check(listed, "the default device is one the kernel lists, even with no discrete GPU");
    if (!last.uuid.empty()) {
        GpuSelection moved;
        moved.device_name = last.name;
        moved.device_uuid = last.uuid;
        moved.device_index = last.device_index + 1000;
        check(chosen_gpu_index(moved) == last.device_index,
              "a device that moved is found by its UUID, not the stale index");
    }
    GpuSelection gone;
    gone.device_name = "A card that was removed";
    gone.device_uuid = "pci-0000:99:00.0";
    gone.device_index = 42;
    check(chosen_gpu_index(gone) == stud::ui::default_gpu_index(),
          "an address and a number nothing has fall back to the default GPU");
    GpuSelection renumbered = gone;
    renumbered.device_index = gpus.front().device_index;
    check(chosen_gpu_index(renumbered) == gpus.front().device_index,
          "an address nothing has falls back to a saved number that still exists");
    GpuSelection placeholder;
    placeholder.device_name = "No GPUs found";
    placeholder.device_index = 999;
    check(chosen_gpu_index(placeholder) == stud::ui::default_gpu_index(),
          "a choice saved while the list was empty goes to the default GPU");
    GpuSelection old_vulkan = gone;
    old_vulkan.device_uuid = "0123456789abcdef0123456789abcdef";
    check(chosen_gpu_index(old_vulkan) == stud::ui::default_gpu_index(),
          "a choice from the old Vulkan list goes to the default GPU");

    GpuSelection llvmpipe;
    llvmpipe.device_name = "llvmpipe (CPU)";
    llvmpipe.device_uuid = "llvmpipe";
    llvmpipe.device_index = stud::ui::kSoftwareGpuIndex;
    check(chosen_gpu_index(llvmpipe) ==
              (stud::ui::software_gpu() ? stud::ui::kSoftwareGpuIndex : stud::ui::default_gpu_index()),
          "llvmpipe stays chosen while its driver is installed");
    check(stud::ui::default_gpu_index() != stud::ui::kSoftwareGpuIndex, "llvmpipe is never the default");

    check(stud::ui::nvidia_driver_version("NVRM version: NVIDIA UNIX x86_64 Kernel Module  580.95.05  Tue Sep 23") ==
                  "580.95.05" &&
              stud::ui::nvidia_driver_version("NVRM version: NVIDIA UNIX Open Kernel Module for x86_64  620.85.02  "
                                              "Release Build") == "620.85.02" &&
              stud::ui::nvidia_driver_version("nothing").empty(),
          "the driver's version is read from the kernel module's text");

    std::printf("all gpu-enum checks passed\n");
    return 0;
}
