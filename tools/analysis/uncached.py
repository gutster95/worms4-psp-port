"""How are lui 0x2000/0x3000 values used? or/addu with a register = uncached mirror of an address; stored = DMA tag or data."""
import struct, sys, json, bisect
sys.path.insert(0, 'tools/recomp'); from luiflow import classify
from collections import defaultdict
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; W = struct.unpack_from('<1218040I', b, 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; fn = lambda a: F[bisect.bisect_right(F, a) - 1]; out = defaultdict(list)
for i, w in enumerate(W):
    if w >> 26 != 15 or w & 0xffff not in (0x2000, 0x3000): continue
    r = w >> 16 & 31; k = 'other'
    for j in range(i + 1, i + 40):
        v = W[j]; o, s, t, d, f = v >> 26, v >> 21 & 31, v >> 16 & 31, v >> 11 & 31, v & 63
        if o == 0 and r in (s, t) and f in (0x25, 0x21, 0x2d) and s and t:
            res = d; k = 'or/add'
            for q in range(j + 1, j + 30):
                x = W[q]; xo = x >> 26
                if (xo >= 0x20 or xo in (0x1e, 0x1f)) and x >> 21 & 31 == res: k = 'or/add, then used as address'; break
                if xo in (0x2b, 0x3f) and x >> 16 & 31 == res: k = 'or/add, then stored'; break
            break
        if o == 0 and r in (s, t) and f == 0x24: k = 'and mask'; break
        if o in (0x2b, 0x3f) and t == r: k = 'stored'; break
        if o in (13, 9) and s == r: k = 'ori/addiu'; break
    out[w & 0xffff, k].append('%x(%x)' % (B + i * 4, fn(B + i * 4)))
for k, v in sorted(out.items()): print('%04x %-30s %3d %s' % (*k, len(v), ' '.join(v[:64])))
