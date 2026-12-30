"""Can each out-of-line site be reached with 'j stub' + delay slot? Also: who uses k0/k1 and sp below the frame?"""
import json, struct, sys
from collections import Counter
j = json.load(open('build/stage1/stage1.json')); T = {a: k for a, w, k in j['todo']}; F = set(j['functions'])
b = open(sys.argv[1], 'rb').read()[0x1000:]; B = 0x100000; W = struct.unpack_from('<1218040I', b, 0)
def btype(w):
    o = w >> 26; f = w & 63; rt = w >> 16 & 31
    if o == 0 and f in (8, 9): return 'reg'
    if o in (2, 3): return 'abs'
    if o in (4,5,6,7,20,21,22,23) or o == 1 and rt in (0,1,2,3,16,17,18,19) or o in (17,18) and w >> 21 & 31 == 8: return 'rel'
tg = set(F); bt = [btype(w) for w in W]
for i, w in enumerate(W):
    if bt[i] == 'rel': tg.add(B + 4 * (i + 1) + ((w & 0xffff ^ 0x8000) - 0x8000) * 4)
    elif bt[i] == 'abs': tg.add((w & 0x3ffffff) << 2)
# switch tables: every aligned word in the data that points into the code
for p in struct.unpack_from('<%dI' % ((len(b) - 0x4b5000) // 4), b, 0x4b5000):
    if B <= p < B + 4872160 and p & 3 == 0: tg.add(p)
c = Counter(); bad = []
for a in sorted(T):
    i = (a - B) // 4
    if a - 4 in T and bt[i-1] is None and a not in tg: c['inside a group'] += 1; continue
    if bt[i-1]: k = 'delay slot' + (', target' if a in tg else ''); 
    elif a + 4 in tg: k = 'next is a target' + ('' if a in tg else ', previous usable') + (' (prev is delay slot)' if bt[i-2] else '')
    elif bt[i+1]: k = 'next is a branch'
    else: k = 'simple'
    c[k] += 1
    if 'target' in k and 'usable' not in k: bad.append((hex(a), T[a], k))
print(c.most_common()); print('hard cases', len(bad), bad[:12])
k = Counter()
for i, w in enumerate(W):
    o, f = w >> 26, w & 63
    if o in (2, 3) or o in (16, 17, 18): continue
    r = {w >> 21 & 31, w >> 16 & 31} | ({w >> 11 & 31} if o == 0 else set())
    for x in (26, 27):
        if x in r and not (o == 0 and f in (12, 13, 15)) and o != 1: k['k%d' % (x - 26)] += 1
    if o >= 0x20 and w >> 21 & 31 == 29 and w & 0x8000: k['below sp'] += 1
print(k)
