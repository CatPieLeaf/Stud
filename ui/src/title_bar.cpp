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

namespace stud::ui::title_bar {
namespace {

constexpr int kHeight = 44;  // Quadra's header bar with its buttons in it (grid.css headerbar)
constexpr int kEdge = 4;     // how far in from the outline a press resizes
const char* const kInstalled = "stud-title-bar";
const char* const kBar = "stud-title-bar-widget";

bool resizable(const QWidget* window) { return window->minimumSize() != window->maximumSize(); }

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
        if (hot) p.fillRect(rect(), kind_ == Close ? QColor(255, 255, 255, 51) : theme::kRaised);
        p.setPen(QPen(hot ? theme::kText : theme::kSecondary, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF g = QRectF(0, 0, 10, 10).translated(QPointF(width() - 10, height() - 10) / 2);
        if (kind_ == Minimise) {
            p.drawLine(QPointF(g.left() + 1, g.bottom()), QPointF(g.right() - 1, g.bottom()));
        } else if (kind_ == Maximise) {
            p.drawRect(g.adjusted(1.5, 1.5, -1.5, -1.5));
            if (window()->isMaximized()) p.drawRect(g.adjusted(2, -2, 2, -2));
        } else {
            p.drawLine(g.topLeft(), g.bottomRight());
            p.drawLine(g.topRight(), g.bottomLeft());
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
        title_->setStyleSheet(QStringLiteral("color: #a6c8ff;"));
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
        QPainter p(this);
        p.fillRect(rect(), theme::kBar);
        p.fillRect(QRect(0, height() - 1, width(), 1), theme::kLine);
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
        if (window == nullptr || !window->isWindow()) return false;
        switch (event->type()) {
            case QEvent::Polish:
                adopt(window);
                break;
            case QEvent::Resize:
            case QEvent::WindowTitleChange:
            case QEvent::WindowStateChange:
                if (auto* bar = window->property(kBar).value<Bar*>()) {
                    bar->setGeometry(1, 1, window->width() - 2, kHeight);
                    bar->raise();
                    bar->retitle();
                    bar->update();
                }
                break;
            case QEvent::Paint:
                if (window->property(kInstalled).toBool()) {
                    QPainter p(window);
                    p.setPen(theme::kOutline);
                    p.drawRect(window->rect().adjusted(0, 0, -1, -1));
                }
                break;
            case QEvent::MouseMove:
            case QEvent::MouseButtonPress:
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
        const QMargins m = window->contentsMargins();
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
