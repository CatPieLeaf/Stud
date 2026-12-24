#include "settings_pages.h"

#include "backdrop.h"
#include "cube_view.h"
#include "grid_rows.h"
#include "logo_view.h"
#include "mono_icon.h"
#include "surface.h"
#include "theme.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace stud::ui {

// A page's cards, one under another; or, asked to and where there is room, in two columns.
class PageLayout : public QVBoxLayout {
public:
    using QVBoxLayout::QVBoxLayout;

    void set_two(bool on) {
        on_ = on;
        invalidate();
    }
    // Something in it takes all the height there is, such as a list.
    bool tall() const {
        for (int i = 0; i < count(); ++i) {
            QLayoutItem* item = itemAt(i);
            if (item->spacerItem() == nullptr && (item->expandingDirections() & Qt::Vertical) && item->maximumSize().height() >= QLAYOUTSIZE_MAX) return true;
        }
        return false;
    }
    bool two() const { return on_ && !tall() && blocks().size() > 1; }

    bool hasHeightForWidth() const override { return two() || QVBoxLayout::hasHeightForWidth(); }
    int heightForWidth(int width) const override {
        if (!fits(width)) return QVBoxLayout::hasHeightForWidth() ? QVBoxLayout::heightForWidth(width) : QVBoxLayout::sizeHint().height();
        return split(column_width(width)).second;
    }
    // The height comes from the width, so asks for none itself.
    QSize sizeHint() const override { return two() ? QSize(QVBoxLayout::sizeHint().width(), 1) : QVBoxLayout::sizeHint(); }
    QSize minimumSize() const override { return two() ? QSize(QVBoxLayout::minimumSize().width(), 1) : QVBoxLayout::minimumSize(); }

    void setGeometry(const QRect& r) override {
        if (!fits(r.width())) return QVBoxLayout::setGeometry(r);
        QLayout::setGeometry(r);
        const int width = column_width(r.width());
        const auto all = blocks();
        const size_t half = split(width).first;
        for (size_t i = 0, y = 0; i < all.size(); ++i) {
            if (i == half) y = 0;
            for (QLayoutItem* item : all[i]) {
                const int tall = height_of(item, width);
                item->setGeometry(QRect(r.left() + (i < half ? 0 : width + kGap), r.top() + int(y), width, tall));
                y += size_t(tall + spacing());
            }
        }
    }

    static constexpr int kGap = 24;

private:
    using Block = std::vector<QLayoutItem*>;

    // What stays together: a card with the heading and the notes before it.
    std::vector<Block> blocks() const {
        std::vector<Block> all;
        bool done = true;
        for (int i = 0; i < count(); ++i) {
            QLayoutItem* item = itemAt(i);
            if (item->isEmpty() || item->spacerItem() != nullptr) continue;
            const QWidget* widget = item->widget();
            if (done || (widget != nullptr && widget->objectName() == QLatin1String("gridSection"))) all.emplace_back();
            all.back().push_back(item);
            done = widget != nullptr && widget->property("gridCard").toBool();
        }
        return all;
    }
    static int height_of(QLayoutItem* item, int width) { return item->hasHeightForWidth() ? item->heightForWidth(width) : item->sizeHint().height(); }
    static int column_width(int width) { return (width - kGap) / 2; }
    bool fits(int width) const { return two() && column_width(width) >= QVBoxLayout::minimumSize().width(); }

    // How many blocks go in the first column for the two to be the most alike, and their height.
    std::pair<size_t, int> split(int width) const {
        std::vector<int> heights;
        int all = 0;
        for (const Block& block : blocks()) {
            int height = 0;
            for (QLayoutItem* item : block) height += height_of(item, width) + spacing();
            heights.push_back(height);
            all += height;
        }
        std::pair<size_t, int> best{1, all};
        int left = 0;
        for (size_t i = 0; i < heights.size(); ++i) {
            left += heights[i];
            if (const int tallest = std::max(left, all - left); tallest < best.second) best = {i + 1, tallest};
        }
        best.second -= spacing();
        return best;
    }

    bool on_ = false;
};

// A page's name, to go to it by, as each layout has it.
class NavButton : public QAbstractButton {
public:
    enum Look { Flat, Tab, Tile, Index, Fold };

    NavButton(Look look, const QString& title, const QIcon& icon, const QString& about, QWidget* parent)
        : QAbstractButton(parent), look_(look), about_(about) {
        setText(title);
        setIcon(icon);
        setCheckable(look != Tile);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(look == Tab || look == Tile || look == Fold ? QSizePolicy::Expanding : QSizePolicy::Preferred, QSizePolicy::Fixed);
        setAccessibleDescription(about);
    }

