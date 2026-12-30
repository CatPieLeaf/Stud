# Copyright 2026 CatPieLeaf
# Distributed under the terms of the GNU Affero General Public License v3 or later

EAPI=8

RUST_MIN_VER="1.99.0"

inherit cmake rust xdg

MINIZ_PV="3.1.2"
MIMALLOC_PV="3.7.2"

DESCRIPTION="Play and create games on Roblox"
HOMEPAGE="https://github.com/CatPieLeaf/Stud"
SRC_URI="
	https://github.com/CatPieLeaf/Stud/archive/refs/tags/${PV}.tar.gz -> ${P}.tar.gz
	https://github.com/richgel999/miniz/archive/refs/tags/${MINIZ_PV}.tar.gz -> miniz-${MINIZ_PV}.tar.gz
	https://github.com/microsoft/mimalloc/archive/refs/tags/v${MIMALLOC_PV}.tar.gz -> mimalloc-${MIMALLOC_PV}.tar.gz
"
S="${WORKDIR}/Stud-${PV}"

LICENSE="AGPL-3+ GPL-3 LGPL-3+ Apache-2.0 BSD MIT"
SLOT="0"
KEYWORDS="~amd64"
IUSE="test"
# Rosemary, its git dependencies and OpenFG are fetched while it builds.
RESTRICT="network-sandbox !test? ( test )"

# SDL3, the Vulkan loader and FFmpeg are opened by name, not linked.
RDEPEND="
	app-crypt/libsecret
	dev-libs/openssl:=
	>=dev-qt/qtbase-6.10:6[dbus,gui,network,ssl,wayland,widgets,X]
	>=dev-qt/qtmultimedia-6.10:6
	games-util/gamemode
	kde-frameworks/kwindowsystem:6[wayland,X]
	kde-plasma/layer-shell-qt:6
	>=media-libs/libsdl3-3.4[opengl,vulkan,wayland,X]
	media-libs/vulkan-loader[wayland,X]
	media-video/ffmpeg:=
	net-misc/curl
	virtual/libudev:=
	virtual/zlib:=
	x11-libs/libxkbcommon
"
DEPEND="${RDEPEND}"
BDEPEND="
	llvm-core/clang
	llvm-core/lld
	dev-qt/qttools:6[linguist]
	dev-vcs/git
	dev-util/glslang
	dev-util/vulkan-headers
	media-libs/shaderc
	virtual/pkgconfig
"

src_configure() {
	export CC=clang CXX=clang++
	local mycmakeargs=(
		-DBUILD_SHARED_LIBS=OFF
		-DFETCHCONTENT_SOURCE_DIR_MINIZ="${WORKDIR}/miniz-${MINIZ_PV}"
		-DFETCHCONTENT_SOURCE_DIR_MIMALLOC="${WORKDIR}/mimalloc-${MIMALLOC_PV}"
		-DSTUD_BUILD_TESTS=$(usex test)
		-DSTUD_VERSION="${PV}"
	)
	cmake_src_configure
}

src_compile() {
	export CARGO_HOME="${T}/cargo"
	cmake_src_compile
}

src_install() {
	# Not the install target: it would look for a newer Rosemary first.
	DESTDIR="${D}" cmake --install "${BUILD_DIR}" || die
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
