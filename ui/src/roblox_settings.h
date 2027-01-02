#pragma once

#include <QList>
#include <QString>

#include <optional>
#include <utility>

// Roblox's GlobalBasicSettings_<n>.xml in the prefix. Roblox rewrites it on exit,
// so changes made while it runs are lost.
namespace stud::ui::roblox_settings {

// The newest Player file; empty before Roblox writes one.
QString player_file();

// The element's type (bool, float, ...) and text.
std::optional<std::pair<QString, QString>> read(const QString& xml, const QString& name);

// Only replaces an existing element's text.
QString write(const QString& xml, const QString& name, const QString& text);

// Whether a stored FramerateCap is Roblox's default or the number Stud put in its place.
bool cap_is_studs(const QString& stored, const QString& noted);

// Before Roblox's first start: its settings file, named as the client at `executable`
// names it, with nothing but the frame rate cap. One that exists is left alone.
void make_player_file(const QString& executable);

// Roblox's default cap is 60 fps: start it with `rate` instead. A cap the player chose stays.
void fill_default_cap(int rate);

// No limit, whatever cap is there: for the modes without VSync.
void lift_cap();

// The cap in the file is now the player's, whatever number it is.
void keep_chosen_cap();

// The cap in the file is Stud's to replace at the next start, whoever chose it.
void forget_chosen_cap();

// A FramerateCap as Settings shows it, 0 for the default; and back.
int cap_shown(const QString& stored);
QString cap_stored(int shown);

// Whether the user chose, in Roblox, a cap above every screen's rate.
bool cap_above_screens(const QString& xml, const QList<int>& screen_rates);

}  // namespace stud::ui::roblox_settings
