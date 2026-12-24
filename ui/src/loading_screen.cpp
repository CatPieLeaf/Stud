#include "loading_screen.h"
#include "quotes.h"
#include "theme.h"

#include "carousel.h"
#include "cube_view.h"
#include "logo_view.h"
#include "mono_icon.h"
#include "screenshots.h"
#include "surface.h"
#include "title_bar.h"
#include "stud/settings.h"

#ifdef STUD_HAS_LAYERSHELL
#include <LayerShellQt/window.h>
#include <wayland-client.h>
#endif

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QDialog>
#include <QRandomGenerator>
#include <QStringList>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <string_view>

namespace stud::ui {
namespace {

// How far loading is, drawn in studs or as a ring. Without an end in sight, something goes round.
class Progress : public QProgressBar {
public:
    enum Shape { Row, Baseplate, Ring };
    static constexpr int kInRow = 12, kColumns = 16, kRows = 8;

    Progress(Shape shape, QWidget* parent) : QProgressBar(parent), shape_(shape) {}

    QSize sizeHint() const override {
        switch (shape_) {
            case Row: return {kInRow * kStud + (kInRow - 1) * 7, kStud};
            case Baseplate: return {kColumns * (kStud + kGap) - kGap, kRows * (kStud + kGap) - kGap};
            case Ring: break;
        }
        return {204, 204};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool busy = maximum() <= minimum();
        const double done = busy ? 0 : double(value() - minimum()) / (maximum() - minimum());
        const double turn = double(QDateTime::currentMSecsSinceEpoch() % kTurnMs) / kTurnMs;
        if (shape_ == Ring) {
            constexpr double kThick = 12;
            const QRectF ring = QRectF(rect()).adjusted(kThick, kThick, -kThick, -kThick);
            p.setPen(QPen(theme::kLine, kThick));
            p.drawEllipse(ring);
            p.setPen(QPen(theme::kAccent, kThick, Qt::SolidLine, Qt::FlatCap));
            const double from = busy ? 90 - 360 * turn : 90;
            p.drawArc(ring, int(from * 16), int(-(busy ? 0.25 : done) * 360 * 16));
        } else if (shape_ == Row) {
            const int lit = int(std::lround(done * kInRow)), head = int(turn * kInRow);
            for (int i = 0; i < kInRow; ++i) {
                const bool on = busy ? (head - i + kInRow) % kInRow < 4 : i < lit;
                theme::draw_stud(&p, QRectF(i * (kStud + 7), 0, kStud, kStud), on);
            }
        } else {
            const int lit = int(std::lround(done * kColumns * kRows));
            for (int column = 0; column < kColumns; ++column) {
                // A wave going across.
                const double height = kRows * (0.5 + 0.3 * std::sin(2 * M_PI * (double(column) / kColumns - turn)));
                for (int up = 0; up < kRows; ++up) {
                    const bool on = busy ? up < std::lround(height) : place(column, up) < lit;
                    theme::draw_stud(&p, QRectF(column * (kStud + kGap), (kRows - 1 - up) * (kStud + kGap), kStud, kStud), on);
                }
            }
        }
        if (!busy) return;
        // Drawn again for as long as it is on screen: a hidden one is not painted.
        QTimer::singleShot(16, this, [this] { update(); });
    }

private:
    static constexpr int kStud = 24, kGap = 3, kTurnMs = 1500;

    // When the stud there is placed: a hill growing from the middle of the lowest row.
    static int place(int column, int up) {
        static const auto places = [] {
            std::array<std::pair<double, int>, kColumns * kRows> order;
            for (int i = 0; i < kColumns * kRows; ++i) {
                order[size_t(i)] = {i / kColumns + 0.35 * std::abs(i % kColumns - (kColumns - 1) / 2.0), i};
            }
            std::ranges::sort(order);
            std::array<int, kColumns * kRows> result{};
            for (int i = 0; i < kColumns * kRows; ++i) result[size_t(order[size_t(i)].second)] = i;
            return result;
        }();
        return places[size_t(up * kColumns + column)];
    }

    Shape shape_;
};

// What is done already, ticked, the last at the bottom.
class Done : public QWidget {
public:
    static constexpr int kShown = 3, kMark = 18, kIn = 30;
    explicit Done(QWidget* parent) : QWidget(parent) { setFixedHeight(0); }

