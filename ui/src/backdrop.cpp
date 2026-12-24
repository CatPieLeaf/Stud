#include "backdrop.h"

#include <QApplication>
#include <QConicalGradient>
#include <QCursor>
#include <QElapsedTimer>
#include <QLinearGradient>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegion>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "theme.h"

namespace stud::ui::backdrop {

namespace {

constexpr int kFrameMs = 33;
constexpr double kSway = 14.0;       // how far a flake drifts to either side
constexpr double kTurnSeconds = 120;  // a cubemap once round
constexpr double kBorderSeconds = 4;  // and what runs round a window
constexpr int kBorderWidth = 2;
constexpr double kDriftSpeed = 8.0;  // pixels a second, moved a whole one at a time
// Logical pixels of window for each flake, running light and lit cell.
constexpr int kAreaPerFlake = 6000, kAreaPerRunner = 60000, kAreaPerTwinkle = 25000;
const char kArea[] = "studBackdropArea";

Effects g_effects;
double g_seconds = 0;  // the frame on screen; a partial repaint draws the same one

bool is(const char* pattern) { return g_effects.pattern == QLatin1String(pattern); }
bool bordered() { return !g_effects.border.isEmpty() && g_effects.border != QLatin1String("none"); }
bool moving() {
    return g_effects.snow || g_effects.turning || g_effects.parallax > 0 || bordered() || is("drift") || is("lights") || is("twinkle");
}

QPointF g_lean;  // where the pointer is in its window, -1 to 1 each way, followed smoothly

void follow_pointer() {
    if (g_effects.parallax <= 0) return;
    QPointF to = g_lean;
    if (const QWidget* window = QApplication::activeWindow()) {
        const QPointF at = window->mapFromGlobal(QPointF(QCursor::pos()));
        if (QRectF(window->rect()).contains(at)) {
            to = {at.x() / window->width() * 2 - 1, at.y() / window->height() * 2 - 1};
        }
    }
    g_lean += (to - g_lean) * 0.12;
}

// The frame `width` wide just inside `area`, and round its corners.
QRegion edge(const QRect& area) {
    const int in = kBorderWidth + 1 + int(std::ceil(g_effects.radius * 0.3));
    return QRegion(area) - QRegion(area.adjusted(in, in, -in, -in));
}

size_t count_for(const QRect& area, int each) { return size_t(area.width()) * size_t(area.height()) / size_t(each); }

// The `i`th light's `n`th turn: always the same random numbers.
QRandomGenerator turn(size_t i, qint64 n) { return QRandomGenerator(quint32(i * 7919 + size_t(n) * 104729 + 1)); }

std::vector<Light> lights(const QRect& area, double seconds) {
    std::vector<Light> list = is("lights")    ? runners(area, g_effects.cell, seconds)
                              : is("twinkle") ? twinkles(area, g_effects.cell, seconds)
                                              : std::vector<Light>();
    // Where the pattern is, moved by the parallax.
    for (Light& light : list) light.at.translate(shift());
    return list;
}

QRegion touched(const QRect& area, double seconds) {
    QRegion region;
    if (g_effects.snow) {
        for (const Flake& flake : flakes(area, seconds)) {
            const double r = flake.radius + 1;
            region += QRectF(flake.at.x() - r, flake.at.y() - r, 2 * r, 2 * r).toAlignedRect();
        }
    }
    for (const Light& light : lights(area, seconds)) region += light.at.adjusted(-1, -1, 1, 1);
    return region;
}

void step(QTimer* timer) {
    if (!moving()) return timer->stop();
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();
    const double now = clock.elapsed() / 1000.0;
    const QPoint before = drift() + shift();
    follow_pointer();
    const double last = std::exchange(g_seconds, now);
    const bool moved = g_effects.turning || drift() + shift() != before;
    bool seen = false;
    for (QWidget* window : QApplication::topLevelWidgets()) {
        const QRect area = window->property(kArea).toRect();
        if (area.isEmpty() || !window->isVisible() || window->isMinimized()) continue;
        seen = true;
        // Only where something was or is now: the rest of the window is not painted again.
        QRegion region = moved ? QRegion(area) : touched(area, last) + touched(area, now);
        if (bordered()) region += edge(area);
        if (!region.isEmpty()) window->update(region);
    }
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
    std::vector<Flake> result(count_for(area, kAreaPerFlake));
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

std::vector<Light> runners(const QRect& area, int cell, double seconds) {
    std::vector<Light> result;
    const size_t count = count_for(area, kAreaPerRunner);
    for (size_t i = 0; i < count; ++i) {
        QRandomGenerator own(quint32(i + 1));
        const double takes = 4.0 + 4.0 * own.generateDouble();
        const double turns = seconds / takes + own.generateDouble();
        QRandomGenerator random = turn(i, qint64(turns));
        const bool across = random.bounded(2) == 0, backwards = random.bounded(2) == 0;
        // The pattern starts at the window's corner, not the area's.
        const int first = across ? area.top() : area.left(), room = across ? area.height() : area.width();
        const int line = (first / cell + 1 + random.bounded(std::max(1, room / cell))) * cell;
        const int length = 2 * cell, run = (across ? area.width() : area.height()) + length;
        const double part = turns - std::floor(turns);
        const int at = (across ? area.left() : area.top()) - length + int(run * (backwards ? 1.0 - part : part));
        const QRect rect = (across ? QRect(at, line, length, 1) : QRect(line, at, 1, length)).intersected(area);
        if (!rect.isEmpty()) result.push_back({rect, backwards, 0.8});
    }
    return result;
}

std::vector<Light> twinkles(const QRect& area, int cell, double seconds) {
    std::vector<Light> result;
    const size_t count = count_for(area, kAreaPerTwinkle);
    for (size_t i = 0; i < count; ++i) {
        QRandomGenerator own(quint32(i + 1));
        const double turns = seconds / (3.0 + 3.0 * own.generateDouble()) + own.generateDouble();
        QRandomGenerator random = turn(i, qint64(turns));
        const int column = area.left() / cell + random.bounded(std::max(1, area.width() / cell + 1));
        const int row = area.top() / cell + random.bounded(std::max(1, area.height() / cell + 1));
        const double up = std::sin(M_PI * (turns - std::floor(turns)));
        const QRect rect = QRect(column * cell + 1, row * cell + 1, cell - 1, cell - 1).intersected(area);
        if (!rect.isEmpty()) result.push_back({rect, false, 0.18 * up * up});
    }
    return result;
}

void set(const Effects& effects) {
    g_effects = effects;
    // The theme repaints every window after this; the first of them starts the timer.
}

QPoint drift() {
    if (!is("drift")) return {};
    const int by = int(std::fmod(g_seconds * kDriftSpeed, g_effects.cell));
    return {by, by};
}

QPoint shift() { return (-g_lean * g_effects.parallax).toPoint(); }

double turns() { return g_seconds / kTurnSeconds; }

void paint_border(QPainter* p, const QRectF& area, double radius) {
    if (!bordered() || area.isEmpty()) return;
    const double t = std::fmod(g_seconds / kBorderSeconds, 1.0);
    QColor colour = theme::kAccent;
    QBrush brush(colour);
    if (g_effects.border == QLatin1String("pulse")) {
        colour.setAlphaF(float(0.55 + 0.45 * std::sin(2 * M_PI * t)));
        brush = colour;
    } else {
        QConicalGradient round(area.center(), -360.0 * t);
        if (g_effects.border == QLatin1String("rainbow")) {
            constexpr int kHues = 12;
            for (int i = 0; i <= kHues; ++i) round.setColorAt(double(i) / kHues, QColor::fromHsvF(float(i % kHues) / kHues, 0.65f, 1.0f));
        } else {
            // Two lights across from each other, each with a tail.
            QColor clear = colour;
            clear.setAlpha(0);
            for (const double at : {0.0, 0.5}) {
                round.setColorAt(at, colour);
                round.setColorAt(at + 0.25, clear);
                round.setColorAt(at + 0.499, clear);
            }
            round.setColorAt(1.0, colour);
        }
        brush = round;
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setBrush(Qt::NoBrush);
    // Whole device pixels, so that every side is as wide.
    const double scale = p->deviceTransform().m11();
    const double width = std::max(1, qRound(kBorderWidth * scale)) / scale, half = width / 2;
    p->setPen(QPen(brush, width));
    const double corner = std::max(0.0, radius - half);
    p->drawRoundedRect(area.adjusted(half, half, -half, -half), corner, corner);
    p->restore();
}

void paint(QPainter* p, QWidget* window, const QRect& area) {
    if (!moving() || area.isEmpty()) return;
    if (window->property(kArea).toRect() != area) window->setProperty(kArea, area);
    if (!timer()->isActive()) timer()->start();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    p->setClipRect(area, Qt::IntersectClip);
    QColor colour = theme::kAccent;
    for (const Light& light : lights(area, g_seconds)) {
        colour.setAlphaF(float(light.opacity));
        if (is("twinkle")) {
            p->setBrush(colour);
            if (g_effects.round) {
                p->drawEllipse(theme::stud_in(QRect(light.at.topLeft(), QSize(g_effects.cell, g_effects.cell))));
            } else {
                p->drawRect(light.at);
            }
            continue;
        }
        QLinearGradient trail(light.at.topLeft(), light.at.width() > light.at.height() ? light.at.topRight() : light.at.bottomLeft());
        trail.setColorAt(light.backwards ? 0 : 1, colour);
        colour.setAlphaF(0);
        trail.setColorAt(light.backwards ? 1 : 0, colour);
        p->fillRect(light.at, trail);
    }
    if (g_effects.snow) {
        colour = Qt::white;
        // White shows less on a light page.
        const double least = theme::kWindow.lightnessF() > 0.5 ? 1.0 : 0.0;
        for (const Flake& flake : flakes(area, g_seconds)) {
            colour.setAlphaF(float(std::max(flake.opacity, least)));
            p->setBrush(colour);
            p->drawEllipse(flake.at, flake.radius, flake.radius);
        }
    }
    p->restore();
}

}
