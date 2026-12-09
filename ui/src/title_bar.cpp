#include "title_bar.h"

#include "theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QWindow>

#include <algorithm>
#include <vector>

#ifdef STUD_HAS_KWINDOWSYSTEM
#include <KWindowEffects>
#include <KWindowShadow>
#endif

namespace stud::ui::title_bar {
namespace {

constexpr int kHeight = 44;  // Quadra's header bar with its buttons in it (grid.css headerbar)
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

QImage shadow_image() {
    const int r = kShadowReach;
    const int size = 4 * r;
    std::vector<float> alpha(size_t(size) * size, 0.0f);
    for (int y = r + kShadowDrop; y < std::min(size, 3 * r + kShadowDrop); ++y) {
        for (int x = r; x < 3 * r; ++x) alpha[size_t(y) * size + x] = 0.5f;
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
    return image;
}

void set_shadow(QWidget* window, bool shown) {
    if (window->windowHandle() == nullptr) return;
    auto* shadow = window->findChild<KWindowShadow*>(QString(), Qt::FindDirectChildrenOnly);
    if (shadow == nullptr) {
        static const QImage image = shadow_image();
        const int r = kShadowReach;
        const auto tile = [](const QRect& part) {
            auto t = KWindowShadowTile::Ptr::create();
            t->setImage(image.copy(part));
            return t;
        };
        static const KWindowShadowTile::Ptr tiles[8] = {
            tile({0, 0, r, r}),         tile({2 * r, 0, 1, r}),     tile({3 * r, 0, r, r}),
            tile({3 * r, 2 * r, r, 1}), tile({3 * r, 3 * r, r, r}), tile({2 * r, 3 * r, 1, r}),
            tile({0, 3 * r, r, r}),     tile({0, 2 * r, r, 1}),
        };
        shadow = new KWindowShadow(window);
        shadow->setTopLeftTile(tiles[0]);
        shadow->setTopTile(tiles[1]);
        shadow->setTopRightTile(tiles[2]);
        shadow->setRightTile(tiles[3]);
        shadow->setBottomRightTile(tiles[4]);
        shadow->setBottomTile(tiles[5]);
        shadow->setBottomLeftTile(tiles[6]);
        shadow->setLeftTile(tiles[7]);
        shadow->setPadding(QMargins(r, r, r, r));
        shadow->setWindow(window->windowHandle());
    }
    if (shown && !shadow->isCreated()) shadow->create();
    if (!shown && shadow->isCreated()) shadow->destroy();
}

void set_blur(QWidget* window) {
    const char* const kBlurred = "stud-title-bar-blur";
    const bool blur = theme::blur_behind();
    if (window->windowHandle() == nullptr || window->property(kBlurred).toBool() == blur) return;
    window->setProperty(kBlurred, blur);
    KWindowEffects::enableBlurBehind(window->windowHandle(), blur);
}
#endif

// One of the window's controls: a glyph drawn in the bar's colours (grid.css windowcontrols).
class Control : public QAbstractButton {
public:
    enum Kind { Minimise, Maximise, Close };
    Control(Kind kind, QWidget* parent) : QAbstractButton(parent), kind_(kind) {
        setFixedSize(34, 30);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setToolTip(kind == Minimise ? QApplication::translate("TitleBar", "Minimise")
                   : kind == Maximise ? QApplication::translate("TitleBar", "Maximise")
                                      : QApplication::translate("TitleBar", "Close"));
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const bool hot = underMouse();
        if (hot) p.fillRect(rect(), theme::kRaised);
        p.setPen(QPen(hot ? theme::kText : theme::kSecondary, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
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
    Kind kind_;
};

class Bar : public QWidget {
public:
    explicit Bar(QWidget* window) : QWidget(window), window_(window) {
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(14, 0, 10, 0);
        row->setSpacing(6);
        auto* icon = new QLabel(this);
        icon->setPixmap(QApplication::windowIcon().pixmap(20, 20));
        icon->setFixedWidth(20);
        // The title centred, as Quadra's dialogs have it: mono, in the accent.
        title_ = new QLabel(this);
        title_->setFont(theme::mono_font(12));
        title_->setTextFormat(Qt::PlainText);
        title_->setAlignment(Qt::AlignCenter);
        title_->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->addWidget(icon);
        row->addStretch(1);
        if (window->windowType() != Qt::Dialog) {
            auto* minimise = new Control(Control::Minimise, this);
            connect(minimise, &QAbstractButton::clicked, window, &QWidget::showMinimized);
            row->addWidget(minimise);
            if (resizable(window)) {
                auto* maximise = new Control(Control::Maximise, this);
                connect(maximise, &QAbstractButton::clicked, this, [this] { toggle(); });
                row->addWidget(maximise);
            }
        }
        auto* close = new Control(Control::Close, this);
        connect(close, &QAbstractButton::clicked, window, &QWidget::close);
        row->addWidget(close);
        retitle();
    }

    void retitle() { title_->setText(window_->windowTitle()); }

protected:
    void paintEvent(QPaintEvent*) override {
        // The title is in the accent, which can change while the window is open.
        if (title_->palette().color(QPalette::WindowText) != theme::kAccent) {
            QPalette accent = title_->palette();
            accent.setColor(QPalette::WindowText, theme::kAccent);
            title_->setPalette(accent);
        }
        QPainter p(this);
        p.fillRect(rect(), theme::kBar);
        theme::line(&p, 0, height() - 1, width(), theme::kLine);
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
};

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
#ifdef STUD_HAS_KWINDOWSYSTEM
            // Sent to every window when the look changes.
            case QEvent::ApplicationPaletteChange:
                if (window->property(kInstalled).toBool()) set_blur(window);
                break;
            case QEvent::Show:
                if (window->property(kInstalled).toBool()) {
                    set_blur(window);
                    set_shadow(window, !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)));
                }
                break;
#endif
            case QEvent::Resize:
            case QEvent::WindowTitleChange:
            case QEvent::WindowStateChange:
#ifdef STUD_HAS_KWINDOWSYSTEM
                if (event->type() == QEvent::WindowStateChange && window->property(kInstalled).toBool()) {
                    set_shadow(window, !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)));
                }
#endif
                if (auto* bar = window->property(kBar).value<Bar*>()) {
                    bar->setGeometry(1, 1, window->width() - 2, kHeight);
                    bar->raise();
                    bar->retitle();
                    bar->update();
                }
                break;
            case QEvent::Paint:
                if (window->windowType() == Qt::Window || window->windowType() == Qt::Dialog) {
                    QPainter p(window);
                    theme::paint_background(&p, window->rect());
                    // The window itself is square, so its outline is too.
                    if (window->property(kInstalled).toBool()) theme::outline(&p, window->rect(), theme::kOutline, false);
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
        const QMargins m = window->contentsMargins();
        if (window->property(kBarless).toBool()) {
            window->setContentsMargins(m.left() + 1, m.top() + 1, m.right() + 1, m.bottom() + 1);
            return;
        }
        window->setContentsMargins(m.left() + kEdge, m.top() + 1 + kHeight, m.right() + kEdge, m.bottom() + kEdge);
        window->setMouseTracking(true);
        auto* bar = new Bar(window);
        window->setProperty(kBar, QVariant::fromValue(bar));
        bar->setGeometry(1, 1, window->width() - 2, kHeight);
        bar->show();
    }
};

}

void install() { qApp->installEventFilter(new Installer()); }

}
