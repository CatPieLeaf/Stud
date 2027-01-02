// Stud's launcher. It starts Roblox's macOS client on Rosemary as a second
// process and stays for the session, so a crash can always be reported.
// A plain launch opens Roblox's home screen; a deep link (roblox://...) is
// passed to the client as its -protocolString. Stud never modifies the client
// apart from writing ClientAppSettings.json (mac_client.h).

#include "desktop_entry.h"
#include "chooser.h"
#include "cpu_cores.h"
#include "diagnose.h"
#include "flatpak_permissions.h"
#include "frame_generation.h"
#include "game_activity.h"
#include "gpu_enum.h"
#include "launch_uri.h"
#include "loading_screen.h"
#include "log_archive.h"
#include "log_export.h"
#include "log_scrub.h"
#include "mac_client.h"
#include "customization.h"
#include "fflags.h"
#include "notifications.h"
#include "client_notifications.h"
#include "key_map.h"
#include "roblox_settings.h"
#include "screenshots.h"
#include "sounds.h"
#include "settings_window.h"
#include "stud1_cleanup.h"
#include "theme.h"
#include "title_bar.h"
#include "tray.h"
#include "login_keyring.h"
#include "stud/session_log.h"
#include "stud/settings.h"
#include "translations.h"
#include "stud/stud_paths.h"

#include <QApplication>
#include <QHash>
#include <QClipboard>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QScreen>
#include <QSaveFile>
#include <QRegularExpression>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cerrno>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <sched.h>
#include <sys/stat.h>
#include <unistd.h>

namespace stud::ui {
void terminate_stud_session();
void show_crash_dialog(const QString& which_process);
void show_gpu_fault_dialog();

// Not quit(), which closes every window first and gives up when one refuses.
void end_stud() {
    QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
}
}  // namespace stud::ui

namespace {

// The running client. Owned for the life of this process.
QProcess* g_client = nullptr;
// Set when the session was ended on purpose, so its exit is not a crash.
bool g_stop_requested = false;
bool g_relaunch_pending = false;

// The deep link holds a single-use join ticket, so it is kept out of the log.
QByteArray g_deep_link;
stud::ui::GameActivity* g_activity = nullptr;
stud::ui::client::Product g_product = stud::ui::client::Product::Player;
// The client's stdout and stderr pipes; closed here once it has started. Apart, so that an error
// can't land in the middle of a line of Roblox's, which it writes in blocks.
int g_output_write = -1;
int g_errors_write = -1;
// A Player that exits before its app starts failed to start, whatever its code.
std::atomic<bool> g_client_app_started{false};

void forward_line(QByteArray line, stud::ui::RepeatedLines& repeated) {
    if (!g_client_app_started.load(std::memory_order_relaxed) &&
        line.contains("[FLog::SingleSurfaceApp] initializeWithAppStarter")) {
        g_client_app_started.store(true, std::memory_order_relaxed);
    }
    // Roblox plays on without a picture, so its exit won't tell.
    if (line.startsWith("rosemary: Metal: Vulkan logical device lost")) {
        QMetaObject::invokeMethod(qApp, [] { stud::ui::show_gpu_fault_dialog(); }, Qt::QueuedConnection);
    }
    // Studio's presence follows its log files (GameActivity::Options::studio_logs).
    if (g_activity != nullptr && g_product == stud::ui::client::Product::Player &&
        stud::ui::GameActivity::wants(line)) {
        QMetaObject::invokeMethod(qApp, [line] {
            if (g_activity != nullptr) g_activity->line(line);
        }, Qt::QueuedConnection);
    }
    if (!g_deep_link.isEmpty()) line.replace(g_deep_link, "<deep link>");
    const std::string scrubbed = stud::ui::scrub_log_line(std::string_view(line.constData(), line.size()));
    // In one call: the other pipe's thread writes too.
    std::string text;
    const bool keep = repeated.keep(scrubbed, stud::ui::RepeatedLines::Clock::now(), text);
    if (keep) text += scrubbed + '\n';
    std::fwrite(text.data(), 1, text.size(), stdout);
}

// The client logs from any thread and a full pipe blocks it, so the pipe is as
// large as allowed and a thread of its own drains it. False when the pipe
// cannot be made; the client then writes to this process's stdout.
bool start_output_reader(int& write_end) {
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) return false;
    if (std::ifstream max_size{"/proc/sys/fs/pipe-max-size"}) {
        int bytes = 0;
        if (max_size >> bytes && bytes > 0) ::fcntl(fds[0], F_SETPIPE_SZ, bytes);
    }
    write_end = fds[1];
    std::thread([read_fd = fds[0]] {
        QByteArray pending;
        stud::ui::RepeatedLines repeated;
        char buffer[1 << 16];
        for (;;) {
            const ssize_t got = ::read(read_fd, buffer, sizeof(buffer));
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) break;
            pending.append(buffer, got);
            qsizetype start = 0;
            for (qsizetype end; (end = pending.indexOf('\n', start)) >= 0; start = end + 1) {
                forward_line(pending.mid(start, end - start), repeated);
            }
            pending.remove(0, start);
            std::fflush(stdout);
        }
        if (!pending.isEmpty()) forward_line(pending, repeated);
        std::fputs(repeated.counts().c_str(), stdout);
        std::fflush(stdout);
        ::close(read_fd);
    }).detach();
    return true;
}

// One Roblox and one Studio at a time, each with a Stud of its own. The kernel drops the lock when its holder dies.
// O_CLOEXEC keeps it out of Rosemary's long-lived helper processes.
int g_lock_fd = -1;

std::string lock_path(stud::ui::client::Product product) {
    return stud::paths::runtime_dir() +
           (product == stud::ui::client::Product::Studio ? "/stud-studio.lock" : "/stud.lock");
}