    void add(const QString& step) {
        steps_.append(step);
        if (steps_.size() > kShown) steps_.removeFirst();
        setFixedHeight(int(steps_.size()) * line());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < steps_.size(); ++i) {
            const QRect row(0, i * line(), width(), line());
            const QRect mark(0, row.center().y() - kMark / 2, kMark, kMark);
            p.fillRect(mark, theme::kAccent);
            p.setPen(QPen(theme::on_accent(), 2.5));
            p.drawPolyline(QPolygonF({mark.topLeft() + QPointF(4, 9), mark.topLeft() + QPointF(8, 13), mark.topLeft() + QPointF(14, 5)}));
            p.setPen(palette().color(QPalette::WindowText));
            p.drawText(row.adjusted(kIn, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(steps_.at(i), Qt::ElideRight, width() - kIn));
        }
    }

private:
    int line() const { return std::max(kMark, fontMetrics().height()) + 12; }
    QStringList steps_;
};

struct Screen {
    std::string position = "center";  // loading_position in settings.h
    std::unique_ptr<QWidget> window;
    QLabel* label = nullptr;
    QPushButton* cancel = nullptr;
    QProgressBar* bar = nullptr;
    QTimer* timer = nullptr;
    QStringList lines;
    qsizetype last = -1;
    QLabel* percent = nullptr;  // in the designs that show it
    Done* done = nullptr;       // in the one with steps
    QString step;               // what show_loading_text() said last
    QSize size;                 // at least
    bool preview = false;
    bool lines_on = false;
    bool text_on = false;
    bool cancelled = false;
    std::function<void()> on_cancel;
};

Screen& screen() {
    static Screen s;
    return s;
}

#ifdef STUD_HAS_LAYERSHELL
// Asked on a queue of its own, so none of Qt's events are handled meanwhile.
bool desktop_has_layers() {
    static const bool has = [] {
        auto* app = qApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        if (app == nullptr || app->display() == nullptr) return false;
        wl_event_queue* queue = wl_display_create_queue(app->display());
        auto* display = static_cast<wl_display*>(wl_proxy_create_wrapper(app->display()));
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(display), queue);
        wl_registry* registry = wl_display_get_registry(display);
        wl_proxy_wrapper_destroy(display);
        static const wl_registry_listener listener = {
            [](void* found, wl_registry*, uint32_t, const char* name, uint32_t) {
                if (std::string_view(name) == "zwlr_layer_shell_v1") *static_cast<bool*>(found) = true;
            },
            [](void*, wl_registry*, uint32_t) {}};
        bool found = false;
        wl_registry_add_listener(registry, &listener, &found);
        wl_display_roundtrip_queue(app->display(), queue);
        wl_registry_destroy(registry);
        wl_event_queue_destroy(queue);
        return found;
    }();
    return has;
}

// The window, not shown yet, made a layer held to its sides of the display.
void place_layer(QWidget* window, const QString& at) {
    using Layer = LayerShellQt::Window;
    window->winId();
    Layer* layer = Layer::get(window->windowHandle());
    Layer::Anchors sides = at.startsWith(QLatin1String("top")) ? Layer::AnchorTop : Layer::AnchorBottom;
    if (at.endsWith(QLatin1String("left"))) sides |= Layer::AnchorLeft;
    if (at.endsWith(QLatin1String("right"))) sides |= Layer::AnchorRight;
    layer->setAnchors(sides);
    const int away = theme::layout_unit();
    layer->setMargins({away, away, away, away});
    layer->setLayer(Layer::LayerTop);
    layer->setKeyboardInteractivity(Layer::KeyboardInteractivityOnDemand);
    layer->setScope(QStringLiteral("stud-loading"));
}
#endif

// Puts the window at its place on the display, `size` big, a line's height off the edges.
void place(const QSize& size) {
    Screen& s = screen();
    if (s.position == "center") return;
    const QString at = QString::fromStdString(s.position);
    const int away = theme::layout_unit();
    const QRect room = s.window->screen()->availableGeometry().adjusted(away, away, -away, -away);
    const Qt::Alignment sides = (at.startsWith(QLatin1String("top")) ? Qt::AlignTop : Qt::AlignBottom) |
                                (at.endsWith(QLatin1String("left")) ? Qt::AlignLeft : at.endsWith(QLatin1String("right")) ? Qt::AlignRight : Qt::AlignHCenter);
    s.window->move(QStyle::alignedRect(Qt::LeftToRight, sides, size, room).topLeft());
}


void fit() {
    Screen& s = screen();
    if (s.window == nullptr) return;
    const QSize size(s.size.width(), std::max(s.size.height(), s.window->layout()->totalHeightForWidth(s.size.width())));
    s.window->setFixedSize(size);
    s.window->resize(size);  // also when only the window's own size is off
    place(size);
}

void next_line() {
    Screen& s = screen();
    if (s.lines.isEmpty() || s.text_on) return;
    // Never the same line twice in a row.
    qsizetype i = QRandomGenerator::global()->bounded(s.lines.size());
    if (s.lines.size() > 1 && i == s.last) i = (i + 1) % s.lines.size();
    s.last = i;
    s.label->setText(s.lines.at(i));
    fit();
}

// Makes the window, not yet on screen: it is first shown with its contents and size final, since
// a size changed before the compositor's first answer is lost.
QHBoxLayout* across(int spacing) {
    auto* line = new QHBoxLayout();
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(spacing);
    return line;
}

QWidget* cube(int side) {
    auto* stud = new CubeView();  // the layout it goes into gives it a parent
    stud->setFixedSize(side, side);
    return stud;
}

void embolden(QLabel* label, double by) {
    QFont font = label->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * by);
    label->setFont(font);
}

