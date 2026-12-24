#pragma once

#include <QString>

#include "stud/settings.h"

#include <functional>
#include <memory>
#include <string>

class QWidget;

namespace stud::ui {

// How long each loading line stays; the stud's random texture changes just as often.
inline constexpr int kQuoteIntervalMs = 2000;

// The startup window: spinning stud, a line, a progress bar and Cancel.

// Rotates the loading lines every two seconds; Cancel closes and calls on_cancel.
void show_loading_lines(std::function<void()> on_cancel);

bool loading_cancelled();

// Replaces the random lines (showing the window if needed) until clear_loading_text().
void show_loading_text(const QString& text);

// 0-100, or -1 for an indeterminate bar.
void set_loading_progress(int percent);

// Back to the random lines if they were showing; otherwise closes.
void clear_loading_text();

void close_loading_screen();

// Goes through a launch in a few seconds, in `design` (loading_layout in settings.h), unless one is on.
void preview_loading_screen(const std::string& design, const std::string& position);
void stop_loading_preview();
// The loading screen as `settings` have it, to make a picture of; it is not for showing.
std::unique_ptr<QWidget> loading_picture(const stud::config::StudSettings& settings);
// Whether loading_position is up to Stud on this desktop.
bool can_place_loading_screen();

}  // namespace stud::ui
