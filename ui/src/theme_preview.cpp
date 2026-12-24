#include "theme_preview.h"

#include "backdrop.h"
#include "mono_icon.h"
#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace stud::ui::theme_preview {
namespace {

constexpr int kWide = 220, kFrameMs = 33;

struct Words {
    Q_DECLARE_TR_FUNCTIONS(stud::ui::ThemePreview)
};

// A drawing of a fixed height, again and again when it `moves`.
class Drawing : public QWidget {
public:
    Drawing(int high, bool moves, std::function<void(QPainter&, QWidget*)> draw, QWidget* parent) : QWidget(parent), draw_(std::move(draw)) {
        setFixedSize(kWide, high);
        if (!moves) return;
        auto* frames = new QTimer(this);
        connect(frames, &QTimer::timeout, this, [this] {
            if (isVisible()) update();
        });
        frames->start(kFrameMs);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        draw_(p, this);
    }

private:
    std::function<void(QPainter&, QWidget*)> draw_;
};

void bar_of(QPainter& p, const QRect& r) {
    p.save();
    p.setOpacity(theme::title_opacity() / 100.0);
    p.fillRect(r, theme::brush_of(theme::kBar, r));
    p.restore();
    p.setPen(theme::kAccent);
    p.setFont(theme::mono_font(12));
    p.drawText(r, Qt::AlignCenter, QStringLiteral("Stud"));
    if (theme::outlines()) theme::line(&p, r.left(), r.bottom(), r.width(), theme::kLine);
}

}

QWidget* pane(QWidget* parent) {
    auto* made = new QWidget(parent);
    auto* rows = new QVBoxLayout(made);
    rows->setContentsMargins(4, 0, 8, 12);
    rows->setSpacing(12);
    auto* title = new QLabel(Words::tr("Preview"), made);
    title->setObjectName(QStringLiteral("gridSection"));
    rows->addWidget(title);
    return made;
}

QBoxLayout* rows_in(QWidget* pane) { return static_cast<QBoxLayout*>(pane->layout()); }