bool is_running(stud::ui::client::Product product) {
    std::error_code ec;
    std::filesystem::create_directories(stud::paths::runtime_dir(), ec);
    const int fd = ::open(lock_path(product).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const bool free_to_take = ::flock(fd, LOCK_EX | LOCK_NB) == 0;
    if (free_to_take) ::flock(fd, LOCK_UN);
    ::close(fd);
    return !free_to_take;
}

// Roblox while this is Studio's Stud, or the other way round; either while this one runs neither.
bool another_instance_is_running() {
    using stud::ui::client::Product;
    return std::ranges::any_of(std::array{Product::Player, Product::Studio}, [](Product product) {
        return !(g_lock_fd >= 0 && product == g_product) && is_running(product);
    });
}

bool take_instance_lock() {
    std::error_code ec;
    std::filesystem::create_directories(stud::paths::runtime_dir(), ec);
    const int fd = ::open(lock_path(g_product).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return true;
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return false;
    }
    g_lock_fd = fd;
    return true;
}

// An inherited MANGOHUD=1 loaded the layer into this Qt process, which uses
// Vulkan only to list GPUs, and crashed it. Disabled here; the client still
// gets the user's value.
QString g_host_layers_disable;
bool g_layers_disable_was_set = false;

void keep_mangohud_out_of_this_process() {
    if (::getenv("MANGOHUD") == nullptr && ::getenv("MANGOHUD_CONFIG") == nullptr) return;
    if (const char* existing = ::getenv("VK_LOADER_LAYERS_DISABLE")) {
        g_host_layers_disable = QString::fromLocal8Bit(existing);
        g_layers_disable_was_set = true;
    }
    const QString disabled =
        g_layers_disable_was_set && !g_host_layers_disable.isEmpty()
            ? g_host_layers_disable + QStringLiteral(",VK_LAYER_MANGOHUD_overlay_*")
            : QStringLiteral("VK_LAYER_MANGOHUD_overlay_*");
    ::setenv("VK_LOADER_LAYERS_DISABLE", disabled.toLocal8Bit().constData(), 1);
}

// Stud picks the driver for the GPU chosen in Settings; a driver filter inherited from
// whatever started it could hide that GPU's Vulkan.
void ignore_inherited_driver_filters() {
    ::unsetenv("VK_LOADER_DRIVERS_SELECT");
    ::unsetenv("VK_LOADER_DRIVERS_DISABLE");
}

// Variables that inject code into a process. Stud never lets them reach Roblox.
bool loads_code(const QString& name) {
    static const QStringList kNames = {
        QStringLiteral("VK_LAYER_PATH"), QStringLiteral("VK_ADD_LAYER_PATH"),
        QStringLiteral("VK_IMPLICIT_LAYER_PATH"), QStringLiteral("VK_ADD_IMPLICIT_LAYER_PATH"),
        QStringLiteral("VK_INSTANCE_LAYERS"), QStringLiteral("VK_LOADER_LAYERS_ENABLE"),
        QStringLiteral("VK_ICD_FILENAMES"), QStringLiteral("VK_DRIVER_FILES"),
        QStringLiteral("VK_ADD_DRIVER_FILES"), QStringLiteral("LIBGL_DRIVERS_PATH"),
        QStringLiteral("__EGL_VENDOR_LIBRARY_FILENAMES"),
        QStringLiteral("__EGL_VENDOR_LIBRARY_DIRS"), QStringLiteral("SDL_DYNAMIC_API"),
    };
    return name.startsWith(QStringLiteral("DYLD_")) || name.startsWith(QStringLiteral("LD_")) ||
           kNames.contains(name);
}

QString nvidia_vulkan_driver() { return QString::fromStdString(stud::ui::vulkan_driver_file("nvidia")); }

// A card on NVIDIA's own kernel driver; under nouveau, Mesa's NVK is its Vulkan driver.
bool on_nvidia_driver(const stud::ui::GpuInfo& gpu) {
    return gpu.vendor_id == stud::ui::kVendorNvidia && gpu.kernel_driver == "nvidia";
}

// The Flatpak runtime's extension with the driver for the running kernel module, whose version
// must match it exactly. Empty when the version can't be read.
QString nvidia_flatpak_driver() {
    QFile file(QStringLiteral("/proc/driver/nvidia/version"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    QString version = QString::fromStdString(stud::ui::nvidia_driver_version(file.readAll().toStdString()));
    if (version.isEmpty()) return {};
    return QStringLiteral("org.freedesktop.Platform.GL.nvidia-") + version.replace(QLatin1Char('.'), QLatin1Char('-'));
}

bool has_nvidia_driver_card() {
    const auto gpus = stud::ui::enumerate_gpus();
    return std::any_of(gpus.begin(), gpus.end(), on_nvidia_driver);
}

// The GPU Roblox is sent to; none when there is only one to run on.
std::optional<stud::ui::GpuInfo> selected_gpu(const stud::config::StudSettings& settings) {
    if (settings.gpu.device_index == stud::ui::kSoftwareGpuIndex) return stud::ui::software_gpu();
    const auto gpus = stud::ui::enumerate_gpus();
    if (gpus.size() < 2) return std::nullopt;
    const auto chosen = std::ranges::find(gpus, settings.gpu.device_index, &stud::ui::GpuInfo::device_index);
    if (chosen == gpus.end()) return std::nullopt;
    return *chosen;
}

// The chosen GPU on a machine with several: PRIME offload for NVIDIA; for a
// Mesa GPU its PCI slot, which tells two cards of one model apart, with every
// other device hidden, since Rosemary would otherwise prefer a discrete one.
void apply_gpu_selection(QProcessEnvironment& env, const stud::config::StudSettings& settings) {
    auto chosen = selected_gpu(settings);
    if (!chosen) return;
    // Without its Vulkan driver, what makes programs pick the NVIDIA card would only mislead them.
    if (settings.renderer != "opengl" && on_nvidia_driver(*chosen) && nvidia_vulkan_driver().isEmpty()) {
        const auto gpus = stud::ui::enumerate_gpus();
        const auto other = std::ranges::find_if_not(gpus, on_nvidia_driver);
        if (other == gpus.end()) return;
        chosen = *other;
    }
    if (chosen->device_index == stud::ui::kSoftwareGpuIndex) {
        env.insert(QStringLiteral("VK_DRIVER_FILES"), QString::fromStdString(stud::ui::vulkan_driver_file("lvp")));
    } else if (on_nvidia_driver(*chosen)) {
        if (!chosen->discrete) return;
        env.insert(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"), QStringLiteral("1"));
        env.insert(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"), QStringLiteral("nvidia"));
        env.insert(QStringLiteral("__VK_LAYER_NV_optimus"), QStringLiteral("NVIDIA_only"));
        // Only NVIDIA's ICD, so Mesa's aren't loaded too and its shader cache stays whole.
        if (const QString icd = nvidia_vulkan_driver(); !icd.isEmpty()) {
            env.insert(QStringLiteral("VK_DRIVER_FILES"), icd);
        }
        env.insert(QStringLiteral("__GL_SHADER_DISK_CACHE_SKIP_CLEANUP"), QStringLiteral("1"));
    } else {
        // pci-0000:01:00.0 is spelled pci-0000_01_00_0, udev's ID_PATH_TAG.
        QString slot = QString::fromStdString(chosen->uuid);
        if (slot == QLatin1String("pci-")) return;
        slot.replace(QLatin1Char(':'), QLatin1Char('_')).replace(QLatin1Char('.'), QLatin1Char('_'));
        env.insert(QStringLiteral("DRI_PRIME"), slot);
        env.insert(QStringLiteral("MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE"), QStringLiteral("1"));
    }
    std::printf("stud: running on \"%s\"\n", chosen->name.c_str());
}

void apply_mangohud(QProcessEnvironment& env, bool enabled) {
    // Undo keep_mangohud_out_of_this_process(), which was for Stud's own process.
    if (g_layers_disable_was_set) {
        env.insert(QStringLiteral("VK_LOADER_LAYERS_DISABLE"), g_host_layers_disable);
    } else {
        env.remove(QStringLiteral("VK_LOADER_LAYERS_DISABLE"));
    }
    // picmip -17 leaves sampler LOD bias alone, so a config made for another game
    // doesn't change Roblox's textures.
    if (enabled || env.contains(QStringLiteral("MANGOHUD"))) {
        const QString existing = env.value(QStringLiteral("MANGOHUD_CONFIG"));
        env.insert(QStringLiteral("MANGOHUD_CONFIG"),
                   existing.isEmpty() ? QStringLiteral("read_cfg,picmip=-17")
                                      : existing + QStringLiteral(",picmip=-17"));
        // Studio's panels are windows of their own; only the main one gets the overlay.
        env.insert(QStringLiteral("ROSEMARY_SWAPCHAIN_MAIN_WINDOW_ONLY"), QStringLiteral("1"));
    }
    if (enabled) env.insert(QStringLiteral("MANGOHUD"), QStringLiteral("1"));
}

// Stud's window icon for `product` as a file Rosemary can read. Empty on failure.
QString window_icon_file(stud::ui::client::Product product) {
    const bool studio = product == stud::ui::client::Product::Studio;
    const QString path = QString::fromStdString(stud::paths::runtime_dir()) +
                         (studio ? QStringLiteral("/window-icon-studio.png")
                                 : QStringLiteral("/window-icon.png"));
    QFile::remove(path);
    return QFile::copy(studio ? QStringLiteral(":/studblu.png") : QStringLiteral(":/studred.png"), path)
               ? path
               : QString();
}

// Settings' environment variables, one NAME=value per line; blank lines and # comments are skipped.
QList<QPair<QString, QString>> settings_environment(const stud::config::StudSettings& settings) {
    QList<QPair<QString, QString>> entries;
    for (const QString& line : QString::fromStdString(settings.environment).split(QLatin1Char('\n'))) {
        const QString entry = line.trimmed();
        const qsizetype equals = entry.indexOf(QLatin1Char('='));
        if (entry.isEmpty() || entry.startsWith(QLatin1Char('#')) || equals <= 0) continue;
        entries.append({entry.left(equals).trimmed(), entry.mid(equals + 1)});
    }
    return entries;
}

// Settings' variables in Stud's own environment too, so its STUD_* switches work from there; a
// variable taken out of Settings gets back the value it had before.
QHash<QString, std::optional<QByteArray>> g_before_settings_environment;

void apply_settings_environment(const stud::config::StudSettings& settings) {
    auto& before = g_before_settings_environment;
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (it.value()) {
            qputenv(it.key().toLocal8Bit().constData(), *it.value());
        } else {
            qunsetenv(it.key().toLocal8Bit().constData());
        }
    }
    before.clear();
    for (const auto& [name, value] : settings_environment(settings)) {
        const QByteArray key = name.toLocal8Bit();
        if (!before.contains(name)) {
            before.insert(name, qEnvironmentVariableIsSet(key.constData()) ? std::optional(qgetenv(key.constData()))
                                                                           : std::nullopt);
        }
        qputenv(key.constData(), value.toLocal8Bit());
    }
}

// Stud's environment as it started, so a Stud it starts takes Settings' variables from Settings,
// not as values it was started with.
QProcessEnvironment environment_before_settings() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (auto it = g_before_settings_environment.cbegin(); it != g_before_settings_environment.cend(); ++it) {
        if (it.value()) {
            env.insert(it.key(), QString::fromLocal8Bit(*it.value()));
        } else {
            env.remove(it.key());
        }
    }
    return env;
}

// Where Rosemary keeps which arrangement was faster.
QString main_thread_core_result(stud::ui::client::Product product) {
    return QString::fromStdString(stud::paths::state_dir()) +
           (product == stud::ui::client::Product::Studio ? QStringLiteral("/main-thread-core-studio")
                                                         : QStringLiteral("/main-thread-core"));
}

// Another Roblox or Rosemary may be faster the other way: what was found with an older one is dropped.
void forget_old_main_thread_core_result(const QString& result, const QStringList& programs) {
    const QDateTime found = QFileInfo(result).lastModified();
    if (!found.isValid()) return;
    for (const QString& program : programs) {
        // An installed file can carry its build's date, so the inode's own counts too.
        const QFileInfo info(program);
        if (std::max(info.lastModified(), info.metadataChangeTime()) > found) {
            QFile::remove(result);
            return;
        }
    }
}

// The screen Roblox's window was last on, else the primary one.
static const QScreen* player_screen() {
    QFile file(stud::ui::window_state_path(false));
    if (file.open(QIODevice::ReadOnly)) {
        file.readLine();
        // The second line is where that screen's corner is among the others.
        const QList<QByteArray> corner = file.readLine().trimmed().split(' ');
        for (const QScreen* screen : QGuiApplication::screens()) {
            const QPoint at = screen->geometry().topLeft();
            if (corner == QList<QByteArray>{QByteArray::number(at.x()), QByteArray::number(at.y())}) return screen;
        }
    }
    return QGuiApplication::primaryScreen();
}

// `for_wrapper`, when given, gets the same environment less the GPU choice and overlay, which are
// the game's: a launch wrapper such as gamescope picks its own GPU and isn't the overlay's target.
QProcessEnvironment client_environment(const stud::config::StudSettings& settings,
                                       stud::ui::client::Product product,
                                       QProcessEnvironment* for_wrapper = nullptr) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // Settings owns these; Rosemary's other variables pass through for debugging.
    static const QStringList kFromSettings = {
        QStringLiteral("ROSEMARY_PREFIX"), QStringLiteral("ROSEMARY_PREFIX_SETUP"),
        QStringLiteral("ROSEMARY_DECORATIONS"), QStringLiteral("ROSEMARY_MENU"),
        QStringLiteral("ROSEMARY_CONTROL_EDIT_KEYS"), QStringLiteral("ROSEMARY_COMMAND_KEY"),
        QStringLiteral("ROSEMARY_PLAIN_CTRL_CLICK"),
        QStringLiteral("ROSEMARY_SWAP_INTERVAL"),
        QStringLiteral("ROSEMARY_METAL_PRESENTATION_MODE"), QStringLiteral("ROSEMARY_WINDOW_TITLE"),
        QStringLiteral("ROSEMARY_WINDOW_ICON"), QStringLiteral("ROSEMARY_STATUS_ITEMS"),
        QStringLiteral("ROSEMARY_RENDER_SCALE"),
        QStringLiteral("ROSEMARY_UPSCALER"), QStringLiteral("ROSEMARY_WINDOW_STATE"),
        QStringLiteral("ROSEMARY_WINDOW_ASPECT"),
        QStringLiteral("ROSEMARY_SWAPCHAIN_MAIN_WINDOW_ONLY"), QStringLiteral("ROSEMARY_PROC_TRANSLATED"),
        QStringLiteral("ROSEMARY_REFUSED_PROGRAMS"), QStringLiteral("ROSEMARY_NOTIFICATIONS"),
        QStringLiteral("ROSEMARY_USER_NOTIFICATIONS"), QStringLiteral("ROSEMARY_KEY_MAP"),
        QStringLiteral("ROSEMARY_MAIN_THREAD_CORE"), QStringLiteral("ROSEMARY_MAIN_THREAD_CORE_RESULT"),
        QStringLiteral("ROSEMARY_SPARE_CPUS"), QStringLiteral("ROSEMARY_MEMORY_SCOUT"),
        QStringLiteral("ROSEMARY_HEALTH_LOG"),
    };
    for (const QString& name : env.keys()) {
        if (loads_code(name) || kFromSettings.contains(name)) env.remove(name);
    }
    env.remove(QStringLiteral("STUD_LOG_FILE"));

    env.insert(QStringLiteral("ROSEMARY_PREFIX"), stud::ui::client::prefix_dir());
    env.insert(QStringLiteral("ROSEMARY_PREFIX_SETUP"), QStringLiteral("download"));

    // <id>.player or <id>.studio, whose hidden desktop entries give the taskbar
    // the right icon. Flatpak accepts them as extensions of the sandbox id.
    const bool studio = product == stud::ui::client::Product::Studio;
    env.insert(QStringLiteral("SDL_APP_ID"),
               QStringLiteral(STUD_APP_ID) + (studio ? QStringLiteral(".studio") : QStringLiteral(".player")));
    // Plasma's mixer drops stream names containing "audio", so it shows just Stud.
    env.insert(QStringLiteral("SDL_APP_NAME"), QStringLiteral("Stud"));
    // Steam draws up a gamepad for its own controller, which SDL hides unless Steam started the
    // program. Rosemary uses it when there is no other.
    env.insert(QStringLiteral("SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD"), QStringLiteral("1"));
    // An Intel Mac, not Rosetta: Rosemary reports Rosetta for Roblox's installer,
    // and Stud downloads the client itself.
    env.insert(QStringLiteral("ROSEMARY_PROC_TRANSLATED"), QStringLiteral("0"));
    // Stud installs the client; Roblox's installer would replace the checked
    // build with another channel's, so Rosemary refuses to run it.
    env.insert(QStringLiteral("ROSEMARY_REFUSED_PROGRAMS"),
               QStringLiteral("RobloxPlayerInstaller:RobloxStudioInstaller"));
    // Metal only: an OpenGL surface stays window-sized and would draw into a corner.
    if (settings.render_scale < 100) {
        env.insert(QStringLiteral("ROSEMARY_RENDER_SCALE"), QString::number(settings.render_scale / 100.0));
        // OpenGL has SGSR1 ED only.
        env.insert(QStringLiteral("ROSEMARY_UPSCALER"),
                   settings.renderer == "opengl" ? QStringLiteral("sgsr-ed") : QString::fromStdString(settings.upscaler));
    }
    env.insert(QStringLiteral("SDL_AUDIO_DEVICE_STREAM_NAME"), QStringLiteral("Roblox audio"));
    env.insert(QStringLiteral("SDL_AUDIO_DEVICE_APP_ICON_NAME"),
               QStringLiteral(STUD_APP_ID) + (studio ? QStringLiteral("-studio") : QStringLiteral("-player")));
    // Wayland when available; XWayland only when chosen in Settings.
    // Roblox's own web views (login, 2FA, Robux, group pages) run in Rosemary's WPE WebKit. When
    // WebKit judges a GPU unfit for compositing (Haswell, reported), its non-composited path
    // never shows the page and the client waits on it forever. Forcing compositing is what
    // fixed it for the people who hit it; a value of the user's own still wins.
    if (!env.contains(QStringLiteral("WEBKIT_FORCE_COMPOSITING_MODE"))) {
        env.insert(QStringLiteral("WEBKIT_FORCE_COMPOSITING_MODE"), QStringLiteral("1"));
    }

    if (!env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty()) {
        const bool xwayland = !env.value(QStringLiteral("DISPLAY")).isEmpty();
        env.insert(QStringLiteral("SDL_VIDEO_DRIVER"),
                   xwayland && settings.display_backend == "x11" ? QStringLiteral("x11")
                                                                 : QStringLiteral("wayland"));
    }
    // "client": Rosemary draws the macOS title bar; "server": the desktop does.
    env.insert(QStringLiteral("ROSEMARY_DECORATIONS"),
               settings.title_bar == "native" ? QStringLiteral("server") : QStringLiteral("client"));
    env.insert(QStringLiteral("ROSEMARY_MENU"), settings.title_bar == "macos"
                                                    ? QStringLiteral("titlebar")
                                                    : QStringLiteral("none"));
    // Stud's name and icon, and no tray icons of the client's own. Studio keeps
    // its titles, which name the open document.
    if (product == stud::ui::client::Product::Player) {
        env.insert(QStringLiteral("ROSEMARY_WINDOW_TITLE"), QStringLiteral("Stud"));
    }
    if (const QString icon = window_icon_file(product); !icon.isEmpty()) {
        env.insert(QStringLiteral("ROSEMARY_WINDOW_ICON"), icon);
    }
    env.insert(QStringLiteral("ROSEMARY_STATUS_ITEMS"), QStringLiteral("0"));
    {
        const bool studio = product == stud::ui::client::Product::Studio;
        QDir().mkpath(QString::fromStdString(stud::paths::state_dir()));
        env.insert(QStringLiteral("ROSEMARY_WINDOW_STATE"), stud::ui::window_state_path(studio));
        env.insert(QStringLiteral("ROSEMARY_NOTIFICATIONS"), stud::ui::banner_socket_path(studio));
        if (settings.roblox_notifications) {
            env.insert(QStringLiteral("ROSEMARY_USER_NOTIFICATIONS"), stud::ui::client_notifications::socket_path(studio));
        }
    }
    // A frame rate set in the environment overrides Settings, for testing at a fixed one.
    if (settings.background_fps != stud::config::kBackgroundFpsNoLimit &&
        !env.contains(QStringLiteral("ROSEMARY_BACKGROUND_FPS"))) {
        env.insert(QStringLiteral("ROSEMARY_BACKGROUND_FPS"),
                   QString::number(settings.background_fps));
    }

    env.insert(QStringLiteral("ROSEMARY_MAIN_THREAD_CORE"), QStringLiteral("auto"));
    env.insert(QStringLiteral("ROSEMARY_MEMORY_SCOUT"), QStringLiteral("1"));
    env.insert(QStringLiteral("ROSEMARY_HEALTH_LOG"), QStringLiteral("1"));
    env.insert(QStringLiteral("ROSEMARY_MAIN_THREAD_CORE_RESULT"), main_thread_core_result(product));
    // Read once: GameMode narrows Stud's own processors after the first start.
    static const std::string spare = stud::ui::cpu::spare(stud::ui::cpu::fastest());
    if (!spare.empty()) {
        env.insert(QStringLiteral("ROSEMARY_SPARE_CPUS"), QString::fromStdString(spare));
    }

    // Ctrl for Command. The Player only for clipboard shortcuts, so games keep
    // Ctrl; Studio for every shortcut, as on Windows, with Super for Control.
    if (product == stud::ui::client::Product::Studio) {
        env.insert(QStringLiteral("ROSEMARY_COMMAND_KEY"), QStringLiteral("ctrl"));
    } else {
        env.insert(QStringLiteral("ROSEMARY_CONTROL_EDIT_KEYS"), QStringLiteral("1"));
        if (const QString keys = stud::ui::key_map_value(settings.key_map); !keys.isEmpty()) {
            env.insert(QStringLiteral("ROSEMARY_KEY_MAP"), keys);
        }
        // A Mac's Control-click is a right click, so games read Ctrl+left click as one.
        env.insert(QStringLiteral("ROSEMARY_PLAIN_CTRL_CLICK"), QStringLiteral("1"));
    }

    // VSync off means uncapped: the client paces itself to the refresh rate it
    // is told, so it gets one no display has. OpenGL has no mailbox mode. Under MAKO
    // too: it decides what reaches the screen, and Roblox gives it all it can draw.
    const bool generating = settings.frame_generation != "off" && settings.renderer != "opengl" &&
                            product == stud::ui::client::Product::Player;
    const bool mako = generating && settings.frame_generation == "mako";
    const bool openfg = generating && settings.frame_generation == "openfg";
    // Told the screen's rate, Roblox never draws faster, whatever cap its own settings have. A cap
    // above it is the user's choice, and VSync still shows only whole frames.
    const auto own_cap = [&] {
        if (product != stud::ui::client::Product::Player || settings.renderer == "opengl") return false;
        QFile file(stud::ui::roblox_settings::player_file());
        if (!file.open(QIODevice::ReadOnly)) return false;
        QList<int> screen_rates;
        for (const QScreen* each : QGuiApplication::screens()) screen_rates << qRound(each->refreshRate());
        return stud::ui::roblox_settings::cap_above_screens(QString::fromUtf8(file.readAll()), screen_rates);
    };
    const bool uncapped = generating || !stud::config::waits_for_refresh(settings) || own_cap();
    if (uncapped && !env.contains(QStringLiteral("ROSEMARY_SCREEN_REFRESH_RATE"))) {
        env.insert(QStringLiteral("ROSEMARY_SCREEN_REFRESH_RATE"), QStringLiteral("9999"));
    }
    if (settings.renderer == "opengl") {
        if (settings.presentation == "adaptive") {
            env.insert(QStringLiteral("ROSEMARY_SWAP_INTERVAL"), QStringLiteral("-1"));
        } else if (!stud::config::waits_for_refresh(settings)) {
            env.insert(QStringLiteral("ROSEMARY_SWAP_INTERVAL"), QStringLiteral("0"));
        }
    } else {
        // MAKO presents every mode as VSync.
        const QString mode = generating || settings.presentation == "vsync" ? QStringLiteral("fifo")
                             : settings.presentation == "adaptive"    ? QStringLiteral("fifo_relaxed")
                                                                   : QString::fromStdString(settings.presentation);
        env.insert(QStringLiteral("ROSEMARY_METAL_PRESENTATION_MODE"), mode);
        if (settings.fast_mix) env.insert(QStringLiteral("ROSEMARY_METAL_MAP_MIX_TO_FMIX"), QStringLiteral("1"));
        // MAKO_ENV builds MAKO's profile from the environment instead of the user's MAKO config, which
        // has no profile for Roblox. Every real frame is kept, and the generated ones fill up to the
        // display's refresh rate, which MAKO only finds by itself inside Gamescope. Just under it, by
        // NVIDIA Reflex's formula: filling it exactly keeps the present queue full, and Roblox then
        // waits behind it. Smooth cadence would hold Roblox at an even share of the target instead.
        const QScreen* screen = player_screen();
        const QString target =
            QString::number(stud::ui::framegen::target_fps(screen != nullptr ? screen->refreshRate() : 60.0));
        if (mako) {
            for (const auto& [name, value] : {std::pair{"MAKO_ENV", QStringLiteral("1")},
                                              std::pair{"MAKO_ADAPTIVE", QStringLiteral("1")},
                                              std::pair{"MAKO_ADAPTIVE_AUTO_BASE_FPS_CAP", QStringLiteral("0")},
                                              std::pair{"MAKO_ADAPTIVE_STABLE_CADENCE", QStringLiteral("0")},
                                              std::pair{"MAKO_TARGET_FPS", target}}) {
                if (!env.contains(QLatin1String(name))) env.insert(QLatin1String(name), value);
            }
            if (settings.frame_generation_stats) {
                env.insert(QStringLiteral("MAKO_OVERLAY"), QStringLiteral("1"));
                env.insert(QStringLiteral("MAKO_OVERLAY_SIZE"), QStringLiteral("large"));
            }
        }
        if (const QString layer = openfg ? stud::ui::framegen::openfg_layer() : QString(); !layer.isEmpty()) {
            const auto append = [&env](const QString& name, const QString& value) {
                const QString had = env.value(name);
                env.insert(name, had.isEmpty() ? value : had + QLatin1Char(':') + value);
            };
            append(QStringLiteral("VK_ADD_LAYER_PATH"), layer);
            append(QStringLiteral("VK_INSTANCE_LAYERS"), QStringLiteral("VK_LAYER_STUD_openfg"));
            env.insert(QStringLiteral("OPENFG_CONFIG"), layer + QStringLiteral("/conf.toml"));
            env.insert(QStringLiteral("OPENFG_ENABLE"), QStringLiteral("1"));
            // One installed on the system would generate frames a second time.
            env.insert(QStringLiteral("DISABLE_OPENFG"), QStringLiteral("1"));
            if (settings.frame_generation_stats) {
                env.insert(QStringLiteral("OPENFG_OVERLAY"), QStringLiteral("1"));
            }
            if (!env.contains(QStringLiteral("OPENFG_FILL_FPS"))) {
                env.insert(QStringLiteral("OPENFG_FILL_FPS"), target);
            }
        }
    }

    const QProcessEnvironment without_game_only = env;
    apply_gpu_selection(env, settings);
    apply_mangohud(env, settings.mangohud);
    const QProcessEnvironment with_game_only = env;
    // Last, so Settings' own variables win.
    const auto from_settings = settings_environment(settings);
    for (const auto& [name, value] : from_settings) env.insert(name, value);
    const QString showcase = env.value(QStringLiteral("STUD_SHOWCASE"));
    if (!showcase.isEmpty()) env.insert(QStringLiteral("ROSEMARY_WINDOW_ASPECT"), showcase);
    if (for_wrapper != nullptr) {
        *for_wrapper = env;
        QStringList names = with_game_only.keys() + without_game_only.keys();
        names.removeDuplicates();
        for (const QString& name : names) {
            const bool changed = with_game_only.contains(name) != without_game_only.contains(name) ||
                                 with_game_only.value(name) != without_game_only.value(name);
            const bool set_in_settings =
                std::ranges::any_of(from_settings, [&](const auto& entry) { return entry.first == name; });
            if (!changed || set_in_settings) continue;
            if (without_game_only.contains(name)) {
                for_wrapper->insert(name, without_game_only.value(name));
            } else {
                for_wrapper->remove(name);
            }
        }
    }
    return env;
}

// `env` arguments that turn `outer` into `inner` for the program after them.
QStringList env_arguments(const QProcessEnvironment& outer, const QProcessEnvironment& inner) {
    QStringList unset;
    QStringList assign;
    QStringList names = outer.keys() + inner.keys();
    names.removeDuplicates();
    for (const QString& name : names) {
        if (!inner.contains(name)) {
            if (outer.contains(name)) unset << QStringLiteral("-u") << name;
        } else if (!outer.contains(name) || outer.value(name) != inner.value(name)) {
            assign << name + QLatin1Char('=') + inner.value(name);
        }
    }
    return unset + assign;
}

// flags.json as ClientAppSettings.json. A malformed file is reported and skipped.
QJsonObject client_flags(const stud::config::StudSettings& settings,
                         stud::ui::client::Product product = stud::ui::client::Product::Player) {
    QJsonObject flags;
    QFile file(QString::fromStdString(product == stud::ui::client::Product::Studio
                                          ? stud::config::default_studio_flags_path()
                                          : stud::config::default_flag_overrides_path()));
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray text = file.readAll();
        const QJsonDocument doc = QJsonDocument::fromJson(text);
        if (doc.isObject()) {
            flags = doc.object();
        } else if (!text.trimmed().isEmpty()) {
            std::fprintf(stderr, "stud: %s is not a JSON object; its flags are not used\n",
                         qPrintable(file.fileName()));
        }
    }
    flags.remove(QStringLiteral("FFlagDebugGraphicsPreferOpenGL"));
    if (settings.renderer == "opengl") {
        flags.insert(QStringLiteral("FFlagDebugGraphicsPreferOpenGL"), true);
    }
    // Only Roblox's allowlist reaches the client; the rest are left out, not passed on.
    const QStringList ignored = stud::ui::fflags::not_allowlisted(flags);
    if (!ignored.isEmpty()) {
        std::printf("stud: %lld FFlag(s) not on Roblox's allowlist left out: %s\n", static_cast<long long>(ignored.size()),
                    qPrintable(ignored.join(QStringLiteral(", "))));
    }
    return stud::ui::fflags::allowed_only(flags);
}

// GameMode raises the CPU governor through a helper only the "gamemode" group
// may run; otherwise it claims to be on while the CPU stays in power-saving
// mode (half the frame rate on a laptop). Warn once if polkit says no.
void warn_if_gamemode_cannot_raise_cpu() {
    static bool warned = false;
    if (warned) return;
    auto* check = new QProcess(qApp);
    QObject::connect(check, &QProcess::finished, check, [check](int code, QProcess::ExitStatus status) {
        check->deleteLater();
        // pkcheck: 0 authorized, 1 not, 2 needs a password.
        if (status != QProcess::NormalExit || (code != 1 && code != 2) || warned) return;
        warned = true;
        std::printf("stud: GameMode cannot change the CPU governor (not in the gamemode group)\n");
        stud::ui::send_notification(
            QCoreApplication::translate("stud::ui::Main", "GameMode can't speed up the CPU"),
            QCoreApplication::translate(
                "stud::ui::Main",
                "You're not in the gamemode group, so the CPU stays in power-saving mode "
                "and Roblox runs slower. Run \"sudo usermod -aG gamemode $USER\", "
                "then log out and back in."));
    });
    QObject::connect(check, &QProcess::errorOccurred, check, [check](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) check->deleteLater();
    });
    check->start(QStringLiteral("pkcheck"),
                 {QStringLiteral("--action-id"),
                  QStringLiteral("com.feralinteractive.GameMode.governor-helper"),
                  QStringLiteral("--process"), QString::number(QCoreApplication::applicationPid())});
}

