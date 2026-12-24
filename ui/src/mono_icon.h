#pragma once

#include <QIcon>
#include <QStyle>

namespace stud::ui {

// Every button icon: the theme's `<name>-symbolic`, then `name`, then Qt's `fallback`,
// repainted in the palette's button-text colour (greyed when disabled) and re-read
// on each draw, so scheme switches repaint them. Themes' own glyphs have fixed colours.
QIcon mono_icon(const char* name, QStyle::StandardPixmap fallback);

// A folder of the user's icons, "" for none: `name`.svg or .png takes the place of the icon of that
// name everywhere, in its own colours, and `name`-symbolic in the text's.
void set_icon_pack(const QString& folder);
inline constexpr const char* kOwnColours = "stud-own-colours";

// The same for a resource image, for logos no theme has (GitHub, Discord).
QIcon mono_resource_icon(const QString& path);

}  // namespace stud::ui
