#!/usr/bin/env python3
"""Minimal apk-tools v3 (ADB) extractor: apkx.py <pkg.apk> <destdir> [--list]"""
import sys, zlib, struct, os
def u32(b,o): return struct.unpack_from("<I",b,o)[0]
def load(path):
    d=open(path,"rb").read()
    assert d[:3]==b"ADB", "not adb"
    if d[3:4]==b"c":  # compressed: ADBc + algo + level
        algo=d[4]; assert algo==1, "algo %d"%algo
        d=zlib.decompressobj(-15).decompress(d[6:])
    assert d[:4]==b"ADB."
    return d
class A:
    def __init__(s,b,base): s.b=b; s.base=base
    def val(s,v):
        t=v>>28; o=v&0x0fffffff; b=s.b; p=s.base+o
        if t==0: return None
        if t==1: return o
        if t==2: return u32(b,p)
        if t==3: return struct.unpack_from("<Q",b,p)[0]
        if t==8: n=b[p]; return bytes(b[p+1:p+1+n])
        if t==9: n=struct.unpack_from("<H",b,p)[0]; return bytes(b[p+2:p+2+n])
        if t==10: n=u32(b,p); return bytes(b[p+4:p+4+n])
        if t in (0xd,0xe):
            n=u32(b,p); return [None]+[s.val(u32(b,p+4*i)) for i in range(1,n)] if False else [None]+[s.val(u32(b,p+4*i)) for i in range(1,n)]
        return ("?",t)
def parse(d):
    pos=8; blocks=[]
    while pos+4<=len(d):
        ts=u32(d,pos); typ=ts>>30; ln=ts&0x3fffffff
        if typ==3: ln=u32(d,pos+4) if False else ln  # DATX unsupported marker
        if ln<4: break
        blocks.append((typ,pos,ln)); pos+=(ln+7)&~7
    return blocks
def main():
    pkg,dest=sys.argv[1],sys.argv[2]; listonly="--list" in sys.argv
    d=load(pkg); blocks=parse(d)
    adbb=[b for b in blocks if b[0]==0][0]
    _,pos,ln=adbb; base=pos+4; root=u32(d,pos+ln-4)
    a=A(d,base); r=a.val(root)
    paths=r; files=[]  # (dir, [file dicts])
    for pi,p in enumerate(paths[1:],1):
        dname=(p[1] or b"").decode(); fl=[]
        p=p+[None]*(4-len(p))
        for f in (p[3] or [None])[1:]:
            f=f+[None]*(6-len(f)); acl=(f[2] or [None,0o644])
            mode=acl[1] or 0o644; islnk=(mode&0o170000)==0o120000
            fl.append(dict(name=f[1].decode(),size=f[3] or 0,mode=mode,target=(f[5].decode() if islnk and f[5] else None)))
        files.append((dname,fl))
    n=0
    for typ,pos,ln in blocks:
        if typ!=2: continue
        pi,fi=u32(d,pos+4),u32(d,pos+8); data=d[pos+12:pos+ln]
        dname,fl=files[pi-1]; f=fl[fi-1]; full=os.path.join(dname,f["name"])
        if listonly: print(full,len(data),oct(f["mode"] or 0)); continue
        out=os.path.join(dest,full); os.makedirs(os.path.dirname(out),exist_ok=True)
        open(out,"wb").write(data); os.chmod(out,(f["mode"] or 0o644)&0o7777 or 0o644); n+=1
    for dname,fl in files:
        for f in fl:
            if f["target"] is not None and not listonly:
                out=os.path.join(dest,dname,f["name"]); os.makedirs(os.path.dirname(out),exist_ok=True)
                if os.path.lexists(out): os.remove(out)
                os.symlink(f["target"],out); n+=1
            elif f["target"] is not None: print(os.path.join(dname,f["name"]),"->",f["target"])
    print("files extracted:",n, file=sys.stderr)
main()
