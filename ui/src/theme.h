#pragma once

#include <QBrush>
#include <QColor>
#include <QPainter>
#include <QImage>
#include <QList>
#include <QFont>
#include <QRectF>
#include <QString>

#include <map>
#include <string>
#include <vector>

#include "stud/settings.h"

class QPainter;
class QRect;
class QWidget;

// Stud's own look, in place of Qt's or the desktop's: the Grid theme
// aubree.wtf made for the older Quadra (github.com/QuadraHQ/Quadra-Legacy, launcher/quadra/theme.py),
// as today's has it (github.com/QuadraHQ/Quadra, src/styles/grid.css and grid_backdrop.rs), as a style sheet plus
// the few pieces a style sheet cannot draw. Its pages are built from grid_rows.h's rows and cards,
// which carry Komi Store's Manga hard square shadow. Fixed colours: Grid has one palette.
namespace stud::ui::theme {

inline QColor kWindow{0x10, 0x14, 0x1b};     // the page, under the grid
inline QColor kView{0x12, 0x18, 0x20};       // lists and panels
inline QColor kCard{0x18, 0x21, 0x2c};       // group boxes and dialogs
inline QColor kRaised{0x20, 0x2b, 0x38};     // buttons, and anything hovered
inline QColor kBar{0x0c, 0x0e, 0x12};        // title bars, menus, tooltips
inline QColor kMenu = kBar;  // and tooltips
inline QColor kLine{0x26, 0x33, 0x43};       // separators
inline QColor kOutline{0x34, 0x44, 0x58};    // borders
inline QColor kText{0xed, 0xf2, 0xf8};
inline QColor kSecondary{0xac, 0xb9, 0xca};
inline QColor kMuted{0x84, 0x93, 0xa7};
inline QColor kAccent{0xa6, 0xc8, 0xff};
inline QColor kOnAccent{0x0c, 0x18, 0x29};
inline QColor kShadow{0x00, 0x00, 0x00};
inline QColor kWindowShadow{0x00, 0x00, 0x00, 0x80};
inline QColor kPanel{0x15, 0x1c, 0x25};

// How long the rainbow, and the stud's gradient wave, take to go round once.
inline constexpr int kRainbowSeconds = 12;

// Where the background tone or the accent comes from: the chosen colour (invalid keeps the grid's
// own), the desktop's accent, or a hue that goes round the colour wheel.
enum class Source { Chosen, System, Rainbow };

// What an element is filled with: one colour, or a gradient of several that runs `degrees`
// clockwise from left to right.
struct Paint {
    QList<QColor> stops;
    int degrees = 90;
};
// As theme_colours in settings.h writes it; no stops for text that is not one.
Paint parse_paint(const QString& text);
QString paint_text(const Paint& paint);

// Everything of Stud's windows that has a colour of its own. A surface can take a gradient.
struct Element {
    QString key;
    QString name;
    const QColor* colour;
    bool surface;
};
std::vector<Element> elements();
// Whether `element` is a gradient, by theme_colours and theme_gradients in settings.h.
bool is_gradient(const std::string& element, const std::map<std::string, std::string>& colours, const std::map<std::string, bool>& gradients);
// The stud's and the title's, which are gradients until switched off.
inline bool is_logo_gradient(const std::string& element, const std::map<std::string, bool>& gradients) {
    const auto it = gradients.find(element);
    return it == gradients.end() || it->second;
}
// What a gradient from `colour` ends in until the user picks a colour: closer to the accent.
QColor gradient_end(const QColor& colour);

// Stud's own look. A background is a picture shown in place of the grid.
struct Look {
    bool light = false;
    QColor tone;
    Source tone_source = Source::Chosen;
    QColor accent;
    Source accent_source = Source::Chosen;
    QString background;
    bool stretch = false;  // the background picture is squashed to the window instead of cropped to it
    bool grid = true;      // the grid, or the plain page, without a picture
    bool studs = false;    // studs in place of the grid
    QString motion;        // theme_motion in settings.h
    std::map<std::string, std::string> colours;  // theme_colours in settings.h
    std::map<std::string, bool> gradients;       // theme_gradients there
    int gradient_direction = 90;
    QString button_texture;
    QString icons;  // the folder of an icon pack
    bool cubemap = false;  // the picture is one, seen from inside
    int background_blur = 0;
    // As theme_slideshow_blur and the two after it in settings.h.
    int slideshow_blur = 0;
    QString slideshow_gradient;
    int slideshow_gradient_opacity = 80;
    std::vector<stud::config::StudSettings::ParallaxLayer> parallax;
    int parallax_speed = 100;  // theme_parallax_speed in settings.h
    QString overlay_texture;
    int overlay_texture_opacity = 50;
    QString border;  // theme_border in settings.h
    int radius = 0;        // corner radius of every surface, in logical pixels
    int transparency = 0;       // percent of the desktop seen through a window's background
    bool blur = false;          // whether that is blurred, where the compositor can
    int element_opacity = 100;  // percent, of the surfaces: cards, buttons, fields, menus
    int window_radius = 0;
    // How much of the page colour lies over the background, in percent.
    int overlay = 0;
    bool snow = false;
    // The names of theme_hover and theme_progress in settings.h.
    QString hover = QStringLiteral("outline-still");
    QString progress = QStringLiteral("sweep");
    QString scrollbar;  // theme_scrollbar in settings.h
    QString toggle, slider;  // theme_switch and theme_slider there
    int window_shadow = 24;  // theme_window_shadow_radius in settings.h
    int shadow_blur = 0;
    int shadow_opacity = 100;
    bool outlines = true;
    bool compact_title = false;
    // The compact title bar's buttons; invalid for the palette's own.
    QColor title_close, title_minimise, title_maximise;
    int title_opacity = 100;
    // Font families; empty for Stud's own (Inter, and mononoki for the mono face).
    QString font, mono_font;
};

// Applies the look to the whole application. Call once QApplication exists.
// Sets the colours above, the style and the style sheet for `look`. Safe to call again.
void apply(Look look = {});

// The next frame of something that moves, asked for while painting this one. However often it is
// painted meanwhile, once: one more for each would add up to painting without a pause.
void paint_again(QWidget* widget);

// Stud's look before the grid theme: the desktop's own style, palette, font and title bars.
// Set once at startup, before the first apply(), which then leaves all of that alone.
void set_legacy(bool on);
bool legacy();

int window_radius();
// The shadow a window at `face` casts, `reach` pixels out and a little down; with the glow for a
// border, the accent all round it.
void window_shadow(QPainter* p, const QRect& face, double radius, int reach);
int window_shadow_reach();
// One line of Stud's own font at its own size: the unit spacing and icons are laid out in, so
// a chosen font changes the text and not the layout around it.
int layout_unit();
bool outlines();
// Where what is on a button goes: its face, which can move under the pointer.
QRect button_face(const QWidget* button);
// The chosen hover animation, for what draws itself: how far `widget` is towards hovered (0 to 1),
// `r` on its way to `to`, over `from` if it has a colour of its own, and what is painted next
// moving with the button's face.
double hovered(const QWidget* widget);
void paint_hover(QPainter* p, const QRect& r, const QColor& to, double t, const QColor& from = {}, bool round = true);
void sink(QPainter* p, const QWidget* button);
QColor blend(const QColor& a, const QColor& b, double t);
// Black or white, whichever reads on the accent.
QColor on_accent();
// A square to tick, `on` from 0 to 1.
void tick_box(QPainter* p, const QRect& box, double on, double hover, bool enabled = true);
// How far past an element its shadow's blur spreads.
int shadow_reach();
bool compact_title();
int title_opacity();
enum class TitleButton { Close, Minimise, Maximise };
QColor title_button(TitleButton which);

Look look_of(const stud::config::StudSettings& settings);

// The colours a window has in `look`, to show it without wearing it.
struct Shades {
    QColor page, grid, bar, panel, button, text, accent, outline;
};
Shades shades_of(Look look);
// Those of the desktop, which legacy() has.
Shades legacy_shades();

// A rectangle filled with its edges on whole device pixels, so a fractional display scale
// cannot widen one side by a pixel.
// `round`: with the chosen corner radius. Surfaces that are whole windows (menus, tooltips,
// a dropdown's list) stay square, since a window itself has square corners.
// One of the colours above that was given a gradient or a picture is drawn with that.
void fill(QPainter* p, const QRect& r, const QColor& colour, bool round = true);
QBrush brush_of(const QColor& colour, const QRect& r);

// The hard shadow of `face`, `drop` pixels down and to the right. Only what sticks out of the
// face is drawn, so none of it shows through a see-through one.
// `spread`: the blur may reach past face and drop, because whoever paints has room there (a
// card's parent). Otherwise it is kept inside them, where a widget can draw, and fades out
// at their edge instead of being cut there.
void shadow(QPainter* p, const QRect& face, int drop, bool spread = false);

// A blurred shadow spreads past its widget, where that widget can't draw. So the surface it
// sits on (a Stud window, a card) draws it instead, under it, with room all round.
// Makes `surface` one: it calls paint_shadows after painting its own face.
void mark_shadow_surface(QWidget* surface);
// `w` casts a shadow under `face` (its own coordinates; empty for none). False when no
// surface draws it, for no blur or no surface under it: `w` then draws its own.
bool cast_shadow(const QWidget* w, const QRect& face, int drop);
// The shadows cast on `surface` that reach into `dirty`.
void paint_shadows(QPainter* p, QWidget* surface, const QRect& dirty);

// Gives `window` an alpha channel. Call before it is first on screen.
void make_see_through(QWidget* window);

// Whether the windows ask the compositor to blur what is behind them.
bool blur_behind();

// The look put on last.
const Look& current();
// `image` blurred by `radius` of its pixels.
QImage blurred(const QImage& image, double radius);
// The corner radius of elements, menus and dropdown lists.
int element_radius();
// A menu's, a dropdown list's or a tooltip's background.
void fill_popup(QPainter* p, const QRect& r);

// A border inside `r`, one device-pixel thickness on every side at any display scale.
void outline(QPainter* p, const QRect& r, const QColor& colour, bool round = true);

// The stud in one cell of the studs background: a square with round corners, as on Stud's logo.
inline QRectF stud_in(const QRectF& cell) {
    const double in = cell.width() * 0.2;
    return cell.adjusted(in, in, -in, -in);
}
inline double stud_corner(const QRectF& stud) { return stud.width() * 0.2; }
// grid_backdrop.rs: a one-pixel line every 32 px.
inline constexpr int kGridCell = 32;
// The background's stud and the cube's: a rim lit from the top left, `unit` a pixel of the grid's.
inline void paint_stud(QPainter* p, const QRectF& stud, double unit, const QColor& bright, const QColor& dark,
                       const QColor& face_from, const QColor& face_to) {
    const auto lit = [&](double in, const QColor& from, const QColor& to) {
        const QRectF at = stud.adjusted(in * unit, in * unit, -in * unit, -in * unit);
        QLinearGradient light(at.topLeft(), at.bottomRight());
        light.setColorAt(0, from);
        light.setColorAt(1, to);
        p->setBrush(light);
        p->drawRoundedRect(at, stud_corner(at), stud_corner(at));
    };
    lit(0, dark, bright);
    lit(2, bright, dark);
    lit(3.25, face_from, face_to);
}
// One stud as a control's part, over all of `r`: lit in the accent, or `on` false for its place.
void draw_stud(QPainter* p, const QRectF& r, bool on, double strength = 1);

// A window's background over its whole `r`: the chosen picture or the grid, as see-through as set.
void paint_background(QPainter* p, const QRect& r);

// A horizontal rule one device pixel thick, starting at logical (x, y), `width` long.
void line(QPainter* p, int x, int y, int width, const QColor& colour);

// mononoki (bundled), Grid's face for title bars and headings, at `pixel_size`.
QFont mono_font(double pixel_size);

}
