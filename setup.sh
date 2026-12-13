#!/bin/bash
# One-time setup on Ubuntu 24.04 x86_64 (e.g. a Claude sandbox). Installs ONLY what apt must provide; everything else is in this kit.
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends clang-19 lld-19 llvm-19 libclang-rt-19-dev-wasm32 make perl fakeroot cpio libssl3 zlib1g python3 file xxd git ca-certificates
KIT=$(cd "$(dirname "$0")" && pwd); . "$KIT/env.sh"
echo "== check =="; apk --version; wasmcc --version | head -1
printf '#include <stdio.h>\nint main(){puts("ok");return 0;}\n' > /tmp/kit-hello.c && wasmcc -Os /tmp/kit-hello.c -o /tmp/kit-hello.wasm && python3 "$KIT/tools/wasmcheck.py" /tmp/kit-hello.wasm || true
echo "kit ready. Use:  . $KIT/env.sh"

# Autotools: most upstream git trees (nano, htop...) ship no ./configure and need autoreconf. Skip with NO_AUTOTOOLS=1.
if [ -z "$NO_AUTOTOOLS" ]; then apt-get install -y -qq --no-install-recommends autoconf automake libtool gettext autopoint pkg-config texinfo m4 >/dev/null && echo "autotools ok"; fi
# Browser for wasm-test. NOTE: the skill's script is mode 644 on a read-only mount, so test with -f and run it through bash (a -x test silently skipped it).
SK=/mnt/skills/plugins/selenium-browser-testing/scripts
if [ -f $SK/install_browser.sh ]; then
  if command -v thorium-browser >/dev/null; then echo "browser already installed"; else bash $SK/install_browser.sh >/tmp/install_browser.log 2>&1 && echo "browser ok" || { echo "BROWSER INSTALL FAILED, see /tmp/install_browser.log"; exit 1; }; fi
  python3 -c "import selenium" 2>/dev/null || pip install -q selenium --break-system-packages
else echo "WARNING: selenium skill not found at $SK; wasm-test needs a headless Chromium + selenium (set SKILL_DIR)"; fi

# Libraries built by this kit's recipes (opus, x264, lame, vorbis, vncserver, png, jpeg, webp...) are distributed as apks: unpack them into deps/
if ls "$KIT"/lib-apks/*.apk >/dev/null 2>&1; then ( . "$KIT/env.sh" && "$KIT/bin/wasm-dep" install "$KIT"/lib-apks/*.apk >/dev/null && echo "library apks installed: $(wc -l < "$DEPS/.installed-libs")" ); fi
