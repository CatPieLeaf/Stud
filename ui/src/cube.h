#pragma once

#include <QColor>
#include <QPainter>
#include <QRectF>
#include <QString>

#include <array>

#include "stud/settings.h"

// The spinning stud cube (geometry and colours from c2d7fa's opengl-cube, CC0-1.0),
// drawn with QPainter into `area`. At speed 1 a spin is one turn every four seconds.

// How the cube looks and moves; Settings > Themes chooses it.
struct CubeLook {
    QString texture = QStringLiteral("default");  // default, theme, custom or random
    QString file;                                 // custom: the image's full path
    std::array<QColor, 8> corners{};              // an invalid colour is the stud's own
    QString animation = QStringLiteral("spin");
    double speed = 1.0;
    double radius = 0;  // how round it is: 0 the cube, 1 a ball
    bool depth = true;  // the close camera's perspective; off, it is nearly flat
    bool gradient = true;  // or one colour: the first corner's, or the accent
    QString blend = QStringLiteral("overlay");  // how a picture meets the gradient
};

// The look `settings` chooses.
CubeLook cube_look(const stud::config::StudSettings& settings);

// Changes the look everywhere the cube is drawn, from its next frame.
void set_cube_look(const CubeLook& look);

// The stud's own corner colours.
std::array<QColor, 8> default_cube_colours();

// The folder textures live in: ~/.config/stud/stud-textures.
QString stud_textures_dir();

// `seconds` is the time since this view started; the Rubik's cube uses one clock for every view.
void draw_cube(QPainter& painter, const QRectF& area, double seconds);

// Call after a client download: the cube reloads Roblox's stud texture on its next frame.
void cube_client_changed();
