#!/usr/bin/env python3
"""NAR sha256 (SRI) of a tarball's contents with the single top-level dir stripped,
mimicking nixpkgs fetchzip (stripRoot=true). Hand-written; validated against a known hash."""
import sys, tarfile, hashlib, base64, struct

def pad(b): return b + b"\0" * ((8 - len(b) % 8) % 8)
class H:
    def __init__(s): s.h = hashlib.sha256()
    def s(s_, b):
        if isinstance(b, str): b = b.encode()
        s_.h.update(struct.pack("<Q", len(b))); s_.h.update(pad(b))
def build(tf):
    root = {}
    members = {m.name.rstrip('/'): m for m in tf.getmembers()}
    for name, m in members.items():
        if name in ("pax_global_header",): continue
        parts = name.split('/')
        node = root
        for p in parts[:-1]:
            node = node.setdefault(p, {"__dir__": True})
        if m.isdir():
            node.setdefault(parts[-1], {"__dir__": True})
        else:
            node[parts[-1]] = m
    return root
def resolve(tf, m, members):
    while m.islnk():  # hard link -> content of target
        m = members[m.linkname.rstrip('/')]
    return m
def ser(h, tf, node, members):
    if isinstance(node, dict):
        h.s("("); h.s("type"); h.s("directory")
        for k in sorted(x for x in node if x != "__dir__"):
            h.s("entry"); h.s("("); h.s("name"); h.s(k); h.s("node")
            ser(h, tf, node[k], members); h.s(")")
        h.s(")")
    else:
        m = node
        if m.issym():
            h.s("("); h.s("type"); h.s("symlink"); h.s("target"); h.s(m.linkname); h.s(")"); return
        src = resolve(tf, m, members)
        data = tf.extractfile(src).read()
        h.s("("); h.s("type"); h.s("regular")
        if m.mode & 0o100: h.s("executable"); h.s("")
        h.s("contents"); h.s(data); h.s(")")
def main(path):
    tf = tarfile.open(path)
    members = {m.name.rstrip('/'): m for m in tf.getmembers()}
    root = build(tf)
    tops = [k for k in root if k != "__dir__"]
    assert len(tops) == 1, tops
    top = root[tops[0]]
    h = H(); h.s("nix-archive-1"); ser(h, tf, top, members)
    print("sha256-" + base64.b64encode(h.h.digest()).decode())
main(sys.argv[1])
