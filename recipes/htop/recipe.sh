# htop from the official upstream repo (github.com/htop-dev/htop), release tag
NAME=htop; VERSION=3.5.3; GIT_URL=https://github.com/htop-dev/htop.git; GIT_TAG=$VERSION
DEPENDS="ncurses"; LICENSE="GPL-2.0-or-later"; DESCRIPTION="interactive process viewer"
CONFIGURE_ARGS=()
prepare() {   # wasm has no fork(): htop's lsof/strace/OpenRC helpers use posix_spawnp instead (patch is idempotent)
  cd "$SRC"; cp "$RECIPE_DIR/WasmSpawn.h" "$SRC/WasmSpawn.h"; git apply --check -R "$RECIPE_DIR/0001-posix_spawn-instead-of-fork.patch" 2>/dev/null || git apply "$RECIPE_DIR/0001-posix_spawn-instead-of-fork.patch"
  [ -f configure ] || ./autogen.sh
}
TEST_CMDS=('htop --version')
TEST_SCENARIO=htop.scn
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
