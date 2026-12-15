# libvncserver 0.9.15 (VNC server + client libraries) from the Ubuntu devel archive. CMake build via wasm-cmake. OpenSSL (deps/) for VeNCrypt/websocket TLS, zlib for the zlib/tight encodings.
NAME=libvncserver; VERSION=0.9.15; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/libv/libvncserver/libvncserver_0.9.15+dfsg.orig.tar.xz
SRC_SHA256=522faacc783ca0924d34e2a355c3b1cc2d17115e04ffb78e7935db541af184d0
LICENSE="GPL-2.0-or-later"; DESCRIPTION="LibVNCServer/LibVNCClient (static, prefix /)"; DEPENDS=""; INSTALL_DEP=1
prepare() {   # wasm32-linux has no fork(): the "listen" mode of libvncclient forked one process per connection. It now reports ENOSYS; listenForIncomingConnectionsNoFork() is unaffected.
  cd "$SRC/src/libvncclient"; grep -q lowland_fork listen.c && return 0
  python3 - <<'PY'
import re
s = open("listen.c").read()
last = [m.end() for m in re.finditer(r"^#include.*\n", s, re.M)][-1]
s = s[:last] + "\n#ifdef __wasm__\n#include <errno.h>\nstatic int lowland_fork(void) { errno = ENOSYS; return -1; }   /* no fork() on wasm32-linux */\n#else\n#define lowland_fork fork\n#endif\n" + s[last:]
assert "switch (fork())" in s
open("listen.c", "w").write(s.replace("switch (fork())", "switch (lowland_fork())"))
PY
}
configure() { mkdir -p "$BUILD"; cd "$BUILD"
  wasm-cmake "$SRC" -DBUILD_SHARED_LIBS=OFF -DWITH_EXAMPLES=OFF -DWITH_TESTS=OFF -DWITH_OPENSSL=ON -DWITH_ZLIB=ON -DWITH_LZO=OFF -DWITH_JPEG=OFF -DWITH_PNG=OFF -DWITH_GCRYPT=OFF -DWITH_GNUTLS=OFF \
    -DWITH_SASL=OFF -DWITH_SDL=OFF -DWITH_GTK=OFF -DWITH_LIBSSHTUNNEL=OFF -DWITH_FFMPEG=OFF -DWITH_SYSTEMD=OFF -DWITH_THREADS=ON -DWITH_WEBSOCKETS=ON -DWITH_IPv6=ON -DWITH_24BPP=ON -DWITH_TIGHTVNC_FILETRANSFER=OFF
}
post_install() { flatten_usr; rm -rf "$STAGE/share"; }

# Functional test: a VNC server and a VNC client built from the freshly packed libraries talk over loopback inside the guest; the client decodes the
# framebuffer with several encodings and compares EVERY pixel with the pattern the server drew.
test_prepare() {
  cat > vnc_common.h <<'C'
#define W 96
#define H 64
static void pix(int x, int y, unsigned char *r, unsigned char *g, unsigned char *b) { *r = (unsigned char)(x * 2 + 1); *g = (unsigned char)(y * 3 + 2); *b = (unsigned char)((x ^ y) * 5 + (x / 16) * 40); }
C
  cat > vnc_server.c <<'C'
#include <rfb/rfb.h>
#include <stdlib.h>
#include <time.h>
#include "vnc_common.h"
static int served;
static enum rfbNewClientAction hook(rfbClientPtr cl) { served++; return RFB_CLIENT_ACCEPT; }
int main(int argc, char **argv) {
  int port = argc > 1 ? atoi(argv[1]) : 5901, want = argc > 2 ? atoi(argv[2]) : 1; int ac = 1; char *av[] = { "vncserver", 0 };
  rfbScreenInfoPtr s = rfbGetScreen(&ac, av, W, H, 8, 3, 4); unsigned char *fb = malloc(W * H * 4);
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { unsigned char *p = fb + (y * W + x) * 4; pix(x, y, &p[0], &p[1], &p[2]); p[3] = 0; }
  s->frameBuffer = (char *)fb; s->port = port; s->alwaysShared = TRUE; s->newClientHook = hook; s->listenInterface = htonl(INADDR_LOOPBACK);
  rfbSetCursor(s, NULL);   /* no software cursor: otherwise the server paints its default arrow (13 pixels) into the framebuffer sent to clients without cursor support */
  rfbInitServer(s); printf("server listening on 127.0.0.1:%d\n", port); fflush(stdout);
  time_t t0 = time(0);
  while (rfbIsActive(s) && time(0) - t0 < 90 && !(served >= want && s->clientHead == NULL)) rfbProcessEvents(s, 50000);
  printf("server done, served %d clients\n", served); rfbShutdownServer(s, TRUE); return served >= want ? 0 : 1; }
C
  cat > vnc_client.c <<'C'
#include <rfb/rfbclient.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vnc_common.h"
static int got;
static void upd(rfbClient *c, int x, int y, int w, int h) { if (x == 0 && y == 0 && w == W && h == H) got = 1; }
int main(int argc, char **argv) {
  int port = atoi(argv[1]); const char *enc = argv[2]; int ac = 1; char *av[] = { "vncclient", 0 };
  rfbClient *c = rfbGetClient(8, 3, 4); c->serverHost = strdup("127.0.0.1"); c->serverPort = port; c->appData.encodingsString = strdup(enc); c->GotFrameBufferUpdate = upd;
  if (!rfbInitClient(c, &ac, av)) { printf("[%s] connect failed\n", enc); return 2; }
  if (c->width != W || c->height != H) { printf("[%s] wrong size %dx%d\n", enc, c->width, c->height); return 3; }
  time_t t0 = time(0); while (!got && time(0) - t0 < 20) { int n = WaitForMessage(c, 200000); if (n < 0 || (n > 0 && !HandleRFBServerMessage(c))) break; }
  if (!got) { printf("[%s] no full framebuffer update\n", enc); return 4; }
  int bad = 0; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { unsigned char r, g, b; pix(x, y, &r, &g, &b); unsigned char *p = c->frameBuffer + (y * W + x) * 4; if (p[0] != r || p[1] != g || p[2] != b) bad++; }
  printf("[%s] %dx%d pixels compared, mismatches=%d\n", enc, W, H, bad); rfbClientCleanup(c); return bad ? 1 : 0; }
C
  for b in server client; do wasmcc -Os -I"$STAGE/include" vnc_$b.c -o vnc_$b "$STAGE/lib/libvnc$b.a" -lssl -lcrypto -lz -lpthread -lm 2>&1 | grep -E "error|undefined" && return 1; done; true
}
TEST_DATA=(vnc_server=/tmp/vnc/server vnc_client=/tmp/vnc/client)
TEST_TIMEOUT=200
TEST_CMDS=(
 '(/tmp/vnc/server 5901 4 >/tmp/srv.log 2>&1 &); sleep 3; cat /tmp/srv.log; echo servers-up'
 'ok=1; for e in raw hextile zlib zrle; do /tmp/vnc/client 5901 $e || ok=0; done; [ $ok = 1 ] && echo vnc-4-encodings-ok'
 'sleep 2; cat /tmp/srv.log; grep -q "served 4 clients" /tmp/srv.log && echo vnc-server-served-4-ok'
)
BUILD_DEPS="libjpeg-turbo libpng"  # conservative: its cmake uses libjpeg/libpng when found in deps/ (WITH_JPEG/WITH_PNG default on); zlib/openssl are seed libs
