"""Which data words that look like pointers are doubtful?"""
import sys, struct
from collections import Counter
b = open(sys.argv[1], 'rb').read()[0x1000:]; B = 0x100000
secs = [('c_class_sect',0x5a8e80,49472),('.data',0x5b5000,1437952),('.rodata',0x714100,964728),('typeinfo',0x7ff978,24224),('.sdata',0x805900,220)]
for n, a, s in secs:
    c = Counter(); ex = []; v = struct.unpack_from('<%dI' % (s//4), b, a - B)
    for i, p in enumerate(v):
        if not B <= p < 0x9935a4: continue
        if p < 0x5a5800: k = 'code' if p % 4 == 0 else 'code unaligned'
        elif p % 4 == 0: k = 'data'
        else:
            q = p - B; k = 'string' if q < len(b) and b[q-1] == 0 and 32 <= b[q] < 127 else 'data unaligned'
        c[k] += 1
        near = sum(1 for x in v[max(0,i-4):i+5] if B <= x < 0x9935a4) - 1
        if 'unaligned' in k: c[k + (' isolated' if near < 2 else ' clustered')] += 1
        if k == 'data unaligned' or k == 'code unaligned': ex.append((hex(a+i*4), hex(p)))
    print(n, dict(c)); print('   ', ex[::max(1,len(ex)//10)][:10])
