#!/usr/bin/env python3
"""One table of everything the repo knows about, and who (if anyone) watches each entry for new versions.
  trace.py              offline: recipes (also disabled recipe.sh.off), how each is tracked, and seed packages that have no recipe
  trace.py --upstream   also ask upstream for the newest version (git tags via ls-remote, Ubuntu devel Sources index)
Tracking: 'renovate' = GIT_URL+GIT_TAG matched by renovate.json; 'update-recipes' = SRC_URL on archive.ubuntu.com (scripts/update-recipes.py);
'NONE' = nobody notices a new release. A disabled recipe is still reported so it cannot be forgotten."""
import json, pathlib, re, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
UP = '--upstream' in sys.argv
cfg = json.loads((ROOT / 'renovate.json').read_text())
pats = [re.compile(re.sub(r'\(\?<(\w+)>', r'(?P<\1>', m)) for cm in cfg.get('customManagers', []) for m in cm.get('matchStrings', [])]
fpat = [re.compile(x.strip('/')) for cm in cfg.get('customManagers', []) for x in cm.get('managerFilePatterns', cm.get('fileMatch', []))]
def var(t, k):
    m = re.search(rf'^\s*{k}=("?)([^;\s"]*)\1', t, re.M) or re.search(rf'[;\s]{k}=("?)([^;\s"]*)\1', t)
    return m[2] if m else ''
rows = []
for d in sorted((ROOT / 'recipes').iterdir()):
    for fn in ('recipe.sh', 'recipe.sh.off'):
        f = d / fn
        if not f.exists(): continue
        t = f.read_text(); rel = f.relative_to(ROOT).as_posix()
        name, ver, git, tag, src = var(t, 'NAME'), var(t, 'VERSION'), var(t, 'GIT_URL'), var(t, 'GIT_TAG'), var(t, 'SRC_URL')
        by = []
        if git and any(p.search(t) for p in pats) and any(p.search(rel) for p in fpat): by.append('renovate')
        if 'archive.ubuntu.com/ubuntu/pool/' in src and fn == 'recipe.sh': by.append('update-recipes')
        if 'archive.ubuntu.com/ubuntu/pool/' in src and fn != 'recipe.sh': by.append('update-recipes(report only)')
        new = ''
        if UP:
            try:
                if git:
                    tags = subprocess.run(['git', 'ls-remote', '--tags', '--sort=-v:refname', git], capture_output=True, text=True, timeout=60).stdout
                    vs = [re.sub(r'^(refs/tags/)?(v|n|jq-)?', '', l.split('\t')[1][10:]) for l in tags.splitlines() if '^{}' not in l]
                    vs = [v for v in vs if re.fullmatch(r'\d+(\.\d+)*', v)]
                    new = vs[0] if vs else '?'
                elif 'archive.ubuntu.com' in src: new = '(see update-recipes.py)'
            except Exception as e: new = f'? {e}'
        rows.append((name or d.name, ver, 'git-tag' if git else 'tarball' if src else '?', 'DISABLED' if fn != 'recipe.sh' else 'on', '+'.join(by) or 'NONE', new))
w = [max(len(str(r[i])) for r in rows + [('name', 'version', 'source', 'state', 'tracked by', 'upstream newest')]) for i in range(6)]
for r in [('name', 'version', 'source', 'state', 'tracked by', 'upstream newest')] + rows:
    print('  '.join(str(c).ljust(w[i]) for i, c in enumerate(r)).rstrip() if (r[5] or UP or True) else '')
st = json.loads((ROOT / 'repo/state.json').read_text()) if (ROOT / 'repo/state.json').exists() else {}
built = {v['file'].rsplit('-', 2)[0] for v in st.get('recipes', {}).values()} | {r[0] for r in rows}
seed = sorted({a.rsplit('-', 2)[0] for a in sum(st.get('shards', {}).values(), [])} - built)
print(f'\nseed packages with NO recipe in git (nothing rebuilds or tracks them; update by uploading a new apk to the "seed" release): {len(seed)}\n  ' + ', '.join(seed))
