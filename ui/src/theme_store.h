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
    bool custom = false;  // made here: its pictures are files, and it can be edited
};

// What a link in a theme is to.
enum class Link { Theme, Picture };

// Only https links to GitHub and jsDelivr, and for pictures Imgur.
bool allowed(const QUrl& url, Link link);

// Reads a theme's JSON. Throws stud::config::SettingsError saying what is wrong with it.
Theme parse(const QByteArray& json);

// The installed ones and the custom ones, by the names they were given here.
std::vector<Theme> installed();

// Makes sure the look in the config is a theme's: one from before there were several custom ones
// becomes a custom theme.
void adopt();

// A new custom theme with Stud's own look, or with that of theme `id`. Returns its id.
QString create();
QString duplicate(const QString& id);
void rename(const QString& id, const QString& name);

using Done = std::function<void(const QString& id, const QString& error)>;

// Downloads what the theme links to and puts it with the installed ones, over an earlier version.
void install(const QByteArray& json, const Done& done);
void install_from(const QUrl& url, const Done& done);

// Without the one being worn, the first left is worn, or a new one.
void remove(const QStringList& ids);

// The settings with a theme's look, kLegacyTheme's too. Throws stud::config::SettingsError.
stud::config::StudSettings settings_of(const QString& id);
stud::config::StudSettings settings_of(const Theme& theme);

// Changes the config to the theme's look. The look of a custom theme being worn is the config's, and
// kept in the theme as another is put on. Throws stud::config::SettingsError.
void wear(const QString& id);

// The worn theme's newest look, which the config has, into its own file, before another one's
// replaces it there. Only a custom theme has a look of its own.
void keep_worn();

// Installs newer versions of the installed themes. The one being worn is put on again, unless
// something about it was changed since. `done` gets the names of the updated ones.
void update_installed(const std::function<void(const QStringList& updated)>& done);

// The config's look as a theme to share. A picture that is a file here has no link yet: its place
// is left empty and its name added to `missing`.
QByteArray exported(const QString& name, const QString& author, QStringList& missing);

}