    QSize sizeHint() const override {
        const int line = fontMetrics().height(), name = fontMetrics().horizontalAdvance(text());
        switch (look_) {
            case Flat: return {name + kIcon + 36, line + 18};
            case Index: return {name + 32, line + 14};
            case Tab: return {name + 14, line + kIcon + 26};
            case Tile: return {name + 2 * kIcon + 60, 4 * line + 34 + kShadow};
            case Fold: return {name + 200, line + 28 + kShadow};
        }
        return {};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        const bool on = isChecked();
        const double hot = isDown() ? 1.0 : theme::hovered(this);
        const int line = fontMetrics().height();
        const bool card = look_ == Tile || look_ == Fold;
        const QRect face = rect().adjusted(0, 0, card ? -kShadow : 0, card ? -kShadow : 0);
        p.setPen(theme::blend(theme::kSecondary, theme::kText, on || card ? 1.0 : hot));
        if (card) {
            theme::mark_shadow_surface(this);
            if (!theme::cast_shadow(this, face, kShadow)) theme::shadow(&p, face, kShadow);
            theme::sink(&p, this);
            on && look_ == Fold ? theme::fill(&p, face, theme::kRaised) : theme::paint_hover(&p, face, theme::kRaised, hot, theme::kPanel);
            backdrop::mark_solid(this, theme::brush_of(theme::kPanel, face).isOpaque() && hot <= 0 ? face : QRect(), theme::element_radius());
            theme::paint_shadows(&p, this, event->rect());
            theme::outline(&p, face, hasFocus() ? theme::kAccent : theme::blend(theme::kOutline, theme::kAccent, hot));
        } else if (look_ != Index) {
            on ? theme::fill(&p, face, theme::kRaised) : theme::paint_hover(&p, face, theme::kRaised, hot);
        }
        if (!card && (hasFocus() || (on && look_ == Flat))) theme::outline(&p, face, theme::kAccent);
        switch (look_) {
            case Flat:
                draw_icon(&p, {12, (height() - kIcon) / 2}, kIcon, on ? theme::kAccent : p.pen().color());
                p.drawText(face.adjusted(12 + kIcon + 12, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
                break;
            case Index:
                p.fillRect(QRect(0, 0, 2, height()), on ? theme::kAccent : theme::kLine);
                p.drawText(face.adjusted(16, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
                break;
            case Tab:
                draw_icon(&p, {(width() - kIcon) / 2, 10}, kIcon, on ? theme::kAccent : p.pen().color());
                p.drawText(QRect(0, 10 + kIcon + 4, width(), line), Qt::AlignCenter, text());
                if (on) p.fillRect(QRect(0, height() - 3, width(), 3), theme::kAccent);
                break;
            case Tile: {
                const int icon = kIcon * 3 / 2, left = 16 + icon + 14;
                draw_icon(&p, {16, 16}, icon, theme::kAccent);
                QFont bold = font();
                bold.setBold(true);
                p.setFont(bold);
                p.drawText(QRect(left, 16, face.width() - left - 12, line), Qt::AlignLeft | Qt::AlignVCenter, text());
                p.setFont(font());
                p.setPen(theme::kSecondary);
                p.drawText(QRect(left, 16 + line + 4, face.width() - left - 12, face.height() - line - 24), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, about_);
                break;
            }
            case Fold: {
                draw_icon(&p, {18, (face.height() - kIcon) / 2}, kIcon, theme::kAccent);
                const int left = 18 + kIcon + 14, about = left + fontMetrics().horizontalAdvance(QLatin1Char('0')) * 15;
                p.drawText(face.adjusted(left, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
                const QPointF at(face.right() - 22, face.center().y() + 0.5);
                p.setRenderHint(QPainter::Antialiasing);
                QPen pen(p.pen().color(), 1.8);
                p.setPen(pen);
                p.drawPolyline(on ? QPolygonF{at + QPointF(-5, -2.5), at + QPointF(0, 2.5), at + QPointF(5, -2.5)}
                                  : QPolygonF{at + QPointF(-2.5, -5), at + QPointF(2.5, 0), at + QPointF(-2.5, 5)});
                p.setPen(theme::kSecondary);
                const QRect room(about, 0, face.right() - 40 - about, face.height());
                if (!on) p.drawText(room, Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(about_, Qt::ElideRight, room.width()));
                break;
            }
        }
    }

private:
    static constexpr int kIcon = 18, kShadow = 5;

    void draw_icon(QPainter* p, const QPoint& at, int side, const QColor& colour) const {
        QPixmap picture = icon().pixmap(QSize(side, side), devicePixelRatioF());
        if (icon().name() != QLatin1String(kOwnColours)) {
            QPainter tint(&picture);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(QRect(0, 0, side, side), colour);
        }
        p->drawPixmap(QRect(at, QSize(side, side)), picture);
    }

    Look look_;
    QString about_;
};

namespace {

// Shows page `index`, by fading from the one before or sliding it away. Pictures of the two move,
// in place of the hidden stack: the pages themselves are never laid out or painted for a frame.
class PageTurn : public QWidget {
public:
    PageTurn(QStackedWidget* pages, int index, bool slide)
        : QWidget(pages->parentWidget()), pages_(pages), slide_(slide), down_(index > pages->currentIndex()) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(pages->geometry());
        before_ = picture();
        pages->setCurrentIndex(index);
        after_ = picture();
        QSizePolicy keep = pages->sizePolicy();
        keep.setRetainSizeWhenHidden(true);
        pages->setSizePolicy(keep);
        pages->hide();
        show();
        auto* run = new QVariantAnimation(this);
        run->setStartValue(0.0);
        run->setEndValue(1.0);
        run->setDuration(180);
        run->setEasingCurve(QEasingCurve::OutCubic);
        connect(run, &QVariantAnimation::valueChanged, this, [this](const QVariant& at) {
            at_ = at.toDouble();
            update();
        });
        connect(run, &QVariantAnimation::finished, this, &PageTurn::finish);
        run->start();
    }

    // At once, for a page chosen before this one arrived.
    void finish() {
        hide();
        pages_->show();
        deleteLater();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int away = slide_ ? (down_ ? -height() : height()) : 0;
        const auto draw = [this, &p](const QPixmap& page, double opacity, double by) {
            const double ratio = devicePixelRatioF();
            p.setOpacity(opacity);
            p.drawPixmap(QPointF(-place()) + QPointF(0, std::round(by * ratio) / ratio), page);
        };
        draw(before_, 1.0 - at_, away * at_);
        draw(after_, at_, -away * (1.0 - at_));
    }

private:
    QPoint place() const { return pages_->mapTo(pages_->window(), QPoint()); }

    // The page where it is in the window: at a fractional scale its text would otherwise sit on
    // other pixels than the page's own, and jump as that takes over.
    QPixmap picture() const {
        QPixmap all(pages_->window()->size() * devicePixelRatioF());
        all.setDevicePixelRatio(devicePixelRatioF());
        all.fill(Qt::transparent);
        QPainter p(&all);
        pages_->render(&p, place(), QRegion(), QWidget::DrawChildren);
        return all;
    }

    QStackedWidget* pages_;
    QPixmap before_, after_;
    double at_ = 0;
    bool slide_, down_;
};

void turn_page(QStackedWidget* pages, int index, const QString& how) {
    static QPointer<PageTurn> turning;
    if (turning != nullptr) turning->finish();
    if (index == pages->currentIndex()) return;
    if (how == QLatin1String("none") || !pages->isVisible()) return pages->setCurrentIndex(index);
    turning = new PageTurn(pages, index, how == QLatin1String("slide"));
}

// An outline round what was looked for, fading away.
class Mark : public QWidget {
public:
    Mark(QWidget* over, const QRect& where) : QWidget(over) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setGeometry(where);
        show();
        raise();
        auto* fade = new QVariantAnimation(this);
        fade->setStartValue(1.0);
        fade->setEndValue(0.0);
        fade->setDuration(1800);
        fade->setEasingCurve(QEasingCurve::InQuad);
        connect(fade, &QVariantAnimation::valueChanged, this, [this](const QVariant& left) {
            left_ = left.toDouble();
            update();
        });
        connect(fade, &QVariantAnimation::finished, this, &QObject::deleteLater);
        fade->start();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setOpacity(left_);
        theme::outline(&p, rect(), theme::kAccent);
        theme::outline(&p, rect().adjusted(1, 1, -1, -1), theme::kAccent);
    }

private:
    double left_ = 1;
};

struct Pages {
    Q_DECLARE_TR_FUNCTIONS(stud::ui::SettingsPages)
};

QVBoxLayout* rows_of(QWidget* widget, QMargins margins, int spacing) {
    auto* rows = new QVBoxLayout(widget);
    rows->setContentsMargins(margins);
    rows->setSpacing(spacing);
    return rows;
}

QLabel* heading(const QString& text, double by, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * by);
    label->setFont(font);
    return label;
}

QScrollArea* scroll_area(QWidget* parent) {
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    return scroll;
}

// grid.css: Adwaita's clamp.
constexpr int kColumn = 760;

// A part of the settings and what stands right of it, when there is room for both.
class Beside : public QWidget {
public:
    // `content`: what has to fit.
    Beside(QWidget* content, QWidget* side, QWidget* parent) : QWidget(parent), content_(content), side_(side) {
        setAutoFillBackground(theme::legacy());
        auto* line = new QHBoxLayout(this);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(0);
    }
    void hold(QWidget* main) {
        auto* line = static_cast<QHBoxLayout*>(layout());
        line->insertWidget(0, main_ = main, 1);
        if (side_ == nullptr) return;
        side_->hide();
        line->addWidget(side_, 0, Qt::AlignTop);
        fit();
    }
    // So the window can be as narrow as without it.
    QSize minimumSizeHint() const override {
        return {main_->minimumSizeHint().width(), QWidget::minimumSizeHint().height()};
    }

protected:
    void resizeEvent(QResizeEvent*) override { fit(); }

private:
    void fit() {
        // On another page of the settings, it is that one's.
        if (side_ != nullptr && side_->parentWidget() == this) side_->setVisible(width() >= content_->minimumSizeHint().width() + side_->sizeHint().width());
    }

    QWidget* content_;
    QWidget* side_;
    QWidget* main_ = nullptr;
};
}

QWidget* SettingsPages::Category::holder() const { return deck != nullptr ? deck : tabs != nullptr ? static_cast<QWidget*>(tabs) : parts.front().scroll; }

SettingsPages::SettingsPages(std::function<QString()> transition, QWidget* parent) : QWidget(parent), transition_(std::move(transition)) {
    rows_of(this, {}, 0);
}

SettingsPages::~SettingsPages() = default;

std::vector<QVBoxLayout*> SettingsPages::add(const QString& title, const QIcon& icon, const QString& about, const QString& group,
                                             const QStringList& parts, bool front) {
    Category category{title, icon, about, group, parts.isEmpty() ? nullptr : new QTabWidget(this), {}};
    std::vector<QVBoxLayout*> layouts;
    for (const QString& name : parts.isEmpty() ? QStringList{title} : parts) {
        // Pages scroll instead of stretching the window.
        auto* scroll = scroll_area(this);
        auto* content = new QWidget();
        auto* centre = new QHBoxLayout(content);
        centre->setContentsMargins(16, 0, 12, 24);
        auto* column = new QWidget(content);
        auto* rows = new PageLayout(column);
        rows->setContentsMargins(0, 0, 0, 0);
        rows->setSpacing(14);
        centre->addStretch();
        centre->addWidget(column, 1000);
        centre->addStretch();
        scroll->setWidget(content);
        if (category.tabs != nullptr && !(front && category.parts.empty())) category.tabs->addTab(scroll, name);
        category.parts.push_back({name, scroll, content, column, rows});
        layouts.push_back(rows);
    }
    if (front) {
        category.deck = new QStackedWidget(this);
        category.deck->addWidget(category.parts.front().scroll);
        auto* page = new QWidget(category.deck);
        auto* rows = rows_of(page, {}, 12);
        auto* line = new QHBoxLayout();
        line->setContentsMargins(16, 0, 12, 0);
        line->setSpacing(14);
        auto* back = new QPushButton(mono_icon("go-previous", QStyle::SP_ArrowBack), title, page);
        connect(back, &QPushButton::clicked, this, [this] { open_parts(false); });
        line->addWidget(back);
        line->addWidget(category.heading = heading(QString(), 1.3, page));
        line->addStretch();
        rows->addLayout(line);
        rows->addWidget(category.tabs, 1);
        category.deck->addWidget(page);
    }
    category.holder()->hide();
    categories_.push_back(std::move(category));
    return layouts;
}

void SettingsPages::arrange(const QString& layout) {
    if (layout == layout_) return;
    if (layout_.isEmpty()) {
        for (const Category& category : categories_) {
            for (const Part& part : category.parts) grid_page(part.rows);
        }
    }
    layout_ = layout;
    // Before anything moves: a page losing the keyboard's focus scrolls its area.
    stack_ = nullptr;
    outer_ = nullptr;
    tabs_ = nullptr;
    // Every page back where it was made, then the old layout goes.
    for (Category& category : categories_) {
        category.button = nullptr;
        category.place = nullptr;
        category.rest = nullptr;
        for (Part& part : category.parts) {
            if (part.scroll->widget() != part.content) {
                part.scroll->setWidget(part.content);
                part.content->setAutoFillBackground(theme::legacy());
                part.content->show();
            }
            part.section = nullptr;
            if (part.side != nullptr) static_cast<Beside*>(part.page)->hold(part.scroll);
            part.content->setMinimumHeight(0);
            part.rows->set_two(layout == QLatin1String("tabs"));
            part.column->setMaximumWidth(part.rows->two() ? 2 * kColumn + PageLayout::kGap : kColumn);
        }
        category.holder()->hide();
        category.holder()->setParent(this);
    }
    delete chrome_;
    chrome_ = new QWidget(this);
    auto* names = new QButtonGroup(chrome_);
    names->setExclusive(layout != QLatin1String("folds"));
    const int count = int(categories_.size());
    const auto fill_stack = [this] {
        stack_ = new QStackedWidget(chrome_);
        for (const Category& category : categories_) stack_->addWidget(category.holder());
        return stack_;
    };
    if (layout == QLatin1String("page") || layout == QLatin1String("folds")) {
        const bool folds = layout == QLatin1String("folds");
        auto* line = new QHBoxLayout(chrome_);
        line->setContentsMargins(folds ? 0 : 20, 16, 0, 0);
        line->setSpacing(0);
        if (!folds) {
            auto* index = new QVBoxLayout();
            index->setSpacing(0);
            for (int i = 0; i < count; ++i) index->addWidget(nav(i, NavButton::Index, chrome_));
            index->addStretch();
            line->addLayout(index);
        }
        line->addWidget(long_page(chrome_, folds), 1);
    } else if (layout == QLatin1String("tabs")) {
        auto* rows = rows_of(chrome_, {}, 0);
        rows->addWidget(tab_bar(chrome_));
        auto* under = new QHBoxLayout();
        under->setContentsMargins(10, 16, 0, 0);
        under->addWidget(fill_stack());
        rows->addLayout(under, 1);
    } else if (layout == QLatin1String("tiles")) {
        stack_ = new QStackedWidget(chrome_);
        stack_->addWidget(home(stack_));
        for (const Category& category : categories_) {
            auto* page = new QWidget(stack_);
            auto* rows = rows_of(page, {}, 12);
            auto* line = new QHBoxLayout();
            line->setContentsMargins(16, 0, 12, 0);
            line->setSpacing(14);
            auto* back = new QPushButton(mono_icon("go-previous", QStyle::SP_ArrowBack), Pages::tr("All settings"), page);
            connect(back, &QPushButton::clicked, this, [this] { open(-1); });
            line->addWidget(back);
            line->addWidget(heading(category.title, 1.3, page));
            line->addStretch();
            rows->addLayout(line);
            rows->addWidget(category.holder(), 1);
            category.holder()->show();
            stack_->addWidget(page);
        }
        rows_of(chrome_, {0, 16, 0, 0}, 0)->addWidget(stack_);
        open_ = -1;
    } else {
        const bool grouped = layout == QLatin1String("grouped");
        auto* line = new QHBoxLayout(chrome_);
        line->setContentsMargins(grouped ? 0 : 16, grouped ? 0 : 16, 0, 0);
        line->setSpacing(8);
        if (grouped) {
            QWidget* side = sidebar(chrome_);
            line->addWidget(side);
            auto* right = new QVBoxLayout();
            right->setContentsMargins(0, 16, 0, 0);
            right->addWidget(fill_stack());
            line->addLayout(right, 1);
        } else {
            // The names down the left as outlined buttons.
            auto* column = new QVBoxLayout();
            column->setSpacing(6);
            for (int i = 0; i < count; ++i) {
                auto* button = new QPushButton(categories_[size_t(i)].icon, categories_[size_t(i)].title, chrome_);
                button->setCheckable(true);
                button->setProperty("gridCategory", true);
                button->setCursor(Qt::PointingHandCursor);
                names->addButton(button, i);
                column->addWidget(button);
            }
            column->addStretch();
            line->addLayout(column);
            line->addWidget(fill_stack(), 1);
        }
    }
    for (int i = 0; i < count; ++i) {
        if (NavButton* button = categories_[size_t(i)].button; button != nullptr && button->isCheckable()) names->addButton(button, i);
    }
    if (layout != QLatin1String("folds")) {
        connect(names, &QButtonGroup::idClicked, this, [this](int category) { open(category); });
    }
    if (layout != QLatin1String("tiles") && open_ < 0) open_ = 0;
    if (QAbstractButton* button = names->button(open_)) button->setChecked(true);
    this->layout()->addWidget(chrome_);
    chrome_->show();
    if (stack_ != nullptr) open(open_, true);
}

NavButton* SettingsPages::nav(int category, int look, QWidget* parent) {
    Category& of = categories_[size_t(category)];
    return of.button = new NavButton(NavButton::Look(look), of.title, of.icon, of.about, parent);
}

// The tabs, which scroll where they do not all fit, with an arrow at each end.
QWidget* SettingsPages::tab_bar(QWidget* parent) {
    auto* bar = new Surface(parent, Surface::Panel, Qt::BottomEdge);
    auto* line = new QHBoxLayout(bar);
    line->setContentsMargins(8, 0, 8, 1);
    line->setSpacing(4);
    tabs_ = scroll_area(bar);
    tabs_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tabs_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* all = new Surface(nullptr, Surface::Panel);
    auto* names = new QHBoxLayout(all);
    names->setContentsMargins(0, 0, 0, 0);
    names->setSpacing(0);
    for (int i = 0; i < int(categories_.size()); ++i) names->addWidget(nav(i, NavButton::Tab, all));
    tabs_->setWidget(all);
    all->setAutoFillBackground(theme::legacy());  // the window's own shows through
    tabs_->setFixedHeight(all->sizeHint().height());
    tabs_->viewport()->installEventFilter(this);
    QScrollBar* at = tabs_->horizontalScrollBar();
    const auto arrow = [&](const char* icon, QStyle::StandardPixmap fallback, const QString& name, int by) {
        auto* button = new QToolButton(bar);
        button->setIcon(mono_icon(icon, fallback));
        button->setToolTip(name);
        button->setAutoRepeat(true);
        const auto show = [button, at, by] {
            button->setVisible(at->maximum() > 0);
            button->setEnabled(by < 0 ? at->value() > 0 : at->value() < at->maximum());
        };
        // Queued: the range changes inside a layout pass, which a button shown then would miss.
        connect(at, &QScrollBar::rangeChanged, button, show, Qt::QueuedConnection);
        connect(at, &QScrollBar::valueChanged, button, show);
        // By a tab at a time.
        connect(button, &QToolButton::clicked, at, [this, at, by] { at->setValue(at->value() + by * categories_.front().button->width()); });
        button->hide();
        return button;
    };
    line->addWidget(arrow("go-previous", QStyle::SP_ArrowBack, Pages::tr("Previous tabs"), -1));
    line->addWidget(tabs_, 1);
    line->addWidget(arrow("go-next", QStyle::SP_ArrowForward, Pages::tr("Next tabs"), 1));
    return bar;
}

QWidget* SettingsPages::sidebar(QWidget* parent) {
    auto* panel = new Surface(parent, Surface::Panel, Qt::RightEdge);
    auto* rows = rows_of(panel, {12, 16, 13, 12}, 2);
    QLineEdit* field = search(panel);
    field->setMinimumWidth(0);
    rows->addWidget(field);
    QStringList groups;
    for (const Category& category : categories_) {
        if (!groups.contains(category.group)) groups.append(category.group);
    }
    for (const QString& group : groups) {
        auto* name = new QLabel(group, panel);
        name->setObjectName(QStringLiteral("gridNote"));
        name->setContentsMargins(12, 10, 0, 2);
        rows->addWidget(name);
        for (size_t i = 0; i < categories_.size(); ++i) {
            if (categories_[i].group == group) rows->addWidget(nav(int(i), NavButton::Flat, panel));
        }
    }
    rows->addStretch();
    panel->setFixedWidth(panel->fontMetrics().horizontalAdvance(QLatin1Char('0')) * 20);
    // A low window scrolls the names.
    auto* scroll = scroll_area(parent);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(panel);
    panel->setAutoFillBackground(theme::legacy());  // the window's own shows through
    scroll->setFixedWidth(panel->width());
    return scroll;
}

QWidget* SettingsPages::home(QWidget* parent) {
    auto* scroll = scroll_area(parent);
    auto* page = new QWidget();
    auto* rows = rows_of(page, {28, 0, 28, 20}, 18);
    auto* top = new QHBoxLayout();
    top->setSpacing(0);
    auto* cube = new CubeView(page);
    cube->setFixedSize(64, 64);
    top->addWidget(cube);
    top->addWidget(new LogoView(116, true, page));
    top->addStretch();
    top->addWidget(search(page));
    rows->addLayout(top);
    auto* tiles = new QGridLayout();
    tiles->setHorizontalSpacing(14);
    tiles->setVerticalSpacing(12);
    // About is the last, and goes under the others.
    const int last = int(categories_.size()) - 1;
    for (int i = 0; i < last; ++i) {
        auto* tile = nav(i, NavButton::Tile, page);
        connect(tile, &QAbstractButton::clicked, this, [this, i] { open(i); });
        tiles->addWidget(tile, i / 3, i % 3);
        tiles->setColumnStretch(i % 3, 1);
    }
    rows->addLayout(tiles);
    auto* foot = new QHBoxLayout();
    auto* version = new QLabel(Pages::tr("Version %1").arg(QString::fromLatin1(STUD_VERSION)), page);
    version->setObjectName(QStringLiteral("gridNote"));
    foot->addWidget(version, 1);
    auto* about = new QPushButton(categories_.back().title, page);
    connect(about, &QPushButton::clicked, this, [this, last] { open(last); });
    foot->addWidget(about);
    rows->addLayout(foot);
    rows->addStretch();
    scroll->setWidget(page);
    page->setAutoFillBackground(theme::legacy());  // the window's own shows through
    return scroll;
}

QWidget* SettingsPages::long_page(QWidget* parent, bool folds) {
    auto* side = new QWidget(parent);
    auto* rows = rows_of(side, {}, 12);
    // As wide as the cards are.
    const auto centred = [](QWidget* widget) {
        widget->setMaximumWidth(kColumn);
        auto* line = new QHBoxLayout();
        line->setContentsMargins(16, 0, 12, 0);
        line->addStretch();
        line->addWidget(widget, 1000);
        line->addStretch();
        return line;
    };
    rows->addLayout(centred(search(side)));
    outer_ = scroll_area(side);
    auto* all = new QWidget();
    auto* column = rows_of(all, {}, folds ? 10 : 12);
    for (size_t i = 0; i < categories_.size(); ++i) {
        Category& category = categories_[i];
        QWidget* body = all;
        QVBoxLayout* into = column;
        if (folds) {
            category.place = nav(int(i), NavButton::Fold, all);
            body = new QWidget(all);
            into = rows_of(body, {}, 12);
            body->setVisible(int(i) == open_);
            connect(category.button, &QAbstractButton::toggled, body, [this, i, body](bool on) {
                body->setVisible(on);
                if (on) open_ = int(i);
            });
        } else {
            category.place = heading(category.title, 1.5, all);
        }
        column->addLayout(centred(category.place));
        for (Part& part : category.parts) {
            const bool front = category.deck != nullptr && &part == &category.parts.front();
            if (category.deck != nullptr && !front && category.rest == nullptr) {
                category.rest = new QWidget(body);
                into->addWidget(category.rest);
                into = rows_of(category.rest, {}, 12);
                category.rest->setVisible(category.deck->currentIndex() > 0);
            }
            part.section = new QWidget(category.rest != nullptr ? category.rest : body);
            into->addWidget(part.section);
            auto* section = rows_of(part.section, {}, 12);
            auto* both = new Beside(part.content, part.side, part.section);
            section->addWidget(both);
            auto* own = new QWidget();
            auto* under = rows_of(own, {}, 12);
            if (category.tabs != nullptr && !front) under->addLayout(centred(heading(part.title, 1.15, own)));
            under->addWidget(part.scroll->takeWidget());
            both->hold(own);
            part.section->setVisible(part.there);
            part.content->setAutoFillBackground(theme::legacy());
            part.content->show();
        }
        if (folds) column->addWidget(body);
    }
    column->addStretch();
    outer_->setWidget(all);
    all->setAutoFillBackground(theme::legacy());  // the window's own shows through
    outer_->viewport()->installEventFilter(this);
    if (!folds) connect(outer_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { follow_scroll(); });
    rows->addWidget(outer_, 1);
    return side;
}

// A list takes the height there is, which on a page with everything is the window's.
bool SettingsPages::eventFilter(QObject* watched, QEvent* event) {
    if (outer_ != nullptr && watched == outer_->viewport() && event->type() == QEvent::Resize) {
        for (const Category& category : categories_) {
            for (const Part& part : category.parts) {
                if (part.rows->tall()) part.content->setMinimumHeight(outer_->viewport()->height());
            }
        }
    }
    if (tabs_ != nullptr && watched == tabs_->viewport() && event->type() == QEvent::Wheel) {
        const QPoint turned = static_cast<QWheelEvent*>(event)->angleDelta();
        QScrollBar* at = tabs_->horizontalScrollBar();
        at->setValue(at->value() - (turned.y() != 0 ? turned.y() : turned.x()));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

// The name of the page at the top is the one lit.
void SettingsPages::follow_scroll() {
    if (scrolling_ || outer_ == nullptr) return;
    const int top = outer_->verticalScrollBar()->value();
    for (int i = int(categories_.size()) - 1; i >= 0; --i) {
        const Category& category = categories_[size_t(i)];
        if (i > 0 && category.place->mapTo(outer_->widget(), QPoint()).y() > top + category.place->height()) continue;
        open_ = i;
        category.button->setChecked(true);
        return;
    }
}

void SettingsPages::open(int category, bool at_once) {
    open_ = category;
    if (tabs_ != nullptr) tabs_->ensureWidgetVisible(categories_[size_t(category)].button);
    if (stack_ != nullptr) {
        turn_page(stack_, layout_ == QLatin1String("tiles") ? category + 1 : category, at_once ? QStringLiteral("none") : transition_());
        return;
    }
    const Category& to = categories_[size_t(category)];
    if (layout_ == QLatin1String("folds")) to.button->setChecked(true);
    scrolling_ = true;
    outer_->verticalScrollBar()->setValue(to.place->mapTo(outer_->widget(), QPoint()).y());
    scrolling_ = false;
}

void SettingsPages::open_parts(bool on) {
    for (const Category& category : categories_) {
        if (category.deck == nullptr) continue;
        if (category.rest == nullptr) {
            turn_page(category.deck, on, transition_());
            continue;
        }
        category.deck->setCurrentIndex(on);
        category.rest->setVisible(on);
        if (!on) continue;
        // Once it is laid out.
        QTimer::singleShot(0, category.rest, [this, rest = category.rest] {
            outer_->verticalScrollBar()->setValue(rest->mapTo(outer_->widget(), QPoint()).y());
        });
    }
}

void SettingsPages::name_parts(const QString& heading) {
    for (const Category& category : categories_) {
        if (category.heading != nullptr) category.heading->setText(heading);
    }
}

void SettingsPages::limit_parts(const std::function<bool(int)>& there) {
    for (Category& category : categories_) {
        if (category.deck == nullptr) continue;
        const int before = category.tabs->currentIndex();
        for (size_t i = 1; i < category.parts.size(); ++i) {
            Part& part = category.parts[i];
            part.there = there(int(i));
            category.tabs->setTabVisible(int(i) - 1, part.there);
            if (part.section != nullptr) part.section->setVisible(part.there);
        }
        const auto first = std::ranges::find(category.parts.begin() + 1, category.parts.end(), true, &Part::there);
        category.tabs->setCurrentIndex(category.tabs->isTabVisible(before) || first == category.parts.end() ? before : int(first - category.parts.begin()) - 1);
    }
}

void SettingsPages::put_beside(const QVBoxLayout* rows, QWidget* side) {
    for (Category& category : categories_) {
        for (Part& part : category.parts) {
            if (part.rows != rows) continue;
            const int at = category.tabs->indexOf(part.scroll);
            category.tabs->removeTab(at);
            part.side = side;
            auto* page = new Beside(part.content, side, this);
            page->hold(part.scroll);
            part.page = page;
            part.scroll->show();
            category.tabs->insertTab(at, part.page, part.title);
            category.tabs->setCurrentIndex(0);
        }
    }
}

void SettingsPages::reveal(QWidget* widget, bool mark) {
    for (size_t i = 0; i < categories_.size(); ++i) {
        const Category& category = categories_[i];
        for (size_t j = 0; j < category.parts.size(); ++j) {
            const Part& part = category.parts[j];
            if (!part.content->isAncestorOf(widget)) continue;
            // Not for the theme in use: where the themes are instead.
            if (!part.there) return reveal(category.parts.front().content->findChild<QWidget*>(), false);
            if (category.button != nullptr && category.button->isCheckable()) category.button->setChecked(true);
            else if (auto* names = chrome_->findChild<QButtonGroup*>(); names != nullptr && names->button(int(i)) != nullptr) names->button(int(i))->setChecked(true);
            open(int(i), true);
            if (category.deck != nullptr) {
                category.deck->setCurrentIndex(j > 0);
                if (category.rest != nullptr) category.rest->setVisible(j > 0);
                if (j > 0) category.tabs->setCurrentIndex(int(j) - 1);
            } else if (category.tabs != nullptr) {
                category.tabs->setCurrentIndex(int(j));
            }
            // Once it is laid out where it is now.
            QTimer::singleShot(0, this, [this, mark, to = QPointer<QWidget>(widget), content = part.content, own = part.scroll] {
                if (to == nullptr) return;
                QScrollArea* scroll = outer_ != nullptr ? outer_ : own;
                scrolling_ = true;
                scroll->ensureWidgetVisible(to, 0, scroll->viewport()->height() / 3);
                scrolling_ = false;
                if (!mark) return;
                // A card's row, or the line of a form.
                QWidget* row = to->parentWidget();
                const QRect where = to->objectName() == QLatin1String("gridRowTitle")
                                        ? QRect(QPoint(), row->size())
                                        : QRect(8, to->y() - 8, row->width() - 16, to->height() + 16);
                new Mark(content, QRect(row->mapTo(content, where.topLeft()), where.size()));
            });
            return;
        }
    }
}

// Finds a setting by its name or by what is said of it, and goes to it.
QLineEdit* SettingsPages::search(QWidget* parent) {
    auto* field = new QLineEdit(parent);
    field->setPlaceholderText(Pages::tr("Search"));
    field->setAccessibleName(field->placeholderText());
    field->setClearButtonEnabled(true);
    field->addAction(mono_icon("edit-find", QStyle::SP_FileDialogContentsView), QLineEdit::LeadingPosition);
    field->setMinimumWidth(field->fontMetrics().horizontalAdvance(QLatin1Char('0')) * 24);
    constexpr int kWords = Qt::UserRole + 1, kWhere = Qt::UserRole + 2;
    auto* found = new QStandardItemModel(field);
    int widest = 0;
    const auto add = [&](const QString& name, const QString& about, const QString& page, QWidget* widget) {
        if (name.isEmpty()) return;
        auto* item = new QStandardItem(name + QStringLiteral("  (") + page + QLatin1Char(')'));
        item->setData(QString(name + QLatin1Char(' ') + page + QLatin1Char(' ') + about), kWords);
        item->setData(QVariant::fromValue(QPointer<QWidget>(widget)), kWhere);
        widest = std::max(widest, field->fontMetrics().horizontalAdvance(item->text()));
        found->appendRow(item);
    };
    for (const Category& category : categories_) {
        for (const Part& part : category.parts) {
            const QString page = category.tabs != nullptr && !(category.deck != nullptr && &part == &category.parts.front()) ? category.title + QStringLiteral(", ") + part.title : category.title;
            for (QLabel* label : part.content->findChildren<QLabel*>(QStringLiteral("gridRowTitle"))) {
                const auto* about = label->parentWidget()->findChild<QLabel*>(QStringLiteral("gridRowSubtitle"));
                add(label->text(), about != nullptr ? about->text() : QString(), page, label);
            }
            for (const QFormLayout* form : part.content->findChildren<QFormLayout*>()) {
                for (int i = 0; i < form->rowCount(); ++i) {
                    const QLayoutItem* item = form->itemAt(i, QFormLayout::LabelRole);
                    if (auto* label = item == nullptr ? nullptr : qobject_cast<QLabel*>(item->widget())) {
                        const QLayoutItem* what = form->itemAt(i, QFormLayout::FieldRole);
                        add(label->text(), what != nullptr && what->widget() != nullptr ? what->widget()->toolTip() : QString(), page, label);
                    }
                }
            }
            for (QCheckBox* box : part.content->findChildren<QCheckBox*>()) add(box->text(), box->toolTip(), page, box);
        }
    }
    auto* completer = new QCompleter(found, field);
    completer->setCompletionRole(kWords);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->popup()->setMinimumWidth(widest + 2 * theme::layout_unit());
    field->setCompleter(completer);
    const auto go = [this, field](const QModelIndex& at) {
        const auto widget = at.data(kWhere).value<QPointer<QWidget>>();
        // The field takes the name chosen after this.
        QTimer::singleShot(0, field, &QLineEdit::clear);
        if (widget != nullptr) reveal(widget, true);
    };
    connect(completer, qOverload<const QModelIndex&>(&QCompleter::activated), this, go);
    // Return takes the first.
    connect(field, &QLineEdit::returnPressed, this, [completer, field, go] {
        if (field->text().isEmpty() || !completer->setCurrentRow(0)) return;
        completer->popup()->hide();
        go(completer->currentIndex());
    });
    return field;
}

}
