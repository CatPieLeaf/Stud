#include "login_keyring.h"
#include "login_encoding.h"

#include <QFile>
#include <QFileDevice>
#include <QSaveFile>

// GLib names a struct field `signals`, which Qt defines as a macro.
#pragma push_macro("signals")
#undef signals
#include <libsecret/secret.h>
#pragma pop_macro("signals")

#include <cstdio>

namespace stud::ui::login {

namespace {

const SecretSchema* schema() {
    static const SecretSchema kSchema = {
        "io.github.catpieleaf.Stud.Login", SECRET_SCHEMA_NONE,
        {{"jar", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}}};
    return &kSchema;
}

QString jar_name(client::Product product) {
    return product == client::Product::Studio ? QStringLiteral("com.Roblox.RobloxStudio.cookies.tsv")
                                              : QStringLiteral("com.roblox.RobloxPlayer.cookies.tsv");
}

QString jar_path(client::Product product) {
    const QString home = client::prefix_home();
    return home.isEmpty() ? QString() : home + QStringLiteral("/Library/Cookies/") + jar_name(product);
}

bool report(GError* error, const char* what) {
    if (error == nullptr) return true;
    std::fprintf(stderr, "stud: keyring %s failed: %s\n", what, error->message);
    g_error_free(error);
    return false;
}

bool store(const QString& name, const QByteArray& jar) {
    GError* error = nullptr;
    const QByteArray key = name.toUtf8();
    const QByteArray encoded = encode_jar(jar);
    const bool saved = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "Stud: Roblox login",
                                                   encoded.constData(), nullptr, &error, "jar", key.constData(), nullptr);
    return report(error, "save") && saved;
}

// Where the login was found or went, and whether it is one. Nothing in it is ever logged.
void say(const char* what, const QByteArray& jar) {
    std::printf("stud: login %s (%s)\n", what, jar.contains("ROBLOSECURITY") ? "signed in" : "signed out");
}

bool write_private(const QString& path, const QByteArray& data) {
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    out.write(data);
    return out.commit();
}

}  // namespace

void restore(client::Product product) {
    const QString path = jar_path(product);
    if (path.isEmpty()) return;
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        // Left on disk by a session that didn't end here, or from before the keyring.
        const QByteArray jar = file.readAll();
        file.close();
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        say("found on disk, as the last session left it", jar);
        if (!jar.isEmpty()) store(jar_name(product), jar);
        return;
    }
    GError* error = nullptr;
    const QByteArray key = jar_name(product).toUtf8();
    gchar* jar = secret_password_lookup_sync(schema(), nullptr, &error, "jar", key.constData(), nullptr);
    if (!report(error, "read")) return;
    if (jar == nullptr) {
        std::printf("stud: login not in the keyring; Roblox starts signed out\n");
        return;
    }
    const QByteArray data = decode_jar(jar);
    secret_password_free(jar);
    if (data.isEmpty()) {
        std::fprintf(stderr, "stud: invalid login data in the keyring\n");
        return;
    }
    if (!write_private(path, data)) {
        std::fprintf(stderr, "stud: could not write the login for Roblox\n");
        return;
    }
    say("read from the keyring", data);
}

void seal(client::Product product) {
    const QString path = jar_path(product);
    if (path.isEmpty()) return;
    QFile file(path);
    // No file is never a sign-out: signing out leaves a file without the login, and the
    // file is only gone once another Stud has already put it in the keyring.
    if (!file.open(QIODevice::ReadOnly)) {
        std::printf("stud: login already put away by another session\n");
        return;
    }
    const QByteArray jar = file.readAll();
    file.close();
    // Only removed once the keyring holds it, so a missing keyring never signs anyone out.
    const bool stored = !jar.isEmpty() && store(jar_name(product), jar);
    if (stored) QFile::remove(path);
    say(stored ? "saved to the keyring" : "left on disk", jar);
}

}  // namespace stud::ui::login
