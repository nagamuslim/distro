# x264 (H.264 encoder, GPL-2.0-or-later) 0.165.3223 from the Ubuntu devel archive (videolan's gitlab is not reachable from the sandbox)
NAME=x264; VERSION=0.165.3223; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/universe/x/x264/x264_0.165.3223+git20250910.0480cb0.orig.tar.xz
SRC_SHA256=de68ca43d0c6e09baeb86a38ed5cde86b0a84a21d6babcc569804201dc9df133
LICENSE="GPL-2.0-or-later"; DESCRIPTION="x264 H.264 encoder: libx264 (static) + x264 CLI"; DEPENDS=""; INSTALL_DEP=1
# KNOWN ISSUE (open): with threads enabled, `x264 --threads 2` (frame/slice threads + thread pool) deadlocks in the guest: all threads asleep, 0 CPU, output stops after
# the "profile ..." line. Not a stack problem (the 128 KiB default stack overflow was real and is fixed by patches/0002, but did not cure this), and pthread create/join, mutex,
# cond ping-pong, barrier, a 4-worker thread pool and multi-thread malloc all pass in the same guest; `--threads 1 --sync-lookahead 10` (one worker thread) also works.
# Until the cause is found x264 is built WITHOUT thread support: slower on multi-core hosts, but it can never hang.
configure() {   # x264 has its own configure: it rejects --build/--disable-shared, so wasm-configure does not apply
  mkdir -p "$BUILD"; cd "$BUILD"; echo "$SRC=/src $BUILD=/build $KIT=/kit" > .wasmcc-map
  CC=wasmcc AR=llvm-ar-19 RANLIB=llvm-ranlib-19 STRIP=llvm-strip-19 "$SRC/configure" --prefix=/ --host=wasm32-unknown-linux-gnu --enable-static \
    --disable-thread --disable-asm --disable-opencl --disable-avs --disable-swscale --disable-lavf --disable-ffms --disable-gpac --disable-lsmash --disable-bashcompletion
}
post_install() { cd "$STAGE" && rm -rf share/man lib/*.la; }
test_prepare() { python3 - <<'PY'
# deterministic 160x112 y4m, 24 frames of moving gradient + box (no external tools needed)
W, H, N = 160, 112, 24
out = bytearray(b"YUV4MPEG2 W%d H%d F24:1 Ip A1:1 C420jpeg\n" % (W, H))
for f in range(N):
    y = bytearray(W * H)
    for j in range(H):
        for i in range(W): y[j * W + i] = (i * 255 // W + j * 2 + f * 3) % 256
    for j in range(40, 70):
        for i in range(20 + f * 4, 60 + f * 4):
            if i < W: y[j * W + i] = 235
    out += b"FRAME\n" + bytes(y) + bytes([100 + f]) * (W * H // 4) + bytes([150 - f]) * (W * H // 4)
open("test.y4m", "wb").write(out)
PY
}
TEST_DATA=(test.y4m=/tmp/in/test.y4m)
TEST_TIMEOUT=240
TEST_CMDS=(
 'x264 --version | head -3'
 # raw Annex-B H.264: must start with a 00 00 00 01 start code and shrink with a higher crf
 'cd /tmp && x264 --quiet --preset fast --crf 18 -o hq.264 in/test.y4m && x264 --quiet --preset fast --crf 32 -o lq.264 in/test.y4m && A=$(wc -c < hq.264) && B=$(wc -c < lq.264) && S=$(head -c 4 hq.264 | od -An -tx1 | tr -d " ") && echo "crf18=$A bytes crf32=$B bytes start=$S" && [ "$S" = 00000001 ] && [ "$B" -lt "$A" ] && echo x264-crf-ok'
 # lossless mode must reproduce every pixel: re-encode of the decoded output is checked in the ffmpeg recipe (libx264 + native decoder); here: container + frame count
 'cd /tmp && x264 --preset ultrafast --qp 0 -o ll.mkv in/test.y4m 2>&1 | grep -E "encoded [0-9]+ frames" | tee /tmp/enc.txt; grep -q "encoded 24 frames" /tmp/enc.txt && [ "$(head -c 4 ll.mkv | od -An -tx1 | tr -d " ")" = 1a45dfa3 ] && echo x264-mkv-lossless-ok'
 # --threads is accepted but ignored (built without thread support); this used to hang when threads were enabled
 'cd /tmp && x264 --quiet --preset medium --crf 24 --bframes 3 --ref 3 --keyint 12 --threads 4 -o b.264 in/test.y4m 2>/tmp/w.txt; R=$?; x264 --quiet --preset veryslow --crf 24 -o s.264 in/test.y4m && echo "rc=$R medium=$(wc -c < b.264) bytes, veryslow=$(wc -c < s.264) bytes; $(head -1 /tmp/w.txt)" && [ "$R" = 0 ] && [ -s b.264 ] && [ -s s.264 ] && echo x264-presets-ok'
)
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
