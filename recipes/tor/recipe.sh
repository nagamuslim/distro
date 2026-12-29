# tor 0.4.9 from the Ubuntu devel archive
NAME=tor; VERSION=0.4.9.18; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/universe/t/tor/tor_0.4.9.18.orig.tar.gz
SRC_SHA256=d40321e3b9fadd8783e2c9d1606586592f2c65184b1c6e81d1fbe3fd586cdc59
LICENSE="BSD-3-Clause"; DESCRIPTION="Tor daemon and SOCKS proxy"; DEPENDS=""
CONFIGURE_ARGS=(--prefix=/usr --sysconfdir=/etc --localstatedir=/var --disable-asciidoc --disable-manpage --disable-html-manual --disable-unittests
  --disable-tool-name-check --disable-seccomp --disable-libscrypt --disable-systemd --disable-lzma --disable-zstd --disable-module-relay --disable-module-dirauth
  --disable-gcc-hardening --disable-linker-hardening --with-libevent-dir="$DEPS" --with-openssl-dir="$DEPS" --with-zlib-dir="$DEPS" --enable-static-libevent --enable-static-openssl --enable-static-zlib
  tor_cv_time_t_signed=yes ac_cv_func_getresuid=no ac_cv_func_getresgid=no ac_cv_func_get_current_dir_name=no
  ac_cv_header_sys_mman_h=no ac_cv_func_mmap=no ac_cv_func_mlock=no ac_cv_func_mlockall=no ac_cv_func_madvise=no --disable-module-pow)
prepare() { if [ -f "$RECIPE_DIR/wasm-nofork.patch" ]; then patch -d "$SRC" -p1 < "$RECIPE_DIR/wasm-nofork.patch"; fi; }
BUILD_DEPS="libevent"
build() { cd "$BUILD"; make -j"$JOBS" CFLAGS="-Os -include $RECIPE_DIR/nofork.h"; }
