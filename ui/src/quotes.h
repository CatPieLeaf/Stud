#pragma once

#include <QRegularExpression>
#include <QStringList>

#include <string>

namespace stud::ui {

// Stud's lines with the user's own (one a line) after them, or the user's alone when `only`.
inline QStringList with_own_lines(QStringList studs, const std::string& own, bool only) {
    static const QRegularExpression breaks(QStringLiteral("\\s*\\n\\s*"));
    const QStringList lines = QString::fromStdString(own).trimmed().split(breaks, Qt::SkipEmptyParts);
    if (only && !lines.isEmpty()) return lines;
    return studs + lines;
}

}
