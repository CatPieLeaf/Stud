#include "loading_screen.h"
#include "quotes.h"
#include "theme.h"

#include "cube_view.h"
#include "title_bar.h"
#include "stud/settings.h"

#include <QCoreApplication>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <functional>
#include <memory>

namespace stud::ui {
namespace {

struct Screen {
    std::unique_ptr<QWidget> window;
    QLabel* label = nullptr;
    QPushButton* cancel = nullptr;
    QProgressBar* bar = nullptr;
    QTimer* timer = nullptr;
    QStringList lines;
    qsizetype last = -1;
    bool wide = false;
    bool lines_on = false;
    bool text_on = false;
    bool cancelled = false;
    std::function<void()> on_cancel;
};

Screen& screen() {
    static Screen s;
    return s;
}

// The window's width, as it always was; its height is what the contents need
// at that width, so lines wrap rather than widen it, and it cannot be resized.
constexpr int kWidth = 360;
constexpr int kWideWidth = 440;  // the wide layout's

void fit() {
    Screen& s = screen();
    if (s.window == nullptr) return;
    const int width = s.wide ? kWideWidth : kWidth;
    const QSize size(width, s.window->layout()->totalHeightForWidth(width));
    s.window->setFixedSize(size);
    s.window->resize(size);  // also when only the window's own size is off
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
void build() {
    Screen& s = screen();
    if (s.window == nullptr) {
        // A dialog of a fixed size: tiling window managers float both.
        s.window = std::make_unique<QWidget>(nullptr, Qt::Dialog);
        s.window->setWindowTitle(QStringLiteral("Stud"));
        s.window->setProperty(title_bar::kBarlessProperty, true);
        try {
            s.wide = stud::config::load_settings(stud::config::default_config_path()).loading_layout == "wide";
        } catch (const stud::config::SettingsError&) {
            s.wide = false;
        }
        auto* layout = new QVBoxLayout(s.window.get());
        const int gap = theme::layout_unit();
        layout->setContentsMargins(gap, gap, gap, gap);
        layout->setSpacing(gap / 2);
        auto* stud = new CubeView(s.window.get());
        const int side = s.wide ? 96 : 128;
        stud->setFixedSize(side, side);
        s.label = new QLabel(s.window.get());
        s.label->setTextFormat(Qt::PlainText);
        s.label->setAlignment(s.wide ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter);
        s.label->setWordWrap(true);
        // A moving bar while nobody knows how far along it is; a progress bar
        // while something says (a download, the unpacking).
        s.bar = new QProgressBar(s.window.get());
        s.bar->setRange(0, 0);
        s.bar->setTextVisible(false);
        s.bar->setFixedHeight(gap / 2);
        s.cancel = new QPushButton(QCoreApplication::translate("stud::ui::LoadingScreen", "Cancel"), s.window.get());
        s.cancel->hide();
        QObject::connect(s.cancel, &QPushButton::clicked, s.window.get(), []() {
            Screen& screen_ = screen();
            screen_.cancelled = true;
            // Taken before the window goes: closing it destroys this button.
            std::function<void()> on_cancel = std::move(screen_.on_cancel);
            QTimer::singleShot(0, qApp, [on_cancel]() {
                close_loading_screen();
                if (on_cancel) on_cancel();
            });
        });
        if (s.wide) {
            layout->addWidget(stud, 0, Qt::AlignLeft);
            layout->addWidget(s.label);
            layout->addWidget(s.bar);
            layout->addSpacing(gap / 2);
            layout->addWidget(s.cancel, 0, Qt::AlignRight);
        } else {
            layout->addWidget(stud, 0, Qt::AlignHCenter);
            layout->addWidget(s.label);
            layout->addSpacing(gap / 2);
            layout->addWidget(s.bar);
            layout->addSpacing(gap / 2);
            layout->addWidget(s.cancel, 0, Qt::AlignHCenter);
        }
        // Counted in the window's height before it is shown.
        for (QWidget* part : {static_cast<QWidget*>(stud), static_cast<QWidget*>(s.label), static_cast<QWidget*>(s.bar)}) {
            part->show();
        }
        s.timer = new QTimer(s.window.get());
        s.timer->setInterval(kQuoteIntervalMs);
        QObject::connect(s.timer, &QTimer::timeout, s.window.get(), next_line);
    }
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

void show_loading_lines(std::function<void()> on_cancel) {
    Screen& s = screen();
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
    s.label->setText(text);
    raise();
}

void set_loading_progress(int percent) {
    Screen& s = screen();
    if (s.bar == nullptr) return;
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
    s.window.reset();
    s.label = nullptr;
    s.cancel = nullptr;
    s.bar = nullptr;
    s.timer = nullptr;
}

}  // namespace stud::ui
