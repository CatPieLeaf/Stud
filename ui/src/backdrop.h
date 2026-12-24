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
};

void set(const Effects& effects);

// How far a drifting pattern has moved.
QPoint drift();

// Draws this frame on `window`, whose background covers `area`, and keeps it going while such a
// window is on screen.
void paint(QPainter* p, QWidget* window, const QRect& area);

}
