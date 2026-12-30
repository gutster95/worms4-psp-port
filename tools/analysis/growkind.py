"""growkind.py samples.raw: samples in hot.bin per run of slow instructions, by the kinds of the original instructions in it (the run is found through the marks)"""
import struct, sys, json, bisect, collections
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; P = [struct.unpack_from('<I', b, 4 + 12 * i)[0] for i in range(n)]
J = json.load(open('build/stage1/hot.json')); M = sorted(map(tuple, J['marks'])); K = [m[0] for m in M]; end = max(f[2] for f in J['functions'])
h = open('build/stage1/hot.bin', 'rb').read(); H = struct.unpack('<%dI' % (len(h) // 4), h); HOT = 0x0aa50000
c = collections.Counter(K_ for K_ in ()); run = collections.Counter()
for p in P:
    if K[0] <= p < end: run[bisect.bisect_right(K, p) - 1] += 1
o = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<%dI' % (4872160 // 4), o)
N = {0x1f: 'sq', 0x1e: 'lq', 0x37: 'ld', 0x3f: 'sd', 0x36: 'lqc2', 0x3e: 'sqc2', 0x12: 'vu0', 0x1a: 'ldl', 0x1b: 'ldr', 0x2c: 'sdl', 0x2d: 'sdr', 0x1c: 'mmi', 0x27: 'lwu', 0x18: 'daddi', 0x19: 'daddiu'}
S0 = {0x2d: 'move', 0x3c: 'dsll32', 0x3f: 'dsra32', 0x3e: 'dsrl32', 0x2a: 'slt', 0x2b: 'sltu', 0x25: 'or', 0x24: 'and', 0x26: 'xor', 0x2f: 'dsubu', 0x38: 'dsll', 0x3a: 'dsrl', 0x3b: 'dsra', 10: 'movz', 11: 'movn', 0x18: 'mult'}
kind = collections.Counter(); ex = {}
for k, v in run.items():
    a = M[k][1]; q = M[k + 1][0] if k + 1 < len(M) else end; sz = (q - M[k][0]) // 4; e = M[k + 1][1] if k + 1 < len(M) else a + 4; cnt = (e - a) // 4 if a < e < a + 4000 else 1
    ks = []
    for i in range((a - 0x100000) // 4, (a - 0x100000) // 4 + max(cnt, 1)):
        w = W[i]; x = N.get(w >> 26) or (w >> 26 == 0 and S0.get(w & 63) if w >> 26 == 0 and w & 63 >= 0x18 or w >> 26 == 0 else None)
        if x: ks.append(x)
    grown = sz - cnt
    t = '+'.join(sorted(set(ks) - {'move', 'or', 'and', 'slt', 'sltu', 'mult', 'movz', 'movn'})) or 'narrow only'
    kind[t if grown > 2 else 'not grown'] += v; ex.setdefault(t, collections.Counter())[a] += v
for t, v in kind.most_common(26): print('%6.2f%%  %-40s %s' % (100 * v / n, t, ' '.join('%x:%.2f' % (a, 100 * q / n) for a, q in ex.get(t, collections.Counter()).most_common(5))))
