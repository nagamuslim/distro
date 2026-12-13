# lowland-port-kit: port a package to a wasm32-linux apk without Nix, without configuring clang, without building apk-tools

## Start (about 2 minutes on a fresh Ubuntu 24.04 x86_64 sandbox)
    tar xzf lowland-port-kit.tar.gz && cd lowland-port-kit
    ./setup.sh            # apt: clang-19, lld, wasm compiler-rt, fakeroot, cpio, autotools + Thorium/selenium via the browser skill
    . ./env.sh            # every session (bash or dash; in dash run it from the kit dir or export KIT first)

## One command from upstream tag to a tested apk
    wasm-port recipes/nano --web /path/to/sdnetweb      # fetch -> prepare -> configure -> build -> install -> pack -> test
    wasm-port recipes/htop --web /path/to/sdnetweb --from build     # resume from a step (or --only STEP)
`--web` is the unzipped `sdnetweb/` of systemd-wasm-networking (the real guest used for the test). Without it the test step is skipped and
the apk is **not** verified. Work dir: `~/port-work/NAME` (`src build stage out log/<step>.log`). Long builds: `setsid nohup wasm-port ... > log 2>&1 &` and poll (tool calls are limited to ~300 s).

A recipe is a short bash file, see `recipes/nano/recipe.sh` (autogen + pinned gnulib from the GitHub mirror) and `recipes/htop/recipe.sh` (source patch replacing `fork()`):
`NAME VERSION GIT_URL GIT_TAG DEPENDS CONFIGURE_ARGS=(...)`, optional hooks `prepare() configure() build() install() post_install()`, tests `TEST_CMDS=(...)` and `TEST_SCENARIO=file.scn`.

## What is bundled (so you do not build it)
| item | where | notes |
|---|---|---|
| musl + kernel headers sysroot | `sysroot/` | tombl/musl 637b0d2 (+patch 0001) and tombl/linux d1911fd uapi headers. `rebuild-sysroot.sh` recreates it |
| clang wrapper | `bin/wasmcc` | stock clang-19 -> wasm32, shared memory, `__linux__` macros. Bundled `deps/include` + `deps/lib` are found automatically (`WASMCC_NO_DEPS=1` to opt out). C only (no libc++) |
| static libs + headers + **pkg-config files** | `deps/` | zlib bzip2 xz sqlite3 readline ncurses(w) openssl; `deps/lib/pkgconfig/*.pc` (ncurses ones are new) so `PKG_CHECK_MODULES` works |
| apk-tools 3.0.5 (native) | `bin/apk`, `lib/` | pinned commit b5a31c0 |
| autotools helper | `bin/wasm-configure` | `-Os`, build-path remapping, pkg-config on deps, `_XOPEN_SOURCE_EXTENDED`, tested on nano and htop |
| recipe driver | `bin/wasm-port` | see above |
| apk packer | `bin/wasm-pack` | strips wasm debug info, checks every wasm executable, scans **all files incl. binaries** for build paths, then `apk mkpkg` |
| in-guest tester | `bin/wasm-test` | installs apk(s) into your REAL wasm guest in headless Thorium; `--cmd` (exit code) and `--scenario` (drive a TUI program: send keys, expect screen text, check results from the shell) |
| recipes (programs) | `recipes/` | nano 9.3, htop 3.5.3, jq 1.8.2, ffmpeg 9.1 (full native + network/TLS + libx264/libopus/libmp3lame/libvorbis), python-3.15.2 (older, not re-run) |
| recipes (libraries) | `recipes/lib*`, `lame`, `x264` | libopus 1.6.1, libogg 1.3.6, libvorbis 1.3.7, lame 4.0, x264 0.165 (no threads, see below), libvncserver 0.9.15, libpng 1.6.59, libjpeg-turbo 3.1.3, libwebp 1.6.0. Sources: Ubuntu devel archive orig tarballs, sha256 pinned |
| library apks | `lib-apks/` | the apks of the libraries above; `setup.sh` unpacks them into `deps/` with `wasm-dep install` |
| cmake | `bin/wasm-cmake`, `cmake/` | toolchain file for wasm32-linux-musl (prefix `/`, static, deps in the find path) |
| tools | `tools/` | `wasmcheck.py` (memory/imports/exports), `apkx.py`, `narhash.py`, `wasminfo.py` |

## The loop for a package that has no recipe yet
1. Pin a tag/commit; `git apply --check` any patch first.
2. `mkdir b && cd b && wasm-configure ../src/configure <flags>`. Cross builds cannot run test programs: give `ac_cv_*` answers; force modules off with `py_cv_module_X=n/a`. Git trees without `./configure` need `autogen.sh`/`autoreconf` (autotools are installed by setup.sh); sandbox network only reaches GitHub, so submodules/gnulib must come from GitHub mirrors (`fetch_gnulib` in wasm-port).
3. `make -j$(nproc)`; `make install DESTDIR=$PWD/stage`.
4. `wasm-pack --name N --version X-r0 --depends "ncurses" stage out` (refuses on build-path leaks; set `WASM_FORBID=/path1:/path2` for extra paths).
5. `wasm-test --web SDNETWEB --apk out/N-X-r0.apk --cmd 'N --version' --scenario test.scn`.

