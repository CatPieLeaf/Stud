#pragma once

#include <QColor>
#include <QImage>

#include <vector>

#include "stud/settings.h"

// Stud's title, drawn from :/stud-title.svg in the colours chosen in Settings.
struct LogoLook {
    QColor text;                  // invalid: the file's own
    std::vector<QColor> outline;  // empty: the file's own gradient
    bool gradient = true;         // or one colour: the first of the outline's, or the accent
    bool wave = false;            // the outline's colours travel along it
};

LogoLook logo_look(const stud::config::StudSettings& settings);

void set_logo_look(const LogoLook& look);

// Bumped by each set_logo_look, and by each step of the wave while it is on, so a drawn title
// knows to draw itself again.
unsigned logo_generation();

// The file's own colours: the text, then the outline gradient's stops left to right.
LogoLook default_logo_look();

// The title's width over its height.
double logo_aspect();

// The title `width` logical pixels wide, at `ratio` device pixels each, in the current look.
QImage logo_image(int width, qreal ratio);
QImage logo_image(int width, qreal ratio, const LogoLook& look);
