"""Property descriptors of the game's container classes: props.py offset [name part]; prints groups of neighbours"""
import struct,sys
o=open('build/stage1/original.elf','rb').read()[0x1000:]; B=0x100000
W=struct.unpack('<%dI'%(len(o)//4),o[:len(o)//4*4]); T={0x98b948:'string',0x98b958:'?bool',0x98b978:'float/u32?',0x98b998:'bool/int?',0x98b9f8:'u8'}
def name(a):
    if not B<=a<B+len(o): return None
    e=o.find(b'\0',a-B); s=o[a-B:e]
    return s.decode('latin1') if 1<len(s)<48 and all(32<=c<127 for c in s) else None
L=[]
for i in range((0x7b0000-B)//4,(0x7e0000-B)//4):
    if W[i+1]>>24 in(8,) and 0x98b000<=W[i+2]<0x98c000 and name(W[i]): L.append((B+i*4,name(W[i]),W[i+1]&0xffff,W[i+1]>>16&255,W[i+2]))
if __name__=='__main__':
    off=int(sys.argv[1]); part=sys.argv[2] if len(sys.argv)>2 else ''
    for a,n,f,k,t in L:
        if (off<0 or f==off) and part.lower() in n.lower(): print(hex(a),n,'offset',f,'nr',k,'type',hex(t))
