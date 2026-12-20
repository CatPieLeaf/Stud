#include "frame_generation.h"

#include "github_mirror.h"
#include "stud/stud_paths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace stud::ui::framegen {
namespace {

const QUrl kMakoReleases(QStringLiteral("https://api.github.com/repos/eugeniosegala/MAKO/releases?per_page=30"));
const QUrl kMakoTags(QStringLiteral("https://data.jsdelivr.com/v1/packages/gh/eugeniosegala/MAKO"));

QString root() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/frame-generation"); }
QString mako_dir() { return root() + QStringLiteral("/mako"); }

QList<int> numbers(const QString& version) {
    QList<int> parts;
    const QString leading = QRegularExpression(QStringLiteral("^v?(\\d+(?:\\.\\d+)*)")).match(version).captured(1);
    for (const QString& part : leading.split(QLatin1Char('.'), Qt::SkipEmptyParts)) parts << part.toInt();
    return parts;
}

}

std::optional<Release> newest(const QByteArray& releases_json) {
    // GitHub lists releases newest first. MAKO's Renderer and its Decky plugin share the
    // repository, so the first release is not necessarily a Renderer one.
    static const QRegularExpression kMakoArchive(QStringLiteral("^MAKO-Renderer-v(\\d[\\d.]*)-linux\\.tar\\.xz$"));
    for (const QJsonValue& value : QJsonDocument::fromJson(releases_json).array()) {
        const QJsonObject release = value.toObject();
        if (release.value(QStringLiteral("draft")).toBool()) continue;
        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        const QUrl page(release.value(QStringLiteral("html_url")).toString());
        if (release.value(QStringLiteral("prerelease")).toBool() || !tag.startsWith(QLatin1String("render-v"))) continue;
        for (const QJsonValue& asset_value : release.value(QStringLiteral("assets")).toArray()) {
            const QJsonObject asset = asset_value.toObject();
            const auto match = kMakoArchive.match(asset.value(QStringLiteral("name")).toString());
            const QString digest = asset.value(QStringLiteral("digest")).toString();
            if (!match.hasMatch() || !digest.startsWith(QLatin1String("sha256:"))) continue;
            return Release{match.captured(1), page,
                           QUrl(asset.value(QStringLiteral("browser_download_url")).toString()),
                           digest.mid(7).toLower().toLatin1()};
        }
    }
    return std::nullopt;
}

std::optional<Release> newest_tag(const QByteArray& jsdelivr_json) {
    // Newest first, like GitHub's list.
    static const QRegularExpression kMakoTag(QStringLiteral("^render-v(\\d+(?:\\.\\d+)*)$"));
    const QString repository = QStringLiteral("eugeniosegala/MAKO");
    for (const QJsonValue& value : QJsonDocument::fromJson(jsdelivr_json).object().value(QStringLiteral("versions")).toArray()) {
        const QString tag = value.toObject().value(QStringLiteral("version")).toString();
        const QUrl page(QStringLiteral("https://github.com/%1/releases/tag/%2").arg(repository, tag));
        const auto match = kMakoTag.match(tag);
        if (!match.hasMatch()) continue;
        const QString version = match.captured(1);
        return Release{version, page,
                       QUrl(QStringLiteral("https://github.com/%1/releases/download/%2/MAKO-Renderer-v%3-linux.tar.xz")
                                .arg(repository, tag, version)),
                       {}};
    }
    return std::nullopt;
}

bool newer(const QString& a, const QString& b) {
    QList<int> x = numbers(a), y = numbers(b);
    while (x.size() < y.size()) x << 0;
    while (y.size() < x.size()) y << 0;
    return x > y;
}

QString mako_launch() {
    const QString launch = mako_dir() + QStringLiteral("/bin/mako-launch");
    return QFileInfo(launch).isExecutable() ? launch : QString();
}

QString mako_icon() {
    const QString icon = mako_dir() + QStringLiteral("/share/icons/hicolor/128x128/apps/io.github.eugeniosegala.mako.png");
    return QFileInfo::exists(icon) ? icon : QString();
}

