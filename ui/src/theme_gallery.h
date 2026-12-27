#pragma once

#include "theme.h"

#include <QCoreApplication>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <vector>

class QGridLayout;

namespace stud::ui {

// The themes to pick from, three across, each drawn in its own colours, and a place to add one.
class ThemeGallery : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(stud::ui::ThemeGallery)
public:
    // Legacy is Stud's own: it can be edited, but not selected, renamed or copied.
    enum class Kind { Custom, Installed, Legacy };
    struct Item {
        QString id, name, author;
        theme::Shades shades;
        QString background;
        bool grid = true;
        Kind kind = Kind::Custom;
    };
    struct Actions {
        std::function<void(const QString& id)> wear, edit, duplicate;
        std::function<void(const QString& id, const QString& name)> rename;
        std::function<void(QWidget* from)> add;
        std::function<void()> selected;  // other ones than before
    };

    ThemeGallery(Actions actions, QWidget* parent);

    void set(const std::vector<Item>& items, const QString& worn);
    const QStringList& selection() const { return selection_; }

protected:
    void hideEvent(QHideEvent* event) override;

private:
    Actions actions_;
    QGridLayout* grid_;
    QStringList selection_;
};

}
