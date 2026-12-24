#pragma once

#include <QPixmap>
#include <QStringList>
#include <QTimer>
#include <QWidget>

namespace stud::ui {

// Pictures one after another, each fading into the next. A click opens the one shown; the arrows
// at its sides, or the wheel, go to another.
class Carousel : public QWidget {
public:
    explicit Carousel(const QStringList& files, QWidget* parent = nullptr);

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
    void go(int by);
    void load();
    int side_at(const QPointF& at) const;  // -1 or 1 over an arrow, 0 between them

    QStringList files_;
    int shown_ = 0;
    int request_ = 0;
    QPixmap before_, now_;
    double fade_ = 1;
    int over_ = 0;
    QTimer next_, fading_;
};

}
