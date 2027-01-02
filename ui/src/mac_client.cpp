#include "mac_client.h"

#include "code_signature.h"

#include "stud/stud_paths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <limits>
#include <vector>

#include <miniz.h>
#include <miniz_zip.h>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace stud::ui::client {
namespace {

bool g_cancelled = false;
QPointer<QNetworkReply> g_reply;
QPointer<QProcess> g_process;

constexpr const char* kVersionHosts[] = {
    "https://clientsettingscdn.roblox.com",
    "https://clientsettings.roblox.com",
};
// Tried in order.
constexpr const char* kSetupHosts[] = {
    "https://setup.rbxcdn.com",
    "https://setup-aws.rbxcdn.com",
    "https://setup-ak.rbxcdn.com",
};
struct ProductInfo {
    const char* binary_type;  // client-version/<this>
    const char* zip;          // <upload>-<this>
    const char* app;          // the bundle inside the zip
    const char* executable;   // Contents/MacOS/<this>
    const char* directory;    // under Stud's data directory
    const char* identifier;   // what Roblox signs its executable as
};

const ProductInfo& info(Product product) {
    static const ProductInfo kPlayer{"MacPlayer", "RobloxPlayer.zip", "RobloxPlayer.app",
                                     "RobloxPlayer", "client", "com.roblox.RobloxPlayer"};
    static const ProductInfo kStudio{"MacStudio", "RobloxStudioApp.zip", "RobloxStudio.app",
                                     "RobloxStudio", "studio", "com.Roblox.RobloxStudio"};
    return product == Product::Studio ? kStudio : kPlayer;
}

QString current_marker(Product product) { return clients_dir(product) + QStringLiteral("/current"); }

// The build's code manifest, written beside the bundle when it is unpacked.
QString integrity_file(Product product, const QString& upload) {
    return clients_dir(product) + "/" + upload + QStringLiteral("/.stud-integrity");
}

enum class Integrity { Intact, Changed, Unknown };

// Unknown for builds installed before Stud kept a manifest.
Integrity check_integrity(Product product, const Build& build) {
    QFile recorded(integrity_file(product, build.upload));
    if (!recorded.open(QIODevice::ReadOnly)) return Integrity::Unknown;
    return recorded.readAll() == code_manifest(build.app) ? Integrity::Intact : Integrity::Changed;
}

QNetworkRequest request_for(const QString& url) {
    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("User-Agent", "Stud/" STUD_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    return request;
}

// Empty when Roblox doesn't answer.
std::pair<QString, QString> served_build(Product product, const QString& channel) {
    QNetworkAccessManager net;
    for (const char* host : kVersionHosts) {
        if (g_cancelled) break;
        QString url = QStringLiteral("%1/v2/client-version/%2")
                          .arg(QString::fromLatin1(host), QString::fromLatin1(info(product).binary_type));
        if (!channel.isEmpty()) url += QStringLiteral("/channel/") + channel;
        QNetworkRequest request = request_for(url);
        request.setTransferTimeout(10000);
        QNetworkReply* reply = net.get(request);
        g_reply = reply;
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) continue;
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        const QString upload = json.value(QStringLiteral("clientVersionUpload")).toString();
        const QString version = json.value(QStringLiteral("version")).toString();
        // Stud deletes folders by this name, so accept only Roblox's format.
        static const QRegularExpression upload_name(QStringLiteral("^version-[0-9a-fA-F]+$"));
        if (upload_name.match(upload).hasMatch()) return {upload, version};
    }
    return {};
}

// The bytes free in `dir`; no limit where that can't be told.
qint64 room_in(const QString& dir) {
    const QStorageInfo disk(dir);
    return disk.isValid() ? disk.bytesAvailable() : std::numeric_limits<qint64>::max();
}

// `needed` bytes did not fit where there were `free`.
QString no_room(const QString& product, qint64 needed, qint64 free) {
    return QCoreApplication::translate("stud::ui::client",
                                       "There is not enough storage for %1. It needs %2, and %3 is free.")
        .arg(product, QLocale().formattedDataSize(needed), QLocale().formattedDataSize(free));
}

// Sets `shortfall` to the download's size when the disk can't hold it.
bool download(const QString& url, const QString& path, const Progress& progress,
              const QString& what, qint64* shortfall) {
    if (g_cancelled) return false;
    QNetworkAccessManager net;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    QNetworkRequest request = request_for(url);
    // Times out a stall, not a slow transfer.
    request.setTransferTimeout(30000);
    QNetworkReply* reply = net.get(request);
    g_reply = reply;
    bool write_failed = false;
    QObject::connect(reply, &QNetworkReply::readyRead, reply, [&]() {
        if (file.write(reply->readAll()) < 0) write_failed = true;
    });
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                     [&](qint64 received, qint64 total) {
                         if (total - received > room_in(QFileInfo(path).path())) {
                             *shortfall = total;
                             reply->abort();
                             return;
                         }
                         if (!progress) return;
                         progress(what, total > 0 ? static_cast<int>(received * 100 / total) : -1);
                     });
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    reply->deleteLater();
    if (g_cancelled || reply->error() != QNetworkReply::NoError || write_failed) {
        std::fprintf(stderr, "stud: download of %s failed: %s\n", qPrintable(url),
                     qPrintable(*shortfall > 0 ? QStringLiteral("the disk has no room for its %1 bytes").arg(*shortfall)
                                : write_failed ? file.errorString()
                                               : reply->errorString()));
        file.cancelWriting();
        return false;
    }
    file.write(reply->readAll());
    return file.commit();
}

