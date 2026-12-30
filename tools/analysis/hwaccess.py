"""Functions that touch PS2 hardware registers (0x10000000..0x1200ffff), with the register blocks they use."""
import json, struct, bisect
from collections import defaultdict
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; W = struct.unpack_from('<1218040I', b, 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; fn = lambda a: F[bisect.bisect_right(F, a) - 1]
def block(v):
    if v >> 16 == 0x1200: return 'GS'
    if v >> 16 == 0x1100: return 'VUmem'
    p = v & 0xffff
    return ('TIMER' if p < 0x2000 else 'IPU' if p < 0x3000 else 'GIF' if p < 0x3800 else 'VIF0' if p < 0x3c00 else 'VIF1' if p < 0x4000 else 'FIFO' if p < 0x8000 else
            {8: 'D0-VIF0', 9: 'D1-VIF1', 10: 'D2-GIF', 11: 'D3/4-IPU', 12: 'D5/6-SIF', 13: 'D8/9-SPR', 14: 'DMAC', 15: 'INTC/SIF'}.get(p >> 12, 'p%x' % (p >> 12)))
use = defaultdict(set); up = {}; calls = defaultdict(set)
for i, w in enumerate(W):
    o, rs, rt, im = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xffff
    if o == 15: up[rt] = (im, i)
    elif o in (9, 13) or o >= 32 or o in (0x1e, 0x1f):
        if rs in up and i - up[rs][1] < 60 and up[rs][0] in (0x1000, 0x1001, 0x1100, 0x1200):
            v = (up[rs][0] << 16) + (im if o == 13 else (im ^ 0x8000) - 0x8000)
            if 0x10000000 <= v < 0x12020000 and not (up[rs][0] == 0x1000 and im < 0x20 and o in (9, 13)): use[fn(B + i * 4)].add(block(v))
    elif o == 3: calls[(w & 0x3ffffff) << 2].add(fn(B + i * 4))
for f in sorted(use):
    c = sorted(calls[f]); print('%x size %5d %-40s callers %d %s' % (f, F[bisect.bisect_right(F, f)] - f, ' '.join(sorted(use[f])), len(c), ' '.join('%x' % x for x in c[:4])))
