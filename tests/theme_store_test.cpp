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

    // Worn over the user's own look, and taken off again.
    const std::string config = stud::config::default_config_path();
    stud::config::StudSettings mine;
    mine.theme_radius = 7;
    mine.launch_wrapper = "gamescope --";
    stud::config::save_settings(config, mine);
    QString id;
    themes::install(R"({"name": "Test", "version": "1", "look": {"themeRadius": 2, "launchWrapper": "evil"}})",
                    [&id](const QString& installed, const QString&) { id = installed; });
    check(!id.isEmpty() && themes::installed().size() == 1, "a theme without pictures installs at once");
    themes::wear(id);
    const auto worn = stud::config::load_settings(config);
    check(worn.theme_radius == 2 && worn.installed_theme == id.toStdString(), "the theme is worn");
    check(worn.launch_wrapper == "gamescope --", "a theme changes only the look");
    check(themes::settings_of(id).theme_radius == 2 && themes::settings_of({}).theme_radius == 7, "each look can be read without wearing it");
    QStringList missing;
    const auto again = themes::parse(themes::exported(QStringLiteral("Mine"), QStringLiteral("Me"), missing));
    check(again.look.value(QStringLiteral("themeRadius")).toInt() == 2 && missing.isEmpty(), "an exported look is a theme");
    themes::remove(id);
    const auto back = stud::config::load_settings(config);
    check(back.theme_radius == 7 && back.installed_theme.empty() && themes::installed().empty(), "removing it brings the user's own look back");
    return g_failures;
}
