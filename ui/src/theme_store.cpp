#include "theme_store.h"

#include "github_mirror.h"
#include "stud/settings.h"
#include "stud/stud_paths.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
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

// What a custom theme is: {"name", "look"}, with this machine's files as pictures; and for a copy,
// the theme it was made from, whose links its pictures still have.
const QString kCustomFile = QStringLiteral("custom.json");
const QString kOriginFile = QStringLiteral("origin.json");
const QString kLegacy = QString::fromLatin1(stud::config::kLegacyTheme);

QString place_of(const QString& id) { return folder() + QLatin1Char('/') + id; }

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
    // Its own, as two may install the same theme at once. Not on the disk any more once it is in place.
    QTemporaryDir part{folder() + QStringLiteral("/.XXXXXX")};
    std::vector<std::pair<QUrl, QString>> links;
    Net net{new QNetworkAccessManager()};
    Done done;
};

void next(const std::shared_ptr<Job>& job) {
    const auto fail = [job](const QString& error) { job->done({}, error); };
    if (job->links.empty()) {
        if (!write(job->part.path() + QLatin1Char('/') + kThemeFile, job->json)) return fail(tr("Could not write to %1.").arg(job->part.path()));
        const QString place = folder() + QLatin1Char('/') + job->theme.id;
        QDir(place).removeRecursively();
        if (!QDir().rename(job->part.path(), place)) return fail(tr("Could not write to %1.").arg(place));
        return job->done(job->theme.id, {});
    }
    const auto [url, file] = job->links.back();
    job->links.pop_back();
    fetch(job->net.get(), url, Link::Picture, [job, fail, url, file](const QByteArray& bytes, const QString& error) {
        if (!error.isEmpty()) return fail(error);
        const QString type = picture_type(bytes);
        if (type.isEmpty()) return fail(tr("%1 is not a picture Stud can read.").arg(url.toDisplayString()));
        const QString path = job->part.path() + QLatin1Char('/') + file + QLatin1Char('.') + type;
        if (!write(path, bytes)) return fail(tr("Could not write to %1.").arg(path));
        next(job);
    });
}

