#pragma once

#include "backdrop.h"
#include "theme.h"

#include <QPaintEvent>
#include <QPainter>
#include <QWidget>

namespace stud::ui {

// A part of the page: a card with its outline and shadow, a panel with a line at the edges it
// shares, or only the line.
class Surface : public QWidget {
public:
    static constexpr int kShadow = 5;
    enum Kind { Card, Panel, Part };

    Surface(QWidget* parent, Kind kind, Qt::Edges lines = {}) : QWidget(parent), kind_(kind), lines_(lines) {
        if (kind == Card) setContentsMargins(0, 0, kShadow, kShadow);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        const QRect face = contentsRect();
        const bool card = kind_ == Card;
        if (kind_ != Part) {
            const QColor& colour = card ? theme::kPanel : theme::kBar;
            theme::mark_shadow_surface(this);
            if (card && !theme::cast_shadow(this, face, kShadow)) theme::shadow(&p, face, kShadow);
            theme::fill(&p, face, colour, card);
            backdrop::mark_solid(this, theme::brush_of(colour, face).isOpaque() ? face : QRect(), card ? theme::element_radius() : 0);
            theme::paint_shadows(&p, this, event->rect());
        }
        if (card) return theme::outline(&p, face, theme::kOutline);
        if (lines_ & Qt::TopEdge) theme::line(&p, 0, 0, width(), theme::kLine);
        if (lines_ & Qt::BottomEdge) theme::line(&p, 0, height() - 1, width(), theme::kLine);
        if (lines_ & Qt::LeftEdge) p.fillRect(QRect(0, 0, 1, height()), theme::kLine);
        if (lines_ & Qt::RightEdge) p.fillRect(QRect(width() - 1, 0, 1, height()), theme::kLine);
    }

private:
    Kind kind_;
    Qt::Edges lines_;
};

}