// GameMode inside Flatpak goes through the desktop portal; GameMode's own bus
// name isn't reachable from the sandbox. pidfds survive the PID namespace;
// a bare pid is the fallback.
QDBusReply<int> register_through_portal(qint64 pid) {
    QDBusInterface portal("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                          "org.freedesktop.portal.GameMode", QDBusConnection::sessionBus());
    const int target = static_cast<int>(::syscall(SYS_pidfd_open, static_cast<pid_t>(pid), 0));
    const int self = static_cast<int>(::syscall(SYS_pidfd_open, ::getpid(), 0));
    QDBusReply<int> reply;
    if (target >= 0 && self >= 0) {
        reply = portal.call("RegisterGameByPIDFd", QVariant::fromValue(QDBusUnixFileDescriptor(target)),
                            QVariant::fromValue(QDBusUnixFileDescriptor(self)));
    } else {
        reply = portal.call("RegisterGame", static_cast<int>(pid));
    }
    if (target >= 0) ::close(target);
    if (self >= 0) ::close(self);
    return reply;
}

// Raise the client's main thread (Roblox's frame loop) as far as RealtimeKit,
// or the portal's Realtime interface in Flatpak, allows. Its thread id is the pid.
void raise_main_thread_priority(qint64 pid) {
    const bool sandboxed = stud::config::in_flatpak();
    QDBusInterface realtime(
        sandboxed ? QStringLiteral("org.freedesktop.portal.Desktop") : QStringLiteral("org.freedesktop.RealtimeKit1"),
        sandboxed ? QStringLiteral("/org/freedesktop/portal/desktop") : QStringLiteral("/org/freedesktop/RealtimeKit1"),
        sandboxed ? QStringLiteral("org.freedesktop.portal.Realtime") : QStringLiteral("org.freedesktop.RealtimeKit1"),
        sandboxed ? QDBusConnection::sessionBus() : QDBusConnection::systemBus());
    const QVariant floor = realtime.property("MinNiceLevel");
    if (!floor.isValid()) {
        std::printf("stud: RealtimeKit is not available; Roblox's main thread keeps its priority\n");
        return;
    }
    const QDBusMessage reply = realtime.call(QStringLiteral("MakeThreadHighPriorityWithPID"),
                                             static_cast<qulonglong>(pid), static_cast<qulonglong>(pid),
                                             floor.toInt());
    if (reply.type() == QDBusMessage::ErrorMessage) {
        std::printf("stud: RealtimeKit refused Roblox's main thread: %s\n",
                    reply.errorMessage().toLocal8Bit().constData());
    } else {
        std::printf("stud: Roblox's main thread runs at priority %d\n", floor.toInt());
    }
}

struct KernelGpu {
    bool usable = false;  // a render node it can open, or NVIDIA's device
    QString blocked;  // otherwise, the render node it can't open
    QString group;
};

KernelGpu kernel_gpu() {
    KernelGpu gpu;
    if (QFileInfo::exists(QStringLiteral("/dev/nvidiactl"))) {
        gpu.usable = true;
        return gpu;
    }
    for (const stud::ui::RenderNode& node : stud::ui::render_nodes()) {
        if (node.error == 0) {
            gpu.usable = true;
            return gpu;
        }
        if (node.error == EACCES && gpu.blocked.isEmpty()) {
            gpu.blocked = QString::fromStdString(node.path);
            gpu.group = QString::fromStdString(node.group);
        }
    }
    return gpu;
}

// ChromeOS's Linux; the Flatpak can't see its folder, only the desktop name it sets.
bool on_chromebook() {
    return QFileInfo::exists(QStringLiteral("/opt/google/cros-containers")) ||
           qEnvironmentVariable("XDG_CURRENT_DESKTOP") == QLatin1String("X-Generic");
}

QString no_gpu_access_reason(KernelGpu gpu) {
    const bool chromebook = on_chromebook();
    // Flatpak shows every group of the host's as nobody; render nodes belong to "render".
    if (stud::config::in_flatpak()) gpu.group = QStringLiteral("render");
    if (gpu.group.isEmpty() && chromebook) {
        return QCoreApplication::translate(
                   "stud::ui::Main",
                   "Roblox needs the graphics card at %1, and this account cannot open it. Without it, "
                   "Roblox only shows an empty window. On a Chromebook, restart Linux: right-click the "
                   "Terminal app and choose Shut down Linux.")
            .arg(gpu.blocked);
    }
    if (gpu.group.isEmpty()) {
        return QCoreApplication::translate(
                   "stud::ui::Main",
                   "Roblox needs the graphics card at %1, and this account cannot open it. Without it, "
                   "Roblox only shows an empty window.")
            .arg(gpu.blocked);
    }
    if (chromebook) {
        return QCoreApplication::translate(
                   "stud::ui::Main",
                   "Roblox can't start because this account has no access to the graphics card (%1).\n\n"
                   "To give it access, run this in the Terminal app:\n\n    sudo usermod -aG %2 $USER\n\n"
                   "Then right-click the Terminal app, choose Shut down Linux, and open Stud again.")
            .arg(gpu.blocked, gpu.group);
    }
    return QCoreApplication::translate(
               "stud::ui::Main",
               "Roblox can't start because this account has no access to the graphics card (%1).\n\n"
               "To give it access, run this in a terminal:\n\n    sudo usermod -aG %2 $USER\n\n"
               "Then sign out, sign back in, and open Stud again.")
        .arg(gpu.blocked, gpu.group);
}

QString no_gpu_reason() {
    // ChromeOS's Linux container gets the GPU only when enabled.
    if (on_chromebook()) {
        return QCoreApplication::translate(
            "stud::ui::Main",
            "Roblox can't start because Linux on this Chromebook has no access to the graphics card.\n\n"
            "To turn it on, open this address in Chrome and enable the option:\n\n"
            "    chrome://flags/#crostini-gpu-support\n\n"
            "Then restart the Chromebook and open Stud again.");
    }
    return QCoreApplication::translate(
               "stud::ui::Main",
               "Roblox needs a graphics card, and this Linux system has none it can use: Vulkan finds no "
               "device, and there is nothing in /dev/dri. Without one, Roblox only shows an empty window.") +
           QStringLiteral(
               "\n\nCheck that the graphics driver is installed. In a virtual machine, turn on its 3D "
               "acceleration.");
}

// Stud registers itself, not Roblox: it stays open as long, and GameMode puts every
// thread of the process it is given back on the fast cores every few seconds, which
// undoes where Rosemary has put them.
void register_with_gamemode() {
    const qint64 pid = ::getpid();
    const bool sandboxed = stud::config::in_flatpak();
    QDBusReply<int> reply;
    if (sandboxed) {
        reply = register_through_portal(pid);
    } else {
        QDBusInterface gamemode("com.feralinteractive.GameMode", "/com/feralinteractive/GameMode",
                                "com.feralinteractive.GameMode", QDBusConnection::sessionBus());
        reply = gamemode.call("RegisterGame", static_cast<int>(pid));
    }
    if (!reply.isValid()) {
        std::printf("stud: GameMode is not available: %s\n",
                    reply.error().message().toLocal8Bit().constData());
    } else if (reply.value() != 0) {
        std::printf("stud: GameMode refused the session (%d)\n", reply.value());
    } else {
        std::printf("stud: GameMode is on for this session%s\n", sandboxed ? " (through the portal)" : "");
        // pkcheck can't reach the host's polkit from the sandbox.
        if (!sandboxed) warn_if_gamemode_cannot_raise_cpu();
    }
}

// Names the session's log and the boot it runs in until Stud exits, so that the next one can tell
// a session that was cut off.
std::string open_session_path() {
    return stud::paths::state_dir() +
           (g_product == stud::ui::client::Product::Studio ? "/open-session-studio" : "/open-session");
}

bool g_session_open = false;

void note_open_session(const QString& log) {
    std::string boot;
    std::ifstream("/proc/sys/kernel/random/boot_id") >> boot;
    std::string last_log, last_boot;
    if (std::ifstream last{open_session_path()}; last >> last_log >> last_boot) {
        std::printf("stud: the last session, %s, was cut off: %s\n", last_log.c_str(),
                    last_boot == boot ? "Stud was killed or crashed" : "the computer has restarted since");
    }
    std::ofstream(open_session_path()) << log.toStdString() << '\n' << boot << '\n';
    g_session_open = true;
}

// Runs Stud until it quits, then ends the process at once. Returning from main would first wait for
// whatever Qt still does in the background, which can keep a Stud with nothing left to do alive.
[[noreturn]] void run_to_the_end() {
    const int code = QApplication::exec();
    if (g_session_open) ::unlink(open_session_path().c_str());
    stud::logging::finish_session_log();
    std::fflush(nullptr);
    ::_exit(code);
}

// Programs the kernel has killed for want of memory since it started.
long out_of_memory_kills() {
    std::ifstream stats("/proc/vmstat");
    std::string name;
    for (long value = 0; stats >> name >> value;) {
        if (name == "oom_kill") return value;
    }
    return 0;
}

// The end of the name of a log kept past the last ten: a GPU fault is too rare to lose.
const QString kGpuFaultLog = QStringLiteral("-gpu-fault.log");

// One log per session under ~/.local/state/stud/logs; the last ten are kept.
void start_session_log() {
    if (!qEnvironmentVariable("STUD_LOG_FILE").isEmpty()) return;
    QDir log_dir(QString::fromStdString(stud::paths::log_dir()));
    log_dir.mkpath(QStringLiteral("."));
    constexpr int kSessionsKept = 10;
    QStringList old =
        log_dir.entryList({QStringLiteral("session-*.log")}, QDir::Files, QDir::Name);
    old.removeIf([](const QString& name) { return name.endsWith(kGpuFaultLog); });
    for (int i = 0; i < old.size() - (kSessionsKept - 1); ++i) {
        QFile::remove(log_dir.filePath(old.at(i)));
    }
    const QString path = log_dir.filePath(
        QStringLiteral("session-%1.log")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"))));
    qputenv("STUD_LOG_FILE", path.toUtf8());
    stud::logging::start_session_log(path.toStdString(), stud::ui::scrub_log_line);
    std::printf("stud: session log %s\n", qPrintable(path));
    note_open_session(QFileInfo(path).fileName());
}

void open_settings_for_launch_failure(const QString& reason) {
    std::printf("stud: Roblox did not start: %s\n", qPrintable(reason.simplified()));
    stud::ui::sounds::stop_music();
    stud::ui::close_loading_screen();
    stud::ui::SettingsWindow::listenForOpenRequests(g_product == stud::ui::client::Product::Studio);
    // A box too: the window's status line is easy to miss.
    auto* box = new QMessageBox(QMessageBox::Warning, QStringLiteral("Stud"), reason, QMessageBox::Close,
                                stud::ui::SettingsWindow::showSingleton(reason));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextFormat(Qt::PlainText);
    box->setTextInteractionFlags(Qt::TextSelectableByMouse);
    box->open();
}

// Where the Flatpak mounts its Vulkan layer extensions (Flathub ships gamescope as
// one); their programs are in each one's bin, which Flatpak doesn't put on PATH.
const QString kFlatpakVulkanLayers = QStringLiteral("/app/lib/extensions/vulkan");

// A launch wrapper's program as a path; empty when it isn't installed.
QString wrapper_program(const QString& name) {
    if (const QString found = QStandardPaths::findExecutable(name); !found.isEmpty()) return found;
    QStringList bins;
    for (const QFileInfo& layer : QDir(kFlatpakVulkanLayers).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bins << layer.filePath() + QStringLiteral("/bin");
    }
    return bins.isEmpty() ? QString() : QStandardPaths::findExecutable(name, bins);
}

// Why the wrapper `name` can't run, and inside the Flatpak how it would get there.
QString missing_wrapper(const QString& name) {
    const QString reason =
        QCoreApplication::translate("stud::ui::Main", "The launch wrapper %1 isn't installed.").arg(name);
    if (!QFileInfo::exists(QStringLiteral("/.flatpak-info"))) return reason;
    // The extension branch Stud was built against, from flatpak-builder's copy of the manifest.
    QFile manifest(QStringLiteral("/app/manifest.json"));
    const QString branch =
        manifest.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(manifest.readAll())
                  .object()
                  .value(QStringLiteral("add-extensions"))
                  .toObject()
                  .value(QStringLiteral("org.freedesktop.Platform.VulkanLayer"))
                  .toObject()
                  .value(QStringLiteral("version"))
                  .toString()
            : QString();
    return reason + QLatin1Char(' ') +
           QCoreApplication::translate("stud::ui::Main",
                                       "In the Flatpak it has to come from Flathub as a Vulkan layer extension, "
                                       "when there is one: flatpak install flathub "
                                       "org.freedesktop.Platform.VulkanLayer.%1%2")
                        .arg(QFileInfo(name).fileName(), branch.isEmpty() ? QString() : QStringLiteral("//") + branch);
}

std::vector<pid_t> client_process_ids();

// Hands `link` to the running client, as macOS would. False when none is running.
bool hand_link_to_client(stud::ui::client::Product product, const QString& link,
                         const stud::config::StudSettings& settings) {
    const auto build = stud::ui::client::installed(product);
    const QString rosemary = stud::ui::client::find_rosemary();
    if (!build || rosemary.isEmpty()) return false;
    QProcess handoff;
    handoff.setProgram(rosemary);
    // A place file goes as a file:// URL, which Rosemary opens as a document.
    handoff.setArguments({QStringLiteral("run"), build->app,
                          link.startsWith(QLatin1Char('/')) ? QUrl::fromLocalFile(link).toString() : link});
    handoff.setProcessEnvironment(client_environment(settings, product));
    handoff.setStandardOutputFile(QProcess::nullDevice());
    handoff.setStandardErrorFile(QProcess::nullDevice());
    return handoff.startDetached();
}

void clean_old_files(int days) {
    if (days <= 0) return;
    const QDateTime before = QDateTime::currentDateTime().addDays(-days);
    QStringList dirs{QString::fromStdString(stud::paths::log_dir()),
                     stud::ui::client::prefix_dir() + QStringLiteral("/root/tmp/Roblox")};
    const QDir users(stud::ui::client::prefix_dir() + QStringLiteral("/root/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        dirs << users.filePath(user) + QStringLiteral("/Library/Logs/Roblox")
             << users.filePath(user) + QStringLiteral("/Library/Caches/com.roblox.RobloxPlayer");
    }
    int removed = 0;
    for (const QString& dir : dirs) {
        QDirIterator it(dir, QDir::Files | QDir::NoSymLinks | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            if (QFileInfo(file).lastModified() < before && QFile::remove(file)) ++removed;
        }
    }
    if (removed > 0) std::printf("stud: cleaner removed %d old file(s)\n", removed);
}

// A .rbxl/.rbxlx path or file:// URL, as the path Studio's guest sees it.
std::optional<QString> place_file(const char* argument) {
    const QString given = QString::fromLocal8Bit(argument);
    const QFileInfo info(given.startsWith(QLatin1String("file:")) ? QUrl(given).toLocalFile() : given);
    const QString suffix = info.suffix().toLower();
    if ((suffix != QLatin1String("rbxl") && suffix != QLatin1String("rbxlx")) || !info.isFile()) {
        return std::nullopt;
    }
    return QStringLiteral("/Volumes/Host") + info.absoluteFilePath();
}

// Names Flatpak permissions that were removed and the host command that restores
// them; the sandbox can't widen itself.
void check_flatpak_permissions() {
    QFile info(QStringLiteral("/.flatpak-info"));
    if (!info.open(QIODevice::ReadOnly)) return;
    const QStringList missing = stud::ui::missing_flatpak_permissions(QString::fromUtf8(info.readAll()));
    if (missing.isEmpty()) return;
    const QString command = stud::ui::flatpak_override_command(missing);
    std::fprintf(stderr, "stud: the Flatpak is missing %s\n", qPrintable(missing.join(QLatin1Char(' '))));
    QMessageBox box(QMessageBox::Warning, QStringLiteral("Stud"),
                    QCoreApplication::translate("stud::ui::Main", "Stud's Flatpak is missing permissions Roblox needs: %1.")
                        .arg(missing.join(QStringLiteral(", "))));
    box.setInformativeText(
        QCoreApplication::translate("stud::ui::Main", "Run this in a terminal, then start Stud again:\n\n") + command);
    box.setTextInteractionFlags(Qt::TextSelectableByMouse);
    QPushButton* copy =
        box.addButton(QCoreApplication::translate("stud::ui::Main", "Copy command"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == copy) QGuiApplication::clipboard()->setText(command);
}

std::vector<pid_t> session_process_ids();

// Rosemary's services stay a while after Roblox closes, then stop one by one. Started in that
// time, Roblox would wait for them, many seconds at worst. This is the only session of
// its kind (the instance lock is held), so whatever is left of the last one can go at once.
void end_leftover_session() {
    const std::vector<pid_t> left = session_process_ids();
    if (left.empty()) return;
    for (const pid_t pid : left) ::kill(pid, SIGKILL);
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 2000 &&
           std::any_of(left.begin(), left.end(), [](pid_t pid) { return ::kill(pid, 0) == 0; })) {
        QThread::msleep(5);
    }
    std::printf("stud: ended %zu process(es) the last session left running\n", left.size());
}

// False when the client couldn't start; the reason has been shown.
// How long the running Stud gets to end its Roblox and let go of the lock.
constexpr int kReopenWaitMs = 10000;

// Ends the running Stud and its session, as its Exit Stud does, and takes its place.
bool reopen_in_new_session() {
    if (!stud::ui::SettingsWindow::askRunningInstanceToExit(g_product == stud::ui::client::Product::Studio)) return false;
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < kReopenWaitMs) {
        if (take_instance_lock()) {
            std::printf("stud: the running Stud closed; this one opens a new session\n");
            return true;
        }
        QThread::msleep(50);
    }
    return false;
}

stud::ui::GameActivity::Options activity_options(const stud::config::StudSettings& settings) {
    stud::ui::GameActivity::Options activity;
    activity.discord = settings.discord_rich_presence;
    activity.join_button = settings.discord_join_button;
    activity.region = settings.server_region_notification;
    activity.history_games = settings.record_game_history;
    activity.history_servers = settings.record_server_history;
    activity.close_on_leave = settings.close_on_leave;
    return activity;
}

void show_tray(bool wanted) {
    static QPointer<stud::ui::Tray> tray;
    if (!wanted) {
        delete tray;
    } else if (tray == nullptr) {
        tray = new stud::ui::Tray(qApp);
        if (!tray->show()) {
            std::fprintf(stderr, "stud: no system tray available\n");
            delete tray;
        }
    }
}

bool launch_game(stud::ui::client::Product product, const std::optional<QString>& deep_link,
                 stud::config::StudSettings settings) {
    g_product = product;
    apply_settings_environment(settings);
    const bool player = product == stud::ui::client::Product::Player;
    settings.gpu.device_index = stud::ui::chosen_gpu_index(settings.gpu);

    if (!take_instance_lock()) {
        // The running Stud delivers it: another Flatpak sandbox can't reach its Roblox.
        if (deep_link && (stud::ui::SettingsWindow::handOffToRunningInstance(*deep_link, !player) ||
                          hand_link_to_client(product, *deep_link, settings))) {
            stud::ui::end_stud();
            return false;
        }
        QMessageBox box(QMessageBox::Information, QStringLiteral("Stud"),
                        QCoreApplication::translate("stud::ui::Main",
                                                    "Stud is already running.\n\nClose the existing "
                                                    "window before starting it again."));
        QPushButton* reopen = box.addButton(
            QCoreApplication::translate("stud::ui::Main", "Reopen in a new session"), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Close);
        box.exec();
        if (box.clickedButton() != reopen) return false;
        if (!reopen_in_new_session()) {
            QMessageBox::warning(nullptr, QStringLiteral("Stud"),
                                 QCoreApplication::translate("stud::ui::Main",
                                                             "The running Stud did not close. Close it from its "
                                                             "tray icon, then start Stud again."));
            return false;
        }
    }

    start_session_log();
    stud::ui::write_diagnostics();

    // With no Vulkan device Roblox's Metal renderer can't start, and Mesa's
    // software fallback can't compile its shaders, leaving an empty window.
    // Roblox gets only NVIDIA's driver on an NVIDIA GPU, so another GPU's Vulkan doesn't count.
    const auto gpu_for_roblox = selected_gpu(settings);
    const bool nvidia_only = gpu_for_roblox && on_nvidia_driver(*gpu_for_roblox) && gpu_for_roblox->discrete &&
                             !nvidia_vulkan_driver().isEmpty();
    if (gpu_for_roblox && gpu_for_roblox->device_index == stud::ui::kSoftwareGpuIndex) {
        // Only its Vulkan draws Roblox.
        settings.renderer = "vulkan";
    } else if (!stud::ui::vulkan_available(nvidia_only ? stud::ui::kVendorNvidia : 0)) {
        if (const KernelGpu gpu = kernel_gpu(); !gpu.usable) {
            open_settings_for_launch_failure(gpu.blocked.isEmpty() ? no_gpu_reason() : no_gpu_access_reason(gpu));
            return false;
        }
        if (settings.renderer != "opengl") {
            settings.renderer = "opengl";
            std::printf("stud: no Vulkan device; Roblox runs on OpenGL this time\n");
            stud::ui::send_notification(
                QCoreApplication::translate("stud::ui::Main", "Vulkan didn't start"),
                QCoreApplication::translate("stud::ui::Main",
                                            "Roblox runs on OpenGL this time, so textures can look blurry. "
                                            "Restarting the computer may fix it."));
        }
    }

    stud::ui::show_loading_lines([]() {
        stud::ui::client::cancel();
        stud::ui::terminate_stud_session();
        stud::ui::end_stud();
    });
    const auto progress = [](const QString& text, int percent) {
        if (stud::ui::loading_cancelled()) return;
        stud::ui::show_loading_text(text);
        stud::ui::set_loading_progress(percent);
        QCoreApplication::processEvents();
    };

    const QString rosemary = stud::ui::client::find_rosemary();
    if (rosemary.isEmpty()) {
        open_settings_for_launch_failure(
            QCoreApplication::translate("stud::ui::Main",
                                        "Rosemary, which runs Roblox's macOS client, was not found. "
                                        "Install Stud again."));
        return false;
    }
    std::printf("stud: rosemary %s\n", qPrintable(rosemary));

    QString error;
    const auto build = stud::ui::client::ensure_current(product, progress, &error);
    if (stud::ui::loading_cancelled()) return false;
    if (!build) {
        open_settings_for_launch_failure(error);
        return false;
    }
    // Not changed under a Studio or a Roblox that is running in it.
    const bool in_use = another_instance_is_running() && QFileInfo(stud::ui::client::prefix_dir() + QStringLiteral("/root")).isDir();
    if (!in_use && !stud::ui::client::ensure_prefix(rosemary, progress, &error)) {
        if (stud::ui::loading_cancelled()) return false;
        open_settings_for_launch_failure(error);
        return false;
    }
    for (const QString& leftover : stud::ui::client::remove_installer_leftovers(
             stud::ui::client::prefix_dir() + QStringLiteral("/root"))) {
        std::printf("stud: removed what Roblox's own installer left: %s\n", qPrintable(leftover));
    }
    if (has_nvidia_driver_card() && nvidia_vulkan_driver().isEmpty()) {
        const QString extension = stud::config::in_flatpak() ? nvidia_flatpak_driver() : QString();
        std::printf("stud: an NVIDIA card without NVIDIA's Vulkan driver%s\n",
                    extension.isEmpty() ? "" : qPrintable(QStringLiteral(", which is in ") + extension));
        QString text = QCoreApplication::translate("stud::ui::Main",
                                                   "Roblox runs on another GPU until NVIDIA's Vulkan driver is installed.");
        if (!extension.isEmpty()) text += QStringLiteral("\nflatpak install flathub ") + extension;
        stud::ui::send_notification(QCoreApplication::translate("stud::ui::Main", "NVIDIA's Vulkan driver is missing"),
                                    text);
    }
    clean_old_files(settings.cleaner_days);
    stud::ui::customization::restore(*build);
    stud::ui::login::restore(product);
    if (product == stud::ui::client::Product::Player) {
        stud::ui::roblox_settings::make_player_file(stud::ui::client::executable(*build));
        // Frame generation always uses VSync.
        const bool vsync = stud::config::waits_for_refresh(settings) || stud::config::generates_frames(settings);
        if (!vsync) {
            stud::ui::roblox_settings::lift_cap();
        } else if (const QScreen* screen = player_screen()) {
            stud::ui::roblox_settings::fill_default_cap(qRound(screen->refreshRate()));
        }
    }
    if (!stud::ui::client::write_app_settings(*build, client_flags(settings, product), &error)) {
        std::fprintf(stderr, "stud: %s\n", qPrintable(error));
    }
    if (settings.renderer != "opengl") {
        const QString graphics = QStringLiteral("%1 %2").arg(settings.gpu.device_index).arg(settings.fast_mix);
        stud::ui::client::prepare_shaders(rosemary, *build, client_environment(settings, product), graphics, progress);
    }
    if (stud::ui::loading_cancelled()) return false;
    stud::ui::clear_loading_text();

    // The executable, not the bundle: a bundle would be opened by Rosemary's
    // services instead of as this process's child, so we'd lose its exit.
    const QString program = stud::ui::client::executable(*build);
    if (program.isEmpty()) {
        open_settings_for_launch_failure(
            QCoreApplication::translate("stud::ui::Main", "The Roblox client in %1 has no executable.").arg(build->app));
        return false;
    }
    forget_old_main_thread_core_result(main_thread_core_result(product), {program, rosemary});
    QStringList args{QStringLiteral("run"), program};
    if (deep_link && player) args << QStringLiteral("-protocolString") << *deep_link;
    // As Studio's edit task: opened as a document, a second Studio would start
    // beside it on the start page.
    if (deep_link && !player && deep_link->startsWith(QLatin1Char('/'))) {
        args << QStringLiteral("-task") << QStringLiteral("EditFile") << QStringLiteral("-localPlaceFile")
             << *deep_link;
    } else if (deep_link && !player) {
        args << *deep_link;
    }

    if (settings.roblox_notifications) stud::ui::client_notifications::listen(!player);
    stud::ui::screenshots::prepare(stud::ui::client::prefix_home(), stud::ui::screenshots::folder(settings.screenshots_folder));

    end_leftover_session();
    QStringList wrapper = QProcess::splitCommand(QString::fromStdString(settings.launch_wrapper));
    if (!wrapper.isEmpty()) {
        const QString found = wrapper_program(wrapper.first());
        if (found.isEmpty()) {
            open_settings_for_launch_failure(missing_wrapper(wrapper.first()));
            return false;
        }
        wrapper.first() = found;
    }
    if (!player) {
        // Frame generation is for the game; Studio's windows and popups go without.
    } else if (settings.frame_generation != "off" && settings.renderer == "opengl") {
        std::printf("stud: frame generation is off: it needs the Vulkan renderer\n");
    } else if (settings.frame_generation == "mako") {
        // Innermost, so a wrapper such as gamescope runs MAKO's launcher, which runs Roblox.
        const QString launch = stud::ui::framegen::mako_launch();
        if (launch.isEmpty()) {
            open_settings_for_launch_failure(QCoreApplication::translate(
                "stud::ui::Main", "MAKO FG isn't downloaded. Download it in Graphics, or turn frame generation off."));
            return false;
        }
        std::printf("stud: frame generation by MAKO FG %s\n",
                    qPrintable(stud::ui::framegen::mako_version()));
        // MAKO's launcher shuts MangoHud out unless it is asked for it, and that variable is kept from
        // wrappers.
        if (settings.mangohud) wrapper << QStringLiteral("env") << QStringLiteral("MANGOHUD=1");
        wrapper << launch;
    } else if (settings.frame_generation == "openfg") {
        if (stud::ui::framegen::openfg_layer().isEmpty()) {
            open_settings_for_launch_failure(QCoreApplication::translate(
                "stud::ui::Main", "This Stud came without OpenFG. Pick MAKO FG in Graphics, or turn frame generation off."));
            return false;
        }
        std::printf("stud: frame generation by OpenFG\n");
    }

    stud::ui::GameActivity::Options activity = activity_options(settings);
    activity.studio = !player;
    if (!player) {
        if (const QString home = stud::ui::client::prefix_home(); !home.isEmpty()) {
            activity.studio_logs = home + QStringLiteral("/Library/Logs/Roblox");
        }
    }
    g_activity = new stud::ui::GameActivity(activity, qApp);
    QObject::connect(g_activity, &stud::ui::GameActivity::leftGame, qApp,
                     [] { stud::ui::terminate_stud_session(); }, Qt::QueuedConnection);
    g_client = new QProcess(qApp);
    QProcessEnvironment wrapper_env;
    QProcessEnvironment client_env = client_environment(settings, product, &wrapper_env);
    // Discord finds games by their program file's name, and only then shows its overlay. Rosemary
    // has a second name for that, which its own helpers don't take.
    QString game = rosemary;
    const QString named = QFileInfo(rosemary).absolutePath() + QStringLiteral("/roblox.app");
    if (player && settings.discord_rich_presence && QFileInfo(named).isExecutable()) {
        game = named;
        client_env.insert(QStringLiteral("ROSEMARY_EXE"), rosemary);
    }
    if (wrapper.isEmpty()) {
        g_client->setProgram(game);
        g_client->setArguments(args);
        g_client->setProcessEnvironment(client_env);
    } else {
        std::printf("stud: Roblox starts through %s\n", qPrintable(wrapper.join(QLatin1Char(' '))));
        // Rosemary's server and its launchd started here, outside the wrapper: gamescope's
        // reaper adopts every descendant and waits for them all, the server's linger included.
        QProcess server;
        server.setProgram(rosemary);
        server.setArguments({QStringLiteral("server")});
        server.setProcessEnvironment(client_env);
        server.setStandardInputFile(QProcess::nullDevice());
        server.setStandardOutputFile(QProcess::nullDevice());
        server.setStandardErrorFile(QProcess::nullDevice());
        server.start();
        server.waitForFinished();
        const QStringList game_only = env_arguments(wrapper_env, client_env);
        g_client->setProgram(wrapper.takeFirst());
        g_client->setArguments(wrapper +
                               (game_only.isEmpty() ? QStringList{} : QStringList{QStringLiteral("env")} + game_only) +
                               QStringList{game} + args);
        g_client->setProcessEnvironment(wrapper_env);
    }
    g_client->setStandardInputFile(QProcess::nullDevice());
    if (deep_link) g_deep_link = deep_link->toUtf8();
    g_client->setProcessChannelMode(QProcess::ForwardedChannels);
    // On machines with mixed cores, the client goes on the fastest ones; the
    // scheduler would otherwise use efficiency cores. Prepared before the fork.
    const std::vector<int> fastest = stud::ui::cpu::fastest();
    cpu_set_t cores;
    CPU_ZERO(&cores);
    for (const int cpu : fastest) CPU_SET(cpu, &cores);
    if (!fastest.empty()) {
        std::printf("stud: the client runs on its %d fastest processors (%d cores)\n",
                    stud::ui::cpu::logical_cpus(fastest), stud::ui::cpu::physical_cores(fastest));
    }
    const int output = start_output_reader(g_output_write) ? g_output_write : -1;
    const int errors = start_output_reader(g_errors_write) ? g_errors_write : output;
    g_client->setChildProcessModifier([output, errors, cores, restrict = !fastest.empty()] {
        if (output >= 0) ::dup2(output, STDOUT_FILENO);
        if (errors >= 0) ::dup2(errors, STDERR_FILENO);
        if (restrict) ::sched_setaffinity(0, sizeof(cores), &cores);
    });
    QObject::connect(g_client, &QProcess::finished, qApp, [product, killed = out_of_memory_kills()](int code, QProcess::ExitStatus status) {
        const bool never_started = product == stud::ui::client::Product::Player &&
                                   !g_client_app_started.load(std::memory_order_relaxed);
        const bool crashed =
            !g_stop_requested && (status == QProcess::CrashExit || code != 0 || never_started);
        if (crashed && never_started && status != QProcess::CrashExit && code == 0) {
            std::printf("stud: Roblox closed before its window opened\n");
        }
        std::printf("stud: Roblox exited (%s %d)\n",
                    status == QProcess::CrashExit ? "signal" : "code", code);
        if (const long now = out_of_memory_kills(); now > killed) {
            std::printf("stud: the system ran out of memory while Roblox ran and killed %ld program(s)\n", now - killed);
        }
        if (g_activity != nullptr) g_activity->left();
        stud::ui::login::seal(product);
        stud::ui::close_loading_screen();
        if (crashed) {
            stud::ui::show_crash_dialog(QStringLiteral("Roblox"));
        } else if (!g_relaunch_pending) {
            stud::ui::end_stud();
        }
    });
    g_client_app_started.store(false, std::memory_order_relaxed);
    if (stud::ui::client::forget_stale_update_check(*build)) {
        std::printf("stud: Roblox's last update check named another build; it checks again\n");
    }
    std::printf("stud: starting Roblox %s (%s)%s\n", qPrintable(build->version),
                qPrintable(build->upload), deep_link ? " with a deep link" : "");
    std::fflush(stdout);
    g_client->start();
    stud::ui::sounds::stop_music();
    // Close our copy so the reader sees EOF when the client and its children exit.
    for (int* end : {&g_output_write, &g_errors_write}) {
        if (*end >= 0) ::close(*end);
        *end = -1;
    }
    if (!g_client->waitForStarted(10000)) {
        open_settings_for_launch_failure(
            QCoreApplication::translate("stud::ui::Main", "Roblox didn't start: %1").arg(g_client->errorString()));
        return false;
    }
    stud::ui::discord_rpc_set_game(static_cast<pid_t>(g_client->processId()));
    if (settings.gamemode) register_with_gamemode();
    if (QProcess::splitCommand(QString::fromStdString(settings.launch_wrapper)).isEmpty()) {
        raise_main_thread_priority(g_client->processId());
    } else {
        // The started process is the wrapper, not the client's main thread.
        std::printf("stud: Roblox starts through a wrapper; its main thread keeps its priority\n");
    }
    QTimer::singleShot(3000, qApp, [] { stud::ui::close_loading_screen(); });
    return true;
}

// Every Rosemary process of Stud's prefix (rosemary with Stud's ROSEMARY_PREFIX):
// the client plus launchd, daemons and the process server.
std::vector<pid_t> client_process_ids() {
    std::vector<pid_t> pids;
    const std::string prefix = "ROSEMARY_PREFIX=" + stud::ui::client::prefix_dir().toStdString();
    const auto read = [](const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    };
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
        const std::string name = entry.path().filename().string();
        if (name.empty() || !std::all_of(name.begin(), name.end(), ::isdigit)) continue;
        const std::string cmdline = read(entry.path() / "cmdline");
        const std::string program = cmdline.substr(0, cmdline.find('\0'));
        const std::filesystem::path file = std::filesystem::path(program).filename();
        if (file != "rosemary" && file != "roblox.app") continue;
        const std::string environ = '\0' + read(entry.path() / "environ") + '\0';
        if (environ.find('\0' + prefix + '\0') == std::string::npos) continue;
        pids.push_back(static_cast<pid_t>(std::stol(name)));
    }
    return pids;
}

// Every process descended from `root`: a launch wrapper's own children carry no prefix.
std::vector<pid_t> descendants_of(pid_t root) {
    std::multimap<pid_t, pid_t> children;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
        const std::string name = entry.path().filename().string();
        if (name.empty() || !std::all_of(name.begin(), name.end(), ::isdigit)) continue;
        std::ifstream stat(entry.path() / "stat");
        std::string line;
        std::getline(stat, line);
        // The parent follows the command name, which may hold spaces, so read after its last ')'.
        const auto close = line.rfind(')');
        if (close == std::string::npos) continue;
        std::istringstream rest(line.substr(close + 1));
        char state = 0;
        pid_t parent = 0;
        if (rest >> state >> parent) children.emplace(parent, static_cast<pid_t>(std::stol(name)));
    }
    std::vector<pid_t> found;
    std::vector<pid_t> pending{root};
    while (!pending.empty()) {
        const pid_t pid = pending.back();
        pending.pop_back();
        const auto [first, last] = children.equal_range(pid);
        for (auto it = first; it != last; ++it) {
            found.push_back(it->second);
            pending.push_back(it->second);
        }
    }
    return found;
}