// Puts the parts of `s` where `design` has them.
void arrange(Screen& s, const std::string& design, const stud::config::StudSettings& settings) {
    QWidget* window = s.window.get();
    auto* layout = new QVBoxLayout(window);
    const int gap = theme::layout_unit();
    const auto margins = [layout](int left, int top, int right, int bottom, int spacing) {
        layout->setContentsMargins(left, top, right, bottom);
        layout->setSpacing(spacing);
    };
    const auto left = [&s] { s.label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter); };
    // A cross in place of the button's name.
    const auto cross = [&s] {
        s.cancel->setToolTip(s.cancel->text());
        s.cancel->setText(QString());
        s.cancel->setIcon(mono_icon("window-close", QStyle::SP_TitleBarCloseButton));
        s.cancel->setFixedSize(36, 36);
    };
    const auto percent = [&s, window] {
        s.percent = new QLabel(window);
        return s.percent;
    };
    if (design == "studs") {
        s.size = {440, 300};
        margins(32, 24, 32, 22, gap);
        embolden(s.label, 1.15);
        layout->addWidget(cube(108), 0, Qt::AlignHCenter);
        layout->addStretch();
        layout->addWidget(s.label);
        layout->addWidget(s.bar, 0, Qt::AlignHCenter);
        layout->addStretch();
        layout->addWidget(s.cancel, 0, Qt::AlignHCenter);
    } else if (design == "ring") {
        s.size = {320, 372};
        margins(24, 24, 24, 22, gap);
        embolden(s.label, 1.1);
        auto* round = new QGridLayout();
        round->addWidget(s.bar, 0, 0, Qt::AlignCenter);
        QWidget* stud = cube(112);
        round->addWidget(stud, 0, 0, Qt::AlignCenter);
        stud->raise();
        layout->addLayout(round);
        layout->addStretch();
        layout->addWidget(s.label);
        layout->addStretch();
        layout->addWidget(s.cancel, 0, Qt::AlignHCenter);
    } else if (design == "tall") {
        s.size = {300, 400};
        margins(28, 24, 28, 24, gap / 2);
        layout->addWidget(cube(132), 0, Qt::AlignHCenter);
        layout->addWidget(new LogoView(176, true, window), 0, Qt::AlignHCenter);
        layout->addStretch();
        layout->addWidget(s.label);
        s.bar->setFixedHeight(12);
        layout->addWidget(s.bar);
        layout->addStretch();
        layout->addWidget(s.cancel, 0, Qt::AlignHCenter);
    } else if (design == "baseplate") {
        s.size = {480, 330};
        margins(24, 24, 24, 20, gap);
        layout->addWidget(s.bar, 0, Qt::AlignHCenter);
        layout->addStretch();
        auto* line = across(14);
        line->addWidget(cube(48));
        auto* words = new QVBoxLayout();
        words->setSpacing(0);
        embolden(s.label, 1.1);
        left();
        words->addWidget(s.label);
        words->addWidget(percent());
        line->addLayout(words, 1);
        line->addWidget(s.cancel);
        layout->addLayout(line);
    } else if (design == "splash") {
        s.size = {720, 405};
        margins(0, 0, 0, 0, 0);
        auto* logo = across(0);
        logo->addStretch();
        logo->addWidget(cube(150));
        logo->addWidget(new LogoView(250, true, window));
        logo->addStretch();
        layout->addStretch();
        layout->addLayout(logo);
        layout->addStretch();
        auto* line = across(gap);
        line->setContentsMargins(24, 0, 24, 18);
        left();
        line->addWidget(s.label, 1);
        embolden(percent(), 1);
        line->addWidget(s.percent);
        line->addWidget(s.cancel);
        layout->addLayout(line);
        s.bar->setFixedHeight(10);
        layout->addWidget(s.bar);
    } else if (design == "picture") {
        s.size = {720, 405};
        margins(0, 0, 0, 0, 0);
        auto* over = new QGridLayout();
        over->setContentsMargins(0, 0, 0, 0);
        if (const QStringList files = screenshots::all(screenshots::folder(settings.screenshots_folder)); !files.isEmpty()) {
            auto* picture = new Carousel(files, false, window);
            picture->setAttribute(Qt::WA_TransparentForMouseEvents);
            picture->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
            over->addWidget(picture, 0, 0);
        }
        auto* logo = new QWidget(window);
        auto* line = new QHBoxLayout(logo);
        line->setContentsMargins(24, 16, 0, 0);
        line->setSpacing(0);
        line->addWidget(cube(64));
        line->addWidget(new LogoView(116, true, logo));
        over->addWidget(logo, 0, 0, Qt::AlignLeft | Qt::AlignTop);
        logo->raise();
        layout->addLayout(over, 1);
        auto* panel = new Surface(window, Surface::Panel, Qt::TopEdge);
        auto* foot = new QHBoxLayout(panel);
        foot->setContentsMargins(24, 16, 24, 18);
        foot->setSpacing(24);
        auto* words = new QVBoxLayout();
        words->setSpacing(10);
        embolden(s.label, 1);
        left();
        words->addWidget(s.label);
        words->addWidget(s.bar);
        foot->addLayout(words, 1);
        foot->addWidget(s.cancel);
        layout->addWidget(panel);
    } else if (design == "steps") {
        s.size = {560, 290};
        margins(0, 0, 0, 0, 0);
        auto* halves = across(0);
        auto* panel = new Surface(window, Surface::Panel, Qt::RightEdge);
        panel->setFixedWidth(196);
        auto* logo = new QVBoxLayout(panel);
        logo->setSpacing(0);
        logo->addStretch();
        logo->addWidget(cube(104), 0, Qt::AlignHCenter);
        logo->addWidget(new LogoView(136, true, window), 0, Qt::AlignHCenter);
        logo->addStretch();
        halves->addWidget(panel);
        auto* right = new QVBoxLayout();
        right->setContentsMargins(28, 24, 28, 22);
        right->setSpacing(6);
        s.done = new Done(window);
        right->addWidget(s.done);
        embolden(s.label, 1);
        left();
        // In line with what is done.
        s.label->setContentsMargins(Done::kIn, 0, 0, 0);
        right->addWidget(s.label);
        right->addStretch();
        auto* line = across(20);
        line->addWidget(s.bar, 1);
        line->addWidget(s.cancel);
        right->addLayout(line);
        halves->addLayout(right, 1);
        layout->addLayout(halves);
    } else if (design == "strip" || design == "corner") {
        const bool strip = design == "strip";
        s.size = strip ? QSize(520, 112) : QSize(340, 84);
        margins(0, 0, 0, 0, 0);
        auto* line = across(strip ? 20 : 14);
        line->setContentsMargins(strip ? 24 : 16, 0, strip ? 24 : 16, 0);
        line->addWidget(cube(strip ? 68 : 46));
        auto* words = new QVBoxLayout();
        words->setSpacing(12);
        embolden(s.label, strip ? 1.1 : 1);
        left();
        words->addStretch();
        words->addWidget(s.label);
        if (strip) words->addWidget(s.bar);
        words->addStretch();
        line->addLayout(words, 1);
        cross();
        line->addWidget(s.cancel);
        layout->addLayout(line, 1);
        if (!strip) {
            s.bar->setFixedHeight(6);
            layout->addWidget(s.bar);
        }
    } else {
        const bool wide = design == "wide";
        const Qt::Alignment side = wide ? Qt::AlignLeft : Qt::AlignHCenter;
        s.size = {wide ? 440 : 360, 0};
        margins(gap, gap, gap, gap, gap / 2);
        if (wide) left();
        layout->addWidget(cube(wide ? 96 : 128), 0, side);
        layout->addWidget(s.label);
        if (!wide) layout->addSpacing(gap / 2);
        layout->addWidget(s.bar);
        layout->addSpacing(gap / 2);
        layout->addWidget(s.cancel, 0, wide ? Qt::AlignRight : Qt::AlignHCenter);
    }
}

