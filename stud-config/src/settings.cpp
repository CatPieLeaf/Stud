#include "stud/settings.h"
#include "stud/stud_paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QJsonArray>
#include <QSaveFile>
#include <QTemporaryDir>

#include <algorithm>
#include <optional>
#include <cmath>
#include <initializer_list>

namespace {

bool is_integer(const QJsonValue& v) {
    return v.isDouble() && std::floor(v.toDouble()) == v.toDouble();
}

QString key_of(const char* key) { return QString::fromLatin1(key); }

QString text(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

namespace stud::config {

bool waits_for_refresh(const StudSettings& settings) {
    return settings.presentation == "vsync" || settings.presentation == "adaptive";
}

bool generates_frames(const StudSettings& settings) {
    return settings.frame_generation != "off" && settings.renderer != "opengl";
}

bool turns_on_vsync(const StudSettings& before, const StudSettings& after) {
    return (generates_frames(after) && !generates_frames(before)) ||
           (waits_for_refresh(after) && !waits_for_refresh(before) && !generates_frames(before));
}

StudSettings load_settings(const std::string& path) {
    StudSettings result;

    QFile file(text(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return result;
    }

    QJsonParseError error;
    const QJsonDocument parsed = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError) {
        throw SettingsError("stud: malformed config file '" + path + "': " + error.errorString().toStdString());
    }
    if (!parsed.isObject()) {
        throw SettingsError("stud: config file '" + path + "' must be a JSON object");
    }
    QJsonObject doc = parsed.object();
    const auto has = [&](const char* key) { return doc.contains(key_of(key)); };
    const auto at = [&](const char* key) { return doc.value(key_of(key)); };

    if (has("gpu")) {
        const QJsonObject gpu = at("gpu").toObject();
        const QJsonValue index = gpu.value(QStringLiteral("deviceIndex"));
        if (!at("gpu").isObject() || !is_integer(index) || index.toDouble() < 0) {
            throw SettingsError("stud: config '" + path +
                                "' has an invalid \"gpu\" (expected an object with an unsigned "
                                "\"deviceIndex\")");
        }
        result.gpu.device_index = static_cast<uint32_t>(index.toDouble());
        if (gpu.value(QStringLiteral("deviceName")).isString()) {
            result.gpu.device_name = gpu.value(QStringLiteral("deviceName")).toString().toStdString();
        }
        if (gpu.value(QStringLiteral("deviceUuid")).isString()) {
            result.gpu.device_uuid = gpu.value(QStringLiteral("deviceUuid")).toString().toStdString();
        }
    }

    // A wrongly typed key is an error; a missing one keeps its default.
    const auto read_bool = [&](const char* key, bool& out) {
        if (!has(key)) return;
        if (!at(key).isBool()) {
            throw SettingsError("stud: config '" + path + "' has a non-boolean \"" + key + "\"");
        }
        out = at(key).toBool();
    };
    const auto read_text = [&](const char* key, std::string& out) {
        if (!has(key)) return false;
        if (!at(key).isString()) {
            throw SettingsError("stud: config '" + path + "' has a non-string \"" + key + "\"");
        }
        out = at(key).toString().toStdString();
        return true;
    };
    const auto read_string = [&](const char* key, std::string& out,
                                 std::initializer_list<const char*> allowed) {
        std::string value;
        if (!read_text(key, value)) return;
        for (const char* option : allowed) {
            if (value == option) {
                out = value;
                return;
            }
        }
        throw SettingsError("stud: config '" + path + "' has an unrecognized \"" + key +
                            "\" \"" + value + "\"");
    };
    const auto read_int = [&](const char* key, int& out, const char* what) {
        if (!has(key)) return false;
        if (!is_integer(at(key))) {
            throw SettingsError("stud: config '" + path + "' has a \"" + key + "\" that is not " + what);
        }
        out = at(key).toInt();
        return true;
    };

    // Stud 1.x's names for the two settings 2.0 kept, read only when the 2.0 key is
    // missing; the next save drops them.
    if (!has("renderer") && at("graphicsMode").isString()) {
        const QString mode = at("graphicsMode").toString();
        if (mode == QLatin1String("vulkan") || mode == QLatin1String("opengl")) {
            doc.insert(QStringLiteral("renderer"), mode);
        }
    }
    if (!has("upscaler") && at("upscalerChoice").isString()) {
        const QString choice = at("upscalerChoice").toString();
        for (const char* known : {"ravu-ar", "sgsr-ed", "ravu", "sgsr", "linear"}) {
            if (choice == QLatin1String(known)) doc.insert(QStringLiteral("upscaler"), choice);
        }
    }
    read_string("renderer", result.renderer, {"vulkan", "opengl"});
    // Before 2.0.2, VSync was a bool; off meant mailbox.
    if (!has("presentation") && has("vsync")) {
        bool vsync = true;
        read_bool("vsync", vsync);
        result.presentation = vsync ? "vsync" : "mailbox";
    }
    read_string("presentation", result.presentation, {"vsync", "adaptive", "mailbox", "immediate"});
    int scale = 0;
    if (read_int("renderResolution", scale, "a percentage from 1 to 100")) {
        if (scale < 1 || scale > 100) {
            throw SettingsError("stud: config '" + path +
                                "' has a \"renderResolution\" that is not a percentage from 1 to 100");
        }
        result.render_scale = scale;
    }
    if (at("upscaler").isString()) {
        const QString old = at("upscaler").toString();
        if (old == QLatin1String("ravu") || old == QLatin1String("linear")) {
            doc.insert(QStringLiteral("upscaler"), QStringLiteral("ravu-ar"));
        }
        if (old == QLatin1String("sgsr")) doc.insert(QStringLiteral("upscaler"), QStringLiteral("sgsr-ed"));
    }
    read_string("upscaler", result.upscaler, {"ravu-ar", "sgsr-ed"});
    read_string("frameGeneration", result.frame_generation, {"off", "mako", "openfg"});
    if (result.frame_generation != "off") result.frame_generation_tool = result.frame_generation;
    read_string("frameGenerationTool", result.frame_generation_tool, {"mako", "openfg"});
    read_string("studTexture", result.stud_texture, {"default", "theme", "custom", "random"});
    read_bool("studDepth", result.stud_depth);
    read_string("studBlend", result.stud_blend, {"overlay", "normal", "multiply", "screen", "soft-light"});
    read_string("themeMode", result.theme_mode, {"dark", "light"});
    read_string("themeToneSource", result.theme_tone_source, {"chosen", "system", "rainbow"});
    read_string("themeAccentSource", result.theme_accent_source, {"chosen", "system", "rainbow"});
    if (!has("themeAccentSource") && at("themeSystemAccent").toBool()) result.theme_accent_source = "system";
    read_text("themeBackground", result.theme_background);
    read_string("themeBackgroundFit", result.theme_background_fit, {"fit", "stretch", "cubemap"});
    if (read_int("themeRadius", result.theme_radius, "an integer") && result.theme_radius < 0) {
        throw SettingsError("stud: config '" + path + "' has a \"themeRadius\" below 0");
    }
    for (const auto& [key, field] : {std::pair<const char*, int*>{"themeTransparency", &result.theme_transparency},
                                     std::pair<const char*, int*>{"themeElementOpacity", &result.theme_element_opacity},
                                     std::pair<const char*, int*>{"studRadius", &result.stud_radius},
                                     std::pair<const char*, int*>{"themeOverlay", &result.theme_overlay},
                                     std::pair<const char*, int*>{"themeSlideshowGradientOpacity", &result.theme_slideshow_gradient_opacity},
                                     std::pair<const char*, int*>{"themeOverlayTextureOpacity", &result.theme_overlay_texture_opacity},
                                     std::pair<const char*, int*>{"themeShadowOpacity", &result.theme_shadow_opacity},
                                     std::pair<const char*, int*>{"themeTitleBarOpacity", &result.theme_title_bar_opacity}}) {
        if (read_int(key, *field, "an integer") && (*field < 0 || *field > 100)) {
            throw SettingsError("stud: config '" + path + "' has a \"" + key + "\" outside 0 to 100");
        }
    }
    for (const auto& [key, field] : {std::pair<const char*, int*>{"themeWindowRadius", &result.theme_window_radius},
                                     std::pair<const char*, int*>{"themeBackgroundBlur", &result.theme_background_blur},
                                     std::pair<const char*, int*>{"themeSlideshowBlur", &result.theme_slideshow_blur},
                                     std::pair<const char*, int*>{"themeShadowBlur", &result.theme_shadow_blur},
                                     std::pair<const char*, int*>{"themeWindowShadowRadius", &result.theme_window_shadow_radius},
                                     std::pair<const char*, int*>{"themeParallaxSpeed", &result.theme_parallax_speed}}) {
        if (read_int(key, *field, "an integer") && *field < 0) {
            throw SettingsError("stud: config '" + path + "' has a \"" + key + "\" below 0");
        }
    }
    if (const QJsonValue layers = doc.value(QStringLiteral("themeParallaxLayers")); !layers.isUndefined()) {
        if (!layers.isArray()) throw SettingsError("stud: config '" + path + "' has a \"themeParallaxLayers\" that is not a list");
        for (const QJsonValue& value : layers.toArray()) {
            const QJsonValue picture = value[QStringLiteral("picture")], speed = value[QStringLiteral("speed")];
            if (!picture.isString() || !speed.isDouble()) {
                throw SettingsError("stud: config '" + path + "' has a \"themeParallaxLayers\" entry without a picture and a speed");
            }
            result.theme_parallax.push_back({picture.toString().toStdString(), qRound(speed.toDouble())});
        }
    }
    read_text("installedTheme", result.installed_theme);
    read_bool("updateThemes", result.update_themes);
    read_text("themeOverlayTexture", result.theme_overlay_texture);
    read_string("themeBorder", result.theme_border, {"none", "glow", "rainbow", "chase", "pulse"});
    read_bool("themeOutlines", result.theme_outlines);
    read_string("themeTitleBar", result.theme_title_bar, {"standard", "compact"});
    read_text("themeFont", result.theme_font);
    read_text("themeMonoFont", result.theme_mono_font);
    read_bool("legacyUi", result.legacy_ui);
    read_bool("themeBlur", result.theme_blur);
    read_bool("themeGrid", result.theme_grid);
    if (has("themeColours")) {
        static const QRegularExpression paint(QStringLiteral(
            "^#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8})(?:,#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8}))*(?:@[0-9]{1,3})?$"));
        const QJsonObject colours = at("themeColours").toObject();
        for (auto it = colours.begin(); it != colours.end(); ++it) {
            if (!paint.match(it.value().toString()).hasMatch()) {
                throw SettingsError("stud: config '" + path + "' has a colour for \"" + it.key().toStdString() + "\" that is not one");
            }
            result.theme_colours[it.key().toStdString()] = it.value().toString().toStdString();
        }
    }
    if (has("themeGradients")) {
        const QJsonObject gradients = at("themeGradients").toObject();
        for (auto it = gradients.begin(); it != gradients.end(); ++it) {
            if (!it.value().isBool()) throw SettingsError("stud: config '" + path + "' has a \"themeGradients\" value that is not true or false");
            result.theme_gradients[it.key().toStdString()] = it.value().toBool();
        }
    }
    read_int("themeGradientDirection", result.theme_gradient_direction, "an integer");
    read_text("themeButtonTexture", result.theme_button_texture);
    read_text("themeIcons", result.theme_icons);
    read_string("themePattern", result.theme_pattern, {"grid", "studs"});
    read_string("themeMotion", result.theme_motion, {"none", "drift", "lights", "twinkle"});
    read_string("themeSnow", result.theme_snow, {"default", "on", "off"});
    read_bool("logoGradientWave", result.logo_gradient_wave);
    read_bool("fastMix", result.fast_mix);
    read_bool("frameGenerationStats", result.frame_generation_stats);
    if (read_int("glow", result.glow, "an integer") && (result.glow < 0 || result.glow > 200)) {
        throw SettingsError("stud: config '" + path + "' has a \"glow\" outside 0 to 200");
    }
    if (read_text("loadingLayout", result.loading_layout) && result.loading_layout != "square" &&
        std::ranges::find(kLoadingLayouts, result.loading_layout) == std::end(kLoadingLayouts)) {
        throw SettingsError("stud: config '" + path + "' has an unknown \"loadingLayout\"");
    }
    if (read_text("loadingPosition", result.loading_position) && result.loading_position != "center" &&
        std::ranges::find(kLoadingPositions, result.loading_position) == std::end(kLoadingPositions)) {
        throw SettingsError("stud: config '" + path + "' has an unknown \"loadingPosition\"");
    }
    if (read_text("welcomeLayout", result.welcome_layout)) {
        // As builds before the designs wrote it.
        if (result.welcome_layout == "large") result.welcome_layout = "large-sidebar";
        // Designs that are gone, as the nearest of their size.
        if (result.welcome_layout == "large-picture") result.welcome_layout = "large-banner";
        if (result.welcome_layout == "medium-picture") result.welcome_layout = "medium-banner";
        if (result.welcome_layout != "compact" && std::ranges::find(kWelcomeLayouts, result.welcome_layout) == std::end(kWelcomeLayouts)) {
            throw SettingsError("stud: config '" + path + "' has an unknown \"welcomeLayout\"");
        }
    }
    read_text("welcomeQuotes", result.welcome_quotes);
    read_text("loadingQuotes", result.loading_quotes);
    read_bool("onlyOwnQuotes", result.only_own_quotes);
    read_string("themeHover", result.theme_hover, {"fade", "sweep", "sink", "outline", "outline-still", "none"});
    read_string("themeTransition", result.theme_transition, {"fade", "slide", "none"});
    read_string("themeScrollbar", result.theme_scrollbar, {"bar", "thin", "track", "accent", "raised", "studs"});
    if (result.theme_scrollbar == "studs") result.theme_scrollbar = "bar";  // gone since
    read_string("themeSlideshowGradient", result.theme_slideshow_gradient,
                {"none", "top", "bottom", "left", "right", "top-left", "top-right", "bottom-left", "bottom-right", "edges"});
    read_string("settingsLayout", result.settings_layout, {"classic", "grouped", "tabs", "tiles", "page", "folds"});
    read_string("themeSwitch", result.theme_switch, {"block", "pill", "thin", "filled", "tick"});
    read_string("themeSlider", result.theme_slider, {"block", "round", "filled", "line", "raised"});
    read_string("themeProgress", result.theme_progress, {"sweep", "stripes", "blocks", "pulse"});
    for (const auto& [key, field] : {std::pair<const char*, std::string*>{"themeTone", &result.theme_tone},
                                     std::pair<const char*, std::string*>{"themeAccent", &result.theme_accent},
                                     std::pair<const char*, std::string*>{"themeTitleBarClose", &result.theme_title_bar_close},
                                     std::pair<const char*, std::string*>{"themeTitleBarMinimise", &result.theme_title_bar_minimise},
                                     std::pair<const char*, std::string*>{"themeTitleBarMaximise", &result.theme_title_bar_maximise}}) {
        if (!has(key)) continue;
        const QString value = at(key).toString();
        if (!value.isEmpty() && !QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$")).match(value).hasMatch()) {
            throw SettingsError("stud: config '" + path + "' has a \"" + key + "\" that is not a #rrggbb colour");
        }
        *field = value.toStdString();
    }
    read_text("studTextureFile", result.stud_texture_file);
    read_string("studAnimation", result.stud_animation,
                {"spin", "side-spin", "inverted-spin", "up-spin", "down-spin", "diagonal-spin", "rubiks-cube", "swing"});
    if (has("studSpeed")) {
        if (!at("studSpeed").isDouble() || at("studSpeed").toDouble() < 0) {
            throw SettingsError("stud: config '" + path + "' has a \"studSpeed\" that is not a number of 0 or more");
        }
        result.stud_speed = at("studSpeed").toDouble();
    }
    if (has("studGradient")) {
        const QJsonArray colours = at("studGradient").toArray();
        result.stud_gradient.clear();
        for (const QJsonValue& colour : colours) {
            if (!QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$")).match(colour.toString()).hasMatch() || colours.size() != 8) {
                throw SettingsError("stud: config '" + path + "' has a \"studGradient\" that is not eight colours");
            }
            result.stud_gradient.push_back(colour.toString().toStdString());
        }
    }
    {
        const QRegularExpression hex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
        if (has("logoText")) {
            if (!hex.match(at("logoText").toString()).hasMatch()) {
                throw SettingsError("stud: config '" + path + "' has a \"logoText\" that is not a #rrggbb colour");
            }
            result.logo_text = at("logoText").toString().toStdString();
        }
        if (has("logoGradient")) {
            result.logo_gradient.clear();
            for (const QJsonValue& colour : at("logoGradient").toArray()) {
                if (!hex.match(colour.toString()).hasMatch()) {
                    throw SettingsError("stud: config '" + path + "' has a \"logoGradient\" that is not #rrggbb colours");
                }
                result.logo_gradient.push_back(colour.toString().toStdString());
            }
        }
    }
    read_string("titleBar", result.title_bar, {"macos", "macos-no-menu", "native"});
    read_string("notifications", result.notifications, {"system", "fullscreen", "always"});
    read_bool("robloxNotifications", result.roblox_notifications);
    // Older builds wrote "auto", which meant Wayland.
    if (at("displayBackend") == QJsonValue(QStringLiteral("auto"))) doc.insert(QStringLiteral("displayBackend"), QStringLiteral("wayland"));
    read_string("displayBackend", result.display_backend, {"wayland", "x11"});

    // Any locale a catalogue may be for; one that isn't installed stays English.
    std::string language;
    if (read_text("language", language)) {
        const bool shaped = !language.empty() &&
                            std::all_of(language.begin(), language.end(), [](char c) {
                                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                       (c >= '0' && c <= '9') || c == '_' || c == '-';
                            });
        if (!shaped) {
            throw SettingsError("stud: config '" + path + "' has an invalid \"language\"");
        }
        result.language = language;
    }
    int fps = 0;
    if (read_int("backgroundFps", fps, "an integer")) {
        // 0 or anything past the range (older builds wrote 241) means no limit.
        result.background_fps = (fps <= 0 || fps > kBackgroundFpsUnlimited) ? kBackgroundFpsNoLimit : fps;
    }
    read_bool("mangohud", result.mangohud);
    read_text("launchWrapper", result.launch_wrapper);
    read_text("screenshotsFolder", result.screenshots_folder);
    read_text("environment", result.environment);
    read_text("launchSound", result.launch_sound);
    read_text("music", result.music);
    if (int volume = 0; read_int("soundVolume", volume, "a percentage")) {
        if (volume < 0 || volume > 100) throw SettingsError("stud: config '" + path + "' has a \"soundVolume\" that is not 0 to 100");
        result.sound_volume = volume;
    }
    if (const QJsonValue keys = doc.value(QStringLiteral("keyMap")); !keys.isUndefined()) {
        if (!keys.isArray()) throw SettingsError("stud: config '" + path + "' has a \"keyMap\" that is not a list");
        for (const QJsonValue& value : keys.toArray()) {
            const QJsonObject key = value.toObject();
            const StudSettings::KeyMapping mapping{key.value(QStringLiteral("from")).toInt(), key.value(QStringLiteral("to")).toInt(),
                                                   key.value(QStringLiteral("fromName")).toString().toStdString(),
                                                   key.value(QStringLiteral("toName")).toString().toStdString()};
            if (mapping.from <= 0 || mapping.to <= 0) throw SettingsError("stud: config '" + path + "' has a \"keyMap\" entry without a from and a to");
            result.key_map.push_back(mapping);
        }
    }
    read_bool("discordRichPresence", result.discord_rich_presence);
    read_bool("discordJoinButton", result.discord_join_button);
    read_bool("gameControllers", result.game_controllers);
    read_bool("serverRegionNotification", result.server_region_notification);
    read_bool("closeOnLeave", result.close_on_leave);
    read_bool("useJsdelivr", result.use_jsdelivr);
    read_bool("recordGameHistory", result.record_game_history);
    read_bool("recordServerHistory", result.record_server_history);
    int days = 0;
    if (read_int("cleanerDays", days, "a non-negative integer")) {
        if (days < 0) {
            throw SettingsError("stud: config '" + path +
                                "' has a \"cleanerDays\" that is not a non-negative integer");
        }
        result.cleaner_days = days;
    }
    read_bool("gamemode", result.gamemode);
    read_bool("systemTray", result.system_tray);
    read_bool("openPlayerDirectly", result.open_player_directly);

    return result;
}

void save_settings(const std::string& path, const StudSettings& settings) {
    const QString file_path = text(path);

    // Keep the file's other keys; a missing or malformed file starts fresh.
    QJsonObject doc;
    QFile existing(file_path);
    if (existing.open(QIODevice::ReadOnly)) {
        doc = QJsonDocument::fromJson(existing.readAll()).object();
        existing.close();
    }

    doc.insert(QStringLiteral("gpu"),
               QJsonObject{{QStringLiteral("deviceIndex"), static_cast<qint64>(settings.gpu.device_index)},
                           {QStringLiteral("deviceName"), text(settings.gpu.device_name)},
                           {QStringLiteral("deviceUuid"), text(settings.gpu.device_uuid)}});
    doc.insert(QStringLiteral("renderer"), text(settings.renderer));
    doc.insert(QStringLiteral("presentation"), text(settings.presentation));
    doc.insert(QStringLiteral("renderResolution"), settings.render_scale);
    doc.insert(QStringLiteral("upscaler"), text(settings.upscaler));
    doc.insert(QStringLiteral("frameGeneration"), text(settings.frame_generation));
    doc.insert(QStringLiteral("frameGenerationTool"), text(settings.frame_generation_tool));
    doc.insert(QStringLiteral("studTexture"), text(settings.stud_texture));
    doc.insert(QStringLiteral("studTextureFile"), text(settings.stud_texture_file));
    {
        QJsonArray gradient;
        for (const std::string& colour : settings.stud_gradient) gradient.append(text(colour));
        if (gradient.isEmpty()) {
            doc.remove(QStringLiteral("studGradient"));
        } else {
            doc.insert(QStringLiteral("studGradient"), gradient);
        }
    }
    if (settings.logo_text.empty()) {
        doc.remove(QStringLiteral("logoText"));
    } else {
        doc.insert(QStringLiteral("logoText"), text(settings.logo_text));
    }
    {
        QJsonArray gradient;
        for (const std::string& colour : settings.logo_gradient) gradient.append(text(colour));
        if (gradient.isEmpty()) {
            doc.remove(QStringLiteral("logoGradient"));
        } else {
            doc.insert(QStringLiteral("logoGradient"), gradient);
        }
    }
    doc.insert(QStringLiteral("studAnimation"), text(settings.stud_animation));
    doc.insert(QStringLiteral("studSpeed"), settings.stud_speed);
    doc.insert(QStringLiteral("studDepth"), settings.stud_depth);
    doc.insert(QStringLiteral("studBlend"), text(settings.stud_blend));
    doc.insert(QStringLiteral("themeMode"), text(settings.theme_mode));
    doc.insert(QStringLiteral("themeTone"), text(settings.theme_tone));
    doc.insert(QStringLiteral("themeAccent"), text(settings.theme_accent));
    doc.remove(QStringLiteral("themeSystemAccent"));
    doc.insert(QStringLiteral("themeToneSource"), text(settings.theme_tone_source));
    doc.insert(QStringLiteral("themeAccentSource"), text(settings.theme_accent_source));
    doc.insert(QStringLiteral("themeBackground"), text(settings.theme_background));
    doc.insert(QStringLiteral("themeBackgroundFit"), text(settings.theme_background_fit));
    doc.insert(QStringLiteral("themeRadius"), settings.theme_radius);
    doc.insert(QStringLiteral("themeTransparency"), settings.theme_transparency);
    doc.insert(QStringLiteral("themeBlur"), settings.theme_blur);
    doc.insert(QStringLiteral("themeElementOpacity"), settings.theme_element_opacity);
    doc.insert(QStringLiteral("loadingLayout"), text(settings.loading_layout));
    doc.insert(QStringLiteral("loadingPosition"), text(settings.loading_position));
    doc.insert(QStringLiteral("welcomeLayout"), text(settings.welcome_layout));
    doc.insert(QStringLiteral("settingsLayout"), text(settings.settings_layout));
    doc.insert(QStringLiteral("welcomeQuotes"), text(settings.welcome_quotes));
    doc.insert(QStringLiteral("loadingQuotes"), text(settings.loading_quotes));
    doc.insert(QStringLiteral("onlyOwnQuotes"), settings.only_own_quotes);
    doc.insert(QStringLiteral("themeHover"), text(settings.theme_hover));
    doc.insert(QStringLiteral("themeTransition"), text(settings.theme_transition));
    doc.insert(QStringLiteral("themeProgress"), text(settings.theme_progress));
    doc.insert(QStringLiteral("themeScrollbar"), text(settings.theme_scrollbar));
    doc.insert(QStringLiteral("themeSwitch"), text(settings.theme_switch));
    doc.insert(QStringLiteral("themeSlider"), text(settings.theme_slider));
    doc.insert(QStringLiteral("studRadius"), settings.stud_radius);
    doc.insert(QStringLiteral("themeGrid"), settings.theme_grid);
    QJsonObject colours;
    for (const auto& [element, paint] : settings.theme_colours) colours.insert(text(element), text(paint));
    doc.insert(QStringLiteral("themeColours"), colours);
    QJsonObject gradients;
    for (const auto& [element, on] : settings.theme_gradients) gradients.insert(text(element), on);
    doc.insert(QStringLiteral("themeGradients"), gradients);
    doc.insert(QStringLiteral("themeGradientDirection"), settings.theme_gradient_direction);
    doc.insert(QStringLiteral("themeButtonTexture"), text(settings.theme_button_texture));
    doc.insert(QStringLiteral("themeIcons"), text(settings.theme_icons));
    doc.insert(QStringLiteral("themePattern"), text(settings.theme_pattern));
    doc.insert(QStringLiteral("themeMotion"), text(settings.theme_motion));
    doc.insert(QStringLiteral("themeWindowRadius"), settings.theme_window_radius);
    doc.insert(QStringLiteral("themeOverlay"), settings.theme_overlay);
    doc.insert(QStringLiteral("themeSnow"), text(settings.theme_snow));
    doc.insert(QStringLiteral("themeShadowBlur"), settings.theme_shadow_blur);
    doc.insert(QStringLiteral("themeWindowShadowRadius"), settings.theme_window_shadow_radius);
    doc.insert(QStringLiteral("themeBackgroundBlur"), settings.theme_background_blur);
    doc.insert(QStringLiteral("themeSlideshowBlur"), settings.theme_slideshow_blur);
    doc.insert(QStringLiteral("themeSlideshowGradient"), text(settings.theme_slideshow_gradient));
    doc.insert(QStringLiteral("themeSlideshowGradientOpacity"), settings.theme_slideshow_gradient_opacity);
    QJsonArray layers;
    for (const auto& layer : settings.theme_parallax) {
        layers.append(QJsonObject{{QStringLiteral("picture"), text(layer.picture)}, {QStringLiteral("speed"), layer.speed}});
    }
    doc.insert(QStringLiteral("themeParallaxLayers"), layers);
    doc.insert(QStringLiteral("themeParallaxSpeed"), settings.theme_parallax_speed);
    doc.insert(QStringLiteral("themeOverlayTexture"), text(settings.theme_overlay_texture));
    doc.insert(QStringLiteral("themeOverlayTextureOpacity"), settings.theme_overlay_texture_opacity);
    doc.insert(QStringLiteral("themeBorder"), text(settings.theme_border));
    doc.insert(QStringLiteral("installedTheme"), text(settings.installed_theme));
    doc.insert(QStringLiteral("updateThemes"), settings.update_themes);
    doc.insert(QStringLiteral("themeShadowOpacity"), settings.theme_shadow_opacity);
    doc.insert(QStringLiteral("themeOutlines"), settings.theme_outlines);
    doc.insert(QStringLiteral("themeTitleBar"), text(settings.theme_title_bar));
    doc.insert(QStringLiteral("themeFont"), text(settings.theme_font));
    doc.insert(QStringLiteral("themeMonoFont"), text(settings.theme_mono_font));
    doc.insert(QStringLiteral("themeTitleBarClose"), text(settings.theme_title_bar_close));
    doc.insert(QStringLiteral("themeTitleBarMinimise"), text(settings.theme_title_bar_minimise));
    doc.insert(QStringLiteral("themeTitleBarMaximise"), text(settings.theme_title_bar_maximise));
    doc.insert(QStringLiteral("themeTitleBarOpacity"), settings.theme_title_bar_opacity);
    doc.insert(QStringLiteral("legacyUi"), settings.legacy_ui);
    doc.insert(QStringLiteral("logoGradientWave"), settings.logo_gradient_wave);
    doc.insert(QStringLiteral("fastMix"), settings.fast_mix);
    doc.insert(QStringLiteral("frameGenerationStats"), settings.frame_generation_stats);
    doc.insert(QStringLiteral("glow"), settings.glow);
    doc.insert(QStringLiteral("titleBar"), text(settings.title_bar));
    doc.insert(QStringLiteral("notifications"), text(settings.notifications));
    doc.insert(QStringLiteral("robloxNotifications"), settings.roblox_notifications);
    doc.insert(QStringLiteral("displayBackend"), text(settings.display_backend));
    doc.insert(QStringLiteral("language"), text(settings.language));
    doc.insert(QStringLiteral("backgroundFps"), settings.background_fps);
    doc.insert(QStringLiteral("mangohud"), settings.mangohud);
    doc.insert(QStringLiteral("launchWrapper"), text(settings.launch_wrapper));
    doc.insert(QStringLiteral("screenshotsFolder"), text(settings.screenshots_folder));
    doc.insert(QStringLiteral("environment"), text(settings.environment));
    doc.insert(QStringLiteral("launchSound"), text(settings.launch_sound));
    doc.insert(QStringLiteral("music"), text(settings.music));
    doc.insert(QStringLiteral("soundVolume"), settings.sound_volume);
    QJsonArray keys;
    for (const auto& key : settings.key_map) {
        keys.append(QJsonObject{{QStringLiteral("from"), key.from},
                                {QStringLiteral("to"), key.to},
                                {QStringLiteral("fromName"), text(key.from_name)},
                                {QStringLiteral("toName"), text(key.to_name)}});
    }
    doc.insert(QStringLiteral("keyMap"), keys);
    doc.insert(QStringLiteral("discordRichPresence"), settings.discord_rich_presence);
    doc.insert(QStringLiteral("discordJoinButton"), settings.discord_join_button);
    doc.insert(QStringLiteral("gameControllers"), settings.game_controllers);
    doc.insert(QStringLiteral("serverRegionNotification"), settings.server_region_notification);
    doc.insert(QStringLiteral("closeOnLeave"), settings.close_on_leave);
    doc.insert(QStringLiteral("useJsdelivr"), settings.use_jsdelivr);
    doc.insert(QStringLiteral("recordGameHistory"), settings.record_game_history);
    doc.insert(QStringLiteral("recordServerHistory"), settings.record_server_history);
    doc.insert(QStringLiteral("cleanerDays"), settings.cleaner_days);
    doc.insert(QStringLiteral("gamemode"), settings.gamemode);
    doc.insert(QStringLiteral("systemTray"), settings.system_tray);
    doc.insert(QStringLiteral("openPlayerDirectly"), settings.open_player_directly);
    // Settings Stud no longer has (1.x's engine and some 2.0 ones), so the file only lists live ones.
    for (const char* gone :
         {"vsync", "hidpi", "followDpi", "renderScale", "upscaling", "upscaleOutputPercent",
          "upscaleQualityPercent", "upscaleTargetPercent", "upscalerChoice",
          "textOverlayFontRatio", "smoothZoom", "windowsMaterials", "webLogin", "hqTextures",
          "textureCache", "textureCacheMB", "graphicsMode",
          "devRenderBackend", "apkPath", "apkName", "uiScale", "needsBionicFallback",
          "menuBar", "frameCap", "presentationMode", "controlEditKeys", "launcherStyle"}) {
        doc.remove(key_of(gone));
    }

    QDir().mkpath(QFileInfo(file_path).absolutePath());

    // Written beside and renamed over, so a crash or full disk can't leave it half-written.
    QSaveFile out(file_path);
    if (!out.open(QIODevice::WriteOnly)) {
        throw SettingsError("stud: failed to open '" + path + "' for writing");
    }
    out.write(QJsonDocument(doc).toJson(QJsonDocument::Indented));
    if (!out.commit()) {
        throw SettingsError("stud: failed to write '" + path + "'");
    }
}

std::string default_config_path() { return stud::paths::config_dir() + "/config.json"; }

std::string default_flag_overrides_path() { return stud::paths::config_dir() + "/flags.json"; }

std::string default_studio_flags_path() { return stud::paths::config_dir() + "/studio-flags.json"; }

}  // namespace stud::config

namespace stud::config {

namespace {

constexpr char kExportMark[] = "studSettingsExport";

// The JSON object in `path`, or none when there is no file.
std::optional<QJsonObject> object_in(const std::string& path) {
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) return std::nullopt;
    const QByteArray text = file.readAll();
    if (text.trimmed().isEmpty()) return QJsonObject();
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(text, &error);
    if (!doc.isObject()) throw SettingsError("stud: " + path + " is not a JSON object");
    return doc.object();
}

void write_object(const std::string& path, const QJsonObject& object) {
    QDir().mkpath(QFileInfo(QString::fromStdString(path)).absolutePath());
    QSaveFile file(QString::fromStdString(path));
    const QByteArray text = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
        throw SettingsError("stud: could not write " + path);
    }
}

}  // namespace

namespace {

bool is_look_key(const QString& key) {
    static const QStringList others = {"studTexture", "studTextureFile", "studGradient", "studAnimation", "studSpeed",
                                       "studDepth",   "studBlend",       "studRadius",   "glow",          "loadingLayout", "loadingPosition", "welcomeLayout", "settingsLayout"};
    return key.startsWith(QLatin1String("theme")) || key.startsWith(QLatin1String("logo")) || others.contains(key);
}

QJsonObject look_part(const QJsonObject& config) {
    QJsonObject look;
    for (auto it = config.begin(); it != config.end(); ++it) {
        if (is_look_key(it.key())) look.insert(it.key(), it.value());
    }
    return look;
}

QJsonObject parsed_look(const std::string& look) {
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(look));
    if (!doc.isObject()) throw SettingsError("stud: the look is not a JSON object");
    return look_part(doc.object());
}

// Every key of `look`, those it leaves out at their defaults, as Stud itself writes them.
QJsonObject complete_look(const QJsonObject& look) {
    QTemporaryDir dir;
    const std::string file = dir.filePath(QStringLiteral("look.json")).toStdString();
    write_object(file, look);
    save_settings(file, load_settings(file));
    return look_part(*object_in(file));
}

}

