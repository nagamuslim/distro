# libevent 2.1.13 from the Ubuntu devel archive
NAME=libevent; VERSION=2.1.13; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libe/libevent/libevent_2.1.13-stable.orig.tar.gz
SRC_SHA256=f7e9383b8c0baa81b687e5b5eecc01beefaf1b19b64151d95ed61647fe7a315c
LICENSE="BSD-3-Clause"; DESCRIPTION="Event notification library (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared --disable-samples --disable-libevent-regress --disable-openssl)
prepare() { cd "$SRC"; [ -x configure ] || ./autogen.sh; }
post_install() { cd "$STAGE" && rm -rf bin share/doc lib/*.la; }
BUILD_DEPS=""
