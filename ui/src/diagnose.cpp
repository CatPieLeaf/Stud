#include "diagnose.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStandardPaths>
#include <QtCore/QStorageInfo>
#include <QtCore/QString>
#include <QtCore/QSysInfo>
#include <QtGui/QGuiApplication>
#include <QtGui/QInputMethod>
#include <QtGui/QScreen>

#include <array>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <utility>
#include <string>
#include <vector>

#include <dirent.h>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <gnu/libc-version.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "log_archive.h"
#include "mac_client.h"
#include "stud_commit.h"
#include "gpu_enum.h"
#include "stud/settings.h"
#include "stud/stud_paths.h"

namespace stud::ui {

namespace {

// The log's header, or the text Settings copies.
std::string g_text;

void out(const char* format, ...) __attribute__((format(printf, 1, 2)));
void out(const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list again;
    va_copy(again, args);
    const int size = std::vsnprintf(nullptr, 0, format, args);
    va_end(args);
    if (size > 0) {
        std::string piece(static_cast<size_t>(size) + 1, '\0');
        std::vsnprintf(piece.data(), piece.size(), format, again);
        piece.resize(static_cast<size_t>(size));
        g_text += piece;
    }
    va_end(again);
}

void line(const char* label, const std::string& value) {
    out("  %-22s %s\n", label, value.empty() ? "(none)" : value.c_str());
}

std::string yes_no(bool value) { return value ? "yes" : "no"; }

std::string exists_size(const std::string& path) {
    QFileInfo info(QString::fromStdString(path));
    if (!info.exists()) return "missing";
    if (info.isDir()) return "present (directory)";
    return "present (" + std::to_string(info.size()) + " bytes)";
}

// Controllers the kernel lists, and whether this user can read them.
void report_controllers() {
    DIR* dir = ::opendir("/dev/input");
    if (dir == nullptr) {
        line("controllers", "/dev/input unreadable");
        return;
    }
    int unreadable = 0;
    int found = 0;
    while (dirent* entry = ::readdir(dir)) {
        if (std::string(entry->d_name).rfind("event", 0) != 0) continue;
        const std::string path = std::string("/dev/input/") + entry->d_name;
        const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            if (errno == EACCES) ++unreadable;
            continue;
        }
        std::array<unsigned long, (KEY_MAX / (8 * sizeof(unsigned long))) + 1> keys{};
        std::array<unsigned long, (ABS_MAX / (8 * sizeof(unsigned long))) + 1> abs{};
        std::array<unsigned long, (FF_MAX / (8 * sizeof(unsigned long))) + 1> ff{};
        const auto bit = [](const auto& bits, int b) {
            return (bits[b / (8 * sizeof(unsigned long))] >> (b % (8 * sizeof(unsigned long)))) & 1ul;
        };
        if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys.data()) >= 0 &&
            ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs.data()) >= 0 && bit(keys, BTN_SOUTH) &&
            bit(abs, ABS_X) && bit(abs, ABS_Y)) {
            char name[256] = {0};
            ::ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
            const bool rumble = ::ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ff)), ff.data()) >= 0 &&
                                bit(ff, FF_RUMBLE);
            out("  %-22s %s (%s, rumble %s)\n", found == 0 ? "controllers" : "",
                        name[0] != '\0' ? name : "unnamed", path.c_str(), yes_no(rumble).c_str());
            ++found;
        }
        ::close(fd);
    }
    ::closedir(dir);
    if (found == 0) {
        line("controllers", unreadable > 0
                                ? "none (" + std::to_string(unreadable) +
                                      " device(s) unreadable. This user may need the `input` group)"
                                : "none");
    }
}


// One "key: value" field from /proc/cpuinfo or /proc/meminfo.
std::string proc_field(const char* path, const char* key) {
    std::ifstream file(path);
    std::string text;
    const std::string needle(key);
    while (std::getline(file, text)) {
        if (text.rfind(needle, 0) != 0) continue;
        const auto colon = text.find(':');
        if (colon == std::string::npos) continue;
        std::string value = text.substr(colon + 1);
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(0, 1);
        while (!value.empty() && (value.back() == ' ' || value.back() == '\n')) value.pop_back();
        return value;
    }
    return {};
}