std::string look_in(const std::string& config_path) {
    return QJsonDocument(look_part(object_in(config_path).value_or(QJsonObject()))).toJson(QJsonDocument::Compact).toStdString();
}

std::string checked_look(const std::string& look) {
    const QJsonObject own = parsed_look(look);
    complete_look(own);
    return QJsonDocument(own).toJson(QJsonDocument::Compact).toStdString();
}

StudSettings settings_of_look(const std::string& look) {
    QTemporaryDir dir;
    const std::string file = dir.filePath(QStringLiteral("look.json")).toStdString();
    write_object(file, parsed_look(look));
    return load_settings(file);
}

bool wears_look(const std::string& config_path, const std::string& look) {
    return complete_look(look_part(object_in(config_path).value_or(QJsonObject()))) == complete_look(parsed_look(look));
}

void wear_look(const std::string& config_path, const std::string& look, const std::string& id) {
    const QJsonObject all = complete_look(parsed_look(look));
    QJsonObject config = object_in(config_path).value_or(QJsonObject());
    // An unset colour has no key at all, and the last look's would stay.
    for (const QString& key : config.keys()) {
        if (is_look_key(key)) config.remove(key);
    }
    for (auto it = all.begin(); it != all.end(); ++it) config.insert(it.key(), it.value());
    config.insert(QStringLiteral("installedTheme"), text(id));
    config.insert(QStringLiteral("legacyUi"), id == kLegacyTheme);
    write_object(config_path, config);
}

