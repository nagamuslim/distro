#!/usr/bin/env python3
"""pam-static.py BUILDDIR OUTDIR [modules]  - from a configured+compiled Linux-PAM meson tree (ninja -k0, the .so links fail on wasm), make
   * OUTDIR/modules/<module>.o  every PAM module's objects merged (ld -r), globals renamed (pam_sm_* -> pam_<m>_sm_*, clashing helpers prefixed)
   * OUTDIR/modules.json        {module: [pam_sm_* entry points]}
   The registry (static replacement for dlopen of /lib/security/*.so) is generated later by make-registry.py, because it also has to contain
   pam_systemd, which comes from the systemd build."""
import collections, json, os, shlex, subprocess, sys
B, O = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); os.makedirs(O + "/modules", exist_ok=True); os.makedirs(O + "/obj", exist_ok=True)
SYMS = ["authenticate", "setcred", "acct_mgmt", "open_session", "close_session", "chauthtok"]
MODS = sys.argv[3].split(",") if len(sys.argv) > 3 else ["pam_permit","pam_deny","pam_unix","pam_env","pam_limits","pam_umask","pam_nologin","pam_shells","pam_succeed_if","pam_rootok","pam_localuser","pam_warn","pam_wheel","pam_faildelay","pam_listfile","pam_time","pam_group","pam_motd","pam_mail","pam_echo","pam_loginuid","pam_faillock","pam_access","pam_usertype","pam_issue","pam_debug"]
cc = json.load(open(B + "/compile_commands.json"))
def entries(m): return [x for x in cc if ("modules/%s/" % m) in x["file"] and ".so.p" in x["output"] and "/tst-" not in x["output"]]
def run(toks): r = subprocess.run(toks, cwd=B, capture_output=True, text=True); return r
def compile_mod(m, extra):
    outs = []
    for e in entries(m):
        toks = shlex.split(e["command"]); out = "%s/obj/%s__%s.o" % (O, m, os.path.basename(e["file"]).replace(".c", ""))
        toks[toks.index("-o") + 1] = out
        for k in sorted([k for k, t in enumerate(toks) if t in ("-MF", "-MQ")], reverse=True): del toks[k:k + 2]
        toks = [t for t in toks if t != "-MD"]; pfx = m.replace("pam_", "")
        if os.environ.get("NOFORK_H"): toks += ["-include", os.environ["NOFORK_H"]]   # tombl/musl declares no fork(): it fails with ENOSYS at run time instead
        if m == "pam_unix": toks += ["-DPAM_UNIX_TRY_GETSPNAM"]   # read /etc/shadow directly (we run as root; no fork for the unix_chkpwd helper)
        toks += ["-Dpam_sm_%s=pam_%s_sm_%s" % (s, pfx, s) for s in SYMS] + ["-D%s=%s_%s" % (x, pfx, x) for x in extra]
        r = run(toks)
        if r.returncode: print("COMPILE FAIL", m, e["file"], r.stderr[-300:]); return None
        outs.append(out)
    return outs
def defs(objs):
    d = set()
    for o in objs:
        for l in subprocess.check_output(["llvm-nm-19", "--defined-only", "--extern-only", o], text=True).splitlines():
            p = l.split()
            if len(p) == 3 and p[1] in "TDBRV": d.add(p[2])
    return d
objs, ok = {}, []
for m in MODS:
    o = compile_mod(m, [])
    if o: objs[m] = o; ok.append(m)
libpam = set()   # names libpam.a already defines: a module must not define the same global
for a in [O + "/libpam.a"]:
    if os.path.exists(a):
        for l in subprocess.check_output(["llvm-nm-19", "--defined-only", "--extern-only", a], text=True).splitlines():
            p = l.split()
            if len(p) == 3 and p[1] in "TDBRV": libpam.add(p[2])
owner = collections.defaultdict(set)
for m in ok:
    for x in defs(objs[m]):
        if not x.startswith("pam_%s_sm_" % m.replace("pam_", "")): owner[x].add(m)
conf = {m: [] for m in ok}
for x, ms in owner.items():
    if len(ms) > 1 or x in libpam:
        for m in ms: conf[m].append(x)
for m in ok:
    if conf[m]: objs[m] = compile_mod(m, conf[m]); print("renamed in", m, ":", len(conf[m]), "symbols")
table = {}
for m in ok:
    subprocess.run(["wasm-ld-19", "-r", "-o", "%s/modules/%s.o" % (O, m)] + objs[m], check=True)
    d = defs(objs[m]); pfx = m.replace("pam_", ""); table[m + ".so"] = ["pam_sm_%s" % s for s in SYMS if "pam_%s_sm_%s" % (pfx, s) in d]
    table[m + ".so"] = {"pam_sm_%s" % s: "pam_%s_sm_%s" % (pfx, s) for s in SYMS if "pam_%s_sm_%s" % (pfx, s) in d}
json.dump(table, open(O + "/modules.json", "w"), indent=1); print("modules:", len(ok), "of", len(MODS))
