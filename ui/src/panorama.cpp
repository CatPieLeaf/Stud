#include "panorama.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace stud::ui {

namespace {

struct Vec {
    float x, y, z;  // right, down, ahead
};

// Where `d` meets the cube: the face, and how far along it (0 to 1).
int face_of(const Vec& d, float& u, float& v) {
    const float x = std::abs(d.x), y = std::abs(d.y), z = std::abs(d.z);
    int face;
    float across, down, depth;
    if (z >= x && z >= y) {
        face = d.z > 0 ? 0 : 2, depth = z, across = d.z > 0 ? d.x : -d.x, down = d.y;
    } else if (x >= y) {
        face = d.x > 0 ? 1 : 3, depth = x, across = d.x > 0 ? -d.z : d.z, down = d.y;
    } else {
        face = d.y < 0 ? 4 : 5, depth = y, across = d.x, down = d.y < 0 ? d.z : -d.z;
    }
    u = (across / depth + 1) / 2;
    v = (down / depth + 1) / 2;
    return face;
}

// `a` and `b` mixed, `t` of 256 parts of `b`; red and blue in one sum, green in another.
QRgb between(QRgb a, QRgb b, unsigned t) {
    const QRgb red_blue = ((a & 0xff00ff) * (256 - t) + (b & 0xff00ff) * t) >> 8 & 0xff00ff;
    const QRgb green = ((a & 0x00ff00) * (256 - t) + (b & 0x00ff00) * t) >> 8 & 0x00ff00;
    return 0xff000000 | red_blue | green;
}

// A picture's pixels, for reading very many of them.
struct Pixels {
    const uchar* bits;
    qsizetype line;
    int width, height;
};

Pixels pixels_of(const QImage& image) { return {image.constBits(), image.bytesPerLine(), image.width(), image.height()}; }

QRgb smooth(const Pixels& image, float u, float v) {
    const float x = std::clamp(u * float(image.width) - 0.5f, 0.0f, float(image.width - 1));
    const float y = std::clamp(v * float(image.height) - 0.5f, 0.0f, float(image.height - 1));
    const int left = int(x), top = int(y);
    const int right = std::min(left + 1, image.width - 1), bottom = std::min(top + 1, image.height - 1);
    const auto* above = reinterpret_cast<const QRgb*>(image.bits + top * image.line);
    const auto* below = reinterpret_cast<const QRgb*>(image.bits + bottom * image.line);
    const auto across = unsigned((x - float(left)) * 256), down = unsigned((y - float(top)) * 256);
    return between(between(above[left], above[right], across), between(below[left], below[right], across), down);
}

}

Panorama Panorama::load(const QString& file) {
    Panorama result;
    const auto ready = [](const QImage& image) { return image.convertToFormat(QImage::Format_RGB32); };

    static const QRegularExpression digit(QStringLiteral("^(.*)[0-5]([^0-9]*)$"));
    const QFileInfo info(file);
    if (const auto name = digit.match(info.fileName()); name.hasMatch()) {
        std::array<QImage, 6> six;
        bool all = true;
        for (int i = 0; i < 6 && all; ++i) {
            six[size_t(i)] = ready(QImage(info.path() + QLatin1Char('/') + name.captured(1) + QString::number(i) + name.captured(2)));
            all = !six[size_t(i)].isNull();
        }
        if (all) {
            result.faces_ = six;
            return result;
        }
    }

    const QImage whole = ready(QImage(file));
    if (whole.isNull()) return result;
    const int w = whole.width(), h = whole.height();
    if (w == 6 * h) {
        constexpr Face order[] = {Right, Left, Up, Down, Front, Back};
        for (int i = 0; i < 6; ++i) result.faces_[order[i]] = whole.copy(i * h, 0, h, h);
    } else if (w * 3 == h * 4) {
        const int side = w / 4;
        constexpr int columns[] = {1, 2, 3, 0, 1, 1}, rows[] = {1, 1, 1, 1, 0, 2};
        for (size_t i = 0; i < 6; ++i) result.faces_[i] = whole.copy(columns[i] * side, rows[i] * side, side, side);
    } else {
        // All directions in one: longitude across, latitude down.
        const int side = std::max(1, w / 4);
        const Pixels all = pixels_of(whole);
        for (size_t i = 0; i < 6; ++i) {
            QImage face(side, side, QImage::Format_RGB32);
            for (int y = 0; y < side; ++y) {
                auto* line = reinterpret_cast<QRgb*>(face.scanLine(y));
                for (int x = 0; x < side; ++x) {
                    const float a = (float(x) + 0.5f) / float(side) * 2 - 1, b = (float(y) + 0.5f) / float(side) * 2 - 1;
                    const Vec d = i == Front ? Vec{a, b, 1} : i == Right ? Vec{1, b, -a} : i == Back ? Vec{-a, b, -1}
                                  : i == Left ? Vec{-1, b, a} : i == Up ? Vec{a, -1, b} : Vec{a, 1, -b};
                    const float longitude = std::atan2(d.x, d.z) / float(2 * M_PI) + 0.5f;
                    const float latitude = std::atan2(d.y, std::hypot(d.x, d.z)) / float(M_PI) + 0.5f;
                    line[x] = smooth(all, longitude, latitude);
                }
            }
            result.faces_[i] = face;
        }
    }
    return result;
}

QImage Panorama::view(const QSize& size, double turns) const {
    QImage image(size, QImage::Format_RGB32);
    if (!valid() || image.isNull()) return image;
    // 85 degrees along the longer side; looking slightly down.
    const auto reach = float(std::tan(85.0 / 2 * M_PI / 180) / (std::max(size.width(), size.height()) / 2.0));
    const double yaw = turns * 2 * M_PI, pitch = 0.12;
    const auto cy = float(std::cos(yaw)), sy = float(std::sin(yaw)), cp = float(std::cos(pitch)), sp = float(std::sin(pitch));
    const Pixels faces[] = {pixels_of(faces_[0]), pixels_of(faces_[1]), pixels_of(faces_[2]),
                            pixels_of(faces_[3]), pixels_of(faces_[4]), pixels_of(faces_[5])};
    for (int row = 0; row < size.height(); ++row) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(row));
        const float b = (float(row) + 0.5f - float(size.height()) / 2) * reach;
        const float down = b * cp + sp, ahead = cp - b * sp;
        for (int column = 0; column < size.width(); ++column) {
            const float a = (float(column) + 0.5f - float(size.width()) / 2) * reach;
            float u, v;
            const int face = face_of({a * cy + ahead * sy, down, ahead * cy - a * sy}, u, v);
            line[column] = smooth(faces[face], u, v);
        }
    }
    return image;
}

}
