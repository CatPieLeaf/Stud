#include "check.h"

#include "cube.h"
#include "glow.h"
#include "history.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QThread>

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

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);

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

    // The gradient's wave: the colours move with time, and only with it on.
    {
        const auto at = [](bool wave) {
            CubeLook look;
            look.wave = wave;
            look.animation = QStringLiteral("still");
            look.speed = 0;
            set_cube_look(look);
            QImage image(kSide, kSide, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            draw_cube(painter, image.rect(), 0);
            return image;
        };
        const QImage still = at(false), before = at(true);
        QThread::msleep(400);
        check(at(false) == still, "the gradient stands still with the wave off");
        check(at(true) != before, "the gradient moves with the wave on");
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

    using stud::ui::history::flag_of_location;
    check(flag_of_location(QStringLiteral("São Paulo, Brazil")) == QStringLiteral("🇧🇷"), "Brazil's flag");
    check(flag_of_location(QStringLiteral("Singapore")) == QStringLiteral("🇸🇬"), "a country alone has its flag");
    for (const char* region : {"United States", "Germany", "Netherlands", "France", "United Kingdom", "Japan",
                               "Hong Kong", "India", "Australia", "Poland"}) {
        check(!flag_of_location(QLatin1String(region)).isEmpty(), std::string("a flag for ") + region);
    }
    check(flag_of_location(QStringLiteral("Nowhere")).isEmpty() && flag_of_location({}).isEmpty(),
          "no flag for what isn't a country");
    return g_failures;
}
