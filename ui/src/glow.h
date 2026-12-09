#pragma once

#include <QImage>
#include <QRectF>

#include <functional>

class QPainter;

// How far Stud's stud and title glow, in logical pixels.
inline constexpr int kGlowReach = 14;

// A soft glow in a drawing's own colours: the drawing itself, blurred. `content` is the area
// `draw` paints in, and the glow reaches `reach` past it. Paint the drawing over it after.
void draw_glow(QPainter& painter, const QRectF& content, double reach, const std::function<void(QPainter&)>& draw);

// `image` with its glow behind it, `reach` larger on every side.
QImage with_glow(const QImage& image, double reach);