## Scenario files (wasm-test --scenario)
One step per line: `send TEXT` (python escapes; use `\\` for a literal backslash; UTF-8 is fine), `key ctrl-o|enter|esc|up|...`, `expect REGEX [SECS]` (visible screen), `expect-out REGEX` (raw output), `sh CMD [=> REGEX]` (run in the shell, must exit 0), `sleep`, `dump`, `shot PATH`. See `recipes/*/*.scn`.

## Libraries are apks too
A library recipe sets `INSTALL_DEP=1`: after packing, `wasm-dep install` unpacks the apk (static `.a`, headers, `.pc`, prefix `/`, like lowland's own zlib/ncurses) into `deps/`, where `wasmcc`, `wasm-configure`, `wasm-cmake` and pkg-config find it. Order matters for dependents: libogg before libvorbis, libpng+libjpeg-turbo before libwebp, all libraries before ffmpeg. To get orig tarballs: `SRC_URL` + `SRC_SHA256` in a recipe (Ubuntu pool URLs, any series incl. devel; `apt-get source` verifies them against the signed index).

## Not attempted, and why (so nobody assumes they work)
* **C++ (libc++, LLVM, clang, any C++ program): the real wall.** Measured: the kit has no libc++ headers (`'iostream' file not found`); the host's libc++ headers are configured for glibc and refuse musl (`unknown rune table for this platform`); there is no libc++/libc++abi/libunwind for wasm32. It can be broken (build those three runtimes from llvm-toolchain, a 164 MB orig tarball in the Ubuntu pool, for this target with wasm exceptions), but it has not been done.
* **Go (mediamtx), Rust, Node**: no compiler target for this guest (Go 1.26 has only js/wasm and wasip1/wasm).
* **libvpx**: not ported (custom configure, not tried).
* **openssh**: ssh/sshd rely on fork(); dropbear (already in lowland) is the realistic SSH. * **npm/node**: needs a Node.js port (V8 JIT) first. * **clang/LLVM/gcc self-hosted**: C++ and libc++ are not in this kit (C only), and the build is very large. musl itself is already built by `rebuild-sysroot.sh`.

## Gotchas learned
* **Thread stacks**: musl's default thread stack is 128 KiB; a thread using 300 KiB crashes with SIGSEGV (measured). `patches/0002-default-thread-stack-1MiB.patch` raises the default to 1 MiB (the rebuilt `sysroot/lib/libc.a` differs from the old one in exactly one member, `default_attr.o`). Per thread: `pthread_attr_setstacksize`.
* **x264 `--threads 2` deadlocks** in the guest (all threads asleep). pthread create/join, mutex, cond, barrier, a 4-worker pool and multi-thread malloc all pass there, and one worker thread inside x264 (`--threads 1 --sync-lookahead 10`) works, so the cause is unknown. The x264 recipe builds `--disable-thread`: slower on many cores, but it cannot hang. Open issue.
* CMake with prefix `/` installs below `usr/` (GNUInstallDirs): `flatten_usr` in recipes. A toolchain file must set `CMAKE_SIZEOF_VOID_P` (4) or projects that compute `${CMAKE_SIZEOF_VOID_P} * 8` fail.
* automake: tests may sit inside a conditional (opus: `--enable-extra-programs`) and `make check TESTS=` also empties the list of programs to build. (each cost a failed build or a wrong conclusion)
* No fork/vfork/mmap: use `posix_spawn(p)` (see `recipes/htop/WasmSpawn.h`, `recipes/python-3.15.2/`), read()/malloc instead of mmap. Grep ALL of `fork()` (do not `| head`: htop had a 4th site).
* Cross-compiling skips configure's *run* tests; nano's `_XOPEN_SOURCE_EXTENDED` check is one of them. wasm-configure defines it.
* Programs that print their own build line (ffmpeg, jq) copy your configure command into the binary: keep paths off the command line (the kit does; the leak scan will tell you if a recipe does not).
* ffmpeg/other custom `configure`s silently ignore misspelled component names. Cross-check them (see recipes/ffmpeg).
* A generic `/tmp/` or `/home/` leak pattern is wrong: nano legitimately contains "/tmp/". The leak scan uses build-specific paths only.
* Never silence "unused argument" warnings in the wasmcc wrapper (configure's `-msse/-mavx` probes would pass). `WASMCC_QUIET=1` is for meson only.
* Bash: `( set -e; ...) && x || y` disables `set -e` inside the subshell. wasm-port uses `set +e; (...); rc=$?`.
* The guest shell already has `LANG=C.UTF-8`; musl/ncurses/nano UTF-8 work (verified). If UTF-8 looks mangled in a test, first check how the test typed it.
* ncurses lives under prefix `/` in the apk (`/share/terminfo`, `/lib`), not `/usr`.
* The apk keeps symlinks; `apkx.py` does not print them, `apk adbdump` does.

## Limits (honest)
* Needs apt access for clang-19 (about 300 MB). Not bundled.
* Verified packages: hello (C), nano 9.3, htop 3.5.3, ffmpeg 9.1, jq 1.8.2 (this kit); CPython 3.15.2 (earlier recipe, not re-run here). meson is not wrapped (cmake is: `bin/wasm-cmake`).
* Tests run in headless Thorium on 1 CPU with the kernel/runtime from the user's zip, not on phones, and without real Tor.
* This is not the official Nix toolchain (fork LLVM 22): binaries can differ in ways the guest test does not catch.
* `wasm-test` loads the package as an initramfs overlay (like the official overlay script); it does not exercise `apk add` from a repo index inside the guest.