// Why an entry could not be written, from the errno its call left.
QString write_failure(int code) {
    if (code == ENOSPC || code == EDQUOT)
        return QCoreApplication::translate("stud::ui::client", "there is not enough free space on the disk");
    return qt_error_string(code);
}

// What the files in a zip take once unpacked.
qint64 zip_contents_size(const QString& zip_path) {
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, QFile::encodeName(zip_path).constData(), 0)) return 0;
    qint64 size = 0;
    mz_zip_archive_file_stat stat;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); ++i) {
        if (mz_zip_reader_file_stat(&zip, i, &stat)) size += qint64(stat.m_uncomp_size);
    }
    mz_zip_reader_end(&zip);
    return size;
}

}  // namespace

// Every entry and symlink target must stay inside `dir`; symlinks (Studio's
// frameworks) are made last so nothing is written through one. Permission bits
// are kept for the executables.
bool extract_zip(const QString& zip_path, const QString& dir, QString* error,
                 const std::function<void(int percent)>& step) {
    mz_zip_archive zip{};
    const QByteArray zip_name = QFile::encodeName(zip_path);
    if (!mz_zip_reader_init_file(&zip, zip_name.constData(), 0)) {
        *error = QCoreApplication::translate("stud::ui::client", "the download is not a readable zip");
        return false;
    }
    const QString root = QDir(dir).absolutePath() + QLatin1Char('/');
    const auto inside = [&root](const QString& path) {
        return (QDir::cleanPath(path) + QLatin1Char('/')).startsWith(root);
    };
    std::vector<std::pair<QString, QByteArray>> links;
    bool ok = true;
    const auto damaged = [&](const QString& name) {
        std::fprintf(stderr, "stud: unpacking %s failed: %s\n", qPrintable(name),
                     mz_zip_get_error_string(mz_zip_peek_last_error(&zip)));
        *error = QCoreApplication::translate("stud::ui::client", "the download is damaged");
        ok = false;
    };
    const auto unwritten = [&](const QString& name, int code) {
        std::fprintf(stderr, "stud: writing %s failed: %s\n", qPrintable(name), std::strerror(code));
        *error = write_failure(code);
        ok = false;
    };
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    int shown = -1;
    for (mz_uint i = 0; i < count && ok; ++i) {
        // Keeps Cancel responsive mid-unpack.
        QCoreApplication::processEvents();
        if (g_cancelled) {
            *error = QCoreApplication::translate("stud::ui::client", "cancelled");
            ok = false;
            break;
        }
        if (const int percent = static_cast<int>(qint64(i) * 100 / count); step && percent != shown) {
            shown = percent;
            step(percent);
        }
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) {
            damaged(QStringLiteral("entry %1").arg(i));
            break;
        }
        const QString name = QString::fromUtf8(stat.m_filename);
        const QString target = QDir::cleanPath(root + name);
        if (name.startsWith(QLatin1Char('/')) || !inside(target)) {
            *error = QCoreApplication::translate("stud::ui::client", "the download names a path outside its folder");
            ok = false;
            break;
        }
        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            if (!QDir().mkpath(target)) unwritten(name, errno);
            continue;
        }
        if (S_ISLNK(stat.m_external_attr >> 16)) {
            size_t size = 0;
            void* data = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
            if (data == nullptr) {
                damaged(name);
                break;
            }
            const QByteArray link_target(static_cast<const char*>(data), qsizetype(size));
            mz_free(data);
            const QString resolved =
                QFileInfo(target).absolutePath() + QLatin1Char('/') + QString::fromUtf8(link_target);
            if (link_target.isEmpty() || link_target.startsWith('/') || !inside(resolved)) {
                *error = QCoreApplication::translate("stud::ui::client", "the download links to a path outside its folder");
                ok = false;
                break;
            }
            links.emplace_back(target, link_target);
            continue;
        }
        if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
            unwritten(name, errno);
            break;
        }
        const QByteArray target_name = QFile::encodeName(target);
        if (!mz_zip_reader_extract_to_file(&zip, i, target_name.constData(), 0)) {
            const int code = errno;
            const mz_zip_error reason = mz_zip_peek_last_error(&zip);
            if (reason == MZ_ZIP_FILE_OPEN_FAILED || reason == MZ_ZIP_WRITE_CALLBACK_FAILED ||
                reason == MZ_ZIP_FILE_CLOSE_FAILED) {
                unwritten(name, code);
            } else {
                damaged(name);
            }
            break;
        }
        const mode_t mode = (stat.m_external_attr >> 16) & 0777;
        if (mode != 0) ::chmod(target_name.constData(), mode);
    }
    mz_zip_reader_end(&zip);
    for (const auto& [path, link_target] : links) {
        if (!ok) break;
        QDir().mkpath(QFileInfo(path).absolutePath());
        const QByteArray path_name = QFile::encodeName(path);
        ::unlink(path_name.constData());
        if (::symlink(link_target.constData(), path_name.constData()) == 0) continue;
        const int code = errno;
        unwritten(path.mid(root.size()), code);
        // What Linux answers on exFAT and FAT.
        if (code == EPERM || code == EOPNOTSUPP)
            *error = QCoreApplication::translate("stud::ui::client", "the disk's file system has no symbolic links");
    }
    return ok;
}