QWidget* fonts_and_icons(QWidget* parent) {
    return new Drawing(190, false, [](QPainter& p, QWidget* on) {
        const QRect r = on->rect().adjusted(0, 0, -1, -1);
        theme::fill(&p, r, theme::brush_of(theme::kPanel, r).color());
        theme::outline(&p, r, theme::kOutline);
        const QRect in = r.adjusted(14, 12, -14, -12);
        p.setPen(theme::kAccent);
        p.setFont(theme::mono_font(20));
        p.drawText(in, Qt::AlignLeft | Qt::AlignTop, QStringLiteral("Stud"));
        QFont font = on->font();
        p.setPen(theme::kText);
        p.setFont(font);
        p.drawText(in.adjusted(0, 34, 0, 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, Words::tr("Built stud by stud!"));
        p.setPen(theme::kSecondary);
        p.drawText(in.adjusted(0, 60, 0, 0), Qt::AlignLeft | Qt::AlignTop, QStringLiteral("AaBbCc 0123456789"));
        constexpr int kSide = 22, kAcross = 5;
        int at = 0;
        for (const char* name : {"general", "themes", "roblox", "history", "fflags", "studio", "debug"}) {
            const QIcon icon = mono_resource_icon(QStringLiteral(":/icons/%1.png").arg(QLatin1String(name)));
            icon.paint(&p, QRect(in.left() + at % kAcross * (kSide + 16), in.top() + 96 + at / kAcross * (kSide + 12), kSide, kSide));
            ++at;
        }
    }, parent);
}

QWidget* background(QWidget* parent) {
    return new Drawing(260, true, [](QPainter& p, QWidget* on) {
        const QRect r = on->rect();
        // What is behind a window that can be seen through.
        p.fillRect(r, Qt::black);
        theme::paint_background(&p, r);
        backdrop::paint(&p, on, r);
        p.setPen(theme::kOutline);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }, parent);
}

QWidget* colours(QWidget* parent) {
    return new Drawing(300, false, [](QPainter& p, QWidget* on) {
        const QRect r = on->rect();
        const auto fill = [&p](const QRect& at, const QColor& colour) { p.fillRect(at, theme::brush_of(colour, at)); };
        fill(r, theme::kWindow);
        const auto all = theme::elements();
        const auto of = [&all](const char* key) -> const QColor& { return *std::ranges::find(all, QLatin1String(key), &theme::Element::key)->colour; };
        const QRect bar(r.left(), r.top(), r.width(), 24);
        fill(bar, theme::kBar);
        p.setPen(theme::kAccent);
        p.setFont(theme::mono_font(12));
        p.drawText(bar, Qt::AlignCenter, QStringLiteral("Stud"));
        const QRect card = r.adjusted(12, 36, -12, -12);
        theme::shadow(&p, card, 5);
        fill(card, theme::kPanel);
        p.setFont(on->font());
        int y = card.top() + 8;
        const int high = p.fontMetrics().height() + 4;
        const auto say = [&](const QString& text, const QColor& colour) {
            p.setPen(colour);
            p.drawText(QRect(card.left() + 12, y, card.width() - 24, high), Qt::AlignLeft | Qt::AlignVCenter, text);
            y += high;
        };
        say(Words::tr("Text"), theme::kText);
        say(Words::tr("Secondary text"), theme::kSecondary);
        say(Words::tr("Muted text"), theme::kMuted);
        y += 4;
        p.fillRect(QRect(card.left(), y, card.width(), 1), theme::kLine);
        y += 10;
        const auto box = [&](int x, int wide, const QColor& face, const QColor& text, const QString& name) {
            const QRect at(card.left() + x, y, wide, 28);
            fill(at, face);
            p.setPen(theme::kOutline);
            p.drawRect(at.adjusted(0, 0, -1, -1));
            p.setPen(text);
            p.drawText(at, Qt::AlignCenter, p.fontMetrics().elidedText(name, Qt::ElideRight, wide - 6));
        };
        const int half = (card.width() - 32) / 2;
        box(12, half, theme::kRaised, theme::kText, Words::tr("Button"));
        box(20 + half, half, theme::kAccent, theme::on_accent(), Words::tr("Accent"));
        y += 38;
        box(12, card.width() - 24, of("fields"), theme::kMuted, Words::tr("Field"));
        y += 38;
        box(12, card.width() - 24, of("selection"), theme::kText, Words::tr("Selected"));
        y += 38;
        box(12, card.width() - 24, theme::kMenu, theme::kText, Words::tr("Menu"));
        p.setPen(theme::kOutline);
        p.drawRect(card.adjusted(0, 0, -1, -1));
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }, parent);
}

QWidget* elements(QWidget* parent) {
    auto* made = new QWidget(parent);
    made->setFixedWidth(kWide);
    auto* rows = new QVBoxLayout(made);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(14);
    auto* button = new QPushButton(Words::tr("Button"), made);
    rows->addWidget(button);
    auto* switches = new QHBoxLayout();
    for (const bool on : {true, false}) {
        auto* box = new QCheckBox(made);
        box->setChecked(on);
        box->setAccessibleName(Words::tr("Switch"));
        switches->addWidget(box);
    }
    switches->addStretch();
    rows->addLayout(switches);
    auto* slider = new QSlider(Qt::Horizontal, made);
    slider->setRange(0, 100);
    slider->setValue(60);
    slider->setAccessibleName(Words::tr("Slider"));
    rows->addWidget(slider);
    auto* progress = new QProgressBar(made);
    progress->setRange(0, 0);
    progress->setTextVisible(false);
    progress->setFixedHeight(theme::layout_unit() / 2);
    rows->addWidget(progress);
    auto* choice = new QComboBox(made);
    choice->addItems({Words::tr("Dropdown"), QStringLiteral("Stud")});
    rows->addWidget(choice);
    auto* number = new QSpinBox(made);
    number->setAccessibleName(Words::tr("Number"));
    number->setValue(16);
    rows->addWidget(number);
    auto* scroll = new QScrollBar(Qt::Horizontal, made);
    scroll->setRange(0, 100);
    scroll->setPageStep(60);
    scroll->setValue(30);
    rows->addWidget(scroll);
    return made;
}

QWidget* window(QWidget* parent) {
    return new Drawing(230, true, [](QPainter& p, QWidget* on) {
        const QRect r = on->rect();
        // A desktop behind it, for what can be seen through.
        QLinearGradient desktop(r.topLeft(), r.bottomRight());
        desktop.setColorAt(0, QColor(0x3b, 0x5b, 0x8c));
        desktop.setColorAt(1, QColor(0x8c, 0x4a, 0x6e));
        p.fillRect(r, desktop);
        const QRect face = r.adjusted(14, 14, -18, -18);
        p.setRenderHint(QPainter::Antialiasing);
        const double corner = std::min<double>(theme::window_radius(), std::min(face.width(), face.height()) / 2.0);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(face), corner, corner);
        p.save();
        p.setClipPath(shape);
        theme::paint_background(&p, face);
        const QRect bar(face.left(), face.top(), face.width(), theme::compact_title() ? 24 : 34);
        bar_of(p, bar);
        p.setPen(Qt::NoPen);
        int x = bar.right() - 14;
        for (const auto which : {theme::TitleButton::Close, theme::TitleButton::Maximise, theme::TitleButton::Minimise}) {
            p.setBrush(theme::compact_title() ? theme::title_button(which) : theme::kSecondary);
            const QRectF at(x - 5, bar.center().y() - 4, 9, 9);
            theme::compact_title() ? p.drawEllipse(at) : p.drawRect(at.adjusted(1, 1, -1, -1));
            x -= 18;
        }
        const QRect card(face.left() + 18, bar.bottom() + 20, face.width() - 36, face.bottom() - bar.bottom() - 44);
        theme::shadow(&p, card, 5);
        theme::fill(&p, card, theme::kPanel);
        theme::outline(&p, card, theme::kOutline);
        p.restore();
        if (theme::outlines()) {
            p.setPen(theme::kOutline);
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(face).adjusted(0.5, 0.5, -0.5, -0.5), corner, corner);
        }
        backdrop::paint_border(&p, face, corner);
    }, parent);
}

