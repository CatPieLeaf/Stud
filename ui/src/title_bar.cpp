#include "title_bar.h"

#include "backdrop.h"
#include "theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>

#include <cmath>

#include <algorithm>
#include <vector>

#ifdef STUD_HAS_KWINDOWSYSTEM
#include <KWindowEffects>
#include <KWindowShadow>
#endif

namespace stud::ui::title_bar {
namespace {

constexpr int kHeight = 44;  // Quadra's header bar with its buttons in it (grid.css headerbar)
constexpr int kCompactHeight = 30;  // the compact bar: three round buttons and the title
constexpr int kCircle = 12;         // a compact bar's button
const char* const kMargins = "stud-title-bar-margins";  // the window's own, before the bar's

int bar_height() { return theme::compact_title() ? kCompactHeight : kHeight; }

// The window's corner radius, square while it fills the screen.
int corner_of(const QWidget* window) {
    return (window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)) ? 0 : theme::window_radius();
}

// The window as the compositor shows it: at a fractional scale its buffer is its size in pixels
// rounded to the nearest, so its edge is rarely where rect() ends. Painted only up to rect(),
// a last row past it shows as a dark line under the window, uncut by its corners; drawn past
// a buffer that rounded down, the bottom outline falls off it.
QRectF surface_rect(const QWidget* window) {
    const double ratio = window->devicePixelRatioF();
    return QRectF(0, 0, std::round(window->width() * ratio) / ratio, std::round(window->height() * ratio) / ratio);
}

QPainterPath window_shape(const QWidget* window) {
    QPainterPath shape;
    shape.addRoundedRect(surface_rect(window), corner_of(window), corner_of(window));
    return shape;
}
constexpr int kEdge = 4;     // how far in from the outline a press resizes
const char* const kInstalled = "stud-title-bar";
const char* const kBar = "stud-title-bar-widget";
const char* const kBarless = kBarlessProperty;

bool resizable(const QWidget* window) { return window->minimumSize() != window->maximumSize(); }

#ifdef STUD_HAS_KWINDOWSYSTEM
// A drawn title bar takes the compositor's frame away, and its shadow with it. KWin draws one
// again from tiles a window hands it (KDE only; elsewhere this does nothing), as Breeze does
// for its menus: one soft square, its corners as they are and its edges stretched.
constexpr int kShadowReach = 24;  // how far the shadow spreads past the window
constexpr int kShadowDrop = 6;    // how much lower it falls than the window

// The window's shape, softened: `corner` is the window's own radius, so the shadow's corners
// curve with it. Its corner tiles hold the whole curve and reach in under the window, with
// the window's own shape cut out of them.
QImage shadow_image(int corner) {
    const int r = kShadowReach, c = std::max(corner, 1);
    const int size = 2 * r + 2 * c + 1;
    QImage body(size, size, QImage::Format_ARGB32_Premultiplied);
    body.fill(Qt::transparent);
    {
        QPainter p(&body);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 128));
        p.drawRoundedRect(QRectF(r, r + kShadowDrop, 2 * c + 1, 2 * c + 1), corner, corner);
    }
    std::vector<float> alpha(size_t(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) alpha[size_t(y) * size + x] = qAlpha(body.pixel(x, y)) / 255.0f;
    }
    // Three box blurs each way come close to a Gaussian.
    const int b = r / 3;
    std::vector<float> line(size);
    for (int pass = 0; pass < 3; ++pass) {
        for (int axis = 0; axis < 2; ++axis) {
            for (int i = 0; i < size; ++i) {
                const auto at = [&](int j) -> float& {
                    return axis == 0 ? alpha[size_t(i) * size + j] : alpha[size_t(j) * size + i];
                };
                for (int j = 0; j < size; ++j) {
                    float sum = 0;
                    for (int k = j - b; k <= j + b; ++k) sum += (k >= 0 && k < size) ? at(k) : 0.0f;
                    line[j] = sum / float(2 * b + 1);
                }
                for (int j = 0; j < size; ++j) at(j) = line[j];
            }
        }
    }
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < size; ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < size; ++x) row[x] = qRgba(0, 0, 0, int(alpha[size_t(y) * size + x] * 255.0f + 0.5f));
    }
    // Nothing under the window itself: a see-through window would show it as a dark inner band.
    {
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawRoundedRect(QRectF(r, r, 2 * c + 1, 2 * c + 1), corner, corner);
    }
    return image;
}

