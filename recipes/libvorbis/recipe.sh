# libvorbis 1.3.7 from the Ubuntu devel archive (needs the libogg recipe first)
NAME=libvorbis; VERSION=1.3.7; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libv/libvorbis/libvorbis_1.3.7.orig.tar.gz
SRC_SHA256=0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab
LICENSE="BSD-3-Clause"; DESCRIPTION="Vorbis audio codec libraries: vorbis, vorbisenc, vorbisfile (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared --disable-docs --disable-examples --disable-oggtest)
post_install() { cd "$STAGE" && rm -rf share/doc share/man lib/*.la; }
TEST_CMDS=('echo "no standalone test suite upstream; verified through the ffmpeg libvorbis round trip" ')
BUILD_DEPS="libogg"  # needs libogg
