#include "log_scrub.h"

#include <QRegularExpression>
#include <QString>

namespace stud::ui {

std::string scrub_log_line(std::string_view line) {
    struct Rule {
        QRegularExpression what;
        QString with;
    };
    // After a name: closing quotes, plain, escaped or URL-encoded, then = or :, then opening quotes.
    static const QString kIs = QStringLiteral(R"re((?:\\*"|%22|\s)*(?:=|:|%3d|%3a)(?:\\*"|%22|\s)*)re");
    static const auto rule = [](const QString& what, const char* with) {
        return Rule{QRegularExpression(what, QRegularExpression::CaseInsensitiveOption), QString::fromLatin1(with)};
    };
    static const Rule kRules[] = {
        // A join ticket is many fields long, so nothing after one is safe to keep.
        rule(QStringLiteral(R"re((ticket(?:\\*"|%22|\s)*(?:=|:|%3d|%3a)).*)re"), "\\1<removed>"),
        rule(QStringLiteral(R"re(_\|WARNING.*)re"), "<removed>"),
        rule(QStringLiteral(R"re(("functionName\\*"\s*:\s*\\*"\w+).*)re"), "\\1\" <removed>"),
        // A page's address: which page, without what it was given or whose it is.
        rule(QStringLiteral(R"re((webkit: loading [^\s?#]+)[?#]\S*)re"), "\\1?<removed>"),
        rule(QStringLiteral(R"re((/users/)\d+)re"), "\\1<removed>"),
        rule(QStringLiteral(R"re(\beyJ[\w-]{8,}(?:\.[\w-]+)*)re"), "<removed>"),
        rule(QStringLiteral(R"re(\b(bearer\s+)[\w.~+/=-]{8,})re"), "\\1<removed>"),
        rule(QStringLiteral(R"re(((?:(?:access|link|auth|verification)_?code|tracker_?id|user_?id\w*|user_?name|)re"
                            R"re(display_?name|e-?mail|password|secret|token|cookie))re") + kIs +
                 QStringLiteral(R"re()(?!null\b|nil\b|true\b|false\b)[^"\\,;|&}\s%]+)re"),
             "\\1<removed>"),
        rule(QStringLiteral(R"re([\w.+-]+@(?!\dx\.)(?:[\w-]+\.)+[a-z]{2,}\b)re"), "<email>"),
        rule(QStringLiteral(R"re(((?-i:/home/|/Users/))(?!Shared\b)[^/\s"']+)re"), "\\1<user>"),
        rule(QStringLiteral(R"re(\b(?-i:Players)\.(?!(?:LocalPlayer|PlayerAdded|PlayerRemoving|MaxPlayers|RespawnTime)\b)\w+)re"), "Players.<player>"),
        // The first half of an address still tells a region from another.
        rule(QStringLiteral(R"re((?<![\w.])(?!127\.|0\.)(\d{1,3}\.\d{1,3})\.\d{1,3}\.\d{1,3}(?![\w]|\.\d))re"), "\\1.x.x"),
        rule(QStringLiteral(R"re((?<![\w:])(?=[a-f:]*\d)(?=[0-9a-f:]*::|(?:[0-9a-f]{1,4}:){4})(?:[0-9a-f]{0,4}:){2,7}[0-9a-f]{1,4}(?![\w:]))re"),
             "<address>"),
    };
    QString text = QString::fromUtf8(line.data(), static_cast<qsizetype>(line.size()));
    for (const Rule& each : kRules) text.replace(each.what, each.with);
    return text.toStdString();
}

bool RepeatedLines::keep(std::string_view line, Clock::time_point now, std::string& summary) {
    if (now - since_ >= std::chrono::minutes(1)) {
        summary = counts();
        since_ = now;
    }
    // Rosemary's own lines are few, and the order of a crash report's matters.
    const bool in_report = line.rfind("  ", 0) == 0 && line.rfind("    ", 0) != 0;
    if (line.empty() || in_report || line.rfind("rosemary: ", 0) == 0) return true;
    // The same words at another time: "<time>,<seconds>,<thread>,<n>,<level> [FLog::...] words".
    std::string_view words = line;
    if (const size_t tag = line.find(" [");
        !line.empty() && line.front() >= '0' && line.front() <= '9' && tag != std::string_view::npos) {
        words = line.substr(tag + 1);
    }
    const auto known = seen_.find(words);
    if (known == seen_.end()) {
        seen_.emplace(words, 0);
        return true;
    }
    ++known->second;
    return false;
}

std::string RepeatedLines::counts() {
    std::string text;
    for (const auto& [words, more] : seen_) {
        if (more > 0) text += "stud: " + std::to_string(more) + " more in the last minute of: " + words + '\n';
    }
    seen_.clear();
    return text;
}

}  // namespace stud::ui