void set_shadow(QWidget* window, bool shown) {
    if (window->windowHandle() == nullptr) return;
    const char* const kCorner = "stud-title-bar-shadow-corner";
    const int corner = theme::window_radius();
    auto* shadow = window->findChild<KWindowShadow*>(QString(), Qt::FindDirectChildrenOnly);
    // Made again for a new radius: its tiles are the corners' shape.
    if (shadow != nullptr && window->property(kCorner).toInt() != corner) {
        delete shadow;
        shadow = nullptr;
    }
    if (shadow == nullptr) {
        const QImage image = shadow_image(corner);
        const int r = kShadowReach, c = std::max(corner, 1), edge = r + c, middle = r + c;
        const auto tile = [&image](const QRect& part) {
            auto t = KWindowShadowTile::Ptr::create();
            t->setImage(image.copy(part));
            return t;
        };
        const int far = edge + 1;
        shadow = new KWindowShadow(window);
        shadow->setTopLeftTile(tile({0, 0, edge, edge}));
        shadow->setTopTile(tile({middle, 0, 1, edge}));
        shadow->setTopRightTile(tile({far, 0, edge, edge}));
        shadow->setRightTile(tile({far, middle, edge, 1}));
        shadow->setBottomRightTile(tile({far, far, edge, edge}));
        shadow->setBottomTile(tile({middle, far, 1, edge}));
        shadow->setBottomLeftTile(tile({0, far, edge, edge}));
        shadow->setLeftTile(tile({0, middle, edge, 1}));
        shadow->setPadding(QMargins(r, r, r, r));
        shadow->setWindow(window->windowHandle());
        window->setProperty(kCorner, corner);
    }
    if (shown && !shadow->isCreated()) shadow->create();
    if (!shown && shadow->isCreated()) shadow->destroy();
}

bool is_popup(const QWidget* window) {
    return qobject_cast<const QMenu*>(window) != nullptr || window->inherits("QComboBoxPrivateContainer");
}

// A menu's or a dropdown list's blur, behind its rounded shape, a pixel inside its edge.
void set_popup_blur(QWidget* popup) {
    if (popup->windowHandle() == nullptr) return;
    const bool blur = theme::blur_behind();
    QRegion region;
    if (blur) {
        const double corner = std::max(0.0, std::min<double>(theme::element_radius(), std::min(popup->width(), popup->height()) / 2.0) - 1);
        QPainterPath inside;
        inside.addRoundedRect(QRectF(popup->rect()).adjusted(1, 1, -1, -1), corner, corner);
        region = QRegion(inside.toFillPolygon().toPolygon());
    }
    KWindowEffects::enableBlurBehind(popup->windowHandle(), blur, region);
}

// Behind the window's own shape, not its square.
void set_blur(QWidget* window) {
    const char* const kBlurred = "stud-title-bar-blur";
    const bool blur = theme::blur_behind();
    if (window->windowHandle() == nullptr) return;
    const QString key = blur ? QStringLiteral("%1x%2 %3").arg(window->width()).arg(window->height()).arg(corner_of(window))
                             : QString();
    if (window->property(kBlurred).toString() == key) return;
    window->setProperty(kBlurred, key);
    // A blur region is whole pixels; kept a pixel inside the curve, its steps stay under the
    // window's smooth edge instead of showing past it.
    QPainterPath inside;
    const int corner = corner_of(window);
    inside.addRoundedRect(QRectF(window->rect()).adjusted(1, 1, -1, -1), std::max(0, corner - 1), std::max(0, corner - 1));
    const QRegion region = corner > 0 ? QRegion(inside.toFillPolygon().toPolygon()) : QRegion();
    KWindowEffects::enableBlurBehind(window->windowHandle(), blur, region);
}
#endif

