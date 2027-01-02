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

// `xml` with its FramerateCap back at Roblox's default where it is 9999, which earlier
// versions of Stud wrote to lift it: Roblox's menu has no such entry and shows none.
QString without_lifted_cap(const QString& xml);

// Apply it to every settings file.
void drop_lifted_cap();

// `xml` with Roblox's default cap, which stops at 240, lifted. One chosen in its menu stays.
QString with_lifted_cap(const QString& xml);

// Apply it to the Player's file, which Roblox reads as it starts.
void lift_default_cap();

// A FramerateCap as Settings shows it, 0 for Roblox's default, lifted or not; and back.
int cap_shown(const QString& stored);
QString cap_stored(int shown);

// Whether the user chose, in Roblox, a cap above every screen's rate.
bool cap_above_screens(const QString& xml, const QList<int>& screen_rates);

}  // namespace stud::ui::roblox_settings
