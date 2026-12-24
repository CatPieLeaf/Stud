#include "key_map.h"

#include <QCoreApplication>
#include <QDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <iterator>

#include "mono_icon.h"

namespace stud::ui {

namespace {

// evdev codes in the order of the USB keyboard usages from 4 (A) to 100 (the key beside a European
// left Shift), which SDL's scancodes are. As the kernel's hid-input has them.
constexpr int kFirstUsage = 4;
constexpr int kUsages[] = {
    30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44,  // A-Z
    2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 28, 1,  14, 15, 57, 12, 13, 26, 27, 43, 0,  39, 40, 41, 51, 52,  // 1-0 to .
    53, 0,  59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 87, 88,                                                  // / to F12
    0,  0,  0,  110, 102, 104, 111, 107, 109, 106, 105, 108, 103,                                            // to the arrows
    0,  98, 55, 74, 78, 96, 79, 80, 81, 75, 76, 77, 71, 72, 73, 82, 83, 86,                                  // the keypad
};

int usage_of(int evdev) {
    const auto found = evdev > 0 ? std::find(std::begin(kUsages), std::end(kUsages), evdev) : std::end(kUsages);
    return found == std::end(kUsages) ? 0 : kFirstUsage + int(found - std::begin(kUsages));
}

// Asks for a key by having it pressed.
class KeyPrompt : public QDialog {
public:
    KeyPrompt(const QString& text, QWidget* parent) : QDialog(parent) {
        setWindowTitle(QCoreApplication::translate("stud::ui::KeyMapEditor", "Map a key"));
        auto* rows = new QVBoxLayout(this);
        auto* label = new QLabel(text, this);
        label->setAlignment(Qt::AlignCenter);
        rows->addWidget(label);
        said_ = new QLabel(this);
        said_->setAlignment(Qt::AlignCenter);
        rows->addWidget(said_);
        auto* cancel = new QPushButton(QCoreApplication::translate("stud::ui::KeyMapEditor", "Cancel"), this);
        // Every key is an answer here, Space and Escape too.
        cancel->setFocusPolicy(Qt::NoFocus);
        cancel->setAutoDefault(false);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        rows->addWidget(cancel, 0, Qt::AlignHCenter);
        setMinimumWidth(320);
    }

    int code = 0;
    QString name;

protected:
    // Before Tab moves the focus or Escape closes the window.
    bool event(QEvent* event) override {
        if (event->type() != QEvent::KeyPress) return QDialog::event(event);
        auto* key = static_cast<QKeyEvent*>(event);
        event->accept();
        if (key->isAutoRepeat()) return true;
        // X11's and Wayland's codes are evdev's, 8 up.
        const int pressed = int(key->nativeScanCode()) - 8;
        if (usage_of(pressed) == 0) {
            said_->setText(QCoreApplication::translate("stud::ui::KeyMapEditor", "That key can't be mapped."));
            return true;
        }
        code = pressed;
        name = QKeySequence(key->key()).toString(QKeySequence::NativeText);
        if (key->modifiers() & Qt::KeypadModifier) {
            name = QCoreApplication::translate("stud::ui::KeyMapEditor", "Keypad %1").arg(name);
        }
        QDialog::accept();
        return true;
    }

private:
    QLabel* said_;
};

}

QString key_map_value(const std::vector<stud::config::StudSettings::KeyMapping>& map) {
    QStringList pairs;
    for (const auto& key : map) {
        const int from = usage_of(key.from), to = usage_of(key.to);
        if (from != 0 && to != 0) pairs.append(QStringLiteral("%1:%2").arg(from).arg(to));
    }
    return pairs.join(QLatin1Char(','));
}

KeyMapEditor::KeyMapEditor(QWidget* parent) : QWidget(parent), rows_(new QVBoxLayout(this)) {
    rows_->setContentsMargins(0, 0, 0, 0);
    rebuild();
}

void KeyMapEditor::set(const std::vector<stud::config::StudSettings::KeyMapping>& map) {
    map_ = map;
    rebuild();
}

void KeyMapEditor::rebuild() {
    while (QLayoutItem* item = rows_->takeAt(0)) {
        if (item->widget() != nullptr) item->widget()->deleteLater();
        delete item;
    }
    for (const auto& key : map_) {
        auto* row = new QWidget(this);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        const QString said = QCoreApplication::translate("stud::ui::KeyMapEditor", "%1 acts as %2")
                                 .arg(QString::fromStdString(key.from_name), QString::fromStdString(key.to_name));
        line->addWidget(new QLabel(said, row));
        line->addStretch();
        auto* remove = new QPushButton(row);
        remove->setIcon(mono_icon("edit-delete", QStyle::SP_TrashIcon));
        remove->setToolTip(QCoreApplication::translate("stud::ui::KeyMapEditor", "Remove"));
        connect(remove, &QPushButton::clicked, this, [this, from = key.from] {
            std::erase_if(map_, [from](const auto& other) { return other.from == from; });
            rebuild();
        });
        line->addWidget(remove);
        rows_->addWidget(row);
    }
    auto* button = new QPushButton(QCoreApplication::translate("stud::ui::KeyMapEditor", "Map a key"), this);
    button->setIcon(mono_icon("list-add", QStyle::SP_FileDialogNewFolder));
    connect(button, &QPushButton::clicked, this, &KeyMapEditor::add);
    rows_->addWidget(button, 0, Qt::AlignLeft);
}

void KeyMapEditor::add() {
    KeyPrompt from(QCoreApplication::translate("stud::ui::KeyMapEditor", "Press the key to change."), this);
    if (from.exec() != QDialog::Accepted) return;
    KeyPrompt to(QCoreApplication::translate("stud::ui::KeyMapEditor", "Press the key %1 should act as.").arg(from.name), this);
    if (to.exec() != QDialog::Accepted) return;
    std::erase_if(map_, [&from](const auto& other) { return other.from == from.code; });
    if (from.code != to.code) map_.push_back({from.code, to.code, from.name.toStdString(), to.name.toStdString()});
    rebuild();
}

}
