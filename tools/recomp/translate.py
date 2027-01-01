"""Stage 1: R5900 -> Allegrex in place. Every instruction keeps its slot, so the image keeps its layout and is
moved by one constant DELTA. What does not fit in one slot is listed for out-of-line code (stage 2)."""
import sys, struct, bisect, json
from collections import Counter, defaultdict
import os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import relocs, luiflow, functions, patches
src, out = sys.argv[1], sys.argv[2]
b = patches.read(src)
B, T, END, FILE = 0x100000, 4872160, 0x9935a4, 0x7059dc
DELTA = 0x08900000 - B          # multiple of 64 KB: only the lui half of an address changes
img = bytearray(b[0x1000:0x1000 + FILE]); N = T // 4
W = list(struct.unpack_from('<%dI' % N, img, 0))
starts = {B}
for w in W:
    if w >> 26 == 3 and B <= (w & 0x3ffffff) << 2 < B + T: starts.add((w & 0x3ffffff) << 2)
D0 = 0x5b5000
data = struct.unpack_from('<%dI' % ((B + FILE - D0) // 4), img, D0 - B)
for p in data:
    if B <= p < B + T and p % 4 == 0 and W[(p - B) // 4] >> 16 == 0x27bd: starts.add(p)
good, doubt, dp = relocs.find(img, W, starts); known = len(starts)
starts, extra = functions.complete(W, img, starts, [struct.unpack_from('<I', img, at - B)[0] for at in good])
F = sorted(starts); fn = lambda a: F[bisect.bisect_right(F, a) - 1]
D64 = {0x14,0x16,0x17,0x2c,0x2e,0x2f,0x38,0x3a,0x3b,0x3c,0x3e,0x3f}
isb = lambda w: w>>26 in (1,2,3,4,5,6,7,0x14,0x15,0x16,0x17) and not (w>>26==1 and (w>>16&31) in (24,25)) \
    or (w>>26==0 and w&63 in (8,9)) or (w>>26 in (0x11,0x12) and (w>>21&31)==8)
real = set()
for i, w in enumerate(W):
    o, f = w >> 26, w & 63
    if o == 0 and (f in D64 or f == 0x2d and w>>21&31 and w>>16&31) or o in (0x18, 0x19): real.add(fn(B + i*4))
OK = {0,2,3,4,6,7,8,9,10,11,13,15,16,17,18,19,26,27,32,33,34,35,36,37,38,39,42,43}
st = Counter(); slow = Counter(); slot = Counter(); slowf = defaultdict(int); todo = []
def tr(w, a):
    o, rs, rt, rd, f = w>>26, w>>21&31, w>>16&31, w>>11&31, w&63
    if o == 0:
        if f == 0x2d and (rs == 0 or rt == 0): return (w & ~63) | 0x21          # move
        if f in (24, 25): return w if rd == 0 else 'mult3'
        if f == 15: return 15
        if f == 12: return 'syscall'
        return w if f in OK else ('alu64' if f in D64 or f == 0x2d else 'special%02x' % f)
    if o == 1: return w if rt in (0,1,2,3,16,17,18,19) else 'mtsa'
    if o in (2, 3): return (w & 0xfc000000) | ((((w & 0x3ffffff) << 2) + DELTA) >> 2 & 0x3ffffff)
    if o == 0x10: return 'cop0'
    if o == 0x11:
        if rs in (0, 2, 4, 6, 8, 20): return w
        if rs == 16:
            if f == 4: return (w & ~0x1ff800) | rt << 11                         # sqrt.s reads ft
            if f == 36: return (w & ~63) | 13                                    # cvt.w truncates
            return w if f in (0,1,2,3,5,6,7,48,50,52,54) else 'fpu%d' % f
        return 'fpu?'
    if o in (0x12, 0x36, 0x3e): return 'vu0'
    if o == 0x1c and f in (0, 1): return 'madd3' if rd else w & 0x3ff0000 | 0x1c | f      # madd(u) rd, rs, rt: the same on the PSP, but without rd
    if o == 0x1c: return 'mmi'
    if o in (0x1e, 0x1f, 0x37, 0x3f):
        n = 0x23 if o in (0x1e, 0x37) else 0x2b
        if rs == 29 and fn(a) not in real: return n << 26 | w & 0x3ffffff        # register save/restore
        return 'quad' if o < 0x20 else 'dword'
    if o == 0x27: return 0x23 << 26 | w & 0x3ffffff if fn(a) not in real else 'dword'   # lwu
    if o in (0x33, 0x2f): return 0                                               # pref/cache
    if o in (0x18, 0x19, 0x1a, 0x1b, 0x2c, 0x2d): return 'alu64' if o < 0x1a else 'ldl/sdl'
    return w
# lui outside the image that was checked by hand to be an address: end of memory in the heap set-up
# PS2 hardware registers go to plain memory behind the stubs (runtime/boot/boot.h: FAKE_HW)
FAKE_HW = {0x1000: 0x0aa0, 0x1001: 0x0aa1, 0x1100: 0x0aa2, 0x1101: 0x0aa3, 0x1200: 0x0aa4}
# tables of register addresses in .data: IPU library, DMA channels
HW_TABLES = [(0x6fbbec, 0x6fbc18), (0x6fc6b0, 0x6fc6d8)]
def hw_lui(i):
    """lui 0x1000.. that forms a register address (and not a GIF tag or a heap marker such as 0x10000001)"""
    if 'address' in luiflow.classify(W, i): return True
    r = W[i] >> 16 & 31
    for j in range(i + 1, min(i + 60, len(W))):
        v = W[j]
        if v >> 26 == 13 and v >> 21 & 31 == r and (v & 0xffff >= 0x2000 or 'address' in luiflow.classify(W, j)): return True
        if luiflow.info(v)[1] == r: return False
    return False
ADDRESS_LUI = {0x4f6c78}
CONSTANT_LUI = {0x49a228}          # flags 0x120000
luis = Counter(); amb = []; rsum = []
O = W[:]
for i, w in enumerate(W):
    a = B + i*4; r = tr(w, a)
    if w >> 26 == 15 and 0x10 <= w & 0xffff <= 0x99:
        u = luiflow.classify(W, i); round_ = w & 0xffff in (0x10, 0x20, 0x40, 0x80)   # 1, 2, 4, 8 MB: also plausible as plain numbers
        k = 'address' if 'address' in u and not ('sum' in u and round_) else 'constant' if u & {'constant', 'ori', 'compare', 'float', 'difference'} else \
            'round number, left alone' if round_ else 'probably an address' if u else 'unused'
        if 'sum' in u and round_: rsum.append(a)
        luis[k] += 1
        if k in ('address', 'probably an address', 'unused'): r = w + (DELTA >> 16)
        if k not in ('address', 'constant', 'unused'): amb.append(a)
    if a in CONSTANT_LUI: r = w
    if a in ADDRESS_LUI: r = w + (DELTA >> 16); st['verified address lui'] += 1
    if w >> 26 == 15 and w & 0xffff in FAKE_HW and hw_lui(i): r = w & 0xffff0000 | FAKE_HW[w & 0xffff]; st['hardware register lui'] += 1
    if w >> 26 == 15 and w & 0xffff in (0x2000, 0x3000) and luiflow.uncached(W, i): r = w & 0xffff0000; st['uncached lui'] += 1
    if w >> 26 == 15 and w & 0xffff == 0x7000: r = w & 0xffff0000 | 1; st['scratchpad lui'] += 1      # PSP scratchpad: 0x00010000, also 16 KB
    if isinstance(r, str):
        slow[r] += 1; slowf[fn(a)] += 1; todo.append((a, w, r))
        if i and isb(W[i-1]): slot[r] += 1
        O[i] = 0x0000000d
    else: O[i] = r; st['same' if r == w else 'rewritten'] += 1
good, doubt, dp = relocs.find(img, W, starts)
for at in good:
    p, = struct.unpack_from('<I', img, at - B); struct.pack_into('<I', img, at - B, p + DELTA)
for lo, hi in HW_TABLES:
    for at in range(lo, hi, 4):
        p, = struct.unpack_from('<I', img, at - B); struct.pack_into('<I', img, at - B, FAKE_HW[p >> 16] << 16 | p & 0xffff)
for at in (0x5b7fe4, 0x6fbba0, 0x6fbba8):                       # scratchpad addresses in .data
    p, = struct.unpack_from('<I', img, at - B); struct.pack_into('<I', img, at - B, p - 0x70000000 + 0x10000)
struct.pack_into('<%dI' % N, img, 0, *O)
open(out + '/stage1.bin', 'wb').write(img)
json.dump(dict(todo=todo, ambiguous=amb, real64=sorted(real), functions=F, entries=sorted(extra)), open(out + '/stage1.json', 'w'))
print('instructions', N, dict(st), 'out of line', len(todo), '= %.2f%%' % (100*len(todo)/N))
print('by kind', slow.most_common()); print('in delay slots', dict(slot))
print('doubtful data words', len(doubt), [(hex(x), hex(y)) for x, y in doubt[::max(1, len(doubt)//12)]])
print('functions', len(F), 'from calls and pointers', known, 'other entries', len(extra), 'fully in place', len(F) - len(slowf)); print('lui', dict(luis)); print('round numbers added to something', [hex(x) for x in rsum]); print('data words', len(good), dict(dp))
