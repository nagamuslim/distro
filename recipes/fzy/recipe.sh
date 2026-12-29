NAME=fzy; VERSION=1.1; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/universe/f/fzy/fzy_1.1.orig.tar.gz
SRC_SHA256=93d300d9c6c7063b2c6bda4e08a9704a029ec33f609718cd95443d1a890aff4e
LICENSE="MIT"; DESCRIPTION="Fuzzy finder for the terminal"; DEPENDS=""
configure() { :; }
build() { cd "$SRC"; make CC=wasmcc -j"$JOBS" fzy; }
install() { rm -rf "$STAGE"; mkdir -p "$STAGE/usr/bin"; cp "$SRC/fzy" "$STAGE/usr/bin/"; }
BUILD_DEPS=""
