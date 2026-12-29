# Native wasm32 torsocks: a static library to link into programs (there is no LD_PRELOAD here).
NAME=torsocks-native; VERSION=0.2
LICENSE="GPL-2.0-only"; DESCRIPTION="Link-time Tor wrapper for native programs"; DEPENDS=""; INSTALL_DEP=1
GIT_URL=local; GIT_TAG=local   # sources live in this folder; fetch() downloads nothing
fetch() { rm -rf "$SRC"; mkdir -p "$SRC"; }
configure() { :; }
build() { mkdir -p "$BUILD"; wasmcc -Os -Wall -c "$RECIPE_DIR/torwrap.c" -o "$BUILD/torwrap.o"; "${AR:-llvm-ar-19}" rcs "$BUILD/libtorwrap.a" "$BUILD/torwrap.o"; }
install() { rm -rf "$STAGE"; mkdir -p "$STAGE/lib" "$STAGE/usr/bin"; cp "$BUILD/libtorwrap.a" "$STAGE/lib/"; cp "$RECIPE_DIR/torsocks-ldflags" "$STAGE/usr/bin/"; chmod 755 "$STAGE/usr/bin/torsocks-ldflags"; }
BUILD_DEPS=""
