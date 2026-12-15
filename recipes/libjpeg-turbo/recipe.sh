# libjpeg-turbo 3.1.3 (CMake, no SIMD: x86 asm does not apply to wasm) from the Ubuntu devel archive. cjpeg/djpeg/jpegtran are packaged too and tested on real JPEGs.
NAME=libjpeg-turbo; VERSION=3.1.3; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libj/libjpeg-turbo/libjpeg-turbo_3.1.3.orig.tar.gz
SRC_SHA256=3a13a5ba767dc8264bc40b185e41368a80d5d5f945944d1dbaa4b2fb0099f4e5
LICENSE="BSD-3-Clause AND IJG AND Zlib"; DESCRIPTION="libjpeg-turbo: libjpeg + libturbojpeg (static) and cjpeg/djpeg/jpegtran"; DEPENDS=""; INSTALL_DEP=1
configure() { mkdir -p "$BUILD"; cd "$BUILD"; wasm-cmake "$SRC" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=0 -DWITH_TURBOJPEG=ON -DWITH_JAVA=OFF -DWITH_TESTS=OFF -DWITH_FUZZ=OFF -DCMAKE_INSTALL_BINDIR=bin; }
post_install() { flatten_usr; cd "$STAGE"; rm -rf share bin/tjbench bin/wrjpgcom bin/rdjpgcom; }
test_prepare() { cp "/root/../home/claude/testdata/image.jpg" . 2>/dev/null || cp /home/claude/testdata/image.jpg .; }
TEST_DATA=(image.jpg=/tmp/in/image.jpg)
TEST_CMDS=(
 'cd /tmp && djpeg -version 2>&1 | head -1; djpeg -ppm -outfile a.ppm in/image.jpg && cjpeg -quality 95 -outfile b.jpg a.ppm && djpeg -ppm -outfile b.ppm b.jpg && jpegtran -copy none -outfile c.jpg b.jpg && djpeg -ppm -outfile c.ppm c.jpg && echo "a=$(wc -c < a.ppm) b=$(wc -c < b.ppm) bytes; jpegtran round trip identical: $(cmp -s b.ppm c.ppm && echo yes || echo NO)" && cmp -s b.ppm c.ppm && [ "$(head -c 2 a.ppm)" = P6 ] && echo libjpeg-turbo-ok'
)
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
