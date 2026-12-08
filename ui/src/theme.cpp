#include "theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPainter>
#include <QPixmap>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTemporaryDir>

#include <tuple>

#include <algorithm>

namespace stud::ui::theme {
namespace {

// grid_backdrop.rs: a one-pixel line every 32 px.
constexpr int kGridCell = 32;
const QColor kGridLine = QColor::fromRgbF(128 / 255.0, 158 / 255.0, 197 / 255.0, 0.09);

QString g_mono_family;

// Quadra's src/styles/grid.css, rule for rule where Qt has the rule. What Qt's style sheets
// cannot draw (the switch, the chevron) GridStyle below draws instead.
const char* const kStyleSheet = R"(
QWidget { color: #edf2f8; }
QToolTip { background: #0c0e12; color: #acb9ca; border: 1px solid #344458; padding: 4px 6px; }
QLabel:disabled, QCheckBox:disabled { color: #5d6878; }

QPushButton {
    padding: 5px 13px; border: 1px solid #344458; border-radius: 0;
    background: #202b38; color: #edf2f8;
}
QPushButton:hover { border-color: #a6c8ff; color: #a6c8ff; }
QPushButton:pressed, QPushButton:checked { background: rgba(240, 240, 240, 0.12); color: #a6c8ff; }
QPushButton:disabled { border-color: #263343; color: #5d6878; background: transparent; }
QPushButton:default, QPushButton[primary="true"] { background: #9cc3ff; border-color: #9cc3ff; color: #0c1829; font-weight: 600; }
QPushButton[primary="true"] { padding: 7px 18px; }
QPushButton:default:hover, QPushButton[primary="true"]:hover { background: #a6c8ff; color: #0c1829; }
QPushButton::menu-indicator { image: none; width: 0; }

QToolButton { border: 1px solid transparent; border-radius: 0; background: transparent; padding: 4px 6px; color: #acb9ca; }
QToolButton:hover { background: #202b38; color: #edf2f8; }
QToolButton:pressed, QToolButton:checked { background: rgba(240, 240, 240, 0.12); color: #a6c8ff; }
QToolButton::menu-indicator { image: none; width: 0; }
QToolButton[popupMode="2"] { padding-right: 6px; }

QComboBox { border: 1px solid transparent; border-radius: 0; background: transparent; padding: 4px 9px; color: #edf2f8; min-height: 20px; }
QComboBox:hover { border-color: #344458; background: #202b38; }
QComboBox:disabled { color: #5d6878; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox::down-arrow { image: url(@ARROWS@/down.png); width: 12px; height: 12px; }
QComboBox::down-arrow:disabled { image: url(@ARROWS@/down-off.png); }
QAbstractSpinBox::up-arrow { image: url(@ARROWS@/up.png); width: 9px; height: 9px; }
QAbstractSpinBox::down-arrow { image: url(@ARROWS@/down.png); width: 9px; height: 9px; }
QComboBox QAbstractItemView {
    background: #0c0e12; border: 1px solid #344458; color: #acb9ca; outline: 0;
    selection-background-color: #202b38; selection-color: #edf2f8;
}

QLineEdit, QAbstractSpinBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
    background: rgba(0, 0, 0, 0.45); border: 1px solid #263343; border-radius: 0;
    padding: 4px 6px; color: #edf2f8; selection-background-color: #344458;
}
QLineEdit:focus, QAbstractSpinBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: #7199ce; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { border: none; background: transparent; width: 18px; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: #202b38; }

QCheckBox, QRadioButton { spacing: 8px; }

QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; border: none; color: #acb9ca; padding: 9px 18px; margin: 0 2px; }
QTabBar::tab:hover { background: #202b38; color: #edf2f8; }
QTabBar::tab:selected { background: rgba(200, 200, 200, 0.1); color: #a6c8ff; }
QTabWidget::pane { border: none; background: transparent; }
QTabWidget::tab-bar { alignment: center; }

QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QScrollBar { background: transparent; border: none; margin: 0; }
QScrollBar:vertical { width: 8px; }
QScrollBar:horizontal { height: 8px; }
QScrollBar::handle { background: #263343; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: #344458; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }

QMenu { background: #0c0e12; border: 1px solid #344458; color: #acb9ca; padding: 4px 0; }
QMenu::item { padding: 5px 18px; background: transparent; }
QMenu::item:selected { background: #202b38; color: #edf2f8; }
QMenu::item:disabled { color: #5d6878; }
QMenu::separator { height: 1px; background: #263343; margin: 4px 0; }

QListView, QTreeView, QTableView, QListWidget {
    background: #121820; border: 1px solid #263343; outline: 0; color: #edf2f8;
    selection-background-color: #202b38; selection-color: #a6c8ff;
}
QHeaderView::section { background: #121820; color: #8493a7; border: none; border-bottom: 1px solid #263343; padding: 4px 6px; }
QProgressBar { background: #263343; border: none; max-height: 4px; text-align: center; color: transparent; }
QProgressBar::chunk { background: #a6c8ff; }
QSlider::groove:horizontal { height: 3px; background: #263343; }
QSlider::sub-page:horizontal { background: #acb9ca; }
QSlider::handle:horizontal { width: 11px; height: 11px; margin: -4px 0; background: #a6c8ff; }

/* The pieces Quadra's preference pages are made of (grid_rows.h). */
QGroupBox { border: none; background: transparent; margin: 0; padding: 0; }
QLabel#gridSection { color: #8493a7; font-weight: 600; font-size: 11px; letter-spacing: 0.5px; }
QLabel#gridRowTitle { color: #edf2f8; }
QLabel#gridRowSubtitle { color: #acb9ca; font-size: 11.5px; }
QLabel#gridNote { color: #acb9ca; }
)";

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
    return pal;
}

class GridStyle : public QProxyStyle {
public:
    GridStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))), palette_(grid_palette()) {}

    QPalette standardPalette() const override { return palette_; }

    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override {
        switch (metric) {
            case PM_IndicatorWidth:
                return 40;  // a switch
            case PM_IndicatorHeight:
            case PM_ExclusiveIndicatorWidth:
            case PM_ExclusiveIndicatorHeight:
                return 18;
            default:
                return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override {
        const bool on = option->state & State_On;
        const bool enabled = option->state & State_Enabled;
        const bool hover = option->state & State_MouseOver;
        const QRect r = option->rect;
        switch (element) {
            case PE_IndicatorCheckBox: {
                // grid.css switch: a square track, a square slider at the end it is set to.
                const QRect track = r.adjusted(0, 0, -1, -1);
                painter->save();
                if (on) painter->fillRect(track, QColor(240, 240, 240, 36));
                painter->setPen(!enabled ? kLine : on ? kAccent : hover ? kSecondary : kMuted);
                painter->drawRect(track);
                const int w = track.width() / 2 - 3, h = track.height() - 5;
                const QRect slider(on ? track.right() - 2 - w : track.left() + 3, track.top() + 3, w, h);
                painter->fillRect(slider, !enabled ? kLine : on ? kAccent : kMuted);
                if (option->state & State_NoChange) painter->fillRect(slider.translated(track.width() / 4, 0), kMuted);
                painter->restore();
                return;
            }
            case PE_IndicatorRadioButton: {
                const QRect box = r.adjusted(0, 0, -1, -1);
                painter->save();
                painter->setPen(!enabled ? kLine : on ? kAccent : hover ? kSecondary : kMuted);
                painter->drawRect(box);
                if (on) painter->fillRect(box.adjusted(4, 4, -3, -3), kAccent);
                painter->restore();
                return;
            }
            case PE_IndicatorArrowDown:
            case PE_IndicatorArrowUp: {
                // Quadra's dropdown chevron.
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing);
                painter->setPen(QPen(enabled ? kText : kMuted, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
                const QPointF c = QRectF(r).center();
                const double s = std::min(r.width(), r.height()) / 4.0 + 1;
                const double d = element == PE_IndicatorArrowDown ? 1 : -1;
                painter->drawPolyline(QPolygonF{c + QPointF(-s, -d * s / 2), c + QPointF(0, d * s / 2),
                                                c + QPointF(s, -d * s / 2)});
                painter->restore();
                return;
            }
            case PE_FrameFocusRect:
                return;
            default:
                return QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }

private:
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
    // A style sheet draws an arrow only from an image file: Quadra's chevron, drawn once into a
    // folder of Stud's own that lasts as long as the process.
    static QTemporaryDir arrows;
    for (const auto& [name, up, colour] : {std::tuple{"down", false, kText}, std::tuple{"down-off", false, kMuted},
                                           std::tuple{"up", true, kText}}) {
        QImage image(48, 48, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colour, 7, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        const double y0 = up ? 32 : 16, y1 = up ? 16 : 32;
        p.drawPolyline(QPolygonF{QPointF(8, y0), QPointF(24, y1), QPointF(40, y0)});
        p.end();
        image.save(arrows.filePath(QString::fromLatin1(name) + QStringLiteral(".png")));
    }
    qApp->setStyleSheet(QString::fromLatin1(kStyleSheet).replace(QStringLiteral("@ARROWS@"), arrows.path()));
}

QFont mono_font(double pixel_size) {
    QFont font(g_mono_family.isEmpty() ? QStringLiteral("monospace") : g_mono_family);
    font.setPixelSize(std::max(1, int(pixel_size + 0.5)));
    return font;
}

}
