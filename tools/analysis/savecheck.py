"""Callee-saved registers: is every register that a function changes saved and restored in the translation?
Lists functions where original save/restore instructions were translated in different ways (narrow vs. stub)."""
import json, struct, bisect, sys
from collections import Counter, defaultdict
B = 0x100000; N = 1218040
b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<%dI' % N, b, 0); T = struct.unpack_from('<%dI' % N, open('build/stage1/image.bin', 'rb').read(), 0)
F = json.load(open('build/stage1/stage1.json'))['functions']; SAVED = {16,17,18,19,20,21,22,23,28,30,31}
def kind(i):
    w, t = W[i], T[i]
    if t >> 26 in (0x23, 0x2b) and t & 0x3ffffff == w & 0x3ffffff: return 'narrow'
    return 'stub'
c = Counter(); bad = []
for k, f in enumerate(F):
    e = F[k + 1] if k + 1 < len(F) else B + N * 4; sl = defaultdict(set)
    for i in range((f - B) // 4, (e - B) // 4):
        w = W[i]; o = w >> 26
        if o in (0x37, 0x3f, 0x1e, 0x1f) and w >> 21 & 31 == 29 and w >> 16 & 31 in SAVED:
            sl[w >> 16 & 31, w & 0xffff].add(('save' if o in (0x3f, 0x1f) else 'restore', kind(i)))
    for (r, off), s in sl.items():
        a = {q for x, q in s if x == 'save'}; z = {q for x, q in s if x == 'restore'}; key = ('save ' + '+'.join(sorted(a)) or '-', 'restore ' + '+'.join(sorted(z)) or '-'); c[key] += 1
        if a and z and a != z: bad.append((hex(f), r, hex(off), key))
for k, n in c.most_common(): print('%6d %s' % (n, k))
print('mismatches', len(bad), bad[:12])
