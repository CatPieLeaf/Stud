#pragma once

#include <QPointF>
#include <QRect>

#include <vector>

class QPainter;
class QWidget;

// Snow falling over the background of Stud's windows, under everything in them.
namespace stud::ui::snow {

struct Flake {
    QPointF at;
    double radius = 0;
    double opacity = 0;
};

// Where the flakes are in `area` at `seconds`: each one's path depends on nothing else.
std::vector<Flake> flakes(const QRect& area, double seconds);

void set_on(bool on);

// Draws this frame's flakes on `window`, whose background covers `area`, and keeps them falling
// while a window with snow is on screen.
void paint(QPainter* p, QWidget* window, const QRect& area);

}