// The look with the files its links became.
QJsonObject local_look(const Theme& theme) {
    if (theme.custom) return theme.look;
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

QJsonObject object_of(const QByteArray& json) { return QJsonDocument::fromJson(json).object(); }

// The names given here, by id.
QString names_file() { return folder() + QStringLiteral("/names.json"); }

bool keep(const QString& id, const QString& name, const QJsonObject& look) {
    return write(place_of(id) + QLatin1Char('/') + kCustomFile, QJsonDocument(QJsonObject{{"name", name}, {"look", look}}).toJson());
}

QJsonObject config_look() { return object_of(QByteArray::fromStdString(stud::config::look_in(config_file()))); }

// `name`, or with a number after it if there is one already.
QString free_name(const QString& name) {
    QStringList taken;
    for (const Theme& theme : installed()) taken.append(theme.name);
    QString free = name;
    for (int n = 2; taken.contains(free); ++n) free = QStringLiteral("%1 %2").arg(name).arg(n);
    return free;
}

QString make(const QString& name, const QJsonObject& look) {
    // In the order they were made.
    const QString id = QStringLiteral("custom-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
    keep(id, free_name(name), look);
    return id;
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
    const QJsonObject names = object_of(read(names_file()));
    for (const QString& id : QDir(folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        try {
            Theme theme;
            const QString custom = place_of(id) + QLatin1Char('/') + kCustomFile;
            if (id == kLegacy) continue;
            if (QFileInfo::exists(custom)) {
                const QJsonObject all = object_of(read(custom));
                theme.name = all.value(QStringLiteral("name")).toString();
                theme.look = all.value(QStringLiteral("look")).toObject();
                theme.custom = true;
            } else {
                theme = parse(read(place_of(id) + QLatin1Char('/') + kThemeFile));
            }
            theme.id = id;
            if (const QString name = names.value(id).toString(); !name.isEmpty()) theme.name = name;
            themes.push_back(std::move(theme));
        } catch (const SettingsError&) {
            // Half an installation, or a theme of a newer Stud.
        }
    }
    std::ranges::stable_partition(themes, &Theme::custom);
    return themes;
}

void install(const QByteArray& json, const Done& done) {
    QDir().mkpath(folder());
    auto job = std::make_shared<Job>();
    try {
        job->theme = parse(json);
    } catch (const SettingsError& error) {
        return done({}, QString::fromStdString(error.what()));
    }
    job->json = json;
    job->done = done;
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

void adopt() {
    try {
        const auto settings = stud::config::load_settings(config_file());
        const QString now = QString::fromStdString(settings.installed_theme);
        const auto wear_as = [](const QString& id) {
            stud::config::wear_look(config_file(), stud::config::look_in(config_file()), id.toStdString());
        };
        const auto all = installed();
        const bool known = std::ranges::any_of(all, [&now](const Theme& theme) { return theme.id == now; });
        const QByteArray own = read(own_look());
        // Kept while another was worn; without one worn it is an old copy of the config's.
        if (!own.isEmpty() && known) make(tr("Custom"), object_of(own));
        QFile::remove(own_look());
        if (settings.legacy_ui) {
            if (now == kLegacy) return;
            if (!known) make(tr("Custom"), config_look());
            return wear_as(kLegacy);
        }
        if (!known) wear_as(make(tr("Custom"), config_look()));
    } catch (const SettingsError&) {
        // The config can't be read; Settings says so.
    }
}

QString create() { return make(tr("Custom"), {}); }

QString duplicate(const QString& id) {
    for (const Theme& theme : installed()) {
        if (theme.id != id) continue;
        QJsonObject look = id == worn() ? config_look() : local_look(theme);
        const QString name = free_name(tr("%1 copy").arg(theme.name)), copy = make(name, look);
        // Its pictures too, as the original can be removed.
        const QString from = place_of(id) + QLatin1Char('/'), to = place_of(copy) + QLatin1Char('/');
        QDirIterator files(place_of(id), QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            QString file = files.next().mid(from.size());
            if (file == kCustomFile) continue;
            if (file == kThemeFile) file = kOriginFile;
            QDir().mkpath(QFileInfo(to + file).path());
            QFile::copy(files.filePath(), to + file);
        }
        const auto moved = [&from, &to](const QString& path) { return path.startsWith(from) ? to + path.mid(from.size()) : path; };
        each_picture(look, [&moved](const QString&, const QString& picture) { return moved(picture); });
        if (look.contains(kIcons)) look.insert(kIcons, moved(look.value(kIcons).toString()));
        keep(copy, name, look);
        return copy;
    }
    refuse(tr("The theme is not installed."));
}

void rename(const QString& id, const QString& name) {
    QJsonObject names = object_of(read(names_file()));
    names.insert(id, name.simplified());
    write(names_file(), QJsonDocument(names).toJson());
}

void remove(const QStringList& ids) {
    if (ids.contains(worn())) {
        const auto all = installed();
        auto next = std::ranges::find_if(all, [&ids](const Theme& theme) { return !ids.contains(theme.id); });
        wear(next != all.end() ? next->id : create());
    }
    QJsonObject names = object_of(read(names_file()));
    for (const QString& id : ids) {
        // Only a theme's own folder.
        if (id.isEmpty() || id == kLegacy || id.contains(QLatin1Char('/')) || id.startsWith(QLatin1Char('.'))) continue;
        QDir(place_of(id)).removeRecursively();
        names.remove(id);
    }
    write(names_file(), QJsonDocument(names).toJson());
}

namespace {

// Theme `id`'s look as the config has it.
QJsonObject look_for(const QString& id) {
    if (id == kLegacy) {
        const QByteArray own = read(place_of(kLegacy) + QLatin1Char('/') + kCustomFile);
        // Until it has one of its own, as things are.
        return own.isEmpty() ? config_look() : object_of(own).value(QStringLiteral("look")).toObject();
    }
    for (const Theme& theme : installed()) {
        if (theme.id == id) return local_look(theme);
    }
    refuse(tr("The theme is not installed."));
}

}

stud::config::StudSettings settings_of(const QString& id) {
    if (id == worn()) return stud::config::load_settings(config_file());
    return stud::config::settings_of_look(text_of(look_for(id)));
}

stud::config::StudSettings settings_of(const Theme& theme) {
    if (theme.id == worn()) return stud::config::load_settings(config_file());
    return stud::config::settings_of_look(text_of(local_look(theme)));
}

void keep_worn() {
    const QString now = worn();
    if (now == kLegacy) keep(kLegacy, QString(), config_look());
    for (const Theme& theme : installed()) {
        if (theme.id != now || !theme.custom) continue;
        if (!keep(now, theme.name, config_look())) refuse(tr("Could not write to %1.").arg(place_of(now)));
    }
}

void wear(const QString& id) {
    const QJsonObject look = look_for(id);
    if (id == worn()) {
        const auto all = installed();
        // The config has its newest look.
        if (std::ranges::any_of(all, [&id](const Theme& theme) { return theme.id == id && theme.custom; })) return;
    } else {
        keep_worn();
    }
    stud::config::wear_look(config_file(), text_of(look), id.toStdString());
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
            install(json, [round, old, look = text_of(local_look(old))](const QString& id, const QString&) {
                if (!id.isEmpty()) round->updated.append(old.name);
                try {
                    // Asked only now: another may have been put on, or this one changed, during the download.
                    const bool untouched = worn() == old.id && stud::config::wears_look(config_file(), look);
                    if (!id.isEmpty() && untouched) stud::config::wear_look(config_file(), text_of(look_for(id)), id.toStdString());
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
        // A copy's pictures have the links of the theme it was made from.
        const QDir dir(place_of(theme.id));
        Theme origin = theme;
        if (theme.custom) {
            const QByteArray json = read(dir.filePath(kOriginFile));
            if (json.isEmpty()) break;
            origin = parse(json);
        }
        each_picture(origin.look, [&links, &dir](const QString& name, const QString& picture) {
            const QStringList files = dir.entryList({name + QStringLiteral(".*")}, QDir::Files);
            if (!files.isEmpty()) links.insert(dir.filePath(files.first()), picture);
            return picture;
        });
        if (look.value(kIcons).toString() == dir.filePath(QStringLiteral("icons"))) icons = origin.icons;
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
