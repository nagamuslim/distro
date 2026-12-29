# kwemu-run: run aarch64 Linux programs on wasm32. Zig builds unkernel's CPU emulator; kwemu_user.c + syscalls.h
# forward syscalls to the host kernel (fork, exec, dynamic ELF, demand-paged host RAM). kwdeb unpacks .deb files.
NAME=kwemu-run; VERSION=0.4
GIT_URL=https://github.com/pithings/unkernel; GIT_TAG=0de96fdaf0eb216e63bee9013f7e59dd2b897eb8   # a commit, so fetch() is overridden
LICENSE="GPL-2.0-only"; DESCRIPTION="aarch64 user-mode emulator (experimental)"; DEPENDS="zstd"
fetch() {
  rm -rf "$SRC"; git init -q "$SRC"; git -C "$SRC" fetch -q --depth 1 "$GIT_URL" "$GIT_TAG"; git -C "$SRC" checkout -q FETCH_HEAD
  [ "$(git -C "$SRC" rev-parse HEAD)" = "$GIT_TAG" ]
  pip3 install -q --target "$WORK/zig" ziglang==0.16.0
}
prepare() { for p in "$RECIPE_DIR"/*.patch; do git -C "$SRC" apply "$p"; done; }
configure() { :; }
build() {
  cd "$SRC"; PYTHONPATH="$WORK/zig" python3 -m ziglang build install --prefix "$BUILD"
  # --no-check-features: Zig objects lack the atomics feature; acceptable only because the emulator is single-threaded.
  # max memory: the wasm32 ceiling; pages are taken from the host only as the guest touches them.
  WASM_MAX_MEMORY=4294901760 wasmcc -Os -I"$SRC/include" -I"$RECIPE_DIR" "$RECIPE_DIR/kwemu_user.c" "$BUILD/lib/kwemu.o" -Wl,--no-check-features $(TORWRAP_LIB="$DEPS/lib/libtorwrap.a" sh "$RECIPE_DIR/../torsocks-native/torsocks-ldflags") -o "$BUILD/kwemu-run"
}
install() { rm -rf "$STAGE"; mkdir -p "$STAGE/usr/bin" "$STAGE/usr/share/licenses/kwemu-run"; cp "$BUILD/kwemu-run" "$STAGE/usr/bin/"; cp "$RECIPE_DIR/kwdeb" "$STAGE/usr/bin/"; chmod 755 "$STAGE/usr/bin/kwdeb"; printf '#!/bin/sh\n# arm64 programs with all TCP through Tor (127.0.0.1:9050), DNS included, no UDP\nKWEMU_TOR=1 exec kwemu-run "$@"\n' > "$STAGE/usr/bin/torsocks"; chmod 755 "$STAGE/usr/bin/torsocks"; cp "$SRC/LICENSE" "$STAGE/usr/share/licenses/kwemu-run/"; }
BUILD_DEPS="torsocks-native"
