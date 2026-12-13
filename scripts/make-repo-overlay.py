#!/usr/bin/env python3
"""Build an initramfs overlay (newc cpio, 4-byte padded) that points apk at this repository.
  make-repo-overlay.py OUT.cpio --key keys/nagamuslim.rsa.pub --repositories repo/repositories [--keep-lowland repo-line ...]
Contents: /etc/apk/keys/<keyfile name>  and  /etc/apk/repositories (one URL per line). Later initramfs parts win, so load it LAST (?with=...).
The key is added next to the existing keys (default site key stays trusted); the repositories file REPLACES the low.land entry."""
import argparse, pathlib, struct, sys
ap = argparse.ArgumentParser(); ap.add_argument('out'); ap.add_argument('--key', action='append', required=True)
ap.add_argument('--repositories', required=True, help='file with one Packages.adb URL per line (repo/repositories)')
ap.add_argument('--keep', action='append', default=[], help='extra repository line to keep (e.g. the low.land one)')
a = ap.parse_args()
lines = [l.strip() for l in pathlib.Path(a.repositories).read_text().splitlines() if l.strip() and not l.startswith('#')] + a.keep
if not lines: sys.exit('repositories file is empty')
files = [('etc', None), ('etc/apk', None), ('etc/apk/keys', None)]
for k in a.key: files.append((f'etc/apk/keys/{pathlib.Path(k).name}', pathlib.Path(k).read_bytes()))
files.append(('etc/apk/repositories', ('\n'.join(lines) + '\n').encode()))
out, ino = bytearray(), 1
def pad(): out.extend(b'\0' * (-len(out) % 4))
def entry(name, mode, data):
    global ino
    nm = name.encode() + b'\0'
    out.extend(b'070701' + b''.join(b'%08X' % v for v in (ino, mode, 0, 0, 1 + (data is None), 0, len(data or b''), 0, 0, 0, 0, len(nm), 0)))
    out.extend(nm); pad(); out.extend(data or b''); pad(); ino += 1
for n, d in files: entry(n, 0o040755 if d is None else 0o100644, d)
entry('TRAILER!!!', 0, None)
pathlib.Path(a.out).write_bytes(bytes(out)); print(f'{a.out}: {len(out)} bytes, {len(lines)} repo line(s), {len(a.key)} key(s)')
