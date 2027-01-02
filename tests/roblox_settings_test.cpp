// Roblox's settings file: one element read and changed, the rest untouched.

#include "roblox_settings.h"
#include "check.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>

#include <pwd.h>
#include <unistd.h>

namespace rs = stud::ui::roblox_settings;

int main() {
    const QString xml = QStringLiteral(
        "<Properties>\n"
        "\t<bool name=\"CameraYInverted\">false</bool>\n"
        "\t<float name=\"MasterVolume\">0.5</float>\n"
        "\t<float name=\"MasterVolumeStudio\">1</float>\n"
        "</Properties>\n");

    const auto volume = rs::read(xml, QStringLiteral("MasterVolume"));
    expect(volume && volume->first == "float" && volume->second == "0.5", "reads type and value");
    expect(!rs::read(xml, QStringLiteral("Missing")), "an absent element reads as nothing");

    const QString changed = rs::write(xml, QStringLiteral("MasterVolume"), QStringLiteral("0.8"));
    expect(rs::read(changed, QStringLiteral("MasterVolume"))->second == "0.8", "writes the value");
    expect(rs::read(changed, QStringLiteral("MasterVolumeStudio"))->second == "1",
           "a name that starts the same is left alone");
    expect(QString(changed).replace(QStringLiteral("0.8"), QStringLiteral("0.5")) == xml,
           "nothing else changes");
    expect(rs::write(xml, QStringLiteral("Missing"), QStringLiteral("1")) == xml,
           "an absent element is not added");

    // The 9999 an earlier Stud wrote goes; a cap chosen in Roblox's menu, a screen's rate or not, stays.
    const auto restored = [](const char* cap) {
        const QString file = QStringLiteral("<int name=\"FramerateCap\">%1</int>").arg(QLatin1String(cap));
        return rs::read(rs::without_lifted_cap(file), QStringLiteral("FramerateCap"))->second;
    };
    expect(restored("9999") == "-1", "a cap Stud lifted goes back to Roblox's default");
    expect(restored("144") == "144" && restored("240") == "240", "a chosen cap is left alone");
    expect(rs::without_lifted_cap(xml) == xml, "a file without the cap is left alone");

    const auto above = [](const char* cap) {
        const QString file = QStringLiteral("<int name=\"FramerateCap\">%1</int>").arg(QLatin1String(cap));
        return rs::cap_above_screens(file, {60, 144});
    };
    expect(above("250"), "a cap above every screen's rate counts under VSync");
    expect(!above("144") && !above("60") && !above("-1"), "a cap a screen keeps to does not");
    expect(!rs::cap_above_screens(xml, {60}), "a file without the cap has none");

    // Of two users' files the current one's is used, though the other's is newer.
    QTemporaryDir data;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    const auto file_of = [&](const QString& user) {
        const QString dir = data.path() + "/stud/prefix/root/Users/" + user + "/Library/Roblox";
        QDir().mkpath(dir);
        return dir + "/GlobalBasicSettings_13.xml";
    };
    const auto put = [](const QString& path, const char* cap) {
        QFile file(path);
        expect(file.open(QIODevice::WriteOnly), "the file is made");
        file.write(QStringLiteral("<int name=\"FramerateCap\">%1</int>").arg(QLatin1String(cap)).toUtf8());
    };
    const auto cap_in = [](const QString& path) {
        QFile file(path);
        expect(file.open(QIODevice::ReadOnly), "the file is read");
        return rs::read(QString::fromUtf8(file.readAll()), QStringLiteral("FramerateCap"))->second;
    };
    const QString other = file_of("anon"), own = file_of(QString::fromLocal8Bit(::getpwuid(::geteuid())->pw_name));
    put(other, "60");
    expect(rs::player_file() == other, "a lone file is used, whoever's it is");
    put(own, "120");
    QFile newer(other);
    expect(newer.open(QIODevice::ReadWrite) &&
               newer.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime),
           "the other file is made the newer");
    expect(rs::player_file() == own, "the current user's file is used");

    // A mode without VSync lifts Roblox's default only, and the default is back with VSync.
    rs::lift_default_cap();
    expect(cap_in(own) == "120", "a chosen cap is never lifted");
    put(own, "-1");
    rs::lift_default_cap();
    expect(cap_in(own) == "9999" && cap_in(other) == "60", "Roblox's default is lifted, in the file it reads");
    rs::drop_lifted_cap();
    expect(cap_in(own) == "-1", "the default is back");

    for (const int cap : {0, 60, 240, 300, 99999}) {
        expect(rs::cap_shown(rs::cap_stored(cap)) == cap, "a cap set in Stud is shown as it was set");
    }
    expect(rs::cap_stored(0) == "-1" && rs::cap_shown("9999") == 0, "the default, lifted or not, is shown as such");
    put(own, rs::cap_stored(9999).toLatin1().constData());
    rs::drop_lifted_cap();
    expect(cap_in(own) == "10000", "a cap of 9999 set in Stud is not taken for a lifted default");

    return finish("roblox_settings_test");
}