// The processes to end with this session: all of the prefix's, or while Roblox and Studio both run
// only its own, as they share Rosemary's services.
std::vector<pid_t> session_process_ids() {
    std::vector<pid_t> pids = client_process_ids();
    if (another_instance_is_running()) {
        const auto build = stud::ui::client::installed(g_product);
        const QByteArray app = build ? QFile::encodeName(build->app) : QByteArray();
        std::erase_if(pids, [&app](pid_t pid) {
            QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid));
            return app.isEmpty() || !file.open(QIODevice::ReadOnly) || !file.readAll().contains(app);
        });
    }
    if (const pid_t started = g_client != nullptr ? static_cast<pid_t>(g_client->processId()) : 0; started > 0) {
        const std::vector<pid_t> below = descendants_of(started);
        pids.insert(pids.end(), below.begin(), below.end());
        pids.push_back(started);
    }
    return pids;
}

}  // namespace

namespace stud::ui {

void kill_stud_session() {
    if (g_client == nullptr) return;
    g_stop_requested = true;
    std::printf("stud: Exit Stud ends Roblox and every process of its session at once\n");
    std::fflush(stdout);
    for (const pid_t pid : session_process_ids()) ::kill(pid, SIGKILL);
    // Reaped, and its output read to the end, so the session log is complete.
    // Bounded: a process stuck in the kernel outlives SIGKILL, and this is the interface thread.
    g_client->waitForFinished(2000);
}

void terminate_stud_session() {
    if (g_client == nullptr) return;
    g_stop_requested = true;
    // Rosemary's services outlive the client and would serve the next session
    // stale state, so every process of the prefix is stopped with it.
    const std::vector<pid_t> pids = session_process_ids();
    if (!another_instance_is_running()) {
        QProcess stop;
        stop.setProgram(g_client->program());
        stop.setArguments({QStringLiteral("server"), QStringLiteral("--stop")});
        stop.setProcessEnvironment(g_client->processEnvironment());
        stop.start();
        stop.waitForFinished(2000);
    }
    for (const pid_t pid : pids) ::kill(pid, SIGTERM);
    g_client->terminate();
    const auto all_gone = [&pids] {
        return std::none_of(pids.begin(), pids.end(), [](pid_t pid) { return ::kill(pid, 0) == 0; });
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline &&
           (g_client->state() != QProcess::NotRunning || !all_gone())) {
        g_client->waitForFinished(100);
    }
    // Looked up again: a pid may have been reused while we waited.
    for (const pid_t pid : session_process_ids()) ::kill(pid, SIGKILL);
    if (g_client->state() != QProcess::NotRunning) {
        g_client->kill();
        g_client->waitForFinished(2000);
    }
}

bool stud_session_is_running() {
    if (g_client != nullptr) return g_client->state() != QProcess::NotRunning;
    return another_instance_is_running();
}

void deliver_link(const QString& link) {
    stud::config::StudSettings settings;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const stud::config::SettingsError&) {
    }
    const bool studio = link.startsWith(QLatin1String("roblox-studio")) || link.startsWith(QLatin1Char('/'));
    std::printf("stud: passing Roblox a link of %lld bytes\n", static_cast<long long>(link.size()));
    if (!hand_link_to_client(studio ? client::Product::Studio : client::Product::Player, link, settings)) {
        std::fprintf(stderr, "stud: the link could not be passed to Roblox\n");
    }
}

