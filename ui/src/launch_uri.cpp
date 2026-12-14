#include "launch_uri.h"

#include <algorithm>

namespace stud::ui {

namespace {

bool all_digits(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

// Only what a Roblox code or ID is made of, so a pasted value cannot add
// parameters of its own to the link.
bool plain(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
               c == '-';
    });
}

std::string_view query_value(std::string_view query, std::string_view key) {
    while (!query.empty()) {
        const size_t end = query.find('&');
        const std::string_view pair = query.substr(0, end);
        if (pair.size() > key.size() && pair.starts_with(key) && pair[key.size()] == '=') {
            return pair.substr(key.size() + 1);
        }
        if (end == std::string_view::npos) break;
        query.remove_prefix(end + 1);
    }
    return {};
}

std::string_view trimmed(std::string_view text) {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    while (!text.empty() && space(text.back())) text.remove_suffix(1);
    return text;
}

}  // namespace

bool is_roblox_link(std::string_view argument) {
    for (const std::string_view scheme : {"roblox:", "roblox-player:"}) {
        if (argument.size() > scheme.size() && argument.starts_with(scheme)) return true;
    }
    return false;
}

std::string join_link(std::string_view pasted) {
    pasted = trimmed(pasted);
    if (is_roblox_link(pasted)) return std::string(pasted);
    if (all_digits(pasted)) return "roblox://experiences/start?placeId=" + std::string(pasted);

    for (const std::string_view scheme : {"https://", "http://"}) {
        if (pasted.starts_with(scheme)) pasted.remove_prefix(scheme.size());
    }
    if (pasted.starts_with("www.")) pasted.remove_prefix(4);
    if (!pasted.starts_with("roblox.com/")) return {};
    pasted.remove_prefix(std::string_view("roblox.com/").size());
    const size_t mark = pasted.find('?');
    const std::string_view path = pasted.substr(0, mark);
    const std::string_view query = mark == std::string_view::npos ? std::string_view{} : pasted.substr(mark + 1);

    if (path == "share") {
        const std::string_view code = query_value(query, "code");
        const std::string_view type = query_value(query, "type");
        if (!plain(code) || !plain(type)) return {};
        return "roblox://navigation/share_links?code=" + std::string(code) + "&type=" + std::string(type);
    }

    std::string_view place;
    if (path == "games/start") {
        place = query_value(query, "placeId");
    } else if (path.starts_with("games/")) {
        place = path.substr(6);
        place = place.substr(0, place.find('/'));
    }
    if (!all_digits(place)) return {};
    std::string link = "roblox://experiences/start?placeId=" + std::string(place);
    const std::string_view server = query_value(query, "gameInstanceId");
    if (plain(server)) link += "&gameInstanceId=" + std::string(server);
    std::string_view code = query_value(query, "privateServerLinkCode");
    if (code.empty()) code = query_value(query, "linkCode");
    if (plain(code)) link += "&linkCode=" + std::string(code);
    return link;
}

}  // namespace stud::ui
