#include "theme_gallery.h"

#include "backdrop.h"
#include "mono_icon.h"

#include <QAbstractButton>
#include <QGridLayout>
#include <QImageReader>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QLineEdit>
#include <QShortcut>
#include <QToolButton>

#include <algorithm>

namespace stud::ui {

namespace {

constexpr int kColumns = 3, kShadow = 5, kPadding = 12, kPreview = 88, kButton = 30, kTick = 18;

class Tick : public QAbstractButton {
public:
    Tick(bool on, QWidget* parent) : QAbstractButton(parent) {
        setCheckable(true);
        setChecked(on);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        setToolTip(ThemeGallery::tr("Select"));
        setAccessibleName(toolTip());
        resize(kTick, kTick);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        theme::tick_box(&p, rect(), isChecked(), hasFocus() ? 1.0 : theme::hovered(this));
        if (hasFocus()) theme::outline(&p, rect(), theme::kAccent);
    }
};

// A theme's name, which a click makes a field to rename it in.
class Name : public QAbstractButton {
public:
    Name(const QString& name, std::function<void(const QString&)> renamed, QWidget* parent) : QAbstractButton(parent), renamed_(std::move(renamed)) {
        setText(name);
        QFont bold = font();
        bold.setBold(true);
        setFont(bold);
        if (renamed_ == nullptr) {
            setAttribute(Qt::WA_TransparentForMouseEvents);
            setFocusPolicy(Qt::NoFocus);
            return;
        }
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::IBeamCursor);
        setToolTip(ThemeGallery::tr("Rename"));
        connect(this, &QAbstractButton::clicked, this, &Name::edit);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, width());
        p.setPen(theme::kText);
        p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, shown);
        const double hot = renamed_ == nullptr ? 0 : hasFocus() ? 1 : theme::hovered(this);
        if (hot <= 0) return;
        p.setOpacity(hot);
        p.fillRect(QRect(0, height() - 1, fontMetrics().horizontalAdvance(shown), 1), theme::kAccent);
    }

private:
    void edit() {
        auto* field = new QLineEdit(text(), parentWidget());
        const int high = field->sizeHint().height();
        field->setGeometry(x() - 6, y() + (height() - high) / 2, width() + 12, high);
        field->setAccessibleName(toolTip());
        field->selectAll();
        field->show();
        field->setFocus();
        auto* leave = new QShortcut(QKeySequence(Qt::Key_Escape), field, nullptr, nullptr, Qt::WidgetShortcut);
        connect(leave, &QShortcut::activated, field, [field] {
            field->disconnect();
            field->deleteLater();
        });
        connect(field, &QLineEdit::editingFinished, this, [this, field] {
            field->disconnect();
            field->hide();
            field->deleteLater();
            const QString name = field->text().simplified();
            if (!name.isEmpty() && name != text()) renamed_(name);
        });
    }

    std::function<void(const QString&)> renamed_;
};

class ThemeCard : public QAbstractButton {
public:
    // Without an item, the place to add one.
    ThemeCard(const ThemeGallery::Item* item, bool worn, QWidget* parent) : QAbstractButton(parent), add_(item == nullptr), worn_(worn) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        if (add_) {
            setText(ThemeGallery::tr("Add a theme"));
            return;
        }
        about_ = worn ? ThemeGallery::tr("In use") : item->author;
        setAccessibleName(item->name);
        setAccessibleDescription(about_);
        shades_ = item->shades;
        lines_ = item->grid;
        if (item->background.isEmpty()) return;
        QImageReader reader(item->background);
        // As large as a card gets, not as the picture is.
        if (reader.size().isValid()) reader.setScaledSize(reader.size().scaled(QSize(4 * kPreview, 4 * kPreview), Qt::KeepAspectRatioByExpanding));
        picture_ = QPixmap::fromImageReader(&reader);
    }

    // What is on the card besides the picture.
    void hold(Name* name, Tick* tick, const QList<QToolButton*>& buttons) {
        name_ = name;
        tick_ = tick;
        buttons_ = buttons;
    }

    QSize sizeHint() const override { return {3 * kPreview, 3 * kPadding + kPreview + 2 * fontMetrics().height() + kShadow}; }

