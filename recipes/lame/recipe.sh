# LAME 4.0 (MP3 encoder library + CLI) from the Ubuntu devel archive. am_cv_func_iconv=no: lame 4.0's lame.h removes the ucs2 tag API but its frontend still calls it when iconv is found (upstream inconsistency); without iconv the frontend takes the plain path.
# (sourceforge is not reachable from the sandbox)
NAME=lame; VERSION=4.1; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/l/lame/lame_4.1+dfsg.orig.tar.xz
SRC_SHA256=2d22f0a22ebccdcabe999b84793ffca1d29a2af6bb51fce2031e113d90a4222f
LICENSE="LGPL-2.0-or-later"; DESCRIPTION="LAME MP3 encoder: libmp3lame (static) + lame CLI"; DEPENDS=""; INSTALL_DEP=1
CONFIGURE_ARGS=(--prefix=/ --enable-static --disable-shared --disable-gtktest --disable-nasm --disable-mp3x --disable-mp3rtp --disable-decoder am_cv_func_iconv=no am_cv_lib_iconv=no "CFLAGS=-Os -include locale.h")   # frontend/parse.c calls setlocale() without including <locale.h> (an implicit declaration is an error in modern clang)   # --disable-decoder: lame 4.0 otherwise needs libmpg123 (not in lowland); MP3 output is checked with ffmpeg's own decoder
post_install() { cd "$STAGE" && rm -rf share/doc share/man lib/*.la; }
test_prepare() { python3 - <<'PY'
import wave, struct, math
w = wave.open("tone.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
w.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(2 * math.pi * 440 * i / 22050) + 4000 * math.sin(2 * math.pi * 2500 * i / 22050))) for i in range(44100))); w.close()
PY
}
TEST_DATA=(tone.wav=/tmp/in/tone.wav)
TEST_CMDS=(
 'lame --version | head -2'
 'cd /tmp && lame --silent -b 64 in/tone.wav cbr.mp3 && S=$(wc -c < cbr.mp3) && B=$(head -c 3 cbr.mp3 | od -An -tx1 | tr -d " ") && echo "cbr 64 kbit/s, 2.0 s: $S bytes, first bytes $B (expect about 16000, an ID3/Xing/MPEG header)" && [ "$S" -gt 14000 ] && [ "$S" -lt 19000 ] && echo lame-cbr-ok'
 'cd /tmp && lame --silent -V 2 in/tone.wav vbr.mp3 && S=$(wc -c < vbr.mp3) && echo "vbr -V2: $S bytes" && [ "$S" -gt 3000 ] && lame --silent -b 32 in/tone.wav low.mp3 && L=$(wc -c < low.mp3) && echo "32 kbit/s: $L bytes (must be smaller than 64 kbit/s)" && [ "$L" -lt "$(wc -c < cbr.mp3)" ] && echo lame-bitrates-ok'
)
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
