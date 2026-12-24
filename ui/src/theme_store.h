#pragma once

#include "stud/settings.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <vector>

// Shared themes: each is one JSON file, whose pictures and icons are links Stud downloads when it
// installs the theme. docs/themes.md describes the format.
namespace stud::ui::themes {

struct Theme {
    QString id;  // its folder in ~/.local/share/stud/themes
    QString name, author, version;
    QUrl update_url;  // where newer versions of the same file come from; may be empty
    QJsonObject look;   // settings by their names in the config, pictures as links
    QJsonObject icons;  // links by icon name
};

// What a link in a theme is to.
enum class Link { Theme, Picture };

// Only https links to GitHub and jsDelivr, and for pictures Imgur.
bool allowed(const QUrl& url, Link link);

// Reads a theme's JSON. Throws stud::config::SettingsError saying what is wrong with it.
Theme parse(const QByteArray& json);

std::vector<Theme> installed();

using Done = std::function<void(const QString& id, const QString& error)>;

// Downloads what the theme links to and puts it with the installed ones, over an earlier version.
void install(const QByteArray& json, const Done& done);
void install_from(const QUrl& url, const Done& done);

void remove(const QString& id);

// The settings with an installed theme's look, or for "" the custom one. Throws stud::config::SettingsError.
stud::config::StudSettings settings_of(const QString& id);

// Changes the config to the theme's look, or for "" back to the user's own, which is kept while a
// theme is worn. Throws stud::config::SettingsError.
void wear(const QString& id);

// Installs newer versions of the installed themes. The one being worn is put on again, unless the
// user has changed something about it since. `done` gets the names of the updated ones.
void update_installed(const std::function<void(const QStringList& updated)>& done);

// The config's look as a theme to share. A picture that is a file here has no link yet: its place
// is left empty and its name added to `missing`.
QByteArray exported(const QString& name, const QString& author, QStringList& missing);

}
