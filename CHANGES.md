# Changes to lowland-port-kit (each item: what was wrong, how it was found, status)
Verified = run in this session in headless Thorium against the user's sdnetweb guest, 1 CPU.

## Bugs fixed
1. `setup.sh` silently skipped the browser install: it tested `[ -x install_browser.sh ]` but the skill's script is mode 644 on a read-only mount. Now `-f` + `bash`, and it fails loudly. (verified: `ls -l`, `[ -x ]` false)
2. `setup.sh` ended with a `BrokenPipeError` traceback from `wasminfo.py | head`. Now uses `wasmcheck.py`.
3. `wasm-pack` leak check used `grep -I`, which skips binaries, so it printed nothing while `nano` held 241 copies of `/home/claude` (DWARF + `__FILE__`). Now scans every file with `grep -a`, strips wasm debug info first, and wasm-configure adds `-ffile-prefix-map`. (verified: `strings`, then clean pack)
4. The first replacement used a default pattern `/tmp/`, a false positive for nano (its default temp dir). Patterns are now build-specific. (verified: strings + nano source)
5. `env.sh` failed in dash (`Bad substitution`). Works in bash and dash. (verified in both)
6. `wasm-test` crashed with a raw traceback when the apk was missing or `apk add` failed (stderr hidden). Now explicit messages.
7. `wasm-configure`: always passed `--disable-shared` (warning for packages without libtool), used `config.guess` only at one path, hid ncurses from pkg-config (`PKG_CONFIG_LIBDIR=/nonexistent`) and left `-g -O2` (nano 1.6 MB with debug info vs 0.67 MB). Fixed; ncurses `.pc` files added.
8. `README` said to pass only `-I deps/include/ncursesw`; `curses.h` also needs `-I deps/include`. `wasmcc` now adds the deps include/lib dirs itself.
9. Kit tarball contained 2.5 MB of apk-tools object files (`lib/libapk.so.3.0.0.p`). Removed.

10. (v2.1) `wasm-configure` exited **silently** under `set -e` when `config.guess` was not at one of three hard-coded paths (jq keeps it in `config/`). Now found with `find`.
11. (v2.1) Programs that embed their build command (ffmpeg `-version`, jq `--build-configuration`) leaked `/home/.../wasmcc` and `-ffile-prefix-map=/home/...` flags into the binary; the scanner caught it in both. `wasmcc` now takes the path map from `$WASMCC_MAP` or a `.wasmcc-map` file that `wasm-configure` writes into the build dir, and `CC` is just `wasmcc`. (verified: nano, htop, jq, ffmpeg rebuilt and pack clean; fallback tested separately)
12. (v2.1) `wasm-test` could not ship binary files into the guest (`--file` types text through the terminal). New `--data LOCAL=/guest/path` puts any file in the initramfs overlay; recipes use `TEST_DATA` + `test_prepare()`.

## New
* `wasm-port` + recipes (nano, htop); `wasm-test --scenario` for TUI programs; `wasmcheck.py`; htop `WasmSpawn.h` + patch.

## Mistakes made on the way (kept so nobody repeats them)
* UTF-8 text looked double-encoded in nano. I suspected locale, gnulib's `rpl_nl_langinfo`, ncurses and `_XOPEN_SOURCE_EXTENDED` in turn; all were fine. The real cause was my own new `send` step (`arg.encode().decode("unicode_escape")` reads UTF-8 bytes as Latin-1). Fixed with `encode("latin-1","backslashreplace")`.
* A first htop patch omitted the new header (untracked in git) and my "applies cleanly" check could not tell. The header now lives in the recipe and is copied in `prepare`.
* A grep for `fork()` cut with `head` hid the 4th site (SystemdMeter.c).

## v2.1 additions
* Recipes: `ffmpeg` 9.1 (minimal profile, own configure; component names are cross-checked against config_components.h because configure silently ignores unknown names, e.g. the raw PCM muxer is `pcm_s16le`, not `s16le`) and `jq` 1.8.2 (oniguruma built in).
* Mistakes made on the way: (a) my first ffmpeg FLAC round-trip test passed vacuously: both sides failed and produced the md5 of empty data, which are equal. Tests now require a non-empty result. (b) jq's exit status for broken JSON is 5, not 2 (measured, matches the manual). (c) `pkill -f "make -j2"` killed my own shell because the pattern was in its own command line.

