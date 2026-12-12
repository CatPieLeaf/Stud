#include "customization.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>

namespace stud::ui::customization {

namespace {

// What the earlier customizations kept: the originals they replaced, and a manifest of
// every file they touched, beside the client's bundle.
QString state_dir(const client::Build& build) {
    return QFileInfo(build.app).absolutePath() + QStringLiteral("/.stud-customizations");
}

QString resources(const client::Build& build) { return build.app + QStringLiteral("/Contents/Resources"); }

bool copy_over(const QString& from, const QString& to) {
    QDir().mkpath(QFileInfo(to).absolutePath());
    QFile::remove(to);
    return QFile::copy(from, to);
}

}  // namespace

void restore(const client::Build& build) {
    const QString state = state_dir(build);
    QFile manifest(state + QStringLiteral("/manifest"));
    if (manifest.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString& relative : QString::fromUtf8(manifest.readAll()).split('\n', Qt::SkipEmptyParts)) {
            const QString target = resources(build) + QLatin1Char('/') + relative;
            const QString original = state + QStringLiteral("/originals/") + relative;
            if (QFileInfo::exists(original)) {
                copy_over(original, target);
            } else {
                QFile::remove(target);
            }
        }
    }
    QDir(state).removeRecursively();
}

}  // namespace stud::ui::customization
