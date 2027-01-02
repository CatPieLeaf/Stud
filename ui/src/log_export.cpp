#include "log_export.h"

#include "log_archive.h"
#include "mac_client.h"
#include "screenshots.h"
#include "stud/stud_paths.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStorageInfo>

namespace stud::ui {

namespace {

// The session logs, newest first. No symlinks: the sandbox can write this
// directory, and what is exported is made to be shared.
QStringList session_logs() {
    const QDir log_dir(QString::fromStdString(stud::paths::log_dir()));
    QStringList files;
    for (const QString& name : log_dir.entryList({QStringLiteral("session-*.log")},
                                                 QDir::Files | QDir::NoSymLinks, QDir::Time)) {
        files << log_dir.filePath(name);
    }
    return files;
}

// Whether what is saved in `dir` is gone when Stud closes: a Flatpak's own view of the folders it
// has no access to, which only a dialog without the desktop's portal offers.
bool lost_with_sandbox(const QString& dir) {
    return QFileInfo::exists(QStringLiteral("/.flatpak-info")) && QStorageInfo(dir).fileSystemType() == "tmpfs";
}

bool nothing_to_export(QWidget* parent, const QStringList& files) {
    if (!files.isEmpty()) return false;
    QMessageBox::information(parent, QStringLiteral("Stud"),
                             QCoreApplication::translate("stud::ui::LogExport", "There are no logs to export yet."));
    return true;
}

}  // namespace

QString ask_export_target(QWidget* parent, const QString& title, const QString& name, const QString& filter) {
    const QString shared = screenshots::folder({});
    const bool portal = !QFileInfo::exists(QStringLiteral("/.flatpak-info")) || QDBusConnection::sessionBus().isConnected();
    QString folder = portal ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : shared;
    for (;;) {
        const QString target = QFileDialog::getSaveFileName(parent, title, QDir(folder).filePath(name), filter);
        if (target.isEmpty() || !lost_with_sandbox(QFileInfo(target).path())) return target;
        QMessageBox::warning(parent, QStringLiteral("Stud"),
                             QCoreApplication::translate("stud::ui::LogExport", "The Flatpak can't save there. Save it in %1.")
                                 .arg(shared));
        folder = shared;
    }
}

QString export_all_logs(QWidget* parent) {
    // Every session: a problem often shows in the run before the one noticed.
    const QStringList files = session_logs();
    if (nothing_to_export(parent, files)) return {};
    // Roblox's logs from the same span, complete where the session log may be cut short.
    const QFileInfo oldest(files.last());
    const QDateTime since = oldest.birthTime().isValid() ? oldest.birthTime() : oldest.lastModified();
    QStringList client_logs;
    const QDir users(client::prefix_dir() + QStringLiteral("/root/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir roblox(users.filePath(user) + QStringLiteral("/Library/Logs/Roblox"));
        for (const QFileInfo& log :
             roblox.entryInfoList({QStringLiteral("*.log")}, QDir::Files | QDir::NoSymLinks)) {
            if (log.lastModified() >= since) client_logs << log.absoluteFilePath();
        }
    }

    const QString name = QStringLiteral("stud-logs-%1.tar.gz")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    QString target = ask_export_target(
        parent, QCoreApplication::translate("stud::ui::LogExport", "Export Stud's logs"), name,
        QCoreApplication::translate("stud::ui::LogExport", "Archives (*.tar.gz);;All files (*)"));
    if (target.isEmpty()) return {};
    // A bare name typed in the dialog means the archive, not a file with no type.
    if (!target.endsWith(QStringLiteral(".tar.gz")) && !target.endsWith(QStringLiteral(".tgz"))) {
        target += QStringLiteral(".tar.gz");
    }
    QString error;
    if (!write_log_tarball(target, files, &error, client_logs)) {
        QMessageBox::warning(
            parent, QStringLiteral("Stud"),
            QCoreApplication::translate("stud::ui::LogExport", "Could not export the logs: %1").arg(error));
        return {};
    }
    return QStringLiteral("%1 log%2 saved to %3")
        .arg(files.size())
        .arg(files.size() == 1 ? QString() : QStringLiteral("s"), target);
}

QString export_latest_log(QWidget* parent) {
    const QStringList files = session_logs();
    if (nothing_to_export(parent, files)) return {};
    const QString latest = files.first();
    QString target = ask_export_target(
        parent, QCoreApplication::translate("stud::ui::LogExport", "Export the latest log"),
        QFileInfo(latest).fileName(),
        QCoreApplication::translate("stud::ui::LogExport", "Log files (*.log);;All files (*)"));
    if (target.isEmpty()) return {};
    if (!target.endsWith(QStringLiteral(".log"))) target += QStringLiteral(".log");
    if (!copy_scrubbed_log(latest, target)) {
        QMessageBox::warning(parent, QStringLiteral("Stud"),
                             QCoreApplication::translate("stud::ui::LogExport", "Could not write %1.").arg(target));
        return {};
    }
    return QCoreApplication::translate("stud::ui::LogExport", "The latest log saved to %1").arg(target);
}

}  // namespace stud::ui