// One of the window's controls: a glyph drawn in the bar's colours (grid.css windowcontrols).
class Control : public QAbstractButton {
public:
    enum Kind { Minimise, Maximise, Close };
    Control(Kind kind, bool round, QWidget* parent) : QAbstractButton(parent), kind_(kind), round_(round) {
        if (round) setFixedSize(kCircle + 8, kCompactHeight);
        else setFixedSize(34, 30);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setToolTip(kind == Minimise ? QApplication::translate("TitleBar", "Minimise")
                   : kind == Maximise ? QApplication::translate("TitleBar", "Maximise")
                                      : QApplication::translate("TitleBar", "Close"));
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const double hot = theme::hovered(this);
        if (round_) return paint_round(p, hot);
        theme::paint_hover(&p, rect(), theme::kRaised, hot, {}, false);
        p.setPen(QPen(theme::blend(theme::kSecondary, theme::kText, hot), 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF g = QRectF(0, 0, 10, 10).translated(QPointF(width() - 10, height() - 10) / 2);
        if (kind_ == Minimise) {
            p.drawLine(QPointF(g.left() + 1, g.bottom()), QPointF(g.right() - 1, g.bottom()));
        } else if (kind_ == Maximise) {
            p.drawRect(g.adjusted(1.5, 1.5, -1.5, -1.5));
            if (window()->isMaximized()) p.drawRect(g.adjusted(2, -2, 2, -2));
        } else {
            const QRectF x = g.adjusted(1.5, 1.5, -1.5, -1.5);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }
    }

private:
    // A filled circle in its chosen colour; its glyph shows while the pointer is on it.
    void paint_round(QPainter& p, double hot) {
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF circle = QRectF(0, 0, kCircle, kCircle).translated(QPointF(width() - kCircle, height() - kCircle) / 2);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::title_button(kind_ == Close      ? theme::TitleButton::Close
                                       : kind_ == Minimise ? theme::TitleButton::Minimise
                                                           : theme::TitleButton::Maximise));
        p.drawEllipse(circle);
        if (hot <= 0) return;
        p.setOpacity(hot);
        p.setPen(QPen(theme::kBar, 1.5, Qt::SolidLine, Qt::RoundCap));
        const QRectF g = circle.adjusted(3.5, 3.5, -3.5, -3.5);
        if (kind_ == Close) {
            p.drawLine(g.topLeft(), g.bottomRight());
            p.drawLine(g.topRight(), g.bottomLeft());
        } else {
            p.drawLine(QPointF(g.left(), g.center().y()), QPointF(g.right(), g.center().y()));
            if (kind_ == Maximise) p.drawLine(QPointF(g.center().x(), g.top()), QPointF(g.center().x(), g.bottom()));
        }
    }

    Kind kind_;
    bool round_;
};

class Bar : public QWidget {
public:
    explicit Bar(QWidget* window) : QWidget(window), window_(window) {
        // The title centred, as Quadra's dialogs have it: mono, in the accent.
        title_ = new QLabel(this);
        title_->setFont(theme::mono_font(12));
        title_->setTextFormat(Qt::PlainText);
        title_->setAlignment(Qt::AlignCenter);
        title_->setAttribute(Qt::WA_TransparentForMouseEvents);
        build();
        retitle();
    }

    void retitle() { title_->setText(window_->windowTitle()); }

