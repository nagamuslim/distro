#!/usr/bin/env python3
"""wasmcheck.py FILE...  one line per wasm binary: kind, memory, imports. Exit 1 if an EXECUTABLE (exports _start) is not
built for the lowland guest: memory must be imported AND shared, max memory set. Non-wasm files are skipped silently."""
import sys
def leb(b, p):
    r = s = 0
    while True:
        x = b[p]; p += 1; r |= (x & 0x7f) << s; s += 7
        if not x & 0x80: return r, p
def name(b, p):
    n, p = leb(b, p); return b[p:p + n].decode("utf8", "replace"), p + n
def limits(b, p):
    f = b[p]; p += 1; mn, p = leb(b, p); mx = None
    if f & 1: mx, p = leb(b, p)
    return dict(min=mn, max=mx, shared=bool(f & 2)), p
def parse(path):
    try: d = open(path, "rb").read()
    except (IsADirectoryError, FileNotFoundError, PermissionError) as e: print("%s: cannot read (%s)" % (path, type(e).__name__), file=sys.stderr); return None
    if d[:4] != b"\0asm": return None
    imports, exports, mem, p = [], [], None, 8
    while p < len(d):
        sid = d[p]; p += 1; ln, p = leb(d, p); e = p; q = p
        if sid == 2:
            c, q = leb(d, q)
            for _ in range(c):
                m, q = name(d, q); n, q = name(d, q); k = d[q]; q += 1
                if k == 0: _, q = leb(d, q)
                elif k == 1: q += 1; _, q = limits(d, q)
                elif k == 2: mem, q = limits(d, q)
                elif k == 3: q += 2
                imports.append("%s.%s" % (m, n))
        elif sid == 7:
            c, q = leb(d, q)
            for _ in range(c):
                n, q = name(d, q); k = d[q]; q += 1; _, q = leb(d, q); exports.append(n)
        p = e + ln
    return imports, exports, mem
bad = 0
for f in sys.argv[1:]:
    r = parse(f)
    if r is None: continue
    imp, exp, mem = r; exe = "_start" in exp
    probs = []
    if exe and not (mem and mem["shared"]): probs.append("memory not imported+shared")
    if exe and mem and mem["max"] is None: probs.append("no max memory")
    host = sorted(i for i in imp if not i.startswith("env."))
    print("%s: %s, memory %s, host imports: %s%s" % (f, "exec" if exe else "module", ("min=%d max=%s shared=%s" % (mem["min"], mem["max"], mem["shared"])) if mem else "none", ",".join(host) or "-", ("   PROBLEM: " + "; ".join(probs)) if probs else ""))
    bad |= bool(probs)
sys.exit(bad)
