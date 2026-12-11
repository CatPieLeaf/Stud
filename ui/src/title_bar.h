#pragma once

// Grid's title bar (Quadra's .topbar) on Stud's own windows: Settings, the launcher, dialogs.
// Each ordinary window or dialog is made frameless as it is first shown and gets the bar,
// a one-pixel outline, and edges to resize it by. Roblox's window belongs to Rosemary, a
// separate process, so it never gets one: this only ever reaches stud-ui's own Qt windows.
namespace stud::ui::title_bar {

// Call once, after QApplication exists and before any window is shown.
void install();

// Set to true on a window before it is shown for the outline and shadow without the bar; it then
// moves when dragged anywhere.
inline const char* const kBarlessProperty = "stud-title-bar-none";
// A dialog that can still be minimised, as a window standing on its own can.
inline const char* const kMinimisableProperty = "stud-title-bar-minimise";

}
