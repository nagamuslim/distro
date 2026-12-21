#!/usr/bin/env python3
"""make-registry.py PAMDIR OUT.a [extra.o ...]  - build libpam-static.a: the static module registry for libpam (replaces dlopen/dlsym of the
   /lib/security/*.so files: libpam calls _pam_dlopen/_pam_dlsym/_pam_dlclose/_pam_dlerror, which this provides).  Extra objects (pam_systemd's, from the
   systemd build) are scanned for pam_sm_* entry points and registered under the module name given as NAME=file.o (e.g. pam_systemd.so=pam_systemd.o)."""
import json, os, subprocess, sys, tempfile
D, OUT = sys.argv[1], os.path.abspath(sys.argv[2]); extra = [a.split("=", 1) for a in sys.argv[3:]]
SYMS = ["authenticate", "setcred", "acct_mgmt", "open_session", "close_session", "chauthtok"]
table = {k: v for k, v in json.load(open(D + "/modules.json")).items()}
objs = sorted(os.path.join(D, "modules", f) for f in os.listdir(D + "/modules") if f.endswith(".o"))
for name, o in extra:
    d = subprocess.check_output(["llvm-nm-19", "--defined-only", "--extern-only", o], text=True).split()
    table[name] = {"pam_sm_" + s: "pam_sm_" + s for s in SYMS if "pam_sm_" + s in d}; objs.append(os.path.abspath(o))
decl = sorted({f for t in table.values() for f in t.values()})
g = '#include <string.h>\n#include <stddef.h>\ntypedef int (*servicefn)(void*,int,int,const char**);\n' + "\n".join("extern int %s(void*,int,int,const char**);" % f for f in decl)
g += '\nstruct sym{const char*n;servicefn f;};struct mod{const char*name;const struct sym*s;int n;};\n'
for i, (n, t) in enumerate(table.items()): g += 'static const struct sym t%d[]={%s};\n' % (i, ",".join('{"%s",(servicefn)%s}' % kv for kv in t.items()) or "{0,0}")
g += 'static const struct mod mods[]={' + ",".join('{"%s",t%d,%d}' % (n, i, len(t)) for i, (n, t) in enumerate(table.items())) + '};\n'
g += '''void *_pam_dlopen(const char *p){const char*b=strrchr(p,'/');b=b?b+1:p;for(size_t i=0;i<sizeof mods/sizeof*mods;i++)if(!strcmp(b,mods[i].name))return (void*)&mods[i];return NULL;}
servicefn _pam_dlsym(void*h,const char*s){const struct mod*m=h;for(int i=0;i<m->n;i++)if(!strcmp(s,m->s[i].n))return m->s[i].f;return NULL;}
void _pam_dlclose(void*h){(void)h;}
const char*_pam_dlerror(void){return "module not built in (static PAM registry)";}
'''
with tempfile.TemporaryDirectory() as t:
    open(t + "/glue.c", "w").write(g)
    subprocess.run([os.environ["KIT"] + "/bin/wasmcc", "-Os", "-c", t + "/glue.c", "-o", t + "/glue.o"], check=True, env=dict(os.environ, WASMCC_QUIET="1"))
    if os.path.exists(OUT): os.remove(OUT)
    subprocess.run(["llvm-ar-19", "rcs", OUT, t + "/glue.o"] + objs, check=True)
print("registry:", {k: len(v) for k, v in table.items()})
