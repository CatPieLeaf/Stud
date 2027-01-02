// Roblox's settings file: one element read and changed, the rest untouched.

#include "roblox_settings.h"
#include "check.h"
#include "stud/settings.h"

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
    qputenv("XDG_STATE_HOME", data.path().toUtf8());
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
    const auto client = [&](const QByteArray& text) {
        QFile file(data.path() + "/client");
        expect(file.open(QIODevice::WriteOnly) && file.write(text) == text.size(), "the client is made");
        file.close();
        rs::make_player_file(file.fileName());
    };
    client(QByteArray("GlobalBasicSettingsE\0GlobalBasicSettings_\0", 43));
    expect(rs::player_file().isEmpty(), "a client that names no file gets none");
    client(QByteArray("GlobalBasicSettings_x\0GlobalBasicSettings_13.xml\0end", 52));
    expect(rs::player_file() == own && cap_in(own) == "-1", "a first start has a file with the cap");
    rs::fill_default_cap(144);
    client(QByteArray("GlobalBasicSettings_14.xml\0", 27));
    expect(rs::player_file() == own && cap_in(own) == "144", "one that exists is left alone");
    QFile::remove(own);
    QFile::remove(data.path() + "/stud/frame-cap");

    put(other, "60");
    expect(rs::player_file() == other, "a lone file is used, whoever's it is");
    put(own, "120");
    QFile newer(other);
    expect(newer.open(QIODevice::ReadWrite) &&
               newer.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime),
           "the other file is made the newer");
    expect(rs::player_file() == own, "the current user's file is used");

    // Stud's number takes the default's place and follows the screen; one the player chose never changes.
    const auto started = [&](int rate) {
        rs::fill_default_cap(rate);
        return cap_in(own);
    };
    put(own, "9999");
    expect(started(144) == "144", "the 9999 an earlier Stud left is its own");
    put(own, "-1");
    expect(started(0) == "-1", "an unknown rate writes nothing");
    expect(started(144) == "144" && cap_in(other) == "60", "the default becomes the screen's rate");
    expect(rs::cap_shown("144") == 0, "Stud's own number is shown as the default");
    expect(started(60) == "60", "Stud's own number follows the screen");
    put(own, "240");
    expect(started(144) == "240", "a cap chosen in Roblox stays with VSync");
    put(own, "9999");
    expect(started(144) == "9999" && rs::cap_shown("9999") == 9999, "9999 too");
    put(own, "-1");
    started(144);
    rs::keep_chosen_cap();
    expect(started(60) == "144" && rs::cap_shown("144") == 144, "so does one chosen in Stud, Stud's number or not");
    rs::lift_cap();
    expect(cap_in(own) == "9999" && cap_in(other) == "60", "without VSync any cap is lifted");
    put(own, "240");
    rs::lift_cap();
    expect(cap_in(own) == "9999", "at every start");
    expect(started(144) == "144", "with VSync again the screen's rate is back");
    put(own, "60");
    expect(started(144) == "60", "a cap stays when nothing about VSync changed");
    rs::forget_chosen_cap();
    expect(started(144) == "144", "turning VSync on replaces it with the screen's rate");
    put(own, "60");
    expect(started(144) == "60", "one chosen after that stays");

    const auto mode = [](const char* presentation, const char* generation, const char* renderer = "vulkan") {
        stud::config::StudSettings settings;
        settings.presentation = presentation;
        settings.frame_generation = generation;
        settings.renderer = renderer;
        return settings;
    };
    using stud::config::turns_on_vsync;
    expect(turns_on_vsync(mode("immediate", "off"), mode("vsync", "off")), "VSync is turned on");
    expect(turns_on_vsync(mode("immediate", "off"), mode("immediate", "mako")), "frame generation turns it on");
    expect(turns_on_vsync(mode("vsync", "off"), mode("vsync", "mako")), "over VSync too");
    expect(!turns_on_vsync(mode("vsync", "off"), mode("adaptive", "off")), "one kind for the other is no change");
    expect(!turns_on_vsync(mode("vsync", "mako"), mode("vsync", "off")), "nor is frame generation off");
    expect(!turns_on_vsync(mode("vsync", "off", "opengl"), mode("vsync", "mako", "opengl")), "OpenGL generates none");

    expect(rs::cap_stored(0) == "-1" && rs::cap_stored(9999) == "9999", "a cap is stored as it was typed");

    return finish("roblox_settings_test");
}
