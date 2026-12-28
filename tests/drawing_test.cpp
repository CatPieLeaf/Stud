#include "check.h"

#include "cube.h"
#include "glow.h"
#include "history.h"
#include "logo.h"
#include "panorama.h"
#include "quotes.h"
#include "screenshots.h"
#include "backdrop.h"
#include "theme.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTreeWidget>
#include <QFile>
#include <QImage>
#include <QPaintEvent>
#include <QPainter>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <cmath>

namespace {

constexpr int kSide = 128;

QImage drawn(double radius, bool depth, double seconds) {
    CubeLook look;
    look.radius = radius;
    look.depth = depth;
    set_cube_look(look);
    QImage image(kSide, kSide, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    draw_cube(painter, image.rect(), seconds);
    return image;
}

int covered(const QImage& image) {
    int pixels = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) pixels += qAlpha(image.pixel(x, y)) > 127;
    }
    return pixels;
}

// A busy bar.
class Moving : public QWidget {
public:
    int painted = 0;

protected:
    void paintEvent(QPaintEvent*) override {
        ++painted;
        stud::ui::theme::paint_again(this);
    }
};

// A face that casts its shadow on what it is in, and a surface which paints it.
class Caster : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        if (!stud::ui::theme::cast_shadow(this, rect(), 0)) p.fillRect(rect(), Qt::red);
    }
};

