# Copyright 2026 CatPieLeaf
# Distributed under the terms of the GNU Affero General Public License v3 or later

EAPI=8

inherit cmake unpacker xdg

MY_PN="${PN%-bin}"
MY_P="${MY_PN}-${PV}"
MINIZ_PV="3.1.2"
MIMALLOC_PV="3.7.2"

DESCRIPTION="Play and create games on Roblox (with the release's build of Rosemary)"
HOMEPAGE="https://github.com/CatPieLeaf/Stud"
SRC_URI="
	https://github.com/CatPieLeaf/Stud/releases/download/${PV}/${MY_P}-x86_64.tar.zst
	https://github.com/CatPieLeaf/Stud/archive/refs/tags/${PV}.tar.gz -> ${MY_P}.tar.gz
	https://github.com/richgel999/miniz/archive/refs/tags/${MINIZ_PV}.tar.gz -> miniz-${MINIZ_PV}.tar.gz
	https://github.com/microsoft/mimalloc/archive/refs/tags/v${MIMALLOC_PV}.tar.gz -> mimalloc-${MIMALLOC_PV}.tar.gz
"
S="${WORKDIR}/Stud-${PV}"

LICENSE="AGPL-3+ GPL-3 LGPL-3+ Apache-2.0 BSD MIT"
SLOT="0"
KEYWORDS="-* ~amd64"
RESTRICT="strip"

# SDL3, the Vulkan loader and FFmpeg are opened by name, not linked. The release is built
# against glibc 2.43.
RDEPEND="
	!games-util/stud
	app-crypt/libsecret
	dev-libs/openssl:=
	>=dev-qt/qtbase-6.10:6[dbus,gui,network,ssl,wayland,widgets,X]
	>=dev-qt/qtmultimedia-6.10:6
	games-util/gamemode
	kde-frameworks/kwindowsystem:6[wayland,X]
	kde-plasma/layer-shell-qt:6
	>=media-libs/libsdl3-3.4[opengl,vulkan,wayland,X]
	media-libs/vulkan-loader[wayland,X]
	media-video/ffmpeg
	net-misc/curl
	>=sys-libs/glibc-2.43
	virtual/libudev
	virtual/zlib
	x11-libs/libxkbcommon
"
DEPEND="${RDEPEND}"
BDEPEND="
	llvm-core/clang
	llvm-core/lld
	$(unpacker_src_uri_depends)
	dev-qt/qttools:6[linguist]
	virtual/pkgconfig
"

QA_PREBUILT="usr/libexec/stud/rosemary"

# The launcher is built here, against this system's Qt; Rosemary links no Qt and is the
# release's.
src_configure() {
	export CC=clang CXX=clang++
	local mycmakeargs=(
		-DBUILD_SHARED_LIBS=OFF
		-DFETCHCONTENT_SOURCE_DIR_MINIZ="${WORKDIR}/miniz-${MINIZ_PV}"
		-DFETCHCONTENT_SOURCE_DIR_MIMALLOC="${WORKDIR}/mimalloc-${MIMALLOC_PV}"
		-DSTUD_BUILD_ROSEMARY=OFF
		-DSTUD_BUILD_TESTS=OFF
		-DSTUD_VERSION="${PV}"
	)
	cmake_src_configure
}

src_install() {
	cp -a "${WORKDIR}/usr" "${ED}/" || die
	exeinto /usr/bin
	newexe "${BUILD_DIR}/ui/stud-ui" stud
}

pkg_postinst() {
	xdg_pkg_postinst
	if ! has_version net-libs/wpewebkit:2.0; then
		elog "Roblox's sign-in and web pages need WPE WebKit: net-libs/wpewebkit, in the GURU"
		elog "repository. It is a long build. Stud uses it once it is installed:"
		elog "  eselect repository enable guru && emaint sync -r guru"
		elog "  emerge --ask net-libs/wpewebkit"
	fi
}
