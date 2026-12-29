// Two fake Discords: the first refuses the handshake and hangs up, the second
// answers. The presence has to reach the second, and only after its answer.
#include "../ui/src/discord_rpc.h"

#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

int listen_at(const std::string& path) {
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 4) != 0) return -1;
    return fd;
}

bool readable(int fd, int ms) {
    pollfd p{fd, POLLIN, 0};
    return ::poll(&p, 1, ms) == 1;
}

std::string read_frame(int fd) {
    uint32_t header[2];
    if (!readable(fd, 3000) || ::recv(fd, header, sizeof(header), MSG_WAITALL) != sizeof(header)) return {};
    std::string payload(header[1], '\0');
    if (::recv(fd, payload.data(), payload.size(), MSG_WAITALL) != ssize_t(payload.size())) return {};
    return payload;
}

void write_frame(int fd, uint32_t opcode, const std::string& payload) {
    const uint32_t header[2] = {opcode, uint32_t(payload.size())};
    std::string frame(reinterpret_cast<const char*>(header), sizeof(header));
    frame += payload;
    (void)!::write(fd, frame.data(), frame.size());
}

int fail(const char* what) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    return 1;
}

int run(const std::string& dir) {
    const int refusing = listen_at(dir + "/discord-ipc-0");
    const int working = listen_at(dir + "/discord-ipc-1");
    if (refusing < 0 || working < 0) return fail("the fake sockets listen");

    stud::ui::discord_rpc_start("1");
    stud::ui::DiscordActivity activity;
    activity.details = "a game";
    stud::ui::discord_rpc_set(activity);

    if (!readable(refusing, 3000)) return fail("the first socket is tried");
    int client = ::accept(refusing, nullptr, nullptr);
    if (read_frame(client).find("client_id") == std::string::npos) return fail("a handshake comes first");
    write_frame(client, 2, R"({"code":4000,"message":"no"})");
    ::close(client);

    if (!readable(working, 15000)) return fail("the second socket is tried after the first hung up");
    client = ::accept(working, nullptr, nullptr);
    if (read_frame(client).find("client_id") == std::string::npos) return fail("the second gets a handshake");
    if (readable(client, 300)) return fail("nothing is sent before READY");
    write_frame(client, 1, R"({"cmd":"DISPATCH","evt":"READY"})");
    if (read_frame(client).find("a game") == std::string::npos) return fail("the presence follows READY");
    const std::string own = "\"pid\":" + std::to_string(::getpid()) + "}";
    stud::ui::discord_rpc_set_game(1);
    const std::string cleared = read_frame(client);
    if (cleared.find(own) == std::string::npos || cleared.find("a game") != std::string::npos) {
        return fail("Stud's own presence is cleared once the game has a process");
    }
    const std::string moved = read_frame(client);
    if (moved.find("\"pid\":1}") == std::string::npos || moved.find("a game") == std::string::npos) {
        return fail("the presence moves to the game's process");
    }
    stud::ui::discord_rpc_stop();
    return 0;
}

}  // namespace

int main() {
    char dir[] = "/tmp/stud-discord-XXXXXX";
    if (::mkdtemp(dir) == nullptr) return fail("a temporary directory");
    ::setenv("XDG_RUNTIME_DIR", dir, 1);
    const int result = run(dir);
    std::filesystem::remove_all(dir);
    return result;
}
