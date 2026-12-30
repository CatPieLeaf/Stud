#include "gpu_enum.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>

#include <dlfcn.h>
#include <fcntl.h>
#include <grp.h>
#include <sys/stat.h>
#include <unistd.h>

#if __has_include(<vulkan/vulkan.h>)
#include <vulkan/vulkan.h>
#endif

namespace stud::ui {

namespace {

std::string read_word(const std::string& path) {
    std::ifstream file(path);
    std::string value;
    file >> value;
    return value;
}

// The directories a variable lists, or `fallback`'s when it is unset or empty.
std::vector<std::string> dirs_in(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    const std::string list = value != nullptr && *value != '\0' ? value : fallback;
    std::vector<std::string> dirs;
    for (size_t at = 0; at <= list.size();) {
        const size_t end = std::min(list.find(':', at), list.size());
        if (end > at) dirs.push_back(list.substr(at, end - at));
        at = end + 1;
    }
    return dirs;
}

std::vector<std::string> data_dirs() { return dirs_in("XDG_DATA_DIRS", "/usr/local/share:/usr/share"); }

// The model from the PCI ID database, its [marketing name] when it has one; empty
// without a database. Flatpak sees the host's under /run/host.
std::string pci_model(uint32_t vendor, uint32_t device) {
    std::vector<std::string> databases;
    // A set XDG_DATA_DIRS replaces the default list, and some sessions leave /usr/share out of it.
    std::vector<std::string> dirs = data_dirs();
    dirs.push_back("/usr/share");
    for (const std::string& dir : dirs) {
        for (const char* name : {"hwdata/pci.ids", "misc/pci.ids", "pci.ids"}) databases.push_back(dir + "/" + name);
    }
    databases.push_back("/run/host/usr/share/hwdata/pci.ids");
    for (const std::string& path : databases) {
        std::ifstream file(path);
        if (!file) continue;
        char vendor_hex[5], device_hex[6];
        std::snprintf(vendor_hex, sizeof vendor_hex, "%04x", vendor);
        std::snprintf(device_hex, sizeof device_hex, "\t%04x", device);
        bool in_vendor = false;
        for (std::string line; std::getline(file, line);) {
            if (line.empty() || line[0] == '#') continue;
            if (line[0] != '\t') {
                if (in_vendor) break;
                in_vendor = line.rfind(vendor_hex, 0) == 0;
            } else if (in_vendor && line.rfind(device_hex, 0) == 0) {
                std::string model = line.substr(7);
                const size_t open = model.find('['), close = model.rfind(']');
                if (open != std::string::npos && close != std::string::npos && open < close) {
                    model = model.substr(open + 1, close - open - 1);
                }
                return model;
            }
        }
        return {};
    }
    return {};
}

// The kernel's GPUs. The one that didn't boot the display is the offload GPU on a
// hybrid laptop; the PCI address identifies a card when card numbers change.
std::vector<GpuInfo> read_gpus() {
    std::vector<GpuInfo> result;
    // Every cardN, not counting from 0: a card0 handed over by the boot framebuffer
    // leaves the GPUs at card1 and up.
    std::vector<uint32_t> cards;
    std::error_code listed;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/drm", listed)) {
        const std::string name = entry.path().filename().string();
        if (name.size() > 4 && name.rfind("card", 0) == 0 &&
            name.find_first_not_of("0123456789", 4) == std::string::npos) {
            cards.push_back(std::stoul(name.substr(4)));
        }
    }
    std::sort(cards.begin(), cards.end());
    for (const uint32_t card : cards) {
        const std::string device = "/sys/class/drm/card" + std::to_string(card) + "/device";
        const std::string vendor = read_word(device + "/vendor");
        if (vendor.empty()) continue;
        const uint32_t vendor_id = std::stoul(vendor, nullptr, 16);
        const char* maker = vendor_id == kVendorNvidia ? "NVIDIA" : vendor_id == 0x1002 ? "AMD"
                          : vendor_id == 0x8086 ? "Intel" : "GPU";
        const uint32_t device_id = std::stoul(read_word(device + "/device"), nullptr, 16);
        std::string model = pci_model(vendor_id, device_id);
        if (model.empty()) {
            char id[8];
            std::snprintf(id, sizeof id, "%04x", device_id);
            model = std::string("GPU ") + id;
        }
        std::error_code error;
        const std::string slot = std::filesystem::canonical(device, error).filename().string();
        const std::string driver =
            std::filesystem::canonical(device + "/driver", error).filename().string();
        // The kernel gives boot_vga only to VGA-class cards; a laptop's NVIDIA is
        // usually a 3D controller without one, and never the boot display.
        result.push_back(GpuInfo{card, std::string(maker) + " " + model, vendor_id,
                                 read_word(device + "/boot_vga") != "1", "pci-" + slot, driver});
    }
    return result;
}

}  // namespace

