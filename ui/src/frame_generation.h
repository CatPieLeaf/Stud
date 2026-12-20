#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <functional>
#include <optional>

// Frame generation for Roblox: MAKO FG (github.com/eugeniosegala/MAKO), downloaded into
// <data>/frame-generation/mako, or OpenFG (github.com/sky-is-green/openfg), built with Stud
// from openfg/.
namespace stud::ui::framegen {

struct Release {
    QString version;
    QUrl page;
    QUrl archive;
    // The archive's SHA-256, in lowercase hex. Empty when only jsDelivr answered;
    // install_mako then asks GitHub for it.
    QByteArray sha256;
};

// MAKO's newest stable Renderer in GitHub's releases list.
std::optional<Release> newest(const QByteArray& releases_json);

// The same from jsDelivr's list of tags, for when GitHub's API is out of reach.
std::optional<Release> newest_tag(const QByteArray& jsdelivr_json);

bool newer(const QString& a, const QString& b);

// The MAKO Stud downloaded, or empty.
QString mako_version();

QString mako_launch();

QString mako_icon();

// The folder of OpenFG's Vulkan layer, or empty when Stud came without it.
QString openfg_layer();

// The frame rate real and generated frames add up to on a screen of `refresh` Hz. Just under
// it, so frames never queue behind the screen and hold Roblox back.
int target_fps(double refresh);

void fetch_newest(std::function<void(const std::optional<Release>& release, const QString& error)> done);

void install_mako(const Release& release, std::function<void(const QString& error)> done);

}
