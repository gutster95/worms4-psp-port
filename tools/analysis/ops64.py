"""Classify R5900 64-bit and special instructions: plain moves/spills versus real 64-bit work."""
import sys, struct, bisect
from collections import Counter
b = open(sys.argv[1], 'rb').read()
B, T = 0x100000, 4872160
W = struct.unpack_from('<%dI' % (T // 4), b, 0x1000)
starts = {B}
for w in W:
    if w >> 26 == 3:
        t = (w & 0x3ffffff) << 2
        if B <= t < B + T: starts.add(t)
for p in struct.unpack_from('<%dI' % ((0x805a00 - 0x5b5000) // 4), b, 0x5b5000 - B + 0x1000):
    if B <= p < B + T and p % 4 == 0 and W[(p - B) // 4] >> 16 == 0x27bd: starts.add(p)
f = sorted(starts)
R = {0x14:'dsllv',0x16:'dsrlv',0x17:'dsrav',0x2c:'dadd',0x2d:'daddu',0x2e:'dsub',0x2f:'dsubu',0x38:'dsll',
     0x3a:'dsrl',0x3b:'dsra',0x3c:'dsll32',0x3e:'dsrl32',0x3f:'dsra32'}
c = Counter(); real = Counter(); ld = Counter(); mmi = Counter(); fpu = Counter()
for i, w in enumerate(W):
    op, rs, rt, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 63
    a = f[bisect.bisect_right(f, B + i * 4) - 1]
    if op == 0 and fn in R:
        n = R[fn]
        if n == 'daddu' and (rs == 0 or rt == 0): c['daddu as move'] += 1
        else: c[n] += 1; real[a] += 1
    elif op in (0x18, 0x19): c['daddi(u)'] += 1; real[a] += 1
    elif op in (0x37, 0x3f): ld[('ld' if op == 0x37 else 'sd') + (' sp' if rs == 29 else ' other')] += 1
    elif op == 0x1c: mmi[(fn, w >> 6 & 31 if fn in (8, 9, 0x28, 0x29) else 0)] += 1
    elif op == 0x11 and rs == 16: fpu[fn] += 1
print('functions', len(f), 'with real 64-bit ALU', len(real))
print(c.most_common()); print(ld); print('MMI (funct, sub)', mmi.most_common(25)); print('FPU.S functs', fpu.most_common())
print('instructions in functions with real 64-bit work', sum(((f[bisect.bisect_right(f, a)] if a != f[-1] else B + T) - a) // 4 for a in real))