    // The standard bar has its icon on the left and square controls on the right; the compact
    // one is the other way round, with round buttons. Built again when the style changes.
    void build() {
        compact_ = theme::compact_title();
        // Later, not now: this runs while the look's repaint walks every widget, these included.
        for (QWidget* old : parts_) {
            old->hide();
            old->deleteLater();
        }
        parts_.clear();
        delete layout();
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(compact_ ? 8 : 14, 0, compact_ ? 12 : 10, 0);
        row->setSpacing(compact_ ? 0 : 6);
        auto* icon = new QLabel(this);
        const int side = compact_ ? 16 : 20;
        icon->setPixmap(QApplication::windowIcon().pixmap(side, side));
        icon->setFixedWidth(side);
        parts_.push_back(icon);
        std::vector<Control*> controls;
        const bool minimisable = window_->windowType() != Qt::Dialog || window_->property(kMinimisableProperty).toBool();
        if (compact_) {
            auto* close = new Control(Control::Close, true, this);
            connect(close, &QAbstractButton::clicked, window_, &QWidget::close);
            controls.push_back(close);
        }
        if (minimisable) {
            auto* minimise = new Control(Control::Minimise, compact_, this);
            connect(minimise, &QAbstractButton::clicked, window_, &QWidget::showMinimized);
            controls.push_back(minimise);
        }
        if (window_->windowType() != Qt::Dialog && resizable(window_)) {
            auto* maximise = new Control(Control::Maximise, compact_, this);
            connect(maximise, &QAbstractButton::clicked, this, [this] { toggle(); });
            controls.push_back(maximise);
        }
        if (!compact_) {
            auto* close = new Control(Control::Close, false, this);
            connect(close, &QAbstractButton::clicked, window_, &QWidget::close);
            controls.push_back(close);
        }
        for (Control* control : controls) parts_.push_back(control);
        if (compact_) {
            for (Control* control : controls) row->addWidget(control);
            row->addStretch(1);
            row->addWidget(icon);
        } else {
            row->addWidget(icon);
            row->addStretch(1);
            for (Control* control : controls) row->addWidget(control);
        }
        for (QWidget* part : parts_) part->show();
    }

    // The mono face may have been changed in Settings.
    void refont() {
        if (title_->font() != theme::mono_font(12)) title_->setFont(theme::mono_font(12));
    }

    bool built_compact() const { return compact_; }

protected:
    void paintEvent(QPaintEvent*) override {
        // The title is in the accent, which can change while the window is open.
        if (title_->palette().color(QPalette::WindowText) != theme::kAccent) {
            QPalette accent = title_->palette();
            accent.setColor(QPalette::WindowText, theme::kAccent);
            title_->setPalette(accent);
        }
        QPainter p(this);
        QColor line = theme::kLine;
        line.setAlphaF(line.alphaF() * float(theme::title_opacity()) / 100.0f);
        // Inside the window's rounded corners.
        // Inside the window's outline, which runs round the very edge.
        const double corner = std::max(0, corner_of(window_) - 1);
        QPainterPath inside;
        inside.addRoundedRect(QRectF(window_->rect()).adjusted(1, 1, -1, -1), corner, corner);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath area;
        area.addRect(QRectF(rect()));
        p.setOpacity(theme::title_opacity() / 100.0);
        const QBrush fill = theme::brush_of(theme::kBar, rect());
        p.fillPath(area.intersected(inside.translated(-pos())), fill);
        backdrop::mark_solid(this, fill.isOpaque() && corner <= 0 && theme::title_opacity() == 100 ? rect() : QRect());
        p.setOpacity(1.0);
        p.setClipPath(inside.translated(-pos()));
        if (theme::outlines()) theme::line(&p, 0, height() - 1, width(), line);
        // The part of the window's animated edge this covers.
        p.setClipping(false);
        p.translate(-pos());
        backdrop::paint_border(&p, surface_rect(window_), corner_of(window_));
    }

    // Centred on the whole bar, under the icon and the controls.
    void resizeEvent(QResizeEvent*) override {
        title_->setGeometry(rect());
        title_->lower();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() != Qt::LeftButton || window_->windowHandle() == nullptr) return;
        if (event->position().y() < kEdge && resizable(window_) && !window_->isMaximized()) {
            window_->windowHandle()->startSystemResize(Qt::TopEdge);
        } else {
            window_->windowHandle()->startSystemMove();
        }
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) toggle();
    }

private:
    void toggle() {
        if (!resizable(window_)) return;
        window_->isMaximized() ? window_->showNormal() : window_->showMaximized();
    }

    QWidget* window_;
    QLabel* title_;
    std::vector<QWidget*> parts_;
    bool compact_ = false;
};

