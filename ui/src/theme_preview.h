#pragma once

#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>

class QBoxLayout;

// What stands beside the settings of a theme: an example of what they change, in the look as it is now.
namespace stud::ui::theme_preview {

// The pane itself: put the examples in its layout().
QWidget* pane(QWidget* parent);
QBoxLayout* rows_in(QWidget* pane);

QWidget* fonts_and_icons(QWidget* parent);
QWidget* background(QWidget* parent);
QWidget* colours(QWidget* parent);
QWidget* elements(QWidget* parent);
QWidget* window(QWidget* parent);

// A window of Stud's that is never shown, only a small picture of it.
class Picture : public QWidget {
public:
    Picture(const QString& name, std::function<std::unique_ptr<QWidget>()> make, QWidget* parent);

    // Something about it changed.
    void renew();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void take();

    std::function<std::unique_ptr<QWidget>()> make_;
    std::unique_ptr<QWidget> window_;
    QPixmap picture_;
    QTimer renewing_, retaking_;
};

}
