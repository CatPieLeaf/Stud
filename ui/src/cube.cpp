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
    const int side = std::min(512, std::max(image.width(), image.height()));
    image = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

const std::array<QImage, 6>& face_images() {
    static unsigned generation = 0;
    static std::array<QImage, 6> faces;
    if (generation == g_generation) return faces;
    generation = g_generation;
    if (const QImage texture = chosen_texture(); !texture.isNull()) {
        // The chosen picture as it is, on every face.
        faces.fill(texture);
        return faces;
    }
    std::array<Vec3, 8> colours = kColors;
    for (size_t i = 0; i < colours.size(); ++i) {
        if (g_look.corners[i].isValid()) {
            colours[i] = {g_look.corners[i].redF(), g_look.corners[i].greenF(), g_look.corners[i].blueF()};
        }
    }
    int size = 0;
    const std::vector<unsigned char> stud = load_one_stud(size);
    const int n = stud.empty() ? 64 : size;
    for (int f = 0; f < 6; ++f) {
        QImage image(n, n, QImage::Format_RGB32);
        for (int y = 0; y < n; ++y) {
            const double v = (y + 0.5) / n;
            for (int x = 0; x < n; ++x) {
                const double u = (x + 0.5) / n;
                double rgb[3] = {0, 0, 0};
                for (int c = 0; c < 4; ++c) {
                    const double w = (kUv[c][0] ? u : 1 - u) * (kUv[c][1] ? v : 1 - v);
                    const Vec3& col = colours[kFaces[f][c]];
                    rgb[0] += w * col.x;
                    rgb[1] += w * col.y;
                    rgb[2] += w * col.z;
                }
                if (!stud.empty()) {
                    const double t = stud[static_cast<size_t>(y) * n + x] / 255.0;
                    for (double& c : rgb) c = c < 0.5 ? 2 * c * t : 1 - 2 * (1 - c) * (1 - t);
                }
                image.setPixel(x, y, qRgb(int(rgb[0] * 255), int(rgb[1] * 255), int(rgb[2] * 255)));
            }
        }
        faces[f] = image;
    }
    return faces;
}

// One quad to draw: where its corners land, how near it is, and what fills it.
struct Quad {
    std::array<QPointF, 4> screen;
    double depth;
    const QImage* image;  // null: a dark inside face of the Rubik's cube
    QRectF source;        // the part of `image` it shows
};

struct Camera {
    QRectF area;
    double aspect;
    static constexpr double kDistance = 2.1;

    // Into the view, and where on screen. `z` comes back as depth: larger is nearer.
    QPointF project(const Vec3& p, double& z) const {
        z = p.z - kDistance;
        const double nx = (p.x / (0.5 * aspect)) / -z;
        const double ny = (p.y / 0.5) / -z;
        return {area.left() + (nx + 1) / 2 * area.width(), area.top() + (1 - ny) / 2 * area.height()};
    }
};

// Facing the camera: corners in kFaces order wind clockwise on screen.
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
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Quad& q : quads) {
        if (q.image == nullptr) {
            painter.setWorldTransform(base);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0x1B, 0x15, 0x0D));
            painter.drawPolygon(q.screen.data(), 4);
            continue;
        }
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
    const Mat3 yaw = rotation(kY, 0.15 * pi);
    if (animation == QLatin1String("inverted-spin")) return tilt * rotation(kY, -angle);
    // Rolling over, the front going up or down, turned a little so it reads as a cube.
    if (animation == QLatin1String("up-spin")) return rotation(kX, -angle) * yaw;
    if (animation == QLatin1String("down-spin")) return rotation(kX, angle) * yaw;
    if (animation == QLatin1String("diagonal-spin")) {
        const double r = std::sqrt(0.5);
        return tilt * rotation({r, r, 0}, angle);
    }
    // Like Roblox's loading screen: the face turning in place, seen nearly head-on.
    if (animation == QLatin1String("side-spin")) return rotation(kZ, -angle) * rotation(kX, 0.06 * pi) * rotation(kY, 0.06 * pi);
    return tilt * rotation(kY, angle);
}

// The Rubik's cube: 27 cubies, a layer turning at a time. Each cycle is eight random quarter
// turns and the same eight undone, so the picture comes back whole before the next one.
constexpr int kScramble = 8;
constexpr double kTurnSeconds = 0.6;

struct Move {
    int axis;   // 0 x, 1 y, 2 z
    int layer;  // -1, 0 or 1
    int sign;   // +1 or -1 quarter turn
};

std::array<Move, 2 * kScramble> cycle_moves(quint64 cycle) {
    std::mt19937 random(static_cast<std::mt19937::result_type>(cycle * 2654435761u + 1));
    std::array<Move, 2 * kScramble> moves{};
    for (int i = 0; i < kScramble; ++i) {
        moves[i] = {int(random() % 3), int(random() % 3) - 1, random() % 2 ? 1 : -1};
        if (i > 0 && moves[i].axis == moves[i - 1].axis && moves[i].layer == moves[i - 1].layer) {
            moves[i].axis = (moves[i].axis + 1) % 3;  // no turn straight back over the last one
        }
    }
    for (int i = 0; i < kScramble; ++i) {
        const Move& undo = moves[kScramble - 1 - i];
        moves[kScramble + i] = {undo.axis, undo.layer, -undo.sign};
    }
    return moves;
}

