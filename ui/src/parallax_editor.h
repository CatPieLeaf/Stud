#pragma once

#include "stud/settings.h"

#include <QWidget>

#include <functional>
#include <vector>

class QVBoxLayout;

namespace stud::ui {

// The parallax layers, the farthest first: one a line, with a button to add one.
class ParallaxEditor : public QWidget {
public:
    using Layers = std::vector<stud::config::StudSettings::ParallaxLayer>;

    // `choose` asks for a picture, "" for none; `changed` is called when the user changes something.
    ParallaxEditor(std::function<QString()> choose, std::function<void()> changed, QWidget* parent);

    void set(const Layers& layers);
    const Layers& layers() const { return layers_; }

private:
    void rebuild();

    std::function<QString()> choose_;
    std::function<void()> changed_;
    Layers layers_;
    QVBoxLayout* rows_;
};

}
