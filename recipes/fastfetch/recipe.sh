# fastfetch (system information tool, C) from the official upstream repo, release tag. Every optional library is switched OFF (X11/Wayland/GL/Vulkan/dbus/dconf/rpm/imagemagick/chafa...):
# the guest is a headless Linux with /proc and /sys only, and static musl has no dlopen() for the optional plugins anyway.
NAME=fastfetch; VERSION=2.72.0; GIT_URL=https://github.com/fastfetch-cli/fastfetch.git; GIT_TAG=$VERSION
DEPENDS=""; LICENSE="MIT"; DESCRIPTION="fast neofetch-like system information tool"
prepare() {   # this guest has no mmap (the sysroot hides it): fastfetch's SMBIOS reader only falls back to mmap(/dev/mem); a VM has no SMBIOS there anyway, so return "no data"
  cd "$SRC"; grep -q lowland_nommap src/common/impl/smbios.c && return 0
  python3 - <<'PY'
s = open("src/common/impl/smbios.c").read()
a = s.index("    off_t alignedAddress = address &")
b = s.index("    munmap(p, mapLength);\n    return true;\n") + len("    munmap(p, mapLength);\n    return true;\n")
s = s[:a] + "#ifdef __wasm__ /* lowland_nommap */\n    (void) buffer; (void) length; (void) address; return false;\n#else\n" + s[a:b] + "#endif\n" + s[b:]
open("src/common/impl/smbios.c", "w").write(s)
PY
}
configure() {
  mkdir -p "$BUILD"; cd "$BUILD"
  wasm-cmake "$SRC" -DBUILD_FLASHFETCH=OFF -DBUILD_TESTS=OFF -DENABLE_LTO=OFF -DSET_TWEAK=OFF -DIS_MUSL=ON -DINSTALL_LICENSE=OFF \
    -DENABLE_VULKAN=OFF -DENABLE_WAYLAND=OFF -DENABLE_XCB_RANDR=OFF -DENABLE_XRANDR=OFF -DENABLE_DRM=OFF -DENABLE_VADRM=OFF -DENABLE_VAX11=OFF -DENABLE_VDPAU=OFF \
    -DENABLE_GIO=OFF -DENABLE_DCONF=OFF -DENABLE_EET=OFF -DENABLE_DBUS=OFF -DENABLE_SQLITE3=OFF -DENABLE_RPM=OFF -DENABLE_EGL=OFF -DENABLE_GLX=OFF -DENABLE_OPENCL=OFF \
    -DENABLE_ELF=OFF -DENABLE_IMAGE_LOGO=OFF -DENABLE_IMAGEMAGICK7=OFF -DENABLE_IMAGEMAGICK6=OFF -DENABLE_CHAFA=OFF -DENABLE_ZLIB=OFF -DENABLE_LUA=OFF -DENABLE_LIBZFS=OFF \
    -DENABLE_WORDEXP=OFF -DENABLE_DIRECTX_HEADERS=OFF -DENABLE_DDCUTIL=OFF -DENABLE_PULSE=OFF -DENABLE_XFCONF=OFF -DENABLE_FREETYPE=OFF
}
post_install() { cd "$STAGE" && rm -rf share/man share/licenses share/bash-completion share/zsh share/fish 2>/dev/null; find . -empty -type d -delete; }
TEST_CMDS=('fastfetch --version; fastfetch --pipe --structure Title:OS:Kernel:Uptime:Shell:CPU:Memory 2>&1 | head -12; echo FF_EXIT=$?')
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
