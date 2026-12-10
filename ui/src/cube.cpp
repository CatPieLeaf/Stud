#include "cube.h"

#include <QImage>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <vector>

#include "loading_screen.h"
#include "mac_client.h"
#include "theme.h"
#include "stud/stud_paths.h"

#include <QDir>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <random>

namespace {

// One stud from the installed Player's DXT1 studs texture: the top-left quarter of
// the first tile. Empty when it's missing or another format.
std::vector<unsigned char> load_one_stud(int& size) {
    const auto build = stud::ui::client::installed(stud::ui::client::Product::Player);
    if (!build) {
        std::printf("stud: no Roblox Player installed yet, the cube has no stud\n");
        return {};
    }
    const QString path = build->app + "/Contents/Resources/PlatformContent/pc/textures/studs.dds";
    std::printf("stud: the cube's stud is from Roblox Player %s, %s\n", qPrintable(build->version),
                qPrintable(path));
    std::ifstream in(path.toStdString(), std::ios::binary);
    const std::vector<unsigned char> d((std::istreambuf_iterator<char>(in)),
                                       std::istreambuf_iterator<char>());
    auto u32 = [&d](size_t at) {
        uint32_t v = 0;
        std::memcpy(&v, d.data() + at, sizeof v);
        return v;
    };
    constexpr size_t kHeader = 128;
    constexpr uint32_t kFourCc = 0x4;
    constexpr int kBlock = 4;
    constexpr size_t kBlockBytes = 8;
    if (d.size() < kHeader || std::memcmp(d.data(), "DDS ", 4) != 0) return {};
    const uint32_t height = u32(12);
    const uint32_t width = u32(16);
    const size_t blocks_across = width / kBlock;
    if ((u32(80) & kFourCc) == 0 || std::memcmp(d.data() + 84, "DXT1", 4) != 0 || width < 2 * kBlock ||
        height < width || d.size() < kHeader + blocks_across * (width / kBlock) * kBlockBytes) {
        return {};
    }
    size = static_cast<int>(width / 2);
    std::vector<unsigned char> stud(static_cast<size_t>(size) * size);
    // 5:6:5 luminance at 8 bits.
    auto luminance = [](uint16_t c, int weight_of_other = 0, uint16_t other = 0, int parts = 1) {
        auto channel = [](uint16_t v, int shift, int bits) { return ((v >> shift) & ((1 << bits) - 1)) * 255 / ((1 << bits) - 1); };
        auto lum = [&](uint16_t v) { return (channel(v, 11, 5) * 77 + channel(v, 5, 6) * 150 + channel(v, 0, 5) * 29) >> 8; };
        return (lum(c) * (parts - weight_of_other) + lum(other) * weight_of_other) / parts;
    };
    for (int by = 0; by < size / kBlock; ++by) {
        for (int bx = 0; bx < size / kBlock; ++bx) {
            const unsigned char* block = d.data() + kHeader + (by * blocks_across + bx) * kBlockBytes;
            uint16_t c0 = 0, c1 = 0;
            uint32_t indices = 0;
            std::memcpy(&c0, block, 2);
            std::memcpy(&c1, block + 2, 2);
            std::memcpy(&indices, block + 4, 4);
            int palette[4];
            palette[0] = luminance(c0);
            palette[1] = luminance(c1);
            if (c0 > c1) {
                palette[2] = luminance(c0, 1, c1, 3);
                palette[3] = luminance(c0, 2, c1, 3);
            } else {
                palette[2] = luminance(c0, 1, c1, 2);
                palette[3] = 0;
            }
            for (int y = 0; y < kBlock; ++y) {
                for (int x = 0; x < kBlock; ++x) {
                    const int index = (indices >> (2 * (y * kBlock + x))) & 0x3;
                    stud[static_cast<size_t>(by * kBlock + y) * size + bx * kBlock + x] =
                        static_cast<unsigned char>(palette[index]);
                }
            }
        }
    }
    return stud;
}

struct Vec3 {
    double x, y, z;
};

using Mat3 = std::array<std::array<double, 3>, 3>;

Vec3 operator*(const Mat3& m, const Vec3& v) {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

Mat3 operator*(const Mat3& a, const Mat3& b) {
    Mat3 m{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) m[i][j] += a[i][k] * b[k][j];
    return m;
}

// A turn of `angle` about the unit `axis` (Rodrigues).
Mat3 rotation(Vec3 axis, double angle) {
    const double c = std::cos(angle), s = std::sin(angle), t = 1 - c;
    const double x = axis.x, y = axis.y, z = axis.z;
    return Mat3{{{t * x * x + c, t * x * y - s * z, t * x * z + s * y},
                 {t * x * y + s * z, t * y * y + c, t * y * z - s * x},
                 {t * x * z - s * y, t * y * z + s * x, t * z * z + c}}};
}

constexpr Vec3 kX{1, 0, 0}, kY{0, 1, 0}, kZ{0, 0, 1};

constexpr std::array<Vec3, 8> kCorners{{{0.5, 0.5, 0.5}, {-0.5, 0.5, 0.5}, {-0.5, -0.5, 0.5}, {0.5, -0.5, 0.5},
                                        {0.5, 0.5, -0.5}, {-0.5, 0.5, -0.5}, {-0.5, -0.5, -0.5}, {0.5, -0.5, -0.5}}};
constexpr std::array<Vec3, 8> kColors{{{1.0, 0.4, 0.6}, {1.0, 0.9, 0.2}, {0.7, 0.3, 0.8}, {0.5, 0.3, 1.0},
                                       {0.2, 0.6, 1.0}, {0.6, 1.0, 0.4}, {0.6, 0.8, 0.8}, {0.4, 0.8, 0.8}}};
constexpr int kFaces[6][4] = {{0, 1, 2, 3}, {0, 3, 7, 4}, {2, 6, 7, 3}, {1, 5, 6, 2}, {4, 7, 6, 5}, {5, 1, 0, 4}};

constexpr double kUv[4][2] = {{1, 0}, {0, 0}, {0, 1}, {1, 1}};
unsigned g_generation = 1;  // bumped by anything that changes the faces
CubeLook g_look;
QStringList g_random_files;  // the textures folder's PNGs, for Random
QString g_random_file;
qint64 g_random_since = -1;

QElapsedTimer& cube_clock() {
    static QElapsedTimer timer;
    if (!timer.isValid()) timer.start();
    return timer;
}

// Random: a different PNG from the folder at the start and with every loading quote.
void pick_random_texture() {
    if (g_look.texture != QLatin1String("random")) return;
    const qint64 now = cube_clock().elapsed();
    if (g_random_since >= 0 && now - g_random_since < stud::ui::kQuoteIntervalMs) return;
    g_random_since = now;
    if (g_random_files.isEmpty()) return;
    QString next = g_random_files.at(QRandomGenerator::global()->bounded(int(g_random_files.size())));
    if (next == g_random_file && g_random_files.size() > 1) {
        next = g_random_files.at((g_random_files.indexOf(next) + 1) % g_random_files.size());
    }
    if (next == g_random_file) return;
    g_random_file = next;
    ++g_generation;
}

// The picture on every face, square; null for Roblox's stud.
QImage chosen_texture() {
    const QString file = g_look.texture == QLatin1String("custom")   ? g_look.file
                         : g_look.texture == QLatin1String("random") ? g_random_file
                                                                     : QString();
    if (file.isEmpty()) return {};
    QImage image(file);
    if (image.isNull()) {
        std::printf("stud: the cube's texture %s could not be read; it shows the stud\n", qPrintable(file));
        return {};
    }
    // Smaller while its colours move: the faces are redone many times a second then.
    const int side = std::min(g_look.wave ? 256 : 512, std::max(image.width(), image.height()));
    image = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
        .convertToFormat(QImage::Format_ARGB32);
}

// What the faces are made of besides their colours, kept until the look changes.
struct Surface {
    QImage picture;                   // a custom or random picture, or none
    std::vector<unsigned char> stud;  // Roblox's stud, `size` texels a side, or empty
    int size = 0;
    int n = 0;                        // the faces' side
    // Each blend's result for a gradient value and a texture value, both 0 to 255.
    std::array<unsigned char, 256 * 256> overlay{}, blended{};
};

const Surface& surface() {
    static unsigned generation = 0;
    static Surface s;
    if (generation == g_generation) return s;
    generation = g_generation;
    s.picture = chosen_texture();
    s.stud = load_one_stud(s.size);
    s.n = !s.picture.isNull() ? s.picture.width() : s.stud.empty() ? 64 : s.size;

    const auto overlay = [](double base, double t) { return base < 0.5 ? 2 * base * t : 1 - 2 * (1 - base) * (1 - t); };
    // The picture over the gradient, by the chosen blend mode (the usual formulas, picture on top).
    const QString mode = g_look.blend;
    const auto blended = [&overlay, &mode](double base, double t) {
        if (mode == QLatin1String("normal")) return t;
        if (mode == QLatin1String("multiply")) return base * t;
        if (mode == QLatin1String("screen")) return 1 - (1 - base) * (1 - t);
        if (mode == QLatin1String("soft-light")) {
            return t < 0.5 ? base - (1 - 2 * t) * base * (1 - base)
                           : base + (2 * t - 1) * ((base < 0.25 ? ((16 * base - 12) * base + 4) * base : std::sqrt(base)) - base);
        }
        return overlay(base, t);
    };
    for (int base = 0; base < 256; ++base) {
        for (int t = 0; t < 256; ++t) {
            s.overlay[size_t(base) * 256 + t] = static_cast<unsigned char>(overlay(base / 255.0, t / 255.0) * 255);
            s.blended[size_t(base) * 256 + t] = static_cast<unsigned char>(blended(base / 255.0, t / 255.0) * 255);
        }
    }
    return s;
}

// The gradient's colours at the cube's corners. With the wave on they travel round it, each
// corner fading into the next one's colour and back to its own after one turn of the rainbow.
std::array<Vec3, 8> corner_colours(double turn) {
    std::array<Vec3, 8> own = kColors;
    for (size_t i = 0; i < own.size(); ++i) {
        if (g_look.corners[i].isValid()) {
            own[i] = {g_look.corners[i].redF(), g_look.corners[i].greenF(), g_look.corners[i].blueF()};
        }
    }
    std::array<Vec3, 8> now = own;
    const double at = turn * double(own.size());
    const size_t whole = size_t(at);
    const double part = at - double(whole);
    for (size_t i = 0; i < own.size(); ++i) {
        const Vec3 &a = own[(i + whole) % own.size()], &b = own[(i + whole + 1) % own.size()];
        now[i] = {a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part, a.z + (b.z - a.z) * part};
    }
    return now;
}

// The six faces, redone when the look changes and, with the wave on, at every step of it.
const std::array<QImage, 6>& face_images() {
    constexpr int kStepsPerSecond = 30;
    constexpr int kSteps = stud::ui::theme::kRainbowSeconds * kStepsPerSecond;
    static unsigned generation = 0;
    static int drawn_step = -1;
    static std::array<QImage, 6> faces;
    const int step = g_look.wave ? int(cube_clock().elapsed() * kStepsPerSecond / 1000 % kSteps) : 0;
    if (generation == g_generation && step == drawn_step) return faces;
    generation = g_generation;
    drawn_step = step;

    const Surface& s = surface();
    const std::array<Vec3, 8> colours = corner_colours(double(step) / kSteps);
    const int n = s.n;
    for (int f = 0; f < 6; ++f) {
        if (faces[f].width() != n) faces[f] = QImage(n, n, QImage::Format_RGB32);
        // Along a row the gradient changes evenly: its ends are enough.
        const Vec3 &top_right = colours[kFaces[f][0]], &top_left = colours[kFaces[f][1]],
                   &bottom_left = colours[kFaces[f][2]], &bottom_right = colours[kFaces[f][3]];
        for (int y = 0; y < n; ++y) {
            const double v = (y + 0.5) / n;
            const auto between = [](double a, double b, double t) { return (a + (b - a) * t) * 255; };
            const double left[3] = {between(top_left.x, bottom_left.x, v), between(top_left.y, bottom_left.y, v),
                                    between(top_left.z, bottom_left.z, v)};
            const double right[3] = {between(top_right.x, bottom_right.x, v), between(top_right.y, bottom_right.y, v),
                                     between(top_right.z, bottom_right.z, v)};
            auto* line = reinterpret_cast<QRgb*>(faces[f].scanLine(y));
            const QRgb* over = s.picture.isNull() ? nullptr : reinterpret_cast<const QRgb*>(s.picture.constScanLine(y));
            for (int x = 0; x < n; ++x) {
                const double u = (x + 0.5) / n;
                int rgb[3];
                for (int k = 0; k < 3; ++k) rgb[k] = int(left[k] + (right[k] - left[k]) * u);
                if (over != nullptr) {
                    // A chosen picture replaces Roblox's stud: where it is transparent, the gradient shows.
                    const int a = qAlpha(over[x]);
                    const int t[3] = {qRed(over[x]), qGreen(over[x]), qBlue(over[x])};
                    for (int k = 0; k < 3; ++k) rgb[k] = (a * s.blended[size_t(rgb[k]) * 256 + t[k]] + (255 - a) * rgb[k]) / 255;
                } else if (!s.stud.empty()) {
                    const int t = s.stud[size_t(y * s.size / n) * s.size + x * s.size / n];
                    for (int& c : rgb) c = s.overlay[size_t(c) * 256 + t];
                }
                line[x] = qRgb(rgb[0], rgb[1], rgb[2]);
            }
        }
    }
    return faces;
}

// One quad to draw: where its corners land, how near it is, and what fills it.
struct Quad {
    std::array<QPointF, 4> screen;
    double depth;
    const QImage* image;
    QRectF source;        // the part of `image` it shows
};

struct Camera {
    QRectF area;
    double aspect;
    // Depth: the close camera the stud always had, its near edges swelling as they turn. Without
    // it, far away and zoomed in, so it is nearly flat. The cube's centre is the view's centre
    // either way, so it turns in place; moving the outline back to the middle made it slide.
    double distance;
    double zoom;

    // Into the view, and where on screen. `z` comes back as depth: larger is nearer.
    QPointF project(const Vec3& p, double& z) const {
        z = p.z - distance;
        const double nx = (p.x / (0.5 * aspect)) * zoom / -z;
        const double ny = (p.y / 0.5) * zoom / -z;
        return {area.left() + (nx + 1) / 2 * area.width(), area.top() + (1 - ny) / 2 * area.height()};
    }
};

// Facing the camera: corners in kFaces order wind clockwise on screen.
// The texel of `image` at (u, v), both 0 to 1, between its four neighbours.
QRgb sample(const QImage& image, double u, double v) {
    const int last = image.width() - 1;
    const double x = std::clamp(u * image.width() - 0.5, 0.0, double(last));
    const double y = std::clamp(v * image.height() - 0.5, 0.0, double(last));
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, last), y1 = std::min(y0 + 1, last);
    const int fx = int((x - x0) * 256), fy = int((y - y0) * 256);
    const auto* top = reinterpret_cast<const QRgb*>(image.constScanLine(y0));
    const auto* bottom = reinterpret_cast<const QRgb*>(image.constScanLine(y1));
    const auto channel = [&](int shift) {
        const auto of = [shift](QRgb c) { return int((c >> shift) & 0xff); };
        const int a = of(top[x0]) * (256 - fx) + of(top[x1]) * fx;
        const int b = of(bottom[x0]) * (256 - fx) + of(bottom[x1]) * fx;
        return QRgb((a * (256 - fy) + b * fy) >> 16) << shift;
    };
    return 0xff000000u | channel(16) | channel(8) | channel(0);
}

// The cube with its edges and corners rounded by `radius` of half its side, a ball at 1. Each
// face is a net of small triangles, filled here: thousands of them are too many for QPainter,
// which would also leave seams between them. The shape is convex, so the triangles facing
// the camera never cover one another.
void paint_rounded(QPainter& painter, const Camera& camera, const Mat3& model, const std::array<QImage, 6>& faces,
                   double radius) {
    constexpr int kArc = 8;   // steps across a rounded edge
    constexpr int kFlat = 8;  // and across what stays flat
    constexpr int kOver = 2;  // samples each way per pixel, for smooth edges
    std::vector<double> steps;  // -1 to 1 across a face, at even angles round its edges
    const double flat = 1.0 - radius;
    for (int i = kArc; i > 0; --i) steps.push_back(-flat - radius * std::tan(i * std::numbers::pi / 4 / kArc));
    for (int i = 0; i <= kFlat; ++i) steps.push_back(flat * (2.0 * i / kFlat - 1));
    for (int i = 1; i <= kArc; ++i) steps.push_back(flat + radius * std::tan(i * std::numbers::pi / 4 / kArc));

    // Rounding takes the corners away, so a ball would look much smaller than the cube. A convex
    // shape covers a quarter of its surface on average over every side it is seen from: the shape
    // grows until that is the cube's again.
    const double r = radius / 2;
    const double surface = 6 * flat * flat + 6 * std::numbers::pi * r * flat + 4 * std::numbers::pi * r * r;
    const double grown = std::sqrt(6 / surface);

    const double scale = kOver * std::sqrt(std::abs(painter.deviceTransform().determinant()));
    const QRectF& area = camera.area;
    QImage image((area.size() * scale).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const double sx = image.width() / area.width(), sy = image.height() / area.height();

    struct Vertex {
        double x, y, u, v;
    };
    const auto triangle = [&image](const QImage& texture, const Vertex& a, const Vertex& b, const Vertex& c) {
        const double whole = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (whole >= 0) return;  // turned away
        const int top = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
        const int bottom = std::min(image.height() - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        const int left = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
        const int right = std::min(image.width() - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        for (int y = top; y <= bottom; ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = left; x <= right; ++x) {
                const double px = x + 0.5, py = y + 0.5;
                const double wb = ((px - a.x) * (c.y - a.y) - (c.x - a.x) * (py - a.y)) / whole;
                const double wc = ((b.x - a.x) * (py - a.y) - (px - a.x) * (b.y - a.y)) / whole;
                const double wa = 1 - wb - wc;
                constexpr double kEdge = -1e-9;
                if (wa < kEdge || wb < kEdge || wc < kEdge) continue;
                line[x] = sample(texture, wa * a.u + wb * b.u + wc * c.u, wa * a.v + wb * b.v + wc * c.v);
            }
        }
    };

    const size_t n = steps.size();
    std::vector<Vertex> net(n * n);
    for (int f = 0; f < 6; ++f) {
        for (size_t j = 0; j < n; ++j) {
            for (size_t i = 0; i < n; ++i) {
                const double u = (steps[i] + 1) / 2, v = (steps[j] + 1) / 2;
                Vec3 p{0, 0, 0};
                for (int c = 0; c < 4; ++c) {
                    const double w = (kUv[c][0] ? u : 1 - u) * (kUv[c][1] ? v : 1 - v);
                    const Vec3& corner = kCorners[kFaces[f][c]];
                    p = {p.x + w * corner.x, p.y + w * corner.y, p.z + w * corner.z};
                }
                // Out from the nearest point of the cube left inside the rounding, then as large as the cube.
                const double inner = flat / 2;
                const Vec3 core{std::clamp(p.x, -inner, inner), std::clamp(p.y, -inner, inner), std::clamp(p.z, -inner, inner)};
                const Vec3 out{p.x - core.x, p.y - core.y, p.z - core.z};
                const double k = radius / 2 / std::sqrt(out.x * out.x + out.y * out.y + out.z * out.z);
                double depth = 0;
                const QPointF at = camera.project(model * Vec3{(core.x + out.x * k) * grown, (core.y + out.y * k) * grown, (core.z + out.z * k) * grown}, depth);
                net[j * n + i] = {(at.x() - area.left()) * sx, (at.y() - area.top()) * sy, u, v};
            }
        }
        for (size_t j = 0; j + 1 < n; ++j) {
            for (size_t i = 0; i + 1 < n; ++i) {
                const Vertex &a = net[j * n + i], &b = net[j * n + i + 1], &c = net[(j + 1) * n + i + 1], &d = net[(j + 1) * n + i];
                // The winding of kUv, as facing() expects it.
                triangle(faces[f], b, a, d);
                triangle(faces[f], b, d, c);
            }
        }
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(area, image);
    painter.restore();
}

bool facing(const std::array<QPointF, 4>& q) {
    double area = 0;
    for (int i = 0; i < 4; ++i) area += q[i].x() * q[(i + 1) % 4].y() - q[(i + 1) % 4].x() * q[i].y();
    return area < 0;
}

void paint(QPainter& painter, std::vector<Quad>& quads) {
    std::sort(quads.begin(), quads.end(), [](const Quad& a, const Quad& b) { return a.depth < b.depth; });
    const QTransform base = painter.worldTransform();
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const Quad& q : quads) {
        QPolygonF from, to;
        for (int c = 0; c < 4; ++c) {
            from << QPointF(q.source.left() + kUv[c][0] * q.source.width(), q.source.top() + kUv[c][1] * q.source.height());
            to << q.screen[c];
        }
        QTransform map;
        if (!QTransform::quadToQuad(from, to, map)) continue;
        painter.setWorldTransform(map * base);
        painter.drawImage(q.source, *q.image, q.source);
    }
    painter.restore();
}

// The whole cube's turn for `animation` after `turns` of a full rotation.
Mat3 model(const QString& animation, double turns) {
    const double pi = std::numbers::pi;
    const double angle = 2 * pi * turns;
    const Mat3 tilt = rotation(kX, 0.15 * pi);
    if (animation == QLatin1String("inverted-spin")) return tilt * rotation(kY, -angle);
    // Rolling straight over, the front going up or down.
    if (animation == QLatin1String("up-spin")) return rotation(kX, -angle);
    if (animation == QLatin1String("down-spin")) return rotation(kX, angle);
    if (animation == QLatin1String("diagonal-spin")) {
        const double r = std::sqrt(0.5);
        return tilt * rotation({r, r, 0}, angle);
    }
    // Like Roblox's loading screen: the face turning in place, head-on.
    if (animation == QLatin1String("side-spin")) return rotation(kZ, -angle);
    return tilt * rotation(kY, angle);
}

// Rubik's cube: the stud turns a quarter at a time, left, right, up or down at random, and
// stops on each face, the way a Rubik's cube is turned over in the hand to look at one face.
// At speed 1 that is one face a second: a 0.45 s turn and the rest held still.
constexpr double kFaceSeconds = 1.0;
constexpr double kTurnShare = 0.45;

Mat3 quarter_turn(quint64 step) {
    std::mt19937 random(static_cast<std::mt19937::result_type>(step * 2654435761u + 1));
    const int pick = int(random() % 4);
    const double quarter = std::numbers::pi / 2;
    return rotation(pick < 2 ? kY : kX, pick % 2 ? quarter : -quarter);
}

// The stud's turn `seconds` into the animation. One state for every view, on one clock.
Mat3 rubiks_model(double seconds) {
    static Mat3 settled = rotation(kX, 0);  // the faces shown so far, all turns done
    static quint64 done = 0;
    const double faces = std::max(0.0, seconds / kFaceSeconds);
    const quint64 step = quint64(faces);
    if (step < done) {  // slowed down: start over
        settled = rotation(kX, 0);
        done = 0;
    }
    // At huge speeds only the last turns matter: the face it lands on is random either way.
    if (step - done > 64) done = step - 64;
    for (; done < step; ++done) settled = quarter_turn(done) * settled;
    const double phase = std::min(1.0, (faces - double(step)) / kTurnShare);
    const double eased = phase * phase * (3 - 2 * phase);
    // The turn in progress, as a part of its quarter.
    const Mat3 full = quarter_turn(step);
    const double quarter = std::numbers::pi / 2;
    Vec3 axis = kY;
    double sign = 1;
    if (std::abs(full[0][2]) > 0.5) {  // about y
        axis = kY;
        sign = full[0][2] > 0 ? 1 : -1;
    } else {  // about x
        axis = kX;
        sign = full[2][1] > 0 ? 1 : -1;
    }
    // Head-on: between turns, one face square to the viewer.
    return rotation(axis, sign * eased * quarter) * settled;
}

}

CubeLook cube_look(const stud::config::StudSettings& settings) {
    CubeLook look;
    look.texture = QString::fromStdString(settings.stud_texture);
    if (!settings.stud_texture_file.empty()) {
        look.file = stud_textures_dir() + QLatin1Char('/') + QString::fromStdString(settings.stud_texture_file);
    }
    for (size_t i = 0; i < settings.stud_gradient.size() && i < look.corners.size(); ++i) {
        look.corners[i] = QColor(QString::fromStdString(settings.stud_gradient[i]));
    }
    look.animation = QString::fromStdString(settings.stud_animation);
    look.speed = settings.stud_speed;
    look.depth = settings.stud_depth;
    look.radius = settings.stud_radius / 100.0;
    look.wave = settings.stud_gradient_wave;
    look.blend = QString::fromStdString(settings.stud_blend);
    return look;
}

void set_cube_look(const CubeLook& look) {
    g_look = look;
    g_random_files.clear();
    g_random_file.clear();
    g_random_since = -1;
    if (look.texture == QLatin1String("random")) {
        const QDir dir(stud_textures_dir());
        for (const QString& name : dir.entryList({QStringLiteral("*.png"), QStringLiteral("*.PNG")}, QDir::Files)) {
            g_random_files << dir.filePath(name);
        }
        if (g_random_files.isEmpty()) {
            std::printf("stud: no PNG in %s for the cube's random texture; it shows the stud\n",
                        qPrintable(stud_textures_dir()));
        }
    }
    ++g_generation;
}

std::array<QColor, 8> default_cube_colours() {
    std::array<QColor, 8> colours{};
    for (size_t i = 0; i < colours.size(); ++i) colours[i] = QColor::fromRgbF(kColors[i].x, kColors[i].y, kColors[i].z);
    return colours;
}

QString stud_textures_dir() { return QString::fromStdString(stud::paths::config_dir()) + QStringLiteral("/stud-textures"); }

void draw_cube(QPainter& painter, const QRectF& area, double seconds) {
    pick_random_texture();
    const double aspect = area.height() > 0 ? area.width() / area.height() : 1.0;
    // Far: a corner (0.87 from the centre) just reaches the edge of the view.
    const Camera camera = g_look.depth ? Camera{area, aspect, 2.1, 1.0} : Camera{area, aspect, 40.0, 40.0 / 1.75};
    std::vector<Quad> quads;
    // Rubik's cube keeps one state for every view, so it reads one clock: Settings' preview and the
    // loading screen show the same face.
    const Mat3 m = g_look.animation == QLatin1String("rubiks-cube")
                       ? rubiks_model(cube_clock().elapsed() / 1000.0 * g_look.speed)
                       : model(g_look.animation, seconds * g_look.speed / 4.0);
    const auto& faces = face_images();
    if (g_look.radius > 0) return paint_rounded(painter, camera, m, faces, std::min(1.0, g_look.radius));
    std::array<QPointF, 8> screen{};
    std::array<double, 8> depth{};
    for (size_t i = 0; i < kCorners.size(); ++i) screen[i] = camera.project(m * kCorners[i], depth[i]);
    for (int f = 0; f < 6; ++f) {
        Quad q{};
        for (int c = 0; c < 4; ++c) {
            q.screen[c] = screen[kFaces[f][c]];
            q.depth += depth[kFaces[f][c]];
        }
        if (!facing(q.screen)) continue;
        q.image = &faces[f];
        q.source = QRectF(0, 0, faces[f].width(), faces[f].height());
        quads.push_back(q);
    }
    paint(painter, quads);
}

void cube_client_changed() { ++g_generation; }
