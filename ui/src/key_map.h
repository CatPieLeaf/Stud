#pragma once

#include "stud/settings.h"

#include <QWidget>

#include <optional>
#include <vector>

class QVBoxLayout;

namespace stud::ui {

// `map` as Rosemary's ROSEMARY_KEY_MAP takes it; keys it can't name are left out.
QString key_map_value(const std::vector<stud::config::StudSettings::KeyMapping>& map);

// The keys and buttons that act as another: one a line, with a button to add one.
class KeyMapEditor : public QWidget {
public:
    explicit KeyMapEditor(QWidget* parent);

    void set(const std::vector<stud::config::StudSettings::KeyMapping>& map);
    const std::vector<stud::config::StudSettings::KeyMapping>& map() const { return map_; }

private:
    void rebuild();
    void add();

    std::vector<stud::config::StudSettings::KeyMapping> map_;
    QVBoxLayout* rows_;
};

}
