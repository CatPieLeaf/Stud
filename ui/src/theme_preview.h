#pragma once

#include <QWidget>

#include <string>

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

// A little drawing of a welcome screen's or a loading screen's design, by its name in settings.h.
class Template : public QWidget {
public:
    Template(const QString& name, QWidget* parent);
    void set(const std::string& design);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::string design_;
};

}
