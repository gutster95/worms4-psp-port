import sys,struct,re
from collections import Counter
b=open(sys.argv[1],'rb').read()
h=struct.unpack('<HHIIIIIHHHHHH',b[16:52]); print('entry %x phoff %x shoff %x flags %x phn %d shn %d'%(h[3],h[4],h[5],h[6],h[9],h[11]))
for i in range(h[9]): print('PH',[hex(x) for x in struct.unpack('<8I',b[h[4]+i*32:h[4]+i*32+32])])
sh=[struct.unpack('<10I',b[h[5]+i*40:h[5]+i*40+40]) for i in range(h[11])]
if sh:
    st=sh[h[12]]
    nm=lambda t,o:b[t[4]+o:b.index(b'\0',t[4]+o)].decode('latin1')
    for s in sh:
        n=nm(st,s[0]); print('SH %-20s type %x addr %08x size %8d'%(n,s[1],s[3],s[5]))
        if s[1]==2:
            t=sh[s[6]]; syms=[struct.unpack('<IIIBBH',b[s[4]+k:s[4]+k+16]) for k in range(0,s[5],16)]
            print(' symbols',len(syms),'funcs',sum(1 for y in syms if y[3]&15==2))
            for y in syms[:3000:100]: print('   %08x %6d %s'%(y[1],y[2],nm(t,y[0])))
    x=[s for s in sh if s[2]&4 and s[1]==1]
else: x=[]
c=Counter(); tot=0
for s in x:
    n=nm(st,s[0])
    if n.startswith('.vu'): continue
    for o in range(s[4],s[4]+s[5]-3,4):
        w=struct.unpack_from('<I',b,o)[0]; op=w>>26; tot+=1
        if op==0x1c: c['MMI']+=1
        elif op in(0x1e,0x1f): c['LQ/SQ']+=1
        elif op in(0x36,0x3e): c['LQC2/SQC2']+=1
        elif op==0x12: c['COP2/VU0']+=1
        elif op==0x11: c['FPU']+=1
        elif op in(0x37,0x3f): c['LD/SD']+=1
        elif op==3: c['JAL']+=1
        elif w==0x03e00008: c['JR RA']+=1
        elif op==0 and w&63==9: c['JALR']+=1
        elif op==0 and w&63 in(0x14,0x16,0x17,0x2c,0x2d,0x2f,0x38,0x3a,0x3b,0x3c,0x3e,0x3f): c['64bit-ALU']+=1
print('instr',tot,c.most_common())
ss=[m.group().decode() for m in re.finditer(rb'[\x20-\x7e]{6,}',b)]
print('strings',len(ss)); k=re.compile(r'renderware|criterion|\bRW|PsII|\.cpp|\.c$|lua|xom|havok|version|gcc|MW ',re.I)
seen=set()
for q in ss:
    if k.search(q) and q not in seen and len(seen)<130: seen.add(q); print('  ',q[:140])
