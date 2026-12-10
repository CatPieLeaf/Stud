#include "logo_view.h"

#include "glow.h"
#include "logo.h"

#include <QPainter>

LogoView::LogoView(int width, bool glow, QWidget* parent) : QWidget(parent), width_(width), glow_(glow) {
    const int room = glow ? 2 * kGlowReach : 0;
    setFixedSize(width + room, qRound(width / logo_aspect()) + room);
    // Cheap while nothing changes: one comparison a tick.
    frames_.setInterval(33);
    connect(&frames_, &QTimer::timeout, this, [this] {
        if (logo_generation() != drawn_) update();
    });
}

void LogoView::showEvent(QShowEvent* event) {
    frames_.start();
    QWidget::showEvent(event);
}

void LogoView::hideEvent(QHideEvent* event) {
    frames_.stop();
    QWidget::hideEvent(event);
}

void LogoView::paintEvent(QPaintEvent*) {
    drawn_ = logo_generation();
    const QImage logo = logo_image(width_, devicePixelRatioF());
    QPainter painter(this);
    painter.drawImage(QPointF(0, 0), glow_ ? with_glow(logo, kGlowReach) : logo);
}
