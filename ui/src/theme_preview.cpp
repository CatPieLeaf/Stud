#include "theme_preview.h"

#include "backdrop.h"
#include "carousel.h"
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
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <vector>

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
        p.drawRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5));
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
            p.drawRect(QRectF(at).adjusted(0.5, 0.5, -0.5, -0.5));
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
        p.drawRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5));
        p.drawRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5));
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
        theme::window_shadow(&p, face, corner, theme::window_shadow_reach());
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

namespace {

struct Shape {
    // Page is a panel, Shot where the screenshots are, Quiet a line of lesser text.
    enum Kind { Cube, Title, Button, Page, Shot, Text, Quiet, Bar, Studs, Ring } kind;
    int x, y, wide, high;
};
struct Design {
    const char* name;
    QSize size;
    std::vector<Shape> shapes;  // where they are on the real one, in its pixels
};

const Design& design_of(const std::string& name) {
    using enum Shape::Kind;
    static const std::vector<Design> all = {
        // The welcome screens.
        {"compact", {440, 280}, {{Cube, 90, 24, 90, 90}, {Title, 196, 48, 150, 42}, {Quiet, 150, 130, 140, 10}, {Button, 24, 160, 190, 48}, {Button, 226, 160, 190, 48}, {Button, 24, 224, 300, 34}, {Button, 336, 224, 34, 34}, {Button, 382, 224, 34, 34}}},
        {"large-sidebar", {960, 596}, {{Page, 0, 0, 268, 596}, {Cube, 80, 20, 108, 108}, {Title, 54, 140, 160, 40}, {Button, 24, 200, 220, 56}, {Button, 24, 268, 220, 56}, {Button, 24, 336, 44, 44}, {Text, 24, 500, 170, 12}, {Quiet, 24, 550, 90, 12}, {Button, 162, 540, 36, 36}, {Button, 208, 540, 36, 36},
                                       {Shot, 292, 24, 645, 350}, {Page, 292, 374, 645, 50}, {Text, 312, 392, 130, 12}, {Page, 292, 440, 360, 136}, {Text, 312, 460, 160, 14}, {Quiet, 312, 494, 300, 10}, {Quiet, 312, 520, 270, 10}, {Quiet, 312, 546, 290, 10}, {Page, 668, 440, 269, 136}, {Text, 688, 462, 90, 22}, {Quiet, 688, 496, 130, 10}, {Text, 688, 530, 110, 18}}},
        {"large-banner", {960, 596}, {{Shot, 0, 0, 960, 356}, {Cube, 32, 214, 130, 130}, {Title, 178, 260, 190, 56}, {Button, 856, 16, 36, 36}, {Button, 904, 16, 36, 36}, {Button, 32, 380, 400, 64}, {Button, 448, 380, 400, 64}, {Button, 864, 380, 64, 64},
                                      {Text, 32, 468, 180, 14}, {Quiet, 32, 496, 330, 10}, {Quiet, 32, 520, 300, 10}, {Text, 440, 468, 110, 22}, {Quiet, 440, 500, 140, 10}, {Text, 700, 468, 110, 22}, {Quiet, 700, 500, 140, 10}, {Quiet, 32, 562, 240, 10}, {Quiet, 820, 562, 108, 10}}},
        {"large-tiles", {960, 596}, {{Cube, 36, 20, 84, 84}, {Title, 134, 44, 130, 38}, {Button, 842, 44, 36, 36}, {Button, 888, 44, 36, 36}, {Button, 36, 122, 432, 214}, {Cube, 212, 146, 80, 80}, {Text, 182, 252, 140, 16}, {Button, 492, 122, 432, 214}, {Cube, 668, 146, 80, 80}, {Text, 638, 252, 140, 16},
                                     {Page, 36, 352, 888, 172}, {Text, 56, 372, 150, 14}, {Quiet, 56, 404, 280, 10}, {Quiet, 56, 430, 250, 10}, {Text, 420, 372, 110, 22}, {Quiet, 420, 406, 150, 10}, {Shot, 674, 353, 249, 170}, {Quiet, 36, 552, 110, 10}, {Quiet, 370, 552, 220, 10}, {Button, 804, 538, 120, 40}}},
        {"medium-split", {640, 396}, {{Cube, 90, 70, 140, 140}, {Title, 60, 224, 200, 58}, {Page, 320, 0, 320, 358}, {Button, 348, 70, 264, 60}, {Button, 348, 142, 264, 60}, {Button, 567, 214, 45, 45}, {Quiet, 348, 288, 90, 10}, {Button, 530, 276, 36, 36}, {Button, 576, 276, 36, 36}, {Page, 0, 358, 640, 38}, {Quiet, 28, 372, 200, 10}}},
        {"medium-banner", {640, 376}, {{Shot, 0, 0, 640, 216}, {Cube, 24, 114, 90, 90}, {Title, 126, 144, 140, 42}, {Button, 538, 16, 36, 36}, {Button, 584, 16, 36, 36}, {Button, 24, 234, 253, 54}, {Button, 293, 234, 253, 54}, {Button, 562, 234, 54, 54}, {Quiet, 24, 308, 230, 10}, {Text, 24, 338, 170, 14}, {Quiet, 510, 340, 106, 10}}},
        {"medium-tiles", {640, 376}, {{Cube, 28, 16, 68, 68}, {Title, 108, 34, 110, 34}, {Button, 530, 32, 36, 36}, {Button, 576, 32, 36, 36}, {Button, 28, 100, 282, 168}, {Cube, 137, 122, 64, 64}, {Text, 109, 220, 120, 14}, {Button, 330, 100, 282, 168}, {Cube, 439, 122, 64, 64}, {Text, 411, 220, 120, 14}, {Quiet, 28, 330, 220, 10}, {Button, 492, 316, 120, 40}}},
        {"medium-list", {640, 428}, {{Cube, 28, 14, 62, 62}, {Title, 102, 30, 104, 32}, {Quiet, 506, 40, 106, 10}, {Page, 28, 92, 584, 262}, {Cube, 46, 106, 36, 36}, {Text, 100, 110, 130, 12}, {Quiet, 100, 130, 190, 9}, {Cube, 46, 171, 36, 36}, {Text, 100, 175, 130, 12}, {Quiet, 100, 195, 170, 9},
                                     {Button, 50, 240, 28, 28}, {Text, 100, 240, 80, 12}, {Quiet, 100, 260, 230, 9}, {Button, 50, 305, 28, 28}, {Text, 100, 305, 110, 12}, {Quiet, 100, 325, 90, 9}, {Quiet, 28, 392, 220, 10}}},
        {"small-tower", {300, 440}, {{Cube, 100, 20, 100, 100}, {Title, 75, 132, 150, 44}, {Button, 28, 204, 244, 48}, {Button, 28, 264, 244, 48}, {Button, 28, 324, 144, 40}, {Button, 182, 324, 40, 40}, {Button, 232, 324, 40, 40}, {Quiet, 28, 400, 180, 10}}},
        {"small-card", {440, 240}, {{Cube, 24, 14, 92, 92}, {Title, 130, 42, 144, 44}, {Button, 24, 124, 189, 48}, {Button, 227, 124, 189, 48}, {Quiet, 24, 202, 190, 10}, {Button, 288, 188, 36, 36}, {Button, 334, 188, 36, 36}, {Button, 380, 188, 36, 36}}},
        {"small-strip", {620, 104}, {{Cube, 16, 18, 68, 68}, {Title, 96, 36, 110, 34}, {Button, 280, 28, 126, 48}, {Button, 418, 28, 122, 48}, {Button, 552, 28, 48, 48}}},
        {"small-tiles", {360, 276}, {{Cube, 22, 12, 52, 52}, {Title, 84, 26, 84, 26}, {Button, 256, 20, 36, 36}, {Button, 302, 20, 36, 36}, {Button, 22, 82, 151, 124}, {Cube, 72, 98, 50, 50}, {Text, 62, 170, 70, 12}, {Button, 187, 82, 151, 124}, {Cube, 237, 98, 50, 50}, {Text, 227, 170, 70, 12}, {Quiet, 90, 236, 180, 10}}},
        {"small-side", {420, 196}, {{Cube, 46, 26, 92, 92}, {Title, 28, 126, 128, 38}, {Page, 184, 0, 236, 196}, {Button, 204, 24, 196, 46}, {Button, 204, 82, 196, 46}, {Button, 366, 140, 34, 34}}},
        // The loading screens.
        {"square", {360, 290}, {{Cube, 118, 24, 124, 124}, {Text, 110, 172, 140, 12}, {Bar, 20, 206, 320, 10}, {Button, 140, 236, 80, 34}}},
        {"wide", {440, 230}, {{Cube, 20, 20, 96, 96}, {Text, 20, 132, 160, 12}, {Bar, 20, 160, 400, 10}, {Button, 340, 182, 80, 34}}},
        {"studs", {440, 300}, {{Cube, 166, 24, 108, 108}, {Text, 140, 158, 160, 13}, {Studs, 40, 190, 360, 24}, {Button, 180, 244, 80, 34}}},
        {"ring", {320, 372}, {{Ring, 58, 24, 204, 204}, {Cube, 110, 76, 100, 100}, {Text, 90, 266, 140, 13}, {Button, 120, 316, 80, 34}}},
        {"tall", {300, 400}, {{Cube, 84, 24, 132, 132}, {Title, 62, 172, 176, 52}, {Text, 80, 262, 140, 12}, {Bar, 28, 290, 244, 12}, {Button, 110, 342, 80, 34}}},
        {"baseplate", {480, 330}, {{Studs, 26, 24, 428, 212}, {Cube, 24, 262, 46, 46}, {Text, 84, 268, 150, 13}, {Quiet, 84, 292, 40, 10}, {Button, 376, 268, 80, 34}}},
        {"splash", {720, 405}, {{Cube, 150, 106, 150, 150}, {Title, 316, 146, 250, 74}, {Text, 24, 356, 170, 13}, {Text, 556, 356, 40, 13}, {Button, 616, 345, 80, 34}, {Bar, 0, 395, 720, 10}}},
        {"picture", {720, 405}, {{Shot, 0, 0, 720, 325}, {Cube, 24, 16, 64, 64}, {Title, 98, 32, 116, 34}, {Page, 0, 325, 720, 80}, {Text, 24, 343, 170, 13}, {Bar, 24, 374, 560, 10}, {Button, 616, 348, 80, 34}}},
        {"steps", {560, 290}, {{Page, 0, 0, 196, 290}, {Cube, 46, 60, 104, 104}, {Title, 30, 176, 136, 40}, {Quiet, 248, 32, 170, 11}, {Quiet, 248, 60, 150, 11}, {Text, 248, 88, 180, 13}, {Bar, 224, 246, 210, 10}, {Button, 454, 234, 80, 34}}},
        {"strip", {520, 112}, {{Cube, 24, 22, 68, 68}, {Text, 112, 38, 180, 13}, {Bar, 112, 64, 326, 10}, {Button, 460, 38, 36, 36}}},
        {"corner", {340, 84}, {{Cube, 16, 16, 46, 46}, {Text, 76, 33, 160, 12}, {Button, 288, 21, 36, 36}, {Bar, 0, 78, 340, 6}}},
    };
    const auto it = std::ranges::find(all, name, &Design::name);
    return it == all.end() ? all.front() : *it;
}

// A screenshot that could be anyone's: hills under a sky, blurred and shaded as the real ones are.
void paint_shot(QPainter& p, const QRect& r) {
    QImage picture(r.size(), QImage::Format_ARGB32_Premultiplied);
    QPainter in(&picture);
    in.setRenderHint(QPainter::Antialiasing);
    const double w = r.width(), h = r.height();
    in.fillRect(picture.rect(), QColor(0x7f, 0xb2, 0xe0));
    in.setPen(Qt::NoPen);
    in.setBrush(QColor(0xff, 0xe9, 0xa8));
    in.drawEllipse(QPointF(w * 0.76, h * 0.26), h * 0.1, h * 0.1);
    in.setBrush(QColor(0x5f, 0x93, 0x77));
    in.drawPolygon(QPolygonF{{0, h}, {0, h * 0.7}, {w * 0.3, h * 0.36}, {w * 0.62, h}});
    in.setBrush(QColor(0x47, 0x77, 0x5e));
    in.drawPolygon(QPolygonF{{w * 0.3, h}, {w * 0.68, h * 0.5}, {w, h * 0.82}, {w, h}});
    in.end();
    p.drawImage(r.topLeft(), theme::blurred(picture, theme::current().slideshow_blur));
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    paint_slideshow_gradient(&p, r);
    p.restore();
}

}

