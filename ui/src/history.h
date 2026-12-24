#pragma once

#include <QDate>
#include <QString>

#include <cstdint>
#include <map>
#include <vector>

// One entry per place played through Stud, in ~/.local/share/stud/history.json.
namespace stud::ui::history {

// `location` is "" when unknown.
struct Server {
    QString job;
    QString location;
    int64_t joined = 0;  // Unix seconds
    int64_t seconds = 0;
};

struct Entry {
    QString place;
    QString name;
    QString subplace;  // this place's own name, when it is not the game's start place
    QString icon;  // URL
    QString last_job;
    int64_t last_played = 0;   // Unix seconds
    int64_t seconds_played = 0;
    std::vector<Server> servers;  // most recent first
};

// Most recently played first.
std::vector<Entry> load();

// Adds a session of `place` from `start` to `end` (Unix seconds), and its
// server, at `location`, when `keep_server`.
void record(const QString& place, const QString& name, const QString& subplace, const QString& icon, const QString& job,
            int64_t start, int64_t end, const QString& location, bool keep_server);

// Seconds played of each place on each local day, in ~/.local/share/stud/playtime.json; kept by
// record(), a session over midnight counted on both days.
using Days = std::map<QDate, std::map<QString, int64_t>>;
Days load_days();
void add_to_days(Days& days, const QString& place, int64_t start, int64_t end);

// What the welcome screen says about `days` and `entries` on `today`.
struct Stats {
    int64_t week_seconds = 0;  // since the first day of this week
    int month_games = 0;       // different ones since the first of this month
    QString most_played;       // of all time; empty when nothing was
};
// Also counts what `days` has not: played before it was kept, as far as the servers played on say.
Stats stats(const Days& days, const std::vector<Entry>& entries, const QDate& today);

// The history and the days.
void clear();

// "3 h 12 min", "12 min", "40 s".
QString duration(int64_t seconds);

// A country's flag as an emoji, from its two-letter code; empty for anything else.
QString flag_of(const QString& country_code);

// The flag of a server's `location`, "City, Country" or the country alone.
QString flag_of_location(const QString& location);

}  // namespace stud::ui::history
