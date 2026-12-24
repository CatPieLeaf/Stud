#pragma once

#include "theme.h"

#include <QWidget>

#include <functional>
#include <vector>

class QGridLayout;

namespace stud::ui {

// The themes to pick from, three across, each drawn in its own colours, and a place to add one.
class ThemeGallery : public QWidget {
public:
    struct Item {
        QString id, name, author;
        theme::Look look;
    };

    ThemeGallery(std::function<void(const QString& id)> chosen, std::function<void(QWidget* from)> add, QWidget* parent);

    void set(const std::vector<Item>& items, const QString& worn);

private:
    std::function<void(const QString& id)> chosen_;
    std::function<void(QWidget* from)> add_;
    QGridLayout* grid_;
};

}
