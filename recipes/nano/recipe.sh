# GNU nano from the GitHub mirror vapier/nano (savannah is not reachable from the sandbox; tags mirror upstream, NOT verified against savannah)
NAME=nano; VERSION=9.4; GIT_URL=https://github.com/vapier/nano.git; GIT_TAG=v$VERSION
DEPENDS="ncurses"; LICENSE="GPL-3.0-or-later"; DESCRIPTION="GNU nano text editor"
CONFIGURE_ARGS=(--sysconfdir=/etc --disable-nls --disable-libmagic --disable-speller --enable-utf8)
GNULIB_HASH=d89ea630c1318a1a595aa3aff169586f4e626274      # pinned in nano's autogen.sh
prepare() {   # a git tree has no ./configure: autogen.sh clones gnulib from git://git.sv.gnu.org (blocked), so provide the exact commit from the GitHub mirror
  cd "$SRC"; fetch_gnulib "$GNULIB_HASH" "$SRC/gnulib"; [ -f configure ] || ./autogen.sh
}
TEST_CMDS=('nano --version')
TEST_SCENARIO=nano.scn
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
