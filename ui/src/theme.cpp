#include "theme.h"

#include "backdrop.h"
#include "mono_icon.h"
#include "panorama.h"
#include "stud/settings.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QSlider>
#include <QToolTip>
#include <QScrollArea>
#include <QTreeView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QHash>
#include <QLineEdit>
#include <QMenu>
#include <QImageReader>
#include <QMovie>
#include <QCoreApplication>
#include <QPainter>
#include <QPixmapCache>
#include <QScreen>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QProxyStyle>
#include <QPushButton>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QToolButton>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QHoverEvent>
#include <QWindow>

#include <QScreen>
#include <QGuiApplication>
#include <tuple>
#include <utility>
#include <vector>
#include <QScopeGuard>
#include <QAbstractScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QDateTime>
#include <QFileInfo>
#include <algorithm>

namespace stud::ui::theme {
namespace {

QColor kGridLine = QColor::fromRgbF(128 / 255.0, 158 / 255.0, 197 / 255.0, 0.09);
// Manga's hard square shadow, under buttons.
constexpr int kButtonShadow = 3;
constexpr int kCategoryGap = 8;  // between a category's icon and its name
constexpr int kControlHeight = 30;
// grid.css: transition: border-color 140ms, color 140ms, background-color 140ms.
constexpr int kHoverMs = 140;
constexpr int kMoveMs = 240;  // a hover that moves something: sweep and sink
constexpr int kSwitchMs = 160;

QColor kField{0x09, 0x0b, 0x0f};    // grid.css entry: rgba(0, 0, 0, 0.45) on the page
QColor kPressed{0x2b, 0x33, 0x40};  // rgba(240, 240, 240, 0.12) on a button
QColor kHot{0x26, 0x33, 0x44};      // a hovered button
QColor kSelected = QColor::fromRgbF(166 / 255.0, 200 / 255.0, 1.0, 0.10);
QColor kClear{0x20, 0x2b, 0x38, 0};  // kRaised, fully transparent: fades in as kRaised
QColor kDisabled{0x5d, 0x68, 0x78};
QColor kAccentHot{0xc1, 0xd8, 0xfa};
QString g_background;
int g_pictures = 0;  // moves on when a picture's file changed, so all are read again
bool g_stretch = false;
bool g_grid = true;
bool g_studs = false;
int g_radius = 0;
int g_transparency = 0;
bool g_blur = false;
int g_window_radius = 0;
int g_overlay = 0;
int g_shadow_blur = 0;
int g_window_shadow = 0;
int g_shadow_opacity = 100;
bool g_outlines = true;
bool g_legacy = false;
// The elements with more than one colour, and the picture on buttons.
std::map<const QColor*, Paint> g_gradients;
QImage g_button_picture;
constexpr int kTextureScale = 2;  // drawn at twice its size, so it is sharp on a scaled display
// How far under the pointer a button moves onto its shadow, and whether its colour sweeps in.
bool g_sink = false;
bool g_sweep = false;
bool g_trace = false;
bool g_still = false;  // the outline whole, fading, rather than traced
bool g_fade = true;
QString g_progress;
QString g_scrollbar, g_switch, g_slider;

// Whether any of Stud's windows is on screen; each is painted again when `update`.
bool windows_on_screen(bool update) {
    bool any = false;
    for (QWidget* window : QApplication::topLevelWidgets()) {
        const Qt::WindowType type = window->windowType();
        if ((type != Qt::Window && type != Qt::Dialog) || !window->isVisible() || window->isMinimized()) continue;
        any = true;
        if (update) window->update();
    }
    return any;
}

// The picture `reader` has, drawn large enough for any window: a vector picture's own size can be tiny.
QImage still(QImageReader& reader) {
    if (reader.format().startsWith("svg") && qApp->primaryScreen() != nullptr) {
        const QScreen* screen = qApp->primaryScreen();
        reader.setScaledSize(reader.size().scaled((QSizeF(screen->size()) * screen->devicePixelRatio()).toSize(),
                                                  Qt::KeepAspectRatioByExpanding));
    }
    return reader.read();
}

// The chosen background picture, read once per file; null for the grid or a picture that can't be read.
// An animated one is its current frame, and plays while a window is there to show it.
const QImage& background_picture() {
    static QString path;
    static int read = 0;
    static QImage picture;
    static QMovie* movie = nullptr;
    if (std::exchange(read, g_pictures) != g_pictures || path != g_background) {
        path = g_background;
        delete movie;
        movie = nullptr;
        QImageReader reader(g_background);
        if (!g_background.isEmpty() && reader.supportsAnimation() && reader.imageCount() != 1) {
            movie = new QMovie(g_background, {}, qApp);
            QObject::connect(movie, &QMovie::frameChanged, movie, [] {
                picture = movie->currentImage();
                if (!windows_on_screen(true)) movie->setPaused(true);
            });
            movie->start();
            picture = movie->currentImage();
        } else {
            picture = g_background.isEmpty() ? QImage() : still(reader);
        }
    }
    if (movie != nullptr && movie->state() == QMovie::Paused && windows_on_screen(false)) movie->setPaused(false);
    return picture;
}

QString g_mono_family;
// The bundled families, loaded once.
QString g_body_family, g_bundled_mono;

// The rectangle `r` (logical) in device pixels, each edge rounded to a whole pixel.
QRect device_rect(QPainter* p, const QRect& r) {
    const QRectF d = p->deviceTransform().mapRect(QRectF(r));
    const int left = qRound(d.left()), top = qRound(d.top());
    return {left, top, qRound(d.right()) - left, qRound(d.bottom()) - top};
}

void fill_device(QPainter* p, const QRect& d, const QBrush& brush) {
    p->fillRect(p->deviceTransform().inverted().mapRect(QRectF(d)), brush);
}

QColor mix(const QColor& a, const QColor& b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

// What the style sheet still draws: things Qt's style sheets do well and that need no
// animation. Buttons, dropdowns, fields, switches and tabs are GridStyle's, below.
// Layout only: every colour comes from the palette or GridStyle, so a recolour is a palette
// change and a repaint, never a rebuilt style sheet (which re-polishes every widget).
const char* const kStyleSheet = R"(
QComboBox QAbstractItemView::item { min-height: 26px; padding: 0 10px; }
QListView::item, QTreeView::item, QTableView::item { padding: 4px 6px; }
QTabWidget::pane { border: none; background: transparent; top: 6px; }
QTabWidget::tab-bar { alignment: left; }
QLabel#gridSection { font-weight: bold; }
QLabel#gridRowHeading { font-weight: bold; }
QLabel#gridRowSubtitle { font-size: 11.5px; }
)";

// One cell of the page's pattern, `scale` times its size.
QPixmap pattern_cell(double scale, const QColor& page, double by = 0) {
    const int side = qRound(kGridCell * scale);
    QPixmap grid(side, side);
    grid.fill(page);
    if (!g_grid || !background_picture().isNull()) return grid;
    QPainter p(&grid);
    p.scale(scale, scale);
    if (g_studs) {
        p.translate(by / scale, by / scale);
        const QRectF stud = stud_in(QRectF(0, 0, kGridCell, kGridCell));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        // The groove round the stud, lit from the top left, and the raised face in it.
        const QColor bright = mix(kWindow, kOutline, 0.8), dark = mix(kWindow, Qt::black, 0.45), face = mix(kWindow, kRaised, 0.7);
        paint_stud(&p, stud, 1, bright, dark, mix(face, kOutline, 0.25), face);
    } else {
        p.setPen(kGridLine);
        p.drawLine(0, 0, kGridCell - 1, 0);
        p.drawLine(0, 0, 0, kGridCell - 1);
    }
    return grid;
}

QPalette grid_palette() {
    // A chosen picture is drawn over each window by paint_background; under it, the plain page.
    QPalette pal;
    pal.setBrush(QPalette::Window, QBrush(kWindow, pattern_cell(1, kWindow)));
    pal.setColor(QPalette::WindowText, kText);
    pal.setColor(QPalette::Base, kField);
    pal.setColor(QPalette::AlternateBase, kCard);
    pal.setColor(QPalette::Text, kText);
    pal.setColor(QPalette::Button, kRaised);
    pal.setColor(QPalette::ButtonText, kText);
    pal.setColor(QPalette::BrightText, kAccent);
    pal.setColor(QPalette::Highlight, kOutline);
    pal.setColor(QPalette::HighlightedText, kText);
    pal.setColor(QPalette::ToolTipBase, kMenu);
    pal.setColor(QPalette::ToolTipText, kSecondary);
    pal.setColor(QPalette::PlaceholderText, kMuted);
    pal.setColor(QPalette::Light, kOutline);
    pal.setColor(QPalette::Midlight, kLine);
    pal.setColor(QPalette::Mid, kLine);
    pal.setColor(QPalette::Dark, kBar);
    pal.setColor(QPalette::Shadow, kShadow);
    pal.setColor(QPalette::Link, kAccent);
    pal.setColor(QPalette::LinkVisited, kAccent);
    pal.setColor(QPalette::Accent, kAccent);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        pal.setColor(QPalette::Disabled, role, kMuted);
    }
    return pal;
}

// How far a widget is through its hover fade (0 to 1), from the Animator below; a widget it
// doesn't follow is simply hovered or not.
double hover_of(const QStyleOption* option, const QWidget* widget) {
    if (const auto* bar = qobject_cast<const QTabBar*>(widget)) {
        // The tab under the pointer fades in while the one before it fades out.
        const int tab = bar->tabAt(option->rect.center());
        const double t = bar->property("gridHover").toDouble();
        if (tab < 0) return 0.0;
        if (tab == bar->property("gridTab").toInt() - 1) return t;
        return tab == bar->property("gridTabBefore").toInt() - 1 ? bar->property("gridTabFrom").toDouble() * (1.0 - t) : 0.0;
    }
    if (widget != nullptr) {
        const QVariant v = widget->property("gridHover");
        if (v.isValid()) return v.toDouble();
    }
    return option->state & QStyle::State_MouseOver ? 1.0 : 0.0;
}

// How far a switch is towards on (0 to 1), animated when it is toggled. Only a running fade is
// asked: one set while its signals are blocked never says it was toggled.
double on_of(const QStyleOption* option, const QWidget* widget) {
    if (widget != nullptr && widget->findChild<QTimer*>(QStringLiteral("gridOn"), Qt::FindDirectChildrenOnly) != nullptr) {
        return widget->property("gridOn").toDouble();
    }
    return option->state & QStyle::State_On ? 1.0 : 0.0;
}

// A one-pixel border inside `r`, as four filled strips. A pen line on the edge would be cut
// in half by the widget's edge at a fractional display scale (125%, 150%), on the left and top.
}

// The corner radius `r` can take: the chosen one, at most half its shorter side.
double radius_for(const QRect& r) { return std::min<double>(g_radius, std::min(r.width(), r.height()) / 2.0); }

// `r` on whole device pixels, as the square shapes are: at a fractional scale a rounded shape
// would otherwise sit between pixels, look cut at an edge and off-centre against its icon.
QRectF snapped(QPainter* p, const QRect& r) { return p->deviceTransform().inverted().mapRect(QRectF(device_rect(p, r))); }

void fill(QPainter* p, const QRect& r, const QColor& colour, bool round) {
    const QBrush brush = brush_of(colour, r);
    if (round && g_radius > 0) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(brush);
        p->drawRoundedRect(snapped(p, r), radius_for(r), radius_for(r));
        p->restore();
        return;
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    fill_device(p, device_rect(p, r), brush);
    p->restore();
}

Paint parse_paint(const QString& text) {
    Paint paint;
    const QString degrees = text.section(QLatin1Char('@'), 1);
    if (!degrees.isEmpty()) paint.degrees = degrees.toInt();
    for (const QString& stop : text.section(QLatin1Char('@'), 0, 0).split(QLatin1Char(','))) {
        const QColor colour = QColor::fromString(stop);
        if (!colour.isValid()) return {};
        paint.stops.append(colour);
    }
    return paint;
}

QString paint_text(const Paint& paint) {
    QStringList stops;
    for (const QColor& stop : paint.stops) stops.append(stop.name(stop.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb));
    return stops.join(QLatin1Char(',')) + (stops.size() > 1 ? QLatin1Char('@') + QString::number(paint.degrees) : QString());
}