void report_cpu() {
    std::string model = proc_field("/proc/cpuinfo", "model name");
    if (model.empty()) model = proc_field("/proc/cpuinfo", "Model");
    line("cpu", model);
    const long threads = ::sysconf(_SC_NPROCESSORS_ONLN);
    line("cpu threads", threads > 0 ? std::to_string(threads) : std::string());
    // Only the sets that decide which code paths can run; the full list is 200+ flags.
    {
        const std::string flags = " " + proc_field("/proc/cpuinfo", "flags") + " ";
        static const char* const kInteresting[] = {"sse4_2", "avx",  "avx2",     "avx512f",
                                                   "fma",    "aes",  "pclmulqdq", "bmi2",
                                                   "f16c",   "sha_ni"};
        std::string present;
        for (const char* name : kInteresting) {
            if (flags.find(std::string(" ") + name + " ") == std::string::npos) continue;
            if (!present.empty()) present += " ";
            present += name;
        }
        line("cpu instructions", present);
    }
    // What decides how fast it may run. Each is missing on some computers.
    const auto word = [](const std::string& path) {
        std::string text;
        std::ifstream(path) >> text;
        return text.empty() ? std::string("unknown") : text;
    };
    std::string power = "profile " + word("/sys/firmware/acpi/platform_profile") + ", governor " +
                        word("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");
    if (const std::string wish = word("/sys/devices/system/cpu/cpu0/cpufreq/energy_performance_preference");
        wish != "unknown") {
        power += " (" + wish + ")";
    }
    for (const QString& supply : QDir(QStringLiteral("/sys/class/power_supply")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const std::string path = "/sys/class/power_supply/" + supply.toStdString();
        if (word(path + "/type") == "Battery" && word(path + "/scope") != "Device" && word(path + "/status") == "Discharging") {
            power += ", on battery";
        }
    }
    line("power", power);
    const std::string mem = proc_field("/proc/meminfo", "MemTotal");
    if (!mem.empty()) {
        // kB to MB, like the header's other memory figures.
        try {
            const auto megabytes = [](const char* field) {
                return std::to_string(std::stoll("0" + proc_field("/proc/meminfo", field)) / 1024) + " MB";
            };
            line("memory", megabytes("MemTotal") + ", " + megabytes("MemAvailable") + " available");
            line("swap", megabytes("SwapTotal") + ", " + megabytes("SwapFree") + " free");
        } catch (const std::exception&) {
            line("memory", mem);
        }
    }
}

// Every GPU, not just the chosen one: hybrid laptops are common.
void report_gpus(const stud::config::StudSettings& settings) {
    auto gpus = stud::ui::enumerate_gpus();
    if (const auto software = stud::ui::software_gpu();
        software && settings.gpu.device_index == software->device_index) {
        gpus.push_back(*software);
    }
    if (gpus.empty()) {
        line("gpu in use", "none (the kernel lists no GPU)");
    } else {
        // The chosen one first; a saved choice that no longer exists shows as a mismatch.
        const stud::ui::GpuInfo* chosen = nullptr;
        for (const auto& gpu : gpus) {
            if (gpu.device_index == settings.gpu.device_index) chosen = &gpu;
        }
        if (chosen != nullptr) {
            line("gpu in use", "[" + std::to_string(chosen->device_index) + "] " + chosen->name);
        } else {
            line("gpu in use", "[" + std::to_string(settings.gpu.device_index) + "] " +
                                   settings.gpu.device_name +
                                   ", NOT FOUND now; the kernel lists " +
                                   std::to_string(gpus.size()) + " GPU(s)");
        }
        bool first = true;
        for (const auto& gpu : gpus) {
            if (gpu.device_index == settings.gpu.device_index) continue;
            out("  %-22s [%u] %s\n", first ? "also present" : "", gpu.device_index,
                        gpu.name.c_str());
            first = false;
        }
    }
    std::string nodes;
    const auto add = [&nodes](const std::string& text) {
        if (!nodes.empty()) nodes += ", ";
        nodes += text;
    };
    if (DIR* dir = ::opendir("/dev/dri")) {
        while (const dirent* entry = ::readdir(dir)) {
            if (std::string(entry->d_name).rfind("card", 0) == 0) add(entry->d_name);
        }
        ::closedir(dir);
    }
    // An unopenable render node makes Mesa fall back to software rendering.
    for (const stud::ui::RenderNode& node : stud::ui::render_nodes()) {
        std::string text = node.path.substr(node.path.rfind('/') + 1);
        if (node.error != 0) {
            text += std::string(" (cannot open: ") + std::strerror(node.error) +
                    (node.group.empty() ? std::string() : ", group " + node.group) + ")";
        }
        add(text);
    }
    line("drm nodes", nodes);
    line("vulkan devices", stud::ui::vulkan_devices());
    for (const QScreen* screen : QGuiApplication::screens()) {
        const QSize size = screen->size();
        out("  %-22s %dx%d at %.0f Hz, scale %.2f%s\n", "screen", size.width(), size.height(), screen->refreshRate(),
            screen->devicePixelRatio(), screen == QGuiApplication::primaryScreen() ? ", primary" : "");
    }

    // Where Vulkan's loader looks for drivers, the Flatpak runtime's folder included.
    QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("vulkan/icd.d"),
                                                    QStandardPaths::LocateDirectory);
    folders << QStringLiteral("/etc/vulkan/icd.d") << QStringLiteral("/usr/lib/x86_64-linux-gnu/GL/vulkan/icd.d");
    QStringList drivers;
    for (const QString& folder : folders) drivers += QDir(folder).entryList({QStringLiteral("*.json")}, QDir::Files);
    drivers.removeDuplicates();
    drivers.removeIf([](const QString& name) { return name.contains(QLatin1String("i686")); });  // 32-bit
    line("vulkan drivers", drivers.isEmpty() ? "none found" : drivers.join(QStringLiteral(", ")).toStdString());
    for (const char* name : {"VK_DRIVER_FILES", "VK_ICD_FILENAMES", "VK_LOADER_DRIVERS_SELECT", "VK_LOADER_DRIVERS_DISABLE"}) {
        if (qEnvironmentVariableIsSet(name)) line(name, qEnvironmentVariable(name).toStdString());
    }
}

}  // namespace

