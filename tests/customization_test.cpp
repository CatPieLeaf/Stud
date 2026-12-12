// What earlier customizations left in a client is undone: replaced files come back,
// added ones go, and a clean client is left alone.
#include "customization.h"
#include "check.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdio>
#include <string>

namespace {

void write(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(data);
}

QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <scratch-dir>\n", argv[0]);
        return 1;
    }
    const std::string dir = argv[1];
    fresh_dir(dir);
    const QString root = QString::fromStdString(dir);

    stud::ui::client::Build build;
    build.app = root + "/client/version-x/RobloxPlayer.app";
    const QString res = build.app + "/Contents/Resources";
    const QString state = root + "/client/version-x/.stud-customizations";

    // As an earlier Stud left it: one file replaced (its original kept), one added.
    write(res + "/content/sounds/ouch.ogg", "modded ouch");
    write(state + "/originals/content/sounds/ouch.ogg", "original ouch");
    write(res + "/content/textures/new.png", "an added texture");
    write(res + "/content/untouched.txt", "Roblox's own");
    write(state + "/manifest", "content/sounds/ouch.ogg\ncontent/textures/new.png");

    stud::ui::customization::restore(build);
    check(read(res + "/content/sounds/ouch.ogg") == "original ouch", "a replaced file is put back");
    check(!QFileInfo::exists(res + "/content/textures/new.png"), "an added file is removed");
    check(read(res + "/content/untouched.txt") == "Roblox's own", "a file never touched stays");
    check(!QFileInfo::exists(state), "nothing of the customizations is left");

    // Again, on a clean client: nothing changes.
    stud::ui::customization::restore(build);
    check(read(res + "/content/sounds/ouch.ogg") == "original ouch", "restoring a clean client changes nothing");
    return finish("customization restore");
}
