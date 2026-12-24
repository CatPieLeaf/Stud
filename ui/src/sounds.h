#pragma once

#include "stud/settings.h"

#include <QString>

// The user's own launch sound and the music of the welcome and loading screens.
namespace stud::ui::sounds {

// Where the chosen files are copied to.
QString folder();

void play_launch(const stud::config::StudSettings& settings);

// Loops until stop_music(), which fades it out. Called again, it follows the settings.
void start_music(const stud::config::StudSettings& settings);
void stop_music();
bool music_plays();

}
