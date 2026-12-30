"""Which functions want 64-bit arguments, and which of them can be called through a pointer?"""
import sys, json, struct, os; from collections import Counter
sys.path.insert(0, 'tools/recomp'); from width import *; import relocs
J = json.load(open('build/stage1/stage1.json')); F = J['functions']; raw = open('build/stage1/original.elf', 'rb').read()[0x1000:]; W = list(struct.unpack_from('<1218040I', raw, 0))
g, d, st = relocs.find(raw, W, set(F)); ptr = {struct.unpack_from('<I', raw, a - B)[0] for a in g} | set(J['entries'])
x = Width(W, F, ptr).run(); taken = ptr - set(J['entries'])
wide = {f: a for f, a in x.arg.items() if a}
print('functions', len(F), 'with wide arguments', len(wide), 'also called through pointers', sum(f in taken for f in wide), 'returning wide', len(x.ret), sum(f in taken for f in x.ret))
print('4f81b0:', x.arg.get(0x4f81b0), 'pointer', 0x4f81b0 in taken)
def spill(f):
    n = 0
    for i in range((f - B) // 4, (f - B) // 4 + 40):
        w = W[i]
        if w >> 26 == 0x3f and w >> 21 & 31 == 29 and w >> 16 & 31 in ARGS: n += 1
    return n
v = [f for f in wide if f in taken]; print('of these with argument spill (varargs)', sum(spill(f) > 2 for f in v)); print([(hex(f), sorted(wide[f]), spill(f)) for f in v])
ops = Counter()
for i, w in enumerate(W):
    if w >> 26 == 0 and w & 63 == 9: ops['jalr'] += 1
print(ops)
