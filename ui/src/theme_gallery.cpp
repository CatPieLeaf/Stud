#include "theme_gallery.h"

#include "backdrop.h"
#include "mono_icon.h"

#include <QAbstractButton>
#include <QGridLayout>
#include <QImageReader>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>

namespace stud::ui {

namespace {

constexpr int kColumns = 3, kShadow = 5, kPadding = 12, kPreview = 88;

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
        setText(item->name);
        about_ = worn ? ThemeGallery::tr("In use") : item->author;
        setAccessibleDescription(about_);
        shades_ = theme::shades_of(item->look);
        lines_ = item->look.grid;
        if (item->look.background.isEmpty()) return;
        QImageReader reader(item->look.background);
        // As large as a card gets, not as the picture is.
        if (reader.size().isValid()) reader.setScaledSize(reader.size().scaled(QSize(4 * kPreview, 4 * kPreview), Qt::KeepAspectRatioByExpanding));
        picture_ = QPixmap::fromImageReader(&reader);
    }

    QSize sizeHint() const override { return {3 * kPreview, 3 * kPadding + kPreview + 2 * fontMetrics().height() + kShadow}; }

protected:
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
        const int line = fontMetrics().height();
        QRect row(kPadding, preview.bottom() + 1 + kPadding - 2, preview.width(), line);
        QFont bold = font();
        bold.setBold(true);
        p.setFont(bold);
        p.setPen(theme::kText);
        p.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(bold).elidedText(text(), Qt::ElideRight, row.width()));
        p.setFont(font());
        p.setPen(worn_ ? theme::kAccent : theme::kSecondary);
        p.drawText(row.translated(0, line), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(about_, Qt::ElideRight, row.width()));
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
};

}

ThemeGallery::ThemeGallery(std::function<void(const QString&)> chosen, std::function<void(QWidget*)> add, QWidget* parent)
    : QWidget(parent), chosen_(std::move(chosen)), add_(std::move(add)), grid_(new QGridLayout(this)) {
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
    for (const Item& item : items) {
        auto* card = new ThemeCard(&item, item.id == worn, this);
        if (item.id != worn) connect(card, &QAbstractButton::clicked, this, [this, id = item.id] { chosen_(id); });
        place(card);
    }
    auto* add = new ThemeCard(nullptr, false, this);
    connect(add, &QAbstractButton::clicked, this, [this, add] { add_(add); });
    place(add);
}

}
