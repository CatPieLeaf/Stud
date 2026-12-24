#pragma once

#include <QHash>
#include <QString>

#include <memory>

namespace stud::ui {

// The game controllers plugged in, read through SDL3, which Rosemary needs too.
class Controllers {
public:
    // SDL's gamepad buttons as they are numbered there, then from here the two halves of each axis.
    static constexpr int kAxes = 32;

    struct Press {
        int code = -1;
        QString name;
    };

    Controllers();
    ~Controllers();

    // An input pressed since the last call, or a code of -1.
    Press pressed();

private:
    struct Sdl;
    std::unique_ptr<Sdl> sdl_;  // null without SDL3
    QHash<quint32, void*> open_;
    QHash<quint32, quint64> held_;  // a bit for each input
};

}
