#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace stud::ui {

// Packs `files` into a .tar.gz under one top-level folder named after the archive.
// `client_logs` go under roblox/ with join tickets scrubbed. On failure, `error`
// is user-readable.
// Every line of `log` as scrub_log_line keeps it.
QByteArray scrubbed_log(const QByteArray& log);
bool copy_scrubbed_log(const QString& from, const QString& to);

bool write_log_tarball(const QString& target, const QStringList& files, QString* error,
                       const QStringList& client_logs = {});

}  // namespace stud::ui
