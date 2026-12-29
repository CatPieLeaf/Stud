#include "mono_icon.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmap>

namespace stud::ui {

namespace {

QString g_pack;
int g_pack_changes = 0;

class MonoIconEngine : public QIconEngine {
public:
    MonoIconEngine(QString name, QIcon source) : name_(std::move(name)), source_(std::move(source)) {}

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        const bool own = packed();
        QPixmap pixmap = (own ? pack_ : source_).pixmap(size, scale, QIcon::Normal, state);
        if (pixmap.isNull()) return pixmap;
        QPainter painter(&pixmap);
        if (own && !pack_mono_) {
            if (mode != QIcon::Disabled) return pixmap;
            painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            painter.fillRect(pixmap.rect(), QColor(0, 0, 0, 110));
            return pixmap;
        }
        const QPalette palette = QApplication::palette();
        const QColor colour = mode == QIcon::Disabled
                                  ? palette.color(QPalette::Disabled, QPalette::ButtonText)
                                  : palette.color(QPalette::Active, QPalette::ButtonText);
        // Keeps the glyph's own alpha, replaces its colour.
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), colour);
        return pixmap;
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal scale = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, scale));
    }

    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return (packed() ? pack_ : source_).actualSize(size, mode, state);
    }

    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override {
        return (packed() ? pack_ : source_).availableSizes(mode, state);
    }

    bool isNull() override { return !packed() && source_.isNull(); }

    // Tells whoever tints an icon that this one keeps its colours.
    QString iconName() override { return packed() && !pack_mono_ ? QLatin1String(kOwnColours) : QString(); }

    QIconEngine* clone() const override { return new MonoIconEngine(name_, source_); }

private:
    // The pack's icon of this name, looked up again when the pack changes.
    bool packed() {
        if (seen_ != g_pack_changes) {
            seen_ = g_pack_changes;
            pack_ = QIcon();
            for (const char* kind : {"", "-symbolic"}) {
                for (const char* type : {".svg", ".png"}) {
                    if (g_pack.isEmpty() || !pack_.isNull()) break;
                    const QString file = g_pack + QLatin1Char('/') + name_ + QLatin1String(kind) + QLatin1String(type);
                    if (!QFileInfo::exists(file)) continue;
                    pack_ = QIcon(QPixmap(file).isNull() ? QString() : file);
                    pack_mono_ = kind[0] != '\0';
                }
            }
        }
        return !pack_.isNull();
    }

    QString name_;
    QIcon source_, pack_;
    bool pack_mono_ = false;
    int seen_ = -1;
};

}

void set_icon_pack(const QString& folder) {
    if (g_pack == folder) return;
    g_pack = folder;
    ++g_pack_changes;
}

QIcon mono_icon(const char* name, QStyle::StandardPixmap fallback) {
    const QString plain = QLatin1String(name);
    // Stud's own, for a name that many icon themes lack.
    if (const QString own = QStringLiteral(":/icons/%1.png").arg(plain); QFileInfo::exists(own)) return mono_resource_icon(own);
    QIcon source = QIcon::fromTheme(plain + QStringLiteral("-symbolic"));
    if (source.isNull()) source = QIcon::fromTheme(plain);
    if (source.isNull()) source = QApplication::style()->standardIcon(fallback);
    if (source.isNull()) return {};
    return QIcon(new MonoIconEngine(plain, source));
}

QIcon mono_resource_icon(const QString& path) {
    const QIcon source(path);
    if (source.isNull()) return {};
    return QIcon(new MonoIconEngine(QFileInfo(path).completeBaseName(), source));
}

}
