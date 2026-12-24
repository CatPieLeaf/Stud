#include "theme_store.h"

#include "github_mirror.h"
#include "stud/settings.h"
#include "stud/stud_paths.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>

#include <memory>

namespace stud::ui::themes {

namespace {

using stud::config::SettingsError;

// The settings that are pictures: links in a theme, files once installed.
const QStringList kPictures = {QStringLiteral("themeBackground"), QStringLiteral("themeOverlayTexture"),
                               QStringLiteral("themeButtonTexture")};
const QString kIcons = QStringLiteral("themeIcons");
const QString kThemeFile = QStringLiteral("theme.json");

const QString kLayers = QStringLiteral("themeParallaxLayers");

// Puts what `change` gives in place of each picture of `look`; it also gets the name the picture's
// file has. One that is empty is left out.
void each_picture(QJsonObject& look, const std::function<QString(const QString& name, const QString& picture)>& change) {
    for (const QString& key : kPictures) {
        const QString picture = look.value(key).toString();
        if (picture.isEmpty()) {
            look.remove(key);
        } else {
            look.insert(key, change(key, picture));
        }
    }
    if (!look.contains(kLayers)) return;
    QJsonArray layers;
    for (const QJsonValue& value : look.value(kLayers).toArray()) {
        QJsonObject layer = value.toObject();
        const QString picture = layer.value(QStringLiteral("picture")).toString();
        if (picture.isEmpty()) continue;
        layer.insert(QStringLiteral("picture"), change(QStringLiteral("%1-%2").arg(kLayers).arg(layers.size()), picture));
        layers.append(layer);
    }
    look.insert(kLayers, layers);
}

QString tr(const char* text) { return QCoreApplication::translate("stud::ui::themes", text); }

QString folder() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/themes"); }
QString own_look() { return folder() + QStringLiteral("/own.json"); }

QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool write(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

std::string text_of(const QJsonObject& object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString();
}

QString hosts(Link link) {
    return link == Link::Picture ? tr("GitHub, jsDelivr or Imgur") : tr("GitHub or jsDelivr");
}

// GETs `url`, following only redirects that stay where a theme may link to.
void fetch(QNetworkAccessManager* net, QUrl url, Link link, const std::function<void(const QByteArray&, const QString& error)>& done) {
    bool mirror = false;
    try {
        mirror = stud::config::load_settings(stud::config::default_config_path()).use_jsdelivr;
    } catch (const SettingsError&) {
    }
    if (mirror && github::jsdelivr_copy(url).isValid()) url = github::jsdelivr_copy(url);
    if (!allowed(url, link)) return done({}, tr("%1 is not on %2.").arg(url.toDisplayString(), hosts(link)));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Stud"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setTransferTimeout(30000);
    QNetworkReply* reply = net->get(request);
    QObject::connect(reply, &QNetworkReply::redirected, reply, [reply, link](const QUrl& to) {
        if (allowed(to, link)) {
            emit reply->redirectAllowed();
        } else {
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, url, done] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return done({}, tr("Could not download %1.").arg(url.toDisplayString()));
        done(reply->readAll(), {});
    });
}

// The file's usual ending when Stud can draw it as a picture; empty otherwise.
QString picture_type(QByteArray bytes) {
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    const QByteArray format = QImageReader::imageFormat(&buffer);
    for (const char* known : {"png", "jpeg", "webp", "gif", "svg"}) {
        if (format == known) return QString::fromLatin1(format);
    }
    return {};
}

// Let go of from inside the answer to its last request, so not deleted on the spot.
struct Later {
    void operator()(QObject* object) const { object->deleteLater(); }
};
using Net = std::unique_ptr<QNetworkAccessManager, Later>;

// One installation: the links still to download, each with the file it becomes.
struct Job {
    Theme theme;
    QByteArray json;
    QString part;
    std::vector<std::pair<QUrl, QString>> links;
    Net net{new QNetworkAccessManager()};
    Done done;
};

void next(const std::shared_ptr<Job>& job) {
    const auto fail = [job](const QString& error) {
        QDir(job->part).removeRecursively();
        job->done({}, error);
    };
    if (job->links.empty()) {
        if (!write(job->part + QLatin1Char('/') + kThemeFile, job->json)) return fail(tr("Could not write to %1.").arg(job->part));
        const QString place = folder() + QLatin1Char('/') + job->theme.id;
        QDir(place).removeRecursively();
        if (!QDir().rename(job->part, place)) return fail(tr("Could not write to %1.").arg(place));
        return job->done(job->theme.id, {});
    }
    const auto [url, file] = job->links.back();
    job->links.pop_back();
    fetch(job->net.get(), url, Link::Picture, [job, fail, url, file](const QByteArray& bytes, const QString& error) {
        if (!error.isEmpty()) return fail(error);
        const QString type = picture_type(bytes);
        if (type.isEmpty()) return fail(tr("%1 is not a picture Stud can read.").arg(url.toDisplayString()));
        const QString path = job->part + QLatin1Char('/') + file + QLatin1Char('.') + type;
        if (!write(path, bytes)) return fail(tr("Could not write to %1.").arg(path));
        next(job);
    });
}

// The look with the files its links became.
QJsonObject local_look(const Theme& theme) {
    const QDir dir(folder() + QLatin1Char('/') + theme.id);
    QJsonObject look = theme.look;
    each_picture(look, [&dir](const QString& name, const QString&) {
        const QStringList files = dir.entryList({name + QStringLiteral(".*")}, QDir::Files);
        return files.isEmpty() ? QString() : dir.filePath(files.first());
    });
    if (!theme.icons.isEmpty()) look.insert(kIcons, dir.filePath(QStringLiteral("icons")));
    return look;
}

std::string config_file() { return stud::config::default_config_path(); }

QString worn() {
    try {
        return QString::fromStdString(stud::config::load_settings(config_file()).installed_theme);
    } catch (const SettingsError&) {
        return {};
    }
}

[[noreturn]] void refuse(const QString& why) { throw SettingsError(why.toStdString()); }

}

bool allowed(const QUrl& url, Link link) {
    const QString host = url.host().toLower();
    return url.isValid() && url.scheme() == QLatin1String("https") && url.userInfo().isEmpty() && url.port() == -1 &&
           (host == QLatin1String("github.com") || host.endsWith(QLatin1String(".githubusercontent.com")) ||
            host == QLatin1String("cdn.jsdelivr.net") ||
            (link == Link::Picture && (host == QLatin1String("imgur.com") || host == QLatin1String("i.imgur.com"))));
}

Theme parse(const QByteArray& json) {
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) refuse(tr("This is not a theme: it is not a JSON object."));
    const QJsonObject all = doc.object();
    Theme theme;
    theme.name = all.value(QStringLiteral("name")).toString().simplified();
    theme.author = all.value(QStringLiteral("author")).toString().simplified();
    theme.version = all.value(QStringLiteral("version")).toString().simplified();
    theme.look = all.value(QStringLiteral("look")).toObject();
    theme.icons = all.value(QStringLiteral("icons")).toObject();
    if (theme.name.isEmpty() || theme.look.isEmpty()) refuse(tr("This is not a theme: it has no name or no look."));

