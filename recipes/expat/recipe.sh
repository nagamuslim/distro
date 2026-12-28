# expat 2.7.4 (XML parser, static library; dbus needs it) from the Ubuntu archive.
NAME=expat; VERSION=2.11.0; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/e/expat/expat_2.11.0.orig.tar.gz
SRC_SHA256=4b85df712560046e50a272887c0d558ad0c58528dd49fd40cae3630993d4e813
LICENSE="MIT"; DESCRIPTION="Expat XML parser (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared --without-docbook --without-examples --without-tests --without-xmlwf)
prepare() { cd "$SRC/expat" && [ -f configure ] || autoreconf -fi; }   # the Ubuntu orig tarball is a git export: no generated configure, and the library lives in expat/
configure() { mkdir -p "$BUILD"; cd "$BUILD"; wasm-configure "$SRC/expat/configure" "${CONFIGURE_ARGS[@]}"; }
post_install() { cd "$STAGE" && rm -rf share lib/*.la bin; }
BUILD_DEPS=""
