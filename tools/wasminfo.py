import sys
def leb(b,p):
    r=s=0
    while True:
        x=b[p];p+=1;r|=(x&0x7f)<<s;s+=7
        if not x&0x80:return r,p
def name(b,p):
    n,p=leb(b,p);return b[p:p+n].decode('utf8','replace'),p+n
def limits(b,p):
    f=b[p];p+=1;mn,p=leb(b,p);mx=None
    if f&1:mx,p=leb(b,p)
    return dict(min=mn,max=mx,shared=bool(f&2),is64=bool(f&4)),p
d=open(sys.argv[1],'rb').read();assert d[:4]==b'\0asm';p=8
while p<len(d):
    sid=d[p];p+=1;ln,p=leb(d,p);e=p+ln;q=p
    if sid==0:
        n,q=name(d,q)
        if n=='target_features':
            c,q=leb(d,q);fs=[]
            for _ in range(c):
                pre=chr(d[q]);q+=1;nm,q=name(d,q);fs.append(pre+nm)
            print('target_features:',' '.join(fs))
        elif n=='producers':
            c,q=leb(d,q)
            for _ in range(c):
                fn,q=name(d,q);k,q=leb(d,q)
                v=[]
                for _ in range(k):
                    a,q=name(d,q);b2,q=name(d,q);v.append(a+' '+b2)
                print('producers',fn,v)
    elif sid==2:
        c,q=leb(d,q);print('imports:',c)
        for _ in range(c):
            m,q=name(d,q);n,q=name(d,q);k=d[q];q+=1
            if k==0:_,q=leb(d,q);kind='func'
            elif k==1:q+=1;l,q=limits(d,q);kind=f'table {l}'
            elif k==2:l,q=limits(d,q);kind=f'memory {l}'
            elif k==3:q+=2;kind='global'
            else:kind='tag';_,q=leb(d,q);_,q=leb(d,q)
            if kind!='func' or '-v' in sys.argv:print('  ',m,n,kind)
    elif sid==4:
        c,q=leb(d,q)
        for _ in range(c):
            q+=1;l,q=limits(d,q);print('table def:',l)
    elif sid==5:
        c,q=leb(d,q)
        for _ in range(c):
            l,q=limits(d,q);print('memory def:',l)
    elif sid==7:
        c,q=leb(d,q);ex=[]
        for _ in range(c):
            n,q=name(d,q);k=d[q];q+=1;_,q=leb(d,q);ex.append(n)
        print('exports:',ex[:12],'...' if len(ex)>12 else '')
    p=e
