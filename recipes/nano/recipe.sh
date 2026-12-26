# GNU nano from the GitHub mirror vapier/nano (savannah is not reachable from the sandbox; tags mirror upstream, NOT verified against savannah)
NAME=nano; VERSION=9.4; GIT_URL=https://github.com/vapier/nano.git; GIT_TAG=v$VERSION
DEPENDS="ncurses"; LICENSE="GPL-3.0-or-later"; DESCRIPTION="GNU nano text editor"
CONFIGURE_ARGS=(--sysconfdir=/etc --disable-nls --disable-libmagic --disable-speller --enable-utf8)
prepare() {   # autogen.sh pins GNULIB itself; fetch that exact commit from the GitHub mirror before running it (Savannah is unreachable in the build sandbox)
  cd "$SRC"
  h=$(sed -n 's/^gnulib_hash="\(.*\)"$/\1/p' autogen.sh)
  fetch_gnulib "${h:?no gnulib_hash in autogen.sh}" "$SRC/gnulib"
  [ -f configure ] || ./autogen.sh
}
TEST_CMDS=('nano --version')
TEST_SCENARIO=nano.scn
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