    const auto link = [](const QString& what, const QJsonValue& value, Link to = Link::Picture) {
        const QUrl url(value.toString(), QUrl::StrictMode);
        if (!allowed(url, to)) refuse(tr("The theme's %1 is not a link to %2.").arg(what, hosts(to)));
        return url;
    };
    if (const QJsonValue url = all.value(QStringLiteral("updateUrl")); !url.toString().isEmpty()) {
        theme.update_url = link(QStringLiteral("updateUrl"), url, Link::Theme);
    }
    // Files of this computer are never a theme's to name.
    theme.look.remove(kIcons);
    theme.look.remove(QStringLiteral("installedTheme"));
    theme.look.remove(QStringLiteral("studTextureFile"));
    if (theme.look.value(QStringLiteral("studTexture")).toString() == QLatin1String("custom")) theme.look.remove(QStringLiteral("studTexture"));
    // Before the pictures: it says what is wrong with a layer that isn't one.
    stud::config::checked_look(text_of(theme.look));
    each_picture(theme.look, [&link](const QString& name, const QString& picture) {
        link(name, picture);
        return picture;
    });
    static const QRegularExpression icon_name(QStringLiteral("^[a-z0-9-]+$"));
    for (auto it = theme.icons.begin(); it != theme.icons.end(); ++it) {
        if (!icon_name.match(it.key()).hasMatch()) refuse(tr("\"%1\" is not an icon's name.").arg(it.key()));
        link(it.key(), it.value());
    }