## v2.2
* `recipes/ffmpeg` is now the FULL native build (all built-in codecs/formats/filters/protocols) with network + TLS (static OpenSSL), zlib, bzip2, lzma: ffmpeg-9.1-r1 (15.9 MB apk, 44 MB installed; ffmpeg and ffprobe each carry all libraries statically).
  Not available: libx264/x265/vpx/aom/lame/opus/freetype (no such libs in lowland), so no H.264 *encoding*, no mp3 encoding, no drawtext.
* The apk contains only `usr/bin/ffmpeg`, `usr/bin/ffprobe` and `usr/share/ffmpeg/*.ffpreset|ffprobe.xsd`. The test media (github.com/ffmpegwasm/testdata, pinned commit 896d19e) is shipped into the guest through the test overlay and is never part of the apk.
* 16 guest tests: decode of H.264/VP9/Indeo4/MPEG-4 with exact frame counts, cross-decoder PSNR, 1080p H.264, transcode, `-x`-style audio extraction, `-ss/-to` sections, image round trip, lossless audio round trip, and (loopback servers inside the guest) HTTP, yt-dlp-style `-user_agent/-headers/-ss/-to` on a URL, HLS over HTTP, HTTPS with and without certificate verification, rejection of an untrusted certificate.
* Honest limit: network is verified over 127.0.0.1 inside the guest. Whether the guest reaches the internet depends on its transport (sdnetweb: Tor via Webtor) and cannot be tested from the build sandbox.
* The REQUIRED-component guard caught a wrong name at once (`hls` is a demuxer in ffmpeg 9.1, not a protocol).
* Mistake: a first attempt to write the test block used Python `%` formatting on a shell script full of `%` characters and failed; the recipe was unchanged, which I noticed from `grep -c`.
* Streaming ingest tests added (loopback in the guest): RTMP push and RTSP push into an ffmpeg listener, 35/35 H.264 packets received. ffmpeg 9.1 quirk found on the way: RTSP listen mode needs `-listen_timeout N`; `-rtsp_flags listen` alone fails with "Value -1000 for parameter listen_timeout out of range" (an ffmpeg default, not a porting problem; `-initial_timeout` no longer exists).
* mediamtx was NOT ported: see the final report (no Go target for this guest, Go 1.27 unavailable, module hosts blocked).

## v2.3  (libraries as apks, more recipes, thread stack)
* New: `wasm-dep` (unpack library apks into deps/; idempotent), `wasm-cmake` + `cmake/wasm32-linux-musl.cmake`, `wasm-port` options SRC_URL/SRC_SHA256/SRC_EXTRA (verified tarballs), INSTALL_DEP, `flatten_usr`, TEST_DATA binary files.
* Library recipes (all built from Ubuntu devel orig tarballs, sha256 pinned, tested in the guest): libopus (opus' own test suite: api 121 checks, padding, decode, encode), libogg, libvorbis, lame 4.0, x264, libvncserver (own server+client over loopback, 4 encodings, every pixel compared), libpng (pngtest), libjpeg-turbo (cjpeg/djpeg/jpegtran), libwebp (lossless PSNR 99). ffmpeg 9.1-r2 links libx264/libopus/libmp3lame/libvorbis: 25 guest tests.
* Fixed: default thread stack 128 KiB -> 1 MiB (patch 0002, rebuilt libc.a). Evidence: a thread using 300 KiB segfaulted with the default and ran with 2 MiB.
* Upstream issues worked around in recipes: lame 4.0 frontend calls the removed ucs2 id3 API when iconv exists (am_cv_func_iconv=no) and uses setlocale() without <locale.h>; libvncclient forks in listen mode (patched to report ENOSYS); lame 4.0 needs libmpg123 for decoding (disabled).
* Open: x264 multi-thread deadlock (see README).
* Mistakes made on the way: wrong test strings (opus `ogg|`, `\$R` left escaped in a recipe), a test command that ended the guest shell with `exit 1`, a VNC test that did not account for the server-painted cursor (13 pixels), `TESTS=` emptying opus' program list, a background job killed by my own `pkill -f`. Each was caught by a failing test, not by luck.
