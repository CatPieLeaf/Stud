#pragma once

#include <QIcon>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <vector>

class QLineEdit;
class QScrollArea;
class QStackedWidget;
class QTabWidget;
class QVBoxLayout;

namespace stud::ui {

class PageLayout;
class NavButton;

// The Settings window's pages, and the ways to go through them: "classic", or one of
// settings_layout's others in settings.h. The pages are made once and moved between layouts, so
// what is in them stays as it is.
class SettingsPages : public QWidget {
public:
    // `transition`: how a page takes the place of another, as theme_transition in settings.h.
    SettingsPages(std::function<QString()> transition, QWidget* parent);
    ~SettingsPages() override;

    // A page under `group`, with `about` as what is on it; or with one of its own for each of `parts`.
    std::vector<QVBoxLayout*> add(const QString& title, const QIcon& icon, const QString& about, const QString& group,
                                  const QStringList& parts);
    // The first call ends the adding.
    void arrange(const QString& layout);
    // Goes to where `widget` is, and with `mark` points it out.
    void reveal(QWidget* widget, bool mark);
    // How wide the window has to be for the layout.
    int fitting_width() const;
    // Widens the window to that where the screen has room. `before`: what the layout before this
    // one needed; a window just that wide first goes back to `usual`.
    void fit_window(int usual, int before = 0);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Part {
        QString title;
        QScrollArea* scroll;
        QWidget* content;
        QWidget* column;
        PageLayout* rows;
    };
    struct Category {
        QString title;
        QIcon icon;
        QString about, group;
        QTabWidget* tabs;  // with several parts
        std::vector<Part> parts;
        NavButton* button = nullptr;
        QWidget* place = nullptr;  // on the long page and among the folds: its start
        QWidget* holder() const;
    };

    void open(int category, bool at_once = false);
    void follow_scroll();
    NavButton* nav(int category, int look, QWidget* parent);
    QWidget* sidebar(QWidget* parent);
    QWidget* home(QWidget* parent);
    QWidget* long_page(QWidget* parent, bool folds);
    QLineEdit* search(QWidget* parent);

    std::function<QString()> transition_;
    std::vector<Category> categories_;
    QString layout_;
    QWidget* chrome_ = nullptr;
    QStackedWidget* stack_ = nullptr;  // null with everything on one page
    QScrollArea* outer_ = nullptr;     // that page
    int beside_ = 0;                   // the width of what is beside the pages
    int open_ = 0;                     // -1: the tiles
    bool scrolling_ = false;
};

}