protected:
    void resizeEvent(QResizeEvent*) override {
        if (name_ == nullptr) return;
        int right = width() - kShadow - kPadding;
        const int bottom = height() - kShadow - kPadding + 2;
        for (auto button = buttons_.rbegin(); button != buttons_.rend(); ++button) {
            (*button)->setGeometry(right - kButton, bottom - kButton, kButton, kButton);
            right -= kButton + 4;
        }
        words_ = QRect(kPadding, 2 * kPadding + kPreview - 2, right - kPadding, fontMetrics().height());
        name_->setGeometry(words_);
        if (tick_ != nullptr) tick_->move(kPadding + 6, kPadding + 6);
    }
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        const double hot = isDown() ? 1.0 : theme::hovered(this);
        const QRect face = rect().adjusted(0, 0, -kShadow, -kShadow);
        if (add_) {
            p.setRenderHint(QPainter::Antialiasing);
            QPen dashes(hasFocus() ? theme::kAccent : theme::blend(theme::kOutline, theme::kAccent, hot), 1, Qt::DashLine);
            p.setPen(dashes);
            p.drawRoundedRect(QRectF(face).adjusted(0.5, 0.5, -0.5, -0.5), theme::element_radius(), theme::element_radius());
            p.setPen(theme::blend(theme::kSecondary, theme::kText, hot));
            const int line = fontMetrics().height(), arm = line / 2;
            const QPoint middle = face.center() - QPoint(0, line);
            p.drawLine(middle - QPoint(arm, 0), middle + QPoint(arm, 0));
            p.drawLine(middle - QPoint(0, arm), middle + QPoint(0, arm));
            p.drawText(QRect(face.left(), middle.y() + line, face.width(), line), Qt::AlignCenter, text());
            return;
        }
        theme::mark_shadow_surface(this);
        if (!theme::cast_shadow(this, face, kShadow)) theme::shadow(&p, face, kShadow);
        theme::paint_hover(&p, face, theme::kRaised, hot, theme::kPanel);
        backdrop::mark_solid(this, theme::brush_of(theme::kPanel, face).isOpaque() && hot <= 0 ? face : QRect(), theme::element_radius());
        theme::paint_shadows(&p, this, event->rect());
        const QRect preview(kPadding, kPadding, face.width() - 2 * kPadding, kPreview);
        draw_window(&p, preview);
        p.setPen(worn_ ? theme::kAccent : theme::kSecondary);
        p.drawText(words_.translated(0, words_.height()), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(about_, Qt::ElideRight, words_.width()));
        theme::outline(&p, face, worn_ || hasFocus() ? theme::kAccent : theme::blend(theme::kOutline, theme::kAccent, hot));
    }

private:
    // A small window of Stud's: its title bar, a card with text on it and a button.
    void draw_window(QPainter* p, const QRect& r) const {
        p->save();
        p->setClipRect(r);
        p->fillRect(r, shades_.page);
        if (!picture_.isNull()) {
            const QSize size = picture_.size().scaled(r.size(), Qt::KeepAspectRatioByExpanding);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawPixmap(QRect(r.center() - QPoint(size.width() / 2, size.height() / 2), size), picture_);
        } else if (lines_) {
            for (int x = r.left() + 11; x <= r.right(); x += 12) p->fillRect(QRect(x, r.top(), 1, r.height()), shades_.grid);
            for (int y = r.top() + 11; y <= r.bottom(); y += 12) p->fillRect(QRect(r.left(), y, r.width(), 1), shades_.grid);
        }
        p->fillRect(QRect(r.left(), r.top(), r.width(), 12), shades_.bar);
        const QRect card = r.adjusted(14, 24, -14, -12);
        p->fillRect(card, shades_.panel);
        p->setPen(shades_.outline);
        p->drawRect(card.adjusted(0, 0, -1, -1));
        p->fillRect(QRect(card.left() + 8, card.top() + 9, card.width() / 2, 4), shades_.text);
        QColor quiet = shades_.text;
        quiet.setAlphaF(0.5f);
        p->fillRect(QRect(card.left() + 8, card.top() + 18, card.width() / 3, 3), quiet);
        p->fillRect(QRect(card.left() + 8, card.bottom() - 16, card.width() / 4, 10), shades_.button);
        p->fillRect(QRect(card.right() - 8 - card.width() / 4, card.bottom() - 16, card.width() / 4, 10), shades_.accent);
        p->setPen(theme::kOutline);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
    }

    bool add_, worn_ = false, lines_ = false;
    QString about_;
    theme::Shades shades_;
    QPixmap picture_;
    Name* name_ = nullptr;
    Tick* tick_ = nullptr;
    QList<QToolButton*> buttons_;
    QRect words_;
};

}

