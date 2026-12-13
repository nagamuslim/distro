#!/bin/bash
# Cross-build CPython 3.15.2 (patched) for wasm32 Linux with stock clang-19 + tombl/musl sysroot.
set -e
W=/home/claude/work
export PATH=$W/llb:$PATH
export SYSROOT=$W/sysroot WASM_MAX_MEMORY=1073741824      # 1 GiB, as in the official recipe (maxMemory)
DEPS=$W/deps SRC=/home/claude/py315/cpython B=$W/pybuild
HOSTPY=${HOSTPY:-/home/claude/py315/build/python}           # host python built from the SAME patched source
mkdir -p $B && cd $B
export CC=$W/tc/wasmcc AR=llvm-ar RANLIB=llvm-ranlib READELF=llvm-readelf STRIP=llvm-strip
export OPT="-DNDEBUG -fwrapv -O2"
export CFLAGS="-DHAVE_POSIX_SPAWN_FILE_ACTIONS_ADDCHDIR_NP=1"
export CPPFLAGS="-I$DEPS/include"
export LDFLAGS="-L$DEPS/lib"
export LIBREADLINE_LIBS="-lreadline -lncursesw"
export CURSES_CFLAGS="-I$DEPS/include/ncursesw" PANEL_CFLAGS="-I$DEPS/include/ncursesw"
export PKG_CONFIG_LIBDIR=/nonexistent PKG_CONFIG_PATH=
if [ ! -f Makefile ]; then
$SRC/configure --build=$($SRC/config.guess) --host=wasm32-unknown-linux-musl \
  --prefix=/usr --disable-shared --with-build-python=$HOSTPY \
  --with-ensurepip=no --disable-test-modules --without-mimalloc --without-remote-debug \
  --with-system-libmpdec=no \
  --with-openssl=$DEPS \
  ac_cv_file__dev_ptmx=yes ac_cv_file__dev_ptc=no ac_cv_buggy_getaddrinfo=no \
  ac_cv_posix_semaphores_enabled=yes ac_cv_broken_sem_getvalue=no \
  py_cv_module__posixsubprocess=n/a py_cv_module_mmap=n/a py_cv_module__ctypes=n/a \
  py_cv_module__posixshmem=n/a py_cv_module__remote_debugging=n/a
fi
make -j2
echo BUILD-DONE
