"""Finds VU1 microcode (MPG uploads) in the program and disassembles it: vu.py [start end] (in instructions)"""
import struct,sys
o=open('build/stage1/original.elf','rb').read()[0x1000:]; B=0x100000
mem={}
W=struct.unpack('<%dI'%(len(o)//4),o[:len(o)//4*4]); ups=[]
for i,w in enumerate(W):
    if w>>24&0x7f==0x4a:
        n=(w>>16&255) or 256; a=w&0xffff
        if a<2048 and a+n<=2048 and i+1+2*n<=len(W): ups.append((i,a,n))
if len(sys.argv)<3:
    last=None
    for i,a,n in ups: print(hex(B+i*4),a,n,hex(W[i-1]))
    sys.exit()
base=int(sys.argv[3],16) if len(sys.argv)>3 else None
for i,a,n in ups:
    if base is None or base<=B+i*4<base+0x5000:
        for k in range(n): mem[a+k]=(W[i+1+2*k],W[i+2+2*k])
X='xyzw'
def ds(w): d=w>>21&15; return ''.join(c for k,c in enumerate(X) if d>>(3-k)&1)
def up(w):
    if w&0x7ff==0x2ff: return 'nop'
    f=w&63; ft,fs,fd=w>>16&31,w>>11&31,w>>6&31; bc=X[w&3]; d=ds(w)
    n=['add','sub','madd','msub','max','mini','mul']
    if f<28: return '%s%s.%s vf%d,vf%d,vf%d%s'%(n[f>>2],bc,d,fd,fs,ft,bc)
    t={28:'mulq',29:'maxi',30:'muli',31:'minii',32:'addq',33:'maddq',34:'addi',35:'maddi',36:'subq',37:'msubq',38:'subi',39:'msubi'}
    if f in t: return '%s.%s vf%d,vf%d'%(t[f],d,fd,fs)
    t={40:'add',41:'madd',42:'mul',43:'max',44:'sub',45:'msub',46:'opmsub',47:'mini'}
    if f in t: return '%s.%s vf%d,vf%d,vf%d'%(t[f],d,fd,fs,ft)
    g=(w>>4&0x7c)|w&3; s=['adda','suba','madda','msuba']
    if g<16: return '%s%s.%s ACC,vf%d,vf%d%s'%(s[g>>2],bc,d,fs,ft,bc)
    if g<20: return 'itof%d.%s vf%d,vf%d'%([0,4,12,15][g&3],d,ft,fs)
    if g<24: return 'ftoi%d.%s vf%d,vf%d'%([0,4,12,15][g&3],d,ft,fs)
    if g<28: return 'mula%s.%s ACC,vf%d,vf%d%s'%(bc,d,fs,ft,bc)
    t={28:'mulaq',29:'abs',30:'mulai',31:'clip',32:'addaq',33:'maddaq',34:'addai',35:'maddai',36:'subaq',37:'msubaq',38:'subai',39:'msubai',40:'adda',41:'madda',42:'mula',44:'suba',45:'msuba',46:'opmula',47:'nop'}
    return '%s.%s vf%d,vf%d'%(t.get(g,'?%d'%g),d,fs,ft)
s11=lambda v:(v&0x7ff^0x400)-0x400
def lo(w,a):
    p=w>>25; it,is_,id_=w>>16&31,w>>11&31,w>>6&31; d=ds(w); im=s11(w)
    if w==0x8000033c: return 'nop'
    if p==0: return 'lq.%s vf%d,%d(vi%d)'%(d,it,im,is_)
    if p==1: return 'sq.%s vf%d,%d(vi%d)'%(d,is_,im,it)
    if p==4: return 'ilw.%s vi%d,%d(vi%d)'%(d,it,im,is_)
    if p==5: return 'isw.%s vi%d,%d(vi%d)'%(d,it,im,is_)
    if p in(8,9): return '%s vi%d,vi%d,%d'%(['iaddiu','isubiu'][p-8],it,is_,(w&0x7ff)|(w>>10&0x7800))
    if p==0x20: return 'b %d'%(a+1+im)
    if p==0x21: return 'bal vi%d,%d'%(it,a+1+im)
    if p==0x24: return 'jr vi%d'%is_
    if p==0x25: return 'jalr vi%d,vi%d'%(it,is_)
    t={0x28:'ibeq',0x29:'ibne',0x2c:'ibltz',0x2d:'ibgtz',0x2e:'iblez',0x2f:'ibgez'}
    if p in t: return '%s vi%d,vi%d,%d'%(t[p],it,is_,a+1+im)
    t={0x10:'fceq',0x11:'fcset',0x12:'fcand',0x13:'fcor',0x14:'fseq',0x15:'fsset',0x16:'fsand',0x17:'fsor',0x18:'fmeq',0x1a:'fmand',0x1b:'fmor',0x1c:'fcget'}
    if p in t: return '%s vi%d vi%d 0x%x'%(t[p],it,is_,w&0xffffff)
    if p==0x40:
        f=w&63
        if f in(48,49,52,53): return '%s vi%d,vi%d,vi%d'%({48:'iadd',49:'isub',52:'iand',53:'ior'}[f],id_,is_,it)
        if f==50: return 'iaddi vi%d,vi%d,%d'%(it,is_,(id_^16)-16)
        g=(w>>4&0x7c)|w&3
        t={48:'move',49:'mr32',52:'lqi',53:'sqi',54:'lqd',55:'sqd',56:'div',57:'sqrt',58:'rsqrt',59:'waitq',60:'mtir',61:'mfir',62:'ilwr',63:'iswr',64:'rnext',100:'mfp',104:'xtop',105:'xitop',108:'xgkick',112:'esadd',123:'waitp',114:'eleng',116:'ercpr'}
        return '%s.%s t%d,s%d (f%d%d)'%(t.get(g,'?%d'%g),d,it,is_,w>>21&3,w>>23&3)
    return '?%x'%w
for a in range(int(sys.argv[1]),int(sys.argv[2])):
    if a in mem:
        l,u=mem[a]; i=u>>31; print(a,'E' if u>>30&1 else ' ','%-34s'%up(u&0x7ffffff), 'loi %g'%struct.unpack('<f',struct.pack('<I',l))[0] if i else lo(l,a))