namespace {

// The environment Stud was started with.
QProcessEnvironment environment_for_relaunch() {
    QProcessEnvironment env = environment_before_settings();
    env.remove(QStringLiteral("STUD_LOG_FILE"));
    if (g_layers_disable_was_set) {
        env.insert(QStringLiteral("VK_LOADER_LAYERS_DISABLE"), g_host_layers_disable);
    } else if (::getenv("MANGOHUD") != nullptr || ::getenv("MANGOHUD_CONFIG") != nullptr) {
        env.remove(QStringLiteral("VK_LOADER_LAYERS_DISABLE"));
    }
    return env;
}

}  // namespace

void refresh_stud() {
    // In place of this process, so nothing of it is left to wait for: its lock and its sockets close with it.
    std::vector<std::string> environment;
    for (const QString& each : environment_for_relaunch().toStringList()) environment.push_back(each.toStdString());
    const bool alone = QCoreApplication::arguments().contains(QStringLiteral("--settings"));
    std::vector<std::string> arguments{stud::ui::launcher_command().toStdString(), alone ? "--settings" : "--refreshed"};
    const auto pointers = [](std::vector<std::string>& strings) {
        std::vector<char*> all;
        for (std::string& each : strings) all.push_back(each.data());
        all.push_back(nullptr);
        return all;
    };
    std::fflush(nullptr);
    if (const int passthrough = stud::logging::passthrough_stdout_fd(); passthrough >= 0) {
        ::dup2(passthrough, STDOUT_FILENO);
        ::dup2(passthrough, STDERR_FILENO);
    }
    if (g_lock_fd >= 0) ::unlink(open_session_path().c_str());
    ::execve(arguments.front().c_str(), pointers(arguments).data(), pointers(environment).data());
    std::fprintf(stderr, "stud: could not start Stud again: %s\n", std::strerror(errno));
}

