#include "theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOption>

#include <algorithm>
#include <cmath>

namespace stud::ui::theme {
namespace {

// Manga's shapes (MangaShape.kt, MangaShadow.kt): square corners, ink borders, shadows that are
// the same rectangle moved down and right, with no blur. Pressing slides a button into its shadow.
constexpr int kPanelBorder = 3;
constexpr int kButtonBorder = 2;
constexpr int kCardShadow = 6;
constexpr int kButtonShadow = 4;
constexpr int kGridCell = 26;

struct Paper {
    QRgb page, panel, well, ink, muted, shadow, error;
    double grid_opacity;
};

// MangaColors.kt's three papers.
Paper paper_named(const std::string& name) {
    if (name == "night") return {0xFF0C0A07, 0xFF16120C, 0xFF211B12, 0xFFF0E9DA, 0xFF968B77, 0xFF000000, 0xFFFF6B5E, 0.06};
    if (name == "nord") return {0xFF2E3440, 0xFF3B4252, 0xFF434C5E, 0xFFECEFF4, 0xFF9AA5BD, 0xFF20242E, 0xFFE5818A, 0.05};
    return {0xFFF1EADC, 0xFFFAF5EA, 0xFFE7DEC9, 0xFF1B150D, 0xFF695F50, 0xFF1B150D, 0xFFB3261E, 0.05};
}

QString g_display_family;

double luminance(const QColor& c) {
    const auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

QPalette palette_of(const Colours& c) {
    // Grid paper (decoration/GridPaper.kt): one-pixel ink lines every 26 px, very faint.
    QPixmap grid(kGridCell, kGridCell);
    grid.fill(c.page);
    {
        QPainter p(&grid);
        QColor line = c.ink;
        line.setAlphaF(c.grid_opacity);
        p.setPen(line);
        p.drawLine(0, 0, kGridCell - 1, 0);
        p.drawLine(0, 0, 0, kGridCell - 1);
    }
    // A link in the accent only where it reads against the page; the ink otherwise.
    const QColor link = contrast(c.accent, c.page) >= 3.0 ? c.accent : c.ink;

    QPalette pal;
    pal.setBrush(QPalette::Window, QBrush(c.page, grid));
    pal.setColor(QPalette::WindowText, c.ink);
    pal.setColor(QPalette::Base, c.panel);
    pal.setColor(QPalette::AlternateBase, c.well);
    pal.setColor(QPalette::Text, c.ink);
    pal.setColor(QPalette::Button, c.panel);
    pal.setColor(QPalette::ButtonText, c.ink);
    pal.setColor(QPalette::BrightText, c.error);
    pal.setColor(QPalette::Highlight, c.accent);
    pal.setColor(QPalette::HighlightedText, c.on_accent);
    pal.setColor(QPalette::ToolTipBase, c.panel);
    pal.setColor(QPalette::ToolTipText, c.ink);
    pal.setColor(QPalette::PlaceholderText, c.muted);
    pal.setColor(QPalette::Light, c.panel);
    pal.setColor(QPalette::Midlight, c.well);
    pal.setColor(QPalette::Mid, c.well);
    pal.setColor(QPalette::Dark, c.muted);
    pal.setColor(QPalette::Shadow, c.shadow);
    pal.setColor(QPalette::Link, link);
    pal.setColor(QPalette::LinkVisited, link);
    pal.setColor(QPalette::Accent, c.accent);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        pal.setColor(QPalette::Disabled, role, c.muted);
    }
    pal.setColor(QPalette::Disabled, QPalette::Highlight, c.well);
    return pal;
}

class MangaStyle : public QProxyStyle {
public:
    explicit MangaStyle(const Colours& colours)
        : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))), c_(colours), palette_(palette_of(colours)) {}

    QPalette standardPalette() const override { return palette_; }

    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override {
        switch (metric) {
            case PM_ButtonShiftHorizontal:
            case PM_ButtonShiftVertical:
                return kButtonShadow;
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
        QRect rect = QProxyStyle::subControlRect(control, option, sub, widget);
        if (control == CC_GroupBox && sub == SC_GroupBoxContents) {
            rect.adjust(kPanelBorder, kPanelBorder, -(kPanelBorder + kCardShadow), -(kPanelBorder + kCardShadow));
        }
        return rect;
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter,
                            const QWidget* widget) const override {
        const auto* group = qstyleoption_cast<const QStyleOptionGroupBox*>(option);
        if (control != CC_GroupBox || group == nullptr || !(group->subControls & SC_GroupBoxLabel) ||
            group->text.isEmpty()) {
            return QProxyStyle::drawComplexControl(control, option, painter, widget);
        }
        // The frame as usual, the title in the display face.
        QStyleOptionGroupBox rest = *group;
        rest.subControls &= ~SC_GroupBoxLabel;
        QProxyStyle::drawComplexControl(control, &rest, painter, widget);
        const QRect label = subControlRect(control, option, SC_GroupBoxLabel, widget);
        painter->save();
        painter->setFont(display_font(label.height()));
        painter->setPen(group->palette.color(group->state & State_Enabled ? QPalette::Active : QPalette::Disabled,
                                             QPalette::WindowText));
        painter->drawText(label.adjusted(0, 0, label.width(), 0), Qt::AlignLeft | Qt::AlignVCenter, group->text);
        painter->restore();
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override {
        const bool down = option->state & (State_Sunken | State_On);
        switch (element) {
            case PE_PanelButtonCommand:
            case PE_PanelButtonBevel:
                return panel(painter, option->rect, kButtonBorder, kButtonShadow, down,
                             option->state & State_MouseOver ? c_.well : c_.panel, option->state & State_Enabled);
            case PE_PanelButtonTool:
                if (!(option->state & (State_Raised | State_Sunken | State_On | State_MouseOver))) return;
                return panel(painter, option->rect, kButtonBorder, kButtonShadow, down,
                             option->state & State_MouseOver ? c_.well : c_.panel, option->state & State_Enabled);
            case PE_FrameGroupBox:
                return panel(painter, option->rect, kPanelBorder, kCardShadow, false, c_.panel, true);
            case PE_PanelLineEdit:
                painter->fillRect(option->rect, c_.panel);
                if (const auto* frame = qstyleoption_cast<const QStyleOptionFrame*>(option);
                    frame != nullptr && frame->lineWidth > 0) {
                    outline(painter, option->rect, kButtonBorder, option->state & State_HasFocus ? c_.accent : c_.ink);
                }
                return;
            case PE_FrameLineEdit:
                return outline(painter, option->rect, kButtonBorder, option->state & State_HasFocus ? c_.accent : c_.ink);
            case PE_FrameMenu:
            case PE_FrameDockWidget:
                return outline(painter, option->rect, kButtonBorder, c_.ink);
            case PE_PanelTipLabel:
                painter->fillRect(option->rect, c_.panel);
                return outline(painter, option->rect, kButtonBorder, c_.ink);
            case PE_IndicatorCheckBox: {
                const QRect box = option->rect.adjusted(0, 0, -1, -1);
                const bool on = option->state & State_On;
                painter->fillRect(box, on ? c_.accent : c_.panel);
                outline(painter, box, kButtonBorder, option->state & State_Enabled ? c_.ink : c_.muted);
                if (on || (option->state & State_NoChange)) {
                    painter->save();
                    painter->setRenderHint(QPainter::Antialiasing);
                    painter->setPen(QPen(c_.on_accent, std::max(2.0, box.width() / 7.0), Qt::SolidLine, Qt::SquareCap,
                                         Qt::MiterJoin));
                    const QRectF in = QRectF(box).adjusted(box.width() * 0.22, box.height() * 0.22,
                                                           -box.width() * 0.22, -box.height() * 0.22);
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
                return;  // the accent border of a focused field says it, and a dotted box is not Manga
            default:
                return QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }

private:
    // An ink border `width` thick, inside `rect`.
    static void outline(QPainter* painter, const QRect& rect, int width, const QColor& ink) {
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(ink);
        QPainterPath ring;
        ring.addRect(rect);
        ring.addRect(rect.adjusted(width, width, -width, -width));
        painter->drawPath(ring);
        painter->restore();
    }

    // A face with its hard shadow down and to the right; pressed, the face sits in the shadow.
    void panel(QPainter* painter, const QRect& rect, int border, int shadow, bool down, const QColor& fill,
               bool enabled) const {
        const QRect face = rect.adjusted(0, 0, -shadow, -shadow).translated(down ? shadow : 0, down ? shadow : 0);
        if (!down && enabled) painter->fillRect(face.translated(shadow, shadow), c_.shadow);
        painter->fillRect(face, fill);
        outline(painter, face, border, enabled ? c_.ink : c_.muted);
    }

    Colours c_;
    QPalette palette_;
};

}

Colours colours(const stud::config::StudSettings& settings) {
    std::string paper = settings.theme;
    if (paper == "system") {
        paper = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark ? "night" : "day";
    }
    const Paper p = paper_named(paper);
    Colours c{QColor::fromRgb(p.page), QColor::fromRgb(p.panel), QColor::fromRgb(p.well),
              QColor::fromRgb(p.ink),  QColor::fromRgb(p.muted), QColor::fromRgb(p.shadow),
              QColor::fromRgb(p.error), {},
              {},                       p.grid_opacity};
    // MangaAccentSwatch.kt: each accent and the colour of text on it.
    const std::string& accent = settings.accent;
    if (accent == "crimson") {
        c.accent = QColor(0xD8, 0x20, 0x2A), c.on_accent = Qt::white;
    } else if (accent == "cobalt") {
        c.accent = QColor(0x1F, 0x4E, 0xD8), c.on_accent = Qt::white;
    } else if (accent == "sun") {
        c.accent = QColor(0xF5, 0xA3, 0x00), c.on_accent = QColor(0x1B, 0x15, 0x0D);
    } else if (accent == "frost") {
        c.accent = QColor(0x88, 0xC0, 0xD0), c.on_accent = QColor(0x2E, 0x34, 0x40);
    } else {
        c.accent = c.ink, c.on_accent = c.page;
    }
    return c;
}

void apply(const stud::config::StudSettings& settings) {
    if (g_display_family.isEmpty()) {
        const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/Anton-Regular.ttf"));
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        g_display_family = families.isEmpty() ? QApplication::font().family() : families.first();
        // Manga's body face, when the system has it.
        if (QFontDatabase::families().contains(QStringLiteral("Noto Sans"))) {
            QFont body = QApplication::font();
            body.setFamily(QStringLiteral("Noto Sans"));
            QApplication::setFont(body);
        }
        // "System" paper follows the desktop when it switches between light and dark.
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, [] {
            try {
                const auto now = stud::config::load_settings(stud::config::default_config_path());
                if (now.theme == "system") apply(now);
            } catch (const stud::config::SettingsError&) {
            }
        });
    }
    const Colours c = colours(settings);
    auto* style = new MangaStyle(c);
    QApplication::setStyle(style);
    QApplication::setPalette(style->standardPalette());
}

QFont display_font(int pixel_size) {
    QFont font(g_display_family.isEmpty() ? QApplication::font().family() : g_display_family);
    font.setPixelSize(std::max(1, pixel_size));
    return font;
}

}
