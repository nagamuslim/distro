# python 3.15.2 wasm32 apk: backup of how it was built (written 2026-12-08)
Result: python-3.15.2-r0.apk (sha256 0d2131a17086ad9c15aa6d5523af52c5585b3bc48be19d31527c6273ac5febf4)

Toolchain (NO nix): apt clang-19 lld-19 llvm-19 libclang-rt-19-dev-wasm32 rsync flex bison bc cpio meson ninja-build libssl-dev zlib1g-dev fakeroot
1. musl:   git fetch tombl/musl 637b0d25dafa7e4740357f25fb0b5e3949f1ed1f; patch -p1 < systemd-wasm-port/patches/musl/0001-stdio-write-skip-empty-iov.patch
           config.mak: ARCH=wasm32 prefix=$W/sysroot syslibdir=$W/sysroot ; PATH with symlinks clang->clang-19, llvm-ar->llvm-ar-19 ...; make; make install-libs install-headers
2. kernel headers: tombl/linux d1911fddcb0169823f16089daf4bb6a904515f36: make ARCH=wasm HOSTCC=gcc headers_install INSTALL_HDR_PATH=$W/khdr ; cp -rn khdr/include/* sysroot/include/ (musl wins)
3. deps (zlib bzip2 xz sqlite3 readline ncurses openssl) = extract the lowland apks with systemd-wasm-port/build/apkx.py into $W/deps
4. wasmcc (this dir): clang-19 wrapper, --target=wasm32 + -D__linux__ etc. (stock clang rejects the *-linux-musl triple). Do NOT enable -Qunused-arguments (it breaks configure's -msse probes).
5. host python: native build of the SAME patched source (patch = process-posix-spawn-3.15.2.patch applied to v3.15.2)
6. build-python315.sh (this dir) -> make install DESTDIR=stage -> rewrite /home/claude paths in config-3.15/Makefile, config.c, _sysconfigdata__linux_.py, _sysconfig_vars__linux_.json
7. pack: fakeroot -- sh -c 'chown -R 0:0 root; exec "$@"' -- apk mkpkg --compression deflate:9 --files root --info name:python --info version:3.15.2-r0 --info arch:wasm32 --info description:python --info license:unknown --info origin:python "--info" "depends:ncurses openssl" --output python-3.15.2-r0.apk   (native apk-tools 3.0.5 = commit b5a31c0d865342ad80be10d68f1bb3d3ad9b0866, github.com/alpinelinux/apk-tools tag v3.0.5)
Tests: run_t315.py/guest_t315.py (27/27), run_offi.py (repo python-test.sh test.py + multiprocessing-test.py: PYOK, MPOK), srv.py serves sdnetweb with COOP/COEP. URL: terminal.html?with=./extra-python315.cpio&cpus=1
Nix: lowland-python-3.15.2.diff (git apply on tombl/distro 77a4594) is UNTESTED with nix.
