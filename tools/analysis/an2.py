import sys,struct,re,bisect
from collections import Counter
b=open(sys.argv[1],'rb').read()
B=0x100000; T=4872160; off=lambda a:a-B+0x1000
W=struct.unpack_from('<%dI'%(T//4),b,off(B))
# function starts: direct call targets plus addresses after "jr ra; delay slot"
st={B}
for i,w in enumerate(W):
    if w>>26==3:
        t=(w&0x3ffffff)<<2
        if B<=t<B+T: st.add(t)
calls=len(st)
data=struct.unpack_from('<%dI'%((0x805a00-0x5b5000)//4),b,off(0x5b5000))
ptr={d for d in data if B<=d<B+T and d%4==0}
f=sorted(st|{p for p in ptr if W[(p-B)//4]>>16==0x27bd})
print('call targets',calls,'code pointers in data',len(ptr),'function estimate',len(f))
fn=lambda a:f[bisect.bisect_right(f,a)-1]
sp=Counter(); quad=Counter(); mm=Counter(); fl=0
for i,w in enumerate(W):
    op=w>>26; a=B+i*4
    if op in(0x12,0x36,0x3e): sp[fn(a)]+=1
    if op==0x1c: mm[fn(a)]+=1
    if op in(0x1e,0x1f):
        quad['sp-relative' if (w>>21)&31==29 else 'other']+=1
print('functions with VU0',len(sp),'with MMI',len(mm),'LQ/SQ',dict(quad))
print('top VU0',[(hex(a),n) for a,n in sp.most_common(8)])
print('syscalls',sum(1 for w in W if w>>26==0 and w&63==12))
hw=Counter(w&0xffff for w in W if w>>26==0xf and 0x1000<=(w&0xffff)<=0x1200 or w>>26==0xf and w&0xffff==0x7000)
print('LUI to hardware/scratchpad',{hex(k):v for k,v in hw.items()})
ti=b[off(0x714100):off(0x805900)]
names={m.group(1).decode() for m in re.finditer(rb'\0(\d{1,2}X?[A-Za-z_]\w{3,60})(?=\0)',ti)}
names={n for n in names if int(re.match(r'\d+',n).group())==len(re.sub(r'^\d+','',n))}
print('RTTI class names',len(names)); s=sorted(re.sub(r'^\d+','',n) for n in names)
print([x for x in s if re.search(r'Render|Graph|Ps2|PS2|Land|Voxel|Physics|Heap|Alloc|Sound|Audio|Input|Pad|Scene',x)][:120])
