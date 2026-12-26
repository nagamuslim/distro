# libarchive 3.8.11 (static library only: tar/cpio/zip readers+writers with zlib and xz). systemd's importd/dissect/repart code reads archives with it.
# Upstream is on GitHub (libarchive/libarchive), tracked like any GitHub-tag recipe. The command-line tools (bsdtar, bsdcpio...) are not built.
NAME=libarchive; VERSION=3.8.11; GIT_URL=https://github.com/libarchive/libarchive.git; GIT_TAG=v$VERSION
LICENSE="BSD-2-Clause"; DESCRIPTION="libarchive $VERSION (static, zlib + liblzma)"; DEPENDS=""; INSTALL_DEP=1; BUILD_DEPS="zlib xz"
configure() { mkdir -p "$BUILD"; cd "$BUILD"; wasm-cmake "$SRC" -DBUILD_SHARED_LIBS=OFF -DENABLE_TEST=OFF -DENABLE_TAR=OFF -DENABLE_CPIO=OFF -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF \
  -DENABLE_OPENSSL=OFF -DENABLE_LIBB2=OFF -DENABLE_LZ4=OFF -DENABLE_LZO=OFF -DENABLE_ZSTD=OFF -DENABLE_BZip2=OFF -DENABLE_LIBXML2=OFF -DENABLE_EXPAT=OFF \
  -DENABLE_ICONV=OFF -DENABLE_ACL=OFF -DENABLE_XATTR=OFF -DENABLE_CNG=OFF -DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF -DENABLE_PCREPOSIX=OFF -DENABLE_PCRE2POSIX=OFF \
  -DENABLE_ZLIB=ON -DENABLE_LZMA=ON -DCMAKE_INSTALL_LIBDIR=lib; }
post_install() { cd "$STAGE" && rm -rf share bin; [ -d usr/lib ] && { mkdir -p lib; cp -r usr/lib/. lib/; rm -rf usr; }; rm -rf lib/cmake; }   # cmake put the library under usr/lib: the lowland layout is prefix /