QString mako_version() {
    if (mako_launch().isEmpty()) return {};
    QFile file(mako_dir() + QStringLiteral("/MAKO-Renderer-version.txt"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

QString openfg_layer() {
    const QString here = QCoreApplication::applicationDirPath();
    for (const QString& dir : {qEnvironmentVariable("APPDIR") + QStringLiteral("/libexec/stud/openfg"),
                               here + QStringLiteral("/../libexec/stud/openfg"),
                               here + QStringLiteral("/../lib/stud/openfg"),
                               // A build tree.
                               here + QStringLiteral("/../openfg/layer")}) {
        if (QFileInfo::exists(dir + QStringLiteral("/layer.json"))) return QDir(dir).absolutePath();
    }
    return {};
}

int target_fps(double refresh) { return qRound(refresh - refresh * refresh / 3600.0); }

void fetch_newest(std::function<void(const std::optional<Release>& release, const QString& error)> done) {
    github::get_either(kMakoReleases, kMakoTags,
                       [done](const QByteArray& body, bool from_jsdelivr, const QString& error) {
                           if (!error.isEmpty()) return done(std::nullopt, error);
                           done(from_jsdelivr ? newest_tag(body) : newest(body), QString());
                       });
}

namespace {

void install_checked(const Release& release, std::function<void(const QString& error)> done);

}

void install_mako(const Release& release, std::function<void(const QString& error)> done) {
    if (!release.sha256.isEmpty()) return install_checked(release, done);
    // jsDelivr's list has no checksums; GitHub's release has one for each asset, and a
    // download without one is never run.
    const QString tag = QStringLiteral("render-v") + release.version;
    const QUrl url(QStringLiteral("https://api.github.com/repos/eugeniosegala/MAKO/releases/tags/") + tag);
    github::get(url, [release, done](const QByteArray& body, const QString& error) {
        const QString name = release.archive.fileName();
        for (const QJsonValue& value : QJsonDocument::fromJson(body).object().value(QStringLiteral("assets")).toArray()) {
            const QJsonObject asset = value.toObject();
            const QString digest = asset.value(QStringLiteral("digest")).toString();
            if (asset.value(QStringLiteral("name")).toString() == name && digest.startsWith(QLatin1String("sha256:"))) {
                Release checked = release;
                checked.sha256 = digest.mid(7).toLower().toLatin1();
                return install_checked(checked, done);
            }
        }
        done(QStringLiteral("GitHub didn't give the checksum of MAKO %1, so it isn't installed%2")
                 .arg(release.version, error.isEmpty() ? QString() : QStringLiteral(": ") + error));
    });
}

namespace {

void install_checked(const Release& release, std::function<void(const QString& error)> done) {
    github::get(release.archive, [release, done](const QByteArray& body, const QString& error) {
        if (!error.isEmpty()) return done(error);
        if (QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex() != release.sha256) {
            return done(QStringLiteral("the download of MAKO %1 does not match the checksum GitHub publishes for it")
                            .arg(release.version));
        }
        QDir().mkpath(root());
        const QString archive = root() + QStringLiteral("/mako.tar.xz");
        const QString staging = root() + QStringLiteral("/mako.partial");
        QDir(staging).removeRecursively();
        QDir().mkpath(staging);
        QFile file(archive);
        if (!file.open(QIODevice::WriteOnly) || file.write(body) != body.size()) {
            return done(QStringLiteral("could not write %1: %2").arg(archive, file.errorString()));
        }
        file.close();

        // Qt reads no .tar.xz; tar and xz are in every host and in the Flatpak runtime.
        auto* tar = new QProcess();
        QObject::connect(tar, &QProcess::finished, tar, [tar, archive, staging, release, done](int code) {
            tar->deleteLater();
            QFile::remove(archive);
            QFile version(staging + QStringLiteral("/MAKO-Renderer-version.txt"));
            const bool whole = code == 0 && QFileInfo(staging + QStringLiteral("/bin/mako-launch")).isExecutable() &&
                               version.open(QIODevice::ReadOnly) &&
                               QString::fromUtf8(version.readAll()).trimmed() == release.version;
            if (!whole) {
                QDir(staging).removeRecursively();
                return done(QStringLiteral("could not unpack MAKO %1: %2")
                                .arg(release.version, QString::fromLocal8Bit(tar->readAllStandardError()).trimmed()));
            }
            QDir(mako_dir()).removeRecursively();
            if (!QDir().rename(staging, mako_dir())) {
                return done(QStringLiteral("could not move MAKO %1 into %2").arg(release.version, mako_dir()));
            }
            done(QString());
        });
        // Without tar there is no finished(), so the start failure ends the install instead.
        QObject::connect(tar, &QProcess::errorOccurred, tar, [tar, archive, staging, done](QProcess::ProcessError failure) {
            if (failure != QProcess::FailedToStart) return;
            tar->deleteLater();
            QFile::remove(archive);
            QDir(staging).removeRecursively();
            done(QStringLiteral("could not run tar to unpack MAKO: %1").arg(tar->errorString()));
        });
        tar->start(QStringLiteral("tar"), {QStringLiteral("-xJf"), archive, QStringLiteral("-C"), staging});
    });
}

}

}
