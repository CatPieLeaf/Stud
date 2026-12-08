#include "theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleOption>

#include <algorithm>

namespace stud::ui::theme {
namespace {

// Manga's shapes (MangaShape.kt, MangaShadow.kt), at Grid's finer scale.
constexpr int kBorder = 2;
constexpr int kCardShadow = 6;
constexpr int kButtonShadow = 4;
// grid_backdrop.rs: a one-pixel line every 32 px.
constexpr int kGridCell = 32;
const QColor kGridLine = QColor::fromRgbF(128 / 255.0, 158 / 255.0, 197 / 255.0, 0.09);

QString g_mono_family;

QPalette grid_palette() {
    QPixmap grid(kGridCell, kGridCell);
    grid.fill(kWindow);
    {
        QPainter p(&grid);
        p.setPen(kGridLine);
        p.drawLine(0, 0, kGridCell - 1, 0);
        p.drawLine(0, 0, 0, kGridCell - 1);
    }
    QPalette pal;
    pal.setBrush(QPalette::Window, QBrush(kWindow, grid));
    pal.setColor(QPalette::WindowText, kText);
    pal.setColor(QPalette::Base, kView);
    pal.setColor(QPalette::AlternateBase, kCard);
    pal.setColor(QPalette::Text, kText);
    pal.setColor(QPalette::Button, kRaised);
    pal.setColor(QPalette::ButtonText, kText);
    pal.setColor(QPalette::BrightText, kAccent);
    pal.setColor(QPalette::Highlight, kOutline);
    pal.setColor(QPalette::HighlightedText, kText);
    pal.setColor(QPalette::ToolTipBase, kBar);
    pal.setColor(QPalette::ToolTipText, kSecondary);
    pal.setColor(QPalette::PlaceholderText, kMuted);
    pal.setColor(QPalette::Light, kOutline);
    pal.setColor(QPalette::Midlight, kLine);
    pal.setColor(QPalette::Mid, kLine);
    pal.setColor(QPalette::Dark, kBar);
    pal.setColor(QPalette::Shadow, kShadow);
    pal.setColor(QPalette::Link, kAccent);
    pal.setColor(QPalette::LinkVisited, kAccent);
    pal.setColor(QPalette::Accent, kAccent);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        pal.setColor(QPalette::Disabled, role, kMuted);
    }
    pal.setColor(QPalette::Disabled, QPalette::Highlight, kLine);
    return pal;
}

class GridStyle : public QProxyStyle {
public:
    GridStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))), palette_(grid_palette()) {}

    QPalette standardPalette() const override { return palette_; }

    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override {
        switch (metric) {
            case PM_ButtonShiftHorizontal:
            case PM_ButtonShiftVertical:
                return kButtonShadow;
            case PM_ScrollBarExtent:
                return 8;
            default:
                return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }

    // Room for the shadow, so the face of a button is as big as before.
    QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& contents,
                           const QWidget* widget) const override {
        QSize size = QProxyStyle::sizeFromContents(type, option, contents, widget);
        if (type == CT_PushButton || type == CT_ComboBox || type == CT_ToolButton) {
            size += QSize(kButtonShadow, kButtonShadow);
        }
        return size;
    }

    QRect subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const override {
        QRect rect = QProxyStyle::subElementRect(element, option, widget);
        if (element == SE_PushButtonContents || element == SE_PushButtonFocusRect) {
            rect.adjust(0, 0, -kButtonShadow, -kButtonShadow);
        }
        return rect;
    }

    QRect subControlRect(ComplexControl control, const QStyleOptionComplex* option, SubControl sub,
                         const QWidget* widget) const override {
        if (control == CC_ComboBox) {
            // Laid out on the face, not on the face and its shadow.
            if (const auto* combo = qstyleoption_cast<const QStyleOptionComboBox*>(option)) {
                QStyleOptionComboBox face = *combo;
                face.rect.adjust(0, 0, -kButtonShadow, -kButtonShadow);
                return QProxyStyle::subControlRect(control, &face, sub, widget);
            }
        }
        if (control == CC_ScrollBar) {
            // Grid's scroll bar is a thin slider with no arrows.
            if (const auto* bar = qstyleoption_cast<const QStyleOptionSlider*>(option)) {
                const bool across = bar->orientation == Qt::Horizontal;
                const int length = across ? bar->rect.width() : bar->rect.height();
                const int range = bar->maximum - bar->minimum;
                int handle = range > 0 ? int(qint64(length) * bar->pageStep / (range + bar->pageStep)) : length;
                handle = std::clamp(handle, std::min(length, 24), length);
                const int start = QStyle::sliderPositionFromValue(bar->minimum, bar->maximum, bar->sliderPosition,
                                                                  length - handle, bar->upsideDown);
                const QRect slider = across ? QRect(bar->rect.left() + start, bar->rect.top(), handle, bar->rect.height())
                                            : QRect(bar->rect.left(), bar->rect.top() + start, bar->rect.width(), handle);
                switch (sub) {
                    case SC_ScrollBarSlider:
                        return slider;
                    case SC_ScrollBarGroove:
                        return bar->rect;
                    case SC_ScrollBarSubPage:
                        return across ? QRect(bar->rect.topLeft(), QPoint(slider.left() - 1, bar->rect.bottom()))
                                      : QRect(bar->rect.topLeft(), QPoint(bar->rect.right(), slider.top() - 1));
                    case SC_ScrollBarAddPage:
                        return across ? QRect(QPoint(slider.right() + 1, bar->rect.top()), bar->rect.bottomRight())
                                      : QRect(QPoint(bar->rect.left(), slider.bottom() + 1), bar->rect.bottomRight());
                    default:
                        return {};
                }
            }
        }
        QRect rect = QProxyStyle::subControlRect(control, option, sub, widget);
        if (control == CC_GroupBox && sub == SC_GroupBoxContents) {
            rect.adjust(kBorder, kBorder, -(kBorder + kCardShadow), -(kBorder + kCardShadow));
        }
        return rect;
    }

    SubControl hitTestComplexControl(ComplexControl control, const QStyleOptionComplex* option, const QPoint& pos,
                                     const QWidget* widget) const override {
        if (control == CC_ScrollBar) {
            for (const SubControl sub : {SC_ScrollBarSlider, SC_ScrollBarSubPage, SC_ScrollBarAddPage}) {
                if (subControlRect(control, option, sub, widget).contains(pos)) return sub;
            }
            return SC_None;
        }
        return QProxyStyle::hitTestComplexControl(control, option, pos, widget);
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter,
                            const QWidget* widget) const override {
        if (control == CC_ScrollBar) {
            const QRect slider = subControlRect(control, option, SC_ScrollBarSlider, widget);
            const bool hot = option->state & State_MouseOver && option->activeSubControls & SC_ScrollBarSlider;
            painter->fillRect(slider, hot || option->state & State_Sunken ? kOutline : kLine);
            return;
        }
        const auto* group = qstyleoption_cast<const QStyleOptionGroupBox*>(option);
        if (control != CC_GroupBox || group == nullptr || !(group->subControls & SC_GroupBoxLabel) ||
            group->text.isEmpty()) {
            return QProxyStyle::drawComplexControl(control, option, painter, widget);
        }
        // The frame as usual, the title in Grid's section face: small mono, secondary.
        QStyleOptionGroupBox rest = *group;
        rest.subControls &= ~SC_GroupBoxLabel;
        QProxyStyle::drawComplexControl(control, &rest, painter, widget);
        const QRect label = subControlRect(control, option, SC_GroupBoxLabel, widget);
        painter->save();
        QFont font = mono_font(11);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 1);
        painter->setFont(font);
        painter->setPen(group->state & State_Enabled ? kSecondary : kMuted);
        painter->drawText(label.adjusted(0, 0, label.width(), 0), Qt::AlignLeft | Qt::AlignVCenter, group->text);
        painter->restore();
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override {
        const bool down = option->state & (State_Sunken | State_On);
        const bool hover = option->state & State_MouseOver;
        const bool enabled = option->state & State_Enabled;
        switch (element) {
            case PE_PanelButtonCommand:
            case PE_PanelButtonBevel:
                return panel(painter, option->rect, kButtonShadow, down, kRaised, hover ? kAccent : kOutline, enabled);
            case PE_PanelButtonTool:
                if (!(option->state & (State_Raised | State_Sunken | State_On | State_MouseOver))) return;
                return panel(painter, option->rect, kButtonShadow, down, kRaised, hover ? kAccent : kOutline, enabled);
            case PE_FrameGroupBox:
                return panel(painter, option->rect, kCardShadow, false, kCard, kOutline, true);
            case PE_PanelLineEdit:
                painter->fillRect(option->rect, kBar);
                if (const auto* frame = qstyleoption_cast<const QStyleOptionFrame*>(option);
                    frame != nullptr && frame->lineWidth > 0) {
                    outline(painter, option->rect, option->state & State_HasFocus ? kAccent : kLine);
                }
                return;
            case PE_FrameLineEdit:
                return outline(painter, option->rect, option->state & State_HasFocus ? kAccent : kLine);
            case PE_PanelMenu:
                return painter->fillRect(option->rect, kBar);
            case PE_FrameMenu:
            case PE_FrameDockWidget:
                return outline(painter, option->rect, kOutline);
            case PE_PanelTipLabel:
                painter->fillRect(option->rect, kBar);
                return outline(painter, option->rect, kOutline);
            case PE_IndicatorCheckBox:
            case PE_IndicatorRadioButton: {
                // Square for both: Grid has no round corners, not even on a radio button.
                const QRect box = option->rect.adjusted(0, 0, -1, -1);
                const bool on = option->state & State_On;
                painter->fillRect(box, on ? kAccent : Qt::transparent);
                outline(painter, box, on ? kAccent : enabled ? (hover ? kSecondary : kMuted) : kLine);
                if (element == PE_IndicatorRadioButton) {
                    if (on) painter->fillRect(box.adjusted(box.width() / 3, box.height() / 3, -box.width() / 3,
                                                           -box.height() / 3),
                                              kOnAccent);
                    return;
                }
                if (on || (option->state & State_NoChange)) {
                    painter->save();
                    painter->setRenderHint(QPainter::Antialiasing);
                    painter->setPen(QPen(on ? kOnAccent : kSecondary, std::max(2.0, box.width() / 7.0), Qt::SolidLine,
                                         Qt::SquareCap, Qt::MiterJoin));
                    const QRectF in = QRectF(box).adjusted(box.width() * 0.24, box.height() * 0.24,
                                                           -box.width() * 0.24, -box.height() * 0.24);
                    if (on) {
                        painter->drawPolyline(QPolygonF{QPointF(in.left(), in.center().y()),
                                                        QPointF(in.left() + in.width() * 0.38, in.bottom()),
                                                        QPointF(in.right(), in.top())});
                    } else {
                        painter->drawLine(QPointF(in.left(), in.center().y()), QPointF(in.right(), in.center().y()));
                    }
                    painter->restore();
                }
                return;
            }
            case PE_FrameFocusRect:
                return;  // the accent border of a focused field says it
            default:
                return QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }

private:
    // A border kBorder thick, inside `rect`.
    static void outline(QPainter* painter, const QRect& rect, const QColor& colour) {
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(colour);
        QPainterPath ring;
        ring.addRect(rect);
        ring.addRect(rect.adjusted(kBorder, kBorder, -kBorder, -kBorder));
        painter->drawPath(ring);
        painter->restore();
    }

    // A face with its hard shadow down and to the right; pressed, the face sits in the shadow.
    static void panel(QPainter* painter, const QRect& rect, int shadow, bool down, const QColor& fill,
                      const QColor& border, bool enabled) {
        const QRect face = rect.adjusted(0, 0, -shadow, -shadow).translated(down ? shadow : 0, down ? shadow : 0);
        if (!down && enabled) painter->fillRect(face.translated(shadow, shadow), kShadow);
        painter->fillRect(face, down ? kOutline : fill);
        outline(painter, face, enabled ? border : kLine);
    }

    QPalette palette_;
};

}

void apply() {
    const auto load = [](const char* file) {
        const QStringList families = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(file));
        return families.isEmpty() ? QString() : families.first();
    };
    const QString body = load(":/fonts/Archivo.ttf");
    g_mono_family = load(":/fonts/JetBrainsMono.ttf");
    if (!body.isEmpty()) {
        QFont font = QApplication::font();
        font.setFamily(body);
        font.setPointSizeF(10);  // grid.css: 13.5 px, which is 10 pt at 96 dpi
        QApplication::setFont(font);
    }
    auto* style = new GridStyle();
    QApplication::setStyle(style);
    QApplication::setPalette(style->standardPalette());
}

QFont mono_font(double pixel_size) {
    QFont font(g_mono_family.isEmpty() ? QStringLiteral("monospace") : g_mono_family);
    font.setPixelSize(std::max(1, int(pixel_size + 0.5)));
    return font;
}

}
