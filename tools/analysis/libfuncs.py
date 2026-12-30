"""Functions in an address range with size, callers and the constants/strings they use (finds PS2 library calls)."""
import json, struct, sys, bisect
from collections import defaultdict
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; T = 4872160; W = struct.unpack_from('<%dI' % (T // 4), b, 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; lo, hi = int(sys.argv[1], 16), int(sys.argv[2], 16)
callers = defaultdict(set); fn = lambda a: F[bisect.bisect_right(F, a) - 1]
for i, w in enumerate(W):
    if w >> 26 == 3: callers[(w & 0x3ffffff) << 2].add(fn(B + i * 4))
def text(a):
    o = a - B
    if not 0x4b5000 <= o < len(b): return
    s = b[o:o + 60].split(b'\0')[0]
    return s.decode() if len(s) > 3 and all(32 <= c < 127 or c == 10 for c in s) else None
for k in range(bisect.bisect_left(F, lo), bisect.bisect_left(F, hi)):
    f = F[k]; e = F[k + 1]; up = {}; cs = []; calls = []
    for i in range((f - B) // 4, (e - B) // 4):
        w = W[i]; o, rs, rt, im = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xffff; s = (im ^ 0x8000) - 0x8000
        if o == 15: up[rt] = im << 16
        elif o in (9, 13) and rs in up:
            v = up[rs] + (s if o == 9 else im); t = text(v)
            if t: cs.append(repr(t[:50]))
            elif v >= 0x80000000 or 0x10000000 <= v < 0x13000000: cs.append(hex(v))
        elif o == 3: calls.append('%x' % ((w & 0x3ffffff) << 2))
    c = callers[f]; ext = sorted(x for x in c if not lo <= x < hi)
    print('%06x size %4d callers %2d (outside %s) %s calls %s' % (f, e - f, len(c), ','.join('%x' % x for x in ext[:3]), ' '.join(dict.fromkeys(cs)), ' '.join(dict.fromkeys(calls))[:90]))
