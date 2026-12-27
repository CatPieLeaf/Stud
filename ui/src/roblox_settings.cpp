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

}  // namespace

QString player_file() {
    const QDir users(client::prefix_dir() + QStringLiteral("/root/Users"));
    QString newest;
    QDateTime newest_time;
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir roblox(users.filePath(user) + QStringLiteral("/Library/Roblox"));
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

QString with_frame_cap(const QString& xml, int value, const QList<int>& screen_rates) {
    const QString name = QStringLiteral("FramerateCap");
    const auto now = read(xml, name);
    if (!now) return xml;
    bool number = false;
    const int cap = now->second.toInt(&number);
    if (number && cap != -1 && cap != kUncapped && !screen_rates.contains(cap)) return xml;
    return write(xml, name, QString::number(value));
}

void set_frame_cap(int value, const QList<int>& screen_rates) {
    const QDir users(client::prefix_dir() + QStringLiteral("/root/Users"));
    for (const QString& user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir roblox(users.filePath(user) + QStringLiteral("/Library/Roblox"));
        for (const QString& name :
             roblox.entryList({QStringLiteral("GlobalBasicSettings_*.xml")}, QDir::Files)) {
            QFile in(roblox.filePath(name));
            if (!in.open(QIODevice::ReadOnly)) continue;
            const QString xml = QString::fromUtf8(in.readAll());
            in.close();
            const QString lifted = with_frame_cap(xml, value, screen_rates);
            if (lifted == xml) continue;
            QSaveFile out(roblox.filePath(name));
            if (out.open(QIODevice::WriteOnly) && out.write(lifted.toUtf8()) >= 0) out.commit();
        }
    }
}

bool cap_above_screens(const QString& xml, const QList<int>& screen_rates) {
    const auto cap = read(xml, QStringLiteral("FramerateCap"));
    if (!cap || screen_rates.isEmpty()) return false;
    const int value = cap->second.toInt();
    return value != kUncapped && value > *std::max_element(screen_rates.begin(), screen_rates.end());
}

}  // namespace stud::ui::roblox_settings
