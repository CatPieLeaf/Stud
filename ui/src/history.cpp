#include "history.h"

#include "stud/stud_paths.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>

#include <algorithm>
#include <set>

namespace stud::ui::history {

namespace {

QString path() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/history.json"); }

QString days_path() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/playtime.json"); }

void write_file(const QString& file, const QJsonDocument& doc) {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(doc.toJson(QJsonDocument::Compact));
        out.commit();
    }
}

void save(const Days& days) {
    QJsonObject all;
    for (const auto& [day, places] : days) {
        QJsonObject played;
        for (const auto& [place, seconds] : places) played.insert(place, qint64(seconds));
        all.insert(day.toString(Qt::ISODate), played);
    }
    write_file(days_path(), QJsonDocument(all));
}

void save(const std::vector<Entry>& entries) {
    QJsonArray array;
    for (const Entry& e : entries) {
        QJsonArray servers;
        for (const Server& s : e.servers) {
            servers.append(QJsonObject{{"job", s.job},
                                       {"location", s.location},
                                       {"joined", qint64(s.joined)},
                                       {"seconds", qint64(s.seconds)}});
        }
        array.append(QJsonObject{{"servers", servers},
                                 {"place", e.place},
                                 {"name", e.name},
                                 {"subplace", e.subplace},
                                 {"icon", e.icon},
                                 {"lastJob", e.last_job},
                                 {"lastPlayed", qint64(e.last_played)},
                                 {"secondsPlayed", qint64(e.seconds_played)}});
    }
    write_file(path(), QJsonDocument(array));
}

}  // namespace

std::vector<Entry> load() {
    std::vector<Entry> entries;
    QFile in(path());
    if (!in.open(QIODevice::ReadOnly)) return entries;
    for (const QJsonValue& v : QJsonDocument::fromJson(in.readAll()).array()) {
        const QJsonObject o = v.toObject();
        Entry e{o["place"].toString(), o["name"].toString(), o["subplace"].toString(), o["icon"].toString(),
                o["lastJob"].toString(), o["lastPlayed"].toInteger(),
                o["secondsPlayed"].toInteger(), {}};
        for (const QJsonValue& s : o["servers"].toArray()) {
            const QJsonObject so = s.toObject();
            e.servers.push_back({so["job"].toString(), so["location"].toString(),
                                 so["joined"].toInteger(), so["seconds"].toInteger()});
        }
        entries.push_back(std::move(e));
    }
    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.last_played > b.last_played; });
    return entries;
}

void record(const QString& place, const QString& name, const QString& subplace, const QString& icon, const QString& job,
            int64_t start, int64_t end, const QString& location, bool keep_server) {
    if (place.isEmpty() || end <= start) return;
    std::vector<Entry> entries = load();
    auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.place == place; });
    if (it == entries.end()) {
        entries.push_back({place, {}, {}, {}, {}, 0, 0, {}});
        it = entries.end() - 1;
    }
    if (!name.isEmpty()) it->name = name;
    if (!subplace.isEmpty()) it->subplace = subplace;
    if (!icon.isEmpty()) it->icon = icon;
    it->last_job = job;
    it->last_played = end;
    it->seconds_played += end - start;
    if (keep_server && !job.isEmpty()) {
        it->servers.insert(it->servers.begin(), Server{job, location, start, end - start});
    }
    save(entries);
    Days days = load_days();
    add_to_days(days, place, start, end);
    save(days);
}

Days load_days() {
    Days days;
    QFile in(days_path());
    if (!in.open(QIODevice::ReadOnly)) return days;
    const QJsonObject all = QJsonDocument::fromJson(in.readAll()).object();
    for (auto day = all.begin(); day != all.end(); ++day) {
        const QDate date = QDate::fromString(day.key(), Qt::ISODate);
        if (!date.isValid()) continue;
        const QJsonObject places = day.value().toObject();
        for (auto place = places.begin(); place != places.end(); ++place) days[date][place.key()] = place.value().toInteger();
    }
    return days;
}

void add_to_days(Days& days, const QString& place, int64_t start, int64_t end) {
    while (start < end) {
        const QDate day = QDateTime::fromSecsSinceEpoch(start).date();
        const int64_t until = std::min<int64_t>(end, day.addDays(1).startOfDay().toSecsSinceEpoch());
        days[day][place] += until - start;
        start = until;
    }
}

Stats stats(const Days& kept, const std::vector<Entry>& entries, const QDate& today) {
    Days days = kept;
    for (const Entry& entry : entries) {
        Days known;
        for (const Server& s : entry.servers) add_to_days(known, entry.place, s.joined, s.joined + s.seconds);
        // Played then, however long.
        if (entry.last_played > 0) known[QDateTime::fromSecsSinceEpoch(entry.last_played).date()][entry.place];
        for (const auto& [day, places] : known) {
            for (const auto& [place, seconds] : places) days[day][place] = std::max(days[day][place], seconds);
        }
    }
    Stats result;
    const QDate week = today.addDays(-((today.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7));
    const QDate month(today.year(), today.month(), 1);
    std::set<QString> games;
    for (const auto& [day, places] : days) {
        if (day > today) continue;
        for (const auto& [place, seconds] : places) {
            if (day >= week) result.week_seconds += seconds;
            if (day >= month) games.insert(place);
        }
    }
    result.month_games = int(games.size());
    int64_t most = 0;
    for (const Entry& entry : entries) {
        if (entry.seconds_played > most && !entry.name.isEmpty()) most = entry.seconds_played, result.most_played = entry.name;
    }
    return result;
}

void clear() {
    QFile::remove(path());
    QFile::remove(days_path());
}

QString duration(int64_t seconds) {
    if (seconds >= 3600) {
        return QStringLiteral("%1 h %2 min").arg(seconds / 3600).arg((seconds % 3600) / 60);
    }
    if (seconds >= 60) return QStringLiteral("%1 min").arg(seconds / 60);
    return QStringLiteral("%1 s").arg(seconds);
}

QString flag_of(const QString& country_code) {
    // Regional indicator symbols: U+1F1E6 is 'A'.
    QString flag;
    if (country_code.size() != 2) return flag;
    for (const QChar c : country_code.toUpper()) {
        if (c < u'A' || c > u'Z') return {};
        flag.append(QChar::fromUcs4(0x1F1E6 + (c.unicode() - u'A')));
    }
    return flag;
}

QString flag_of_location(const QString& location) {
    const QString country = location.section(QStringLiteral(", "), -1);
    if (country.isEmpty()) return {};
    QString longer;
    for (int t = QLocale::AnyTerritory + 1; t <= QLocale::LastTerritory; ++t) {
        const auto territory = QLocale::Territory(t);
        const QString name = QLocale::territoryToString(territory);
        if (name == country) return flag_of(QLocale::territoryToCode(territory));
        // Qt's name can say more: "Hong Kong SAR".
        if (name.startsWith(country + QLatin1Char(' '))) longer = flag_of(QLocale::territoryToCode(territory));
    }
    return longer;
}

}  // namespace stud::ui::history