// The window's margins: its own, then room for the bar, its edges and its rounded corners.
void fit_margins(QWidget* window) {
    const QMargins own = window->property(kMargins).value<QMargins>();
    // A child kept this far in stays clear of a corner's curve (1 - 1/sqrt(2) of its radius).
    const int corner = int(std::ceil(corner_of(window) * (1.0 - M_SQRT1_2)));
    if (window->property(kBarless).toBool()) {
        window->setContentsMargins(own.left() + 1 + corner, own.top() + 1 + corner, own.right() + 1 + corner,
                                   own.bottom() + 1 + corner);
        return;
    }
    const int side = std::max(kEdge, corner);
    window->setContentsMargins(own.left() + side, own.top() + 1 + bar_height(), own.right() + side, own.bottom() + side);
}

Qt::Edges edges_at(const QWidget* window, const QPoint& at) {
    Qt::Edges edges;
    if (at.x() < kEdge) edges |= Qt::LeftEdge;
    if (at.x() >= window->width() - kEdge) edges |= Qt::RightEdge;
    if (at.y() >= window->height() - kEdge) edges |= Qt::BottomEdge;
    return edges;
}

class Installer : public QObject {
protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        auto* window = qobject_cast<QWidget*>(object);
        // Leaving an edge straight onto a widget inside: the moves go to that widget, so the
        // window never sees them; its resize cursor is put back here.
        if (event->type() == QEvent::Enter && window != nullptr && !window->isWindow() &&
            window->window()->property(kInstalled).toBool()) {
            window->window()->unsetCursor();
            return false;
        }
        if (window == nullptr || !window->isWindow()) return false;
        switch (event->type()) {
            case QEvent::Polish:
                adopt(window);
                break;
            // Sent to every window when the look changes.
            case QEvent::ApplicationPaletteChange:
#ifdef STUD_HAS_KWINDOWSYSTEM
                if (window->property(kInstalled).toBool()) {
                    set_blur(window);
                    // A new corner radius is a new shape for the shadow too.
                    if (window->isVisible()) set_shadow(window, !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)));
                }
#endif
                refit(window);
                break;
#ifdef STUD_HAS_KWINDOWSYSTEM
            case QEvent::Show:
                if (window->property(kInstalled).toBool()) {
                    set_blur(window);
                    set_shadow(window, !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)));
                } else if (is_popup(window)) {
                    set_popup_blur(window);
                }
                break;
#endif
            case QEvent::Resize:
            case QEvent::WindowTitleChange:
            case QEvent::WindowStateChange:
#ifdef STUD_HAS_KWINDOWSYSTEM
                if (event->type() == QEvent::Resize && is_popup(window) && window->isVisible()) set_popup_blur(window);
#endif
#ifdef STUD_HAS_KWINDOWSYSTEM
                if (window->property(kInstalled).toBool()) set_blur(window);
                if (event->type() == QEvent::WindowStateChange && window->property(kInstalled).toBool()) {
                    set_shadow(window, !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)));
                }