namespace {

// Also removes what a failed install left.
void remove_other_builds(Product product, const QString& keep) {
    QDir dir(clients_dir(product));
    for (const QString& name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name != keep) QDir(dir.filePath(name)).removeRecursively();
    }
}

}  // namespace

QString display_name(Product product) {
    return product == Product::Studio ? QStringLiteral("Roblox Studio") : QStringLiteral("Roblox Player");
}

QString clients_dir(Product product) {
    return QString::fromStdString(stud::paths::data_dir()) + "/" + info(product).directory;
}

QString prefix_dir() { return QString::fromStdString(stud::paths::data_dir()) + "/prefix"; }

QString prefix_home() {
    const QDir users(prefix_dir() + QStringLiteral("/root/Users"));
    // Rosemary names the user as the system does, and only then as $USER does.
    const passwd* entry = ::getpwuid(::geteuid());
    for (const QString& self : {entry != nullptr ? QString::fromLocal8Bit(entry->pw_name) : QString(),
                                qEnvironmentVariable("USER")}) {
        if (!self.isEmpty() && users.exists(self)) return users.filePath(self);
    }
    for (const QString& name : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name != QLatin1String("Shared")) return users.filePath(name);
    }
    return {};
}

bool forget_stale_update_check(const Build& build) {
    const QString home = prefix_home();
    if (home.isEmpty()) return false;
    const QString path = home + QStringLiteral("/Library/Roblox/LocalStorage/appStorage.json");
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return false;
    QJsonObject storage = QJsonDocument::fromJson(in.readAll()).object();
    in.close();
    const QString payload = storage.value(QStringLiteral("UpdateControllerCacheJsonPayload")).toString();
    if (payload.isEmpty()) return false;
    const QString cached =
        QJsonDocument::fromJson(payload.toUtf8()).object().value(QStringLiteral("clientVersionUpload")).toString();
    if (cached == build.upload) return false;
    for (const char* key : {"UpdateControllerCacheJsonPayload", "UpdateControllerCacheTimestamp",
                            "UpdateControllerCacheChannel"}) {
        storage.remove(QLatin1String(key));
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(storage).toJson(QJsonDocument::Compact));
    return out.commit();
}