std::vector<GpuInfo> enumerate_gpus() {
    static const std::vector<GpuInfo> gpus = read_gpus();
    return gpus;
}

std::string nvidia_driver_version(const std::string& text) {
    static const std::regex kVersion("(^|\\s)(\\d+(\\.\\d+)+)(\\s|$)");
    std::smatch match;
    return std::regex_search(text, match, kVersion) ? match[2].str() : std::string();
}

std::string vulkan_driver_file(const std::string& driver) {
    const char* home = std::getenv("HOME");
    std::vector<std::string> roots = dirs_in("XDG_CONFIG_DIRS", "/etc/xdg");
    roots.push_back("/etc");
    for (const auto& dir : dirs_in("XDG_DATA_HOME", std::string(home != nullptr ? home : "") + "/.local/share")) {
        roots.push_back(dir);
    }
    for (const auto& dir : data_dirs()) roots.push_back(dir);
    roots.push_back("/run/opengl-driver/share");
    for (const auto& root : roots) {
        for (const char* suffix : {"_icd.x86_64.json", "_icd.json"}) {
            const std::string path = root + "/vulkan/icd.d/" + driver + suffix;
            std::error_code error;
            if (std::filesystem::is_regular_file(path, error)) return path;
        }
    }
    return {};
}

std::optional<GpuInfo> software_gpu() {
    if (vulkan_driver_file("lvp").empty()) return std::nullopt;
    GpuInfo gpu;
    gpu.device_index = kSoftwareGpuIndex;
    gpu.name = "llvmpipe (CPU)";
    gpu.uuid = "llvmpipe";
    return gpu;
}

#if __has_include(<vulkan/vulkan.h>)
namespace {

// Rosemary draws Roblox's Metal on a Vulkan 1.1 GPU. A CPU device does not
// count: Mesa installs lavapipe's manifest everywhere, and Roblox drawn by it
// is far slower than the real GPU's OpenGL.
// `devices_text` gets every device with its driver, or why there is none.
bool vulkan_gpu_present(uint32_t vendor_id, std::string* devices_text = nullptr) {
    void* loader = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (loader == nullptr) {
        if (devices_text != nullptr) *devices_text = "none (libvulkan.so.1 is missing)";
        return false;
    }
    const auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader, "vkGetInstanceProcAddr"));
    const auto create = get == nullptr ? nullptr
                        : reinterpret_cast<PFN_vkCreateInstance>(get(VK_NULL_HANDLE, "vkCreateInstance"));
    bool found = false;
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult made = create == nullptr ? VK_ERROR_INITIALIZATION_FAILED : create(&info, nullptr, &instance);
    if (made != VK_SUCCESS && devices_text != nullptr) {
        *devices_text = made == VK_ERROR_INCOMPATIBLE_DRIVER ? "none (no installed driver works)"
                                                             : "none (vkCreateInstance: " + std::to_string(made) + ")";
    }
    if (made == VK_SUCCESS) {
        const auto enumerate =
            reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance, "vkEnumeratePhysicalDevices"));
        const auto properties =
            reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get(instance, "vkGetPhysicalDeviceProperties"));
        const auto properties2 =
            reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(get(instance, "vkGetPhysicalDeviceProperties2"));
        const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
        uint32_t count = 0;
        if (enumerate != nullptr && properties != nullptr && enumerate(instance, &count, nullptr) == VK_SUCCESS) {
            std::vector<VkPhysicalDevice> devices(count);
            if (enumerate(instance, &count, devices.data()) >= VK_SUCCESS) {
                for (uint32_t i = 0; i < count && (!found || devices_text != nullptr); ++i) {
                    VkPhysicalDeviceProperties device{};
                    properties(devices[i], &device);
                    found |= device.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU && device.apiVersion >= VK_API_VERSION_1_1 &&
                             (vendor_id == 0 || device.vendorID == vendor_id);
                    if (devices_text == nullptr) continue;
                    if (!devices_text->empty()) *devices_text += "; ";
                    *devices_text += std::string(device.deviceName) + ", Vulkan " +
                                     std::to_string(VK_API_VERSION_MAJOR(device.apiVersion)) + "." +
                                     std::to_string(VK_API_VERSION_MINOR(device.apiVersion));
                    if (properties2 == nullptr || device.apiVersion < VK_API_VERSION_1_2) continue;
                    VkPhysicalDeviceDriverProperties driver{};
                    driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
                    VkPhysicalDeviceProperties2 all{};
                    all.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
                    all.pNext = &driver;
                    properties2(devices[i], &all);
                    *devices_text += std::string(", ") + driver.driverName + " " + driver.driverInfo;
                }
            }
        }
        if (destroy != nullptr) destroy(instance, nullptr);
    }
    dlclose(loader);
    return found;
}

}
#endif

