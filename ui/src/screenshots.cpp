#include "screenshots.h"

#include "stud/stud_paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace stud::ui::screenshots {

namespace {

const QStringList kTypes = {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")};

// Moves the pictures of `from` to `to`; a name already there stays where it is.
void move_pictures(const QString& from, const QString& to) {
    for (const QFileInfo& file : QDir(from).entryInfoList(kTypes, QDir::Files)) {
        QFile::rename(file.filePath(), to + QLatin1Char('/') + file.fileName());
    }
}

}

QString folder(const std::string& chosen) {
    if (const QFileInfo own(QString::fromStdString(chosen)); !chosen.empty() && own.isDir() && own.isWritable()) return own.absoluteFilePath();
    // In a Flatpak without access to it, what is written to Pictures is lost with the sandbox.
    const QString sandbox = QStringLiteral("/.flatpak-info");
    if (QFileInfo::exists(sandbox)) {
        const QStringList shared = QSettings(sandbox, QSettings::IniFormat).value(QStringLiteral("Context/filesystems")).toString().split(QLatin1Char(';'));
        const bool there = std::any_of(shared.begin(), shared.end(), [](const QString& place) {
            return place.startsWith(QLatin1String("xdg-pictures")) || place == QLatin1String("home") || place == QLatin1String("host");
        });
        if (!there) return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/screenshots");
    }
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/Roblox");
}

void prepare(const QString& home, const QString& to) {
    if (home.isEmpty() || !QDir().mkpath(to)) return;
    const QString pictures = home + QStringLiteral("/Pictures"), own = pictures + QStringLiteral("/Roblox");
    if (!QDir().mkpath(pictures)) return;
    move_pictures(pictures, to);
    const QFileInfo now(own);
    if (now.isSymLink()) {
        if (now.symLinkTarget() == QFileInfo(to).absoluteFilePath()) return;
        QFile::remove(own);
    } else if (now.exists()) {
        move_pictures(own, to);
        // Something else in it: left as it is.
        if (!QDir().rmdir(own)) return;
    }
    QFile::link(QFileInfo(to).absoluteFilePath(), own);
}

QStringList all(const QString& in) {
    QStringList files;
    for (const QFileInfo& file : QDir(in).entryInfoList(kTypes, QDir::Files, QDir::Time)) files.append(file.filePath());
    return files;
}

}
