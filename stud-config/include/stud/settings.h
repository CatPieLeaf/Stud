#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// Stud's settings in ~/.config/stud/config.json. Roblox's own settings stay in
// Roblox's menu.

namespace stud::config {

// Slider values above this mean unlimited.
inline constexpr int kBackgroundFpsUnlimited = 240;

// How unlimited is stored.
inline constexpr int kBackgroundFpsNoLimit = 0;

// Whether it snows for someone who never chose: only in the Christmas release.
inline constexpr bool kSnowByDefault = false;

struct GpuSelection {
    // vkEnumeratePhysicalDevices order when chosen; name and UUID find it again if that changes.
    uint32_t device_index = 0;
    std::string device_name;
    std::string device_uuid;
};

struct StudSettings;
bool waits_for_refresh(const StudSettings& settings);

// Whether frames are generated, which OpenGL has no way to; that always uses VSync.
bool generates_frames(const StudSettings& settings);

// Whether going from `before` to `after` turns on VSync, by itself or through frame generation.
bool turns_on_vsync(const StudSettings& before, const StudSettings& after);

inline bool in_flatpak() {
    std::error_code error;
    return std::filesystem::exists("/.flatpak-info", error);
}

// The welcome screen's designs besides "compact".
inline constexpr const char* kWelcomeLayouts[] = {
    "large-sidebar", "large-banner", "large-tiles", "medium-split", "medium-banner", "medium-tiles",
    "medium-list", "small-tower", "small-card", "small-strip", "small-tiles", "small-side",
};

// Where the loading screen comes up besides "center".
inline constexpr const char* kLoadingPositions[] = {"top", "bottom", "top-left", "top-right", "bottom-left", "bottom-right"};

// The loading screen's designs besides "square".
inline constexpr const char* kLoadingLayouts[] = {
    "wide", "studs", "ring", "tall", "baseplate", "splash", "picture", "steps", "strip", "corner",
};

struct StudSettings {
    GpuSelection gpu;

    // "vulkan" (the Metal renderer, on Vulkan through Rosemary) or "opengl"
    // (via FFlagDebugGraphicsPreferOpenGL).
    std::string renderer = "vulkan";

    //   "vsync"     wait for each refresh (FIFO, interval 1)
    //   "adaptive"  wait unless late, then tear (FIFO relaxed, interval -1)
    //   "mailbox"   no wait, no tearing (on OpenGL, same as immediate)
    //   "immediate" no wait, may tear (IMMEDIATE, interval 0)
    std::string presentation = "vsync";

    // Percent of the window size the game renders at; 100 is full size.
    int render_scale = 100;
    // "ravu-ar" (RAVU-Zoom r2 with anti-ringing, then RCAS) or "sgsr-ed"
    // (Snapdragon GSR 1, edge-direction variant).
    // Rosemary's inexact but cheaper Metal mix() (ROSEMARY_METAL_MAP_MIX_TO_FMIX).
    bool fast_mix = true;
    std::string upscaler = "ravu-ar";

    // "off", "mako" or "openfg": the Vulkan layer that generates frames for Roblox (frame_generation.h).
    std::string frame_generation = "off";
    // The tool frame generation uses when on, kept while it is off.
    std::string frame_generation_tool = "mako";
    // MAKO's own overlay: real and generated frames, and what it is doing.
    bool frame_generation_stats = false;

    // The spinning stud (ui/src/cube.h). Texture: "default" (the Studs background's), "theme" (the theme's
    // own stud; no theme has one yet, so it is the default), "custom" (stud_texture_file from the
    // textures folder) or "random" (a PNG from that folder, changed with each loading quote).
    std::string stud_texture = "default";
    std::string stud_texture_file;
    // The eight corner colours the faces blend between, "#rrggbb"; empty for the stud's own.
    std::vector<std::string> stud_gradient;

    // The title's colours, #rrggbb; empty is the title's own.
    std::string logo_text;
    std::vector<std::string> logo_gradient;
    // The outline's colours travel along it.
    bool logo_gradient_wave = false;
    // "spin", "side-spin", "inverted-spin", "up-spin", "down-spin", "diagonal-spin", "rubiks-cube" or "swing".
    std::string stud_animation = "diagonal-spin";
    // Times the default speed; no upper limit.
    double stud_speed = 1.0;
    // Whether the stud is drawn with the close camera's perspective; off, it is nearly flat.
    bool stud_depth = true;
    // How round the stud is, in percent: 0 is the cube, 100 a ball.
    int stud_radius = 0;

    // How a custom or random picture meets the gradient on the stud.
    std::string stud_blend = "overlay";

