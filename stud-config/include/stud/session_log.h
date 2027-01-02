#pragma once

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

// One log per session: stdout and stderr, which carry the client's output too, are
// teed into it so users can send a log without a terminal or journal. A tee keeps
// the output going where it already went.
namespace stud::logging {

// What of a line may be written to the log.
using LineFilter = std::string (*)(std::string_view);

namespace detail {

// The original stdout, saved before the tee replaced fd 1.
inline int& passthrough_fd_storage() {
    static int fd = -1;
    return fd;
}

// Posted once everything written is in the log.
inline sem_t& drained() {
    static sem_t sem = [] {
        sem_t made{};
        ::sem_init(&made, 0, 0);
        return made;
    }();
    return sem;
}

struct TeeState {
    LineFilter filter = nullptr;
    int read_fd = -1;
    int log_fd = -1;
    int passthrough_fd = -1;
};

inline void write_fully(int fd, const char* data, size_t size) {
    size_t written = 0;
    while (written < size) {
        const ssize_t n = ::write(fd, data + written, size - written);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return;
        }
        written += static_cast<size_t>(n);
    }
}

// A stalled reader (paused terminal, unread pipe) would block every print in the
// process, so it misses that chunk; the log doesn't.
inline bool passthrough_ready(int fd) {
    pollfd p{fd, POLLOUT, 0};
    return ::poll(&p, 1, 0) > 0 && (p.revents & POLLOUT) != 0;
}

// "2026-12-27T13:58:56.123Z ", the clock and form Roblox's own lines start with. Those keep theirs,
// and an indented line belongs to the one before it.
inline std::string stamp(std::string_view line) {
    if (line.empty() || line.front() == ' ') return {};
    if (line.size() > 10 && line[4] == '-' && line[7] == '-' && line[10] == 'T') return {};
    timespec now{};
    ::clock_gettime(CLOCK_REALTIME, &now);
    tm utc{};
    ::gmtime_r(&now.tv_sec, &utc);
    char day[24], text[40];
    std::strftime(day, sizeof(day), "%Y-%m-%dT%H:%M:%S", &utc);
    const int size = std::snprintf(text, sizeof(text), "%s.%03dZ ", day, static_cast<int>(now.tv_nsec / 1000000));
    return std::string(text, static_cast<size_t>(size));
}

inline void write_line(const TeeState& state, std::string_view line) {
    std::string text = stamp(line);
    text += state.filter != nullptr ? state.filter(line) : std::string(line);
    text += '\n';
    write_fully(state.log_fd, text.data(), text.size());
    // Onto the disk at once: a freeze these lines tell of may take the computer with it.
    if (line.rfind("rosemary: health:", 0) == 0) ::fdatasync(state.log_fd);
}

inline void* tee_thread(void* arg) {
    auto* state = static_cast<TeeState*>(arg);
    char buffer[4096];
    std::string pending;
    for (;;) {
        const ssize_t got = ::read(state->read_fd, buffer, sizeof(buffer));
        if (got < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (got == 0) break;
        // A logger must never stall the process.
        if (state->passthrough_fd >= 0 && passthrough_ready(state->passthrough_fd)) {
            write_fully(state->passthrough_fd, buffer, static_cast<size_t>(got));
        }
        pending.append(buffer, static_cast<size_t>(got));
        size_t start = 0;
        for (size_t end; (end = pending.find('\n', start)) != std::string::npos; start = end + 1) {
            write_line(*state, std::string_view(pending).substr(start, end - start));
        }
        pending.erase(0, start);
    }
    if (!pending.empty()) write_line(*state, pending);
    ::close(state->read_fd);
    delete state;
    ::sem_post(&drained());
    return nullptr;
}

}  // namespace detail

// Does nothing for an empty path or a file that can't be opened.
inline bool start_session_log(const std::string& path, LineFilter filter = nullptr) {
    if (path.empty()) return false;
    const int log_fd =
        ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (log_fd < 0) return false;

    int pipe_fds[2] = {-1, -1};
    if (::pipe2(pipe_fds, O_CLOEXEC) != 0) {
        ::close(log_fd);
        return false;
    }

    const int passthrough = ::fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 0);
    detail::passthrough_fd_storage() = passthrough;

    detail::drained();
    auto* state = new detail::TeeState{filter, pipe_fds[0], log_fd, passthrough};
    pthread_t thread{};
    if (::pthread_create(&thread, nullptr, detail::tee_thread, state) != 0) {
        delete state;
        detail::passthrough_fd_storage() = -1;
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        ::close(log_fd);
        if (passthrough >= 0) ::close(passthrough);
        return false;
    }
    ::pthread_detach(thread);

    ::dup2(pipe_fds[1], STDOUT_FILENO);
    ::dup2(pipe_fds[1], STDERR_FILENO);
    ::close(pipe_fds[1]);

    // stdout is a pipe now, block-buffered by default, so a crash could lose the last lines.
    ::setvbuf(stdout, nullptr, _IOLBF, 0);
    ::setvbuf(stderr, nullptr, _IONBF, 0);
    return true;
}

// Puts the output back where it went before and waits for the log's last lines, a second at most:
// a child that inherited the output can hold it open.
inline void finish_session_log() {
    const int passthrough = detail::passthrough_fd_storage();
    if (passthrough < 0) return;
    std::fflush(stdout);
    ::dup2(passthrough, STDOUT_FILENO);
    ::dup2(passthrough, STDERR_FILENO);
    timespec until{};
    ::clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += 1;
    while (::sem_timedwait(&detail::drained(), &until) != 0 && errno == EINTR) {
    }
}

// The original stdout, or -1 without a tee. Give it to children as stdout and stderr.
inline int passthrough_stdout_fd() { return detail::passthrough_fd_storage(); }

}  // namespace stud::logging