    // The same theme again is the same folder, whatever its version.
    const QString from = theme.update_url.isEmpty() ? theme.name + QLatin1Char('\n') + theme.author : theme.update_url.toString();
    theme.id = QString::fromLatin1(QCryptographicHash::hash(from.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
    return theme;
}

std::vector<Theme> installed() {
    std::vector<Theme> themes;
    for (const QString& id : QDir(folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        try {
            Theme theme = parse(read(folder() + QLatin1Char('/') + id + QLatin1Char('/') + kThemeFile));
            theme.id = id;
            themes.push_back(std::move(theme));
        } catch (const SettingsError&) {
            // Half an installation, or a theme of a newer Stud.
        }
    }
    return themes;
}

void install(const QByteArray& json, const Done& done) {
    auto job = std::make_shared<Job>();
    try {
        job->theme = parse(json);
    } catch (const SettingsError& error) {
        return done({}, QString::fromStdString(error.what()));
    }
    job->json = json;
    job->done = done;
    job->part = folder() + QStringLiteral("/.") + job->theme.id;
    QDir(job->part).removeRecursively();
    each_picture(job->theme.look, [&job](const QString& name, const QString& picture) {
        job->links.emplace_back(QUrl(picture), name);
        return picture;
    });
    for (auto it = job->theme.icons.begin(); it != job->theme.icons.end(); ++it) {
        job->links.emplace_back(QUrl(it.value().toString()), QStringLiteral("icons/") + it.key());
    }
    next(job);
}

void install_from(const QUrl& url, const Done& done) {
    // A page of GitHub's that shows a file, as the address bar has it, for the file itself.
    static const QRegularExpression page(QStringLiteral("^https://github\\.com/([^/]+/[^/]+)/blob/(.+)$"));
    const auto shown = page.match(url.toString());
    const QUrl file = shown.hasMatch() ? QUrl(QStringLiteral("https://raw.githubusercontent.com/%1/%2").arg(shown.captured(1), shown.captured(2)))
                                       : url;
    auto* net = new QNetworkAccessManager();
    fetch(net, file, Link::Theme, [net, done](const QByteArray& json, const QString& error) {
        net->deleteLater();
        if (!error.isEmpty()) return done({}, error);
        install(json, done);
    });
}

void remove(const QString& id) {
    if (id.isEmpty()) return;
    if (worn() == id) wear({});
    QDir(folder() + QLatin1Char('/') + id).removeRecursively();
}

stud::config::StudSettings settings_of(const QString& id) {
    if (id == worn()) return stud::config::load_settings(config_file());
    if (id.isEmpty()) {
        const QByteArray own = read(own_look());
        return stud::config::settings_of_look(own.isEmpty() ? "{}" : own.toStdString());
    }
    for (const Theme& theme : installed()) {
        if (theme.id == id) return stud::config::settings_of_look(text_of(local_look(theme)));
    }
    refuse(tr("The theme is not installed."));
}

void wear(const QString& id) {
    const QString now = worn();
    if (now.isEmpty() && !id.isEmpty()) write(own_look(), QByteArray::fromStdString(stud::config::look_in(config_file())));
    if (id.isEmpty()) {
        const QByteArray own = read(own_look());
        if (!now.isEmpty()) stud::config::wear_look(config_file(), own.isEmpty() ? "{}" : own.toStdString(), {});
        return;
    }
    for (const Theme& theme : installed()) {
        if (theme.id == id) return stud::config::wear_look(config_file(), text_of(local_look(theme)), id.toStdString());
    }
    refuse(tr("The theme is not installed."));
}

void update_installed(const std::function<void(const QStringList& updated)>& done) {
    struct Round {
        std::vector<Theme> left;
        QStringList updated;
        Net net{new QNetworkAccessManager()};
        std::function<void()> step;
    };
    auto round = std::make_shared<Round>();
    for (Theme& theme : installed()) {
        if (!theme.update_url.isEmpty()) round->left.push_back(std::move(theme));
    }
    round->step = [round, done] {
        if (round->left.empty()) {
            const QStringList updated = round->updated;
            // The round holds this function, which holds the round.
            QMetaObject::invokeMethod(qApp, [round] { round->step = nullptr; }, Qt::QueuedConnection);
            return done(updated);
        }
        const Theme old = round->left.back();
        round->left.pop_back();
        fetch(round->net.get(), old.update_url, Link::Theme, [round, old](const QByteArray& json, const QString&) {
            try {
                const Theme fresh = parse(json);
                // The same theme, under the same link: one that moved is a different theme.
                if (fresh.version == old.version || fresh.id != old.id) return round->step();
            } catch (const SettingsError&) {
                return round->step();
            }
            bool untouched = false;
            try {
                untouched = worn() == old.id && stud::config::wears_look(config_file(), text_of(local_look(old)));
            } catch (const SettingsError&) {
            }
            install(json, [round, old, untouched](const QString& id, const QString&) {
                if (!id.isEmpty()) round->updated.append(old.name);
                try {
                    if (!id.isEmpty() && untouched) wear(id);
                } catch (const SettingsError&) {
                }
                round->step();
            });
        });
    };
    round->step();
}

QByteArray exported(const QString& name, const QString& author, QStringList& missing) {
    QJsonObject look = QJsonDocument::fromJson(QByteArray::fromStdString(stud::config::look_in(config_file()))).object();
    QJsonObject icons;
    // Pictures that came with an installed theme still have their links.
    QHash<QString, QString> links;
    const QString id = worn();
    for (const Theme& theme : installed()) {
        if (theme.id != id) continue;
        const QJsonObject local = local_look(theme);
        QJsonObject linked = theme.look;
        const QDir dir(folder() + QLatin1Char('/') + theme.id);
        each_picture(linked, [&links, &dir](const QString& name, const QString& picture) {
            const QStringList files = dir.entryList({name + QStringLiteral(".*")}, QDir::Files);
            if (!files.isEmpty()) links.insert(dir.filePath(files.first()), picture);
            return picture;
        });
        if (look.value(kIcons) == local.value(kIcons)) icons = theme.icons;
    }
    each_picture(look, [&links, &missing](const QString& name, const QString& picture) {
        const QString link = links.value(picture, picture);
        if (allowed(QUrl(link), Link::Picture)) return link;
        missing.append(name);
        return QString();
    });
    if (!look.value(kIcons).toString().isEmpty() && icons.isEmpty()) missing.append(QStringLiteral("icons"));
    look.remove(kIcons);
    look.remove(QStringLiteral("installedTheme"));
    look.remove(QStringLiteral("studTextureFile"));
    if (look.value(QStringLiteral("studTexture")).toString() == QLatin1String("custom")) look.remove(QStringLiteral("studTexture"));
    return QJsonDocument(QJsonObject{{"name", name},
                                     {"author", author},
                                     {"version", QStringLiteral("1")},
                                     {"updateUrl", QString()},
                                     {"look", look},
                                     {"icons", icons}})
        .toJson(QJsonDocument::Indented);
}

}
