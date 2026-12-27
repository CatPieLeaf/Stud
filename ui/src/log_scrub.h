#pragma once

#include <chrono>
#include <map>
#include <string>
#include <string_view>

namespace stud::ui {

// What may be kept of a line of a log made to be shared: no ticket, token, access code,
// account id, name, email or address, and no message from a web page beyond its function's name.
std::string scrub_log_line(std::string_view line);

// Roblox writes the same script error or message thousands of times. One a minute is kept,
// with how many more there were.
class RepeatedLines {
public:
    using Clock = std::chrono::steady_clock;

    // Whether to write `line`. `summary` gets the counts of the minute that ended, in lines.
    bool keep(std::string_view line, Clock::time_point now, std::string& summary);
    std::string counts();

private:
    std::map<std::string, long, std::less<>> seen_;
    Clock::time_point since_{};
};

}  // namespace stud::ui
