"""tree.py [tree.raw] [picture]: structure of one logged picture: per visitor object the roots, visits, time, draws and node functions; hot.bin addresses turned back."""
import struct, sys, collections
f = sys.argv[1]; want = int(sys.argv[2]) if len(sys.argv) > 2 else 1; b = open(f, 'rb').read(); at = 0; D = 0x8800000
h = open('build/stage1/hot.bin', 'rb').read(); n, = struct.unpack_from('<I', h); hot = [struct.unpack_from('<3I', h, 4 + 12 * i) for i in range(n)]
def orig(a):
    for o, s, e in hot:
        if s <= a + D < e: return o - D + a + D - s
    return a
for p in range(want + 1):
    n, = struct.unpack_from('<I', b, at); V = [struct.unpack_from('<8I', b, at + 4 + 32 * i) for i in range(n)]; at += 4 + 32 * n
    m, = struct.unpack_from('<I', b, at); W = [struct.unpack_from('<8I', b, at + 4 + 96 * i) for i in range(m)]; at += 4 + 96 * m
dr = collections.Counter(w[7] for w in W); by = collections.OrderedDict()
for i, v in enumerate(V):
    e = by.setdefault(v[0], dict(roots=0, visits=0, us=0, draws=0, own=collections.Counter(), cnt=collections.Counter())); e['visits'] += 1; e['draws'] += dr[i + 1]; dt = (v[6] - v[5]) & 0xffffffff
    if not v[3] or V[v[3] - 1][0] != v[0]: e['roots'] += 1; e['us'] += dt
    e['own'][v[2]] += dt; e['cnt'][v[2]] += 1
    if v[3]: V[v[3] - 1][0] == v[0] and e['own'].update({V[v[3] - 1][2]: -dt})
print(len(V), 'visits', m, 'draws,', dr[0], 'of them outside')
for k, e in by.items(): print('visitor %x: %d roots, %d visits, %d us, %d draws' % (k, e['roots'], e['visits'], e['us'], e['draws'])); print('     ' + ', '.join('%06x: %d calls %d us' % (orig(a), e['cnt'][a], u) for a, u in e['own'].most_common(9)))