std::optional<Build> installed(Product product) {
    QFile marker(current_marker(product));
    if (!marker.open(QIODevice::ReadOnly | QIODevice::Text)) return std::nullopt;
    const QStringList lines = QString::fromUtf8(marker.readAll()).split('\n', Qt::SkipEmptyParts);
    if (lines.isEmpty()) return std::nullopt;
    Build build;
    build.upload = lines.at(0).trimmed();
    build.version = lines.size() > 1 ? lines.at(1).trimmed() : QString();
    build.app = clients_dir(product) + "/" + build.upload + "/" + info(product).app;
    if (!QFileInfo(build.app + "/Contents/MacOS/" + info(product).executable).isExecutable()) {
        return std::nullopt;
    }
    return build;
}

std::optional<Build> ensure_current(Product product, const Progress& progress, QString* error) {
    const QString name = display_name(product);
    const std::optional<Build> have = installed(product);
    // A modified client is downloaded again, as is one with no manifest when
    // Roblox is reachable.
    const Integrity integrity = have ? check_integrity(product, *have) : Integrity::Intact;
    if (integrity == Integrity::Changed) {
        std::fprintf(stderr, "stud: %s %s was changed since it was installed\n", qPrintable(name),
                     qPrintable(have->upload));
    }
    if (progress) progress(QCoreApplication::translate("stud::ui::client", "Checking for %1 updates").arg(name), -1);
    // The channel Roblox put this account on; production when none.
    const QString channel = assigned_channel(prefix_dir() + QStringLiteral("/root"), product);
    if (!channel.isEmpty()) {
        std::printf("stud: Roblox has this account on the %s channel\n", qPrintable(channel));
    }
    const auto [upload, version] = served_build(product, channel);
    if (g_cancelled) {
        *error = QCoreApplication::translate("stud::ui::client", "Cancelled.");
        return std::nullopt;
    }
    if (upload.isEmpty()) {
        // Offline: run what's installed unless it was modified.
        if (have && integrity != Integrity::Changed) return have;
        *error = have ? QCoreApplication::translate("stud::ui::client",
                                                     "%1 was changed since it was installed, and Roblox "
                                                     "could not be reached to download it again.")
                            .arg(name)
                      : QCoreApplication::translate("stud::ui::client", "Could not reach Roblox to download %1.").arg(name);
        return std::nullopt;
    }
    if (have && have->upload == upload && integrity == Integrity::Intact) return have;

    QDir().mkpath(clients_dir(product));
    // Leftovers from a download that was stopped midway.
    QDir clients(clients_dir(product));
    for (const QString& stale : clients.entryList({QStringLiteral("*.zip*")}, QDir::Files | QDir::Hidden)) {
        clients.remove(stale);
    }
    for (const QString& stale : clients.entryList({QStringLiteral("*.partial")}, QDir::Dirs)) {
        QDir(clients.filePath(stale)).removeRecursively();
    }
    const QString zip_path = clients_dir(product) + "/" + upload + ".zip";
    const QString what = have
                             ? QCoreApplication::translate("stud::ui::client", "Updating %1 to %2").arg(name, version)
                             : QCoreApplication::translate("stud::ui::client", "Downloading %1 %2").arg(name, version);
    const qint64 free = room_in(clients_dir(product));
    qint64 shortfall = 0;
    bool fetched = false;
    for (const char* host : kSetupHosts) {
        const QString url =
            QStringLiteral("%1/%4mac/%2-%3")
                .arg(QString::fromLatin1(host), upload, QString::fromLatin1(info(product).zip),
                     channel.isEmpty() ? QString() : QStringLiteral("channel/common/"));
        if (download(url, zip_path, progress, what, &shortfall)) {
            fetched = true;
            break;
        }
        if (g_cancelled || shortfall > 0) break;
    }
    if (!fetched) {
        QFile::remove(zip_path);
        if (g_cancelled) {
            *error = QCoreApplication::translate("stud::ui::client", "Cancelled.");
            return std::nullopt;
        }
        if (have && integrity != Integrity::Changed) return have;
        *error = shortfall > 0
                     ? no_room(name, shortfall, free)
                     : QCoreApplication::translate("stud::ui::client", "Could not download %1.").arg(name);
        return std::nullopt;
    }

    const QString unpacking = QCoreApplication::translate("stud::ui::client", "Unpacking %1 %2").arg(name, version);
    if (progress) progress(unpacking, 0);
    const QString staging = clients_dir(product) + "/" + upload + ".partial";
    QDir(staging).removeRecursively();
    const qint64 unpacked_size = zip_contents_size(zip_path);
    const qint64 left = room_in(clients_dir(product));
    QString extract_error;
    const bool unpacked = extract_zip(zip_path, staging, &extract_error, [&](int percent) {
        if (progress) progress(unpacking, percent);
    });
    QFile::remove(zip_path);
    const QString final_dir = clients_dir(product) + "/" + upload;
    bool in_place = unpacked &&
                    QFileInfo(staging + "/" + info(product).app + "/Contents/MacOS/" +
                              info(product).executable)
                        .exists();
    // Verify the signature and every sealed file before replacing anything: this
    // is the only moment the bundle is untouched by FFlags and customizations.
    if (in_place) {
        const QString unsigned_reason =
            codesign::verify_app(staging + "/" + info(product).app, QString::fromLatin1(info(product).identifier));
        if (!unsigned_reason.isEmpty()) {
            std::printf("stud: the downloaded %s failed Roblox's signature check: %s\n", qPrintable(name),
                        qPrintable(unsigned_reason));
            extract_error = QStringLiteral("it failed Roblox's signature check (%1)").arg(unsigned_reason);
            in_place = false;
        }
    }
    if (in_place) {
        QDir(final_dir).removeRecursively();
        in_place = QDir().rename(staging, final_dir);
    }
    if (!in_place) {
        QDir(staging).removeRecursively();
        if (g_cancelled) {
            *error = QCoreApplication::translate("stud::ui::client", "Cancelled.");
            return std::nullopt;
        }
        if (have && integrity != Integrity::Changed) return have;
        if (extract_error == write_failure(ENOSPC) && left < unpacked_size) {
            *error = no_room(name, unpacked_size, left);
            return std::nullopt;
        }
        *error = QCoreApplication::translate("stud::ui::client", "Could not unpack %1: %2")
                     .arg(name)
                     .arg(extract_error.isEmpty()
                              ? QCoreApplication::translate("stud::ui::client", "unexpected layout")
                              : extract_error);
        return std::nullopt;
    }

    QSaveFile record(integrity_file(product, upload));
    if (!record.open(QIODevice::WriteOnly) ||
        record.write(code_manifest(final_dir + "/" + info(product).app)) < 0 || !record.commit()) {
        *error = QCoreApplication::translate("stud::ui::client", "Could not record the installed %1.").arg(name);
        return std::nullopt;
    }
    QSaveFile marker(current_marker(product));
    if (!marker.open(QIODevice::WriteOnly) ||
        marker.write((upload + "\n" + version + "\n").toUtf8()) < 0 || !marker.commit()) {
        *error = QCoreApplication::translate("stud::ui::client", "Could not record the installed %1.").arg(name);
        return std::nullopt;
    }
    remove_other_builds(product, upload);
    std::printf("stud: %s %s (%s) installed\n", qPrintable(name), qPrintable(version),
                qPrintable(upload));
    return installed(product);
}

