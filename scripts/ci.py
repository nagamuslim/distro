#!/usr/bin/env python3
"""Build changed recipes and publish them to sharded GitHub releases (apk-wasm32-1, -2, ...).
env: REPO=owner/name  SIGNKEY=private key file (publish only)  MODE=publish|check  SHARD_CAP=995"""
import glob, hashlib, json, os, pathlib, re, shutil, subprocess, sys, tempfile, time

T0 = time.monotonic()

KIT = pathlib.Path(__file__).resolve().parent.parent
REPO, MODE = os.environ['REPO'], os.environ.get('MODE', 'publish')
CAP = int(os.environ.get('SHARD_CAP', '995'))          # assets per release (GitHub allows 1000)
PREFIX, SEED = 'apk-wasm32-', 'seed'
TMP = pathlib.Path(tempfile.mkdtemp())
ENV = dict(os.environ, KIT=str(KIT), SYSROOT=f'{KIT}/sysroot', DEPS=f'{KIT}/deps',
           PATH=f"{KIT}/bin:{os.environ['PATH']}", LD_LIBRARY_PATH=f'{KIT}/lib')
for k in ('SIGNKEY', 'GH_TOKEN'): ENV.pop(k, None)     # upstream build scripts get neither the key path nor the token

def run(*a, **kw):
    return subprocess.run([str(x) for x in a], check=True, env=ENV, **kw)

def gh(*a):
    return subprocess.run(['gh', *map(str, a)], check=True, capture_output=True, text=True).stdout

def assets(tag):
    """Asset names of a release, or None if the release does not exist. Other errors abort."""
    try:
        rid = gh('api', f'repos/{REPO}/releases/tags/{tag}', '-q', '.id').strip()
    except subprocess.CalledProcessError as e:
        if '404' in e.stderr: return None
        sys.exit(e.stderr)
    return set(gh('api', '--paginate', f'repos/{REPO}/releases/{rid}/assets?per_page=100', '-q', '.[].name').split())

def download(tag, dest, pattern='*.apk'):
    dest.mkdir(parents=True, exist_ok=True)
    gh('release', 'download', tag, '-R', REPO, '-D', dest, '-p', pattern)

def depinstall(apk):
    run('wasm-dep', 'install', apk)

def recipe_vars(d):
    out = run('bash', '-c', 'REL=r0; . "$1/recipe.sh" >/dev/null 2>&1; printf "%s|%s|%s|%s" "$NAME" "$VERSION" "$REL" "$INSTALL_DEP"',
              '_', d, capture_output=True, text=True).stdout
    return out.split('|')

def digest(paths, extra=''):
    h = hashlib.sha256(extra.encode())
    for p in paths:
        for f in sorted([p] if p.is_file() else p.rglob('*')):
            if f.is_file(): h.update(str(f.relative_to(KIT)).encode() + b'\0' + f.read_bytes())
    return h.hexdigest()

def build(d, name, version, rel):
    tmp = KIT / 'recipes' / f'.ci-{d.name}'            # copy, so the REL bump never edits the real recipe
    shutil.rmtree(tmp, ignore_errors=True); shutil.copytree(d, tmp)
    with open(tmp / 'recipe.sh', 'a') as f: f.write(f'\nREL={rel}\n')
    work = TMP / 'work' / d.name
    try:
        for step in ('fetch', 'prepare', 'configure', 'build', 'install', 'post_install', 'pack'):
            run('wasm-port', tmp, '--work', work, '--only', step)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return work / 'out' / f'{name}-{version}-{rel}.apk'

# ---- what exists now
state_file = KIT / 'repo' / 'state.json'
state = json.loads(state_file.read_text()) if state_file.exists() else {'recipes': {}, 'shards': {}}
shards, n = {}, 1
while (a := assets(f'{PREFIX}{n}')) is not None:
    shards[n] = a; n += 1
published = {f: s for s, a in shards.items() for f in a if f.endswith('.apk')}

# ---- seed: packages that have no recipe (kept in the "seed" release, never in git)
if assets(SEED) is None: sys.exit('create the "seed" release and upload the base apks first')
download(SEED, TMP / 'seed')
for lib in ('zlib', 'bzip2', 'xz', 'sqlite3', 'readline', 'ncurses', 'openssl'):
    found = sorted(glob.glob(f'{TMP}/seed/{lib}-[0-9]*.apk'))
    if not found: sys.exit(f'seed release is missing {lib}')
    depinstall(found[-1])