    // Stud's own look: dark or light; the grid's background tone and the accent, each a
    // #rrggbb or empty for the grid's own, and where each comes from ("chosen", "system" for the
    // desktop's accent, or "rainbow"); and a picture behind the windows in place of the grid.
    std::string theme_mode = "dark";
    std::string theme_tone;
    std::string theme_tone_source = "chosen";
    std::string theme_accent;
    std::string theme_accent_source = "chosen";
    std::string theme_background;
    // How the background picture meets the window: "fit" fills it keeping its shape (cropped), "stretch" fills it squashed,
    // "cubemap" looks round inside it (panorama.h).
    std::string theme_background_fit = "fit";
    // Corner radius of every surface in Stud's windows, in logical pixels; 0 is square.
    int theme_radius = 0;
    // Percent of the desktop seen through the background of Stud's windows, and whether what is
    // seen is blurred (where the compositor can).
    int theme_transparency = 0;
    bool theme_blur = false;
    // Percent opacity of the surfaces on that background: cards, buttons, fields, menus.
    int theme_element_opacity = 100;
    // Without a background picture: the grid, or the plain colour.
    bool theme_grid = true;
    // How far the background picture is blurred, in pixels.
    // Screenshots on the welcome and loading screens: blurred by so many pixels, and the page's colour
    // laid over them from "top", "bottom", "left", "right", a corner such as "top-left", or "edges".
    int theme_slideshow_blur = 0;
    std::string theme_slideshow_gradient = "none";
    int theme_slideshow_gradient_opacity = 80;
    int theme_background_blur = 0;
    // Pictures as high as the window that scroll sideways over the background, the farthest first,
    // each at its own pixels a second: to the right, or below 0 to the left.
    struct ParallaxLayer {
        std::string picture;
        int speed = 0;
        bool operator==(const ParallaxLayer&) const = default;
    };
    std::vector<ParallaxLayer> theme_parallax;
    int theme_parallax_speed = 100;  // percent of each layer's own
    // A picture tiled over the background, "" for none, and how strongly, in percent.
    std::string theme_overlay_texture;
    int theme_overlay_texture_opacity = 50;
    // A window's edge: "none", "glow", or one that moves: "rainbow", "chase" or "pulse".
    std::string theme_border = "none";
    // The shared theme this look came from (ui/src/theme_store.h), "" for the user's own, and
    // whether shared themes are brought up to date when Stud starts.
    std::string installed_theme;
    bool update_themes = true;
    // What the pattern is: "grid" or "studs". And how it moves: "none", "drift", "lights" or "twinkle".
    std::string theme_pattern = "grid";
    std::string theme_motion = "none";
    // Elements the user coloured, by the names in theme::elements(): "#rrggbb" or "#aarrggbb", or
    // several with commas between and "@degrees" after for a gradient.
    std::map<std::string, std::string> theme_colours;
    // Whether each of those elements, "stud" and "title" is a gradient. One left out is if it was
    // given several colours; the stud and the title are.
    std::map<std::string, bool> theme_gradients;
    // Which way a gradient goes that has none of its own, as in "@degrees".
    int theme_gradient_direction = 90;
    // A picture on the face of every button; "" for none.
    std::string theme_button_texture;
    // A folder of icons to use in place of Stud's (mono_icon.h); "" for none.
    std::string theme_icons;

    // Stud's own windows (not Roblox's): their corners, a layer of the page colour over the
    // background, their shadow and outlines, and their title bar.
    int theme_window_radius = 0;
    int theme_overlay = 0;
    // Snow over the background: "on", "off", or "default" until the user chooses, which follows
    // kSnowByDefault of the Stud that runs.
    std::string theme_snow = "default";
    // How far the windows' own shadow spreads, in logical pixels; 0 is none. The two after it are of what is in them.
    int theme_window_shadow_radius = 24;
    int theme_shadow_blur = 0;
    int theme_shadow_opacity = 100;
    bool theme_outlines = true;
    std::string theme_title_bar = "standard";
    // #rrggbb, or empty for the palette's own.
    std::string theme_title_bar_close;
    std::string theme_title_bar_minimise;
    std::string theme_title_bar_maximise;
    // Stud's interface font and its monospaced one, by family; empty for Stud's own.
    std::string theme_font;
    std::string theme_mono_font;
    int theme_title_bar_opacity = 100;

    // Stud's look before the grid theme: the customization above is kept but not applied.
    bool legacy_ui = false;
    // Percent strength of the glow behind Stud's logo and stud; 0 is none.
    int glow = 100;
    // "square" (the stud over its text) or "wide" (a horizontal window).
    std::string loading_layout = "square";  // or one of kLoadingLayouts
    // The welcome screen: "compact", or "large" with the release notes, play time and screenshots.
    // Where on the display it comes up: "center" or one of kLoadingPositions.
    std::string loading_position = "center";

    std::string settings_layout = "grouped";  // or "classic", "tabs", "tiles", "page" or "folds"
    std::string welcome_layout = "medium-split";  // or "compact", or another of kWelcomeLayouts

    // The user's own quotes, one a line, for the welcome page and while Roblox starts; beside
    // Stud's, or in their place.
    std::string welcome_quotes;
    std::string loading_quotes;
    bool only_own_quotes = false;

    // What a button does under the pointer: "fade", "sweep", "sink", "outline", "outline-still" or "none".
    std::string theme_hover = "outline-still";

