"""Pure helpers for scripts/ci.py (kept separate so they can be tested without GitHub)."""
import hashlib, re, subprocess

VOLATILE = re.compile(r'\s+(version|hashes|mtime|unique-id|file-size):|# ADB block')

def fingerprint_text(adbdump):
    """Content identity of an apk: its `apk adbdump` minus the lines that change on every rebuild (revision, package id, mtimes, block sizes).
    File names, modes, sizes and the sha256 of every file stay in, so two apks with the same fingerprint install byte-identical files."""
    return hashlib.sha256('\n'.join(l for l in adbdump.splitlines() if not VOLATILE.match(l)).encode()).hexdigest()

def fingerprint_apk(apk, apk_bin, env=None):
    out = subprocess.run([str(apk_bin), 'adbdump', '--allow-untrusted', str(apk)], check=True, capture_output=True, text=True, env=env).stdout
    return fingerprint_text(out)

def closure(declared, names):
    """Transitive BUILD_DEPS of `names` (declared: recipe dir -> list of dirs, or None when the recipe does not declare any)."""
    seen, todo = set(), list(names)
    while todo:
        n = todo.pop()
        for x in declared.get(n) or []:
            if x not in seen: seen.add(x); todo.append(x)
    return seen

def dep_set(name, declared, libs_before):
    """What a recipe's hash depends on. Declared BUILD_DEPS (even an empty list) -> exactly that closure.
    Not declared -> the old behaviour: every library built before it."""
    return closure(declared, [name]) if declared.get(name) is not None else set(libs_before)

def order(dirs, declared):
    """Stable order where every declared dependency comes before the recipe that needs it."""
    out, seen = [], set()
    def visit(n):
        if n in seen: return
        seen.add(n)
        for x in sorted(declared.get(n) or []):
            if x in names: visit(x)
        out.append(n)
    names = set(dirs)
    for n in dirs: visit(n)
    return out

def keep_newest(files, keep, protect=()):
    """Group `name-version-rN.apk` files; return the ones to delete: all but the `keep` newest revisions of each name-version (protected files stay)."""
    groups = {}
    for f in files:
        m = re.fullmatch(r'(.+)-r(\d+)\.apk', f)
        if m: groups.setdefault(m[1], []).append((int(m[2]), f))
    drop = set()
    for revs in groups.values():
        revs.sort()
        drop |= {f for _, f in revs[:-keep]} if keep > 0 and len(revs) > keep else set()
    return drop - set(protect)