Vec3 axis_of(int axis) { return axis == 0 ? kX : axis == 1 ? kY : kZ; }
double along(const Vec3& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

void rubiks_quads(const Camera& camera, double seconds, std::vector<Quad>& quads) {
    const double pi = std::numbers::pi;
    const double turn_time = seconds / kTurnSeconds;
    const quint64 step = quint64(std::max(0.0, turn_time));
    const quint64 cycle = step / (2 * kScramble);
    const int index = int(step % (2 * kScramble));
    const double phase = turn_time - std::floor(turn_time);
    const double eased = phase * phase * (3 - 2 * phase);
    const auto moves = cycle_moves(cycle);
    const Mat3 view = model(QStringLiteral("spin"), seconds / 8.0);

    const auto& faces = face_images();
    // Each face picture cut in 3x3, row by row from its top left.
    static unsigned cut_for = 0;
    static std::array<std::array<QRectF, 9>, 6> tiles;
    if (cut_for != g_generation) {
        cut_for = g_generation;
        for (int f = 0; f < 6; ++f) {
            const double t = faces[f].width() / 3.0;
            for (int i = 0; i < 9; ++i) tiles[f][i] = QRectF((i % 3) * t, (i / 3) * t, t, t);
        }
    }

    constexpr double kSize = 1.0 / 3;
    constexpr double kHalf = kSize / 2 * 0.94;  // a hairline gap between cubies
    for (int gx = -1; gx <= 1; ++gx) {
        for (int gy = -1; gy <= 1; ++gy) {
            for (int gz = -1; gz <= 1; ++gz) {
                const Vec3 home{double(gx), double(gy), double(gz)};
                // Where the cycle's finished turns have taken it, and the turn in progress.
                Mat3 placed = rotation(kX, 0);
                Vec3 at = home;
                for (int m = 0; m <= index; ++m) {
                    const Move& move = moves[m];
                    if (std::lround(along(at, move.axis)) != move.layer) continue;
                    const double amount = (m < index ? 1.0 : eased) * move.sign * pi / 2;
                    const Mat3 turn = rotation(axis_of(move.axis), amount);
                    placed = turn * placed;
                    if (m < index) {
                        at = turn * at;
                        at = {double(std::lround(at.x)), double(std::lround(at.y)), double(std::lround(at.z))};
                    }
                }
                std::array<QPointF, 8> screen{};
                std::array<double, 8> depth{};
                for (size_t c = 0; c < kCorners.size(); ++c) {
                    const Vec3 corner{home.x * kSize + kCorners[c].x * 2 * kHalf, home.y * kSize + kCorners[c].y * 2 * kHalf,
                                      home.z * kSize + kCorners[c].z * 2 * kHalf};
                    screen[c] = camera.project(view * (placed * corner), depth[c]);
                }
                for (int f = 0; f < 6; ++f) {
                    Quad q{};
                    for (int c = 0; c < 4; ++c) {
                        q.screen[c] = screen[kFaces[f][c]];
                        q.depth += depth[kFaces[f][c]];
                    }
                    if (!facing(q.screen)) continue;
                    // A sticker where this face was on the outside of the solved cube; the big face's
                    // picture, at the cubie's place on it. Inside faces are dark.
                    Vec3 normal{0, 0, 0};
                    for (int c = 0; c < 4; ++c) {
                        normal.x += kCorners[kFaces[f][c]].x / 2;
                        normal.y += kCorners[kFaces[f][c]].y / 2;
                        normal.z += kCorners[kFaces[f][c]].z / 2;
                    }
                    const bool outside = home.x * normal.x + home.y * normal.y + home.z * normal.z > 0.5;
                    if (outside) {
                        // The big face's corners 1 -> 0 run along u, 1 -> 2 along v (kUv).
                        const Vec3 origin = kCorners[kFaces[f][1]];
                        const Vec3 u_end = kCorners[kFaces[f][0]], v_end = kCorners[kFaces[f][2]];
                        const Vec3 centre{home.x * kSize, home.y * kSize, home.z * kSize};
                        const auto coordinate = [&](const Vec3& end) {
                            const Vec3 d{end.x - origin.x, end.y - origin.y, end.z - origin.z};
                            return ((centre.x - origin.x) * d.x + (centre.y - origin.y) * d.y +
                                    (centre.z - origin.z) * d.z) /
                                   (d.x * d.x + d.y * d.y + d.z * d.z);
                        };
                        const int col = std::clamp(int(coordinate(u_end) * 3), 0, 2);
                        const int row = std::clamp(int(coordinate(v_end) * 3), 0, 2);
                        q.image = &faces[f];
                        q.source = tiles[f][row * 3 + col];
                    }
                    quads.push_back(q);
                }
            }
        }
    }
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
    const Camera camera{area, area.height() > 0 ? area.width() / area.height() : 1.0};
    std::vector<Quad> quads;
    if (g_look.animation == QLatin1String("rubiks-cube")) {
        // One clock for every view, so the cube in Settings and the one on the loading screen agree.
        rubiks_quads(camera, cube_clock().elapsed() / 1000.0 * g_look.speed, quads);
        return paint(painter, quads);
    }
    const Mat3 m = model(g_look.animation, seconds * g_look.speed / 4.0);
    const auto& faces = face_images();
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
