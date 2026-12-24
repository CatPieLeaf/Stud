#pragma once

#include <QImage>
#include <QSize>
#include <QString>

#include <array>

// The inside of a cubemap, seen from its middle.
namespace stud::ui {

class Panorama {
public:
    // Six pictures named like the chosen one with 0 to 5 in place of its digit (front, right, back,
    // left, up, down, as Minecraft names them), or one picture: a cross, a strip (right, left, up,
    // down, front, back) or a picture of all directions.
    static Panorama load(const QString& file);

    bool valid() const { return !faces_[0].isNull(); }

    // `size` pixels of it, turned `turns` of the way round.
    QImage view(const QSize& size, double turns) const;

private:
    enum Face { Front, Right, Back, Left, Up, Down };
    std::array<QImage, 6> faces_;
};

}