for f in (TMP / 'seed').glob('*.apk'):               # apk downloads "name-version.apk", so the file name must match
    meta = dict(re.findall(r'^  (name|version): (\S+)', run(KIT / 'bin/apk', 'adbdump', f, capture_output=True, text=True).stdout, re.M))
    if f.name != f"{meta['name']}-{meta['version']}.apk": sys.exit(f"seed file {f.name} should be named {meta['name']}-{meta['version']}.apk")
new = {f.name: f for f in (TMP / 'seed').glob('*.apk') if f.name not in published}

# ---- build what changed: libraries first (alphabetical order satisfies today's dependencies), then programs
dirs = sorted(p.parent for p in (KIT / 'recipes').glob('[!.]*/recipe.sh'))
info = {d: recipe_vars(d) for d in dirs}
dirs.sort(key=lambda d: (info[d][3] != '1', d.name))
tools = [KIT / 'patches', KIT / 'rebuild-sysroot.sh'] + [KIT / 'bin' / t for t in ('wasmcc', 'wasm-pack', 'wasm-port', 'wasm-configure', 'wasm-cmake')]
chain, failed, done = digest(tools), [], {}
for d in dirs:
    if time.monotonic() - T0 > 4 * 3600: break   # publish what's done; next run continues
    name, version, rel, is_lib = info[d]
    h = digest([d], chain)
    old = state['recipes'].get(d.name, {})
    try:
        if old.get('hash') == h and old.get('file') in published:
            if is_lib == '1':
                download(f"{PREFIX}{published[old['file']]}", TMP / 'libs', old['file'])
                depinstall(TMP / 'libs' / old['file'])
        else:
            used = [int(m[1]) for f in [*published, *new] if (m := re.fullmatch(re.escape(f'{name}-{version}') + r'-r(\d+)\.apk', f))]
            rel = f'r{max([int(rel[1:])] + [u + 1 for u in used])}'
            print(f'### building {name}-{version}-{rel}', flush=True)
            apk = build(d, name, version, rel)
            if is_lib == '1': depinstall(apk)
            new[apk.name] = apk
            done[d.name] = {'hash': h, 'file': apk.name}
    except subprocess.CalledProcessError as e:
        failed.append(d.name); print(f'!!! {d.name} failed: {e}', flush=True)
    if is_lib == '1': chain = h                        # a changed library rebuilds everything after it

if MODE == 'check':
    sys.exit(f'failed: {failed}' if failed else 0)

# ---- assign new files to shards (existing files never move)
last = max(shards, default=1)
shards.setdefault(last, set())
touched = {s for s, a in shards.items() if sorted(f for f in a if f.endswith('.apk')) != state['shards'].get(str(s))}
add = {}
for f in sorted(new):
    if len(shards[last] | {'Packages.adb', f}) > CAP:
        last += 1; shards[last] = set()
    shards[last].add(f); add.setdefault(last, []).append(f); touched.add(last)

base = f'https://github.com/{REPO}/releases/download'
for s in sorted(touched):
    tag, d = f'{PREFIX}{s}', TMP / f'shard{s}'
    d.mkdir(exist_ok=True)
    if assets(tag) is None:
        gh('release', 'create', tag, '-R', REPO, '--title', tag, '--notes', 'apk repository', '--latest=false')
    if any(f.endswith('.apk') and f not in add.get(s, []) for f in shards[s]):
        download(tag, d)
    for f in add.get(s, []):
        shutil.copy(new[f], d / f)
    apks = sorted(d.glob('*.apk'))
    if not apks: continue
    run(KIT / 'bin/apk', 'mkndx', '--allow-untrusted', '--sign-key', os.environ['SIGNKEY'], '-o', d / 'Packages.adb', *apks)
    for f in add.get(s, []):                           # packages first, index last
        gh('release', 'upload', tag, d / f, '-R', REPO)
    gh('release', 'upload', tag, d / 'Packages.adb', '-R', REPO, '--clobber')
    lines = [f'Index: {base}/{tag}/Packages.adb', f'{len(apks)} packages', ''] + [f'- {f.name}' for f in apks]
    (d / 'notes.md').write_text('\n'.join(lines)[:100000])
    gh('release', 'edit', tag, '-R', REPO, '--notes-file', d / 'notes.md')

# ---- tracking files (committed by the workflow)
state['recipes'].update(done)
state['shards'] = {str(s): sorted(f for f in a if f.endswith('.apk')) for s, a in shards.items()}
state_file.parent.mkdir(exist_ok=True)
state_file.write_text(json.dumps(state, indent=1, sort_keys=True) + '\n')
(KIT / 'repo' / 'repositories').write_text(''.join(f'{base}/{PREFIX}{s}/Packages.adb\n' for s, a in sorted(shards.items()) if any(f.endswith('.apk') for f in a)))
if failed: sys.exit(f'published the rest, but these failed: {failed}')
