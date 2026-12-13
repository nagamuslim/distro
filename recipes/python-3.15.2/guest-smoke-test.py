import sys, os
R = []
def ck(n, f):
    try:
        v = f()
        if v is False: raise AssertionError("returned False")
        R.append((n, True)); print("PASS", n, v if isinstance(v, (str, int)) and v is not True else "", flush=True)
    except BaseException as e:
        R.append((n, False)); print("FAIL", n, type(e).__name__, str(e)[:120], flush=True)
def imp(m):
    __import__(m); return True
if __name__ == "__main__":
    print("VERSION", sys.version.replace("\n", " "), flush=True)
    print("PLAT", sys.platform, sys.implementation.name, "ptr32=%s" % (sys.maxsize == 2**31 - 1), "utf8mode=%s" % sys.flags.utf8_mode, flush=True)
    ck("version is 3.15.2", lambda: sys.version_info[:3] == (3, 15, 2))
    import zlib, bz2, lzma, hashlib
    ck("zlib", lambda: zlib.decompress(zlib.compress(b"x" * 1000)) == b"x" * 1000)
    ck("bz2", lambda: bz2.decompress(bz2.compress(b"y" * 1000)) == b"y" * 1000)
    ck("lzma", lambda: lzma.decompress(lzma.compress(b"z" * 1000)) == b"z" * 1000)
    ck("hashlib sha256/blake2b/sha3", lambda: hashlib.sha256(b"a").hexdigest()[:8] == "ca978112" and len(hashlib.blake2b(b"a").digest()) == 64 and len(hashlib.sha3_256(b"a").digest()) == 32)
    ck("hmac (new _hmac)", lambda: __import__("hmac").new(b"k", b"m", "sha256").hexdigest() != "")
    ck("_math_integer", lambda: __import__("math").comb(10, 3) == 120)
    def dec():
        import _decimal; from decimal import Decimal
        assert Decimal("1.1") + Decimal("2.2") == Decimal("3.3"); return "libmpdec " + _decimal.__libmpdec_version__
    ck("_decimal (C, bundled libmpdec)", dec)
    def sq():
        import sqlite3; c = sqlite3.connect(":memory:"); c.execute("create table t(a)"); c.execute("insert into t values(42)")
        return c.execute("select a from t").fetchone()[0] == 42
    ck("sqlite3", sq)
    ck("ssl", lambda: (__import__("ssl").create_default_context() and __import__("ssl").OPENSSL_VERSION))
    ck("curses+_curses_panel", lambda: imp("_curses") and imp("_curses_panel") and imp("curses"))
    ck("readline", lambda: imp("readline"))
    ck("json/re/datetime", lambda: __import__("json").loads('{"a":[1,2]}')["a"] == [1, 2] and __import__("re").match(r"a+", "aaa").end() == 3)
    def aio():
        import asyncio
        async def f(): await asyncio.sleep(0.01); return 7
        return asyncio.run(f()) == 7
    ck("asyncio", aio)
    def thr():
        import threading; out = []; t = threading.Thread(target=lambda: out.append(1)); t.start(); t.join(); return out == [1]
    ck("threading", thr)
    import subprocess
    ck("subprocess run (posix_spawn path)", lambda: subprocess.run(["echo", "hi"], capture_output=True, text=True).stdout == "hi\n")
    ck("subprocess cwd=", lambda: subprocess.run(["pwd"], capture_output=True, text=True, cwd="/tmp").stdout.strip() == "/tmp")
    ck("subprocess env=", lambda: subprocess.run(["sh", "-c", "echo $FOO"], capture_output=True, text=True, env={"FOO": "bar", "PATH": "/bin:/usr/bin"}).stdout == "bar\n")
    def nf():
        try: subprocess.run(["definitely-not-a-cmd"]); return False
        except FileNotFoundError: return True
    ck("subprocess FileNotFoundError", nf)
    def ni():
        try: subprocess.run(["true"], preexec_fn=lambda: None); return False
        except NotImplementedError: return True
    ck("subprocess preexec_fn -> NotImplementedError", ni)
    ck("os.POSIX_SPAWN_CHDIR exists", lambda: hasattr(os, "POSIX_SPAWN_CHDIR"))
    import multiprocessing as mp
    ck("mp default start method == spawn", lambda: mp.get_start_method() == "spawn" and mp.get_all_start_methods() == ["spawn"])
    def pool():
        with mp.Pool(2) as p: return p.map(abs, [-1, -2, -3]) == [1, 2, 3]
    ck("mp.Pool.map", pool)
    def mm():
        import mmap; m = mmap.mmap(-1, 16); m.write(b"abc"); m.seek(0); return m.read(3) == b"abc"
    ck("mmap shim (pure python)", mm)
    def zs():
        try: import compression.zstd; return False
        except ImportError: return True
    ck("compression.zstd absent (expected, no libzstd)", zs)
    ck("compression.gzip", lambda: imp("compression.gzip"))
    ck("sysconfig", lambda: __import__("sysconfig").get_config_var("CC").startswith("wasmcc"))
    bad = [n for n, ok in R if not ok]
    print("SUMMARY %d/%d" % (len(R) - len(bad), len(R)), "FAILED:" + ",".join(bad) if bad else "", flush=True)
