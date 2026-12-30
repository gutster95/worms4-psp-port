"""Patterns behind the out-of-line instructions: which ones can be handled as whole groups?"""
import json, struct, sys
from collections import Counter
j = json.load(open('build/stage1/stage1.json')); t = {a: (w, k) for a, w, k in j['todo']}
b = open(sys.argv[1], 'rb').read()[0x1000:]; W = struct.unpack_from('<1218040I', b, 0); B = 0x100000
calls = Counter((w & 0x3ffffff) << 2 for w in W if w >> 26 == 3)
runs = Counter(); shapes = Counter(); a = B; keys = sorted(t); i = 0
N = {0x1a:'ldl',0x1b:'ldr',0x2c:'sdl',0x2d:'sdr'}
while i < len(keys):
    k = i
    while k + 1 < len(keys) and keys[k+1] == keys[k] + 4: k += 1
    runs[k - i + 1] += 1; kinds = [t[x][1] for x in keys[i:k+1]]
    if kinds[0] == 'ldl/sdl': shapes[' '.join(N[t[x][0] >> 26] if t[x][1] == 'ldl/sdl' else t[x][1] for x in keys[i:k+1])] += 1
    i = k + 1
print('runs by length', runs.most_common(12)); print('groups', sum(runs.values()))
for s, n in shapes.most_common(14): print('%6d %s' % (n, s))
print('mult3 rd==rs/rt', Counter((w >> 11 & 31) in (w >> 21 & 31, w >> 16 & 31) for w, k in t.values() if k == 'mult3'))
hi = sum(1 for w in W if w >> 26 == 0 and w & 63 in (16, 18)); print('mfhi/mflo total', hi)
import bisect
F = j['functions']; fk = Counter()
for x, (w, k) in t.items(): fk[F[bisect.bisect_right(F, x) - 1], k] += 1
for kind in ('vu0', 'mmi', 'alu64', 'cop0'):
    l = [(hex(f), n, calls[f]) for (f, k), n in fk.most_common() if k == kind]; print(kind, len(l), 'functions (addr, count, callers)', l[:12])
print('entry calls', [hex((w & 0x3ffffff) << 2) for w in W[:120] if w >> 26 == 3])