#endif
                if (window->property(kInstalled).toBool()) fit_margins(window);
                if (auto* bar = window->property(kBar).value<Bar*>()) {
                    if (bar->built_compact() != theme::compact_title()) bar->build();
                    bar->setGeometry(1, 1, window->width() - 2, bar_height());
                    bar->raise();
                    bar->retitle();
                    bar->update();
                }
                break;
            case QEvent::Paint:
                if (window->windowType() == Qt::Window || window->windowType() == Qt::Dialog) {
                    QPainter p(window);
                    const bool installed = window->property(kInstalled).toBool();
                    const QRectF surface = surface_rect(window);
                    theme::paint_background(&p, surface.toAlignedRect());
                    backdrop::paint(&p, window, surface.toAlignedRect());
                    theme::mark_shadow_surface(window);
                    theme::paint_shadows(&p, window, static_cast<QPaintEvent*>(event)->rect());
                    // The rounded corners cut out smoothly afterwards: a clip would cut them in steps.
                    if (installed && corner_of(window) > 0) {
                        QPainterPath outside;
                        outside.addRect(surface);
                        p.setRenderHint(QPainter::Antialiasing);
                        p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
                        p.fillPath(outside.subtracted(window_shape(window)), Qt::black);
                        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
                    }
                    if (installed && theme::outlines()) {
                        // Whole device pixels, so that every side is as wide.
                        const double ratio = window->devicePixelRatioF();
                        const double width = std::max(1, qRound(ratio)) / ratio, half = width / 2;
                        const double r = std::max(0.0, corner_of(window) - half);
                        p.setClipping(false);
                        p.setPen(QPen(theme::kOutline, width));
                        p.setBrush(Qt::NoBrush);
                        p.drawRoundedRect(surface.adjusted(half, half, -half, -half), r, r);
                    }
                    p.setClipping(false);
                    backdrop::paint_border(&p, surface, corner_of(window));
                }
                break;
            case QEvent::MouseButtonPress:
                // A window without a bar moves from anywhere nothing else takes the click.
                if (window->property(kBarless).toBool() && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton &&
                    window->windowHandle() != nullptr) {
                    window->windowHandle()->startSystemMove();
                    return true;
                }
                [[fallthrough]];
            case QEvent::MouseMove:
                if (window->property(kInstalled).toBool() && resizable(window) && !window->isMaximized()) {
                    auto* mouse = static_cast<QMouseEvent*>(event);
                    const Qt::Edges edges = edges_at(window, mouse->position().toPoint());
                    if (event->type() == QEvent::MouseMove) {
                        const bool corner = (edges & Qt::BottomEdge) && (edges & (Qt::LeftEdge | Qt::RightEdge));
                        if (edges == 0) {
                            window->unsetCursor();
                        } else {
                            window->setCursor(corner ? ((edges & Qt::LeftEdge) ? Qt::SizeBDiagCursor : Qt::SizeFDiagCursor)
                                              : (edges & Qt::BottomEdge) ? Qt::SizeVerCursor
                                                                         : Qt::SizeHorCursor);
                        }
                    } else if (edges != 0 && mouse->button() == Qt::LeftButton && window->windowHandle() != nullptr) {
                        window->windowHandle()->startSystemResize(edges);
                        return true;
                    }
                }
                break;
            default:
                break;
        }
        return false;
    }

private:
    // Before the window is on screen, so it is never shown with the desktop's frame.
    static void adopt(QWidget* window) {
        const Qt::WindowType type = window->windowType();
        if ((type != Qt::Window && type != Qt::Dialog) || window->property(kInstalled).isValid() ||
            (window->windowFlags() & Qt::FramelessWindowHint)) {
            return;
        }
        window->setProperty(kInstalled, true);
        // Qt 6 creates a window before it polishes it, so the platform window usually exists by
        // now, though it is not on screen yet: it is told directly, before it is first mapped.
        const Qt::WindowFlags flags = window->windowFlags() | Qt::FramelessWindowHint;
        window->overrideWindowFlags(flags);
        if (window->windowHandle() != nullptr) window->windowHandle()->setFlags(flags);
        // Its background is drawn here (QEvent::Paint).
        theme::make_see_through(window);
        window->setProperty(kMargins, QVariant::fromValue(window->contentsMargins()));
        fit_margins(window);
        if (window->property(kBarless).toBool()) return;
        window->setMouseTracking(true);
        auto* bar = new Bar(window);
        window->setProperty(kBar, QVariant::fromValue(bar));
        bar->setGeometry(1, 1, window->width() - 2, bar_height());
        bar->show();
    }

    // The look changed: the corners, the bar's style and its height may have.
    static void refit(QWidget* window) {
        if (!window->property(kInstalled).toBool()) return;
        fit_margins(window);
        if (auto* bar = window->property(kBar).value<Bar*>()) {
            if (bar->built_compact() != theme::compact_title()) bar->build();
            bar->setGeometry(1, 1, window->width() - 2, bar_height());
            bar->refont();
        }
        window->update();
    }
};

}

void install() { qApp->installEventFilter(new Installer()); }

}
