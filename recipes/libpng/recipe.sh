# libpng 1.6.59 from the Ubuntu devel archive. Its own test program (pngtest + pngtest.png) runs in the guest.
NAME=libpng; VERSION=1.6.59; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libp/libpng1.6/libpng1.6_1.6.59.orig.tar.gz
SRC_SHA256=2540302a1844ad2b2b501977abecfa850f265f97b78f065a712ab4074a89f5b5
LICENSE="Libpng"; DESCRIPTION="PNG reference library (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared)
build() { cd "$BUILD"; make -j"$JOBS"; make -j"$JOBS" pngtest; }
post_install() { cd "$STAGE" && rm -rf share lib/*.la bin/libpng*-config; }
test_prepare() { mkdir -p png; cp "$BUILD/pngtest" png/pngtest; cp "$SRC/pngtest.png" png/pngtest.png; }
TEST_DATA=(png/pngtest=/tmp/png/pngtest png/pngtest.png=/tmp/png/pngtest.png)
TEST_CMDS=('cd /tmp/png && ./pngtest pngtest.png > /tmp/o.txt 2>&1; R=$?; grep -i -E "passes|pass |fail" /tmp/o.txt | head -2; cmp -s pngout.png pngtest.png && S=identical || S=different; echo "pngtest rc=$R, re-written file is $S to the input"; [ $R = 0 ] && [ $S = identical ] && echo libpng-pngtest-ok')
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