void relaunch_stud() {
    g_relaunch_pending = true;
    const QProcessEnvironment env = environment_for_relaunch();
    const QString program = stud::ui::launcher_command();
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [program, env]() {
        if (g_lock_fd >= 0) {
            ::close(g_lock_fd);
            g_lock_fd = -1;
        }
        QProcess next;
        next.setProgram(program);
        next.setArguments({g_product == stud::ui::client::Product::Studio
                               ? QStringLiteral("--studio")
                               : QStringLiteral("--roblox")});
        next.setProcessEnvironment(env);
        if (const int passthrough = stud::logging::passthrough_stdout_fd(); passthrough >= 0) {
            next.setChildProcessModifier([passthrough] {
                ::dup2(passthrough, STDOUT_FILENO);
                ::dup2(passthrough, STDERR_FILENO);
            });
        }
        if (!next.startDetached()) {
            std::fprintf(stderr, "stud: could not start Stud again (%s)\n", qPrintable(program));
        }
    });
    end_stud();
}

void show_crash_dialog(const QString& which_process) {
    const QString log = QString::fromUtf8(qgetenv("STUD_LOG_FILE"));
    qApp->setQuitOnLastWindowClosed(false);

    auto* box = new QMessageBox;
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIconPixmap(QPixmap(QStringLiteral(":/stud-logo-update.png"))
                           .scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    box->setWindowTitle(QStringLiteral("Stud"));
    box->setText(QCoreApplication::translate("stud::ui::Main", "Oops, Stud has crashed!"));
    box->setInformativeText(
        log.isEmpty()
            ? QCoreApplication::translate("stud::ui::Main", "%1 stopped unexpectedly.").arg(which_process)
            : QCoreApplication::translate("stud::ui::Main",
                                          "%1 stopped unexpectedly.\n\nThe log for this session has "
                                          "been written and can be exported.")
                  .arg(which_process));
    QPushButton* export_button = nullptr;
    if (!log.isEmpty()) {
        export_button = box->addButton(QCoreApplication::translate("stud::ui::Main", "Export logs"),
                                       QMessageBox::ActionRole);
    }
    box->addButton(QMessageBox::Close);

    QObject::connect(box, &QMessageBox::finished, qApp, [box, export_button, log]() {
        if (export_button != nullptr && box->clickedButton() == export_button) {
            const QString target = stud::ui::ask_export_target(
                nullptr, QCoreApplication::translate("stud::ui::Main", "Export Stud log"), QFileInfo(log).fileName(),
                QCoreApplication::translate("stud::ui::Main", "Log files (*.log);;All files (*)"));
            if (!target.isEmpty()) {
                if (!stud::ui::copy_scrubbed_log(log, target)) {
                    QMessageBox::warning(
                        nullptr, QStringLiteral("Stud"),
                        QCoreApplication::translate("stud::ui::Main", "Could not write %1.").arg(target));
                }
            }
        }
        stud::ui::end_stud();
    });
    box->exec();
}

void show_gpu_fault_dialog() {
    if (g_client == nullptr || g_client->state() == QProcess::NotRunning) return;
    // Still being written; the open file follows its new name.
    if (const QString log = qEnvironmentVariable("STUD_LOG_FILE"); log.endsWith(QStringLiteral(".log"))) {
        const QString kept = log.chopped(4) + kGpuFaultLog;
        if (QFile::rename(log, kept)) {
            qputenv("STUD_LOG_FILE", kept.toUtf8());
            std::printf("stud: this log is kept as %s\n", qPrintable(QFileInfo(kept).fileName()));
        }
    }
    auto* box = new QMessageBox(QMessageBox::Warning, QStringLiteral("Stud"),
                                QCoreApplication::translate("stud::ui::Main", "The graphics card stopped responding"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setInformativeText(QCoreApplication::translate(
        "stud::ui::Main", "Roblox is still running, but its picture won't come back until it restarts."));
    QPushButton* restart = box->addButton(QCoreApplication::translate("stud::ui::Main", "Restart Roblox"),
                                          QMessageBox::AcceptRole);
    box->addButton(QMessageBox::Close);
    QObject::connect(g_client, &QProcess::finished, box, &QMessageBox::close);
    QObject::connect(box, &QMessageBox::finished, qApp, [box, restart] {
        if (box->clickedButton() != restart) return;
        terminate_stud_session();
        relaunch_stud();
    });
    box->open();
}

}  // namespace stud::ui

int main(int argc, char** argv) {
    // The launcher may close the output it gave us; a write to it must not end Stud.
    std::signal(SIGPIPE, SIG_IGN);
    ignore_inherited_driver_filters();
    keep_mangohud_out_of_this_process();

    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/stud-logo-color.png"));
    // Wayland finds the icon through app_id; the client reports the same id.
    QGuiApplication::setDesktopFileName(QStringLiteral(STUD_APP_ID));
    QCoreApplication::setApplicationName(QStringLiteral("Stud"));

    // Before anything draws, so the welcome page and the tray menu are translated too.
    // A settings file that doesn't load is reported later; English until then.
    std::string language = "system";
    try {
        language = stud::config::load_settings(stud::config::default_config_path()).language;
    } catch (const stud::config::SettingsError&) {
    }
    stud::ui::translation::install(language);
    {
        stud::config::StudSettings look;
        try {
            look = stud::config::load_settings(stud::config::default_config_path());
        } catch (const stud::config::SettingsError&) {
        }
        // Legacy is read once: the desktop's style and frames can't be swapped under open windows.
        stud::ui::theme::set_legacy(look.legacy_ui);
        stud::ui::show_look(look);
        if (!look.legacy_ui) stud::ui::title_bar::install();
    }

    // Remove Stud 1.x's Android engine, APK and caches; its settings, flags,
    // customizations and logs stay.
    {
        const auto removed = stud::ui::stud1::remove_remnants(
            QString::fromStdString(stud::paths::data_dir()),
            QString::fromStdString(stud::paths::cache_dir()));
        if (!removed.paths.isEmpty()) {
            for (const QString& path : removed.paths) {
                std::printf("stud: removed Stud 1.x's %s\n", qPrintable(path));
            }
            const QString size = QLocale().formattedDataSize(removed.bytes);
            stud::ui::send_notification(
                QCoreApplication::translate("stud::ui::Main", "Welcome to Stud 2.0"),
                QCoreApplication::translate("stud::ui::Main",
                                            "Stud 1.x's Android files are gone (%1 freed). Settings and FFlags "
                                            "were kept. Log in to Roblox again in the new "
                                            "client.")
                    .arg(size));
        }
    }
    // QtWebEngine's profile, unused since Rosemary shows web views with WPE WebKit.
    for (const std::string& dir : {stud::paths::data_dir(), stud::paths::cache_dir()}) {
        QDir(QString::fromStdString(dir) + QStringLiteral("/webview")).removeRecursively();
    }

    if (argc > 1 && std::string(argv[1]) == "--install-desktop-entry") {
        return stud::ui::install_desktop_entry();
    }
    if (!qEnvironmentVariable("APPIMAGE").isEmpty()) {
        const QString entry = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                              QStringLiteral("/applications/") + QStringLiteral(STUD_APP_ID) +
                              QStringLiteral(".desktop");
        if (!QFileInfo::exists(entry)) {
            std::printf("stud: no desktop entry yet, run `%s --install-desktop-entry` for the "
                        "taskbar icon and roblox:// links\n",
                        qPrintable(qEnvironmentVariable("APPIMAGE")));
        }
    }

    check_flatpak_permissions();

    // A running Stud owns the Settings window; this hands the request over.
    if (argc > 1 && std::string(argv[1]) == "--settings") {
        if (stud::ui::SettingsWindow::handOffToRunningInstance()) return 0;
        stud::ui::SettingsWindow::listenForOpenRequests();
        stud::ui::SettingsWindow::showSingleton();
        run_to_the_end();
    }

    // Only the link's key names and sizes are logged: it holds a join ticket.
    // --roblox and --studio skip the welcome page's choice.
    std::optional<QString> deep_link;
    std::optional<stud::ui::client::Product> product;
    if (argc > 1 && std::string(argv[1]) == "--roblox") product = stud::ui::client::Product::Player;
    if (argc > 1 && std::string(argv[1]) == "--studio") product = stud::ui::client::Product::Studio;
    const std::optional<QString> place = argc > 1 ? place_file(argv[1]) : std::nullopt;
    if (place) {
        product = stud::ui::client::Product::Studio;
        deep_link = place;
        std::printf("stud: opening a place file in Studio\n");
    } else if (argc > 1 && std::string(argv[1]).rfind("roblox-studio", 0) == 0) {
        product = stud::ui::client::Product::Studio;
        deep_link = QString::fromUtf8(argv[1]);
        std::printf("stud: Studio link of %zu bytes\n", std::strlen(argv[1]));
    } else if (argc > 1 && argv[1][0] != '-') {
        product = stud::ui::client::Product::Player;
        if (stud::ui::is_roblox_link(argv[1])) {
            deep_link = QString::fromUtf8(argv[1]);
            std::printf("stud: deep link of %zu bytes\n", std::strlen(argv[1]));
        } else {
            std::printf("stud: the launch argument is not a Roblox deep link\n");
        }
    }

    stud::config::StudSettings settings;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const stud::config::SettingsError& e) {
        std::fprintf(stderr, "%s; launching with default settings\n", e.what());
    }

    // Started again from Settings, which was open over the welcome page.
    const bool refreshed = argc > 1 && std::string(argv[1]) == "--refreshed";
    if (refreshed) QTimer::singleShot(0, qApp, [] { stud::ui::SettingsWindow::showSingleton(); });
    const bool welcome_page = !product && (refreshed || !settings.open_player_directly);
    stud::ui::sounds::start_music(settings);
    if (!product) {
        product = welcome_page ? stud::ui::choose_product() : std::optional(stud::ui::client::Product::Player);
    }
    if (!product) {
        // Closed without a choice. An open Settings stays until it is closed.
        stud::ui::sounds::stop_music();
        const QWidgetList windows = QApplication::topLevelWidgets();
        if (std::any_of(windows.begin(), windows.end(), [](const QWidget* w) { return w->isVisible(); })) {
            run_to_the_end();
        }
        return 0;
    }

    // The welcome page's Settings button may have changed them.
    if (welcome_page) {
        try {
            settings = stud::config::load_settings(stud::config::default_config_path());
        } catch (const stud::config::SettingsError&) {
        }
    }
    stud::ui::sounds::play_launch(settings);
    if (!launch_game(*product, deep_link, settings)) {
        const QWidgetList windows = QApplication::topLevelWidgets();
        if (std::none_of(windows.begin(), windows.end(),
                         [](const QWidget* w) { return w->isVisible(); })) {
            stud::ui::end_stud();
        }
        run_to_the_end();
    }

    // This process stays as the client's parent so it can report a crash.
    stud::ui::SettingsWindow::listenForOpenRequests(g_product == stud::ui::client::Product::Studio);
    show_tray(settings.system_tray);
    // What is Stud's own in a session follows Settings at once; what Roblox reads as it starts can't.
    QObject::connect(stud::ui::SettingsEvents::instance(), &stud::ui::SettingsEvents::saved, qApp,
                     [](const stud::config::StudSettings& saved) {
                         if (g_activity != nullptr) g_activity->set_options(activity_options(saved));
                         show_tray(saved.system_tray);
                     });
    app.setQuitOnLastWindowClosed(false);
    run_to_the_end();
}
