// Which launch arguments are Roblox links (ui/src/launch_uri.h).

#include "launch_uri.h"
#include "check.h"

#include <cstdio>
#include <string>

int main() {
    using stud::ui::is_roblox_link;
    check(!is_roblox_link(""), "an empty string is not a link");
    check(!is_roblox_link("/usr/bin/stud-ui"), "a file path is not a link");
    check(!is_roblox_link("https://www.roblox.com/games/123"), "an https URL is not a link");
    check(!is_roblox_link("roblox:"), "a bare scheme with nothing after it is not a link");
    check(!is_roblox_link("roblox-studio:1+launchmode:edit"), "a Studio link is not a Player link");
    check(is_roblox_link("roblox-player://1+launchmode:play+gameinfo:TICKET"), "the launcher protocol is a link");
    check(is_roblox_link("roblox-player:1+launchmode:app"), "the slashes are optional");
    check(is_roblox_link("roblox://experiences/start?placeId=606849621"), "the website's links are links");

    using stud::ui::join_link;
    const std::string start = "roblox://experiences/start?placeId=";
    check(join_link(" 606849621\n") == start + "606849621", "a place ID joins that place");
    check(join_link("https://www.roblox.com/games/606849621/Jailbreak") == start + "606849621",
          "a game's page joins its place");
    check(join_link("roblox.com/games/606849621?privateServerLinkCode=Ab_1-2") ==
              start + "606849621&linkCode=Ab_1-2",
          "a private server link keeps its code");
    check(join_link("https://www.roblox.com/games/start?placeId=1&gameInstanceId=abc-1") ==
              start + "1&gameInstanceId=abc-1",
          "a website launch link keeps its server");
    check(join_link("https://www.roblox.com/share?code=f00d&type=Server") ==
              "roblox://navigation/share_links?code=f00d&type=Server",
          "a share link goes to the client's own share handler");
    check(join_link("https://www.roblox.com/share?code=a%26b&type=Server").empty(),
          "a code with anything but letters, digits, _ and - is refused");
    check(join_link("roblox://experiences/start?placeId=1") == "roblox://experiences/start?placeId=1",
          "a roblox: link is kept");
    check(join_link("https://evil.example/games/1").empty(), "another site is refused");
    check(join_link("https://www.roblox.com/users/1/profile").empty(), "a page that is no game is refused");
    check(join_link("").empty(), "nothing pasted is nothing to join");
    std::printf("all launch-link checks passed\n");
    return 0;
}
