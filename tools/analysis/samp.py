"""samples.raw of the real PSP -> time per function: samp.py file [n]. Game code by original address, our code by symbol, 'kernel'."""
import struct,sys,json,bisect,collections,subprocess,os
b=open(sys.argv[1],'rb').read(); n=struct.unpack_from('<I',b)[0]; S=[struct.unpack_from('<3I',b,4+12*i) for i in range(n)]; top=int(sys.argv[2]) if len(sys.argv)>2 else 45
if len(sys.argv)>4: t0=S[0][2]; lo,hi=float(sys.argv[3])*1e6,float(sys.argv[4])*1e6; S=[x for x in S if lo<=(x[2]-t0&0xffffffff)<hi]; n=len(S)      # window in seconds
F=json.load(open('build/stage1/stage1.json'))['functions']; D=0x8800000
sy=[]
for l in open('build/w4boot.nm'):
    p=l.split()
    if len(p)>=3 and p[1] in 'tT': sy.append((int(p[0],16)+0x8804000,p[2]))
sy.sort(); A=[a for a,_ in sy]; end=0x8900000
smap={}                      # stub address -> game function: a stub ends with a jump back
st=open('build/stage1/stubs.bin','rb').read(); W=struct.unpack('<%dI'%(len(st)//4),st); img=open('build/stage1/image.bin','rb').read(); I=struct.unpack_from('<%dI'%(4872160//4),img,0)
own=sorted((((w&0x3ffffff)<<2)-0x0a800000 & 0xfffffff, 0x100000+4*i) for i,w in enumerate(I) if w>>26==2 and 0x0a800000<=((w&0x3ffffff)<<2)<0x0a800000+len(st)); OK=[a for a,_ in own]
H=[]
if os.path.exists('build/stage1/hot.json'): H=sorted((s_,e_,f_) for f_,s_,e_ in json.load(open('build/stage1/hot.json'))['functions'])
HA=[h[0] for h in H]
def fn(a): return F[bisect.bisect_right(F,a)-1]
def name(pc):
    if pc>=0x80000000: return 'kernel'
    if 0x8900000<=pc<0x8900000+4872160: return 'game %x'%fn(pc-D)
    if 0x0a800000<=pc<0x0a800000+len(st):
        k=bisect.bisect_right(OK,pc-0x0a800000)-1; return ('stub %x'%fn(own[k][1])) if k>=0 else 'stub'
    if H and H[0][0]<=pc<H[-1][1]: return 'hot %x'%H[bisect.bisect_right(HA,pc)-1][2]
    if 0x8804000<=pc<end: return 'our '+sy[bisect.bisect_right(A,pc)-1][1]
    return 'other %x'%(pc>>16<<16)
c=collections.Counter(name(p) for p,_,_ in S); th=collections.Counter(t for _,t,_ in S); g=collections.Counter(name(p).split()[0] for p,_,_ in S)
print(n,'samples; groups',{k:'%.1f%%'%(100*v/n) for k,v in g.most_common()}); print('threads',[(hex(t),'%.1f%%'%(100*v/n)) for t,v in th.most_common(6)])
acc=0
for k,v in c.most_common(top): acc+=v; print('%6.2f%% (%5.1f%%) %s'%(100*v/n,100*acc/n,k))
