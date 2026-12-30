"""hot.py samples.raw...: functions in the order of their addresses that take the time on the real PSP -> tools/recomp/hot.txt (used by relayout.py)"""
import struct, sys, json, bisect, collections
F = json.load(open('build/stage1/stage1.json'))['functions']; c = collections.Counter()
st = open('build/stage1/stubs.bin', 'rb').read(); img = open('build/stage1/image.bin', 'rb').read(); I = struct.unpack_from('<%dI' % (4872160 // 4), img)
own = sorted((((w & 0x3ffffff) << 2) - 0x0a800000, 0x100000 + 4 * i) for i, w in enumerate(I) if w >> 26 == 2 and 0x0a800000 <= ((w & 0x3ffffff) << 2) < 0x0a800000 + len(st)); K = [a for a, _ in own]
f = lambda a: F[bisect.bisect_right(F, a) - 1]
H = sorted((s, e, a) for a, s, e in json.load(open('build/stage1/hot.json'))['functions']); HA = [h[0] for h in H]
for name in sys.argv[1:]:
    b = open(name, 'rb').read(); n = struct.unpack_from('<I', b)[0]
    for i in range(n):
        p = struct.unpack_from('<I', b, 4 + 12 * i)[0]
        if 0x8900000 <= p < 0x8900000 + 4872160: c[f(p - 0x8800000)] += 1
        elif H and H[0][0] <= p < H[-1][1]: c[H[bisect.bisect_right(HA, p) - 1][2]] += 1
        elif 0x0a800000 <= p < 0x0a800000 + len(st): k = bisect.bisect_right(K, p - 0x0a800000) - 1; c[f(own[k][1])] += k >= 0
size = lambda a: F[bisect.bisect_right(F, a)] - a
L = [a for a, v in c.items() if v >= 2]; t = sum(c.values())
open('tools/recomp/hot.txt', 'w', newline='\n').write(''.join('%x\n' % a for a in sorted(L)))
print(len(c), 'functions seen,', len(L), 'kept: %.1f%% of the game samples, %d KB' % (100 * sum(c[a] for a in L) / t, sum(map(size, L)) // 1024))
