"""Words left alone by relocs.py although they could be addresses: target is the start of a text, or neighbours agree"""
import sys, struct, json, bisect
sys.path.insert(0,'tools/recomp'); import relocs
B=0x100000; img=open('build/stage1/original.elf','rb').read()[0x1000:]; N=4872160//4
W=struct.unpack_from('<%dI'%N,img,0); F=set(json.load(open('build/stage1/stage1.json'))['functions'])
good,doubt,st=relocs.find(img,W,F); A=struct.unpack_from('<%dI'%(len(img)//4),img,0); D=dict(doubt)
def text(p):
    if not 0x5b5000<=p<B+len(img)-8 or p%8 or img[p-B-1]: return None
    e=img.find(b'\0',p-B); s=img[p-B:e]
    return s.decode('latin1') if len(s)>=2 and all(32<=c<127 or c in (9,10) for c in s) else None
n=0
for at,p in doubt:
    near=[x for x in (at-8,at-4,at+4,at+8) if x in D and abs(D[x]-p)<0x4000 and D[x]!=p]
    t=text(p)
    if t is None and not near: continue
    n+=1; q=[A[(at-B)//4+k] for k in(-2,-1,1,2) if (at-B)//4+k<len(A)]
    print(hex(at),hex(p),struct.pack('<I',p),'->',repr((t or '')[:40]),'near' if near else '',[hex(x) for x in q])
print(len(doubt),'doubtful,',n,'shown')
