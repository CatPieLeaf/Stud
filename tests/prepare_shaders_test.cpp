// Preparing shaders runs once per Rosemary and graphics settings, and again after a failure.

#include "check.h"
#include "mac_client.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QTemporaryDir>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    check(dir.isValid(), "a scratch directory");
    const QString rosemary = dir.filePath("rosemary");
    const QString runs = dir.filePath("runs");
    QFile script(rosemary);
    check(script.open(QIODevice::WriteOnly), "the stand-in for Rosemary");
    script.write("#!/bin/sh\necho \"$1 $2\" >> \"$RUNS\"\nexit $RESULT\n");
    script.close();
    script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    stud::ui::client::Build build;
    build.app = dir.filePath("version-1/RobloxPlayer.app");
    QDir().mkpath(build.app);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("RUNS", runs);
    const auto prepare = [&](const char* result, const QString& settings) {
        env.insert("RESULT", result);
        stud::ui::client::prepare_shaders(rosemary, build, env, settings, {});
        QFile file(runs);
        return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
    };
    check(prepare("1", "gpu 0") == 1, "the first launch prepares them");
    check(prepare("0", "gpu 0") == 2, "a failure is tried again at the next launch");
    check(prepare("0", "gpu 0") == 2, "a success is not repeated");
    check(prepare("0", "gpu 1") == 3, "another GPU prepares its own");
    std::printf("all shader preparation checks passed\n");
    return 0;
}
