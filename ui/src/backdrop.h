#pragma once

#include <QPointF>
#include <QRect>
#include <QString>

#include <vector>

class QPainter;
class QWidget;

// What moves over the background of Stud's windows, under everything in them.
namespace stud::ui::backdrop {

struct Flake {
    QPointF at;
    double radius = 0;
    double opacity = 0;
};

// Where the snow is in `area` at `seconds`: each flake's path depends on nothing else.
std::vector<Flake> flakes(const QRect& area, double seconds);

// A piece of the pattern that lights up: a stretch of a grid line, or one cell.
struct Light {
    QRect at;
    bool backwards = false;  // the bright end of a stretch is its start
    double opacity = 0;
};

// The lights running along the lines of a pattern of `cell` pixels, and its cells lighting up.
std::vector<Light> runners(const QRect& area, int cell, double seconds);
std::vector<Light> twinkles(const QRect& area, int cell, double seconds);

struct Effects {
    bool snow = false;
    QString pattern;  // "drift", "lights", "twinkle" or "none"
    bool round = false;  // the pattern's cells hold studs
    int cell = 32;
    bool turning = false;  // the background is the inside of a cubemap
    std::vector<int> scrolling;  // the speeds of the parallax layers, in pixels a second
    QString border;        // "rainbow", "chase", "pulse" or "none"
    int radius = 0;        // of the windows' corners
};

void set(const Effects& effects);

// How far a drifting pattern has moved.
QPoint drift();
// How far something at `speed` pixels a second has scrolled.
double scrolled(int speed);
// How many times a cubemap has gone round.
double turns();
// The animated edge of a window whose surface is `area`, with its corners' `radius`.
void paint_border(QPainter* p, const QRectF& area, double radius);

// Draws this frame on `window`, whose background covers `area`, and keeps it going while such a
// window is on screen.
void paint(QPainter* p, QWidget* window, const QRect& area);

}
