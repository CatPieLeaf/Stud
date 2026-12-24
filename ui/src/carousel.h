#pragma once

#include <QPixmap>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <functional>

namespace stud::ui {

// The page's colour over a picture in `r`, as theme_slideshow_gradient has it.
void paint_slideshow_gradient(QPainter* p, const QRectF& r);

// Pictures one after another, each fading into the next, from the one last shown anywhere in Stud. A click opens the one shown; the arrows
// at its sides, or the wheel, go to another.
class Carousel : public QWidget {
public:
    // `framed`: with an outline, and rounded as everything is; otherwise edge to edge.
    Carousel(const QStringList& files, bool framed, QWidget* parent = nullptr);

    // The one after, or with -1 before, the one shown.
    void go(int by);
    // Told which one is shown, from 1, of how many: now, and at each change.
    void on_shown(std::function<void(int, int)> shown);

    QSize sizeHint() const override { return {320, 180}; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void load();
    int side_at(const QPointF& at) const;  // -1 or 1 over an arrow, 0 between them

    QStringList files_;
    bool framed_;
    int blur_ = 0;  // what the one shown was blurred by
    std::function<void(int, int)> told_;
    int shown_ = 0;
    int request_ = 0;
    QPixmap before_, now_;
    double fade_ = 1;
    int over_ = 0;
    QTimer next_, fading_;
};

}
