"""Member tables of structure types: 12-byte records {number, u16 a, u16 offset, type}. Which offsets were moved as addresses?"""
import sys, json, struct; from collections import Counter
sys.path.insert(0, 'tools/recomp'); import relocs
J = json.load(open('build/stage1/stage1.json')); raw = open('build/stage1/original.elf', 'rb').read()[0x1000:]; B = 0x100000; W = list(struct.unpack_from('<1218040I', raw, 0))
g, d, st = relocs.find(raw, W, set(J['functions'])); G = set(g); u = lambda a: struct.unpack_from('<I', raw, a - B)[0]
c = [a for a in sorted(G) if u(a) >> 16 in range(0x10, 0x90) and u(a) & 0xffff < 0x200]
print('moved words with a small low half', len(c)); 
for a in c:
    print('%x: %s' % (a, ' '.join(('*' if a + k in G else '') + '%08x' % u(a + k) for k in range(-12, 24, 4))))
print('remaining words ending in 0000:', ['%x:%x' % (a, u(a)) for a in sorted(G) if not u(a) & 0xffff])
print('class sizes', sorted({hex(u(a)) for a in range(0x7ff800, 0x801000, 4) if u(a + 8) == 0x9874f8})[:12], sum(u(a + 8) == 0x9874f8 for a in range(0x7ff800, 0x801000, 4)), 'moved', sum(a in G for a in range(0x7ff800, 0x801000, 4) if u(a + 8) == 0x9874f8))
