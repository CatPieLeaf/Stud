#include "grid_rows.h"

#include "theme.h"

#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QIcon>
#include <QStyle>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <vector>

namespace stud::ui {
namespace {

constexpr int kShadow = 5;

// Whether `w` was hidden on purpose. A new child counts as hidden until its window is shown,
// so isHidden() alone would hide every row.
bool hidden_on_purpose(const QWidget* w) {
    return w->testAttribute(Qt::WA_WState_Hidden) && w->testAttribute(Qt::WA_WState_ExplicitShowHide);
}

// A square panel with a one-pixel outline, a hard shadow down and to the right, and a line
// between the rows in it.
class Card : public QWidget {
public:
    explicit Card(QWidget* parent = nullptr) : QWidget(parent) {
        rows_ = new QVBoxLayout(this);
        rows_->setContentsMargins(1, 1, 1 + kShadow, 1 + kShadow);
        rows_->setSpacing(1);
    }
    QVBoxLayout* rows() const { return rows_; }

protected:
    // A blurred shadow spreads past the card, where the card can't draw and must not take
    // room: the parent draws it, under the card, before the card draws itself.
    bool event(QEvent* event) override {
        if (event->type() == QEvent::ParentChange || event->type() == QEvent::Show) watch_parent();
        return QWidget::event(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Paint && watched == parentWidget() && theme::shadow_reach() > 0 && isVisible()) {
            QPainter p(parentWidget());
            theme::shadow(&p, face().translated(pos()), kShadow, /*spread=*/true);
        }
        return false;
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        if (theme::shadow_reach() == 0) theme::shadow(&p, face(), kShadow);
        theme::fill(&p, face(), theme::kPanel);
        theme::outline(&p, face(), theme::kOutline);
        // A divider under every visible row but the last.
        QWidget* last = nullptr;
        for (int i = 0; i < rows_->count(); ++i) {
            QWidget* row = rows_->itemAt(i)->widget();
            if (row == nullptr || hidden_on_purpose(row)) continue;
            if (last != nullptr) theme::line(&p, 1, last->geometry().bottom() + 1, face().width() - 2, theme::kLine);
            last = row;
        }
    }

private:
    QRect face() const { return rect().adjusted(0, 0, -kShadow, -kShadow); }

    void watch_parent() {
        if (parentWidget() == watched_) return;
        if (watched_ != nullptr) watched_->removeEventFilter(this);
        watched_ = parentWidget();
        if (watched_ != nullptr) watched_->installEventFilter(this);
    }

    QVBoxLayout* rows_;
    QPointer<QWidget> watched_;
};

// Hides `follower` whenever `leader` is hidden on purpose, and shows it with it.
class Follow : public QObject {
public:
    Follow(QWidget* leader, QWidget* follower) : QObject(leader), follower_(follower) {
        leader->installEventFilter(this);
        if (hidden_on_purpose(leader)) follower->hide();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if ((event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent) && follower_) {
            follower_->setVisible(!hidden_on_purpose(static_cast<QWidget*>(watched)));
            if (auto* card = follower_->parentWidget()) card->update();
        }
        return false;
    }

private:
    QPointer<QWidget> follower_;
};

bool is_control(QWidget* w) {
    return qobject_cast<QComboBox*>(w) || qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w) ||
           qobject_cast<QKeySequenceEdit*>(w) || qobject_cast<QSlider*>(w);
}

// grid.css: row > box.header { min-height: 44px }, .title 13px, .subtitle 11.5px.
QWidget* make_row(QWidget* title, const QString& subtitle, QWidget* control, QWidget* visibility) {
    auto* row = new QWidget();
    auto* line = new QHBoxLayout(row);
    line->setContentsMargins(18, 11, 18, 11);
    line->setSpacing(24);
    // An icon the control carries goes before its title.
    if (const QIcon icon = visibility->property("gridIcon").value<QIcon>(); !icon.isNull()) {
        const int side = visibility->style()->pixelMetric(QStyle::PM_SmallIconSize);
        auto* picture = new QLabel();
        picture->setPixmap(icon.pixmap(QSize(side, side), visibility->devicePixelRatioF()));
        line->addWidget(picture, 0, Qt::AlignVCenter);
    }
    auto* text = new QVBoxLayout();
    text->setSpacing(2);
    title->setObjectName(QStringLiteral("gridRowTitle"));
    text->addWidget(title);
    if (!subtitle.isEmpty()) {
        // Shown here, so not again as a tooltip.
        if (control != nullptr) control->setToolTip(QString());
        for (QWidget* w : control == nullptr ? QList<QWidget*>() : control->findChildren<QWidget*>()) w->setToolTip(QString());
        auto* sub = new QLabel(subtitle);
        sub->setObjectName(QStringLiteral("gridRowSubtitle"));
        sub->setWordWrap(true);
        sub->setTextFormat(Qt::PlainText);
        text->addWidget(sub);
    }
    line->addLayout(text, 1);
    // A slider has no width of its own; give it room for a fine drag, from the font.
    QList<QSlider*> sliders = control == nullptr ? QList<QSlider*>() : control->findChildren<QSlider*>();
    if (auto* slider = qobject_cast<QSlider*>(control)) sliders.append(slider);
    for (QSlider* slider : sliders)
        slider->setMinimumWidth(slider->fontMetrics().horizontalAdvance(QLatin1Char('0')) * 28);
    if (control != nullptr) {
        line->addWidget(control, 0, Qt::AlignVCenter);
        QList<QWidget*> parts = control->findChildren<QWidget*>(Qt::FindDirectChildrenOnly);
        parts.append(control);
        for (QWidget* part : parts) {
            if (qobject_cast<QPushButton*>(part) || qobject_cast<QComboBox*>(part)) part->setProperty("gridSameWidth", true);
        }
        // A field alone in its row lines up with the dropdowns.
        if (qobject_cast<QAbstractSpinBox*>(control) || qobject_cast<QLineEdit*>(control)) {
            control->setProperty("gridSameWidth", true);
        }
    }
    row->setMinimumHeight(52);
    new Follow(visibility, row);
    return row;
}

QLabel* section(const QString& title) {
    auto* label = new QLabel(title);
    label->setObjectName(QStringLiteral("gridSection"));
    label->setContentsMargins(2, 10, 0, 0);
    return label;
}

// A [label, control, control or readout..., stretch] line of a page, as its label and its controls.
bool label_and_controls(QLayout* layout, QLabel*& label, std::vector<QWidget*>& controls) {
    label = nullptr;
    controls.clear();
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem* item = layout->itemAt(i);
        if (item->spacerItem() != nullptr) continue;
        QWidget* w = item->widget();
        if (w == nullptr) return false;
        if (label == nullptr && controls.empty() && qobject_cast<QLabel*>(w)) {
            label = static_cast<QLabel*>(w);
        } else if (label != nullptr && (is_control(w) || qobject_cast<QPushButton*>(w) ||
                                        (!controls.empty() && qobject_cast<QLabel*>(w)))) {
            // A label after a control is its readout, like a slider's value.
            controls.push_back(w);
        } else {
            return false;
        }
    }
    return label != nullptr && !controls.empty();
}

}