void make_parts(Screen& s, const std::string& design) {
    s.label = new QLabel(s.window.get());
    s.label->setTextFormat(Qt::PlainText);
    s.label->setAlignment(Qt::AlignCenter);
    s.label->setWordWrap(true);
    s.bar = design == "studs"       ? new Progress(Progress::Row, s.window.get())
            : design == "baseplate" ? new Progress(Progress::Baseplate, s.window.get())
            : design == "ring"      ? new Progress(Progress::Ring, s.window.get())
                                    : new QProgressBar(s.window.get());
    s.bar->setRange(0, 0);
    s.bar->setTextVisible(false);
    if (design != "studs" && design != "baseplate" && design != "ring") s.bar->setFixedHeight(theme::layout_unit() / 2);
    s.cancel = new QPushButton(QCoreApplication::translate("stud::ui::LoadingScreen", "Cancel"), s.window.get());
    s.cancel->hide();
}

// `design`: one of loading_layout's in settings.h, or "" for the one saved.
void build(std::string design = {}, const std::string& position = {}) {
    Screen& s = screen();
    if (s.window != nullptr) return;
    // A frame of Stud's own, with no bar: nothing here can be moved, minimised or maximised.
    s.window = std::make_unique<QWidget>(nullptr, Qt::Dialog);
    s.window->setWindowTitle(QStringLiteral("Stud"));
    s.window->setProperty(title_bar::kBarlessProperty, true);
    stud::config::StudSettings settings;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const stud::config::SettingsError&) {
    }
    if (design.empty()) design = settings.loading_layout;
    s.position = position.empty() ? settings.loading_position : position;
    make_parts(s, design);
    QObject::connect(s.cancel, &QPushButton::clicked, s.window.get(), []() {
        Screen& screen_ = screen();
        screen_.cancelled = !screen_.preview;
        // Closing the screen destroys this button, so only after its click is over.
        std::function<void()> on_cancel = std::move(screen_.on_cancel);
        QTimer::singleShot(0, qApp, [on_cancel]() {
            close_loading_screen();
            if (on_cancel) on_cancel();
        });
    });
    arrange(s, design, settings);