std::string export_settings(const std::string& config_path, const std::string& flags_path,
                            const std::string& studio_flags_path) {
    QJsonObject out;
    out.insert(QLatin1String(kExportMark), 1);
    if (const auto config = object_in(config_path)) out.insert(QStringLiteral("settings"), *config);
    if (const auto flags = object_in(flags_path)) out.insert(QStringLiteral("flags"), *flags);
    if (const auto studio = object_in(studio_flags_path)) out.insert(QStringLiteral("studioFlags"), *studio);
    return QJsonDocument(out).toJson(QJsonDocument::Indented).toStdString();
}

namespace {
const QString kLaunchKeys[] = {QStringLiteral("launchWrapper"), QStringLiteral("environment")};

// An export's own document, checked for the mark and the shape of its parts.
QJsonObject export_document(const std::string& text) {
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(text));
    if (!doc.isObject() || doc.object().value(QLatin1String(kExportMark)).toInt() != 1) {
        throw SettingsError("stud: this is not a Stud settings export");
    }
    const QJsonObject all = doc.object();
    for (const char* key : {"settings", "flags", "studioFlags"}) {
        if (all.contains(QLatin1String(key)) && !all.value(QLatin1String(key)).isObject()) {
            throw SettingsError(std::string("stud: the export's \"") + key + "\" is not a JSON object");
        }
    }
    return all;
}
}  // namespace