// "0.5.0, e5a57fc" from `rosemary --version`; empty when it doesn't answer.
static std::string rosemary_version(const QString& rosemary) {
    if (rosemary.isEmpty()) return {};
    QProcess process;
    process.start(rosemary, {QStringLiteral("--version")});
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished();
        return {};
    }
    QString version;
    QString commit;
    for (const QString& raw : QString::fromUtf8(process.readAllStandardOutput()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("rosemary "))) version = line.mid(9);
        if (line.startsWith(QLatin1String("commit:"))) commit = line.mid(7).trimmed();
    }
    if (version.isEmpty()) return {};
    return (commit.isEmpty() ? version : version + QStringLiteral(", ") + commit).toStdString();
}

void build_diagnostics() {
    // Every build of a release has the same version; only the commit says which code ran.
    if (std::string(STUD_COMMIT).empty()) {
        out("=== Stud %s ===\n\n", STUD_VERSION);
    } else {
        out("=== Stud %s (%s) ===\n\n", STUD_VERSION, STUD_COMMIT);
    }

    utsname uts{};
    ::uname(&uts);

    out("system\n");
    line("kernel", std::string(uts.sysname) + " " + uts.release + " " + uts.machine);
    line("distribution", QSysInfo::prettyProductName().toStdString());
    line("package", stud::config::in_flatpak() ? "flatpak" : qEnvironmentVariableIsSet("APPIMAGE") ? "appimage" : "native");
    line("glibc", ::gnu_get_libc_version());
    line("session", qEnvironmentVariable("XDG_SESSION_TYPE").toStdString());
    line("desktop", qEnvironmentVariable("XDG_CURRENT_DESKTOP").toStdString());
    line("wayland display", qEnvironmentVariable("WAYLAND_DISPLAY").toStdString());
    line("x11 display", qEnvironmentVariable("DISPLAY").toStdString());
    report_cpu();
    line("appimage", qEnvironmentVariable("APPIMAGE").toStdString());
    out("\n");

    out("paths\n");
    line("config", stud::paths::config_dir());
    line("data", stud::paths::data_dir());
    line("cache", stud::paths::cache_dir());
    line("logs", stud::paths::log_dir());
    const QStorageInfo disk(QString::fromStdString(stud::paths::data_dir()));
    line("disk", disk.fileSystemType().toStdString() + ", " + std::to_string(disk.bytesAvailable() / 1000000000) + " GB free");
    line("config file", exists_size(stud::config::default_config_path()));
    for (const auto& [label, path] : {std::pair("roblox flags", stud::config::default_flag_overrides_path()),
                                      std::pair("studio flags", stud::config::default_studio_flags_path())}) {
        QFile file(QString::fromStdString(path));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QJsonDocument flags = QJsonDocument::fromJson(file.readAll());
        line(label, flags.isObject() ? flags.toJson(QJsonDocument::Compact).toStdString() : "unreadable");
    }
    out("\n");

    out("configuration\n");
    stud::config::StudSettings settings;
    std::string settings_error;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const std::exception& e) {
        settings_error = e.what();
    }
    // The GPU the launch will use, not just what the file says.
    settings.gpu.device_index = stud::ui::chosen_gpu_index(settings.gpu);
    if (!settings_error.empty()) {
        line("settings", "unreadable: " + settings_error);
    } else {
        line("gpu", settings.gpu.device_name);
        line("renderer", settings.renderer);
        line("presentation", settings.presentation);
        line("title bar", settings.title_bar);
        line("notifications", settings.notifications);
        // Without a Wayland display the setting doesn't apply: SDL uses X11.
        line("display backend", qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") ? std::string("x11 (no Wayland)")
                                                                               : settings.display_backend);
        line("background fps", settings.background_fps == stud::config::kBackgroundFpsNoLimit
                                   ? std::string("unlimited")
                                   : std::to_string(settings.background_fps));
        line("mangohud", yes_no(settings.mangohud));
        line("discord presence", yes_no(settings.discord_rich_presence));
        line("server region", yes_no(settings.server_region_notification));
        line("gamemode", yes_no(settings.gamemode));
        line("system tray", yes_no(settings.system_tray));
        line("render scale", std::to_string(settings.render_scale) + "%, " + settings.upscaler);
        line("frame generation", settings.frame_generation + ", " + settings.frame_generation_tool);
        line("fast mix", yes_no(settings.fast_mix));
        line("game controllers", yes_no(settings.game_controllers));
        line("key map", std::to_string(settings.key_map.size()) + " key(s)");
        line("language", settings.language);
        line("launch wrapper", settings.launch_wrapper);
        // Names only: a value may be anything, a key to something included.
        std::string names;
        for (const QString& each : QString::fromStdString(settings.environment).split(QLatin1Char('\n'))) {
            const QString name = each.section(QLatin1Char('='), 0, 0).trimmed();
            if (!name.isEmpty()) names += (names.empty() ? "" : ", ") + name.toStdString();
        }
        line("environment", names);
    }
    out("\n");

    out("graphics\n");
    report_gpus(settings);
    out("\n");

    out("client\n");
    for (const auto product : {stud::ui::client::Product::Player, stud::ui::client::Product::Studio}) {
        const auto build = stud::ui::client::installed(product);
        line(product == stud::ui::client::Product::Studio ? "studio" : "roblox",
             build ? (build->version + " (" + build->upload + ")").toStdString() : "");
    }
    {
        const QString rosemary = stud::ui::client::find_rosemary();
        const std::string version = rosemary_version(rosemary);
        line("rosemary", version.empty() ? rosemary.toStdString()
                                         : rosemary.toStdString() + " (" + version + ")");
    }
    line("prefix", exists_size(stud::ui::client::prefix_dir().toStdString() + "/root"));
    out("\n");

    out("input\n");
    line("keyboard", QGuiApplication::inputMethod()->locale().name().toStdString());
    report_controllers();
    out("\n");

    out("Logs from the last few sessions are in %s, the Settings window's\n"
                "\"Export logs\" entry packs them into a single archive.\n",
                stud::paths::log_dir().c_str());
    out("\n=== end of diagnostics ===\n\n");
}

void write_diagnostics() {
    g_text.clear();
    build_diagnostics();
    std::fputs(g_text.c_str(), stdout);
    std::fflush(stdout);
}

std::string diagnostics_text() {
    g_text.clear();
    build_diagnostics();
    return scrubbed_log(QByteArray::fromStdString(g_text)).toStdString();
}

}  // namespace stud::ui
