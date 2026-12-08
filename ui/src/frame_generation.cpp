#include "frame_generation.h"

#include "github_mirror.h"
#include "stud/stud_paths.h"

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
const QUrl kOpenFgReleases(QStringLiteral("https://api.github.com/repos/sky-is-green/openfg/releases?per_page=30"));
const QUrl kMakoTags(QStringLiteral("https://data.jsdelivr.com/v1/packages/gh/eugeniosegala/MAKO"));
const QUrl kOpenFgTags(QStringLiteral("https://data.jsdelivr.com/v1/packages/gh/sky-is-green/openfg"));

QString root() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/frame-generation"); }
QString mako_dir() { return root() + QStringLiteral("/mako"); }

QList<int> numbers(const QString& version) {
    QList<int> parts;
    const QString leading = QRegularExpression(QStringLiteral("^v?(\\d+(?:\\.\\d+)*)")).match(version).captured(1);
    for (const QString& part : leading.split(QLatin1Char('.'), Qt::SkipEmptyParts)) parts << part.toInt();
    return parts;
}

}

std::optional<Release> newest(Tool tool, const QByteArray& releases_json) {
    // GitHub lists releases newest first. MAKO's Renderer and its Decky plugin share the
    // repository, so the first release is not necessarily a Renderer one.
    static const QRegularExpression kMakoArchive(QStringLiteral("^MAKO-Renderer-v(\\d[\\d.]*)-linux\\.tar\\.xz$"));
    for (const QJsonValue& value : QJsonDocument::fromJson(releases_json).array()) {
        const QJsonObject release = value.toObject();
        if (release.value(QStringLiteral("draft")).toBool()) continue;
        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        const QUrl page(release.value(QStringLiteral("html_url")).toString());
        if (tool == Tool::OpenFg) {
            if (numbers(tag).isEmpty()) continue;
            return Release{tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag, page, {}, {}};
        }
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

std::optional<Release> newest_tag(Tool tool, const QByteArray& jsdelivr_json) {
    // Newest first, like GitHub's list.
    static const QRegularExpression kMakoTag(QStringLiteral("^render-v(\\d+(?:\\.\\d+)*)$"));
    const QString repository = tool == Tool::Mako ? QStringLiteral("eugeniosegala/MAKO") : QStringLiteral("sky-is-green/openfg");
    for (const QJsonValue& value : QJsonDocument::fromJson(jsdelivr_json).object().value(QStringLiteral("versions")).toArray()) {
        const QString tag = value.toObject().value(QStringLiteral("version")).toString();
        const QUrl page(QStringLiteral("https://github.com/%1/releases/tag/%2").arg(repository, tag));
        if (tool == Tool::OpenFg) {
            if (numbers(tag).isEmpty()) continue;
            return Release{tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag, page, {}, {}};
        }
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

QString installed_version(Tool tool) {
    if (tool == Tool::Mako) {
        if (mako_launch().isEmpty()) return {};
        QFile file(mako_dir() + QStringLiteral("/MAKO-Renderer-version.txt"));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
    }
    // Where the Vulkan loader looks for implicit layers: the XDG data folders, then /etc.
    QStringList dirs;
    for (const QString& data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        dirs << data + QStringLiteral("/vulkan/implicit_layer.d");
    }
    dirs << QStringLiteral("/etc/vulkan/implicit_layer.d");
    for (const QString& dir : dirs) {
        QFile manifest(dir + QStringLiteral("/VkLayer_OPENFG_frame_generation.json"));
        if (!manifest.open(QIODevice::ReadOnly)) continue;
        return QJsonDocument::fromJson(manifest.readAll())
            .object()
            .value(QStringLiteral("layer"))
            .toObject()
            .value(QStringLiteral("implementation_version"))
            .toString();
    }
    return {};
}

void fetch_newest(Tool tool, std::function<void(const std::optional<Release>& release, const QString& error)> done) {
    github::get_either(tool == Tool::Mako ? kMakoReleases : kOpenFgReleases,
                       tool == Tool::Mako ? kMakoTags : kOpenFgTags,
                       [tool, done](const QByteArray& body, bool from_jsdelivr, const QString& error) {
                           if (!error.isEmpty()) return done(std::nullopt, error);
                           done(from_jsdelivr ? newest_tag(tool, body) : newest(tool, body), QString());
                       });
}

void install_mako(const Release& release, std::function<void(const QString& error)> done) {
    github::get(release.archive, [release, done](const QByteArray& body, const QString& error) {
        if (!error.isEmpty()) return done(error);
        if (!release.sha256.isEmpty() &&
            QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex() != release.sha256) {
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
        tar->start(QStringLiteral("tar"), {QStringLiteral("-xJf"), archive, QStringLiteral("-C"), staging});
    });
}

}
