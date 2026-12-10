#pragma once

#include <QTimer>
#include <QWidget>

// Stud's title in its current look, kept up with it: it redraws itself when the look changes
// and while its outline moves, and never asks the window for a new layout.
class LogoView : public QWidget {
public:
    // `width` logical pixels wide, with room for its glow round it when `glow`.
    LogoView(int width, bool glow, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    int width_;
    bool glow_;
    QTimer frames_;
    unsigned drawn_ = 0;
};
