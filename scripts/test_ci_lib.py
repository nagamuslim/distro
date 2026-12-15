#!/usr/bin/env python3
"""python3 scripts/test_ci_lib.py   (no network, no apk needed)"""
import pathlib, re, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from ci_lib import closure, dep_set, fingerprint_text, keep_newest, order
ROOT = pathlib.Path(__file__).resolve().parent.parent
DUMP = '''# ADB block, size: {size}, compat: 0, ver: 0
info:
  name: jq
  version: 1.8.2-{rel}
  hashes: {pid}
paths:
  - name: usr/bin
    files:
      - name: jq
        size: 997222
        mtime: {mtime}
        hash: {fh}
'''
def dump(rel='r0', pid='aa', mtime=1, fh='921c', size=100): return DUMP.format(rel=rel, pid=pid, mtime=mtime, fh=fh, size=size)

def recipes():
    out = {}
    for f in sorted((ROOT / 'recipes').glob('[!.]*/recipe.sh')):
        t = f.read_text(); m = re.search(r'^BUILD_DEPS="([^"]*)"', t, re.M)
        out[f.parent.name] = (m[1].split() if m else None, 'INSTALL_DEP=1' in t)
    return out

class T(unittest.TestCase):
    def test_fingerprint_ignores_revision_id_mtime_block_size(self):
        self.assertEqual(fingerprint_text(dump('r0', 'aa', 1, size=100)), fingerprint_text(dump('r7', 'bb', 999, size=104)))
    def test_fingerprint_sees_content(self):
        self.assertNotEqual(fingerprint_text(dump(fh='921c')), fingerprint_text(dump(fh='beef')))
    def test_closure_and_order(self):
        decl = {'ffmpeg': ['libvorbis', 'x264'], 'libvorbis': ['libogg'], 'libogg': [], 'x264': []}
        self.assertEqual(closure(decl, ['ffmpeg']), {'libvorbis', 'x264', 'libogg'})
        o = order(['ffmpeg', 'libvorbis', 'libogg', 'x264'], decl)
        self.assertLess(o.index('libogg'), o.index('libvorbis')); self.assertLess(o.index('libvorbis'), o.index('ffmpeg'))
    def test_undeclared_keeps_old_behaviour(self):
        self.assertEqual(dep_set('foo', {'foo': None}, ['a', 'b']), {'a', 'b'})
        self.assertEqual(dep_set('foo', {'foo': []}, ['a', 'b']), set())
    def test_keep_newest(self):
        fs = ['jq-1.8.2-r0.apk', 'jq-1.8.2-r1.apk', 'jq-1.8.2-r2.apk', 'python-3.13.14-r0.apk', 'python-3.15.2-r0.apk', 'jq-1.9-r0.apk']
        self.assertEqual(keep_newest(fs, 1), {'jq-1.8.2-r0.apk', 'jq-1.8.2-r1.apk'})
        self.assertEqual(keep_newest(fs, 2), {'jq-1.8.2-r0.apk'})
        self.assertEqual(keep_newest(fs, 0), set())                                   # 0 = pruning off
        self.assertEqual(keep_newest(fs, 1, protect={'jq-1.8.2-r1.apk'}), {'jq-1.8.2-r0.apk'})
    def test_real_recipes_are_consistent(self):
        r = recipes(); decl = {k: v[0] for k, v in r.items()}
        for k, (deps, _) in r.items():
            for x in deps or []: self.assertIn(x, r, f'{k}: BUILD_DEPS names unknown recipe {x}')
        self.assertNotIn(None, decl.values(), [k for k, v in decl.items() if v is None])   # every active recipe declares BUILD_DEPS

def affected(changed, decl, libs):
    """recipes whose hash input changes when `changed` produces new bytes: old rule vs BUILD_DEPS rule"""
    names = sorted(decl, key=lambda n: (n not in libs, n))
    old, new, seen = set(), set(), False
    for i, n in enumerate(names):
        before = [x for x in names[:i] if x in libs]
        if changed in dep_set(n, {k: None for k in decl}, before) or n == changed: old.add(n)
        if changed in dep_set(n, decl, before) or n == changed: new.add(n)
    return old, new

class Sim(unittest.TestCase):
    def test_simulation(self):
        r = recipes(); decl = {k: v[0] for k, v in r.items()}; libs = {k for k, v in r.items() if v[1]}
        print(f'\n{"change in":16} {"rebuilt, old rule":>18} {"rebuilt, BUILD_DEPS":>20}')
        for c in ('libcxx', 'libogg', 'libpng', 'libjpeg-turbo', 'x264', 'jq'):
            o, n = affected(c, decl, libs); print(f'{c:16} {len(o):18} {len(n):20}   -> {sorted(n)}')
            self.assertLessEqual(len(n), len(o))
        o, n = affected('libogg', decl, libs); self.assertEqual(n, {'libogg', 'libvorbis', 'ffmpeg'})
if __name__ == '__main__': unittest.main(verbosity=1)
