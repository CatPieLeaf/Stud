#include "roblox_settings.h"

#include "mac_client.h"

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

QString without_lifted_cap(const QString& xml) {
    const QString name = QStringLiteral("FramerateCap");
    const auto cap = read(xml, name);
    return cap && cap->second == QLatin1String("9999") ? write(xml, name, QStringLiteral("-1")) : xml;
}

void drop_lifted_cap() {
    const QDir users(client::prefix_dir() + QStringLiteral("/root/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir roblox(users.filePath(user) + QStringLiteral("/Library/Roblox"));
        for (const QString& name :
             roblox.entryList({QStringLiteral("GlobalBasicSettings_*.xml")}, QDir::Files)) {
            QFile in(roblox.filePath(name));
            if (!in.open(QIODevice::ReadOnly)) continue;
            const QString xml = QString::fromUtf8(in.readAll());
            in.close();
            const QString restored = without_lifted_cap(xml);
            if (restored == xml) continue;
            QSaveFile out(roblox.filePath(name));
            if (out.open(QIODevice::WriteOnly) && out.write(restored.toUtf8()) >= 0) out.commit();
        }
    }
}

bool cap_above_screens(const QString& xml, const QList<int>& screen_rates) {
    const auto cap = read(xml, QStringLiteral("FramerateCap"));
    if (!cap || screen_rates.isEmpty()) return false;
    return cap->second.toInt() > *std::max_element(screen_rates.begin(), screen_rates.end());
}

}  // namespace stud::ui::roblox_settings
