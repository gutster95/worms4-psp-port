import sys, struct, json, time, os
sys.path.insert(0, 'tools/recomp'); from width import *
t0 = time.time(); j = json.load(open('build/stage1/stage1.json')); img = open(sys.argv[1], 'rb').read()[0x1000:]
W = struct.unpack_from('<%dI' % (TEXT // 4), img, 0)
ptrs = {p for p in struct.unpack_from('<%dI' % ((len(img) - 0x4b5000) // 4), img, 0x4b5000) if B <= p < B + TEXT and p & 3 == 0}
x = Width(W, j['functions'], ptrs).run()
print('seeds', x.seeded, 'function runs', x.runs, 'analysed', len(x.res), 'time %.1f s' % (time.time() - t0))
c = Counter(); mc = Counter()
for f, at in x.res.items():
    for i, st in at.items():
        w = W[i]; r, d, k = info(w); o = w >> 26
        if isinstance(k, tuple) and k[0] == 'copy' and st[k[1]] > 1: c['wide move'] += 1
        for q in r:
            if isinstance(q, int) and st[q] == M: mc['mixed read'] += 1
        if r and r[0] in ('logic', 'cmp') and any(st[q] > 1 for q in r[1:]): c['wide ' + r[0]] += 1
        if o in (0x37, 0x3f, 0x1e, 0x1f) and w >> 21 & 31 == 29 and st[w >> 16 & 31] > 1: c['wide stack access'] += 1
print('return wide', len(x.ret), 'take wide', sum(1 for v in x.arg.values() if v)); print(dict(c), dict(mc))
n = Counter((w & 0x3ffffff) << 2 for w in W if w >> 26 == 3)
print('wide-returning, most called', [(hex(f), n[f]) for f in sorted(x.ret, key=lambda f: -n[f])[:14]])
print('wide-taking, most called', [(hex(f), n[f], sorted(v)) for f, v in sorted(x.arg.items(), key=lambda q: -n[q[0]]) if v][:14])
print('indirectly callable among them', len((x.ret | {f for f, v in x.arg.items() if v}) & ptrs))
