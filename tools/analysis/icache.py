"""icache.py: instruction cache misses (16 KB, 2 ways, 64-byte lines) of the traced pictures for the present place of the hot code and for others.
Needs build/trace.raw, trace.json (tools/run/trace.sh) and build/stage1/hot.json; our own C code and the kernel are not in the trace."""
import struct, json, bisect, collections, sys
b = open('build/trace.raw', 'rb').read(); T = struct.unpack('<%dH' % (len(b) // 2), b); ids = json.load(open('build/trace.json')); J = json.load(open('build/stage1/hot.json'))
P = 1 + T.count(0xffff); place = {}; size = {}; fn = {}; end = {f[0] for f in J['functions']}
for f, bl in J['blocks'].items():
    for a, s, z in bl: place[int(f), a] = s; size[int(f), a] = z
F = sorted(end); key = [(F[bisect.bisect_right(F, a) - 1], a) for a in ids]
def nm(f): return sorted((int(l.split()[0], 16), l.split()[2]) for l in open(f) if len(l.split()) == 3 and l.split()[1] in 'tT')
tn, nn = nm('build/trace.nm'), nm('build/w4boot.nm'); ta = [a for a, _ in tn]; na = {k: (a, b) for (a, k), (b, _) in zip(nn, nn[1:])}
seen = collections.defaultdict(set)            # our own code: function -> places seen, as addresses of the traced build
for t in set(T):
    if t & 0x8000 and t != 0xffff: o = (t & 0x7fff) << 3; i = bisect.bisect_right(ta, o) - 1; seen[i].add(o)
own = {}; lost = 0
for i, os_ in seen.items():
    a, k = tn[i]; e = tn[i + 1][0]
    if k not in na: lost += 1; continue
    x, y = na[k]; g = (y - x) / (e - a); os_ = sorted(os_)
    for o, o2 in zip(os_, os_[1:] + [e]): key_ = ('our ' + k, o); own[o] = key_; place[key_] = 0x8804000 + x + int((o - a) * g) & ~3; size[key_] = min(max(int((o2 - o) * g) & ~3, 4), 160)
S = [own.get((t & 0x7fff) << 3) if t & 0x8000 else key[t] for t in T if t != 0xffff]; S = [k for k in S if k in place]
if '-hot' in sys.argv: S = [k for k in S if not isinstance(k[0], str)]
n = collections.Counter(S)
def sim(where, ways=2, sets=128):
    c = [[-1] * ways for _ in range(sets)]; m = 0; lines = {k: range(where[k] >> 6, (where[k] + max(size[k], 4) - 1 >> 6) + 1) for k in n}; last = -1
    for k in S:
        for l in lines[k]:
            if l == last: continue
            last = l; s = c[l % sets]
            if s[0] == l: continue
            if l in s: s.remove(l); s.insert(0, l)
            else: m += 1; s.pop(); s.insert(0, l)
    return m / P
if __name__ == '__main__':
    used = sum(size[k] for k in n); allb = sum(size.values())
    print('%d pictures, %d pieces entered per picture, %.0f of %.0f KB code used at all, instructions about %.1f million per picture' % (P, len(S) / P, used / 1024, allb / 1024, sum(size[k] * v for k, v in n.items()) / 4e6 / P))
    print('present: %.0f misses per picture; with 256 lines in one set: %.0f' % (sim(place), sim(place, 256, 1)))
    w = {}; at = 0                             # the used pieces close together, functions in the present order
    for f in sorted({k[0] for k in n}, key=lambda f: min(place[k] for k in n if k[0] == f)):
        for k in sorted((k for k in n if k[0] == f), key=place.get): w[k] = at; at += size[k]
    print('used pieces packed: %.0f; one set: %.0f' % (sim(w), sim(w, 256, 1)))
