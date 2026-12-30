import sys,zipfile,io,os
from collections import Counter
class Sub(io.RawIOBase):
    def __init__(s,f,a,n): s.f,s.a,s.n,s.p=f,a,n,0
    def readable(s): return True
    def seekable(s): return True
    def tell(s): return s.p
    def seek(s,o,w=0): s.p=o+(0,s.p,s.n)[w]; return s.p
    def readinto(s,b):
        s.f.seek(s.a+s.p); d=s.f.read(min(len(b),max(0,s.n-s.p))); b[:len(d)]=d; s.p+=len(d); return len(d)
z=zipfile.ZipFile(io.BufferedReader(Sub(open(sys.argv[1],'rb'),678355*2048,114437033)))
L=z.infolist(); print(len(L),'entries',Counter(i.compress_type for i in L))
c=Counter();n=Counter();m=Counter()
for i in L:
    k=os.path.splitext(i.filename)[1].lower(); c[k]+=i.file_size;n[k]+=1;m[k]+=i.compress_size
for k,v in c.most_common(): print(k,n[k],v,m[k])
print(Counter('/'.join(i.filename.split('/')[:2]) for i in L).most_common(40))
for i in sorted(L,key=lambda i:-i.file_size)[:40]: print(i.filename,i.file_size)
x=[i for i in L if i.filename.lower().endswith('.xom')]
if x: print(z.read(x[0])[:160])
