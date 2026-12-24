#include "parallax_editor.h"

#include "mono_icon.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cstdlib>
#include <limits>

namespace stud::ui {

namespace {

constexpr int kFirstSpeed = 20;  // of the first layer added; each nearer one starts that much faster

}

ParallaxEditor::ParallaxEditor(std::function<QString()> choose, std::function<void()> changed, QWidget* parent)
    : QWidget(parent), choose_(std::move(choose)), changed_(std::move(changed)), rows_(new QVBoxLayout(this)) {
    rows_->setContentsMargins(0, 0, 0, 0);
    rebuild();
}

void ParallaxEditor::set(const Layers& layers) {
    layers_ = layers;
    rebuild();
}

void ParallaxEditor::rebuild() {
    while (QLayoutItem* item = rows_->takeAt(0)) {
        if (item->widget() != nullptr) {
            item->widget()->hide();
            item->widget()->deleteLater();
        }
        delete item;
    }
    for (size_t i = 0; i < layers_.size(); ++i) {
        auto* row = new QWidget(this);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);

        auto* way = new QComboBox(row);
        way->addItem(QCoreApplication::translate("stud::ui::ParallaxEditor", "Left"));
        way->addItem(QCoreApplication::translate("stud::ui::ParallaxEditor", "Right"));
        way->setCurrentIndex(layers_[i].speed > 0 ? 1 : 0);
        auto* speed = new QSpinBox(row);
        speed->setRange(0, std::numeric_limits<int>::max());
        speed->setSuffix(QCoreApplication::translate("stud::ui::ParallaxEditor", " px/s"));
        speed->setValue(std::abs(layers_[i].speed));
        const auto moved = [this, i, way, speed] {
            layers_[i].speed = way->currentIndex() == 1 ? speed->value() : -speed->value();
            changed_();
        };
        connect(way, &QComboBox::currentIndexChanged, this, moved);
        connect(speed, &QSpinBox::valueChanged, this, moved);
        line->addWidget(way);
        line->addWidget(speed);

        auto* remove = new QPushButton(row);
        remove->setIcon(mono_icon("edit-delete", QStyle::SP_TrashIcon));
        remove->setToolTip(QCoreApplication::translate("stud::ui::ParallaxEditor", "Remove"));
        connect(remove, &QPushButton::clicked, this, [this, i] {
            layers_.erase(layers_.begin() + std::ptrdiff_t(i));
            rebuild();
            changed_();
        });
        line->addWidget(remove);
        line->addStretch();
        rows_->addWidget(row);

        // Under the row, not beside it: a long file name would widen the card.
        const QFileInfo file(QString::fromStdString(layers_[i].picture));
        auto* name = new QLabel(file.fileName(), this);
        name->setObjectName(QStringLiteral("gridNote"));
        name->setTextFormat(Qt::PlainText);
        name->setToolTip(file.filePath());
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        rows_->addWidget(name);
    }
    auto* add = new QPushButton(QCoreApplication::translate("stud::ui::ParallaxEditor", "Add a layer"), this);
    add->setIcon(mono_icon("list-add", QStyle::SP_FileDialogNewFolder));
    connect(add, &QPushButton::clicked, this, [this] {
        const QString file = choose_();
        if (file.isEmpty()) return;
        layers_.push_back({file.toStdString(), -kFirstSpeed * int(layers_.size() + 1)});
        rebuild();
        changed_();
    });
    rows_->addWidget(add, 0, Qt::AlignLeft);
}

}
