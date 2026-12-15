# libopus 1.6.1 from the Ubuntu devel archive (orig tarball, sha256 pinned; the archive's signed Sources index matched it when it was downloaded)
NAME=libopus; VERSION=1.6.1
SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/o/opus/opus_1.6.1.orig.tar.xz
SRC_SHA256=001ac615b9f8f8994b229ad2b1a5969ed12ab48b0d154d0af1016a5899cd6ba1
LICENSE="BSD-3-Clause"; DESCRIPTION="Opus audio codec library (static, prefix /)"; DEPENDS=""
INSTALL_DEP=1      # unpack the finished apk into deps/ so ffmpeg & co can link against it
CONFIGURE_ARGS=(--prefix=/ --disable-doc --enable-extra-programs --enable-static --disable-shared)
build() { cd "$BUILD"; make -j"$JOBS"; make -j"$JOBS" tests/test_opus_api tests/test_opus_padding tests/test_opus_decode tests/test_opus_encode; }   # opus' own test programs (wasm: run in the guest, not on the host). NOT "make check TESTS=": that also empties the list of programs to build
post_install() { cd "$STAGE" && rm -rf share/doc share/man lib/*.la bin; }   # library apk only; --enable-extra-programs is needed because opus' own tests are inside that automake conditional
test_prepare() { mkdir -p opus; for t in test_opus_api test_opus_padding test_opus_decode test_opus_encode; do cp "$BUILD/tests/$t" "opus/$t"; done; }
TEST_DATA=(opus/test_opus_api=/tmp/opus/test_opus_api opus/test_opus_padding=/tmp/opus/test_opus_padding opus/test_opus_decode=/tmp/opus/test_opus_decode opus/test_opus_encode=/tmp/opus/test_opus_encode)
TEST_TIMEOUT=285
TEST_CMDS=(
 '/tmp/opus/test_opus_api >/tmp/o.txt 2>&1 && N=$(grep -c "OK\." /tmp/o.txt) && echo "api: $N checks OK (glibc-only ones are SKIPPED)" && [ "$N" -gt 100 ] && echo opus-api-ok'
 '/tmp/opus/test_opus_padding 2>&1 | tee /tmp/o.txt | tail -2; grep -q "All padding tests passed" /tmp/o.txt && echo opus-padding-ok'
 '/tmp/opus/test_opus_decode >/tmp/o.txt 2>&1 && grep -q "opus_pcm_soft_clip... OK" /tmp/o.txt && echo opus-decode-ok'
 '/tmp/opus/test_opus_encode >/tmp/o.txt 2>&1 && grep -q "All framesize pairs switching encode, [0-9]* frames OK" /tmp/o.txt && echo opus-encode-ok'
)
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
