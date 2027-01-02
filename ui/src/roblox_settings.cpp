#include "roblox_settings.h"

#include "mac_client.h"
#include "stud/stud_paths.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace stud::ui::roblox_settings {

namespace {

QRegularExpression element(const QString& name) {
    return QRegularExpression(QStringLiteral(R"(<(\w+) name="%1">([^<]*)</\1>)")
                                  .arg(QRegularExpression::escape(name)));
}

// The Player's settings file changed last in `homes`.
QString newest_file(const QStringList& homes) {
    QString newest;
    QDateTime newest_time;
    for (const QString& home : homes) {
        const QDir roblox(home + QStringLiteral("/Library/Roblox"));
        for (const QFileInfo& f :
             roblox.entryInfoList({QStringLiteral("GlobalBasicSettings_*.xml")}, QDir::Files)) {
            if (f.fileName().endsWith(QLatin1String("_Studio.xml"))) continue;
            if (newest.isEmpty() || f.lastModified() > newest_time) {
                newest = f.absoluteFilePath();
                newest_time = f.lastModified();
            }
        }
    }
    return newest;
}

}  // namespace

QString player_file() {
    const QDir users(client::prefix_dir() + QStringLiteral("/root/Users"));
    QStringList homes;
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) homes << users.filePath(user);
    // A folder another name left behind may hold a newer file, which Roblox doesn't read.
    if (const QString own = newest_file({client::prefix_home()}); !own.isEmpty()) return own;
    return newest_file(homes);
}

std::optional<std::pair<QString, QString>> read(const QString& xml, const QString& name) {
    const QRegularExpressionMatch m = element(name).match(xml);
    if (!m.hasMatch()) return std::nullopt;
    return std::pair{m.captured(1), m.captured(2)};
}

QString write(const QString& xml, const QString& name, const QString& text) {
    const QRegularExpressionMatch m = element(name).match(xml);
    if (!m.hasMatch()) return xml;
    QString out = xml;
    out.replace(m.capturedStart(2), m.capturedLength(2), text);
    return out;
}

namespace {

// What FramerateCap holds for Roblox's default, and for none that any computer reaches.
const QString kDefault = QStringLiteral("-1"), kLifted = QStringLiteral("9999");

// The cap Stud itself wrote last, empty when the player's own is in place; null before Stud kept one.
QString note_path() { return QString::fromStdString(stud::paths::state_dir()) + QStringLiteral("/frame-cap"); }

QString noted_cap() {
    QFile file(note_path());
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QLatin1String("") + QString::fromUtf8(file.readAll()).trimmed();
}

bool save(const QString& path, const QString& text) {
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(text.toUtf8()) >= 0 && out.commit();
}

}  // namespace

bool cap_is_studs(const QString& stored, const QString& noted) {
    // Versions of Stud that kept no note wrote 9999.
    return stored == kDefault || stored == (noted.isNull() ? kLifted : noted);
}

namespace {

void start_with_cap(int rate, bool over_chosen) {
    const QString path = player_file(), name = QStringLiteral("FramerateCap");
    QFile in(path);
    if (rate <= 0 || path.isEmpty() || !in.open(QIODevice::ReadOnly)) return;
    const QString xml = QString::fromUtf8(in.readAll());
    in.close();
    const auto cap = read(xml, name);
    if (!cap) return;
    if (!over_chosen && !cap_is_studs(cap->second, noted_cap())) return keep_chosen_cap();
    const QString wanted = QString::number(rate);
    if (cap->second == wanted || save(path, write(xml, name, wanted))) save(note_path(), wanted);
}

}  // namespace

void fill_default_cap(int rate) { start_with_cap(rate, false); }

void lift_cap() { start_with_cap(kLifted.toInt(), true); }

void keep_chosen_cap() { save(note_path(), QString()); }

void forget_chosen_cap() {
    QFile in(player_file());
    if (!in.open(QIODevice::ReadOnly)) return;
    if (const auto cap = read(QString::fromUtf8(in.readAll()), QStringLiteral("FramerateCap"))) {
        save(note_path(), cap->second);
    }
}

int cap_shown(const QString& stored) {
    return cap_is_studs(stored, noted_cap()) ? 0 : std::max(0, stored.toInt());
}

QString cap_stored(int shown) { return shown <= 0 ? kDefault : QString::number(shown); }

bool cap_above_screens(const QString& xml, const QList<int>& screen_rates) {
    const auto cap = read(xml, QStringLiteral("FramerateCap"));
    if (!cap || screen_rates.isEmpty()) return false;
    return cap->second.toInt() > *std::max_element(screen_rates.begin(), screen_rates.end());
}

}  // namespace stud::ui::roblox_settings
