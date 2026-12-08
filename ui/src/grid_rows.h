#pragma once

class QVBoxLayout;

// Quadra's preference pages (grid.css: preferencesgroup, list.boxed-list, row .title/.subtitle),
// built out of the plain widgets a Settings page is written with.
//
// grid_page() rewrites a finished page in place:
//  - a QCheckBox becomes a row: its text the title, its tooltip the subtitle, a switch at the end;
//  - a QLabel followed by its control (a combo box, a field, a spin box), or a row of them,
//    becomes a row with the control at the end;
//  - consecutive rows share one card, a square panel with a hard shadow (Komi Store's Manga);
//  - a QGroupBox becomes a card of its own, with its title above it as a section heading.
// Anything else (buttons, notes, custom widgets) stays as it is, between the cards. Widgets are
// moved, never recreated, so every connection, pointer and setVisible() keeps working: a row
// shows and hides with its control.
namespace stud::ui {

void grid_page(QVBoxLayout* page);

}