Picture::Picture(const QString& name, std::function<std::unique_ptr<QWidget>()> make, QWidget* parent) : QWidget(parent), make_(std::move(make)) {
    setFixedSize(kWide, kWide * 2 / 3);
    setAccessibleName(name);
    setToolTip(name);
    renewing_.setSingleShot(true);
    renewing_.setInterval(150);
    connect(&renewing_, &QTimer::timeout, this, [this] {
        if (!isVisible()) return;
        window_ = make_();
        take();
        // Its screenshots are read on another thread.
        retaking_.start();
    });
    retaking_.setSingleShot(true);
    retaking_.setInterval(600);
    connect(&retaking_, &QTimer::timeout, this, [this] {
        take();
        window_.reset();
    });
}

void Picture::renew() { renewing_.start(); }

void Picture::showEvent(QShowEvent*) { renew(); }

void Picture::take() {
    if (window_ == nullptr) return;
    picture_ = window_->grab();
    const double wide = kWide, high = wide * picture_.height() / std::max(1, picture_.width());
    // As wide as the pane, but no higher than wide.
    const QSize size = high <= wide ? QSize(kWide, qRound(high)) : QSize(qRound(wide * wide / high), kWide);
    picture_ = picture_.scaled(size * devicePixelRatioF(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    picture_.setDevicePixelRatio(devicePixelRatioF());
    setFixedSize(kWide, size.height());
    update();
}

void Picture::paintEvent(QPaintEvent*) {
    if (picture_.isNull()) return;
    QPainter p(this);
    const QSize size = picture_.deviceIndependentSize().toSize();
    const QRect at(QPoint((width() - size.width()) / 2, 0), size);
    p.drawPixmap(at, picture_);
    p.setPen(theme::kOutline);
    p.drawRect(at.adjusted(0, 0, -1, -1));
}

}
