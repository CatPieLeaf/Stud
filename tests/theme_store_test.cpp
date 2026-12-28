#include "check.h"

#include "stud/settings.h"
#include "theme_store.h"

#include <QJsonArray>
#include <QCoreApplication>
#include <QTemporaryDir>

namespace themes = stud::ui::themes;

namespace {

bool refused(const char* json) {
    try {
        themes::parse(json);
        return false;
    } catch (const stud::config::SettingsError&) {
        return true;
    }
}

}

int main(int argc, char** argv) {
    QTemporaryDir home;
    check(home.isValid(), "a home of its own");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
    QCoreApplication app(argc, argv);

    for (const char* good : {"https://raw.githubusercontent.com/a/b/main/t.json", "https://github.com/a/b/raw/main/t.png",
                             "https://i.imgur.com/x.png", "https://cdn.jsdelivr.net/gh/a/b@main/t.json"}) {
        check(themes::allowed(QUrl(QString::fromLatin1(good)), themes::Link::Picture), good);
    }
    for (const char* bad : {"http://i.imgur.com/x.png", "https://imgur.com.evil.net/x.png", "https://evilgithubusercontent.com/x",
                            "https://github.com@evil.net/x", "https://i.imgur.com:8443/x", "file:///etc/passwd", "/etc/passwd", ""}) {
        check(!themes::allowed(QUrl(QString::fromLatin1(bad)), themes::Link::Picture), bad);
    }
    check(!themes::allowed(QUrl(QStringLiteral("https://i.imgur.com/t.json")), themes::Link::Theme), "a theme itself is not on Imgur");
    check(refused(R"({"name": "a", "look": {"themeRadius": 1}, "updateUrl": "https://i.imgur.com/t.json"})"), "nor are its updates");

    check(refused("nonsense") && refused("{}") && refused(R"({"name": "a"})"), "what isn't a theme is refused");
    check(refused(R"({"name": "a", "look": {"themeBackground": "/etc/passwd"}})"), "a file here is refused as a picture");
    check(refused(R"({"name": "a", "look": {"themeRadius": 1}, "icons": {"../x": "https://i.imgur.com/x.png"}})"),
          "an icon can't leave its folder");
    check(refused(R"({"name": "a", "look": {"themeParallaxLayers": [{"picture": "/etc/passwd", "speed": 5}]}})"), "nor as a parallax layer");
    check(refused(R"({"name": "a", "look": {"themeParallaxLayers": [{"picture": "https://i.imgur.com/x.png"}]}})"), "a layer has a speed");
    check(themes::parse(R"({"name": "a", "look": {"themeParallaxLayers": [{"picture": "", "speed": 5}, {"picture": "https://i.imgur.com/x.png", "speed": -9}]}})")
                  .look.value(QStringLiteral("themeParallaxLayers")).toArray().size() == 1, "a layer without its picture is left out");
    check(refused(R"({"name": "a", "look": {"themeGradients": {"page": "yes"}}})"), "a gradient is on or off");
    check(refused(R"({"name": "a", "look": {"themeRadius": "round"}})"), "a value Stud would refuse is refused");
    check(refused(R"({"name": "a", "look": {"themeRadius": 1}, "updateUrl": "https://example.com/t.json"})"),
          "updates come only from the allowed hosts");
    check(!themes::parse(R"({"name": "a", "look": {"themeIcons": "/etc", "themeRadius": 1}})").look.contains(QStringLiteral("themeIcons")),
          "a theme can't name a folder here");

    // A look from before there were several custom themes becomes one, with a theme worn over it and taken off again.
    const std::string config = stud::config::default_config_path();
    const auto now = [&config] { return stud::config::load_settings(config); };
    const auto named = [](const QString& name) {
        for (const auto& theme : themes::installed()) {
            if (theme.name == name) return theme.id;
        }
        return QString();
    };
    stud::config::StudSettings mine;
    mine.theme_radius = 7;
    mine.launch_wrapper = "gamescope --";
    stud::config::save_settings(config, mine);
    themes::adopt();
    themes::adopt();
    const QString own = named(QStringLiteral("Custom"));
    check(themes::installed().size() == 1 && themes::installed().front().custom && now().installed_theme == own.toStdString() && now().theme_radius == 7,
          "the look there was is a custom theme, once");
    QString id;
    themes::install(R"({"name": "Test", "version": "1", "look": {"themeRadius": 2, "launchWrapper": "evil"}})",
                    [&id](const QString& installed, const QString&) { id = installed; });
    check(!id.isEmpty() && themes::installed().size() == 2, "a theme without pictures installs at once");
    themes::wear(id);
    check(now().theme_radius == 2 && now().installed_theme == id.toStdString(), "the theme is worn");
    check(now().launch_wrapper == "gamescope --", "a theme changes only the look");
    check(themes::settings_of(id).theme_radius == 2 && themes::settings_of(own).theme_radius == 7, "each look can be read without wearing it");
    for (const auto& theme : themes::installed()) {
        check(themes::settings_of(theme).theme_radius == themes::settings_of(theme.id).theme_radius, "a theme already read has the same look");
    }
    QStringList missing;
    const auto again = themes::parse(themes::exported(QStringLiteral("Mine"), QStringLiteral("Me"), missing));
    check(again.look.value(QStringLiteral("themeRadius")).toInt() == 2 && missing.isEmpty(), "an exported look is a theme");

    // A copy can be changed, and keeps its changes while another is worn.
    const QString copy = themes::duplicate(id);
    check(named(QStringLiteral("Test copy")) == copy && themes::settings_of(copy).theme_radius == 2 && now().installed_theme == id.toStdString(),
          "a copy has the look, and isn't worn");
    themes::wear(copy);
    auto changed = now();
    changed.theme_radius = 9;
    stud::config::save_settings(config, changed);
    themes::wear(copy);
    check(now().theme_radius == 9, "wearing the one being worn changes nothing");
    check(themes::settings_of(themes::duplicate(copy)).theme_radius == 9, "a copy of the one being worn is as it is now");
    themes::wear(own);
    check(now().theme_radius == 7 && themes::settings_of(copy).theme_radius == 9 && themes::settings_of(id).theme_radius == 2, "changes stay with their theme");

    changed = now();
    changed.theme_radius = 8;
    stud::config::save_settings(config, changed);
    themes::keep_worn();
    stud::config::save_settings(config, mine);  // as an import does
    check(themes::settings_of(own).theme_radius == 8, "a look the config loses stays with its theme");
    themes::wear(own);

    themes::rename(id, QStringLiteral(" Renamed "));
    themes::install(R"({"name": "Test", "version": "2", "look": {"themeRadius": 3}})", [](const QString&, const QString&) {});
    check(named(QStringLiteral("Renamed")) == id && themes::settings_of(id).theme_radius == 3, "a new version keeps the name given here");
    const QString first = themes::create(), second = themes::create();
    check(themes::settings_of(first).theme_radius == stud::config::StudSettings{}.theme_radius && named(QStringLiteral("Custom 2")) == first &&
              named(QStringLiteral("Custom 3")) == second, "new ones have Stud's own look and names of their own");

    // Legacy is not among the themes, and has a look of its own.
    themes::wear(QString::fromLatin1(stud::config::kLegacyTheme));
    check(now().legacy_ui && now().theme_radius == 8, "legacy starts as things are");
    changed = now();
    changed.welcome_layout = "compact";
    stud::config::save_settings(config, changed);
    const auto count = themes::installed().size();
    themes::wear(own);
    check(!now().legacy_ui && now().welcome_layout != "compact" && themes::installed().size() == count, "a theme ends legacy");
    themes::adopt();
    check(themes::settings_of(QString::fromLatin1(stud::config::kLegacyTheme)).welcome_layout == "compact", "legacy keeps its look");

    // Without the one being worn, another is; without any, a new one.
    themes::remove({own, QStringLiteral("legacy"), QStringLiteral(".."), QString()});
    check(named(QStringLiteral("Custom")).isEmpty() && themes::installed().size() == count - 1 && !now().installed_theme.empty() && !now().legacy_ui,
          "deleting the one being worn wears another");
    QStringList all;
    for (const auto& theme : themes::installed()) all.append(theme.id);
    themes::remove(all);
    check(themes::installed().size() == 1 && now().installed_theme == themes::installed().front().id.toStdString(), "there is always one");

    // From the settings of before: legacy switched on, and a theme worn over the custom look.
    for (const char* id_before : {"", "gone"}) {
        auto old = now();
        old.installed_theme = id_before;
        old.legacy_ui = true;
        stud::config::save_settings(config, old);
        themes::adopt();
        check(now().installed_theme == stud::config::kLegacyTheme && now().legacy_ui, "legacy from before stays on");
        old.legacy_ui = false;
        old.installed_theme = id_before;
        old.theme_radius = 5;
        stud::config::save_settings(config, old);
        themes::adopt();
        check(now().theme_radius == 5 && !now().legacy_ui, "a look without its theme is kept");
    }
    return g_failures;
}
