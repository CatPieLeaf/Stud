// What of the client's log may reach the session log, and a log made to be shared.

#include "log_scrub.h"
#include "check.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int main() {
    using stud::ui::scrub_log_line;
    const auto becomes = [](const char* line, const char* kept) {
        const std::string got = scrub_log_line(line);
        if (got != kept) std::printf("got: %s\n", got.c_str());
        check(got == kept, line);
    };
    const auto stays = [&](const char* line) { becomes(line, line); };

    // A join ticket, in every form it is written.
    becomes(R"(doTeleport: joinScriptUrl https://x/Join.ashx?ticketVersion=2&ticket={"UserId"%3a1}&a=b c)",
            "doTeleport: joinScriptUrl https://x/Join.ashx?ticketVersion=2&ticket=<removed>");
    becomes("authenticationTicket=abc", "authenticationTicket=<removed>");
    becomes(R"({"ticket":"abc"})", R"({"ticket":<removed>)");
    becomes("u?ticket%3Dabc", "u?ticket%3D<removed>");
    becomes("u?ticket%3Aabc", "u?ticket%3A<removed>");
    becomes("ticket : abc", "ticket :<removed>");
    becomes(R"({\"ticket\":\"abc\"})", R"({\"ticket\":<removed>)");
    becomes("%22ticket%22%3A%22abc", "%22ticket%22%3A<removed>");
    stays("a ticket was issued");
    stays("sticker=1");

    // What lets someone in, or says who someone is.
    becomes(R"(BODY: {"placeId":12,"accessCode":"af-12","joinOrigin":"list"})",
            R"(BODY: {"placeId":12,"accessCode":"<removed>","joinOrigin":"list"})");
    becomes(R"({"isTeleport":true,"teleportToken":"eyJhbGciOiJI.eyJzdWIi.x_-y","gameJoinAttemptId":"d4"})",
            R"({"isTeleport":true,"teleportToken":"<removed>","gameJoinAttemptId":"d4"})");
    becomes("got eyJhbGciOiJIUzI1.eyJzdWIiOiIx.sig-1 back", "got <removed> back");
    becomes(R"({"userIdToFollow":12345,"placeId":678})", R"({"userIdToFollow":<removed>,"placeId":678})");
    becomes("placeid:678, userid:12345, universeid:9", "placeid:678, userid:<removed>, universeid:9");
    becomes(".ROBLOSECURITY=_|WARNING:-DO-NOT-SHARE", ".ROBLOSECURITY=<removed>");
    becomes("Authorization: Bearer abcdef123456", "Authorization: Bearer <removed>");
    becomes(R"(command:[{"moduleID":"Game","functionName":"launchGame","params":{"placeId":"1"}}])",
            R"(command:[{"moduleID":"Game","functionName":"launchGame" <removed>)");
    becomes("mail to some.one@example.org now", "mail to <email> now");
    becomes("/Volumes/Host/var/home/someone/.local", "/Volumes/Host/var/home/<user>/.local");
    becomes("WAL file /Users/someone/Library", "WAL file /Users/<user>/Library");
    becomes("Script 'Players.Some_One1.PlayerScripts.Misc', Line 3", "Script 'Players.<player>.PlayerScripts.Misc', Line 3");
    becomes("UDMUX Address = 128.116.1.2, Port = 5", "UDMUX Address = 128.116.x.x, Port = 5");
    becomes("player 128.116.1.2|53640", "player 128.116.x.x|53640");
    becomes("connect to 2001:db8:0:1::7 now", "connect to <address> now");
    becomes("connect to 2001:db8:1:2:3:4:5:6 now", "connect to <address> now");

    becomes("rosemary: webkit: loading https://www.roblox.com/login?token=a&b=c failed: x",
            "rosemary: webkit: loading https://www.roblox.com/login?<removed> failed: x");
    becomes("https://www.roblox.com/users/12345/profile", "https://www.roblox.com/users/<removed>/profile");

    // What says what went wrong.
    stays("2026-12-27T16:06:37.411Z,0.411736,6bfc5000,6,Critical [DFLog::Mimalloc] mi_option=1");
    stays("roblox 0.751.0.7511605 on NVIDIA 580.95.05, pci-0000:01:00.0, 127.0.0.1");
    stays("Players.LocalPlayer is nil");
    stays("https://players.roblox.com/v1 at 13:58:56");
    stays("icon@2x.png token: nil");
    stays("uses sleitnick/net@0.2.0");
    stays("rosemary: Metal: vkCreateInstance failed with ERROR_INCOMPATIBLE_DRIVER");
    stays("[46:46:20261218,120748.217771:INFO ClientCrashpadCallback.inl:65]");

    // The first of the same words is kept, and the rest are counted.
    stud::ui::RepeatedLines repeated;
    const auto start = stud::ui::RepeatedLines::Clock::now();
    std::string summary;
    check(repeated.keep("2026-12-27T16:06:37.411Z,0.4,6b,6 [FLog::Error] bad", start, summary), "the first is kept");
    check(!repeated.keep("2026-12-27T16:06:38.411Z,1.4,6c,6 [FLog::Error] bad", start, summary), "a repeat is not");
    check(repeated.keep("rosemary: x", start, summary) && repeated.keep("rosemary: x", start, summary),
          "Rosemary's own lines are");
    check(repeated.keep("  host pc 0x1", start, summary) && repeated.keep("  host pc 0x1", start, summary),
          "and a crash report's");
    check(summary.empty(), "nothing is summed up within the minute");
    check(repeated.keep("[FLog::Error] bad", start + std::chrono::minutes(1), summary), "a new minute starts over");
    check(summary == "stud: 1 more in the last minute of: [FLog::Error] bad\n", "and says how many there were");
    return 0;
}
