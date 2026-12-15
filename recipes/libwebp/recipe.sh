# libwebp 1.6.0 from the Ubuntu devel archive, with libpng + libjpeg-turbo support in cwebp/dwebp (install those two recipes first)
NAME=libwebp; VERSION=1.6.0; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libw/libwebp/libwebp_1.6.0.orig.tar.gz
SRC_SHA256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
LICENSE="BSD-3-Clause"; DESCRIPTION="WebP codec: libwebp/libsharpyuv (static) and cwebp/dwebp"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared --enable-libwebpmux --enable-libwebpdemux --disable-gl --disable-sdl --disable-tiff --disable-gif --enable-png --enable-jpeg --disable-threading "LIBS=-lz -lm")   # the static libpng needs -lz (its .pc lists it only in Libs.private and libwebp does not ask pkg-config for --static)
post_install() { cd "$STAGE" && rm -rf share lib/*.la; }
test_prepare() { cp /home/claude/testdata/image.png /home/claude/testdata/image.jpg .; }
TEST_DATA=(image.png=/tmp/in/image.png image.jpg=/tmp/in/image.jpg)
TEST_CMDS=(
 'cd /tmp && cwebp -lossless -print_psnr in/image.png -o l.webp 2>&1 | grep -E "PSNR|Output" | head -3; dwebp l.webp -pam -o l.pam && cwebp -q 80 in/image.jpg -o q.webp 2>&1 | tail -1; dwebp q.webp -ppm -o q.ppm && echo "lossless=$(wc -c < l.webp) lossy=$(wc -c < q.webp) bytes, decoded $(head -c 2 q.ppm)" && [ -s l.webp ] && [ "$(head -c 2 q.ppm)" = P6 ] && echo libwebp-ok'
)
BUILD_DEPS="libpng libjpeg-turbo"  # cwebp/dwebp read png+jpeg
