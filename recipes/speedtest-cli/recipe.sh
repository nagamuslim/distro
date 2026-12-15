# speedtest-cli (single-file pure-Python script) from the upstream repo (github.com/sivel/speedtest-cli), release tag. Not in Ubuntu devel any more, hence GitHub.
# No compile step: the script is installed as /usr/bin/speedtest-cli and needs the `python` apk (3.13.x, with ssl).
NAME=speedtest-cli; VERSION=2.1.3; GIT_URL=https://github.com/sivel/speedtest-cli.git; GIT_TAG=v$VERSION
DEPENDS="python"; LICENSE="Apache-2.0"; DESCRIPTION="command line internet speed test using speedtest.net (python)"
configure() { :; }
build() { :; }
install() {
  rm -rf "$STAGE"; mkdir -p "$STAGE/usr/bin"
  sed '1s|.*|#!/usr/bin/env python3|' "$SRC/speedtest.py" > "$STAGE/usr/bin/speedtest-cli"; chmod 755 "$STAGE/usr/bin/speedtest-cli"
}
TEST_APKS=("$KIT/deps-apks/busybox-1.37.0-r0.apk" "$KIT/deps-apks/python-3.13.14-r0.apk" "$KIT/deps-apks/zlib-1.3.1-r0.apk" "$KIT/deps-apks/bzip2-1.0.8-r0.apk" "$KIT/deps-apks/xz-5.6.4-r0.apk" "$KIT/deps-apks/sqlite3-3.51.0-r0.apk" "$KIT/deps-apks/readline-8.3-r0.apk" "$KIT/deps-apks/ncurses-6.6-r0.apk" "$KIT/deps-apks/openssl-3.5.7-r0.apk" "$KIT/deps-apks/ca-certificates-3.125-r0.apk")
# no network in the test guest: --version/--help prove the script imports and starts; the actual test needs a real network
TEST_CMDS=('head -1 /usr/bin/speedtest-cli; speedtest-cli --version; speedtest-cli --help | head -4; echo ST_EXIT=$?')
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
