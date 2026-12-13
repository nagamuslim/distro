#!/usr/bin/env python3
"""wasm-test: install apk(s) into the REAL wasm guest (your kernel, in headless Thorium) and run commands there.
   wasm-test --web /path/to/sdnetweb --apk out/foo-1.0-r0.apk [--apk more.apk] --cmd 'foo --version' [--cmd ...] [--file local=/guest/path] [--data local=/guest/path]
             [--scenario steps.txt] [--screenshot shot.png]
Scenario files drive full-screen (TUI) programs through the real terminal; one step per line, '#' starts a comment:
   send TEXT              type TEXT (python escapes: \\r \\n \\x0f \\x18 ...); no marker is appended
   key NAME               ctrl-a..ctrl-z, enter, esc, tab, up, down, left, right, backspace
   expect REGEX [SECS]    wait until REGEX matches the visible terminal screen (default 20 s)
   expect-out REGEX [S]   same, against the raw output since the last send
   sh COMMAND [=> REGEX]  run COMMAND in the shell (must exit 0; output must match REGEX if given) - use it after the TUI has exited
   sleep SECS             pause
   shot PATH              save a screenshot
   dump                   print the visible screen (debugging)
 A failing step prints the screen, and the exit code is non-zero.
Dependencies named in each apk's metadata are pulled from kit/deps-apks automatically (busybox files are dropped like the official overlay script).
Exit code 0 only if every --cmd exits 0."""
import argparse, glob, http.server, os, re, shutil, subprocess, sys, tempfile, threading, time
KIT = os.environ["KIT"]; APK = f"{KIT}/bin/apk"
ap = argparse.ArgumentParser(); ap.add_argument("--web", required=True); ap.add_argument("--apk", action="append", default=[]); ap.add_argument("--cmd", action="append", default=[])
ap.add_argument("--file", action="append", default=[], help="local=/guest/path (text files, typed in via heredoc)"); ap.add_argument("--data", action="append", default=[], help="LOCAL=/guest/path : any file (binary ok), shipped inside the initramfs overlay"); ap.add_argument("--cpus", default="1"); ap.add_argument("--timeout", type=int, default=300); ap.add_argument("--port", type=int, default=8791)
ap.add_argument("--scenario", action="append", default=[], help="file with TUI steps (see above)"); ap.add_argument("--screenshot", help="save a final screenshot here")
a = ap.parse_args(); web = os.path.abspath(a.web)
def meta(p):
    t = subprocess.run([APK, "adbdump", p], capture_output=True, text=True, env=os.environ).stdout
    m = re.search(r"depends:.*?\n((?:    - .*\n)+)", t); return [x.strip()[2:] for x in m.group(1).splitlines()] if m else []
for p_ in a.apk:
    if not os.path.isfile(p_): sys.exit("wasm-test: apk not found: %s  (did wasm-pack succeed? it prints the apk path last)" % p_)
if not os.path.isfile(f"{web}/terminal.html"): sys.exit("wasm-test: --web %s has no terminal.html (point it at the unzipped sdnetweb folder)" % web)
files = [os.path.abspath(p) for p in a.apk]; seen = set(); queue = list(files)
while queue:
    for d in meta(queue.pop()):
        d = re.split(r"[<>=~]", d)[0]
        if d in seen: continue
        seen.add(d); c = sorted(glob.glob(f"{KIT}/deps-apks/{d}-[0-9]*.apk"))
        if c and c[-1] not in files: files.append(c[-1]); queue.append(c[-1])
        elif not c: print("warning: dependency not in kit/deps-apks:", d)
tmp = tempfile.mkdtemp(); root = f"{tmp}/root"; os.makedirs(root)
r_ = subprocess.run([APK, "--root", root, "--initdb", "--arch", "wasm32", "--allow-untrusted", "--no-scripts", "--no-network", "--no-cache", "add", *files], capture_output=True, text=True, env=os.environ)
if r_.returncode: sys.exit("wasm-test: apk add into the scratch root failed (missing dependency? a dependency that is not in kit/deps-apks must be passed as another --apk):\n" + r_.stderr[-1500:])
bb = subprocess.run([APK, "--root", root, "info", "-L", "busybox"], capture_output=True, text=True, env=os.environ).stdout
for f in bb.splitlines():
    if f and " contains:" not in f: 
        try: os.remove(f"{root}/{f}")
        except OSError: pass
shutil.rmtree(f"{root}/include", ignore_errors=True); shutil.rmtree(f"{root}/lib/pkgconfig", ignore_errors=True)
subprocess.run("find . -name '*.a' -delete", shell=True, cwd=root)
for spec in a.data:
    loc, g = spec.split("=", 1)
    if not os.path.isfile(loc): sys.exit("wasm-test: --data file not found: " + loc)
    os.makedirs(os.path.dirname(f"{root}{g}"), exist_ok=True); shutil.copy(loc, f"{root}{g}")