#ifdef STUD_HAS_LAYERSHELL
    if (s.position != "center" && desktop_has_layers()) place_layer(s.window.get(), QString::fromStdString(s.position));
#endif
    for (QWidget* part : s.window->findChildren<QWidget*>()) {
        if (part != s.cancel && part != s.percent) part->show();
    }
    s.timer = new QTimer(s.window.get());
    s.timer->setInterval(kQuoteIntervalMs);
    QObject::connect(s.timer, &QTimer::timeout, s.window.get(), next_line);
}

// What was going on is over.
void finish_step(Screen& s) {
    if (s.done != nullptr && !s.step.isEmpty()) s.done->add(s.step);
    s.step.clear();
}

void raise() {
    Screen& s = screen();
    fit();
    s.window->show();
    s.window->raise();
    // Painted now: what follows may not return to an event loop for a
    // moment (unpacking, building, starting the other processes).
    QCoreApplication::processEvents();
}

// Rotated every two seconds while Roblox starts.
const char* const kLoadingLines[] = {
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Preparing Roblox..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Spawning noobs..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Invoking guests..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Measuring studs..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Harvesting Tix..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Anchoring parts..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Warming up the baseplate..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Teaching noobs to jump..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Waking the server up..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Spinning the stud..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Finding the last checkpoint..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Checking under the map..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Taming the zombies..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Gluing the decals..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Saying hello to the server..."),
    QT_TRANSLATE_NOOP("stud::ui::LoadingScreen", "Almost there..."),
};
}  // namespace

bool can_place_loading_screen() {
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) return true;
#ifdef STUD_HAS_LAYERSHELL
    return desktop_has_layers();
#else
    return false;
#endif
}

