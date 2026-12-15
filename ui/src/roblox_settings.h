#pragma once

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

// Roblox's menu stops at 240, so a mode Stud runs uncapped gets the value
// the client reads as uncapped, in every settings file that has the entry.
void lift_frame_cap();

}  // namespace stud::ui::roblox_settings
