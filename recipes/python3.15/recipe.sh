# CPython 3.15 for wasm32-linux, from the Ubuntu devel orig tarball (python3.15 3.15.3), patched to run without fork() (posix_spawn).
# STATUS: DRAFT, NOT RUN. Derived from the 3.15.2 backup (27/27 guest tests then). What WAS checked here: the patch applies to 3.15.3 (patch --dry-run, offsets only).
# Package name python3.15 + `make altinstall` => /usr/bin/python3.15 only (no python / python3 symlinks), so it installs next to the prebuilt `python` (3.13.x) apk.
# Needs in deps/ (seed apks, installed by CI): zlib bzip2 xz sqlite3 readline ncurses openssl.
NAME=python3.15; VERSION=3.15.3; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/p/python3.15/python3.15_3.15.3.orig.tar.xz
SRC_SHA256=56662f9aa410e0477977b21dcda5f81884e5e0083c915e7259d2f4ccde4fb1a8   # sha512 598fed4b...5e6ff5d matched the signed Sources index
LICENSE="PSF-2.0"; DESCRIPTION="Python 3.15 (no fork: subprocess/multiprocessing via posix_spawn)"; DEPENDS="ncurses openssl zlib bzip2 xz sqlite3 readline"
export WASM_MAX_MEMORY=1073741824
prepare() {
  cd "$SRC" && patch -p1 < "$RECIPE_DIR/process-posix-spawn.patch"
  # host python = native build of the SAME patched source (cross builds need --with-build-python of the same version)
  mkdir -p "$WORK/hostpy" && cd "$WORK/hostpy" && "$SRC/configure" -q --without-ensurepip >/dev/null && make -j"$JOBS" python >/dev/null && ls -la python
}
configure() {
  mkdir -p "$BUILD" && cd "$BUILD"
  export CC=wasmcc AR=llvm-ar-19 RANLIB=llvm-ranlib-19 READELF=llvm-readelf-19 OPT="-DNDEBUG -fwrapv -O2" CFLAGS="-DHAVE_POSIX_SPAWN_FILE_ACTIONS_ADDCHDIR_NP=1"
  export CPPFLAGS="-I$DEPS/include" LDFLAGS="-L$DEPS/lib" LIBREADLINE_LIBS="-lreadline -lncursesw" CURSES_CFLAGS="-I$DEPS/include/ncursesw" PANEL_CFLAGS="-I$DEPS/include/ncursesw" PKG_CONFIG_LIBDIR=/nonexistent PKG_CONFIG_PATH=
  "$SRC/configure" --build="$("$SRC/config.guess")" --host=wasm32-unknown-linux-musl --prefix=/usr --disable-shared --with-build-python="$WORK/hostpy/python" \
    --with-ensurepip=no --disable-test-modules --without-mimalloc --without-remote-debug --with-system-libmpdec=no --with-openssl="$DEPS" \
    ac_cv_file__dev_ptmx=yes ac_cv_file__dev_ptc=no ac_cv_buggy_getaddrinfo=no ac_cv_posix_semaphores_enabled=yes ac_cv_broken_sem_getvalue=no \
    py_cv_module__posixsubprocess=n/a py_cv_module_mmap=n/a py_cv_module__ctypes=n/a py_cv_module__posixshmem=n/a py_cv_module__remote_debugging=n/a
}
build()   { cd "$BUILD" && make -j"$JOBS"; }
install() { cd "$BUILD" && rm -rf "$STAGE" && make altinstall DESTDIR="$STAGE"; }
post_install() {
  cd "$STAGE" && cp "$RECIPE_DIR/mmap.py" usr/lib/python3.15/site-packages/mmap.py   # kernel returns ENOSYS for mmap: pure-python shim so pip's cachecontrol imports
  grep -rIl -e "$SRC" -e "$BUILD" -e "$DEPS" -e "$WORK" usr 2>/dev/null | xargs -r sed -i "s#$SRC#/src#g; s#$BUILD#/build#g; s#$DEPS#/#g; s#$WORK#/build#g"   # sysconfigdata, Makefile, config.c embed build paths
}
test_prepare() { cp "$RECIPE_DIR/smoke-test.py" .; }
TEST_DATA=(smoke-test.py=/root/smoke-test.py)
TEST_CMDS=('python3.15 /root/smoke-test.py 2>&1 | tail -40')
