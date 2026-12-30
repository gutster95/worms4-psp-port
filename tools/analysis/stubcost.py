"""stubcost.py samples.raw: which original instructions cost time in the stubs: samples per kind, whole programme and the largest places"""
import struct, sys, json, bisect, collections
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; P = [struct.unpack_from('<I', b, 4 + 12 * i)[0] for i in range(n)]
st = open('build/stage1/stubs.bin', 'rb').read(); img = open('build/stage1/image.bin', 'rb').read(); I = struct.unpack_from('<%dI' % (4872160 // 4), img)
o = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<%dI' % (4872160 // 4), o)
own = sorted((((w & 0x3ffffff) << 2) - 0x0a800000, i) for i, w in enumerate(I) if w >> 26 == 2 and 0x0a800000 <= ((w & 0x3ffffff) << 2) < 0x0a800000 + len(st)); K = [a for a, _ in own]
F = json.load(open('build/stage1/stage1.json'))['functions']
N = {0x1f: 'sq', 0x1e: 'lq', 0x37: 'ld', 0x3f: 'sd', 0x36: 'lqc2', 0x3e: 'sqc2', 0x12: 'vu0', 0x1a: 'ldl', 0x1b: 'ldr', 0x2c: 'sdl', 0x2d: 'sdr', 0x1c: 'mmi', 3: 'jal', 2: 'j', 1: 'regimm', 4: 'beq', 5: 'bne', 20: 'beql', 21: 'bnel'}
def name(w):
    q = w >> 26; f = w & 63
    if q == 0: return {0x2d: 'daddu(move)', 8: 'jr', 9: 'jalr', 0x25: 'or', 0x24: 'and', 0x3c: 'dsll32', 0x3e: 'dsrl32', 0x3f: 'dsra32', 0x38: 'dsll', 0x3a: 'dsrl', 0x3b: 'dsra', 0x14: 'dsllv', 0x2a: 'slt', 0x2b: 'sltu', 10: 'movz', 11: 'movn', 0x18: 'mult3'}.get(f, 'special%x' % f)
    return N.get(q, 'op%x' % q)
kind = collections.Counter(); place = collections.Counter(); text = {}
for p in P:
    x = p - 0x0a800000
    if not 0 <= x < len(st): continue
    k = bisect.bisect_right(K, x) - 1
    if k < 0: continue
    i = own[k][1]; j = i; seq = []
    while j < i + 6 and (j == i or I[j] in (0, 13)): seq.append(name(W[j])); j += 1
    text[i] = ' '.join(seq); kind[name(W[i])] += 1; place[i] += 1
t = sum(kind.values()); print('stub samples %.1f%% of all; by first instruction:' % (100 * t / n)); print('  '.join('%s %.1f%%' % (a, 100 * v / n) for a, v in kind.most_common(24)))
for i, v in place.most_common(int(sys.argv[2]) if len(sys.argv) > 2 else 40): a = 0x100000 + 4 * i; print('%5.2f%%  %x (in %x)  %s' % (100 * v / n, a, F[bisect.bisect_right(F, a) - 1], text[i]))
