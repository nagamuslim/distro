"""Minimal pure-Python mmap stand-in for kernels where mmap(2) returns ENOSYS (pip's vendored cachecontrol imports it).
Anonymous and file-backed maps are emulated with an in-memory bytearray; write-back happens on flush()/close()."""
import os
ACCESS_DEFAULT, ACCESS_READ, ACCESS_WRITE, ACCESS_COPY = 0, 1, 2, 3
PAGESIZE = ALLOCATIONGRANULARITY = 4096
PROT_READ, PROT_WRITE, PROT_EXEC = 1, 2, 4
MAP_SHARED, MAP_PRIVATE, MAP_ANON = 1, 2, 0x20
MAP_ANONYMOUS = MAP_ANON
class mmap:
    def __init__(self, fileno, length, flags=MAP_SHARED, prot=PROT_READ | PROT_WRITE, access=ACCESS_DEFAULT, offset=0):
        self._fd = fileno; self._off = offset; self._pos = 0; self._closed = False
        self._write = access == ACCESS_WRITE or (access == ACCESS_DEFAULT and bool(prot & PROT_WRITE) and flags & MAP_SHARED and fileno != -1)
        if fileno == -1:
            if length <= 0: raise ValueError("cannot mmap an empty anonymous region")
            self._buf = bytearray(length)
        else:
            size = os.fstat(fileno).st_size
            if length == 0: length = size - offset
            if length < 0 or offset + length > size and not self._write: raise ValueError("mmap length is greater than file size")
            old = os.lseek(fileno, 0, os.SEEK_CUR); os.lseek(fileno, offset, os.SEEK_SET)
            data = b""
            while len(data) < min(length, max(size - offset, 0)):
                c = os.read(fileno, min(length, size - offset) - len(data))
                if not c: break
                data += c
            os.lseek(fileno, old, os.SEEK_SET)
            self._buf = bytearray(data.ljust(length, b"\0"))
    def _chk(self):
        if self._closed: raise ValueError("mmap closed or invalid")
    def __len__(self): self._chk(); return len(self._buf)
    def __getitem__(self, k): self._chk(); r = self._buf[k]; return bytes(r) if isinstance(k, slice) else r
    def __setitem__(self, k, v): self._chk(); self._buf[k] = v if not isinstance(k, int) or isinstance(v, int) else v[0]
    def read(self, n=-1):
        self._chk(); e = len(self._buf) if n is None or n < 0 else min(len(self._buf), self._pos + n)
        r = bytes(self._buf[self._pos:e]); self._pos = e; return r
    def read_byte(self): self._chk(); b = self._buf[self._pos]; self._pos += 1; return b
    def readline(self):
        self._chk(); i = self._buf.find(b"\n", self._pos); e = len(self._buf) if i < 0 else i + 1
        r = bytes(self._buf[self._pos:e]); self._pos = e; return r
    def write(self, data):
        self._chk(); n = len(data); self._buf[self._pos:self._pos + n] = data; self._pos += n; return n
    def write_byte(self, b): self.write(bytes([b]))
    def seek(self, pos, whence=0):
        self._chk(); self._pos = pos if whence == 0 else self._pos + pos if whence == 1 else len(self._buf) + pos; return self._pos
    def tell(self): self._chk(); return self._pos
    def size(self): self._chk(); return len(self._buf)
    def find(self, sub, start=0, end=None): self._chk(); return self._buf.find(sub, start, len(self._buf) if end is None else end)
    def rfind(self, sub, start=0, end=None): self._chk(); return self._buf.rfind(sub, start, len(self._buf) if end is None else end)
    def flush(self, *a):
        self._chk()
        if self._fd != -1 and self._write:
            old = os.lseek(self._fd, 0, os.SEEK_CUR); os.lseek(self._fd, self._off, os.SEEK_SET); os.write(self._fd, bytes(self._buf)); os.lseek(self._fd, old, os.SEEK_SET)
        return 0
    def resize(self, n): self._chk(); self._buf = self._buf[:n] + bytearray(max(0, n - len(self._buf)))
    def madvise(self, *a): pass
    def close(self):
        if not self._closed:
            try: self.flush()
            finally: self._closed = True
    @property
    def closed(self): return self._closed
    def __enter__(self): return self
    def __exit__(self, *a): self.close()
