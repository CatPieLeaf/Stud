#!/bin/bash
# Builds games-util/stud from this tree as a Gentoo binary package, inside a gentoo/stage3
# container with the tree at /work (read-only is fine): build-package.sh <version> <output dir>.
# Dependencies come from Gentoo's own binary packages where they match.
set -euo pipefail
version="$1" output="$2"
overlay=/var/db/repos/stud

[ -d /var/db/repos/gentoo/profiles ] || emerge-webrsync -q
eselect profile set default/linux/amd64/23.0/desktop/plasma
getuto >/dev/null
mkdir -p /etc/portage/{repos.conf,package.accept_keywords,package.use}
printf '[stud]\nlocation = %s\nauto-sync = no\n' "$overlay" > /etc/portage/repos.conf/stud.conf
echo '*/*::stud ~amd64' > /etc/portage/package.accept_keywords/stud
echo 'ACCEPT_LICENSE="*"' >> /etc/portage/make.conf
# A container in CI may not make namespaces.
echo 'FEATURES="getbinpkg -ipc-sandbox -mount-sandbox -network-sandbox -pid-sandbox"' >> /etc/portage/make.conf

rm -rf "$overlay"
cp -r /work/packaging/gentoo "$overlay"
# The tree itself as the release's source archive, which does not exist yet.
distdir="$(portageq envvar DISTDIR)"
tar -C /work --exclude=./.git --exclude='./build*' --exclude=./install-tree --exclude=./artifacts \
  --transform "s,^\.,Stud-$version," -czf "$distdir/stud-$version.tar.gz" .
ebuild="$overlay/games-util/stud/stud-$version.ebuild"
[ -f "$ebuild" ] || mv "$overlay"/games-util/stud/stud-*.ebuild "$ebuild"
# A published version's checksum is listed already, and Portage would download that archive over this one.
sed -i '/^DIST stud-/d' "$overlay/games-util/stud/Manifest"
ebuild "$ebuild" manifest

# Ready-made packages, so they install side by side.
emerge --quiet-build --jobs="$(nproc)" --onlydeps --with-bdeps=y --autounmask=y --autounmask-write=y --autounmask-continue=y \
  "=games-util/stud-$version"
emerge --buildpkgonly --nodeps "=games-util/stud-$version"
cp "$(portageq envvar PKGDIR)"/games-util/stud/stud-"$version"*.gpkg.tar "$output/"
