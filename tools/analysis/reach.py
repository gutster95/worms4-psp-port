"""How much code does no known function reach? (entries that are missing in the function list)"""
import json, struct, sys; from collections import Counter
sys.path.insert(0, 'tools/recomp'); from width import branch, sx
B = 0x100000; b = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = struct.unpack_from('<1218040I', b, 0); F = json.load(open('build/stage1/stage1.json'))['functions']
seen = bytearray(len(W)); wl = [(f - B) // 4 for f in F]
while wl:
    i = wl.pop()
    while 0 <= i < len(W) and not seen[i]:
        seen[i] = 1; w = W[i]; k = branch(w)
        if not k: i += 1; continue
        if k == 'b':
            wl.append(i + 1 + sx(w)); seen[i + 1] = max(seen[i + 1], 1) if not branch(W[i + 1]) else seen[i + 1]
            if w >> 26 == 4 and w >> 21 & 31 == w >> 16 & 31: break
            i += 2; continue
        seen[i + 1] = 1
        if k == 'j': wl.append(((w & 0x3ffffff) * 4 - B) // 4); break
        if k == 'jr': break
        i += 2
E = json.load(open('build/stage1/stage1.json')); lost = [i for i in range(len(W)) if not seen[i] and W[i]]
starts = [i for i in lost if (i == 0 or seen[i - 1] or not W[i - 1])]
print('instructions not reached', len(lost), 'in', len(starts), 'pieces'); wide = sum(1 for i in lost if W[i] >> 26 in (0x1a, 0x1b, 0x2c, 0x2d, 0x37, 0x3f, 0x1e, 0x1f)); print('64/128 bit accesses among them', wide)
print([('%x' % (B + i * 4), '%08x' % W[i]) for i in starts[::max(1, len(starts) // 40)]])
