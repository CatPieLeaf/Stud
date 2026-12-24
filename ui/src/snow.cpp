#include "snow.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegion>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <cmath>

#include "theme.h"

namespace stud::ui::snow {

namespace {

constexpr int kFrameMs = 33;
constexpr int kAreaPerFlake = 6000;  // logical pixels of window for each flake
constexpr double kSway = 14.0;       // how far a flake drifts to either side
const char kArea[] = "studSnowArea";

bool g_on = false;
double g_seconds = 0;  // the frame on screen; a partial repaint draws the same one

QRegion around(const std::vector<Flake>& flakes) {
    QRegion region;
    for (const Flake& flake : flakes) {
        const double r = flake.radius + 1;
        region += QRectF(flake.at.x() - r, flake.at.y() - r, 2 * r, 2 * r).toAlignedRect();
    }
    return region;
}

void step(QTimer* timer) {
    if (!g_on) return timer->stop();
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();
    const double now = clock.elapsed() / 1000.0;
    bool seen = false;
    for (QWidget* window : QApplication::topLevelWidgets()) {
        const QRect area = window->property(kArea).toRect();
        if (area.isEmpty() || !window->isVisible() || window->isMinimized()) continue;
        seen = true;
        // Only where a flake was or is now: the rest of the window is not painted again.
        window->update(around(flakes(area, g_seconds)) + around(flakes(area, now)));
    }
    g_seconds = now;
    // Nothing to do until a window paints again.
    if (!seen) timer->stop();
}

QTimer* timer() {
    static QTimer* const timer = [] {
        auto* t = new QTimer(qApp);
        t->setInterval(kFrameMs);
        QObject::connect(t, &QTimer::timeout, t, [t] { step(t); });
        return t;
    }();
    return timer;
}

}

std::vector<Flake> flakes(const QRect& area, double seconds) {
    std::vector<Flake> result(size_t(area.width()) * size_t(area.height()) / kAreaPerFlake);
    for (size_t i = 0; i < result.size(); ++i) {
        QRandomGenerator random(quint32(i + 1));
        const double column = random.generateDouble(), start = random.generateDouble();
        const double near = random.generateDouble(), phase = random.generateDouble() * 2 * M_PI;
        Flake& flake = result[i];
        // The nearer, the larger, faster and brighter.
        flake.radius = 1.0 + 2.0 * near;
        flake.opacity = 0.3 + 0.5 * near;
        const double speed = 18.0 + 36.0 * near;
        // One fall runs from just above the area to just below it.
        const double fall = area.height() + 2 * flake.radius;
        flake.at = {area.x() + column * area.width() + kSway * std::sin(seconds * (0.4 + 0.5 * near) + phase),
                    area.y() - flake.radius + std::fmod(start * fall + seconds * speed, fall)};
    }
    return result;
}

void set_on(bool on) {
    if (g_on == on) return;
    g_on = on;
    for (QWidget* window : QApplication::topLevelWidgets()) window->update();
}

void paint(QPainter* p, QWidget* window, const QRect& area) {
    if (!g_on || area.isEmpty()) return;
    if (window->property(kArea).toRect() != area) window->setProperty(kArea, area);
    if (!timer()->isActive()) timer()->start();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    p->setClipRect(area, Qt::IntersectClip);
    QColor colour(Qt::white);
    // White shows less on a light page.
    const double least = theme::kWindow.lightnessF() > 0.5 ? 1.0 : 0.0;
    for (const Flake& flake : flakes(area, g_seconds)) {
        colour.setAlphaF(float(std::max(flake.opacity, least)));
        p->setBrush(colour);
        p->drawEllipse(flake.at, flake.radius, flake.radius);
    }
    p->restore();
}

}