class Ground : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        stud::ui::theme::mark_shadow_surface(this);
        stud::ui::theme::paint_shadows(&p, this, event->rect());
    }
};

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    {
        // Every flake stays by its window, and falls until it starts again from the top.
        const QRect area(10, 20, 600, 400);
        const auto before = stud::ui::backdrop::flakes(area, 5.0), after = stud::ui::backdrop::flakes(area, 5.1);
        check(!before.empty() && before.size() == after.size(), "it snows");
        bool near = true, falls = true;
        for (size_t i = 0; i < before.size(); ++i) {
            near = near && area.adjusted(-20, -5, 20, 5).contains(before[i].at.toPoint());
            falls = falls && (after[i].at.y() > before[i].at.y() || before[i].at.y() > area.bottom() - 10);
        }
        check(near, "flakes stay over the window");
        check(falls, "flakes fall");
        check(stud::ui::backdrop::flakes(QRect(0, 0, 0, 0), 1).empty(), "no window, no snow");
        bool inside = true, on_lines = true;
        size_t runners = 0, twinkles = 0;
        for (double seconds = 0; seconds < 20; seconds += 0.1) {
            for (const auto& light : stud::ui::backdrop::runners(area, 32, seconds)) {
                ++runners;
                inside = inside && QRectF(area).contains(light.at);
                on_lines = on_lines && std::fmod(light.at.height() == 1 ? light.at.y() : light.at.x(), 32) == 0;
            }
            for (const auto& light : stud::ui::backdrop::twinkles(area, 32, seconds)) {
                ++twinkles;
                inside = inside && QRectF(area).contains(light.at);
            }
        }
        check(runners > 0 && twinkles > 0 && inside, "lights stay on the background");
        check(on_lines, "lights run along the grid's lines");
    }

    for (const bool depth : {true, false}) {
        for (const double seconds : {0.0, 0.7, 1.9}) {
            // At full radius, a disc: solid inside, nothing outside, the same from every side.
            const QImage ball = drawn(1.0, depth, seconds);
            const double r = std::sqrt(covered(ball) / M_PI);
            bool solid = r > kSide / 8.0, clear = true;
            for (int y = 0; y < kSide; ++y) {
                for (int x = 0; x < kSide; ++x) {
                    const double d = std::hypot(x + 0.5 - kSide / 2.0, y + 0.5 - kSide / 2.0);
                    if (d < r - 1.5) solid = solid && qAlpha(ball.pixel(x, y)) == 255;
                    if (d > r + 1.5) clear = clear && qAlpha(ball.pixel(x, y)) == 0;
                }
            }
            check(solid, "the ball has no holes");
            check(clear, "the ball is round");

            // Barely rounded, the cube; and about as large as it however round.
            const int cube = covered(drawn(0.0, depth, seconds)), barely = covered(drawn(0.01, depth, seconds)),
                      half = covered(drawn(0.5, depth, seconds)), full = covered(ball);
            check(std::abs(cube - barely) < cube / 50, "a barely rounded stud covers what the cube does");
            check(std::abs(half - cube) < cube / 4 && std::abs(full - cube) < cube / 4, "a rounder stud stays as large as the cube");

            // The same picture on both: the middle of the front face is where it was.
            const QColor flat = drawn(0.0, depth, seconds).pixelColor(kSide / 2, kSide / 2);
            const QColor same = drawn(0.01, depth, seconds).pixelColor(kSide / 2, kSide / 2);
            check(std::abs(flat.red() - same.red()) < 24 && std::abs(flat.green() - same.green()) < 24 &&
                      std::abs(flat.blue() - same.blue()) < 24,
                  "the rounded stud shows the cube's faces the right way round");
        }
    }

    // The outline's wave: the title changes with time, and only with it on.
    {
        LogoLook look = default_logo_look();
        const QImage still = logo_image(138, 1, look);
        look.wave = true;
        set_logo_look(look);
        const unsigned generation = logo_generation();
        const QImage before = logo_image(138, 1, look);
        QThread::msleep(400);
        check(!still.isNull() && logo_image(138, 1, default_logo_look()) == still,
              "the outline stands still with the wave off");
        check(logo_image(138, 1, look) != before, "the outline moves with the wave on");
        check(logo_generation() != generation, "a moving outline asks to be drawn again");
    }

    QImage square(40, 40, QImage::Format_ARGB32_Premultiplied);
    square.fill(QColor(200, 40, 40));
    const QImage glowing = with_glow(square, 14);
    check(glowing.size() == QSize(68, 68), "a glow adds its reach on every side");
    const QColor near = glowing.pixelColor(11, 34), far = glowing.pixelColor(1, 34);
    check(near.alpha() > 40 && near.alpha() < 220 && near.red() > 4 * near.green(), "the glow has the drawing's colour");
    check(far.alpha() < near.alpha() / 4, "the glow fades out");
    check(glowing.pixelColor(34, 34) == QColor(200, 40, 40), "the drawing itself is untouched");

    set_glow_strength(0);
    check(with_glow(square, 14).pixelColor(11, 34).alpha() == 0, "no glow at strength 0");
    set_glow_strength(2);
    check(with_glow(square, 14).pixelColor(11, 34).alpha() > near.alpha(), "more glow at strength 2");

    {
        const auto lines = [](const char* own, bool only) { return stud::ui::with_own_lines({QStringLiteral("stud")}, own, only); };
        check(lines(" a \n\n b\n", false) == QStringList({"stud", "a", "b"}), "own quotes join Stud's");
        check(lines("a", true) == QStringList({"a"}), "own quotes replace Stud's");
        check(lines(" \n ", true) == QStringList({"stud"}), "no quotes of one's own leaves Stud's");
    }
    {
        // A strip whose six faces each have their own colour: ahead, then a quarter turn at a time.
        const QColor right(Qt::red), left(Qt::green), up(Qt::blue), down(Qt::cyan), front(Qt::white), back(Qt::black);
        QImage strip(6 * 16, 16, QImage::Format_RGB32);
        QPainter p(&strip);
        int at = 0;
        for (const QColor& face : {right, left, up, down, front, back}) p.fillRect(16 * at++, 0, 16, 16, face);
        p.end();
        const QString file = QDir::temp().filePath(QStringLiteral("stud-strip-%1.png").arg(QCoreApplication::applicationPid()));
        strip.save(file);
        const auto cube = stud::ui::Panorama::load(file);
        QFile::remove(file);
        const auto seen = [&cube](double turns) { return cube.view({20, 20}, turns).pixelColor(10, 10); };
        check(cube.valid() && seen(0) == front && seen(0.25) == right && seen(0.5) == back && seen(0.75) == left,
              "a cubemap turns past its four sides");
    }
    {
        // Ten minutes over midnight: five on each day.
        const QDate day(2026, 12, 24);
        const qint64 midnight = day.addDays(1).startOfDay().toSecsSinceEpoch();
        stud::ui::history::Days days;
        stud::ui::history::add_to_days(days, QStringLiteral("1"), midnight - 300, midnight + 300);
        stud::ui::history::add_to_days(days, QStringLiteral("1"), midnight + 300, midnight + 360);
        check(days.size() == 2 && days[day][QStringLiteral("1")] == 300 && days[day.addDays(1)][QStringLiteral("1")] == 360,
              "play time is kept by the day it was played on");
        // A Wednesday: the week began on the 28th at the latest, the month two days before.
        const QDate today(2026, 12, 2);
        days = {{QDate(2026, 11, 20), {{QStringLiteral("9"), 50}}},
                {QDate(2026, 12, 1), {{QStringLiteral("1"), 100}, {QStringLiteral("2"), 20}}},
                {today, {{QStringLiteral("1"), 5}}}};
        std::vector<stud::ui::history::Entry> entries(2);
        entries[0].name = QStringLiteral("A"), entries[0].seconds_played = 10;
        entries[1].name = QStringLiteral("B"), entries[1].seconds_played = 30;
        const auto stats = stud::ui::history::stats(days, entries, today);
        check(stats.week_seconds == 125 && stats.month_games == 2 && stats.most_played == QLatin1String("B"),
              "the week, the month and the most played game are counted");

        // Place 1 is already kept, 3 was played before play time was.
        const qint64 noon = today.startOfDay().toSecsSinceEpoch() + 43200;
        entries[0].place = QStringLiteral("1"), entries[0].servers = {{{}, {}, noon, 5}};
        entries[1].place = QStringLiteral("3"), entries[1].servers = {{{}, {}, noon, 60}}, entries[1].last_played = noon + 60;
        const auto older = stud::ui::history::stats(days, entries, today);
        check(older.week_seconds == 185 && older.month_games == 3, "play time from before it was kept by day is counted, once");
    }
    {
        // Roblox's Pictures/Roblox becomes the user's folder, with what it saved before.
        QTemporaryDir dir;
        const auto put = [&dir](const QString& name) {
            QDir().mkpath(QFileInfo(dir.filePath(name)).path());
            QFile file(dir.filePath(name));
            check(file.open(QIODevice::WriteOnly) && file.write("x") == 1, "a picture");
        };
        put(QStringLiteral("home/Pictures/loose.png"));
        put(QStringLiteral("home/Pictures/Roblox/old.png"));
        const QString to = dir.filePath(QStringLiteral("mine/Roblox"));
        for (int i = 0; i < 2; ++i) stud::ui::screenshots::prepare(dir.filePath(QStringLiteral("home")), to);
        put(QStringLiteral("home/Pictures/Roblox/new.png"));
        check(stud::ui::screenshots::all(to).size() == 3, "every screenshot is in the user's folder");
    }
    {
        QTemporaryDir dir;
        check(stud::ui::screenshots::folder(dir.path().toStdString()) == dir.path(), "the chosen screenshots folder is used");
        check(stud::ui::screenshots::folder(dir.filePath(QStringLiteral("gone")).toStdString()) == stud::ui::screenshots::folder({}),
              "a folder that is gone is not");
    }
    using stud::ui::history::flag_of_location;
    check(flag_of_location(QStringLiteral("São Paulo, Brazil")) == QStringLiteral("🇧🇷"), "Brazil's flag");
    check(flag_of_location(QStringLiteral("Singapore")) == QStringLiteral("🇸🇬"), "a country alone has its flag");
    for (const char* region : {"United States", "Germany", "Netherlands", "France", "United Kingdom", "Japan",
                               "Hong Kong", "India", "Australia", "Poland"}) {
        check(!flag_of_location(QLatin1String(region)).isEmpty(), std::string("a flag for ") + region);
    }
    check(flag_of_location(QStringLiteral("Nowhere")).isEmpty() && flag_of_location({}).isEmpty(),
          "no flag for what isn't a country");
    namespace theme = stud::ui::theme;
    {
        // Something over it that moves paints it too, and must not make it paint faster and faster.
        Moving bar;
        bar.show();
        int others = 0;
        QTimer other;
        QObject::connect(&other, &QTimer::timeout, &bar, [&] {
            ++others;
            bar.update();
        });
        other.start(5);
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 600) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
        check(bar.painted > 10 && bar.painted <= others + int(clock.elapsed()) / 16 + 5, "each frame asks for one more");
    }
    {
        // A new version of a theme has its pictures under the same names.
        QTemporaryDir dir;
        theme::Look look;
        look.background = dir.filePath(QStringLiteral("page.png"));
        const auto page = [&look](Qt::GlobalColor colour, int second) {
            QImage picture(8, 8, QImage::Format_RGB32);
            picture.fill(colour);
            QFile file(look.background);
            check(picture.save(look.background) && file.open(QIODevice::ReadWrite) &&
                      file.setFileTime(QDateTime::fromSecsSinceEpoch(1000 + second), QFileDevice::FileModificationTime), "a picture");
            theme::apply(look);
            QImage window(64, 64, QImage::Format_RGB32);
            QPainter painter(&window);
            theme::paint_background(&painter, window.rect());
            return window.pixelColor(32, 32);
        };
        check(page(Qt::red, 1) == QColor(Qt::red) && page(Qt::blue, 2) == QColor(Qt::blue), "a picture with new contents is read again");
        look.window_radius = look.shadow_blur = look.window_shadow = 1 << 30;
        theme::apply(look);
        check(theme::window_radius() < 1 << 14 && theme::shadow_reach() < 1 << 14 && theme::window_shadow_reach() < 1 << 14,
              "no corner or shadow is larger than the screen");
    }
    {
        theme::Look look;
        look.shadow_blur = 8;
        theme::apply(look);
        QWidget window;
        window.resize(200, 100);
        auto *left = new Ground(&window), *right = new Ground(&window);
        left->setGeometry(0, 0, 100, 100);
        right->setGeometry(100, 0, 100, 100);
        auto* caster = new Caster(left);
        caster->setGeometry(30, 30, 40, 40);
        window.show();
        const auto shaded = [&window](int x) {
            wait(60);
            return window.grab().toImage().pixelColor(x, 27) != QColor(Qt::white);
        };
        check(shaded(50) && !shaded(150), "a shadow is on the surface under its widget");
        caster->hide();
        check(!shaded(50), "a hidden widget has none");
        caster->setParent(right);
        caster->show();
        check(!shaded(50) && shaded(150), "a widget moved to another surface takes its shadow along");
        delete caster;
        check(!shaded(150), "a deleted widget leaves none");
    }
    {
        // A rainbow passes by what isn't on screen, which has the colours of the moment once shown.
        theme::Look look;
        look.tone_source = look.accent_source = theme::Source::Rainbow;
        theme::apply(look);
        QWidget window;
        auto* page = new QWidget(&window);
        auto* list = new QTreeWidget(page);
        page->hide();
        window.show();
        wait(50);
        const QColor before = list->palette().color(QPalette::Base);
        wait(1500);
        page->show();
        const QPalette now = list->palette(), app = QApplication::palette();
        check(now.color(QPalette::Base) == theme::kView && now.color(QPalette::Base) != before &&
                  now.color(QPalette::Link) == app.color(QPalette::Link) && page->palette().color(QPalette::Accent) == app.color(QPalette::Accent),
              "a widget shown during a rainbow has its colours");
        theme::apply({});
        check(list->palette().color(QPalette::Base) == theme::kView, "and those that come after it");
    }
    return g_failures;
}
