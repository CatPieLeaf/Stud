// How a location is opened: in cpak a local folder goes to its own xdg-open as
// a plain path (a file:// URL is refused there), everywhere else to the desktop
// handler; links always go to the desktop handler.

#include "open_location.h"
#include "check.h"

#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QString>
#include <QThread>

#include <cstdlib>

namespace {

// A stand-in xdg-open first on PATH that records its arguments and succeeds.
void fake_xdg_open(const QString& dir) {
    QFile file(QDir(dir).filePath(QStringLiteral("xdg-open")));
    check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), "the stand-in xdg-open is written");
    file.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/args\"\n");
    file.close();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

QString recorded_arguments(const QString& dir) {
    QFile file(QDir(dir).filePath(QStringLiteral("args")));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

// The stand-in runs as another process, so its file appears after open_location
// returns: waited for when it must run, and waited out when it must not.
QString xdg_open_arguments(const QString& dir, int wait_ms) {
    QElapsedTimer timer;
    timer.start();
    do {
        const QString arguments = recorded_arguments(dir);
        if (!arguments.isEmpty()) return arguments;
        QThread::msleep(20);
    } while (timer.elapsed() < wait_ms);
    return {};
}

void forget_arguments(const QString& dir) { QFile::remove(QDir(dir).filePath(QStringLiteral("args"))); }

// Long enough for a handler that would run to have run.
constexpr int kSettleMs = 500;

}  // namespace

int main() {
    const QString dir = QDir::temp().filePath(QStringLiteral("stud-open-location-test"));
    QDir(dir).removeRecursively();
    QDir().mkpath(dir);
    const QString target = QDir(dir).filePath(QStringLiteral("customizations"));
    QDir().mkpath(target);

    fake_xdg_open(dir);
    const QByteArray old_path = qgetenv("PATH");
    qputenv("PATH", (dir + QLatin1Char(':') + QString::fromLocal8Bit(old_path)).toLocal8Bit());

    // In cpak: the plain path, which its xdg-open maps to the host's folder.
    qputenv("CPAK_CONTAINER_ID", "test");
    stud::ui::open_location(QUrl::fromLocalFile(target));
    check(xdg_open_arguments(dir, 5000) == target, "cpak opens a folder with its xdg-open and a plain path");

    // Outside cpak the desktop handler decides, and the plain path cpak needs
    // is never what it gets.
    forget_arguments(dir);
    qunsetenv("CPAK_CONTAINER_ID");
    stud::ui::open_location(QUrl::fromLocalFile(target));
    check(xdg_open_arguments(dir, kSettleMs) != target, "outside cpak the folder is not opened as a plain path");

    // A link is never treated as a folder, in cpak or out of it.
    forget_arguments(dir);
    qputenv("CPAK_CONTAINER_ID", "test");
    stud::ui::open_location(QUrl(QStringLiteral("https://github.com/Studstrap/Stud")));
    check(xdg_open_arguments(dir, kSettleMs) != target, "a link does not take the folder's cpak path");

    qputenv("PATH", old_path);
    QDir(dir).removeRecursively();
    std::printf("all open-location checks passed\n");
    return 0;
}
