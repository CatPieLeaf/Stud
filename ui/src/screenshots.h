#pragma once

#include <QString>
#include <QStringList>

// The pictures Roblox takes: all in one folder of the user's own, <Pictures>/Roblox.
namespace stud::ui::screenshots {

QString folder();

// Makes Roblox's own Pictures/Roblox, inside `home` (its home in the prefix), that folder, and
// brings over what it saved elsewhere in its Pictures. Call before Roblox starts.
void prepare(const QString& home, const QString& to = folder());

// The pictures there, newest first.
QStringList all(const QString& in = folder());

}
