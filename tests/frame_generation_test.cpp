#include "frame_generation.h"

#include "check.h"

using stud::ui::framegen::newer;
using stud::ui::framegen::newest;
using stud::ui::framegen::Tool;

// The shape of GitHub's releases list for MAKO, trimmed: its Decky plugin shares the
// repository, and a Renderer prerelease must not count.
static const char* kMako = R"([
  {"draft": false, "prerelease": false, "tag_name": "plugin-v5.6.0",
   "html_url": "https://github.com/eugeniosegala/MAKO/releases/tag/plugin-v5.6.0",
   "assets": [{"name": "MAKO-Decky-v5.6.0.zip", "digest": "sha256:ef84",
               "browser_download_url": "https://github.com/eugeniosegala/MAKO/releases/download/plugin-v5.6.0/MAKO-Decky-v5.6.0.zip"}]},
  {"draft": false, "prerelease": true, "tag_name": "render-v5.6.0-rc1",
   "html_url": "https://github.com/eugeniosegala/MAKO/releases/tag/render-v5.6.0-rc1",
   "assets": [{"name": "MAKO-Renderer-v5.6.0-linux.tar.xz", "digest": "sha256:aaaa",
               "browser_download_url": "https://example.invalid/rc.tar.xz"}]},
  {"draft": false, "prerelease": false, "tag_name": "render-v5.5.0",
   "html_url": "https://github.com/eugeniosegala/MAKO/releases/tag/render-v5.5.0",
   "assets": [{"name": "mako-renderer-bin-5.5.0-1-x86_64.pkg.tar.zst", "digest": "sha256:0d54",
               "browser_download_url": "https://github.com/eugeniosegala/MAKO/releases/download/render-v5.5.0/mako-renderer-bin-5.5.0-1-x86_64.pkg.tar.zst"},
              {"name": "MAKO-Renderer-v5.5.0-flatpaks.tar.xz", "digest": "sha256:9b50",
               "browser_download_url": "https://github.com/eugeniosegala/MAKO/releases/download/render-v5.5.0/MAKO-Renderer-v5.5.0-flatpaks.tar.xz"},
              {"name": "MAKO-Renderer-v5.5.0-linux.tar.xz", "digest": "sha256:4F6D8A17",
               "browser_download_url": "https://github.com/eugeniosegala/MAKO/releases/download/render-v5.5.0/MAKO-Renderer-v5.5.0-linux.tar.xz"}]}
])";

static const char* kOpenFg = R"([
  {"draft": true, "prerelease": false, "tag_name": "v0.2.0", "html_url": "https://example.invalid/draft"},
  {"draft": false, "prerelease": true, "tag_name": "v0.1.0-preview1",
   "html_url": "https://github.com/sky-is-green/openfg/releases/tag/v0.1.0-preview1"}
])";

int main() {
    const auto mako = newest(Tool::Mako, kMako);
    check(mako.has_value(), "a MAKO Renderer release is found past the Decky plugin and a prerelease");
    check_eq(mako->version.toStdString(), "5.5.0", "its version comes from the archive's name");
    check_eq(mako->archive.toString().toStdString(),
             "https://github.com/eugeniosegala/MAKO/releases/download/render-v5.5.0/MAKO-Renderer-v5.5.0-linux.tar.xz",
             "the Linux archive, not the Arch package or the Flatpak one");
    check_eq(mako->sha256.toStdString(), "4f6d8a17", "the checksum, lowercased, without its prefix");

    const QByteArray unsigned_release = QByteArray(kMako).replace("sha256:4F6D8A17", "");
    check(!newest(Tool::Mako, unsigned_release).has_value(), "a MAKO archive without a checksum is refused");
    check(!newest(Tool::Mako, "not json").has_value(), "a broken answer is no release");

    const auto openfg = newest(Tool::OpenFg, kOpenFg);
    check(openfg.has_value(), "OpenFG's preview release counts, and its draft doesn't");
    check_eq(openfg->version.toStdString(), "0.1.0-preview1", "OpenFG's version is its tag without the v");
    check(openfg->archive.isEmpty(), "OpenFG has nothing to download");

    check(newer("5.6.0", "5.5.0"), "5.6.0 is newer than 5.5.0");
    check(newer("5.10.0", "5.9.1"), "versions compare by number, not text");
    check(!newer("5.5.0", "5.5.0"), "the same version is not newer");
    check(!newer("0.1.0-preview1", "0.1.0"), "a preview of 0.1.0 is not newer than an installed 0.1.0");
    check(newer("0.2.0", "0.1.0"), "0.2.0 is newer than 0.1.0");
    check(newer("1.0", ""), "anything is newer than nothing installed");

    const auto listed = stud::ui::framegen::newest_tag(Tool::Mako, R"({"versions": [
        {"version": "decky-v1.2.0"}, {"version": "render-v5.6.0-rc1"}, {"version": "render-v5.5.0"}]})");
    check(listed.has_value(), "jsDelivr's tag list gives a MAKO Renderer release past the Decky plugin and an rc");
    check_eq(listed->version.toStdString(), "5.5.0", "its version comes from the tag");
    check_eq(listed->archive.toString().toStdString(),
             "https://github.com/eugeniosegala/MAKO/releases/download/render-v5.5.0/MAKO-Renderer-v5.5.0-linux.tar.xz",
             "the archive is GitHub's own download link for that tag");
    const auto listed_openfg = stud::ui::framegen::newest_tag(Tool::OpenFg, R"({"versions": [{"version": "0.1.0-preview1"}]})");
    check(listed_openfg && listed_openfg->version == QStringLiteral("0.1.0-preview1"), "OpenFG's tag is its version");
    return 0;
}