QByteArray code_manifest(const QString& app) {
    const QString contents = app + QStringLiteral("/Contents");
    QStringList files;
    for (const QString& root : {contents + QStringLiteral("/MacOS"), contents + QStringLiteral("/_CodeSignature")}) {
        QDirIterator it(root, QDir::Files | QDir::System | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) files << it.next();
    }
    if (files.isEmpty()) return {};
    files << contents + QStringLiteral("/Info.plist");
    const QString settings = contents + QStringLiteral("/MacOS/ClientSettings/");
    QStringList lines;
    for (const QString& file : files) {
        if (file.startsWith(settings)) continue;
        const QFileInfo fi(file);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (fi.isSymLink()) {
            hash.addData(QFile::encodeName(fi.symLinkTarget()));
        } else {
            QFile in(file);
            if (!in.open(QIODevice::ReadOnly) || !hash.addData(&in)) continue;
        }
        lines << QString::fromLatin1(hash.result().toHex()) + QStringLiteral("  ") +
                     file.mid(app.size() + 1);
    }
    lines.sort();
    return (lines.join('\n') + '\n').toUtf8();
}

QString find_rosemary() {
#ifdef STUD_FOREIGN_ROSEMARY
    if (const QString forced = qEnvironmentVariable(STUD_FOREIGN_ROSEMARY); !forced.isEmpty()) return forced;
#endif
    const QString appdir = qEnvironmentVariable("APPDIR");
    const QString here = QCoreApplication::applicationDirPath();
    for (const QString& candidate :
         {appdir.isEmpty() ? QString() : appdir + "/libexec/stud/rosemary",
          // Arch has no libexec.
          here + "/../libexec/stud/rosemary", here + "/../lib/stud/rosemary",
          here + "/../rosemary/rosemary"}) {
        if (!candidate.isEmpty() && QFileInfo(candidate).isExecutable()) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }
    return {};
}

