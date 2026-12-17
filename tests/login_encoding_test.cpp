#include "login_encoding.h"
#include "check.h"

int main() {
    using namespace stud::ui::login;

    const QByteArray jar = "first\tred\nsecond\tblue\\green\r\n";
    const QByteArray stored = encode_jar(jar);
    check(!stored.contains('\n') && !stored.contains('\r') && !stored.contains('\\'),
          "the stored value fits on one keyring line without escapes");
    check(decode_jar(stored) == jar, "keeps every byte of the TSV");
    check(decode_jar(jar) == jar, "reads an existing unencoded login");
    check(decode_jar(kJarPrefix + "!!!").isEmpty(), "rejects invalid base64");
    check(decode_jar(kJarPrefix + "YQ").isEmpty(), "rejects missing padding");
    return 0;
}
