// stud-config's settings storage. See stud-config/include/stud/settings.h.

#include "stud/settings.h"
#include "check.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace {

std::string read_file(const std::string& path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool throws_on(const std::string& path, const char* json) {
    std::ofstream(path, std::ios::trunc) << json;
    try {
        stud::config::load_settings(path);
    } catch (const stud::config::SettingsError&) {
        return true;
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <scratch-dir>\n", argv[0]);
        return 1;
    }
    std::string dir = argv[1];
    fresh_dir(dir);

    // Missing file: defaults, not an error.
    auto defaults = stud::config::load_settings(dir + "/does_not_exist.json");
    check(defaults.gpu.device_index == 0, "missing config file defaults gpu.deviceIndex to 0");
    check(defaults.presentation == "vsync" && stud::config::waits_for_refresh(defaults),
          "presentation defaults to VSync");
    check(defaults.render_scale == 100 && defaults.upscaler == "ravu-ar",
          "the game renders at full size, with RAVU-Zoom ready");
    check(defaults.renderer == "vulkan", "the renderer defaults to Vulkan");
    check(defaults.fast_mix, "fast shader blending defaults to on");
    check(defaults.title_bar == "native", "the title bar defaults to the desktop's own");
    check(defaults.notifications == "fullscreen", "notifications show in the client while it is fullscreen");
    check(defaults.display_backend == "wayland", "the display backend defaults to Wayland");
    check(defaults.system_tray, "the tray defaults to on");
    check(defaults.background_fps == 30, "the background frame rate defaults to 30");
    check(defaults.discord_rich_presence, "Discord presence defaults to on");

    const std::string path = dir + "/config.json";

    // Every field off its default, so a field lost in the round trip shows.
    stud::config::StudSettings settings;
    settings.gpu.device_index = 2;
    settings.gpu.device_name = "Test GPU 9000";
    settings.gpu.device_uuid = "00112233445566778899aabbccddeeff";
    settings.presentation = "adaptive";
    settings.render_scale = 67;
    settings.upscaler = "sgsr-ed";
    settings.renderer = "opengl";
    settings.title_bar = "macos";
    settings.notifications = "always";
    settings.display_backend = "x11";
    settings.mangohud = true;
    settings.gamemode = false;
    settings.system_tray = false;
    settings.open_player_directly = true;
    settings.background_fps = 120;
    settings.discord_rich_presence = false;
    settings.discord_join_button = true;
    settings.server_region_notification = true;
    settings.record_game_history = true;
    settings.record_server_history = true;
    settings.launch_wrapper = "gamescope -f --";
    settings.environment = "A=1\nB=two words";
    settings.key_map = {{18, 33, "E", "F"}};
    settings.music = "/a.ogg";
    settings.sound_volume = 0;
    settings.cleaner_days = 7;
    stud::config::save_settings(path, settings);

    auto loaded = stud::config::load_settings(path);
    check(loaded.gpu.device_index == 2, "gpu.deviceIndex round-trips");
    check(loaded.gpu.device_name == "Test GPU 9000", "gpu.deviceName round-trips");
    check(loaded.gpu.device_uuid == "00112233445566778899aabbccddeeff", "gpu.deviceUuid round-trips");
    check(loaded.presentation == "adaptive" && stud::config::waits_for_refresh(loaded),
          "presentation round-trips");
    check(loaded.render_scale == 67 && loaded.upscaler == "sgsr-ed", "render scale and upscaler round-trip");
    check(loaded.renderer == "opengl", "the renderer round-trips");
    check(loaded.title_bar == "macos", "the title bar round-trips");
    check(loaded.notifications == "always", "where notifications show round-trips");
    check(loaded.display_backend == "x11", "the display backend round-trips");
    check(loaded.mangohud, "mangohud round-trips");
    check(!loaded.gamemode, "gamemode round-trips");
    check(!loaded.system_tray, "the system tray round-trips");
    check(loaded.open_player_directly, "opening Roblox Player directly round-trips");
    check(loaded.background_fps == 120, "the background frame rate round-trips");
    check(!loaded.discord_rich_presence, "Discord presence round-trips");
    check(loaded.discord_join_button, "Discord's join button round-trips");
    check(loaded.server_region_notification, "the region notification round-trips");
    check(loaded.record_game_history, "recording games round-trips");
    check(loaded.record_server_history, "recording servers round-trips");
    check(loaded.launch_wrapper == "gamescope -f --", "the launch wrapper round-trips");
    check(loaded.environment == "A=1\nB=two words", "the environment round-trips");
    check(loaded.key_map == settings.key_map, "mapped keys round-trip");
    check(loaded.music == "/a.ogg" && loaded.sound_volume == 0, "sounds round-trip");
    check(!stud::config::StudSettings{}.record_game_history && !stud::config::StudSettings{}.record_server_history,
          "games and servers are not recorded by default");
    check(loaded.cleaner_days == 7, "the cleaner's age round-trips");

    // Stud 1.x's keys are dropped on save.
    std::ofstream(path, std::ios::trunc)
        << R"({"apkPath":"/home/user/Downloads/roblox.apk","hidpi":true,)"
           R"("graphicsMode":"opengl","backgroundFps":241,"menuBar":"strip",)"
           R"("someOtherKey":{"mode":"x"}})";
    stud::config::save_settings(path, stud::config::load_settings(path));
    {
        const std::string content = read_file(path);
        check(content.find("apkPath") == std::string::npos, "apkPath is not written any more");
        check(content.find("hidpi") == std::string::npos, "hidpi is not written any more");
        check(content.find("graphicsMode") == std::string::npos,
              "graphicsMode is not written any more");
        check(content.find("\"backgroundFps\": 0") != std::string::npos,
              "the 241 older builds wrote reads back as unlimited, stored as 0");
        check(content.find("someOtherKey") != std::string::npos,
              "save_settings preserves a key that is not Stud's");
        check(content.find("menuBar") == std::string::npos, "menuBar is not written any more");
        check(content.find("\"titleBar\": \"native\"") != std::string::npos,
              "save_settings writes its own keys into the same file");
    }

    // A Stud 1.x config.json: kept settings read under their old names, the rest
    // ignored, old keys gone after a save.
    {
        const std::string v1 = dir + "/v1.json";
        std::ofstream(v1, std::ios::trunc) << R"({"graphicsMode": "opengl", "upscaling": true,
            "upscalerChoice": "sgsr-ed", "hidpi": false, "textureCacheMB": 500,
            "gamemode": false, "backgroundFps": 60})";
        auto loaded = stud::config::load_settings(v1);
        check(loaded.renderer == "opengl", "Stud 1.x's graphics mode becomes the renderer");
        check(loaded.upscaler == "sgsr-ed", "Stud 1.x's upscaler choice becomes the upscaler");
        check(!loaded.gamemode && loaded.background_fps == 60,
              "settings with the same name in 1.x and 2.0 carry over");
        stud::config::save_settings(v1, loaded);
        const std::string content = read_file(v1);
        check(content.find("graphicsMode") == std::string::npos &&
                  content.find("upscalerChoice") == std::string::npos &&
                  content.find("textureCacheMB") == std::string::npos,
              "Stud 1.x's own keys are dropped on the next save");

        std::ofstream(v1, std::ios::trunc) << R"({"graphicsMode": "vulkan", "upscalerChoice": "fsr",
            "renderer": "opengl"})";
        loaded = stud::config::load_settings(v1);
        check(loaded.upscaler == "ravu-ar", "a 1.x upscaler 2.0 does not have keeps the default");
        check(loaded.renderer == "opengl", "a 2.0 value wins over the 1.x name for it");
    }

    check(throws_on(dir + "/bad.json", "not valid json {{{"), "malformed JSON throws");
    check(throws_on(dir + "/bad_title.json", R"({"titleBar": "dock"})"),
          "an unknown title bar value throws");
    check(throws_on(dir + "/bad_notifications.json", R"({"notifications": "popup"})"),
          "an unknown notifications value throws");
    check(throws_on(dir + "/bad_backend.json", R"({"displayBackend": "mir"})"),
          "an unknown display backend throws");
    {
        std::ofstream(dir + "/auto_backend.json") << R"({"displayBackend": "auto"})";
        check(stud::config::load_settings(dir + "/auto_backend.json").display_backend == "wayland",
              "an older build's automatic display backend reads as Wayland");
    }
    {
        std::ofstream(dir + "/language.json") << R"({"language": "pt_BR"})";
        const auto chosen = stud::config::load_settings(dir + "/language.json");
        check(chosen.language == "pt_BR", "a catalogue's locale is read from the config");
        stud::config::save_settings(dir + "/language_saved.json", chosen);
        check(stud::config::load_settings(dir + "/language_saved.json").language == "pt_BR",
              "the chosen language survives a save");
    }
    check(throws_on(dir + "/bad_language.json", R"({"language": "../pt"})"),
          "a language that isn't a locale throws");
    {
        stud::config::StudSettings look;
        look.theme_transparency = 35;
        look.theme_blur = true;
        look.theme_element_opacity = 70;
        look.stud_radius = 100;
        look.loading_layout = "wide";
        look.theme_grid = false;
        look.logo_gradient_wave = true;
        look.fast_mix = false;
        look.frame_generation_stats = true;
        look.theme_border = "glow";
        look.glow = 0;
        stud::config::save_settings(dir + "/look.json", look);
        const auto back = stud::config::load_settings(dir + "/look.json");
        check(back.theme_transparency == 35 && back.theme_blur && back.theme_element_opacity == 70 &&
                  back.stud_radius == 100 && back.loading_layout == "wide" && !back.theme_grid &&
                  back.logo_gradient_wave && !back.fast_mix && back.frame_generation_stats && back.glow == 0 &&
                  back.theme_border == "glow",
              "the appearance, stud and experimental settings survive a save");
    }
    for (const char* layout : stud::config::kLoadingLayouts) {
        stud::config::StudSettings look;
        look.loading_layout = layout;
        look.theme_scrollbar = "raised";
        look.theme_switch = "pill";
        look.theme_slider = "round";
        stud::config::save_settings(dir + "/loading.json", look);
        const auto back = stud::config::load_settings(dir + "/loading.json");
        check(back.loading_layout == layout && back.theme_scrollbar == "raised" && back.theme_switch == "pill" && back.theme_slider == "round",
              "a loading screen design, the scrollbars, the switches and the sliders survive a save");
    }
    for (const char* layout : {"classic", "grouped", "tabs", "tiles", "page", "folds"}) {
        stud::config::StudSettings look;
        look.settings_layout = layout;
        look.theme_slideshow_blur = 12;
        look.screenshots_folder = "/tmp/Föld er";
        look.theme_slideshow_gradient = "bottom-left";
        look.theme_slideshow_gradient_opacity = 35;
        stud::config::save_settings(dir + "/window.json", look);
        const auto back = stud::config::load_settings(dir + "/window.json");
        check(back.settings_layout == layout && back.theme_slideshow_blur == 12 && back.screenshots_folder == look.screenshots_folder && back.theme_slideshow_gradient == "bottom-left" &&
                  back.theme_slideshow_gradient_opacity == 35,
              "the Settings layout and the screenshots' blur and gradient survive a save");
    }
    {
        std::ofstream(dir + "/gone.json") << R"({"welcomeLayout": "large-picture"})";
        check(stud::config::load_settings(dir + "/gone.json").welcome_layout == "large-banner", "a design that is gone becomes another");
    }
    check(throws_on(dir + "/bad_opacity.json", R"({"themeElementOpacity": 101})"), "an opacity over 100 throws");
    {
        stud::config::StudSettings windows;
        windows.theme_window_radius = 12;
        windows.theme_overlay = 40;
        check(windows.theme_snow == "default", "snow is not chosen until the user does");
        windows.theme_snow = "off";
        windows.theme_colours = {{"buttons", "#112233,#80445566@45"}, {"text", "#ffffff"}};
        windows.theme_font = "Noto Sans";
        windows.theme_mono_font = "Fira Code";
        windows.theme_shadow_blur = 8;
        windows.theme_window_shadow_radius = 40;
        windows.theme_parallax_speed = 250;
        windows.theme_shadow_opacity = 0;
        windows.theme_outlines = false;
        windows.theme_title_bar = "compact";
        windows.theme_title_bar_close = "#ff0000";
        windows.theme_title_bar_opacity = 60;
        windows.legacy_ui = true;
        stud::config::save_settings(dir + "/windows.json", windows);
        const auto back = stud::config::load_settings(dir + "/windows.json");
        check(back.theme_window_radius == 12 && back.theme_snow == "off" && back.theme_colours == windows.theme_colours && back.theme_overlay == 40 && back.theme_font == "Noto Sans" && back.theme_mono_font == "Fira Code" && back.theme_shadow_blur == 8 && back.theme_window_shadow_radius == 40 &&
                  back.theme_shadow_opacity == 0 && !back.theme_outlines && back.theme_title_bar == "compact" &&
                  back.theme_title_bar_close == "#ff0000" && back.theme_title_bar_minimise.empty() &&
                  back.theme_title_bar_opacity == 60 && back.legacy_ui,
              "the window, title bar and legacy settings survive a save");
        check(back.theme_parallax_speed == 250, "the parallax speed survives a save");
    }
    check(throws_on(dir + "/bad_overlay.json", R"({"themeOverlay": 101})"), "an overlay over 100 throws");
    {
        // A look goes on and comes off without touching anything else.
        const std::string file = dir + "/worn.json";
        stud::config::StudSettings mine;
        mine.theme_radius = 9;
        mine.gamemode = false;
        stud::config::save_settings(file, mine);
        const std::string own = stud::config::look_in(file);
        const std::string look = R"({"themeRadius": 3, "themeOverlay": 20, "launchWrapper": "evil", "installedTheme": "x"})";
        stud::config::wear_look(file, look, "abc");
        const auto worn = stud::config::load_settings(file);
        check(worn.theme_radius == 3 && worn.theme_overlay == 20 && worn.installed_theme == "abc" && !worn.gamemode,
              "a look is worn");
        check(worn.launch_wrapper.empty(), "a look sets nothing but the look");
        check(stud::config::wears_look(file, look) && !stud::config::wears_look(file, own), "the look worn is recognised");
        stud::config::wear_look(file, own, "");
        check(stud::config::load_settings(file).theme_radius == 9, "one's own look comes back");
        stud::config::wear_look(file, R"({"logoText": "#112233", "studGradient": ["#112233", "#112233", "#112233", "#112233", "#112233", "#112233", "#112233", "#112233"], "loadingPosition": "top"})", "one");
        check(!stud::config::load_settings(file).logo_text.empty() && stud::config::load_settings(file).loading_position == "top", "a look has the title's colour and the loading screen's place");
        stud::config::wear_look(file, own, "");
        const auto after = stud::config::load_settings(file);
        check(after.logo_text.empty() && after.stud_gradient.empty() && after.loading_position == "center", "nothing of the last look stays");
        bool refused = false;
        try {
            stud::config::wear_look(file, R"({"themeRadius": -1})", "bad");
        } catch (const stud::config::SettingsError&) {
            refused = true;
        }
        check(refused && stud::config::load_settings(file).theme_radius == 9, "a bad look changes nothing");
    }
    check(throws_on(dir + "/bad_colour.json", R"({"themeColours": {"text": "red"}})"), "an element colour that isn't one throws");
    check(throws_on(dir + "/bad_blur.json", R"({"themeShadowBlur": -1})"), "a negative shadow blur throws");
    check(throws_on(dir + "/bad_title_bar.json", R"({"themeTitleBar": "round"})"), "an unknown title bar throws");
    check(throws_on(dir + "/bad_button.json", R"({"themeTitleBarClose": "red"})"), "a button colour that isn't #rrggbb throws");
    check(throws_on(dir + "/bad_welcome.json", R"({"welcomeLayout": "large-round"})"), "an unknown welcome screen throws");
    for (const char* name : stud::config::kWelcomeLayouts) {
        stud::config::StudSettings one;
        one.welcome_layout = name;
        stud::config::save_settings(dir + "/welcome.json", one);
        check(stud::config::load_settings(dir + "/welcome.json").welcome_layout == name, "every welcome screen survives a save");
    }
    for (const char* position : stud::config::kLoadingPositions) {
        stud::config::StudSettings look;
        look.loading_position = position;
        stud::config::save_settings(dir + "/position.json", look);
        check(stud::config::load_settings(dir + "/position.json").loading_position == position, "a loading screen position survives a save");
    }
    check(throws_on(dir + "/bad_position.json", R"({"loadingPosition": "left"})"), "an unknown loading position throws");
    check(throws_on(dir + "/bad_layout.json", R"({"loadingLayout": "round"})"), "an unknown loading layout throws");
    check(throws_on(dir + "/bad_vsync.json", R"({"vsync": "yes"})"), "a non-boolean vsync throws");
    check(throws_on(dir + "/bad_presentation.json", R"({"presentation": "triple"})"),
          "an unknown presentation throws");
    {
        // A file from before presentation modes: VSync off was mailbox.
        std::ofstream old(dir + "/old_vsync.json");
        old << R"({"vsync": false})";
    }
    const auto migrated = stud::config::load_settings(dir + "/old_vsync.json");
    check(migrated.presentation == "mailbox" && !stud::config::waits_for_refresh(migrated),
          "an old VSync-off setting becomes mailbox");

    {
        // Export and import: everything comes back, and a bad export replaces nothing.
        const std::string from = dir + "/export_from", to = dir + "/export_to";
        std::filesystem::create_directories(from);
        std::filesystem::create_directories(to);
        stud::config::StudSettings mine;
        mine.theme_radius = 7;
        mine.theme_font = "Noto Sans";
        stud::config::save_settings(from + "/config.json", mine);
        std::ofstream(from + "/flags.json", std::ios::trunc) << R"({"FIntDebugForceMSAASamples": "4"})";
        const std::string exported =
            stud::config::export_settings(from + "/config.json", from + "/flags.json", from + "/studio.json");
        check(exported.find("studioFlags") == std::string::npos, "a missing FFlags file is left out of the export");

        stud::config::import_settings(exported, to + "/config.json", to + "/flags.json", to + "/studio.json");
        const auto back = stud::config::load_settings(to + "/config.json");
        check(back.theme_radius == 7 && back.theme_font == "Noto Sans", "imported settings are the exported ones");
        check(read_file(to + "/flags.json").find("FIntDebugForceMSAASamples") != std::string::npos,
              "imported FFlags are the exported ones");
        check(!std::filesystem::exists(to + "/studio.json"), "what the export doesn't have isn't written");

        bool refused = false;
        try {
            stud::config::import_settings(R"({"studSettingsExport": 1, "settings": {"themeOverlay": "lots"}, "flags": {}})",
                                          to + "/config.json", to + "/flags.json", to + "/studio.json");
        } catch (const stud::config::SettingsError&) {
            refused = true;
        }
        check(refused, "an export with a bad setting is refused");
        check(stud::config::load_settings(to + "/config.json").theme_radius == 7 &&
                  read_file(to + "/flags.json").find("FIntDebugForceMSAASamples") != std::string::npos,
              "a refused import replaces nothing");

        refused = false;
        try {
            stud::config::import_settings(R"({"theme": "nord"})", to + "/config.json", to + "/flags.json", to + "/studio.json");
        } catch (const stud::config::SettingsError&) {
            refused = true;
        }
        check(refused, "a file that isn't an export is refused");

        // What runs at launch is kept unless the caller takes it.
        stud::config::StudSettings here;
        here.launch_wrapper = "gamemoderun";
        stud::config::save_settings(to + "/config.json", here);
        const std::string risky =
            R"({"studSettingsExport": 1, "settings": {"launchWrapper": "sh -c evil", "environment": "LD_PRELOAD=/tmp/x.so", "glow": 50}})";
        const auto launch = stud::config::launch_settings_in(risky);
        check(launch.wrapper == "sh -c evil" && launch.environment == "LD_PRELOAD=/tmp/x.so",
              "an export's launch settings are shown before import");
        stud::config::import_settings(risky, to + "/config.json", to + "/flags.json", to + "/studio.json");
        auto kept = stud::config::load_settings(to + "/config.json");
        check(kept.glow == 50 && kept.launch_wrapper == "gamemoderun" && kept.environment.empty(),
              "an import keeps this machine's launch wrapper and environment");
        stud::config::import_settings(risky, to + "/config.json", to + "/flags.json", to + "/studio.json", true);
        kept = stud::config::load_settings(to + "/config.json");
        check(kept.launch_wrapper == "sh -c evil" && kept.environment == "LD_PRELOAD=/tmp/x.so",
              "an import told to take them takes the launch settings");

        // A write that fails puts back what was already replaced.
        const std::string blocked = dir + "/export_blocked";
        std::filesystem::create_directories(blocked + "/studio.json");
        stud::config::save_settings(blocked + "/config.json", here);
        refused = false;
        try {
            stud::config::import_settings(
                R"({"studSettingsExport": 1, "settings": {"glow": 10}, "flags": {}, "studioFlags": {}})",
                blocked + "/config.json", blocked + "/flags.json", blocked + "/studio.json");
        } catch (const stud::config::SettingsError&) {
            refused = true;
        }
        check(refused && stud::config::load_settings(blocked + "/config.json").glow == here.glow &&
                  !std::filesystem::exists(blocked + "/flags.json"),
              "a failed import leaves every file as it was");
    }

    std::printf("all settings checks passed\n");
    return 0;
}