    // How a progress bar fills: "sweep", "stripes", "blocks" or "pulse".
    std::string theme_progress = "sweep";
    // How scrollbars look: "bar", "thin", "track", "accent" or "raised".
    std::string theme_scrollbar = "bar";
    // How a switch looks: "block", "pill", "thin", "filled" or "tick".
    std::string theme_switch = "block";
    // How a slider looks: "block", "round", "filled", "line" or "raised".
    std::string theme_slider = "block";

    // How the settings go from one category to the next: "fade", "slide" or "none".
    std::string theme_transition = "fade";

    // "macos" (with menu bar), "macos-no-menu", or "native" (the desktop's).
    std::string title_bar = "native";

    // Where a notification shows while the client runs: "system" (the
    // desktop's), "fullscreen" (a Mac-style banner in the client while it is
    // fullscreen, where the desktop hides its own) or "always" (that banner).
    std::string notifications = "fullscreen";
    // Show the notifications Roblox itself sends, such as an invitation.
    bool roblox_notifications = true;

    // "wayland" or "x11" (XWayland). Only read where both are available.
    std::string display_backend = "wayland";

    // "system" (the desktop's language) or a catalogue's locale, e.g. "pt".
    std::string language = "system";

    // FPS while no Roblox window has focus; kBackgroundFpsNoLimit for none.
    int background_fps = 30;

    bool mangohud = false;
    bool gamemode = true;

    // Where Roblox's screenshots go and the slideshow's come from. Empty for <Pictures>/Roblox.
    std::string screenshots_folder;

    // e.g. gamescope -f --, prime-run; split as a shell would. Empty for none.
    std::string launch_wrapper;
    // One NAME=value per line, set last so they win.
    std::string environment;
    // Keys, mouse buttons and controller inputs that act as another in Roblox: evdev codes, a
    // controller's from 0x300 (key_map.cpp), with the names they had when they were chosen.
    struct KeyMapping {
        int from = 0, to = 0;
        std::string from_name, to_name;
        bool operator==(const KeyMapping&) const = default;
    };
    std::vector<KeyMapping> key_map;
    // The user's own sounds, empty for none: one as Roblox launches, and music until it has.
    std::string launch_sound, music;
    int sound_volume = 50;  // percent

    // Off in the Flatpak, which needs an override for Discord's socket.
    bool discord_rich_presence = !in_flatpak();
    bool discord_join_button = false;

    // Flatpak only: shows the override controllers need.
    bool game_controllers = false;

    bool server_region_notification = false;

    // End the session when the player leaves a game, instead of returning home.
    bool close_on_leave = false;

    // History tab records. Servers are only kept with their games.
    bool record_game_history = false;
    bool record_server_history = false;

    // Roblox logs and caches and Stud's logs older than this are deleted at launch; 0 keeps them.
    int cleaner_days = 0;


    // Skip the welcome page and start Roblox Player.
    bool open_player_directly = false;

    bool system_tray = true;

    // Fetch what Stud gets from GitHub through jsDelivr's mirror first; GitHub stays
    // the fallback. Off, jsDelivr is GitHub's fallback.
    bool use_jsdelivr = false;
};

class SettingsError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Defaults for anything missing, including the whole file. Throws SettingsError on
// invalid JSON or a wrongly typed value instead of silently using defaults.
StudSettings load_settings(const std::string& path);

// Keeps keys in the file that StudSettings doesn't know.
void save_settings(const std::string& path, const StudSettings& settings);

std::string default_config_path();

std::string default_flag_overrides_path();

std::string default_studio_flags_path();

// Stud's settings, the Player's FFlags and Studio's in one JSON document, to move to
// another machine or keep. What isn't there yet (no file) is left out.
std::string export_settings(const std::string& config_path, const std::string& flags_path,
                            const std::string& studio_flags_path);

// What an export would set to run at launch, empty where it sets nothing. Throws
// SettingsError for a file that isn't an export.
struct LaunchSettings {
    std::string wrapper, environment;
};
LaunchSettings launch_settings_in(const std::string& text);
// The part of the config that is Stud's look, as a JSON object: what a shared theme holds.
// installed_theme while the look is legacy_ui's.
inline constexpr char kLegacyTheme[] = "legacy";

std::string look_in(const std::string& config_path);
// `look` with only what a look may set. Throws SettingsError when Stud would refuse a value.
std::string checked_look(const std::string& look);

// The defaults with a look over them. Throws SettingsError.
StudSettings settings_of_look(const std::string& look);
// Whether the config has just the look `look` gives it.
bool wears_look(const std::string& config_path, const std::string& look);
// Gives the config `look`, everything it leaves out at Stud's own, as the installed theme `id`
// ("" for the user's own). Throws SettingsError, having written nothing, for one Stud would refuse.
void wear_look(const std::string& config_path, const std::string& look, const std::string& id);

// Puts an exported document back, all of it or none. Throws SettingsError, having written
// nothing, unless it is an export whose settings load and whose FFlags are JSON objects.
// The launch wrapper and environment stay as they are unless take_launch is set.
void import_settings(const std::string& text, const std::string& config_path, const std::string& flags_path,
                     const std::string& studio_flags_path, bool take_launch = false);

}  // namespace stud::config