LaunchSettings launch_settings_in(const std::string& text) {
    const QJsonObject settings = export_document(text).value(QStringLiteral("settings")).toObject();
    return {settings.value(QStringLiteral("launchWrapper")).toString().toStdString(),
            settings.value(QStringLiteral("environment")).toString().toStdString()};
}

void import_settings(const std::string& text, const std::string& config_path, const std::string& flags_path,
                     const std::string& studio_flags_path, bool take_launch) {
    const QJsonObject all = export_document(text);
    std::vector<std::pair<std::string, QJsonObject>> writes;
    if (all.contains(QStringLiteral("settings"))) {
        QJsonObject settings = all.value(QStringLiteral("settings")).toObject();
        // What runs at launch stays this machine's unless the caller has shown it and been told to take it.
        if (!take_launch) {
            QJsonObject current;
            try {
                current = object_in(config_path).value_or(QJsonObject());
            } catch (const SettingsError&) {
            }
            for (const QString& key : kLaunchKeys) {
                if (current.contains(key)) {
                    settings.insert(key, current.value(key));
                } else {
                    settings.remove(key);
                }
            }
        }
        // Loaded once from a scratch copy, so a value Stud would refuse is refused here,
        // before anything is replaced.
        QTemporaryDir scratch;
        if (!scratch.isValid()) throw SettingsError("stud: no scratch folder to check the export in");
        const std::string trial = scratch.filePath(QStringLiteral("config.json")).toStdString();
        write_object(trial, settings);
        load_settings(trial);
        writes.emplace_back(config_path, settings);
    }
    if (all.contains(QStringLiteral("flags"))) writes.emplace_back(flags_path, all.value(QStringLiteral("flags")).toObject());
    if (all.contains(QStringLiteral("studioFlags"))) {
        writes.emplace_back(studio_flags_path, all.value(QStringLiteral("studioFlags")).toObject());
    }
    // All of them or none: a write that fails puts back what the earlier ones replaced.
    std::vector<std::pair<std::string, std::optional<QByteArray>>> replaced;
    try {
        for (const auto& [path, object] : writes) {
            QFile before(QString::fromStdString(path));
            replaced.emplace_back(path, before.open(QIODevice::ReadOnly) ? std::optional(before.readAll()) : std::nullopt);
            write_object(path, object);
        }
    } catch (const SettingsError&) {
        for (const auto& [path, bytes] : replaced) {
            const QString name = QString::fromStdString(path);
            if (!bytes) {
                QFile::remove(name);
                continue;
            }
            QSaveFile back(name);
            if (back.open(QIODevice::WriteOnly) && back.write(*bytes) == bytes->size()) back.commit();
        }
        throw;
    }
}

}  // namespace stud::config
