#pragma once

#include <QString>
#include <QStringList>

#include <string>

// The pictures Roblox takes: all in one folder of the user's own.
namespace stud::ui::screenshots {

// `chosen` in Settings, or <Pictures>/Roblox when that is empty or gone.
QString folder(const std::string& chosen);

// Makes Roblox's own Pictures/Roblox, inside `home` (its home in the prefix), that folder, and
// brings over what it saved elsewhere in its Pictures. Call before Roblox starts.
void prepare(const QString& home, const QString& to);

// The pictures there, newest first.
QStringList all(const QString& in);

}
