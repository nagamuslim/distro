# libogg 1.3.6 from the Ubuntu devel archive
NAME=libogg; VERSION=1.3.6; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libo/libogg/libogg_1.3.6.orig.tar.xz
SRC_SHA256=5c8253428e181840cd20d41f3ca16557a9cc04bad4a3d04cce84808677fa1061
LICENSE="BSD-3-Clause"; DESCRIPTION="Ogg bitstream library (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared)
post_install() { cd "$STAGE" && rm -rf share/doc lib/*.la; }
TEST_CMDS=('echo "libogg 1.3.6 has no autotools test suite (tests exist only in its CMake build); it is verified through the vorbis and opus-in-ogg round trips in the ffmpeg recipe"')
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
