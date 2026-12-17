#pragma once

#include <QByteArray>

namespace stud::ui::login {

// GNOME Keyring's text format writes embedded newlines as new lines in the key file.
inline const QByteArray kJarPrefix = QByteArrayLiteral("stud-tsv-v1:");

inline QByteArray encode_jar(const QByteArray& jar) {
    return kJarPrefix + jar.toBase64();
}

inline QByteArray decode_jar(const QByteArray& stored) {
    if (!stored.startsWith(kJarPrefix)) return stored;  // Older versions stored the TSV directly.
    const QByteArray encoded = stored.sliced(kJarPrefix.size());
    const auto jar = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (jar.toBase64() != encoded) return {};
    return jar;
}

}  // namespace stud::ui::login