ThemeGallery::ThemeGallery(Actions actions, QWidget* parent) : QWidget(parent), actions_(std::move(actions)), grid_(new QGridLayout(this)) {
    grid_->setContentsMargins(0, 0, 0, 0);
    grid_->setSpacing(kPadding);
    for (int i = 0; i < kColumns; ++i) grid_->setColumnStretch(i, 1);
}

void ThemeGallery::set(const std::vector<Item>& items, const QString& worn) {
    while (QLayoutItem* old = grid_->takeAt(0)) {
        // The one clicked may be what asked for this.
        old->widget()->hide();
        old->widget()->deleteLater();
        delete old;
    }
    const auto place = [this](ThemeCard* card) {
        const int at = grid_->count();
        grid_->addWidget(card, at / kColumns, at % kColumns);
    };
    selection_.removeIf([&items](const QString& id) { return std::ranges::none_of(items, [&id](const Item& item) { return item.id == id; }); });
    for (const Item& item : items) {
        auto* card = new ThemeCard(&item, item.id == worn, this);
        const QString id = item.id;
        if (id != worn) connect(card, &QAbstractButton::clicked, this, [this, id] { actions_.wear(id); });
        Tick* tick = nullptr;
        if (item.kind != Kind::Legacy) {
            tick = new Tick(selection_.contains(id), card);
            connect(tick, &QAbstractButton::toggled, this, [this, id](bool on) {
                on ? selection_.append(id) : void(selection_.removeAll(id));
                actions_.selected();
            });
        }
        auto* name = new Name(item.name, item.kind == Kind::Legacy ? nullptr : std::function<void(const QString&)>([this, id](const QString& to) { actions_.rename(id, to); }), card);
        QList<QToolButton*> buttons;
        const auto button = [&](const char* icon, QStyle::StandardPixmap fallback, const QString& tip, const std::function<void(const QString&)>& action) {
            auto* made = new QToolButton(card);
            made->setIcon(mono_icon(icon, fallback));
            made->setToolTip(tip);
            made->setAccessibleName(tip);
            connect(made, &QToolButton::clicked, this, [action, id] { action(id); });
            buttons.append(made);
        };
        if (item.kind != Kind::Legacy) button("edit-copy", QStyle::SP_FileIcon, tr("Duplicate"), actions_.duplicate);
        if (item.kind != Kind::Installed) button("document-edit", QStyle::SP_FileDialogDetailedView, tr("Edit"), actions_.edit);
        card->hold(name, tick, buttons);
        place(card);
    }
    auto* add = new ThemeCard(nullptr, false, this);
    connect(add, &QAbstractButton::clicked, this, [this, add] { actions_.add(add); });
    place(add);
    actions_.selected();
}

// Nothing stays selected where it can't be seen.
void ThemeGallery::hideEvent(QHideEvent* event) {
    if (event->spontaneous() || selection_.isEmpty()) return;
    for (QAbstractButton* button : findChildren<QAbstractButton*>()) {
        if (button->isCheckable()) button->setChecked(false);
    }
}

}