// The buttons of a card's rows share one width, and so do its dropdowns and lone fields.
void same_widths(Card* card) {
    const auto even = [](const QList<QWidget*>& widgets) {
        int widest = 0;
        for (QWidget* w : widgets) widest = std::max(widest, w->sizeHint().width());
        for (QWidget* w : widgets) w->setMinimumWidth(widest);
    };
    QList<QWidget*> buttons, combos;
    for (QWidget* w : card->findChildren<QWidget*>()) {
        if (!w->property("gridSameWidth").toBool() || w->minimumWidth() == w->maximumWidth()) continue;
        (qobject_cast<QPushButton*>(w) ? buttons : combos).append(w);
    }
    even(buttons);
    even(combos);
}

void grid_page(QVBoxLayout* page) {
    // Stud's look before the grid theme kept its pages as plain Qt laid them out.
    if (theme::legacy()) return;
    std::vector<QLayoutItem*> items;
    while (page->count() > 0) {
        QLayoutItem* item = page->takeAt(0);
        // A widget still held by its old layout's item never tells the card it moves into that
        // its height changed, so the card would stay the height it was first given.
        if (QWidget* w = item->widget()) {
            auto* loose = new QWidgetItem(w);
            loose->setAlignment(item->alignment());
            delete item;
            item = loose;
        }
        items.push_back(item);
    }

    Card* card = nullptr;
    std::vector<Card*> cards;
    const auto add_row = [&](QWidget* row) {
        if (card == nullptr) {
            card = new Card();
            cards.push_back(card);
            page->addWidget(card);
        }
        card->rows()->addWidget(row);
    };

    for (size_t i = 0; i < items.size(); ++i) {
        QLayoutItem* item = items[i];
        QWidget* w = item->widget();
        if (auto* check = qobject_cast<QCheckBox*>(w)) {
            auto* title = new QLabel(check->text());
            title->setTextFormat(Qt::PlainText);
            check->setText(QString());
            add_row(make_row(title, check->toolTip(), check, check));
            delete item;
            continue;
        }
        if (auto* label = qobject_cast<QLabel*>(w); label != nullptr && i + 1 < items.size()) {
            QWidget* next = items[i + 1]->widget();
            if (next != nullptr && is_control(next)) {
                label->setWordWrap(false);
                add_row(make_row(label, next->toolTip(), next, next));
                delete item;
                delete items[++i];
                continue;
            }
        }
        if (QLayout* layout = item->layout()) {
            QLabel* label = nullptr;
            std::vector<QWidget*> controls;
            if (label_and_controls(layout, label, controls)) {
                QWidget* control = controls.front();
                if (controls.size() > 1) {
                    control = new QWidget();
                    auto* line = new QHBoxLayout(control);
                    line->setContentsMargins(0, 0, 0, 0);
                    for (QWidget* w : controls) line->addWidget(w);
                }
                add_row(make_row(label, controls.front()->toolTip(), control, controls.front()));
                delete layout;
                continue;
            }
        }
        card = nullptr;
        if (auto* group = qobject_cast<QGroupBox*>(w)) {
            auto* heading = section(group->title());
            group->setTitle(QString());
            group->setStyleSheet(QStringLiteral("QGroupBox { border: none; background: transparent; margin: 0; padding: 0; }"));
            new Follow(group, heading);
            page->addWidget(heading);
            auto* panel = new Card();
            panel->rows()->addWidget(group);
            group->layout()->setContentsMargins(18, 16, 18, 16);
            group->layout()->setSpacing(std::max(group->layout()->spacing(), 12));
            new Follow(group, panel);
            page->addWidget(panel);
            delete item;
            continue;
        }
        // A label styled already (a section's heading) keeps its own look.
        if (auto* note = qobject_cast<QLabel*>(w); note != nullptr && note->objectName().isEmpty()) {
            note->setObjectName(QStringLiteral("gridNote"));
            note->setContentsMargins(2, 0, 0, 0);  // under its section's title
        }
        page->addItem(item);
    }
    for (Card* each : cards) same_widths(each);
}

}
