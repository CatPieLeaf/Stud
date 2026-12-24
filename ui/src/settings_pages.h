#pragma once

#include <QIcon>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <vector>

class QLabel;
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
    // With `front`, the first of them is the page, and the others show when open_parts() is asked to.
    std::vector<QVBoxLayout*> add(const QString& title, const QIcon& icon, const QString& about, const QString& group,
                                  const QStringList& parts, bool front = false);
    // The parts behind the front page, or the front page again.
    void open_parts(bool on);
    // The name over them.
    void name_parts(const QString& heading);
    // Which of the category's parts there are, by their places in what add() returned; the front page always.
    void limit_parts(const std::function<bool(int part)>& there);
    // Puts `side` right of the part with `rows`, where it stays while the part scrolls.
    void put_beside(const QVBoxLayout* rows, QWidget* side);
    // The first call ends the adding.
    void arrange(const QString& layout);
    // Goes to where `widget` is, and with `mark` points it out.
    void reveal(QWidget* widget, bool mark);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Part {
        QString title;
        QScrollArea* scroll;
        QWidget* content;
        QWidget* column;
        PageLayout* rows;
        QWidget* page = nullptr;     // with something beside it: both
        QWidget* side = nullptr;
        QWidget* section = nullptr;  // on the long page and among the folds: all of it
        bool there = true;
    };
    struct Category {
        QString title;
        QIcon icon;
        QString about, group;
        QTabWidget* tabs;  // with several parts
        std::vector<Part> parts;
        NavButton* button = nullptr;
        QWidget* place = nullptr;  // on the long page and among the folds: its start
        QStackedWidget* deck = nullptr;  // with a front page: that, then the others
        QLabel* heading = nullptr;       // over the others
        QWidget* rest = nullptr;         // the others on the long page and among the folds
        QWidget* holder() const;
    };

    void open(int category, bool at_once = false);
    void follow_scroll();
    NavButton* nav(int category, int look, QWidget* parent);
    QWidget* tab_bar(QWidget* parent);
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
    QScrollArea* tabs_ = nullptr;      // the tabs across the top
    int open_ = 0;                     // -1: the tiles
    bool scrolling_ = false;
};

}