std::string vulkan_devices() {
    std::string text;
#if __has_include(<vulkan/vulkan.h>)
    vulkan_gpu_present(0, &text);
    if (text.empty()) text = "none";
#endif
    return text;
}

bool vulkan_available([[maybe_unused]] uint32_t vendor_id) {
#if __has_include(<vulkan/vulkan.h>)
    return vulkan_gpu_present(vendor_id);
#else
    if (std::getenv("VK_DRIVER_FILES") != nullptr || std::getenv("VK_ICD_FILENAMES") != nullptr) return true;
    std::vector<std::string> dirs = {"/etc/vulkan/icd.d", "/run/host/usr/share/vulkan/icd.d"};
    for (const std::string& dir : data_dirs()) dirs.push_back(dir + "/vulkan/icd.d");
    for (const std::string& dir : dirs) {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(dir, error)) {
            if (entry.path().extension() == ".json") return true;
        }
    }
    return false;
#endif
}

std::vector<RenderNode> render_nodes() {
    std::vector<RenderNode> nodes;
    std::error_code listed;
    for (const auto& entry : std::filesystem::directory_iterator("/dev/dri", listed)) {
        if (entry.path().filename().string().rfind("renderD", 0) == 0) nodes.push_back({entry.path().string()});
    }
    std::sort(nodes.begin(), nodes.end(), [](const RenderNode& a, const RenderNode& b) { return a.path < b.path; });
    for (RenderNode& node : nodes) {
        const int fd = ::open(node.path.c_str(), O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            ::close(fd);
            continue;
        }
        node.error = errno;
        struct stat st {};
        if (::stat(node.path.c_str(), &st) == 0) {
            if (const group* owner = ::getgrgid(st.st_gid)) node.group = owner->gr_name;
        }
    }
    return nodes;
}

uint32_t default_gpu_index() {
    const auto gpus = enumerate_gpus();
    for (const auto& gpu : gpus) {
        if (gpu.discrete) return gpu.device_index;
    }
    // The kernel's numbering need not start at 0: a machine with one integrated GPU may have only card1.
    return gpus.empty() ? 0 : gpus.front().device_index;
}

uint32_t chosen_gpu_index(const stud::config::GpuSelection& selection) {
    if (selection.device_name.empty()) return default_gpu_index();
    if (const auto software = software_gpu(); software && selection.device_uuid == software->uuid) {
        return software->device_index;
    }
    if (!selection.device_uuid.empty()) {
        for (const auto& gpu : enumerate_gpus()) {
            if (gpu.uuid == selection.device_uuid) return gpu.device_index;
        }
        // Saved from the Vulkan list, whose order differs from the kernel's.
        if (selection.device_uuid.rfind("pci-", 0) != 0) return default_gpu_index();
    }
    // A number no GPU has (a removed card, or a choice saved while the list was empty).
    for (const auto& gpu : enumerate_gpus()) {
        if (gpu.device_index == selection.device_index) return gpu.device_index;
    }
    return default_gpu_index();
}

}  // namespace stud::ui