namespace {

// Runs `rosemary prefix <action>` on Stud's prefix, cancellable like a download.
// Runs Rosemary to its end with the interface still answering, so cancel() can stop it.
bool run_rosemary(const QString& rosemary, const QStringList& args, const QProcessEnvironment& env) {
    QProcess command;
    g_process = &command;
    command.setProgram(rosemary);
    command.setArguments(args);
    command.setProcessEnvironment(env);
    command.setStandardInputFile(QProcess::nullDevice());
    command.setProcessChannelMode(QProcess::ForwardedChannels);
    QEventLoop loop;
    QObject::connect(&command, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&command, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
    command.start();
    loop.exec();
    if (g_cancelled) command.waitForFinished();
    g_process = nullptr;
    return command.exitStatus() == QProcess::NormalExit && command.exitCode() == 0;
}

bool run_prefix_command(const QString& rosemary, const QString& action) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("ROSEMARY_PREFIX_SETUP"), QStringLiteral("download"));
    return run_rosemary(rosemary, {QStringLiteral("prefix"), action, prefix_dir()}, env);
}

}  // namespace

bool ensure_prefix(const QString& rosemary, const Progress& progress, QString* error) {
    if (g_cancelled) {
        *error = QCoreApplication::translate("stud::ui::client", "Cancelled.");
        return false;
    }
    if (QFileInfo(prefix_dir() + "/root").isDir()) {
        // Rosemary moves a prefix it was not named to onto the macOS base it
        // pins by itself, but leaves a named one, such as Stud's, to its owner.
        if (!run_prefix_command(rosemary, QStringLiteral("update")) && !g_cancelled) {
            std::fprintf(stderr, "stud: rosemary prefix update failed; keeping the current base\n");
        }
        return true;
    }
    if (progress) progress(QCoreApplication::translate("stud::ui::client", "Setting up the macOS environment"), -1);
    const bool created = run_prefix_command(rosemary, QStringLiteral("create"));
    if (g_cancelled) {
        // A half-made prefix would pass for a whole one next time.
        QDir(prefix_dir()).removeRecursively();
        *error = QCoreApplication::translate("stud::ui::client", "Cancelled.");
        return false;
    }
    if (!created || !QFileInfo(prefix_dir() + "/root").isDir()) {
        *error = QCoreApplication::translate("stud::ui::client",
                                             "Could not set up the macOS environment (rosemary prefix create "
                                             "failed; the log has its output).");
        return false;
    }
    return true;
}

