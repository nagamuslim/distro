# libsystemd-shim: the four libsystemd calls dbus-daemon uses (sd_listen_fds, sd_notify, sd_uid_get_seats, sd_journal_stream_fd), as a static
# library + headers + libsystemd.pc, so dbus can be built with --address=systemd: socket activation without the real libsystemd. Own source, no upstream.
NAME=libsystemd-shim; VERSION=260.0; GIT_URL=local; GIT_TAG=none  # own source in this dir (the fetch hook copies it); LICENSE="MIT"; DESCRIPTION="Minimal libsystemd stand-in (socket activation + notify) for dbus (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1; BUILD_DEPS=""
fetch() { mkdir -p "$SRC"; cp -r "$RECIPE_DIR/src" "$RECIPE_DIR/include" "$SRC/"; }
prepare() { :; }
configure() { mkdir -p "$BUILD"; }
build() { cd "$BUILD"; wasmcc -Os -I"$SRC/include" -c "$SRC/src/sd-shim.c" -o sd-shim.o && llvm-ar-19 rcs libsystemd.a sd-shim.o; }
install() { mkdir -p "$STAGE/lib/pkgconfig" "$STAGE/include"; cp "$BUILD/libsystemd.a" "$STAGE/lib/"; cp -r "$SRC/include/systemd" "$STAGE/include/"
  printf 'prefix=/\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\nName: libsystemd\nDescription: minimal libsystemd stand-in\nVersion: 260\nLibs: -L${libdir} -lsystemd\nCflags: -I${includedir}\n' > "$STAGE/lib/pkgconfig/libsystemd.pc"; }
