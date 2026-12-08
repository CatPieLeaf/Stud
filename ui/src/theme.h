#pragma once

#include <QColor>
#include <QFont>

#include "stud/settings.h"

// Stud's own look, in place of Qt's or the desktop's: Manga, from Komi Store
// (github.com/komi-store/komi-store, Apache-2.0), the base every Stud theme builds on.
// Paper-coloured pages on faint grid paper, ink-black square borders, hard offset shadows
// with no blur, Anton for headings. The values are Komi's own (personality/manga/*.kt).
namespace stud::ui::theme {

// The colours of one paper, plus the chosen accent.
struct Colours {
    QColor page, panel, well, ink, muted, shadow, error;
    QColor accent, on_accent;  // the accent and text on it; Mono is the ink itself
    double grid_opacity = 0;
};

// The colours `settings` chooses: its paper ("system" follows the desktop's light or dark) and accent.
Colours colours(const stud::config::StudSettings& settings);

// Applies the look to the whole application. Call once QApplication exists, and after Settings saves.
void apply(const stud::config::StudSettings& settings);

// Manga's display face for headings (Anton, bundled), at `pixel_size`.
QFont display_font(int pixel_size);

}