std::vector<Element> elements() {
    const auto name = [](const char* text) { return QCoreApplication::translate("stud::ui::theme", text); };
    return {
        {"page", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Page")), &kWindow, true},
        {"grid", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Grid lines")), &kGridLine, false},
        {"titleBar", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Title bar")), &kBar, true},
        {"menus", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Menus")), &kMenu, true},
        {"cards", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Cards")), &kPanel, true},
        {"categories", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Categories")), &kCard, true},
        {"lists", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Lists")), &kView, false},
        {"fields", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Fields")), &kField, true},
        {"buttons", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Buttons")), &kRaised, true},
        {"buttonsHovered", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Hovered buttons")), &kHot, true},
        {"buttonsPressed", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Pressed buttons")), &kPressed, true},
        {"accent", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Accent")), &kAccent, true},
        {"accentHovered", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Hovered accent")), &kAccentHot, false},
        {"selection", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Selection")), &kSelected, true},
        {"lines", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Separators")), &kLine, false},
        {"outlines", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Outlines")), &kOutline, false},
        {"text", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Text")), &kText, false},
        {"textSecondary", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Secondary text")), &kSecondary, false},
        {"textMuted", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Muted text")), &kMuted, false},
        {"shadows", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Shadows")), &kShadow, false},
        {"windowShadows", name(QT_TRANSLATE_NOOP("stud::ui::theme", "Window shadows")), &kWindowShadow, false},
    };
}

bool is_gradient(const std::string& element, const std::map<std::string, std::string>& colours, const std::map<std::string, bool>& gradients) {
    if (element == "stud" || element == "title") return is_logo_gradient(element, gradients);
    if (const auto it = gradients.find(element); it != gradients.end()) return it->second;
    const auto it = colours.find(element);
    return it != colours.end() && parse_paint(QString::fromStdString(it->second)).stops.size() > 1;
}

QColor gradient_end(const QColor& colour) {
    QColor end = mix(colour, kAccent, 0.2);
    if (colour.rgb() == kAccent.rgb()) {
        // The accent has no accent to go to: a sixth of the colour wheel on.
        end = QColor::fromHslF(std::fmod(std::max(0.0f, colour.hslHueF()) + 1.0f / 6, 1.0f), colour.hslSaturationF(), colour.lightnessF());
    }
    end.setAlphaF(colour.alphaF());
    return end;
}

QBrush brush_of(const QColor& colour, const QRect& r) {
    // Which colour it is, not which value it has: two elements can share one.
    if (&colour == &kRaised && !g_button_picture.isNull() && !r.isEmpty()) {
        const QString key = QStringLiteral("stud-button-%1-%2x%3").arg(g_button_picture.cacheKey()).arg(r.width()).arg(r.height());
        QPixmap face;
        if (!QPixmapCache::find(key, &face)) {
            face = QPixmap::fromImage(g_button_picture.scaled(r.size() * kTextureScale, Qt::IgnoreAspectRatio,
                                                              Qt::SmoothTransformation));
            QPixmapCache::insert(key, face);
        }
        QBrush brush(face);
        brush.setTransform(QTransform::fromTranslate(r.x(), r.y()).scale(1.0 / kTextureScale, 1.0 / kTextureScale));
        return brush;
    }
    const auto it = g_gradients.find(&colour);
    if (it == g_gradients.end()) return colour;
    // Through the middle, long enough that the corners it points at get its first and last colour.
    const double angle = it->second.degrees * M_PI / 180.0;
    const double reach = (std::abs(r.width() * std::cos(angle)) + std::abs(r.height() * std::sin(angle))) / 2;
    const QPointF middle = QRectF(r).center(), way(reach * std::cos(angle), reach * std::sin(angle));
    QLinearGradient gradient(middle - way, middle + way);
    const auto& stops = it->second.stops;
    for (qsizetype i = 0; i < stops.size(); ++i) gradient.setColorAt(double(i) / double(stops.size() - 1), stops[i]);
    return gradient;
}

namespace {

// `size` with `radius` corners in `colour`, blurred `reach` pixels each way on a canvas that
// much larger all round. Three box blurs each way come close to a Gaussian.
// `part` filled where it lies inside `shape`, with a smooth edge: a painter's clip is not
// antialiased, and cut a rounded edge into steps.
void fill_within(QPainter* p, const QRect& part, const QPainterPath& shape, const QColor& colour) {
    QPainterPath area;
    area.addRect(QRectF(part));
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->fillPath(area.intersected(shape), colour);
    p->restore();
}

// `cut`: the face's own shape, `cut` pixels up and left of the shadow, is taken out smoothly
// (no cut when negative), so nothing of it shows through a see-through face.
QImage blurred_face(const QSize& size, double radius, int reach, const QColor& colour, int cut = -1) {
    static QHash<QString, QImage> cache;
    const QString key = QStringLiteral("%1x%2 %3 %4 %5 %6").arg(size.width()).arg(size.height()).arg(radius).arg(reach).arg(colour.rgba()).arg(cut);
    if (auto found = cache.constFind(key); found != cache.constEnd()) return *found;
    QImage image(size + QSize(2 * reach, 2 * reach), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(colour);
        painter.drawRoundedRect(QRectF(QPointF(reach, reach), QSizeF(size)), radius, radius);
    }
    const int w = image.width(), h = image.height(), box = std::max(1, reach / 3);
    std::vector<int> sums(4), line(size_t(std::max(w, h)) * 4);
    for (int pass = 0; pass < 3; ++pass) {
        for (int axis = 0; axis < 2; ++axis) {
            const int length = axis == 0 ? w : h, lines = axis == 0 ? h : w;
            for (int l = 0; l < lines; ++l) {
                const auto at = [&](int i) -> uchar* {
                    return axis == 0 ? image.scanLine(l) + size_t(i) * 4 : image.scanLine(i) + size_t(l) * 4;
                };
                std::fill(sums.begin(), sums.end(), 0);
                for (int i = 0; i <= box && i < length; ++i) {
                    for (int c = 0; c < 4; ++c) sums[c] += at(i)[c];
                }
                for (int i = 0; i < length; ++i) {
                    for (int c = 0; c < 4; ++c) line[size_t(i) * 4 + c] = sums[c] / (2 * box + 1);
                    if (i + box + 1 < length) {
                        for (int c = 0; c < 4; ++c) sums[c] += at(i + box + 1)[c];
                    }
                    if (i - box >= 0) {
                        for (int c = 0; c < 4; ++c) sums[c] -= at(i - box)[c];
                    }
                }
                for (int i = 0; i < length; ++i) {
                    for (int c = 0; c < 4; ++c) at(i)[c] = uchar(line[size_t(i) * 4 + c]);
                }
            }
        }
    }
    // ponytail: the cache is dropped whole when full; a size-keyed LRU if windows resize a lot.
    if (cut >= 0) {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawRoundedRect(QRectF(QPointF(reach - cut, reach - cut), QSizeF(size)), radius, radius);
    }
    if (cache.size() >= 64) cache.clear();
    cache.insert(key, image);
    return image;
}

}

namespace {

// `body`, a rounded rectangle, blurred `reach` pixels out. One small piece is blurred per
// radius and reach, and its straight middle stretched to any size, so a new blur value costs
// a handful of blurs, not one per size of element.
void draw_blurred(QPainter* p, const QRect& body, double radius, int reach, int cut = -1, const QColor& colour = kShadow) {
    // Wide enough that the middle row and column run clear of every curve, the cut's too.
    const int k = int(std::ceil(radius)) + reach + std::max(cut, 0), piece = 2 * k + 1;
    const QRect target = body.adjusted(-reach, -reach, reach, reach);
    if (body.width() < piece || body.height() < piece) {
        p->drawImage(target.topLeft(), blurred_face(body.size(), radius, reach, colour, cut));
        return;
    }
    const QImage image = blurred_face(QSize(piece, piece), radius, reach, colour, cut);
    const int c = k + reach, s = image.width();
    const int xs[] = {0, c, c + 1, s}, ys[] = {0, c, c + 1, s};
    const int xt[] = {target.left(), target.left() + c, target.right() + 1 - c, target.right() + 1};
    const int yt[] = {target.top(), target.top() + c, target.bottom() + 1 - c, target.bottom() + 1};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            p->drawImage(QRectF(xt[col], yt[row], xt[col + 1] - xt[col], yt[row + 1] - yt[row]), image,
                         QRectF(xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row]));
        }
    }
}

}  // namespace

void shadow(QPainter* p, const QRect& face, int drop, bool spread) {
    if (g_shadow_opacity <= 0) return;
    QColor colour = kShadow;
    colour.setAlphaF(colour.alphaF() * float(g_shadow_opacity) / 100.0f);
    const int reach = g_shadow_blur;
    const double radius = radius_for(face);
    QPainterPath covered;
    covered.addRoundedRect(snapped(p, face), radius, radius);
    if (reach <= 0) {
        // The face's own shape taken out as a path, so the edge stays smooth.
        QPainterPath cast;
        cast.addRoundedRect(snapped(p, face.translated(drop, drop)), radius, radius);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillPath(cast.subtracted(covered), colour);
        p->restore();
        return;
    }
    p->save();
    // Blurred at full strength; the opacity is the painter's, so changing it blurs nothing.
    p->setOpacity(p->opacity() * double(g_shadow_opacity) / 100.0);
    if (spread) {
        draw_blurred(p, face.translated(drop, drop), radius, reach, drop);
    } else {
        QPainterPath all;
        all.addRect(QRectF(face).adjusted(-reach, -reach, drop + reach, drop + reach));
        p->setClipPath(all - covered, Qt::IntersectClip);
        const QRect body = face.translated(drop, drop).adjusted(reach, reach, -reach, -reach);
        if (body.width() > 0 && body.height() > 0) draw_blurred(p, body, std::max(0.0, radius - reach), reach);
    }
    p->restore();
}

namespace {

constexpr char kSurface[] = "studShadowSurface";
constexpr char kCastFace[] = "studShadowFace";
constexpr char kCastDrop[] = "studShadowDrop";

QWidget* surface_of(const QWidget* w) {
    for (QWidget* up = w->parentWidget(); up != nullptr; up = up->parentWidget()) {
        if (up->property(kSurface).toBool()) return up;
        if (up->isWindow()) return nullptr;
    }
    return nullptr;
}

}  // namespace

// What casts on each surface, so painting one needn't look through all of its widgets.
auto& g_casters = *new QHash<QWidget*, QList<QPointer<QWidget>>>;  // never gone before the last widget

void mark_shadow_surface(QWidget* surface) { surface->setProperty(kSurface, true); }

bool cast_shadow(const QWidget* w, const QRect& face, int drop) {
    if (w == nullptr || g_legacy || shadow_reach() == 0) return false;
    QWidget* surface = surface_of(w);
    if (surface == nullptr) return false;
    auto* caster = const_cast<QWidget*>(w);
    if (!g_casters.contains(surface)) QObject::connect(surface, &QObject::destroyed, [surface] { g_casters.remove(surface); });
    auto& casters = g_casters[surface];
    const bool known = casters.contains(caster);
    if (!known) {
        casters.removeAll(nullptr);
        casters.append(caster);
    }
    if (!known || caster->property(kCastFace).toRect() != face || caster->property(kCastDrop).toInt() != drop) {
        caster->setProperty(kCastFace, face);
        caster->setProperty(kCastDrop, drop);
        surface->update();
    }
    return true;
}

void paint_shadows(QPainter* p, QWidget* surface, const QRect& dirty) {
    const int reach = shadow_reach();
    if (g_legacy || reach == 0) return;
    for (const QPointer<QWidget>& w : g_casters.value(surface)) {
        if (w == nullptr) continue;
        const QRect face = w->property(kCastFace).toRect();
        if (face.isEmpty() || !w->isVisible() || surface_of(w) != surface) continue;
        const int drop = w->property(kCastDrop).toInt();
        const QRect at = face.translated(w->mapTo(surface, QPoint()));
        if (!dirty.intersects(at.adjusted(-reach, -reach, drop + reach, drop + reach))) continue;
        // What scrolls casts only inside what it is seen through.
        QRegion clip(surface->rect());
        for (QWidget* up = w->parentWidget(); up != nullptr && up != surface; up = up->parentWidget()) {
            auto* area = qobject_cast<QAbstractScrollArea*>(up->parentWidget());
            if (area != nullptr && area->viewport() == up) clip &= QRect(up->mapTo(surface, QPoint()), up->size());
        }
        p->save();
        p->setClipRegion(clip, Qt::IntersectClip);
        shadow(p, at, drop, /*spread=*/true);
        p->restore();
    }
}

void make_see_through(QWidget* window) {
    if (window->testAttribute(Qt::WA_TranslucentBackground)) return;
    window->setAttribute(Qt::WA_TranslucentBackground);
    // Qt can have the platform window by now, made opaque: Wayland was told so once, and X11
    // fixes a window's format when it is created. Made again, it has the new format.
    if (QWindow* handle = window->windowHandle(); handle != nullptr && handle->handle() != nullptr) {
        handle->destroy();
        // The attribute alone reaches an existing window's format too late.
        QSurfaceFormat format = handle->requestedFormat();
        format.setAlphaBufferSize(8);
        handle->setFormat(format);
        handle->create();
    }
}

bool blur_behind() { return g_blur && g_transparency > 0; }

int element_radius() { return g_radius; }

// A menu's or a dropdown list's background: the bar's colour, as see-through as a window's
// background, not as an element's.
void fill_popup(QPainter* p, const QRect& r) {
    p->save();
    p->setOpacity(p->opacity() * (1.0 - g_transparency / 100.0));
    fill(p, r, kMenu);
    p->restore();
}

void outline(QPainter* p, const QRect& r, const QColor& colour, bool round) {
    // Without outlines the accent ones stay: they are what marks a selection or the focus.
    if (!g_outlines && colour != kAccent) return;
    if (round && g_radius > 0) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        // One device pixel thick (or the scale's whole pixels), like the square outline.
        const double scale = p->deviceTransform().m11();
        const double width = std::max(1, qRound(scale)) / scale, half = width / 2.0;
        p->setPen(QPen(colour, width));
        p->setBrush(Qt::NoBrush);
        const double radius = std::max(0.0, radius_for(r) - half);
        p->drawRoundedRect(snapped(p, r).adjusted(half, half, -half, -half), radius, radius);
        p->restore();
        return;
    }
    const QRect d = device_rect(p, r);
    const int px = std::max(1, qRound(p->deviceTransform().m11()));
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    fill_device(p, QRect(d.left(), d.top(), d.width(), px), colour);
    fill_device(p, QRect(d.left(), d.bottom() + 1 - px, d.width(), px), colour);
    fill_device(p, QRect(d.left(), d.top(), px, d.height()), colour);
    fill_device(p, QRect(d.right() + 1 - px, d.top(), px, d.height()), colour);
    p->restore();
}

void line(QPainter* p, int x, int y, int width, const QColor& colour) {
    const QRect d = device_rect(p, QRect(x, y, width, 1));
    const int px = std::max(1, qRound(p->deviceTransform().m11()));
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    fill_device(p, QRect(d.left(), d.top(), d.width(), px), colour);
    p->restore();
}

namespace {

QRect face_of(const QRect& r);

// How far a hovered button has moved onto its own shadow, which then no longer shows. In whole
// device pixels, or its edges and its text would jitter against each other on the way.
// No further than `widget` reaches: at a fractional scale its end can be a pixel short of the shadow's.
double sunk(QPainter* p, const QWidget* widget, double hover) {
    if (!g_sink || widget == nullptr) return 0;
    const QTransform to_device = p->deviceTransform();
    const QRectF own = to_device.mapRect(QRectF(widget->rect()));
    const QRect face = device_rect(p, face_of(widget->rect()));
    const double room = std::min(std::floor(own.right()) - face.left() - face.width(), std::floor(own.bottom()) - face.top() - face.height());
    return std::round(std::clamp(room, 0.0, kButtonShadow * to_device.m11()) * hover) / to_device.m11();
}

// Everything painted while this lives, moved with the button's face.
class Shifted {
public:
    Shifted(QPainter* p, const QWidget* widget, double hover) : p_(p), by_(sunk(p, widget, hover)) { p_->translate(by_, by_); }
    ~Shifted() { p_->translate(-by_, -by_); }
    Shifted(const Shifted&) = delete;
    Shifted& operator=(const Shifted&) = delete;

private:
    QPainter* p_;
    double by_;
};

// `from` on its way to `to`. Under a gradient or a picture only a veil of `to` is laid over it.
void fill_between(QPainter* p, const QRect& r, const QColor& from, const QColor& to, double t) {
    if (brush_of(from, r).style() == Qt::SolidPattern) return theme::fill(p, r, mix(from, to, t));
    theme::fill(p, r, from);
    if (t <= 0) return;
    p->save();
    p->setOpacity(p->opacity() * t * 0.5);
    theme::fill(p, r, to);
    p->restore();
}

}  // namespace

void paint_hover(QPainter* p, const QRect& r, const QColor& to, double t, const QColor& from, bool round) {
    if (from.isValid() && !g_sweep && !g_trace) return fill_between(p, r, from, to, t);
    if (from.isValid()) theme::fill(p, r, from, round);
    if (t <= 0) return;
    if (g_still) {
        // As thin as a window's.
        p->save();
        p->setOpacity(p->opacity() * t);
        outline(p, r, kAccent, round);
        return p->restore();
    }
    if (g_trace) {
        // An outline going round, in whole pixels.
        const double scale = p->deviceTransform().m11();
        const double width = std::max(1, qRound(2 * scale) - 1) / scale, half = width / 2;
        const double radius = std::max(0.0, (round ? radius_for(r) : 0.0) - half);
        QPainterPath path;
        path.addRoundedRect(snapped(p, r).adjusted(half, half, -half, -half), radius, radius);
        QPen pen(kAccent, width, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
        if (t < 1) pen.setDashPattern({path.length() * t / width, path.length() / width});
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->strokePath(path, pen);
        return p->restore();
    }
    if (g_sweep) {
        const double radius = round ? radius_for(r) : 0.0;
        QPainterPath shape;
        shape.addRoundedRect(snapped(p, r), radius, radius);
        return fill_within(p, QRect(r.left(), r.top(), int(std::lround(r.width() * t)), r.height()), shape, to);
    }
    p->save();
    p->setOpacity(p->opacity() * t);
    theme::fill(p, r, to, round);
    p->restore();
}
double hovered(const QWidget* widget) { return widget->isEnabled() ? widget->property("gridHover").toDouble() : 0.0; }
void sink(QPainter* p, const QWidget* button) {
    const double by = g_legacy ? 0 : sunk(p, button, hovered(button));
    p->translate(by, by);
}
QColor blend(const QColor& a, const QColor& b, double t) { return mix(a, b, t); }

namespace {

// What a progress bar over `r` shows: `done` of it filled, or `busy` for no known end.
void draw_progress(QPainter* p, const QRect& r, double done, bool busy) {
    constexpr int kSweepMs = 1500;
    const double t = double(QDateTime::currentMSecsSinceEpoch() % kSweepMs) / kSweepMs;
    const QRect filled(r.left(), r.top(), int(r.width() * done + 0.5), r.height());
    if (g_progress == QLatin1String("stripes")) {
        // Slanted at 45 degrees, moving one stripe and gap per sweep.
        theme::fill(p, filled, mix(kLine, kAccent, 0.45));
        const int step = 2 * r.height();
        QPainterPath stripes;
        for (int x = r.left() - 2 * step + int(2 * step * t); x < filled.right() + step; x += 2 * step) {
            stripes.addPolygon(QPolygon({{x, r.bottom() + 1}, {x + r.height(), r.top()}, {x + r.height() + step, r.top()}, {x + step, r.bottom() + 1}}));
        }
        QPainterPath shape;
        shape.addRoundedRect(snapped(p, filled), radius_for(filled), radius_for(filled));
        return fill_within(p, filled, shape.intersected(stripes), kAccent);
    }
    if (g_progress == QLatin1String("blocks")) {
        const int side = r.height(), step = side + side / 2;
        const int count = std::max(1, (r.width() + side / 2) / step);
        // Busy, a run of four goes round.
        const int head = int(t * count);
        for (int i = 0; i < count; ++i) {
            if (busy ? (head - i + count) % count < 4 : i < std::lround(done * count)) {
                theme::fill(p, QRect(r.left() + i * step, r.top(), side, side), kAccent);
            }
        }
        return;
    }
    if (g_progress == QLatin1String("pulse")) {
        return theme::fill(p, filled, mix(kLine, kAccent, 0.65 + 0.35 * std::sin(2 * M_PI * t)));
    }
    if (!busy) return theme::fill(p, filled, kAccent);
    // A third of the bar sweeping across.
    const int part = r.width() / 3;
    theme::fill(p, QRect(r.left() - part + int((r.width() + part) * t), r.top(), part, r.height()).intersected(r), kAccent);
}

// A scrollbar along `r` with its handle.
void draw_scroll_bar(QPainter* p, const QRect& r, const QRect& handle, bool across, bool hot) {
    if (g_scrollbar == QLatin1String("thin")) {
        // Its full width under the pointer.
        const int in = hot ? 0 : 5;
        return theme::fill(p, across ? handle.adjusted(0, in, 0, 0) : handle.adjusted(in, 0, 0, 0), hot ? kOutline : kLine);
    }
    if (g_scrollbar == QLatin1String("track")) {
        theme::fill(p, r, kField);
        outline(p, r, kLine);
        return theme::fill(p, handle.adjusted(3, 3, -3, -3), hot ? kSecondary : kOutline);
    }
    if (g_scrollbar == QLatin1String("accent")) return theme::fill(p, handle, hot ? kAccentHot : kAccent);
    if (g_scrollbar == QLatin1String("raised")) {
        theme::fill(p, handle, hot ? kHot : kRaised);
        outline(p, handle, hot ? kAccent : kOutline);
        // Three lines to grip it by.
        const QPoint c = handle.center();
        for (const int by : {-3, 0, 3}) p->fillRect(across ? QRect(c.x() + by, c.y() - 2, 1, 6) : QRect(c.x() - 2, c.y() + by, 6, 1), hot ? kAccent : kMuted);
        return;
    }
    theme::fill(p, handle, hot ? kOutline : kLine);
}

// A switch's or a box's edge is its shape, not decoration: kept with outlines off.
void form_outline(QPainter* p, const QRect& r, const QColor& colour) {
    const bool kept = g_outlines;
    g_outlines = true;
    outline(p, r, colour);
    g_outlines = kept;
}

void draw_switch(QPainter* p, const QRect& r, double on, double hover, bool enabled) {
    const QColor tone = !enabled ? kLine : mix(mix(kMuted, kSecondary, hover), kAccent, on);
    const QRect track = r.adjusted(1, 0, -1, 0);
    const auto travel = [&](int knob, int in) { return track.left() + in + int(std::lround((track.width() - 2 * in - knob) * on)); };
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (g_switch == QLatin1String("pill")) {
        const QRectF edge = QRectF(track).adjusted(0.5, 0.5, -0.5, -0.5);
        p->setPen(tone);
        p->setBrush(mix(QColor(240, 240, 240, 0), QColor(240, 240, 240, 36), on));
        p->drawRoundedRect(edge, edge.height() / 2, edge.height() / 2);
        const int knob = track.height() - 6;
        p->setPen(Qt::NoPen);
        p->setBrush(tone);
        p->drawEllipse(QRect(travel(knob, 3), track.top() + 3, knob, knob));
    } else if (g_switch == QLatin1String("thin")) {
        const int knob = track.height() - 4;
        theme::fill(p, QRect(track.left(), track.center().y() - 1, track.width(), 4), mix(kLine, tone, on / 2));
        theme::fill(p, QRect(travel(knob, 0), track.top() + 2, knob, knob), tone);
    } else if (g_switch == QLatin1String("filled")) {
        const int knob = track.height() - 6;
        theme::fill(p, track, mix(kLine, enabled ? kAccent : kLine, on));
        theme::fill(p, QRect(travel(knob, 3), track.top() + 3, knob, knob), !enabled ? kMuted : mix(mix(kMuted, kSecondary, hover), theme::on_accent(), on));
    } else if (g_switch == QLatin1String("tick")) {
        theme::tick_box(p, QRect(r.left(), r.top() + (r.height() - 18) / 2, 18, 18), on, hover, enabled);
    } else {
        // Two halves, the filled one on the side it is switched to.
        theme::fill(p, track, mix(QColor(240, 240, 240, 0), QColor(240, 240, 240, 36), on));
        form_outline(p, track, tone);
        const int w = track.width() / 2 - 3;
        theme::fill(p, QRect(track.left() + 3 + int((track.width() - 6 - w) * on + 0.5), track.top() + 3, w, track.height() - 6), tone);
    }
    p->restore();
}

// `near`: 1 under the pointer or held, 0 away from it.
void draw_slider(QPainter* p, const QRect& r, const QRect& handle, bool enabled, double near) {
    const QColor tone = !enabled ? kMuted : mix(kAccent, kAccentHot, near);
    const int middle = handle.center().x();
    if (g_slider == QLatin1String("filled")) {
        const QRect bar(r.left(), handle.top() + 1, r.width(), handle.height() - 2);
        theme::fill(p, bar, kField);
        theme::fill(p, QRect(bar.topLeft(), QPoint(handle.right(), bar.bottom())), tone);
        return outline(p, bar, mix(kOutline, kAccent, enabled ? near : 0));
    }
    const QRect groove(r.left(), handle.center().y() - 1, r.width(), 3);
    theme::fill(p, groove, kLine);
    theme::fill(p, QRect(groove.left(), groove.top(), middle - groove.left(), 3), enabled ? kSecondary : kMuted);
    if (g_slider == QLatin1String("line")) {
        const int half = near > 0.5 ? 2 : 1;
        return theme::fill(p, QRect(middle - half, handle.top(), 2 * half + 1, handle.height()), tone);
    }
    if (g_slider == QLatin1String("raised")) {
        theme::fill(p, handle, mix(kRaised, kHot, near));
        outline(p, handle, mix(kOutline, kAccent, enabled ? near : 0));
        for (const int by : {-2, 1}) p->fillRect(QRect(middle + by, handle.top() + 3, 1, handle.height() - 6), tone);
        return;
    }
    // Grows to its whole size under the pointer.
    const double in = handle.width() / 6.0 * (1.0 - near);
    if (g_slider == QLatin1String("round")) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(tone);
        p->drawEllipse(QRectF(handle).adjusted(in, in, -in, -in));
        p->restore();
        return;
    }
    const int inset = int(std::lround(in));
    theme::fill(p, handle.adjusted(inset, inset, -inset, -inset), tone);
}

bool is_category(const QWidget* w) { return w != nullptr && w->property("gridCategory").toBool(); }

// A field inside a spin box or combo box is laid out by its owner.
bool is_inner(const QWidget* w) {
    return w != nullptr && (qobject_cast<const QAbstractSpinBox*>(w->parentWidget()) ||
                            qobject_cast<const QComboBox*>(w->parentWidget()));
}

// Every button, dropdown and field has one face height, with the button shadow's room below
// it, so they line up wherever they sit together. Buttons and dropdowns draw the shadow.
QRect face_of(const QRect& r) { return r.adjusted(0, 0, -kButtonShadow, -kButtonShadow); }
QRect field_of(const QRect& r) { return r.adjusted(0, 0, 0, -kButtonShadow); }

// Quadra's dropdown chevron.
void chevron(QPainter* p, const QRect& r, bool down, const QColor& colour) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(colour, 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    const QPointF c = QRectF(r).center();
    const double s = std::clamp(std::min(r.width(), r.height()) / 4.0, 2.5, 4.5);
    const double d = down ? 1 : -1;
    p->drawPolyline(QPolygonF{c + QPointF(-s, -d * s / 2), c + QPointF(0, d * s / 2), c + QPointF(s, -d * s / 2)});
    p->restore();
}

// A combo box's list, which sits in its popup.
bool in_popup(const QWidget* w) {
    return w != nullptr && w->parentWidget() != nullptr && w->parentWidget()->inherits("QComboBoxPrivateContainer");
}

// The colours a widget keeps in its own palette: lists, a combo box's popup, row subtitles and notes.
// Only the roles set here are its own; the rest still follow the application's palette.
// A box that scrolls (a text box, a list, a table) and has a frame: the frame paints its field,
// in the frame's own shape (PE_Frame), and what scrolls is seen through, or it would square
// the field's rounded corners off from inside. Pages that scroll have no field of their own.
QAbstractScrollArea* field_box(const QWidget* w) {
    auto* area = qobject_cast<QAbstractScrollArea*>(const_cast<QWidget*>(w));
    if (area == nullptr || qobject_cast<QScrollArea*>(area) != nullptr || area->frameShape() == QFrame::NoFrame) return nullptr;
    return area;
}

void tint(QWidget* w) {
    if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
        const bool popup = in_popup(view);
        QPalette p = view->palette();
        p.setColor(QPalette::Base, popup ? kMenu : kView);
        p.setColor(QPalette::Text, popup ? kSecondary : kText);
        view->setPalette(p);
        // What the list is seen through keeps the colours it was first given, unless told too.
        view->viewport()->setPalette(p);
        // A dropdown's list is seen through to its rounded panel, which paints the same colour.
        if (popup) {
            QPalette seen = p;
            seen.setColor(QPalette::Base, Qt::transparent);
            view->viewport()->setPalette(seen);
        }
    }
    if (QAbstractScrollArea* box = field_box(w)) {
        QPalette seen = box->viewport()->palette();
        seen.setColor(QPalette::Base, Qt::transparent);
        seen.setColor(QPalette::Window, Qt::transparent);
        box->viewport()->setPalette(seen);
    } else if (w->objectName() == QLatin1String("gridRowSubtitle") || w->objectName() == QLatin1String("gridNote")) {
        QPalette p = w->palette();
        p.setColor(QPalette::WindowText, kSecondary);
        w->setPalette(p);
    }
}

class GridStyle : public QProxyStyle {
public:
    GridStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}

    QPalette standardPalette() const override { return grid_palette(); }

    // A widget's own face's shadow: left to the surface under it when that has room for the
    // blur, drawn here otherwise. Only for a widget painting its whole self, not an item in a view.
    static void cast(QPainter* painter, const QWidget* widget, const QStyleOption* option, const QRect& face, bool enabled) {
        if (widget != nullptr && option->rect == widget->rect() &&
            cast_shadow(widget, enabled ? face : QRect(), kButtonShadow)) {
            return;
        }
        if (enabled) theme::shadow(painter, face, kButtonShadow);
    }

    // Fusion's reset and discard icons are coloured bitmaps that look like nothing at a
    // button's size; when the desktop's icon theme has no glyph, Stud draws its own.
    QIcon standardIcon(StandardPixmap icon, const QStyleOption* option, const QWidget* widget) const override {
        if (icon != SP_DialogResetButton && icon != SP_DialogDiscardButton) {
            return QProxyStyle::standardIcon(icon, option, widget);
        }
        QIcon drawn;
        for (const int size : {16, 24, 32, 48}) {
            QPixmap pixmap(size, size);
            pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);
            p.setRenderHint(QPainter::Antialiasing);
            const qreal unit = size / 16.0;
            p.setPen(QPen(kText, 1.6 * unit, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if (icon == SP_DialogResetButton) {
                // An arc turning back on itself, with its head at the open end.
                const QRectF ring(3 * unit, 3 * unit, 10 * unit, 10 * unit);
                p.drawArc(ring, 100 * 16, 280 * 16);
                const QPointF tip(ring.center().x() - 0.9 * unit, ring.top());
                p.drawPolyline(QPolygonF{tip + QPointF(2.6 * unit, -2.4 * unit), tip, tip + QPointF(2.6 * unit, 2.4 * unit)});
            } else {
                p.drawLine(QPointF(4 * unit, 4 * unit), QPointF(12 * unit, 12 * unit));
                p.drawLine(QPointF(12 * unit, 4 * unit), QPointF(4 * unit, 12 * unit));
            }
            drawn.addPixmap(pixmap);
        }
        return drawn;
    }

    void polish(QWidget* widget) override {
        QProxyStyle::polish(widget);
        if (qobject_cast<QAbstractButton*>(widget) || qobject_cast<QComboBox*>(widget) ||
            qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QLineEdit*>(widget) ||
            qobject_cast<QTabBar*>(widget) || qobject_cast<QAbstractSlider*>(widget)) {
            widget->setAttribute(Qt::WA_Hover);
        }
        tint(widget);
        // Windows of their own, whose panels can be see-through.
        if (qobject_cast<QMenu*>(widget) || widget->inherits("QComboBoxPrivateContainer") ||
            widget->inherits("QTipLabel")) {
            make_see_through(widget);
        }
        // A dropdown's list shows its rounded, see-through frame through it, not a square of
        // its own base colour.
        if (widget->inherits("QComboBoxPrivateContainer")) {
            for (QAbstractItemView* view : widget->findChildren<QAbstractItemView*>()) {
                view->setAutoFillBackground(false);
                view->viewport()->setAutoFillBackground(false);
            }
        }
        // Scroll areas show the page through them. Done here, not in the style sheet: a style
        // sheet background pins a copy of the whole palette on the widget and everything in
        // it, which then never follows a theme change.
        if (auto* area = qobject_cast<QScrollArea*>(widget)) {
            area->setFrameShape(QFrame::NoFrame);
            area->viewport()->setAutoFillBackground(false);
        } else if (widget->parentWidget() != nullptr &&
                   qobject_cast<QScrollArea*>(widget->parentWidget()->parentWidget()) != nullptr) {
            widget->setAutoFillBackground(false);
        }
    }

    int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override {
        switch (metric) {
            case PM_IndicatorWidth:
                return g_switch == QLatin1String("tick") ? 18 : 40;  // a switch
            case PM_IndicatorHeight:
            case PM_ExclusiveIndicatorWidth:
            case PM_ExclusiveIndicatorHeight:
                return 18;
            case PM_CheckBoxLabelSpacing:
            case PM_RadioButtonLabelSpacing:
                return 10;
            case PM_ButtonShiftHorizontal:
            case PM_ButtonShiftVertical:
                return 0;  // the press is drawn as the face sliding into its shadow
            case PM_DefaultFrameWidth:
            case PM_ComboBoxFrameWidth:
            case PM_SpinBoxFrameWidth:
                return 1;
            case PM_ScrollBarExtent:
                return g_scrollbar == QLatin1String("raised") ? 14 : g_scrollbar == QLatin1String("track") ? 12 : 8;
            case PM_ScrollBarSliderMin:
                return 24;
            case PM_SliderThickness:
            case PM_SliderLength:
            case PM_SliderControlThickness:
                return 12;
            case PM_ToolTipLabelFrameWidth:
                return 6;
            case PM_MenuPanelWidth:
                return 1;
            case PM_MenuHMargin:
            case PM_MenuVMargin:
                return 4;
            case PM_TabBarTabHSpace:
                return 28;
            case PM_TabBarTabVSpace:
                return 14;
            default:
                return QProxyStyle::pixelMetric(metric, option, widget);
        }
    }

    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                  QStyleHintReturn* data) const override {
        if (hint == SH_ComboBox_Popup) return 0;  // a list under the box, like Quadra's popover
        if (hint == SH_ComboBox_ListMouseTracking || hint == SH_Menu_MouseTracking) return 1;
        // A form's label centred on its field, and fields as wide as they need, not the card.
        if (hint == SH_FormLayoutLabelAlignment) return Qt::AlignLeft | Qt::AlignVCenter;
        if (hint == SH_FormLayoutFieldGrowthPolicy) return 0;  // QFormLayout::FieldsStayAtSizeHint
        return QProxyStyle::styleHint(hint, option, widget, data);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& contents,
                           const QWidget* widget) const override {
        QSize size = QProxyStyle::sizeFromContents(type, option, contents, widget);
        switch (type) {
            case CT_PushButton:
                if (is_category(widget)) return {contents.width() + 28 + kCategoryGap, kControlHeight};
                // grid.css button: padding 5px 13px, plus the shadow.
                {
                    // Room for the wider gap the label draws between an icon and its text.
                    const auto* button = qstyleoption_cast<const QStyleOptionButton*>(option);
                    const int gap = button != nullptr && !button->icon.isNull() && !button->text.isEmpty()
                                        ? button->fontMetrics.height() / 2
                                        : 0;
                    return {std::max(contents.width() + gap + 30, 76) + kButtonShadow, kControlHeight + kButtonShadow};
                }
            case CT_ToolButton: {
                // Room for the chevron of a button that opens a menu, beside its text.
                const auto* tool = qstyleoption_cast<const QStyleOptionToolButton*>(option);
                const int menu = tool != nullptr && (tool->features & QStyleOptionToolButton::HasMenu) ? 16 : 0;
                return {std::max(size.width() + 8 + menu, kControlHeight) + kButtonShadow,
                        std::max(size.height() + 4, kControlHeight) + kButtonShadow};
            }
            case CT_ComboBox:
                return {contents.width() + 10 + 30 + kButtonShadow, kControlHeight + kButtonShadow};
            case CT_LineEdit:
                if (is_inner(widget)) return size;
                return {size.width(), kControlHeight + kButtonShadow};
            case CT_SpinBox:
                return {size.width() + 8, kControlHeight + kButtonShadow};
            case CT_ProgressBar:
                return {size.width(), 4};
            case CT_MenuItem: {
                const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
                if (item != nullptr && item->menuItemType == QStyleOptionMenuItem::Separator) return {size.width(), 9};
                return {size.width() + 12, std::max(size.height(), option->fontMetrics.height() + 14)};
            }
            default:
                return size;
        }
    }

    QRect subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const override {
        QRect rect = QProxyStyle::subElementRect(element, option, widget);
        if ((element == SE_PushButtonContents || element == SE_PushButtonFocusRect) && !is_category(widget)) {
            rect.adjust(0, 0, -kButtonShadow, -kButtonShadow);
        }
        if (element == SE_LineEditContents) rect.adjust(6, 0, -6, is_inner(widget) ? 0 : -kButtonShadow);
        return rect;
    }

    QRect subControlRect(ComplexControl control, const QStyleOptionComplex* option, SubControl sub,
                         const QWidget* widget) const override {
        const QRect r = control == CC_ComboBox  ? face_of(option->rect)
                        : control == CC_SpinBox ? field_of(option->rect)
                                                : option->rect;
        if (control == CC_ComboBox) {
            if (sub == SC_ComboBoxArrow) return {r.right() - 27, r.top(), 28, r.height()};
            if (sub == SC_ComboBoxEditField) return r.adjusted(10, 1, -28, -1);
            if (sub == SC_ComboBoxFrame || sub == SC_ComboBoxListBoxPopup) return r;
        }
        if (control == CC_SpinBox) {
            const int half = r.height() / 2;
            if (sub == SC_SpinBoxUp) return {r.right() - 21, r.top() + 1, 21, half - 1};
            if (sub == SC_SpinBoxDown) return {r.right() - 21, r.top() + half, 21, r.height() - half - 1};
            if (sub == SC_SpinBoxEditField) return r.adjusted(8, 1, -23, -1);
            if (sub == SC_SpinBoxFrame) return r;
        }
        const auto* slider = qstyleoption_cast<const QStyleOptionSlider*>(option);
        if (control == CC_ScrollBar && slider != nullptr) {
            const bool across = slider->orientation == Qt::Horizontal;
            const int length = across ? r.width() : r.height();
            const qint64 range = qint64(slider->maximum) - slider->minimum;
            const int handle = range <= 0 ? length
                                          : std::min<int>(length, std::max<qint64>(pixelMetric(PM_ScrollBarSliderMin, option, widget),
                                                                                  qint64(slider->pageStep) * length / (range + slider->pageStep)));
            const int at = sliderPositionFromValue(slider->minimum, slider->maximum, slider->sliderPosition, length - handle,
                                                   slider->upsideDown);
            const auto span = [&](int from, int size) {
                return across ? QRect(r.left() + from, r.top(), size, r.height()) : QRect(r.left(), r.top() + from, r.width(), size);
            };
            switch (sub) {
                // No arrows and no first/last buttons. Empty, not the whole bar: a click is
                // matched against each part in turn, and these come before the handle.
                case SC_ScrollBarAddLine:
                case SC_ScrollBarSubLine:
                case SC_ScrollBarFirst:
                case SC_ScrollBarLast:
                    return {};
                case SC_ScrollBarSlider:
                    return span(at, handle);
                case SC_ScrollBarSubPage:
                    return span(0, at);
                case SC_ScrollBarAddPage:
                    return span(at + handle, length - at - handle);
                default:
                    return r;
            }
        }
        if (control == CC_Slider && slider != nullptr && slider->orientation == Qt::Horizontal && sub == SC_SliderHandle) {
            const int size = pixelMetric(PM_SliderLength, option, widget);
            const int span = r.width() - size;
            int at = sliderPositionFromValue(slider->minimum, slider->maximum, slider->sliderPosition, span, slider->upsideDown);
            // On its way to a value it was not dragged to (the Animator).
            const QVariant shown = widget != nullptr ? widget->property("gridSlide") : QVariant();
            if (shown.isValid() && slider->maximum > slider->minimum) {
                const double part = (shown.toDouble() - slider->minimum) / (double(slider->maximum) - slider->minimum);
                at = int(std::lround(span * std::clamp(slider->upsideDown ? 1.0 - part : part, 0.0, 1.0)));
            }
            return {r.left() + at, r.top() + (r.height() - size) / 2, size, size};
        }
        return QProxyStyle::subControlRect(control, option, sub, widget);
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter,
                            const QWidget* widget) const override {
        const bool enabled = option->state & State_Enabled;
        const double hover = enabled ? hover_of(option, widget) : 0.0;
        if (control == CC_ComboBox) {
            const bool open = option->state & State_On;
            const QRect face = face_of(option->rect);
            cast(painter, widget, option, face, enabled);
            const Shifted moved(painter, widget, hover);
            open ? theme::fill(painter, face, kPressed) : paint_hover(painter, face, kHot, hover, kField);
            outline(painter, face, !enabled ? kLine : open ? kAccent : mix(kOutline, kAccent, hover));
            chevron(painter, subControlRect(control, option, SC_ComboBoxArrow, widget), true,
                    enabled ? mix(kSecondary, kAccent, open ? 1.0 : hover) : kMuted);
            return;
        }
        if (control == CC_SpinBox) {
            const auto* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
            const bool focus = option->state & State_HasFocus;
            const QRect field = field_of(option->rect);
            theme::fill(painter, field, kField);
            for (const SubControl sub : {SC_SpinBoxUp, SC_SpinBoxDown}) {
                const QRect part = subControlRect(control, option, sub, widget);
                const bool hot = (option->activeSubControls & sub) && (option->state & State_MouseOver);
                const bool can = spin == nullptr ||
                                 (spin->stepEnabled & (sub == SC_SpinBoxUp ? QAbstractSpinBox::StepUpEnabled
                                                                           : QAbstractSpinBox::StepDownEnabled));
                if (hot && can && enabled) {
                    // Square inside, rounded only where it meets the box's own corners.
                    QPainterPath shape;
                    shape.addRoundedRect(snapped(painter, field), radius_for(field), radius_for(field));
                    fill_within(painter, part, shape, kHot);
                }
                chevron(painter, part, sub == SC_SpinBoxDown, can && enabled ? (hot ? kAccent : kSecondary) : kLine);
            }
            // Last, so no arrow's highlight covers the box's edge.
            outline(painter, field, !enabled ? kLine : focus ? kAccent : mix(kOutline, kMuted, hover));
            return;
        }
        if (control == CC_ToolButton) {
            // A button that opens a menu: its text, and Quadra's chevron beside it.
            const auto* tool = qstyleoption_cast<const QStyleOptionToolButton*>(option);
            if (tool != nullptr && (tool->features & QStyleOptionToolButton::HasMenu) &&
                !(tool->features & QStyleOptionToolButton::MenuButtonPopup)) {
                QStyleOptionToolButton face = *tool;
                drawPrimitive(PE_PanelButtonTool, &face, painter, widget);
                QStyleOptionToolButton label = *tool;
                const QRect inside = face_of(tool->rect);
                label.rect = inside.adjusted(2, 0, -16, 0);
                label.palette.setColor(QPalette::ButtonText, enabled ? mix(kText, kAccent, hover) : kMuted);
                drawControl(CE_ToolButtonLabel, &label, painter, widget);
                const Shifted moved(painter, widget, hover);
                chevron(painter, QRect(inside.right() - 19, inside.top(), 16, inside.height()), true,
                        enabled ? mix(kSecondary, kAccent, hover) : kMuted);
                return;
            }
            if (tool != nullptr && !(tool->features & QStyleOptionToolButton::MenuButtonPopup)) {
                if (tool->state & (State_MouseOver | State_Sunken | State_On) || !tool->icon.isNull() ||
                    !tool->text.isEmpty()) {
                    drawPrimitive(PE_PanelButtonTool, tool, painter, widget);
                }
                QStyleOptionToolButton label = *tool;
                label.rect = face_of(tool->rect).adjusted(3, 3, -3, -3);
                drawControl(CE_ToolButtonLabel, &label, painter, widget);
                return;
            }
        }
        if (control == CC_ScrollBar) {
            const bool hot = (option->state & State_Sunken) ||
                             ((option->activeSubControls & SC_ScrollBarSlider) && (option->state & State_MouseOver));
            const QRect handle = subControlRect(control, option, SC_ScrollBarSlider, widget);
            // In a rounded box, the box's corners hide the handle's ends.
            const QWidget* box = nullptr;
            for (const QWidget* up = widget != nullptr ? widget->parentWidget() : nullptr; up != nullptr && box == nullptr; up = up->parentWidget()) {
                if (field_box(up) != nullptr || up->inherits("QComboBoxPrivateContainer")) box = up;
                if (up->isWindow()) break;
            }
            painter->save();
            if (box != nullptr && g_radius > 0) {
                const QRect face = box->rect();
                QPainterPath inside;
                const double corner = std::max(0.0, radius_for(face) - 1);
                inside.addRoundedRect(QRectF(face).adjusted(1, 1, -1, -1).translated(-widget->mapTo(box, QPoint())), corner, corner);
                painter->setClipPath(inside, Qt::IntersectClip);
            }
            draw_scroll_bar(painter, option->rect, handle, option->rect.width() > option->rect.height(), hot);
            painter->restore();
            return;
        }
        const auto* slider = qstyleoption_cast<const QStyleOptionSlider*>(option);
        if (control == CC_Slider && slider != nullptr && slider->orientation == Qt::Horizontal) {
            const QRect handle = subControlRect(control, option, SC_SliderHandle, widget);
            draw_slider(painter, option->rect, handle, enabled, option->state & State_Sunken ? 1.0 : hover);
            return;
        }
        QProxyStyle::drawComplexControl(control, option, painter, widget);
    }

    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget) const override {
        const bool enabled = option->state & State_Enabled;
        const double hover = enabled ? hover_of(option, widget) : 0.0;
        const bool label = element == CE_ToolButtonLabel || element == CE_PushButtonLabel || element == CE_ComboBoxLabel;
        const Shifted with_face(painter, widget, label && !is_category(widget) ? hover : 0);
        switch (element) {
            case CE_ToolButtonLabel: {
                // Icon and text beside it, as one group centred both ways: Qt's own starts at the
                // left edge, which drifts once the button is bigger than what it holds.
                const auto* tool = qstyleoption_cast<const QStyleOptionToolButton*>(option);
                if (tool == nullptr || tool->toolButtonStyle != Qt::ToolButtonTextBesideIcon || tool->icon.isNull() ||
                    tool->text.isEmpty() || (tool->features & QStyleOptionToolButton::HasMenu)) {
                    break;
                }
                const QRect r = option->rect;
                const QFontMetrics metrics(tool->font);
                const int gap = metrics.height() / 2;
                const int text_width = metrics.horizontalAdvance(tool->text);
                const QSize icon = tool->iconSize;
                const int left = r.left() + (r.width() - (icon.width() + gap + text_width)) / 2;
                const QPixmap pixmap = tool->icon.pixmap(icon, painter->device()->devicePixelRatioF(),
                                                         enabled ? QIcon::Normal : QIcon::Disabled);
                painter->drawPixmap(QRect(QPoint(left, r.top() + (r.height() - icon.height()) / 2), icon), pixmap);
                painter->save();
                painter->setFont(tool->font);
                painter->setPen(enabled ? mix(kText, kAccent, hover) : kMuted);
                painter->drawText(QRect(left + icon.width() + gap, r.top(), text_width + 1, r.height()),
                                  Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, tool->text);
                painter->restore();
                return;
            }
            case CE_PushButtonLabel: {
                const auto* button = qstyleoption_cast<const QStyleOptionButton*>(option);
                if (button == nullptr) break;
                const bool on = option->state & (State_On | State_Sunken);
                if (is_category(widget)) {
                    painter->save();
                    painter->setPen(!enabled ? kMuted : (option->state & State_On) ? kAccent : mix(kSecondary, kText, hover));
                    QRect text = option->rect.adjusted(14, 0, -10, 0);
                    if (!button->icon.isNull()) {
                        // In the colour of the name beside it.
                        const QSize size = button->iconSize;
                        QPixmap icon = button->icon.pixmap(size, painter->device()->devicePixelRatioF());
                        if (button->icon.name() != QLatin1String(kOwnColours)) {
                            QPainter tint(&icon);
                            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
                            tint.fillRect(QRect(QPoint(), size), painter->pen().color());
                        }
                        painter->drawPixmap(QRect(QPoint(text.left(), text.top() + (text.height() - size.height()) / 2), size), icon);
                        text.setLeft(text.left() + size.width() + kCategoryGap);
                    }
                    painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, button->text);
                    painter->restore();
                    return;
                }
                QColor text = mix(kText, kAccent, on ? 1.0 : hover);
                if (!enabled) text = kMuted;
                if (!button->icon.isNull() && !button->text.isEmpty()) {
                    // Icon and text as one centred group, half a line apart, as on tool buttons.
                    const QRect r = option->rect;
                    const QFontMetrics metrics(button->fontMetrics);
                    const int gap = metrics.height() / 2;
                    const QSize icon = button->iconSize;
                    const int width = icon.width() + gap + metrics.horizontalAdvance(button->text);
                    const int left = r.left() + (r.width() - width) / 2;
                    const QPixmap pixmap = button->icon.pixmap(icon, painter->device()->devicePixelRatioF(),
                                                               enabled ? QIcon::Normal : QIcon::Disabled);
                    painter->drawPixmap(left, r.top() + (r.height() - icon.height()) / 2, pixmap);
                    painter->save();
                    painter->setPen(text);
                    painter->drawText(QRect(left + icon.width() + gap, r.top(), r.right() - left, r.height()),
                                      Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, button->text);
                    painter->restore();
                    return;
                }
                if (!button->icon.isNull() && button->text.isEmpty()) {
                    // An icon alone, centred on the screen pixels the face covers: Qt's own
                    // halves in whole units, half a pixel off a round face of odd width.
                    const qreal ratio = painter->device()->devicePixelRatioF();
                    const QRect d = device_rect(painter, widget != nullptr ? face_of(widget->rect()) : option->rect);
                    // One device pixel more where the face and the icon differ by an odd number,
                    // or it would sit half a pixel off whichever way it is rounded.
                    QSize size = (QSizeF(button->iconSize) * ratio).toSize();
                    if ((d.width() - size.width()) % 2 != 0) size.rwidth() += 1;
                    if ((d.height() - size.height()) % 2 != 0) size.rheight() += 1;
                    QPixmap pixmap = button->icon.pixmap(size, 1.0, enabled ? QIcon::Normal : QIcon::Disabled)
                                         .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                    pixmap.setDevicePixelRatio(ratio);
                    const QPointF at(d.left() + (d.width() - pixmap.width()) / 2, d.top() + (d.height() - pixmap.height()) / 2);
                    painter->drawPixmap(painter->deviceTransform().inverted().map(at), pixmap);
                    return;
                }
                QStyleOptionButton label = *button;
                label.palette.setColor(QPalette::ButtonText, text);
                label.palette.setColor(QPalette::WindowText, text);
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            case CE_TabBarTabShape: {
                const QRect r = option->rect.adjusted(2, 2, -2, -2);
                if (option->state & State_Selected) {
                    theme::fill(painter, r, kSelected);
                    outline(painter, r, kAccent);
                } else {
                    paint_hover(painter, r, kRaised, hover, kClear);
                    outline(painter, r, mix(kLine, kOutline, hover));
                }
                return;
            }
            case CE_TabBarTabLabel: {
                const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(option);
                if (tab == nullptr) break;
                QStyleOptionTab label = *tab;
                const QColor text = option->state & State_Selected ? kAccent : mix(kSecondary, kText, hover);
                label.palette.setColor(QPalette::WindowText, text);
                label.palette.setColor(QPalette::ButtonText, text);
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            case CE_MenuItem: {
                const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
                if (item == nullptr) break;
                const QRect r = option->rect;
                if (item->menuItemType == QStyleOptionMenuItem::Separator) {
                    return theme::fill(painter, QRect(r.left(), r.center().y(), r.width(), 1), kLine);
                }
                const bool selected = enabled && (option->state & State_Selected);
                if (selected) {
                    theme::fill(painter, r, kRaised);
                    outline(painter, r, kOutline);
                }
                QStyleOptionMenuItem label = *item;
                label.state &= ~State_Selected;
                label.rect = r.adjusted(6, 0, 0, 0);
                const QColor text = !enabled ? kDisabled : selected ? kText : kSecondary;
                for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
                    label.palette.setColor(role, text);
                }
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            case CE_ItemViewItem: {
                const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
                if (item == nullptr) break;
                QStyleOptionViewItem label = *item;
                label.palette.setColor(QPalette::HighlightedText, kAccent);
                if (option->state & State_MouseOver) label.palette.setColor(QPalette::Text, kText);
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            case CE_HeaderSection:
                theme::fill(painter, option->rect, kView);
                return theme::line(painter, option->rect.left(), option->rect.bottom(), option->rect.width(), kOutline);
            case CE_HeaderLabel: {
                const auto* header = qstyleoption_cast<const QStyleOptionHeader*>(option);
                if (header == nullptr) break;
                QStyleOptionHeader label = *header;
                label.rect = option->rect.adjusted(8, 0, -8, 0);
                label.palette.setColor(QPalette::ButtonText, kMuted);
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            case CE_ProgressBarLabel:
                return;
            case CE_ProgressBarGroove:
                return theme::fill(painter, option->rect, kLine);
            case CE_ProgressBarContents: {
                const auto* bar = qstyleoption_cast<const QStyleOptionProgressBar*>(option);
                if (bar == nullptr) break;
                const bool busy = bar->maximum <= bar->minimum;
                const double done = busy ? 1.0 : double(bar->progress - bar->minimum) / (bar->maximum - bar->minimum);
                draw_progress(painter, option->rect, done, busy);
                // Drawn again for as long as it is on screen: a hidden one is not painted.
                if (widget != nullptr && (busy || g_progress == QLatin1String("stripes") || g_progress == QLatin1String("pulse"))) {
                    paint_again(const_cast<QWidget*>(widget));
                }
                return;
            }
            case CE_ComboBoxLabel: {
                const auto* combo = qstyleoption_cast<const QStyleOptionComboBox*>(option);
                if (combo == nullptr) break;
                QStyleOptionComboBox label = *combo;
                const QRect room = subControlRect(CC_ComboBox, combo, SC_ComboBoxEditField, widget);
                label.currentText = combo->fontMetrics.elidedText(combo->currentText, Qt::ElideMiddle, room.width() - 2);
                label.palette.setColor(QPalette::ButtonText, enabled ? kText : kMuted);
                label.palette.setColor(QPalette::Text, enabled ? kText : kMuted);
                return QProxyStyle::drawControl(element, &label, painter, widget);
            }
            default:
                break;
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget) const override {
        const bool enabled = option->state & State_Enabled;
        const double hover = enabled ? hover_of(option, widget) : 0.0;
        const bool down = option->state & (State_Sunken | State_On);
        const QRect r = option->rect;
        switch (element) {
            case PE_PanelButtonCommand:
            case PE_PanelButtonBevel: {
                if (is_category(widget)) {
                    // A category: outlined; the open one filled and outlined in the accent.
                    const bool on = option->state & State_On;
                    on ? theme::fill(painter, r, kPressed) : paint_hover(painter, r, kHot, hover, kCard);
                    outline(painter, r, on ? kAccent : mix(kOutline, kAccent, hover * 0.6));
                    if (on) {
                        // A thick left border: the button's own left edge, in its own shape, a little
                        // thicker as the corners round.
                        QPainterPath shape;
                        shape.addRoundedRect(snapped(painter, r), radius_for(r), radius_for(r));
                        const int thick = 3 + int(std::lround(radius_for(r) / 4.0));
                        fill_within(painter, QRect(r.left(), r.top(), thick, r.height()), shape, kAccent);
                    }
                    return;
                }
                // A face with its hard shadow down and to the right. Pressed, it darkens in place.
                const QRect face = r.adjusted(0, 0, -kButtonShadow, -kButtonShadow);
                cast(painter, widget, option, face, enabled);
                const Shifted moved(painter, widget, hover);
                QColor border = mix(kOutline, kAccent, down ? 1.0 : hover);
                if (!enabled) border = kLine;
                if (enabled && !down) {
                    paint_hover(painter, face, kHot, hover, kRaised);
                } else {
                    theme::fill(painter, face, enabled ? kPressed : kClear);
                }
                outline(painter, face, border);
                return;
            }
            case PE_PanelButtonTool: {
                const bool on = option->state & State_On;
                const QRect face = face_of(r);
                cast(painter, widget, option, face, enabled);
                const Shifted moved(painter, widget, hover);
                if (on || down) {
                    theme::fill(painter, face, kPressed);
                } else {
                    paint_hover(painter, face, kHot, hover, kRaised);
                }
                outline(painter, face, !enabled ? kLine : on ? kAccent : mix(kOutline, kAccent, hover));
                return;
            }
            case PE_FrameButtonTool:
                return;
            case PE_IndicatorButtonDropDown:
                return;
            case PE_PanelLineEdit: {
                if (widget != nullptr && qobject_cast<const QAbstractSpinBox*>(widget->parentWidget())) return;
                const bool focus = option->state & State_HasFocus;
                const QRect field = qobject_cast<const QLineEdit*>(widget) && !is_inner(widget) ? field_of(r) : r;
                theme::fill(painter, field, kField);
                const auto* frame = qstyleoption_cast<const QStyleOptionFrame*>(option);
                if (frame == nullptr || frame->lineWidth > 0) {
                    outline(painter, field, !enabled ? kLine : focus ? kAccent : mix(kOutline, kMuted, hover));
                }
                return;
            }
            case PE_FrameLineEdit:
                return outline(painter, r, option->state & State_HasFocus ? kAccent : mix(kOutline, kMuted, hover));
            case PE_IndicatorCheckBox: {
                // grid.css switch: a square track, a square slider that slides to the end it is set to.
                const double on = on_of(option, widget);
                draw_switch(painter, r, on, hover, enabled);
                return;
            }
            case PE_IndicatorRadioButton: {
                const bool on = option->state & State_On;
                form_outline(painter, r, !enabled ? kLine : on ? kAccent : mix(kMuted, kSecondary, hover));
                if (on) theme::fill(painter, r.adjusted(4, 4, -4, -4), kAccent);
                return;
            }
            case PE_IndicatorArrowDown:
            case PE_IndicatorArrowUp:
                return chevron(painter, r, element == PE_IndicatorArrowDown, enabled ? kSecondary : kMuted);
            case PE_PanelTipLabel:
            case PE_PanelMenu:
                // A dropdown's list fills in its frame, below, once.
                if (widget != nullptr && widget->inherits("QComboBoxPrivateContainer")) return;
                theme::fill_popup(painter, r);
                return outline(painter, r, kOutline);
            case PE_FrameMenu:
                return outline(painter, r, kOutline);
            case PE_Frame:
                // A dropdown's list: a window of its own, as see-through and rounded as Stud's windows' backgrounds.
                if (widget != nullptr && widget->inherits("QComboBoxPrivateContainer")) {
                    theme::fill_popup(painter, r);
                    return outline(painter, r, kOutline);
                }
                if (const QAbstractScrollArea* box = field_box(widget)) theme::fill(painter, r, box->palette().color(QPalette::Base));
                return outline(painter, r,
                               qobject_cast<const QAbstractItemView*>(widget) == nullptr && (option->state & State_HasFocus)
                                   ? kAccent
                                   : kOutline,
                               widget == nullptr || !widget->isWindow());
            case PE_PanelItemViewRow:
                return;
            case PE_PanelItemViewItem: {
                const bool selected = option->state & State_Selected;
                const bool hot = option->state & State_MouseOver;
                if (!selected && !hot) return;
                theme::fill(painter, r, kRaised);
                // A tree outlines its whole selected row itself.
                if (qobject_cast<const QTreeView*>(widget) != nullptr) return;
                if (selected) return outline(painter, r, kAccent);
                if (in_popup(widget)) outline(painter, r, kOutline);
                return;
            }
            case PE_FrameFocusRect:
            case PE_FrameTabBarBase:
            case PE_FrameTabWidget:
                return;
            default:
                return QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }

};

// Fades a property of a widget to `to`, replacing a fade already running on it.
void fade(QWidget* widget, const char* property, double to, int ms) {
    const QString name = QString::fromLatin1(property);
    delete widget->findChild<QTimer*>(name, Qt::FindDirectChildrenOnly);
    if (ms <= 0) {
        widget->setProperty(property, to);
        return widget->update();
    }
    const QVariant now = widget->property(property);
    const double from = now.isValid() ? now.toDouble() : 1.0 - to;
    if (from == to) return;
    // As often as the display shows a frame; Qt's own animations keep to 60 a second.
    auto* frames = new QTimer(widget);
    frames->setObjectName(name);
    frames->setTimerType(Qt::PreciseTimer);
    frames->setInterval(std::max(1, int(1000 / widget->screen()->refreshRate())));
    QElapsedTimer clock;
    clock.start();
    QObject::connect(frames, &QTimer::timeout, widget, [=] {
        const double t = std::min(1.0, double(clock.elapsed()) / ms);
        widget->setProperty(property, t < 1 ? from + (to - from) * QEasingCurve(QEasingCurve::OutCubic).valueForProgress(t) : to);
        widget->update();
        if (t < 1) return;
        frames->stop();
        frames->setObjectName(QString());
        frames->deleteLater();
    });
    frames->start();
}

// Hover fades for every button, dropdown and field, and the slide of every switch.
}  // namespace

void restore_after_desktop_change();

namespace {

QTimer* g_rainbow = nullptr;

// With a style sheet set, Qt leaves widgets inside a window on the palette they had, so
// each one is told itself.
void tell_palette(QWidget* widget) {
    QEvent changed(QEvent::ApplicationPaletteChange);
    QApplication::sendEvent(widget, &changed);
    tint(widget);
}

class Animator : public QObject {
protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        const QEvent::Type type = event->type();
        if (object == qApp && (type == QEvent::ApplicationPaletteChange || type == QEvent::ApplicationFontChange)) {
            restore_after_desktop_change();
            return false;
        }
        if (type == QEvent::Move || type == QEvent::Resize || type == QEvent::Show || type == QEvent::Hide) {
            // A shadow reaches past its widget, so its surface repaints with it.
            auto* widget = qobject_cast<QWidget*>(object);
            // The steps of a rainbow pass by what isn't on screen.
            if (type == QEvent::Show && widget != nullptr && g_rainbow != nullptr && g_rainbow->isActive()) tell_palette(widget);
            // Hidden under the pointer, it would come back still lit.
            if (type == QEvent::Hide && widget != nullptr && widget->property("gridHover").toDouble() > 0) fade(widget, "gridHover", 0, 0);
            if (widget != nullptr && !widget->isWindow() && shadow_reach() > 0 && widget->property(kCastFace).isValid()) {
                if (QWidget* surface = surface_of(widget)) surface->update();
            }
            return false;
        }
        if (type == QEvent::HoverMove || type == QEvent::HoverLeave) {
            if (auto* bar = qobject_cast<QTabBar*>(object)) hover_tab(bar, type == QEvent::HoverLeave ? -1 : bar->tabAt(static_cast<QHoverEvent*>(event)->position().toPoint()));
            return false;
        }
        if (type != QEvent::Enter && type != QEvent::Leave && type != QEvent::Polish) return false;
        auto* widget = qobject_cast<QWidget*>(object);
        if (widget == nullptr) return false;
        if (!qobject_cast<QAbstractButton*>(widget) && !qobject_cast<QComboBox*>(widget) &&
            !qobject_cast<QAbstractSpinBox*>(widget) && !qobject_cast<QLineEdit*>(widget) && !qobject_cast<QSlider*>(widget)) {
            return false;
        }
        if (type == QEvent::Polish) {
            auto* slider = qobject_cast<QSlider*>(widget);
            if (slider != nullptr && !slider->property("gridSlide").isValid()) {
                slider->setProperty("gridSlide", double(slider->sliderPosition()));
                // A dragged handle stays under the pointer; a key, the wheel or a click glides.
                QObject::connect(slider, &QSlider::sliderMoved, slider, [slider](int at) { fade(slider, "gridSlide", at, 0); });
                QObject::connect(slider, &QSlider::valueChanged, slider, [slider](int value) {
                    fade(slider, "gridSlide", value, slider->isVisible() && !slider->isSliderDown() ? kHoverMs : 0);
                });
                QObject::connect(slider, &QSlider::rangeChanged, slider, [slider] { fade(slider, "gridSlide", slider->sliderPosition(), 0); });
            }
            auto* button = qobject_cast<QAbstractButton*>(widget);
            if (button != nullptr && button->isCheckable() && !button->property("gridOn").isValid()) {
                button->setProperty("gridOn", button->isChecked() ? 1.0 : 0.0);
                QObject::connect(button, &QAbstractButton::toggled, button, [button](bool on) {
                    if (button->isVisible()) {
                        fade(button, "gridOn", on ? 1.0 : 0.0, kSwitchMs);
                    } else {
                        button->setProperty("gridOn", on ? 1.0 : 0.0);
                    }
                });
            }
            return false;
        }
        fade(widget, "gridHover", type == QEvent::Enter ? 1.0 : 0.0, hover_ms());
        return false;
    }

private:
    static int hover_ms() { return !g_fade ? 0 : g_sweep || g_sink || (g_trace && !g_still) ? kMoveMs : kHoverMs; }
    // Tabs counted from 1, as an unset property reads 0.
    static void hover_tab(QTabBar* bar, int tab) {
        const int before = bar->property("gridTab").toInt();
        if (before == tab + 1) return;
        bar->setProperty("gridTabFrom", bar->property("gridHover").toDouble());
        bar->setProperty("gridTabBefore", before);
        bar->setProperty("gridTab", tab + 1);
        bar->setProperty("gridHover", 0.0);
        fade(bar, "gridHover", 1.0, hover_ms());
    }
};

}

namespace {

// The grid's own colours, dark. Every look is made from these.
struct Base {
    QColor* colour;
    QColor dark;
    enum Role { Tone, Accent, Shadow, Fixed } role;
};

const std::vector<Base>& bases() {
    static const std::vector<Base> all = [] {
        std::vector<Base> list;
        for (QColor* tone : {&kWindow, &kView, &kCard, &kRaised, &kBar, &kMenu, &kLine, &kOutline, &kText, &kSecondary,
                             &kMuted, &kPanel, &kField, &kPressed, &kHot, &kClear, &kDisabled, &kGridLine}) {
            list.push_back({tone, *tone, Base::Tone});
        }
        for (QColor* accent : {&kAccent, &kOnAccent, &kSelected, &kAccentHot}) {
            list.push_back({accent, *accent, Base::Accent});
        }
        list.push_back({&kShadow, kShadow, Base::Shadow});
        list.push_back({&kWindowShadow, kWindowShadow, Base::Fixed});
        return list;
    }();
    return all;
}

QColor inverted(const QColor& c) {
    return QColor::fromHslF(c.hslHueF(), c.hslSaturationF(), 1.0 - c.lightnessF(), c.alphaF());
}

// `base` in the hue of `towards`, its saturation scaled by how saturated `towards` is next to
// `reference`, the grid colour `towards` takes the place of. Lightness and alpha stay.
QColor repainted(const QColor& base, const QColor& towards, const QColor& reference) {
    const double ref = reference.hslSaturationF();
    const double scale = ref > 0 ? towards.hslSaturationF() / ref : 0;
    return QColor::fromHslF(std::max(0.0f, towards.hslHueF()), std::min(1.0, base.hslSaturationF() * scale),
                            base.lightnessF(), base.alphaF());
}

}

namespace {

// The rainbow moves in steps too small to see.
constexpr int kRainbowStepMs = 100;

Look g_look;

// The elements the user coloured. Hovered and pressed keep their distance from what they are the
// hovered and pressed form of, unless they were coloured themselves.
void recolour() {
    g_gradients.clear();
    const auto moved = [](const QColor& c, const QColor& from, const QColor& to) {
        const double light = std::clamp(to.lightnessF() + c.lightnessF() - from.lightnessF(), 0.0f, 1.0f);
        return QColor::fromHslF(std::max(0.0f, to.hslHueF()), to.hslSaturationF(), light, c.alphaF());
    };
    const QColor raised = kRaised, accent = kAccent;
    std::map<QString, QColor*> colours;
    for (const Element& element : elements()) colours[element.key] = const_cast<QColor*>(element.colour);
    std::set<const QColor*> chosen;
    for (const auto& [key, text] : g_look.colours) {
        const auto it = colours.find(QString::fromStdString(key));
        const Paint paint = parse_paint(QString::fromStdString(text));
        if (it == colours.end() || paint.stops.isEmpty()) continue;
        *it->second = paint.stops.first();
        chosen.insert(it->second);
    }
    if (!chosen.contains(&kMenu)) kMenu = kBar;
    if (chosen.contains(&kRaised)) {
        for (QColor* follower : {&kHot, &kPressed}) {
            if (!chosen.contains(follower)) *follower = moved(*follower, raised, kRaised);
        }
        kClear = kRaised;
        kClear.setAlpha(0);
    }
    if (chosen.contains(&kAccent)) {
        if (!chosen.contains(&kAccentHot)) kAccentHot = moved(kAccentHot, accent, kAccent);
        if (!chosen.contains(&kSelected)) kSelected = QColor(kAccent.red(), kAccent.green(), kAccent.blue(), kSelected.alpha());
    }
    // Last, as a gradient's own colours are made from the ones above.
    for (const Element& element : elements()) {
        const std::string key = element.key.toStdString();
        if (!element.surface || !is_gradient(key, g_look.colours, g_look.gradients)) continue;
        const auto it = g_look.colours.find(key);
        Paint paint = it != g_look.colours.end() ? parse_paint(QString::fromStdString(it->second)) : Paint{};
        if (paint.stops.size() < 2) paint = {{*element.colour, gradient_end(*element.colour)}, g_look.gradient_direction};
        g_gradients[element.colour] = paint;
    }
}

// As the desktop has it, before the first of Stud's is set over it.
const QPalette& desktop_palette() {
    static const QPalette palette = QGuiApplication::palette();
    return palette;
}

// The colours for g_look, with a rainbow at `hue` (0 to 1).
void compute(double hue) {
    static const QColor system_accent = desktop_palette().color(QPalette::Accent);
    const std::vector<Base>& grid = bases();
    const auto dark_of = [&grid](const QColor* colour) {
        for (const Base& base : grid) {
            if (base.colour == colour) return base.dark;
        }
        return QColor();
    };
    const QColor window = dark_of(&kWindow), grid_accent = dark_of(&kAccent);
    const double accent_light = g_look.light ? 1.0 - grid_accent.lightnessF() : grid_accent.lightnessF();
    const auto source = [&](Source from, const QColor& chosen, const QColor& rainbow) {
        if (from == Source::System) return system_accent;
        if (from == Source::Rainbow) return rainbow;
        return chosen;
    };
    const QColor tone = source(g_look.tone_source, g_look.tone, QColor::fromHslF(hue, window.hslSaturationF(), 0.5));
    const QColor accent = source(g_look.accent_source, g_look.accent,
                                 QColor::fromHslF(hue, grid_accent.hslSaturationF(), accent_light));
    for (const Base& base : grid) {
        QColor c = base.role == Base::Shadow && g_look.light ? QColor(0, 0, 0, 64)
                   : g_look.light && base.role != Base::Fixed ? inverted(base.dark)
                                                            : base.dark;
        // Mirrored, the surfaces sit too close to a light page and lose their colour: in light
        // mode they stand further from the page, and more saturated.
        const bool text = base.colour == &kText || base.colour == &kSecondary || base.colour == &kMuted ||
                          base.colour == &kDisabled || base.colour == &kGridLine;
        if (g_look.light && base.role == Base::Tone && !text) {
            constexpr double kLightDepth = 2.0, kLightSaturation = 1.6;
            const double page = 1.0 - window.lightnessF();
            const double light = std::clamp(page - (base.dark.lightnessF() - window.lightnessF()) * kLightDepth, 0.0, 1.0);
            c = QColor::fromHslF(std::max(0.0f, c.hslHueF()), std::min(1.0, c.hslSaturationF() * kLightSaturation), light, c.alphaF());
        }
        if (base.role == Base::Tone && tone.isValid()) c = repainted(c, tone, window);
        // A chosen tone is the page's own colour, lightness included: every surface moves by
        // as much as the page does, keeping its distance from it. Text stays where it is.
        if (base.role == Base::Tone && g_look.tone_source == Source::Chosen && tone.isValid() && !text) {
            const double page = g_look.light ? 1.0 - window.lightnessF() : window.lightnessF();
            const double light = std::clamp(c.lightnessF() + tone.lightnessF() - page, 0.0, 1.0);
            c = QColor::fromHslF(std::max(0.0f, c.hslHueF()), c.hslSaturationF(), light, c.alphaF());
        }
        if (base.role == Base::Accent && accent.isValid()) c = repainted(c, accent, grid_accent);
        *base.colour = c;
    }
    // A chosen accent is used as it is; the colours made from the grid's accent follow it.
    if (accent.isValid()) kAccent = QColor(accent.red(), accent.green(), accent.blue());
    recolour();
    g_background = g_look.background;
    g_studs = g_look.studs;
    g_stretch = g_look.stretch;
    g_grid = g_look.grid;
    g_radius = g_look.radius;
    g_transparency = g_look.transparency;
    g_blur = g_look.blur;
    g_window_radius = g_look.window_radius;
    g_overlay = g_look.overlay;
    g_shadow_blur = g_look.shadow_blur;
    g_window_shadow = g_look.window_shadow;
    g_shadow_opacity = g_look.shadow_opacity;
    g_outlines = g_look.outlines;
    for (QColor* surface : {&kView, &kCard, &kRaised, &kBar, &kPanel, &kField, &kPressed, &kHot}) {
        const auto chosen = g_gradients.find(surface);
        if (chosen != g_gradients.end()) {
            for (QColor& stop : chosen->second.stops) stop.setAlphaF(stop.alphaF() * float(g_look.element_opacity) / 100.0f);
        }
        const float own = g_look.colours.empty() ? 1.0f : surface->alphaF();
        surface->setAlphaF(own * float(g_look.element_opacity) / 100.0f);
    }
    static std::pair<QString, int> texture;
    if (const std::pair now{g_look.button_texture, g_pictures}; std::exchange(texture, now) != now) {
        g_button_picture = g_look.button_texture.isEmpty() ? QImage() : QImage(g_look.button_texture);
    }
}

// Set while repaint() gives the application its palette, which a rainbow does at every step.
bool g_repainting = false;

// Puts the current colours on screen: a palette change and a repaint, cheap enough for every
// step of a rainbow, which leaves out the widgets not on screen.
void repaint(bool step = false) {
    const QPalette palette = grid_palette();
    {
        // Qt says the palette changed at once: Stud's own change, not the desktop's.
        g_repainting = true;
        const auto done = qScopeGuard([] { g_repainting = false; });
        QApplication::setPalette(palette);
    }
    QToolTip::setPalette(palette);
    for (QWidget* widget : QApplication::allWidgets()) {
        if (step && !widget->isVisible()) continue;
        tell_palette(widget);
        if (widget->isWindow() && widget->isVisible()) widget->update();
    }
}

double rainbow_hue() {
    const qint64 ms = QDateTime::currentMSecsSinceEpoch();
    return double(ms % (kRainbowSeconds * 1000)) / (kRainbowSeconds * 1000);
}

}

// Stud's colours, for what it draws itself, taken from the desktop's palette, which legacy()
// leaves in place.
void legacy_colours() {
    bases();  // Stud's own, while they still are: shades_of() works from them
    const QPalette system = QApplication::palette();
    kWindow = kBar = kMenu = kPanel = system.color(QPalette::Window);
    kView = kCard = system.color(QPalette::Base);
    kRaised = system.color(QPalette::Button);
    kLine = kOutline = system.color(QPalette::Mid);
    kText = system.color(QPalette::WindowText);
    kSecondary = kMuted = system.color(QPalette::PlaceholderText);
    kAccent = system.color(QPalette::Highlight);
    kOnAccent = system.color(QPalette::HighlightedText);
    g_shadow_opacity = 0;
}

// The chosen fonts, or Stud's own; set again only when changed, since a new application
// font lays every window out again.
void apply_font(const Look& look, bool again = false) {
    g_mono_family = look.mono_font.isEmpty() ? g_bundled_mono : look.mono_font;
    const QString body = look.font.isEmpty() ? g_body_family : look.font;
    if (!body.isEmpty() && (again || QApplication::font().family() != body)) {
        QFont font = QApplication::font();
        font.setFamily(body);
        font.setPointSizeF(10);  // grid.css: 13.5 px, which is 10 pt at 96 dpi
        QApplication::setFont(font);
        // With a style sheet, a widget it has already polished keeps the family it had then;
        // only polishing them again gives them the new one. Not by setting the sheet again: Qt then
        // goes through every widget it remembers, and crashes on one that is gone.
        QList<QPointer<QWidget>> widgets;
        for (QWidget* widget : QApplication::allWidgets()) widgets.append(widget);
        for (const QPointer<QWidget>& widget : widgets) {
            if (widget == nullptr || !widget->testAttribute(Qt::WA_WState_Polished)) continue;
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
            QEvent changed(QEvent::StyleChange);
            QCoreApplication::sendEvent(widget, &changed);
        }
    }
}

bool g_style_replaced = false;

// Qt deletes the application style when another replaces it, which is how the desktop's
// own style taking over shows up.
void install_grid_style() {
    g_style_replaced = false;
    auto* style = new GridStyle();
    QObject::connect(style, &QObject::destroyed, [] {
        if (QCoreApplication::closingDown()) return;
        g_style_replaced = true;
        restore_after_desktop_change();
    });
    QApplication::setStyle(style);
    qApp->setStyleSheet(QString::fromLatin1(kStyleSheet));
}

// The desktop's platform theme puts its own palette, font and widget style back on the whole
// application when the user changes theme; Stud's are set again over them, once per burst.
void restore_after_desktop_change() {
    // What this sets sends the same change events again, at once; those are its own.
    static bool pending = false, restoring = false;
    if (pending || restoring || g_repainting) return;
    pending = true;
    QTimer::singleShot(0, qApp, [] {
        pending = false;
        restoring = true;
        const auto done = qScopeGuard([] { restoring = false; });
        if (g_style_replaced) install_grid_style();
        // A theme change keeps an application font that was set, but refills Qt's per-class
        // fonts (buttons, menus) from the desktop's; setting it again clears those.
        apply_font(g_look, true);
        if (g_legacy) return legacy_colours();
        const QPalette now = QApplication::palette(), ours = grid_palette();
        for (int group = 0; group < QPalette::NColorGroups; ++group) {
            for (int role = 0; role < QPalette::NColorRoles; ++role) {
                const auto g = QPalette::ColorGroup(group);
                const auto r = QPalette::ColorRole(role);
                if (now.color(g, r) != ours.color(g, r)) return repaint();
            }
        }
    });
}

namespace {

// The parallax layers' pictures by file, and as high as each window they are in.
std::map<QString, QImage> g_layers;
std::map<std::tuple<const QPaintDevice*, QString, int>, QPixmap> g_fitted_layers;

// Lets go of the pictures that are no longer a layer.
void forget_layers() {
    const auto gone = [](const QString& file) {
        return std::ranges::none_of(g_look.parallax, [&file](const auto& layer) { return QString::fromStdString(layer.picture) == file; });
    };
    std::erase_if(g_layers, [&gone](const auto& entry) { return gone(entry.first); });
    std::erase_if(g_fitted_layers, [&gone](const auto& entry) { return gone(std::get<QString>(entry.first)); });
}

}

void paint_again(QWidget* widget) {
    static constexpr char kAsked[] = "studPaintAgain";
    if (widget->property(kAsked).toBool()) return;
    widget->setProperty(kAsked, true);
    QTimer::singleShot(16, widget, [widget] {
        widget->setProperty(kAsked, false);
        widget->update();
    });
}

void apply(Look look) {
    // Nothing past half the screen shows, and a shadow's picture grows with the square of it.
    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const int most = std::min(screen->size().width(), screen->size().height()) / 2;
        for (int* reach : {&look.radius, &look.window_radius, &look.shadow_blur, &look.window_shadow}) *reach = std::min(*reach, most);
    }
    g_look = look;
    // A theme's new version, or a picture saved again, has the same name.
    QStringList files = {look.background, look.button_texture, look.overlay_texture, look.icons};
    for (const auto& layer : look.parallax) files.append(QString::fromStdString(layer.picture));
    for (QString& file : files) {
        if (!file.isEmpty()) file += QLatin1Char(' ') + QString::number(QFileInfo(file).lastModified().toMSecsSinceEpoch());
    }
    static QStringList seen;
    if (std::exchange(seen, files) != files) {
        ++g_pictures;
        g_layers.clear();
        g_fitted_layers.clear();
        set_icon_pack(QString());
    }
    forget_layers();
    std::vector<int> speeds;
    for (const auto& layer : look.parallax) speeds.push_back(layer.speed);
    backdrop::set(g_legacy ? backdrop::Effects{}
                           : backdrop::Effects{look.snow, look.grid && look.background.isEmpty() ? look.motion : QString(),
                                               look.studs, kGridCell, look.cubemap && !look.background.isEmpty(), speeds, look.border,
                                               look.window_radius});
    backdrop::set_scroll_speed(look.parallax_speed);
    g_sink = look.hover == QLatin1String("sink");
    g_sweep = look.hover == QLatin1String("sweep");
    g_trace = look.hover.startsWith(QLatin1String("outline"));
    g_still = look.hover == QLatin1String("outline-still");
    g_fade = look.hover != QLatin1String("none");
    g_progress = look.progress;
    if (std::exchange(g_scrollbar, look.scrollbar) != look.scrollbar) {
        // Scroll areas make room for the bars' new width.
        QTimer::singleShot(0, qApp, [] {
            QWidgetList widgets = QApplication::allWidgets();
            // The bars first: each area asks its own for the width.
            std::ranges::partition(widgets, [](QWidget* widget) { return qobject_cast<QScrollBar*>(widget) != nullptr; });
            for (QWidget* widget : widgets) {
                if (!qobject_cast<QScrollBar*>(widget) && !qobject_cast<QAbstractScrollArea*>(widget)) continue;
                QEvent changed(QEvent::StyleChange);
                QCoreApplication::sendEvent(widget, &changed);
            }
        });
    }
    g_slider = look.slider;
    if (std::exchange(g_switch, look.toggle) != look.toggle) {
        // A tick takes less room than a switch.
        for (QWidget* widget : QApplication::allWidgets()) {
            if (!qobject_cast<QCheckBox*>(widget)) continue;
            QEvent changed(QEvent::StyleChange);
            QCoreApplication::sendEvent(widget, &changed);
        }
    }
    set_icon_pack(g_legacy ? QString() : look.icons);
    if (g_legacy) return legacy_colours();
    const bool rainbow = look.tone_source == Source::Rainbow || look.accent_source == Source::Rainbow;
    if (rainbow && g_rainbow == nullptr) {
        g_rainbow = new QTimer(qApp);
        g_rainbow->setInterval(kRainbowStepMs);
        QObject::connect(g_rainbow, &QTimer::timeout, qApp, [] {
            // Nothing to recolour while no Stud window is on screen.
            for (const QWidget* window : QApplication::topLevelWidgets()) {
                if (window->isVisible() && !window->isMinimized()) {
                    compute(rainbow_hue());
                    return repaint(/*step=*/true);
                }
            }
        });
    }
    if (g_rainbow != nullptr) {
        if (rainbow) g_rainbow->start();
        else g_rainbow->stop();
    }

    // Once: the fonts, the style and the style sheet don't depend on the look, and setting them
    // again restyles every widget, which made each step of a Settings number box lag.
    static bool styled = false;
    if (!styled) {
        styled = true;
        const auto load = [](const char* file) {
            const QStringList families = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(file));
            return families.isEmpty() ? QString() : families.first();
        };
        g_body_family = load(":/fonts/Inter.ttf");
        g_bundled_mono = load(":/fonts/mononoki-Regular.otf");
        install_grid_style();
    }
    apply_font(look);
    compute(rainbow_hue());
    repaint();
    static Animator* animator = nullptr;
    if (animator == nullptr) {
        animator = new Animator();
        qApp->installEventFilter(animator);
    }
}

const Look& current() { return g_look; }

Shades legacy_shades() {
    const QPalette& own = desktop_palette();
    return {own.color(QPalette::Window), own.color(QPalette::Mid), own.color(QPalette::Window), own.color(QPalette::Base),
            own.color(QPalette::Button), own.color(QPalette::WindowText), own.color(QPalette::Highlight), own.color(QPalette::Mid)};
}

Shades shades_of(Look look) {
    look.button_texture = g_look.button_texture;  // not among them, and slow to read
    const Look worn = std::exchange(g_look, look);
    compute(rainbow_hue());
    const auto solid = [](QColor colour) {
        colour.setAlpha(255);
        return colour;
    };
    const Shades shades{solid(kWindow), kGridLine, solid(kBar), solid(kPanel), solid(kRaised), kText, kAccent, kOutline};
    g_look = worn;
    compute(rainbow_hue());
    if (g_legacy) legacy_colours();
    return shades;
}

Look look_of(const stud::config::StudSettings& settings) {
    Look look;
    look.light = settings.theme_mode == "light";
    look.tone = QColor(QString::fromStdString(settings.theme_tone));
    look.accent = QColor(QString::fromStdString(settings.theme_accent));
    const auto source = [](const std::string& from) {
        return from == "system" ? Source::System : from == "rainbow" ? Source::Rainbow : Source::Chosen;
    };
    look.tone_source = source(settings.theme_tone_source);
    look.accent_source = source(settings.theme_accent_source);
    look.background = QString::fromStdString(settings.theme_background);
    look.stretch = settings.theme_background_fit == "stretch";
    look.grid = settings.theme_grid;
    look.colours = settings.theme_colours;
    look.gradients = settings.theme_gradients;
    look.gradient_direction = settings.theme_gradient_direction;
    look.button_texture = QString::fromStdString(settings.theme_button_texture);
    look.icons = QString::fromStdString(settings.theme_icons);
    look.cubemap = settings.theme_background_fit == "cubemap";
    look.background_blur = settings.theme_background_blur;
    look.slideshow_blur = settings.theme_slideshow_blur;
    look.slideshow_gradient = QString::fromStdString(settings.theme_slideshow_gradient);
    look.slideshow_gradient_opacity = settings.theme_slideshow_gradient_opacity;
    look.parallax = settings.theme_parallax;
    look.parallax_speed = settings.theme_parallax_speed;
    look.overlay_texture = QString::fromStdString(settings.theme_overlay_texture);
    look.overlay_texture_opacity = settings.theme_overlay_texture_opacity;
    look.border = QString::fromStdString(settings.theme_border);
    look.studs = settings.theme_pattern == "studs";
    look.motion = QString::fromStdString(settings.theme_motion);
    look.radius = settings.theme_radius;
    look.transparency = settings.theme_transparency;
    look.blur = settings.theme_blur;
    look.element_opacity = settings.theme_element_opacity;
    look.window_radius = settings.theme_window_radius;
    look.overlay = settings.theme_overlay;
    look.snow = settings.theme_snow == "on" || (settings.theme_snow == "default" && stud::config::kSnowByDefault);
    look.hover = QString::fromStdString(settings.theme_hover);
    look.progress = QString::fromStdString(settings.theme_progress);
    look.scrollbar = QString::fromStdString(settings.theme_scrollbar);
    look.toggle = QString::fromStdString(settings.theme_switch);
    look.slider = QString::fromStdString(settings.theme_slider);
    look.font = QString::fromStdString(settings.theme_font);
    look.mono_font = QString::fromStdString(settings.theme_mono_font);
    look.window_shadow = settings.theme_window_shadow_radius;
    look.shadow_blur = settings.theme_shadow_blur;
    look.shadow_opacity = settings.theme_shadow_opacity;
    look.outlines = settings.theme_outlines;
    look.compact_title = settings.theme_title_bar == "compact";
    look.title_close = QColor(QString::fromStdString(settings.theme_title_bar_close));
    look.title_minimise = QColor(QString::fromStdString(settings.theme_title_bar_minimise));
    look.title_maximise = QColor(QString::fromStdString(settings.theme_title_bar_maximise));
    look.title_opacity = settings.theme_title_bar_opacity;
    return look;
}

// `image` with everything smaller than about `radius` pixels smoothed out: made that much smaller,
// then larger again in steps.
QImage blurred(const QImage& image, double radius) {
    if (radius < 1 || image.isNull()) return image;
    const auto part = [&image](double by) {
        return QSize(std::max(1, int(image.width() / by)), std::max(1, int(image.height() / by)));
    };
    double by = 1 + radius / 2;
    QImage small = image.scaled(part(by), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (by /= 2; by > 1; by /= 2) small = small.scaled(part(by), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return small.scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

namespace {

bool is_window(const QPaintDevice* device) {
    // The theme editor's preview too.
    return std::ranges::any_of(QApplication::allWidgets(), [device](const QWidget* w) { return static_cast<const QPaintDevice*>(w) == device; });
}

// How many places between two pixels a layer can be in, each drawn once and kept.
constexpr int kLayerSteps = 4;

const QPixmap& fitted_layer(const QPaintDevice* window, const QString& file, int height, int step) {
    const auto at = std::tuple{window, file, step};
    if (!g_fitted_layers.contains(at)) {
        std::erase_if(g_fitted_layers, [](const auto& entry) { return !is_window(std::get<0>(entry.first)); });
    }
    QPixmap& fitted = g_fitted_layers[at];
    if (fitted.height() == height) return fitted;
    if (step > 0) {
        const QPixmap& whole = fitted_layer(window, file, height, 0);
        if (whole.isNull()) return fitted;
        fitted = QPixmap(whole.size());
        fitted.fill(Qt::transparent);
        QPainter p(&fitted);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const double by = double(step) / kLayerSteps;
        p.setCompositionMode(QPainter::CompositionMode_Plus);
        // What leaves on the right comes back on the left.
        p.drawPixmap(QPointF(by, 0), whole);
        p.drawPixmap(QPointF(by - whole.width(), 0), whole);
        return fitted;
    }
    if (!g_layers.contains(file)) {
        QImageReader reader(file);
        g_layers[file] = still(reader);
    }
    const QImage& picture = g_layers[file];
    if (!picture.isNull()) {
        const int width = std::max(1, qRound(double(picture.width()) * height / picture.height()));
        fitted = QPixmap::fromImage(picture.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    return fitted;
}

// Each side by side from edge to edge.
void paint_layers(QPainter* p, const QRect& r) {
    const QTransform to_device = p->deviceTransform();
    const QTransform back = to_device.inverted();
    const QRect all = device_rect(p, r);
    for (const auto& layer : g_look.parallax) {
        const qint64 steps = qint64(std::floor(backdrop::scrolled(layer.speed) * to_device.m11() * kLayerSteps));
        const int step = int((steps % kLayerSteps + kLayerSteps) % kLayerSteps);
        QPixmap picture = fitted_layer(p->device(), QString::fromStdString(layer.picture), all.height(), step);
        if (picture.isNull()) continue;
        const int width = picture.width();
        picture.setDevicePixelRatio(to_device.m11());
        const qint64 moved = (steps - step) / kLayerSteps % width;
        for (int x = all.left() + int(moved > 0 ? moved - width : moved); x <= all.right(); x += width) {
            p->drawPixmap(back.map(QPointF(x, all.top())), picture);
        }
    }
}

// The page's grid or studs, moved by `by`. At rest each line and stud is on whole device pixels: at
// a fractional scale a line would otherwise be one or two of them wide, depending on where it is.
// Between two pixels, one that moves is shared out over both.
void paint_pattern(QPainter* p, const QRect& r, const QPointF& by) {
    const QTransform to_device = p->deviceTransform();
    const double scale = to_device.m11();
    const QPointF start = to_device.map(QPointF());
    const double moved = by.x() * scale;
    const int whole = int(std::floor(moved));
    const double rest = moved - whole;
    const QRect all = device_rect(p, r);
    const QRect seen = device_rect(p, p->clipBoundingRect().toAlignedRect() & r);
    const double cell = kGridCell * scale;
    const auto places = [cell, whole](double from, int first, int last) {
        std::vector<int> list;
        for (int i = int(std::floor((first - from - whole) / cell)) - 1;; ++i) {
            const int at = qRound(from + i * cell) + whole;
            if (at > last) return list;
            list.push_back(at);
        }
    };
    const std::vector<int> columns = places(start.x(), seen.left(), seen.right()), rows = places(start.y(), seen.top(), seen.bottom());
    if (g_studs) {
        QPixmap stud = pattern_cell(scale, Qt::transparent, rest);
        stud.setDevicePixelRatio(scale);
        const QTransform back = to_device.inverted();
        for (const int y : rows) {
            for (const int x : columns) p->drawPixmap(back.map(QPointF(x, y)), stud);
        }
        return;
    }
    const int px = std::max(1, qRound(scale));
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    const auto line = [&](int at, int wide, double strength, bool down) {
        if (wide <= 0 || strength <= 0) return;
        QColor colour = kGridLine;
        colour.setAlphaF(float(colour.alphaF() * strength));
        fill_device(p, down ? QRect(at, all.top(), wide, all.height()) : QRect(all.left(), at, all.width(), wide), colour);
    };
    for (const bool down : {true, false}) {
        for (const int at : down ? columns : rows) {
            line(at, 1, 1 - rest, down);
            line(at + 1, px - 1, 1, down);
            line(at + px, 1, rest, down);
        }
    }
    p->restore();
}

}

void paint_background(QPainter* p, const QRect& r) {
    const QImage& picture = background_picture();
    if (r.isEmpty()) return;
    if (g_legacy) return p->fillRect(r, QApplication::palette().brush(QPalette::Window));
    p->save();
    p->setClipRect(r, Qt::IntersectClip);
    p->setOpacity(1.0 - g_transparency / 100.0);
    // A layer of the page's own colour over whatever the background is.
    const auto overlay = [p, &r] {
        if (g_overlay <= 0) return;
        // Exactly its own strength: no other setting (transparency included) changes it.
        QColor page = kWindow;
        page.setAlphaF(float(g_overlay) / 100.0f);
        p->save();
        p->setOpacity(1.0);
        p->fillRect(r, page);
        p->restore();
    };
    // And a picture tiled over both.
    const auto texture = [p, &r] {
        static std::pair<QString, int> file;
        static QPixmap tile;
        if (const std::pair now{g_look.overlay_texture, g_pictures}; std::exchange(file, now) != now) tile = QPixmap(g_look.overlay_texture);
        if (tile.isNull() || g_look.overlay_texture_opacity <= 0) return;
        p->save();
        p->setOpacity(g_look.overlay_texture_opacity / 100.0);
        p->drawTiledPixmap(r, tile);
        p->restore();
    };
    const auto over = [p, &r, &overlay, &texture] {
        paint_layers(p, r);
        overlay();
        texture();
    };
    if (picture.isNull()) {
        p->fillRect(r, brush_of(kWindow, r));
        if (g_grid) paint_pattern(p, r, backdrop::drift());
        over();
        p->restore();
        return;
    }
    if (g_look.cubemap) {
        // Half the window's own pixels, and once for every part painted in one frame.
        static std::pair<QString, int> file;
        static Panorama panorama;
        static QImage view;
        static double seen = -1;
        if (const std::pair now{g_background, g_pictures}; std::exchange(file, now) != now) panorama = Panorama::load(g_background), seen = -1;
        const QSize half = r.size() / 2;
        if (seen != backdrop::turns() || view.size() != half) {
            seen = backdrop::turns();
            view = blurred(panorama.view(half, seen), g_look.background_blur / 2.0);
        }
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->drawImage(r, view);
        over();
        p->restore();
        return;
    }
    // One scaled copy a window, redone when its size, the picture or the fit changes.
    struct Fitted {
        QPixmap scaled;
        QSize scaled_for;
        qint64 picture_key = 0;
        bool scaled_stretch = false;
        QColor scaled_page;
        int scaled_blur = 0;
    };
    static std::map<const QPaintDevice*, Fitted> windows;
    if (!windows.contains(p->device())) {
        std::erase_if(windows, [](const auto& entry) { return !is_window(entry.first); });
    }
    auto& [scaled, scaled_for, picture_key, scaled_stretch, scaled_page, scaled_blur] = windows[p->device()];
    const qreal ratio = p->device()->devicePixelRatioF();
    const QSize device = (QSizeF(r.size()) * ratio).toSize();
    if (scaled.isNull() || scaled_for != device || scaled_blur != g_look.background_blur || picture_key != picture.cacheKey() || scaled_stretch != g_stretch ||
        (picture.hasAlphaChannel() && scaled_page != kWindow)) {
        scaled_blur = g_look.background_blur;
        const QImage fitted = blurred(picture.scaled(device, g_stretch ? Qt::IgnoreAspectRatio : Qt::KeepAspectRatioByExpanding,
                                                     Qt::SmoothTransformation),
                                      scaled_blur * ratio);
        // Over the page's colour, for a picture with holes in it.
        scaled = QPixmap(fitted.size());
        scaled.fill(kWindow);
        QPainter(&scaled).drawImage(0, 0, fitted);
        scaled_page = kWindow;
        scaled.setDevicePixelRatio(ratio);
        scaled_for = device;
        picture_key = picture.cacheKey();
        scaled_stretch = g_stretch;
    }
    const QSizeF size = scaled.deviceIndependentSize();
    p->drawPixmap(QPointF(r.x() + (r.width() - size.width()) / 2.0, r.y() + (r.height() - size.height()) / 2.0), scaled);
    over();
    p->restore();
}

int shadow_reach() { return g_shadow_opacity > 0 ? g_shadow_blur : 0; }
int window_radius() { return g_window_radius; }
int window_shadow_reach() { return g_window_shadow; }

void window_shadow(QPainter* p, const QRect& face, double radius, int reach) {
    if (reach <= 0) return;
    const bool glow = backdrop::glowing();
    draw_blurred(p, face.translated(0, glow ? 0 : reach / 4), radius, reach, -1, glow ? kAccent : kWindowShadow);
}

int layout_unit() {
    QFont font = g_body_family.isEmpty() ? QApplication::font() : QFont(g_body_family);
    font.setPointSizeF(10);  // as apply() sets the application font
    return QFontMetrics(font).height();
}
bool outlines() { return g_outlines; }
void draw_stud(QPainter* p, const QRectF& r, bool on, double strength) {
    const QColor face = on ? mix(kLine, kAccent, strength) : mix(kField, kLine, 0.4);
    const QColor bright = on ? mix(face, Qt::white, 0.35) : kLine, dark = mix(face, Qt::black, on ? 0.3 : 0.45);
    const double rim = r.width() / 10;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    QLinearGradient light(r.topLeft(), r.bottomRight());
    light.setColorAt(0, bright);
    light.setColorAt(1, dark);
    p->setBrush(light);
    p->drawRoundedRect(r, stud_corner(r), stud_corner(r));
    p->setBrush(face);
    const QRectF top = r.adjusted(rim, rim, -rim, -rim);
    p->drawRoundedRect(top, stud_corner(top), stud_corner(top));
    p->restore();
}
QRect button_face(const QWidget* button) {
    if (g_legacy) return button->rect();
    return face_of(button->rect());
}
void tick_box(QPainter* p, const QRect& box, double on, double hover, bool enabled) {
    fill(p, box, mix(kField, enabled ? kAccent : kLine, on));
    outline(p, box, !enabled ? kLine : mix(mix(kMuted, kSecondary, hover), kAccent, on));
    if (on <= 0) return;
    QColor colour = enabled ? on_accent() : kMuted;
    colour.setAlphaF(float(on));
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(colour, box.width() / 8.0));
    const auto at = [&box](double x, double y) { return QPointF(box.left() + box.width() * x, box.top() + box.height() * y); };
    p->drawPolyline(QPolygonF{at(0.24, 0.52), at(0.43, 0.71), at(0.78, 0.31)});
    p->restore();
}
QColor on_accent() { return qGray(kAccent.rgb()) > 127 ? QColor(0x0c, 0x10, 0x16) : QColor(Qt::white); }
bool compact_title() { return !g_legacy && g_look.compact_title; }
int title_opacity() { return g_look.title_opacity; }
bool legacy() { return g_legacy; }
void set_legacy(bool on) { g_legacy = on; }

QColor title_button(TitleButton which) {
    const QColor chosen = which == TitleButton::Close      ? g_look.title_close
                          : which == TitleButton::Minimise ? g_look.title_minimise
                                                           : g_look.title_maximise;
    if (chosen.isValid()) return chosen;
    // Stud's own colours, read when drawn, so a rainbow or a new tone carries them along.
    return which == TitleButton::Close ? kAccent : which == TitleButton::Minimise ? kAccentHot : kOutline;
}

QFont mono_font(double pixel_size) {
    QFont font(g_mono_family.isEmpty() ? QStringLiteral("monospace") : g_mono_family);
    font.setPixelSize(std::max(1, int(pixel_size + 0.5)));
    return font;
}

}
