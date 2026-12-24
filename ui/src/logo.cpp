#include "logo.h"

#include "theme.h"

#include <QDateTime>
#include <QFile>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <deque>

namespace {

// What tools/make-logo.py writes: the letters as one path, a gradient for the outline,
// the outline's width and the text's colour.
struct Title {
    QRectF view;
    QPainterPath letters;
    QLineF axis;
    std::vector<std::pair<double, QColor>> stops;
    double outline = 0;
    QColor text;
};

// The absolute commands fontTools' SVG pen writes: M, L, H, V, Q, C and Z, with a
// command's letter left out when it repeats (after M, a repeat is an L).
QPainterPath parse_path(const QString& d) {
    static const QRegularExpression token(QStringLiteral("[A-Za-z]|-?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?"));
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    QStringList tokens;
    for (auto it = token.globalMatch(d); it.hasNext();) tokens << it.next().captured();
    QChar command;
    qsizetype i = 0;
    const auto number = [&] { return i < tokens.size() ? tokens[i++].toDouble() : 0.0; };
    const auto point = [&] {
        const double x = number();
        return QPointF(x, number());
    };
    while (i < tokens.size()) {
        if (tokens[i].front().isLetter()) command = tokens[i++].front();
        switch (command.unicode()) {
            case 'M':
                path.moveTo(point());
                command = QLatin1Char('L');
                break;
            case 'L': path.lineTo(point()); break;
            case 'H': path.lineTo(number(), path.currentPosition().y()); break;
            case 'V': path.lineTo(path.currentPosition().x(), number()); break;
            case 'Q': {
                const QPointF c = point();
                path.quadTo(c, point());
                break;
            }
            case 'C': {
                const QPointF a = point();
                const QPointF b = point();
                path.cubicTo(a, b, point());
                break;
            }
            case 'Z':
            case 'z': path.closeSubpath(); break;
            default: ++i; break;  // nothing make-logo.py writes
        }
    }
    return path;
}

const Title& title() {
    static const Title parsed = [] {
        Title t;
        QFile file(QStringLiteral(":/stud-title.svg"));
        if (!file.open(QIODevice::ReadOnly)) return t;
        QXmlStreamReader xml(&file);
        int uses = 0;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement) continue;
            const auto a = xml.attributes();
            const auto num = [&](const char* name) { return a.value(QLatin1String(name)).toDouble(); };
            if (xml.name() == QLatin1String("svg")) {
                const QStringList v = a.value(QLatin1String("viewBox")).toString().split(QLatin1Char(' '));
                if (v.size() == 4) t.view = QRectF(v[0].toDouble(), v[1].toDouble(), v[2].toDouble(), v[3].toDouble());
            } else if (xml.name() == QLatin1String("path")) {
                t.letters = parse_path(a.value(QLatin1String("d")).toString());
            } else if (xml.name() == QLatin1String("linearGradient")) {
                t.axis = QLineF(num("x1"), num("y1"), num("x2"), num("y2"));
            } else if (xml.name() == QLatin1String("stop")) {
                t.stops.emplace_back(num("offset"), QColor(a.value(QLatin1String("stop-color")).toString()));
            } else if (xml.name() == QLatin1String("use")) {
                if (uses++ == 0) {
                    t.outline = num("stroke-width");
                } else {
                    t.text = QColor(a.value(QLatin1String("fill")).toString());
                }
            }
        }
        return t;
    }();
    return parsed;
}

LogoLook g_look;

}  // namespace

LogoLook logo_look(const stud::config::StudSettings& settings) {
    LogoLook look;
    if (!settings.logo_text.empty()) look.text = QColor(QString::fromStdString(settings.logo_text));
    look.wave = settings.logo_gradient_wave;
    look.gradient = stud::ui::theme::is_gradient("title", settings.theme_colours, settings.theme_gradients);
    for (const std::string& colour : settings.logo_gradient) look.outline.emplace_back(QString::fromStdString(colour));
    return look;
}

namespace {
unsigned g_logo_generation = 0;

// The wave's place in its turn, in steps too small to see.
constexpr int kWaveStepsPerSecond = 30;
constexpr int kWaveSteps = stud::ui::theme::kRainbowSeconds * kWaveStepsPerSecond;
int wave_step() { return int(QDateTime::currentMSecsSinceEpoch() * kWaveStepsPerSecond / 1000 % kWaveSteps); }
int g_wave_drawn = -1;
}

