"""Code and data references to strings containing a text: strref.py text..."""
import struct,json,bisect,re,sys
o=open('build/stage1/original.elf','rb').read()[0x1000:]; B=0x100000; E=(0x58d000-B)//4
F=json.load(open('build/stage1/stage1.json'))['functions']; W=struct.unpack('<%dI'%(len(o)//4),o[:len(o)//4*4])
fn=lambda i:F[bisect.bisect_right(F,B+i*4)-1]
def refs(a):
    r=['data %x'%(B+i*4) for i in range(E,len(W)) if W[i]==a]; hi=(a+0x8000)>>16; lo=a&0xffff
    for i in range(E):
        w=W[i]
        if w>>26 in (9,35,43) and w&0xffff==lo and any(W[i-k]==(0x3c000000|(w>>21&31)<<16|hi) for k in range(1,25)): r.append('code %x in %x'%(B+i*4,fn(i)))
    return r
for t in sys.argv[1:]:
    if re.fullmatch('0x[0-9a-f]+',t): print(t,refs(int(t,16))[:20]); continue
    for m in re.finditer(rb'[ -~]*'+t.encode()+rb'[ -~]*',o): print(hex(B+m.start()),m.group()[:60],refs(B+m.start())[:10])