Template::Template(const QString& name, QWidget* parent) : QWidget(parent) {
    setAccessibleName(name);
    setToolTip(name);
    set({});
}

void Template::set(const std::string& design) {
    design_ = design;
    // As wide as the pane, but no higher than wide.
    setFixedSize(design_of(design).size.scaled(kWide, kWide, Qt::KeepAspectRatio));
    update();
}

void Template::paintEvent(QPaintEvent*) {
    const Design& design = design_of(design_);
    QPainter p(this);
    const auto fill = [&p](const QRect& at, const QColor& colour) { p.fillRect(at, theme::brush_of(colour, at)); };
    const auto edge = [&p](const QRect& at) {
        p.setPen(theme::kOutline);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(at).adjusted(0.5, 0.5, -0.5, -0.5));
    };
    fill(rect(), theme::kWindow);
    const double by = double(width()) / design.size.width();
    for (const Shape& shape : design.shapes) {
        const QRect at(qRound(shape.x * by), qRound(shape.y * by), std::max(2, qRound(shape.wide * by)), std::max(2, qRound(shape.high * by)));
        const auto lit = theme::kAccent;
        switch (shape.kind) {
            case Shape::Cube: theme::draw_stud(&p, at, true); break;
            case Shape::Title: fill(at, theme::kText); break;
            case Shape::Button: fill(at, theme::kRaised), edge(at); break;
            case Shape::Page: fill(at, theme::kPanel), edge(at); break;
            case Shape::Shot: paint_shot(p, at); break;
            case Shape::Text: fill(at, theme::kSecondary); break;
            case Shape::Quiet: fill(at, theme::kMuted); break;
            case Shape::Bar:
                fill(at, theme::kLine);
                fill(QRect(at.topLeft(), QSize(at.width() * 3 / 5, at.height())), lit);
                break;
            case Shape::Studs: {
                const double cell = 27 * by;
                const int across = std::max(1, int(at.width() / cell)), up = std::max(1, qRound(at.height() / cell));
                for (int i = 0; i < across * up; ++i) {
                    theme::draw_stud(&p, QRectF(at.left() + i % across * cell, at.bottom() + 1 - (i / across + 1) * cell, cell * 0.85, cell * 0.85), i < across * up * 3 / 5);
                }
                break;
            }
            case Shape::Ring: {
                const double thick = 12 * by;
                const QRectF ring = QRectF(at).adjusted(thick, thick, -thick, -thick);
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(theme::kLine, thick));
                p.drawEllipse(ring);
                p.setPen(QPen(lit, thick, Qt::SolidLine, Qt::FlatCap));
                p.drawArc(ring, 90 * 16, -216 * 16);
                p.restore();
                break;
            }
        }
    }
    edge(rect());
}

}
