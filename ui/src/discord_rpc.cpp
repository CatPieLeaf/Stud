#include "discord_rpc.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace stud::ui {

namespace {

// Framing: little-endian opcode and length, then the payload. 0 handshake, 1 frame.
constexpr uint32_t kOpHandshake = 0;
constexpr uint32_t kOpFrame = 1;

int g_fd = -1;
std::string g_application_id;
// 0 for Stud itself.
pid_t g_game_pid = 0;
std::mutex g_mutex;
int64_t g_nonce = 0;
// Kept so a Discord that starts later gets it too.
DiscordActivity g_presence;
bool g_has_presence = false;
// Discord answered the handshake. A socket can accept and hang up without it.
bool g_ready = false;
// Where the next search starts: past the socket that last hung up.
size_t g_next_path = 0;
std::string g_path;

std::string runtime_dir() {
    if (const char* xdg = std::getenv("XDG_RUNTIME_DIR")) return xdg;
    return "/tmp";
}

constexpr uint32_t kOpClose = 2;
std::string g_inbox;

// Once per message, since a refused connection is tried again every few seconds.
void log_once(const std::string& message) {
    static std::set<std::string> logged;
    if (!logged.insert(message).second) return;
    std::printf("stud: Discord rich presence: %s\n", message.c_str());
    std::fflush(stdout);
}

// Reads pending replies without waiting, so they don't pile up. False when Discord
// closed, after reading what it sent first: a refusal is a CLOSE frame, then the end.
// Only codes are logged from other frames, since READY names the account.
bool drain_replies() {
    char buf[4096];
    bool open = true;
    for (;;) {
        const ssize_t n = ::recv(g_fd, buf, sizeof(buf), MSG_DONTWAIT);
        if (n > 0) {
            g_inbox.append(buf, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        open = n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
        break;
    }
    while (g_inbox.size() >= 8) {
        uint32_t header[2];
        std::memcpy(header, g_inbox.data(), sizeof(header));
        if (g_inbox.size() - 8 < header[1]) break;
        const std::string payload = g_inbox.substr(8, header[1]);
        g_inbox.erase(0, 8 + static_cast<size_t>(header[1]));
        if (header[0] == kOpClose) {
            log_once(g_path + " refused: " + payload);
            return false;
        }
        const QJsonObject reply = QJsonDocument::fromJson(QByteArray::fromStdString(payload)).object();
        const QString event = reply.value(QStringLiteral("evt")).toString();
        if (event == QLatin1String("READY")) {
            g_ready = true;
            log_once("connected: " + g_path);
        } else if (event == QLatin1String("ERROR")) {
            const int code = reply.value(QStringLiteral("data")).toObject().value(QStringLiteral("code")).toInt();
            log_once("Discord refused an update, error " + std::to_string(code));
        }
    }
    if (!open) log_once(g_path + (g_ready ? " closed" : " hung up without answering"));
    return open;
}

// Non-blocking, so a Discord that stopped reading costs this update, not the thread.
bool send_frame(uint32_t opcode, const std::string& payload) {
    if (g_fd < 0 || !drain_replies()) return false;
    uint32_t header[2] = {opcode, static_cast<uint32_t>(payload.size())};
    std::string frame(reinterpret_cast<const char*>(header), sizeof(header));
    frame += payload;
    const ssize_t n = ::send(g_fd, frame.data(), frame.size(), MSG_NOSIGNAL);
    return n == static_cast<ssize_t>(frame.size());
}

std::string json(const QJsonObject& object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString();
}

// SET_ACTIVITY with `activity`; without one, the presence is cleared.
std::string set_activity(const QJsonObject* activity) {
    QJsonObject args{{QStringLiteral("pid"), qint64(g_game_pid > 0 ? g_game_pid : ::getpid())}};
    if (activity != nullptr) args.insert(QStringLiteral("activity"), *activity);
    return json({{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")},
                 {QStringLiteral("args"), args},
                 {QStringLiteral("nonce"), QString::number(++g_nonce)}});
}

void close_connection() {
    if (g_fd >= 0) {
        ::close(g_fd);
        g_fd = -1;
    }
    g_ready = false;
    g_inbox.clear();
}

// discord-ipc-0 to 9, since several Discord builds can run at once; also inside
// the Flatpak (app/<id>/) and Snap (snap.discord/) directories. The search goes on
// from the last one, so a socket that hangs up doesn't hide a working one.
bool connect_locked() {
    if (g_fd >= 0) return true;
    static const char* const kDirs[] = {"", "/app/com.discordapp.Discord",
                                        "/app/dev.vencord.Vesktop", "/snap.discord"};
    std::vector<std::string> paths;
    for (const char* dir : kDirs) {
        for (int i = 0; i < 10; ++i) {
            paths.push_back(runtime_dir() + dir + "/discord-ipc-" + std::to_string(i));
        }
    }
    for (size_t tried = 0; tried < paths.size(); ++tried) {
        const size_t index = (g_next_path + tried) % paths.size();
        const std::string& path = paths[index];
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return false;
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
            g_fd = fd;
            g_path = path;
            g_next_path = index + 1;
            const std::string handshake = json(
                {{QStringLiteral("v"), 1}, {QStringLiteral("client_id"), QString::fromStdString(g_application_id)}});
            if (!send_frame(kOpHandshake, handshake)) {
                close_connection();
                return false;
            }
            return true;
        }
        ::close(fd);
    }
    return false;
}

void send_presence_locked() {
    const DiscordActivity& a = g_presence;
    // Empty fields are left out.
    const auto put = [](QJsonObject& object, const char* key, const std::string& value) {
        if (!value.empty()) object.insert(QLatin1String(key), QString::fromStdString(value));
    };
    QJsonObject activity;
    put(activity, "details", a.details);
    put(activity, "state", a.state);
    QJsonObject assets;
    put(assets, "large_image", a.large_image);
    put(assets, "large_text", a.large_text);
    put(assets, "small_image", a.small_image);
    put(assets, "small_text", a.small_text);
    if (!assets.isEmpty()) activity.insert(QStringLiteral("assets"), assets);
    QJsonObject timestamps;
    if (a.start > 0) timestamps.insert(QStringLiteral("start"), qint64(a.start));
    if (a.end > 0) timestamps.insert(QStringLiteral("end"), qint64(a.end));
    if (!timestamps.isEmpty()) activity.insert(QStringLiteral("timestamps"), timestamps);
    if (a.status_display >= 0) activity.insert(QStringLiteral("status_display_type"), a.status_display);
    QJsonArray buttons;
    for (size_t i = 0; i < a.buttons.size() && i < 2; ++i) {
        buttons.append(QJsonObject{{QStringLiteral("label"), QString::fromStdString(a.buttons[i].first)},
                                   {QStringLiteral("url"), QString::fromStdString(a.buttons[i].second)}});
    }
    if (!buttons.isEmpty()) activity.insert(QStringLiteral("buttons"), buttons);

    if (!send_frame(kOpFrame, set_activity(&activity))) {
        // Discord went away; keep_connected() reconnects.
        close_connection();
    }
}

// Discord can start after Stud or restart (Equibop and Vesktop replace their socket
// each time), so the connection is watched and the presence resent on reconnect.
void keep_connected() {
    using namespace std::chrono_literals;
    constexpr auto kRetryInterval = 5s;
    auto waiting = 0ms;
    auto pause = 100ms;
    for (;;) {
        std::this_thread::sleep_for(pause);
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_application_id.empty()) return;
        const bool was_ready = g_ready;
        const bool open = g_fd >= 0 && drain_replies();
        if (open && g_ready) {
            if (!was_ready && g_has_presence) send_presence_locked();
            pause = kRetryInterval;
            waiting = 0ms;
            continue;
        }
        // Connected, and Discord's answer is still to come.
        if (open && waiting < kRetryInterval) {
            pause = 100ms;
            waiting += pause;
            continue;
        }
        if (open) log_once(g_path + " never answered");
        const bool dropped = g_fd >= 0;
        close_connection();
        waiting = 0ms;
        // A socket that just hung up is given time before the next try.
        pause = !dropped && connect_locked() ? 100ms : kRetryInterval;
    }
}

}  // namespace

void discord_rpc_start(const std::string& application_id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_application_id = application_id;
    if (g_application_id.empty()) return;
    // Discord not running is normal.
    connect_locked();
    std::thread(keep_connected).detach();
}

void discord_rpc_set(const DiscordActivity& presence) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_application_id.empty()) return;
    g_presence = presence;
    g_has_presence = true;
    // Without an answer yet, keep_connected() sends it once there is one.
    if (g_ready) send_presence_locked();
}

void discord_rpc_set_game(pid_t pid) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (pid == g_game_pid) return;
    // Discord keeps one activity per process, so the old one is cleared first.
    if (g_ready && g_has_presence) send_frame(kOpFrame, set_activity(nullptr));
    g_game_pid = pid;
    if (g_ready && g_has_presence) send_presence_locked();
}

void discord_rpc_stop() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_application_id.clear();
    if (g_fd < 0) return;
    send_frame(kOpFrame, set_activity(nullptr));
    close_connection();
}

}  // namespace stud::ui