names = subprocess.run("find . -mindepth 1 | sed 's#^\\./##' | sort -u", shell=True, cwd=root, capture_output=True, text=True).stdout
cpio = f"{web}/extra-kitpkg.cpio"
with open(cpio, "wb") as o: subprocess.run(["cpio", "-o", "-H", "newc", "--owner=0:0", "--quiet"], input=names.encode(), cwd=root, stdout=o, check=True)
print("overlay: %s (%.1f MB) from %d apk(s): %s" % (cpio, os.path.getsize(cpio) / 1e6, len(files), ", ".join(os.path.basename(f) for f in files)), flush=True)
class H(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm", ".js": "text/javascript", ".mjs": "text/javascript", ".cpio": "application/octet-stream", ".xz": "application/octet-stream"}
    def __init__(s, *x, **k): super().__init__(*x, directory=web, **k)
    def end_headers(s): s.send_header("Cross-Origin-Opener-Policy", "same-origin"); s.send_header("Cross-Origin-Embedder-Policy", "require-corp"); s.send_header("Cache-Control", "no-store"); super().end_headers()
    def log_message(s, *x): pass
srv = http.server.ThreadingHTTPServer(("127.0.0.1", a.port), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
sys.path.insert(0, os.environ.get("SKILL_DIR", "/mnt/skills/plugins/selenium-browser-testing/scripts")); from quick_check import build_driver
ANSI = re.compile(r"\x1b\[[0-9;?:]*[A-Za-z]|\x1b[=>]|\x1b\].*?(\x07|\x1b\\)|\r"); d = build_driver(); d.set_window_size(1100, 900); bad = 0
def out(): return ANSI.sub("", d.execute_script("return __t.out(0)"))
def typ(t): d.execute_script("__t.type(0, arguments[0])", t)
def run(cmd, tag, to):
    n = len(out()); typ(cmd + "; echo " + tag + "_$?\n"); e = time.time() + to
    while time.time() < e:
        o = out()[n:]; m = re.search(tag + r"_(\d+)", o.replace("echo " + tag, ""))
        if m: return int(m.group(1)), o
        time.sleep(1)
    return None, out()[n:]

KEYS = {"enter": "\r", "esc": "\x1b", "tab": "\t", "backspace": "\x7f", "up": "\x1b[A", "down": "\x1b[B", "right": "\x1b[C", "left": "\x1b[D", **{"ctrl-" + chr(97 + i): chr(1 + i) for i in range(26)}}
SCREEN_JS = "const t=__t.term(0),b=t.buffer.active,r=[];for(let y=0;y<t.rows;y++){const l=b.getLine(b.viewportY+y);r.push(l?l.translateToString(true):'')}return r.join('\\n')"
def screen(): return d.execute_script(SCREEN_JS)
def scenario(path, shell_tag=[0]):
    """returns True if every step passed"""
    mark = len(out()); last_send = mark
    for ln, raw in enumerate(open(path).read().splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"): continue
        verb, _, arg = line.partition(" "); where = f"{path}:{ln}: {line}"
        if verb == "send": last_send = len(out()); typ(arg.encode("latin-1", "backslashreplace").decode("unicode_escape"))   # NOT arg.encode().decode(...): that mangles UTF-8; time.sleep(0.3)
        elif verb == "key":
            if arg not in KEYS: print("FAIL", where, "unknown key"); return False
            last_send = len(out()); typ(KEYS[arg]); time.sleep(0.3)
        elif verb == "sleep": time.sleep(float(arg))
        elif verb == "shot": d.save_screenshot(arg)
        elif verb == "dump": print("--- screen ---\n" + "\n".join(l for l in screen().splitlines() if l.strip()) + "\n--------------", flush=True)
        elif verb in ("expect", "expect-out"):
            m = re.match(r"(.*?)(?:\s+(\d+))?$", arg); rx, to = m.group(1), int(m.group(2) or 20); e = time.time() + to
            while time.time() < e:
                hay = screen() if verb == "expect" else out()[last_send:]
                if re.search(rx, hay, re.M): break
                time.sleep(0.5)
            else:
                print("FAIL", where, "\n--- screen ---\n" + screen() + "\n--------------"); return False
            print("ok  ", where, flush=True)
        elif verb == "sh":
            cmd, _, rx = arg.partition(" => "); shell_tag[0] += 1; rc, o = run(cmd, f"S{shell_tag[0]}", 60)
            body = "\n".join(l for l in o.splitlines() if l.strip() and not l.startswith("SD#") and f"S{shell_tag[0]}_" not in l and cmd not in l)
            if rc != 0 or (rx and not re.search(rx, body, re.M)):
                print("FAIL", where, f"(exit {rc})\n" + body[-800:]); return False
            print("ok  ", where, "->", body[-120:].replace("\n", " | "), flush=True)
        else: print("FAIL", where, "unknown step"); return False
    return True
try:
    d.get(f"http://127.0.0.1:{a.port}/terminal.html?with=./extra-kitpkg.cpio&cpus={a.cpus}"); t0 = time.time()
    while not d.execute_script("return !!(window.__t && __t.booted)"):
        time.sleep(1)
        if time.time() - t0 > a.timeout: sys.exit("boot timeout")
    while "SD#" not in out() and time.time() - t0 < a.timeout: time.sleep(1)
    print("guest booted in %.0fs: %s" % (time.time() - t0, run("uname -sr", "U0", 60)[1].strip().splitlines()[1] if True else ""), flush=True)
    for spec in a.file:
        loc, g = spec.split("=", 1); typ("cat > %s <<'KITEOF'\n%sKITEOF\n" % (g, open(loc).read())); time.sleep(2)
    for i, c in enumerate(a.cmd):
        rc, o = run(c, f"K{i}", a.timeout); lines = [l for l in o.splitlines() if l.strip() and not l.startswith("SD#") and f"K{i}_" not in l]
        print(f"--- [{i}] {c}\n" + "\n".join(lines[-40:]) + f"\n--- exit {rc}", flush=True); bad |= (rc != 0)
    for sc in a.scenario:
        print(f"=== scenario {sc}", flush=True)
        if not scenario(sc): bad = 1; break
    if a.screenshot: d.save_screenshot(a.screenshot)
finally:
    d.quit(); srv.shutdown(); os.remove(cpio); shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if bad else 0)
