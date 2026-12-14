#pragma once

#include <string>
#include <string_view>

namespace stud::ui {

// A roblox: or roblox-player: link, which goes to the client unchanged.
bool is_roblox_link(std::string_view argument);

// The roblox: link that joins what someone pasted: a place ID, a game's page
// (with its private server code, if any), a share link, or a roblox: link.
// Empty for anything else.
std::string join_link(std::string_view pasted);

}  // namespace stud::ui
