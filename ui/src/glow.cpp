#include "glow.h"

#include <QPainter>

#include <algorithm>
#include <vector>

namespace {

double g_strength = 1.0;

// A box blur of premultiplied pixels along one axis: `count` lines, `step` bytes from pixel to pixel.
void blur_lines(uchar* bits, int count, qsizetype line_step, int length, qsizetype step, int radius) {
    std::vector<uchar> line(size_t(length) * 4);
    const int window = 2 * radius + 1;
    for (int l = 0; l < count; ++l) {
        uchar* at = bits + l * line_step;
        for (int c = 0; c < 4; ++c) {
            int sum = 0;
            for (int i = 0; i < std::min(radius, length); ++i) sum += at[i * step + c];
            for (int i = 0; i < length; ++i) {
                if (i + radius < length) sum += at[(i + radius) * step + c];
                if (i - radius - 1 >= 0) sum -= at[(i - radius - 1) * step + c];
                line[size_t(i) * 4 + c] = uchar(sum / window);
            }
        }
        for (int i = 0; i < length; ++i) std::copy_n(&line[size_t(i) * 4], 4, at + i * step);
    }
}

}

void set_glow_strength(double strength) { g_strength = strength; }

void draw_glow(QPainter& painter, const QRectF& content, double reach, const std::function<void(QPainter&)>& draw) {
    if (g_strength <= 0) return;
    // Small, as a blur has no detail to lose: cheap enough for every frame.
    constexpr int kRadius = 2, kPasses = 3;
    const double scale = kRadius * kPasses / reach;
    const QRectF area = content.adjusted(-reach, -reach, reach, reach);
    QImage image((area.size() * scale).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter small(&image);
        small.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        small.scale(image.width() / area.width(), image.height() / area.height());
        small.translate(-area.topLeft());
        draw(small);
    }
    for (int pass = 0; pass < kPasses; ++pass) {
        blur_lines(image.bits(), image.height(), image.bytesPerLine(), image.width(), 4, kRadius);
        blur_lines(image.bits(), image.width(), 4, image.height(), image.bytesPerLine(), kRadius);
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    // Past the usual strength, what is missing of it is painted over again.
    for (double left = g_strength; left > 0; left -= 1) {
        painter.setOpacity(std::min(1.0, left));
        painter.drawImage(area, image);
    }
    painter.restore();
}

QImage with_glow(const QImage& image, double reach) {
    const QSizeF size = image.deviceIndependentSize();
    const qreal ratio = image.devicePixelRatio();
    QImage glowing((QSizeF(size.width() + 2 * reach, size.height() + 2 * reach) * ratio).toSize(),
                   QImage::Format_ARGB32_Premultiplied);
    glowing.setDevicePixelRatio(ratio);
    glowing.fill(Qt::transparent);
    QPainter painter(&glowing);
    const QRectF content(QPointF(reach, reach), size);
    draw_glow(painter, content, reach, [&](QPainter& p) { p.drawImage(content, image.scaled((image.size() / 4).expandedTo({1, 1}), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)); });
    painter.drawImage(content.topLeft(), image);
    return glowing;
}