void set_logo_look(const LogoLook& look) {
    g_look = look;
    if (!look.gradient) {
        const std::vector<QColor> own = default_logo_look().outline;
        const bool chosen = !look.outline.empty() && look.outline.front().isValid() && look.outline.front() != own.front();
        g_look.outline.assign(own.size(), chosen ? look.outline.front() : stud::ui::theme::kAccent);
        g_look.wave = false;
    }
    ++g_logo_generation;
}

unsigned logo_generation() {
    if (const int step = g_look.wave ? wave_step() : -1; step != g_wave_drawn) {
        g_wave_drawn = step;
        ++g_logo_generation;
    }
    return g_logo_generation;
}

LogoLook default_logo_look() {
    LogoLook look;
    look.text = title().text;
    for (const auto& [offset, colour] : title().stops) look.outline.push_back(colour);
    return look;
}

double logo_aspect() {
    const QRectF view = title().view;
    return view.isEmpty() ? 1.0 : view.width() / view.height();
}

QImage logo_image(int width, qreal ratio) { return logo_image(width, ratio, g_look); }

namespace {

// The title's two shapes at one size, opaque where they are: the letters with their outline, and
// the letters alone. Stroking the outline is most of the work of drawing the title, and the
// shapes stay while the colours move.
struct Shapes {
    int width;
    qreal ratio;
    QImage outlined, letters;
};

const Shapes& shapes(int width, qreal ratio) {
    static std::deque<Shapes> kept;  // a few sizes are ever shown
    for (const Shapes& s : kept) {
        if (s.width == width && s.ratio == ratio) return s;
    }
    const Title& t = title();
    const double scale = width / t.view.width();
    const auto draw = [&](const QPen& pen) {
        QImage image(QSize(qRound(width * ratio), qRound(t.view.height() * scale * ratio)),
                     QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        image.setDevicePixelRatio(ratio);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(scale, scale);  // the image's own pixel ratio already scales to device pixels
        p.translate(-t.view.topLeft());
        p.setPen(pen);
        p.setBrush(Qt::black);
        p.drawPath(t.letters);
        return image;
    };
    if (kept.size() == 8) kept.pop_front();
    kept.push_back({width, ratio, draw(QPen(Qt::black, t.outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)),
                    draw(Qt::NoPen)});
    return kept.back();
}

// `shape` in `colours`, given in the title's own coordinates.
QImage filled(const QImage& shape, double scale, QPointF origin, const QBrush& colours) {
    QImage image = shape;
    QPainter p(&image);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.scale(scale, scale);
    p.translate(-origin);
    p.fillRect(QRectF(origin, image.deviceIndependentSize() / scale).adjusted(-1, -1, 1, 1), colours);
    return image;
}

}  // namespace

QImage logo_image(int width, qreal ratio, const LogoLook& look) {
    const Title& t = title();
    if (t.view.isEmpty() || width <= 0) return {};
    const double scale = width / t.view.width();
    QLinearGradient gradient(t.axis.p1(), t.axis.p2());
    const size_t n = t.stops.size();
    const auto colour = [&](size_t i) {
        const bool own = look.outline.size() != n || !look.outline[i].isValid();
        return own ? t.stops[i].second : look.outline[i];
    };
    // With the wave on each stop fades into the next one's colour, and on, back to its own.
    const double at = look.wave ? double(wave_step()) / kWaveSteps * double(n) : 0.0;
    const size_t whole = size_t(at);
    const float part = float(at - double(whole));
    for (size_t i = 0; i < n; ++i) {
        const QColor a = colour((i + whole) % n), b = colour((i + whole + 1) % n);
        gradient.setColorAt(t.stops[i].first, QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part,
                                                               a.greenF() + (b.greenF() - a.greenF()) * part,
                                                               a.blueF() + (b.blueF() - a.blueF()) * part));
    }

    const Shapes& shape = shapes(width, ratio);
    QImage image = filled(shape.outlined, scale, t.view.topLeft(), gradient);
    const QImage letters = filled(shape.letters, scale, t.view.topLeft(), look.text.isValid() ? look.text : t.text);
    QPainter(&image).drawImage(QPointF(0, 0), letters);
    return image;
}
