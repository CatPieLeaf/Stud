#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

// Frame generation for Roblox through a Vulkan layer someone else makes: MAKO FG
// (github.com/eugeniosegala/MAKO) or OpenFG (github.com/sky-is-green/openfg).
//
// MAKO is never shipped with Stud. Its MAKO FG model and runtime are CC BY-NC 4.0 with a
// "research and educational use" condition and a closed binary, so Stud downloads the
// official Renderer archive from MAKO's own releases when the user asks (as TinkerGame
// does), checks it against the sha256 GitHub publishes for it when the list came from GitHub
// rather than jsDelivr, and unpacks it into Stud's data folder. Roblox then starts through that copy's own mako-launch, which finds its
// layer next to itself. MAKO's installer is NOT run: besides copying files it edits Steam's
// Remote Play client, Decky and desktop entries, and opens MAKO's own settings window.
//
// OpenFG publishes no binaries (it is source-only as of 0.1.0-preview1), so Stud uses an
// OpenFG the user installed and tells them when a newer release is out.
namespace stud::ui::framegen {

enum class Tool { Mako, OpenFg };

struct Release {
    QString version;    // "5.5.0"
    QUrl page;          // the release's page on GitHub
    QUrl archive;       // MAKO only: the Linux archive
    QByteArray sha256;  // MAKO only: the archive's sha256, lowercase hex
};

// The newest release of `tool` in the body of GitHub's releases list; nullopt when none
// qualifies. A MAKO release counts only with a Linux archive and its sha256.
std::optional<Release> newest(Tool tool, const QByteArray& releases_json);

// The same from jsDelivr's list of the repository's tags. jsDelivr carries no release files
// and no checksums, so a MAKO archive is GitHub's plain download link with no sha256.
std::optional<Release> newest_tag(Tool tool, const QByteArray& jsdelivr_json);

// Whether version `a` is newer than `b`, by their leading numbers: "0.1.0-preview1" is 0.1.0.
bool newer(const QString& a, const QString& b);

// The version installed, empty when there is none. For MAKO only Stud's own copy counts.
QString installed_version(Tool tool);

// The mako-launch of Stud's copy of MAKO; empty when it isn't downloaded.
QString mako_launch();

// MAKO's own icon from Stud's copy; empty when it isn't downloaded.
QString mako_icon();

// Fetches `tool`'s newest release from GitHub.
void fetch_newest(Tool tool, std::function<void(const std::optional<Release>& release, const QString& error)> done);

// Downloads, verifies and unpacks a MAKO release over Stud's copy. `done` gets an error, or empty.
void install_mako(const Release& release, std::function<void(const QString& error)> done);

}
