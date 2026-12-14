#!/usr/bin/env python3
"""Find newer upstream sources for tarball recipes (SRC_URL on archive.ubuntu.com) using the signed Ubuntu *devel* Sources index.
  update-recipes.py            list recipes whose devel orig tarball differs from the recipe
  update-recipes.py --apply    also rewrite VERSION, SRC_URL, SRC_SHA256 (sha512 from the index is verified, sha256 computed here)
Only edits recipes; it never builds. CI (MODE=check on the PR) builds and tests. Version strings with '+' other than '+dfsg' are NOT guessed: review those by hand."""
import hashlib, lzma, pathlib, re, sys, urllib.request
APPLY = '--apply' in sys.argv
REC = sorted(pathlib.Path(__file__).resolve().parent.parent.glob('recipes/*/recipe.sh*'))
get = lambda u: urllib.request.urlopen(u, timeout=120).read()
idx = {}
for comp in ('main', 'universe'):
    for blk in lzma.decompress(get(f'https://archive.ubuntu.com/ubuntu/dists/devel/{comp}/source/Sources.xz')).decode('utf-8', 'replace').split('\n\n'):
        m = re.search(r'^Package: (\S+)', blk, re.M)
        if m: idx[m[1]] = blk
for r in REC:
    t = r.read_text(); u = re.search(r'SRC_URL=(\S+/pool/(\w+)/[^/]+/([^/]+)/([^/\s]+))', t)
    if not u: continue
    url, comp, src, cur = u.groups(); blk = idx.get(src)
    if not blk: print(f'{r.parent.name}: source package {src} not in devel'); continue
    orig = re.findall(r'^ ([0-9a-f]{128}) (\d+) (\S+\.orig\.tar\.\w+)$', blk, re.M)
    if not orig: print(f'{r.parent.name}: no orig tarball listed'); continue
    h512, size, new = orig[0]
    if new == cur: print(f'{r.parent.name}{" [DISABLED]" if r.name.endswith(".off") else ""}: up to date ({cur})'); continue
    ver = re.fullmatch(re.escape(src.split('1.6')[0] if src.startswith('libpng') else src) + r'_?(.+)\.orig\.tar\.\w+', new) or re.search(r'_([^_]+)\.orig\.', new)
    ver = re.sub(r'\+dfsg$', '', ver[1])
    off = r.name.endswith('.off')
    print(f'{r.parent.name}{" [DISABLED recipe.sh.off]" if off else ""}: {cur} -> {new}  (VERSION {ver}, {int(size)>>20} MiB)')
    if not APPLY or off: continue   # disabled recipes are reported, never rewritten
    if '+' in ver: print('   not applied: complex version, edit by hand'); continue
    data = get(url.rsplit('/', 1)[0] + '/' + new)
    assert hashlib.sha512(data).hexdigest() == h512, 'sha512 mismatch against the signed index'
    t = re.sub(r'SRC_URL=\S+', 'SRC_URL=' + url.rsplit('/', 1)[0] + '/' + new, t, 1)
    t = re.sub(r'SRC_SHA256=[0-9a-f]{64}', 'SRC_SHA256=' + hashlib.sha256(data).hexdigest(), t, 1)
    t = re.sub(r'VERSION=[^;\s]+', 'VERSION=' + ver, t, 1); r.write_text(t); print('   rewritten')