QString executable(const Build& build) {
    QFile plist(build.app + QStringLiteral("/Contents/Info.plist"));
    if (!plist.open(QIODevice::ReadOnly)) return {};
    static const QRegularExpression name(
        QStringLiteral("<key>CFBundleExecutable</key>\\s*<string>([^<]+)</string>"));
    const QRegularExpressionMatch match = name.match(QString::fromUtf8(plist.readAll()));
    if (!match.hasMatch()) return {};
    const QString path = build.app + QStringLiteral("/Contents/MacOS/") + match.captured(1);
    return QFileInfo(path).isFile() ? path : QString();
}

void prepare_shaders(const QString& rosemary, const Build& build, const QProcessEnvironment& env,
                     const QString& settings, const Progress& progress) {
    if (g_cancelled) return;
    const QFileInfo binary(rosemary);
    const QByteArray key = QStringLiteral("%1 %2 %3")
                               .arg(binary.size())
                               .arg(binary.lastModified().toSecsSinceEpoch())
                               .arg(settings)
                               .toUtf8();
    // Beside the app, so it goes when that build does.
    const QString path = QFileInfo(build.app).path() + QStringLiteral("/shaders-ready");
    if (QFile done(path); done.open(QIODevice::ReadOnly) && done.readAll() == key) return;
    if (progress) progress(QCoreApplication::translate("stud::ui::client", "Preparing shaders"), -1);
    if (!run_rosemary(rosemary, {QStringLiteral("shaders"), build.app}, env)) {
        if (!g_cancelled) std::fprintf(stderr, "stud: shaders were not prepared; Roblox prepares them as it plays\n");
        return;
    }
    QSaveFile done(path);
    if (done.open(QIODevice::WriteOnly) && done.write(key) == key.size()) done.commit();
}

bool write_app_settings(const Build& build, const QJsonObject& flags, QString* error) {
    const QString dir = build.app + "/Contents/MacOS/ClientSettings";
    QDir().mkpath(dir);
    QSaveFile file(dir + "/ClientAppSettings.json");
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument(flags).toJson(QJsonDocument::Indented)) < 0 || !file.commit()) {
        *error = QCoreApplication::translate("stud::ui::client", "Could not write ClientAppSettings.json.");
        return false;
    }
    return true;
}

void cancel() {
    g_cancelled = true;
    if (g_reply) g_reply->abort();
    if (g_process) g_process->kill();
}

bool cancelled() { return g_cancelled; }

QString assigned_channel(const QString& root, Product product) {
    static const QRegularExpression saved(
        QStringLiteral(R"(<key>www\.roblox\.com</key>\s*<string>([^<]*)</string>)"));
    const QString plist = QStringLiteral("/Library/Preferences/com.roblox.%1Channel.plist")
                              .arg(product == Product::Studio ? QStringLiteral("RobloxStudio")
                                                              : QStringLiteral("RobloxPlayer"));
    const QDir users(root + QStringLiteral("/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile in(users.filePath(user) + plist);
        if (!in.open(QIODevice::ReadOnly)) continue;
        const QString channel = saved.match(QString::fromUtf8(in.readAll())).captured(1).trimmed();
        if (channel.isEmpty() || channel.compare(QLatin1String("production"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        // Used in a path and a download URL, so only a plain channel name.
        static const QRegularExpression channel_name(QStringLiteral("^[A-Za-z0-9_-]+$"));
        if (!channel_name.match(channel).hasMatch()) continue;
        return channel;
    }
    return {};
}

QStringList remove_installer_leftovers(const QString& root) {
    QStringList removed;
    const QDir users(root + QStringLiteral("/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir roblox(users.filePath(user) + QStringLiteral("/Library/Roblox"));
        for (const QString& zip : roblox.entryList({QStringLiteral("*.zip")}, QDir::Files)) {
            if (roblox.remove(zip)) removed << roblox.filePath(zip);
        }
        for (const QString& app : roblox.entryList({QStringLiteral("*.app")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (QDir(roblox.filePath(app)).removeRecursively()) removed << roblox.filePath(app);
        }
    }
    return removed;
}

}  // namespace stud::ui::client
