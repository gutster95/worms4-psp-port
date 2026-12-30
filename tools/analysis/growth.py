"""growth.py samples.raw [n]: time inside hot.bin split into words that are the original instruction and words added by the translation,
per kind of the original instruction the added words belong to, and per function"""
import struct, sys, json, bisect, collections
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; P = [struct.unpack_from('<I', b, 4 + 12 * i)[0] for i in range(n)]
h = open('build/stage1/hot.bin', 'rb').read(); H = struct.unpack('<%dI' % (len(h) // 4), h); HOT = 0x0aa50000
o = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<%dI' % (4872160 // 4), o); B = 0x100000
F = json.load(open('build/stage1/stage1.json'))['functions']; R = sorted((s, e, f) for f, s, e in json.load(open('build/stage1/hot.json'))['functions']); K = [r[0] for r in R]
def key(w): q = w >> 26; return q << 26 if q in (2, 3) else w & 0xffff0000 if q in (1, 4, 5, 6, 7, 20, 21, 22, 23) or w >> 21 == 0x228 else w
own = {}; tot = collections.Counter(); per = collections.Counter(); all_ = collections.Counter(); words = collections.Counter()
for p in P:
    k = bisect.bisect_right(K, p) - 1
    if k < 0 or p >= R[k][1]: tot['elsewhere'] += 1; continue
    s, e, f = R[k]
    if f not in own:
        j = bisect.bisect_right(F, f); own[f] = {key(w) for w in W[(f - B) // 4:(F[j] - B) // 4]}
        words['old'] += sum(key(w) in own[f] for w in H[(s - HOT) // 4:(e - HOT) // 4]); words['added'] += sum(key(w) not in own[f] for w in H[(s - HOT) // 4:(e - HOT) // 4])
    w = H[(p - HOT) // 4]; x = 'old' if key(w) in own[f] else 'added'; tot[x] += 1; all_[f] += 1
    if x == 'added': per[f] += 1
print({k: '%.1f%%' % (100 * v / n) for k, v in tot.items()}, 'words of the functions seen:', dict(words))
for f, v in per.most_common(int(sys.argv[2]) if len(sys.argv) > 2 else 30): print('%6.2f%% added of %5.2f%%  %x' % (100 * v / n, 100 * all_[f] / n, f))
