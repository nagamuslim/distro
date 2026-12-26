# dbus-broker 37: the Linux D-Bus message bus implementation (launcher + broker), as the system bus under systemd.  Upstream is on GitHub (bus1/dbus-broker),
# so Renovate tracks it like any GitHub-tag recipe.  The c-util libraries (c-list, c-rbtree, c-shquote, c-stdaux, c-utf8, c-dvar, c-ini) are meson subprojects
# (wraps pinned by dbus-broker itself) and are linked statically.
# NEEDS libsystemd (sd-bus/sd-event) in $DEPS: the launcher talks to systemd through it.  Build it with systemd-wasm (source/build/build-core.sh stages it) -
# the real library needs that port's patches, so it is not a recipe here.
NAME=dbus-broker; VERSION=37; GIT_URL=https://github.com/bus1/dbus-broker; GIT_TAG=v$VERSION
LICENSE="Apache-2.0"; DESCRIPTION="dbus-broker $VERSION: D-Bus message bus (dbus-broker-launch + dbus-broker), wasm32"; DEPENDS=""; INSTALL_DEP=0; BUILD_DEPS="expat libsystemd"
prepare() { cd "$SRC"
  git apply "$RECIPE_DIR/patches/0001-wasm-launcher-clone-and-memfd-fallback.patch"   # launcher: clone(CLONE_VM|CLONE_VFORK) instead of fork; log.c: memfd ENOSYS -> anonymous memory
  meson subprojects download >/dev/null 2>&1 || true
  patch -p1 -d subprojects/libcstdaux-1 < "$RECIPE_DIR/patches/c-stdaux-0001-wasm32-c_load.patch"; }   # c_load(): wasm32 size_t is `unsigned long`, not uint32_t
configure() { mkdir -p "$BUILD"; cd "$BUILD"; wasm-meson "$SRC" -Dprefix=/usr -Dlauncher=true -Dtests=false -Ddocs=false --wrap-mode=forcefallback; }
build() { cd "$BUILD"; ninja -k0 src/dbus-broker src/dbus-broker-launch; }   # explicit targets: the subprojects also try to build .so files, which cannot link here
install() { mkdir -p "$STAGE/usr/bin" "$STAGE/etc/systemd/system/dbus.service.d"; command install -m755 "$BUILD/src/dbus-broker" "$BUILD/src/dbus-broker-launch" "$STAGE/usr/bin/"
  cat > "$STAGE/etc/systemd/system/dbus.service.d/10-dbus-broker.conf" <<'U'
# dbus-broker instead of dbus-daemon; it keeps using the image's dbus.socket (socket activation) and /usr/share/dbus-1/system.conf
[Service]
Type=notify
ExecStart=
ExecStart=/usr/bin/dbus-broker-launch --scope system
ExecReload=/usr/bin/busctl call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ReloadConfig
U
}