void show_loading_lines(std::function<void()> on_cancel) {
    Screen& s = screen();
    if (s.preview) close_loading_screen();
    s.on_cancel = std::move(on_cancel);
    s.lines.clear();
    for (const char* line : kLoadingLines) {
        s.lines.append(QCoreApplication::translate("stud::ui::LoadingScreen", line));
    }
    try {
        const auto settings = stud::config::load_settings(stud::config::default_config_path());
        s.lines = with_own_lines(s.lines, settings.loading_quotes, settings.only_own_quotes);
    } catch (const stud::config::SettingsError&) {
    }
    s.lines_on = true;
    build();
    s.cancel->setVisible(s.on_cancel != nullptr);
    next_line();
    raise();
    s.timer->start();
}

bool loading_cancelled() { return screen().cancelled; }

void show_loading_text(const QString& text) {
    Screen& s = screen();
    s.text_on = true;
    build();
    if (s.step != text) finish_step(s);
    s.step = text;
    s.label->setText(text);
    raise();
}

void set_loading_progress(int percent) {
    Screen& s = screen();
    if (s.bar == nullptr) return;
    if (s.percent != nullptr) {
        s.percent->setText(QStringLiteral("%1%").arg(percent));
        s.percent->setVisible(percent >= 0);
    }
    if (percent < 0) {
        s.bar->setRange(0, 0);
    } else {
        s.bar->setRange(0, 100);
        s.bar->setValue(percent);
    }
}

void clear_loading_text() {
    Screen& s = screen();
    set_loading_progress(-1);
    if (!s.text_on) return;
    s.text_on = false;
    finish_step(s);
    if (s.lines_on) {
        next_line();
    } else if (s.window != nullptr) {
        s.window->hide();
    }
}

void close_loading_screen() {
    Screen& s = screen();
    s.lines_on = false;
    s.text_on = false;
    s.preview = false;
    s.step.clear();
    s.percent = nullptr;
    s.done = nullptr;
    s.window.reset();
    s.label = nullptr;
    s.cancel = nullptr;
    s.bar = nullptr;
    s.timer = nullptr;
}

std::unique_ptr<QWidget> loading_picture(const stud::config::StudSettings& settings) {
    Screen s;
    s.window = std::make_unique<QDialog>();
    s.window->setProperty(title_bar::kBarlessProperty, true);
    make_parts(s, settings.loading_layout);
    arrange(s, settings.loading_layout, settings);
    s.label->setText(QCoreApplication::translate("stud::ui::LoadingScreen", kLoadingLines[0]));
    s.bar->setRange(0, 100);
    s.bar->setValue(60);
    if (s.percent != nullptr) s.percent->setText(QStringLiteral("60%"));
    s.cancel->show();
    s.window->setFixedSize(s.size.width(), std::max(s.size.height(), s.window->layout()->totalHeightForWidth(s.size.width())));
    return std::move(s.window);
}

void preview_loading_screen(const std::string& design, const std::string& position) {
    Screen& s = screen();
    if (s.window != nullptr && !s.preview) return;  // Roblox is starting
    close_loading_screen();
    build(design, position);
    show_loading_lines([] {});
    s.cancelled = false;
    if (s.window == nullptr) return;  // cancelled already
    s.preview = true;
    // What a launch goes through, in a few seconds.
    auto* time = new QTimer(s.window.get());
    QObject::connect(time, &QTimer::timeout, s.window.get(), [clock = [] { QElapsedTimer t; t.start(); return t; }()] {
        constexpr int kCheckMs = 1500, kDownloadMs = 5000, kStartMs = 8000;
        const auto now = clock.elapsed();
        const QString name = QStringLiteral("Roblox Player");
        // Told once, as each telling brings the window forward.
        const auto tell = [](const QString& text) {
            if (screen().step != text) show_loading_text(text);
        };
        if (!screen().window->isVisible()) {
            QTimer::singleShot(0, qApp, [] { stop_loading_preview(); });
        } else if (now < kCheckMs) {
            tell(QCoreApplication::translate("stud::ui::client", "Checking for %1 updates").arg(name));
        } else if (now < kDownloadMs) {
            tell(QCoreApplication::translate("stud::ui::client", "Downloading %1 %2").arg(name, QString()).trimmed());
            set_loading_progress(int((now - kCheckMs) * 100 / (kDownloadMs - kCheckMs)));
        } else if (now < kStartMs) {
            clear_loading_text();
        } else {
            QTimer::singleShot(0, qApp, [] { stop_loading_preview(); });
        }
    });
    time->start(40);
}

void stop_loading_preview() {
    if (screen().preview) close_loading_screen();
}

}  // namespace stud::ui
