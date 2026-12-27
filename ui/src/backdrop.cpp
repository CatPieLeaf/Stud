#include "backdrop.h"

#include <QApplication>
#include <QConicalGradient>
#include <QElapsedTimer>
#include <QLinearGradient>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegion>
#include <QScreen>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "theme.h"

namespace stud::ui::backdrop {

namespace {

constexpr double kSway = 14.0;       // how far a flake drifts to either side
constexpr double kTurnSeconds = 120;  // a cubemap once round
constexpr double kBorderSeconds = 4;  // and what runs round a window
constexpr int kBorderWidth = 2;
constexpr double kDriftSpeed = 8.0;  // pixels a second
// Logical pixels of window for each flake, running light and lit cell.
constexpr int kAreaPerFlake = 6000, kAreaPerRunner = 60000, kAreaPerTwinkle = 25000;
const char kArea[] = "studBackdropArea";
const char kSolid[] = "studBackdropSolid";

Effects g_effects;
double g_seconds = 0;  // the frame on screen; a partial repaint draws the same one
double g_scroll_seconds = 0;  // and how long the parallax layers have scrolled
int g_scroll_percent = 100;

bool is(const char* pattern) { return g_effects.pattern == QLatin1String(pattern); }
bool bordered() { return !g_effects.border.isEmpty() && g_effects.border != QLatin1String("none"); }
bool scrolling() { return g_scroll_percent > 0 && std::ranges::any_of(g_effects.scrolling, [](int speed) { return speed != 0; }); }
bool moving() {
    return g_effects.snow || g_effects.turning || scrolling() || (bordered() && !glowing()) || is("drift") || is("lights") || is("twinkle");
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
    return is("lights")    ? runners(area, g_effects.cell, seconds)
                              : is("twinkle") ? twinkles(area, g_effects.cell, seconds)
                                              : std::vector<Light>();
}

QRegion touched(const QRect& area, double seconds) {
    QRegion region;
    if (g_effects.snow) {
        for (const Flake& flake : flakes(area, seconds)) {
            const double r = flake.radius + 1;
            region += QRectF(flake.at.x() - r, flake.at.y() - r, 2 * r, 2 * r).toAlignedRect();
        }
    }
    for (const Light& light : lights(area, seconds)) region += light.at.adjusted(-1, -1, 1, 1).toAlignedRect();
    return region;
}

// What of `window` nothing solid covers.
QRegion open_part(QWidget* window, const QRect& area) {
    QRegion open(area);
    for (QWidget* widget : window->findChildren<QWidget*>()) {
        const QRect face = widget->property(kSolid).toRect();
        if (!face.isEmpty() && widget->isVisible()) open -= (widget->visibleRegion() & face).translated(widget->mapTo(window, QPoint()));
    }
    return open;
}

void step(QTimer* timer) {
    if (!moving()) return timer->stop();
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();
    const double now = double(clock.nsecsElapsed()) / 1e9;
    const double last = std::exchange(g_seconds, now);
    g_scroll_seconds += (now - last) * g_scroll_percent / 100.0;
    const bool moved = g_effects.turning || scrolling() || is("drift");
    double rate = 0;
    for (QWidget* window : QApplication::topLevelWidgets()) {
        const QRect area = window->property(kArea).toRect();
        if (area.isEmpty() || !window->isVisible() || window->isMinimized()) continue;
        rate = std::max(rate, double(window->screen()->refreshRate()));
        // Only where something was or is now: the rest of the window is not painted again.
        QRegion region = (moved ? QRegion(area) : touched(area, last) + touched(area, now)) & open_part(window, area);
        if (bordered() && !glowing()) region += edge(area);
        if (!region.isEmpty()) window->repaint(region);
    }
    // Nothing to do until a window paints again.
    if (rate <= 0) return timer->stop();
    // Each frame of the screen, but at least half the time stays free for everything else.
    const double took = double(clock.nsecsElapsed()) / 1e6 - now * 1e3;
    timer->setInterval(std::max(1, qRound(std::max(1000.0 / rate, 2 * took))));
}

QTimer* timer() {
    static QTimer* const timer = [] {
        auto* t = new QTimer(qApp);
        t->setTimerType(Qt::PreciseTimer);
        t->setInterval(qRound(1000 / QGuiApplication::primaryScreen()->refreshRate()));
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
        const double at = (across ? area.left() : area.top()) - length + run * (backwards ? 1.0 - part : part);
        const QRectF rect = (across ? QRectF(at, line, length, 1) : QRectF(line, at, 1, length)).intersected(QRectF(area));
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

QPointF drift() {
    if (!is("drift")) return {};
    const double by = std::fmod(g_seconds * kDriftSpeed, g_effects.cell);
    return {by, by};
}

void mark_solid(QWidget* widget, const QRect& face, int radius) {
    // The square inside a round corner starts 1 - 1/sqrt(2) of its radius in.
    const int in = 1 + int(std::ceil(radius * (1 - M_SQRT1_2)));
    const QRect inside = face.adjusted(in, in, -in, -in);
    if (widget->property(kSolid).toRect() != inside) widget->setProperty(kSolid, inside);
}

double scrolled(int speed) { return g_scroll_seconds * speed; }
void set_scroll_speed(int percent) { g_scroll_percent = percent; }

double turns() { return g_seconds / kTurnSeconds; }

bool glowing() { return g_effects.border == QLatin1String("glow"); }

void paint_border(QPainter* p, const QRectF& area, double radius) {
    if (!bordered() || area.isEmpty()) return;
    const double t = std::fmod(g_seconds / kBorderSeconds, 1.0);
    QColor colour = theme::kAccent;
    QBrush brush(colour);
    if (g_effects.border == QLatin1String("pulse")) {
        colour.setAlphaF(float(0.55 + 0.45 * std::sin(2 * M_PI * t)));
        brush = colour;
    } else if (!glowing()) {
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
            if (g_effects.studs) {
                // A light is a pixel into its cell.
                const QRectF stud = theme::stud_in(QRectF(light.at.topLeft() - QPointF(1, 1), QSizeF(g_effects.cell, g_effects.cell)));
                p->drawRoundedRect(stud, theme::stud_corner(stud), theme::stud_corner(stud));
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
