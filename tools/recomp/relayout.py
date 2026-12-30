# Stage 3, run at the end of stage2.py with its names: the functions that take the time (hot.txt) are written once more, one after the
# other and with the code of the stubs in place. Half of the time on the real PSP was waiting for memory: 16 KB instruction cache, and
# every stub is a jump into another line. The old code stays valid (jumps into the middle of a function from elsewhere end there).
# hot.bin: word 0 = number of functions, then (old address, new start, new end) each, then code.  hot.json: new address -> old address
import re
HOT, HOT_SIZE = 0x0aa50000, 0x90000            # PSP addresses, behind the PS2's hardware registers
here = os.path.dirname(os.path.abspath(__file__))
hooked = {int(a, 16) for a in re.findall(r'0x([1-5][0-9a-f]{5})\b', open(os.path.join(here, '../../runtime/boot/hooks.c')).read())} | {0x3ce40c}
def frange(f): k = bisect.bisect_right(F, f); return (f - B) // 4, (F[k] - B) // 4 if k < len(F) else N
want = [int(a, 16) for a in open(os.path.join(here, 'hot.txt')).read().split()]; why = Counter(); R3 = []
for f in want:
    a, b = frange(f)
    if any(a <= (h - B) // 4 < b for h in hooked if h >= B): why['hooked'] += 1
    elif b - a < 2: why['short'] += 1
    else: R3.append(f)
def isj(w): return w >> 26 == 2
def oldtarget(w): return ((w & 0x3ffffff) << 2) - DELTA
class Bad(Exception): pass
def relay(f):
    """list of (word, fixup) for function f; fixup: None, ('j', old address), ('b', index), ('hi'/'lo', index) ; labels index -> position; start points"""
    a, b = frange(f); c = []; lab = {}; marks = []; late = []
    lbl = {(p - B) // 4 for p in ptrs if B + a * 4 <= p < B + b * 4}
    for i in range(a, b):
        if br[i] in ('b', 'bal'): lbl.add(i + 1 + sx(W[i]))
        elif br[i] == 'j': lbl.add(((W[i] & 0x3ffffff) * 4 - B) // 4)
    inside = lambda t: a <= t < b
    def emit(ws, own=True):
        for w in ws: c.append((w, ('j', oldtarget(w)) if own and isj(w) and B <= oldtarget(w) < B + N * 4 else None))
    def raw_helper_safe(ws):                   # data words behind a helper call must not be taken for jumps
        k = 0; H = OOL + DELTA
        while k < len(ws):
            if ws[k] == (1 << 21 | 31 << 11 | 9) and k and ws[k - 1] == lw(1, H & 0xffff, 1):
                n = ws[k + 2]; emit(ws[k:k + 2], False); emit(ws[k + 2:k + 3 + 3 * n], False); k += 3 + 3 * n
            else: emit(ws[k:k + 1]); k += 1
    i = a
    while i < b:
        lab[i] = len(c)
        if not br[i]:
            e = i + 1
            while e < b and not br[e] and e not in lbl: e += 1
            marks.append((len(c), i)); raw_helper_safe(ops(list(range(i, e)))); i = e; continue
        if i + 1 >= b or br[i + 1]: raise Bad('branch in a delay slot')
        w = W[i]; k = br[i]; o = w >> 26; d = i + 1; D_ = ops([d]); s = need_sync(i); plain = d not in slow and not s and not widebranch(i); du = uses(W[d]) | writes(W[d])
        if d in lbl: late.append(d)
        if k in ('j', 'jal'):
            t = (w & 0x3ffffff) << 2
            if not plain:
                if 31 in du: raise Bad('delay slot with ra')
                raw_helper_safe(D_); emit(sync(s))
            else: marks.append((len(c), i))
            c.append((w & 0xfc000000, ('j', t))); emit(D_ if plain else [0], False)
        elif k in ('jr', 'jalr'):
            rs = w >> 21 & 31
            if plain: marks.append((len(c), i)); emit([w] + D_, False)
            else:
                if 31 in du and k == 'jalr': raise Bad('delay slot with ra')
                if rs in writes(W[d]): c.append((native_move(1, rs), None)); w = w & ~(31 << 21) | 1 << 21
                raw_helper_safe(D_); emit(sync(s)); emit([w, 0], False)
        else:
            t = i + 1 + sx(w); likely = o in (20, 21, 22, 23) or o == 1 and w >> 17 & 1 or o in (17, 18) and w >> 17 & 1
            src = {w >> 21 & 31, w >> 16 & 31 if o in (4, 5, 20, 21) else 0} - {0} if o not in (17, 18) else set()
            if inside(t) and not widebranch(i) and (d not in slow or not likely and not src & writes(W[d]) and k == 'b'):
                if d not in slow: marks.append((len(c), i)); c.append((w & 0xffff0000, ('b', t))); emit(D_, False)
                else: raw_helper_safe(D_); c.append((w & 0xffff0000, ('b', t))); emit([0], False)
            else:
                if k == 'bal': raise Bad('bal')
                z = bstub(i)
                if z is None: raise Bad('branch')
                raw_helper_safe(z)
        i += 2
    if not (br[b - 2] in ('j', 'jr') or br[b - 2] == 'b' and W[b - 2] >> 16 == 0x1000): emit([J(B + b * 4), 0])
    for d in late: lab[d] = len(c); marks.append((len(c), d)); raw_helper_safe(ops([d])); emit([J(B + d * 4 + 4), 0])
    return c, lab, marks
done3 = {}; pos = 1 + 3 * len(want)
for f in R3:
    try: c, lab, marks = relay(f)
    except Bad as e: why[str(e)] += 1; continue
    pos = (pos + 3) & ~3; 
    if (pos + len(c)) * 4 > HOT_SIZE: why['no room'] += 1; continue
    done3[f] = (pos, c, lab, marks); pos += len(c)
hot = [0] * pos; hotmap = {}; bad3 = 0; moved = {}
for f, (p, c, lab, marks) in done3.items():
    for i, q in lab.items(): moved[B + i * 4] = HOT + (p + q) * 4      # places inside, for jumps of the function itself and switch tables
for k, (f, (p, c, lab, marks)) in enumerate(done3.items()):
    a, b = frange(f); hot[1 + 3 * k:4 + 3 * k] = [f + DELTA, HOT + p * 4, HOT + (p + len(c)) * 4]
    for q, (w, fx) in enumerate(c):
        if fx:
            t = fx[1]
            if fx[0] == 'j':
                own = a <= (t - B) // 4 < b
                to = moved[t] if t in moved and (own or t in done3) else t + DELTA; w = (w & 0xfc000000) | to >> 2 & 0x3ffffff
            else:
                off = lab[t] - (q + 1); assert -32768 <= off < 32768; w |= off & 0xffff
        hot[p + q] = w
    for q, i in marks: hotmap[HOT + (p + q) * 4] = B + i * 4
hot[0] = len(done3)
grow = Counter(); names = {None: 'plain'}
for f, (p, c, lab, marks) in done3.items():    # where the code grows: by the instruction a run starts with, in words
    ms = sorted(marks) + [(len(c), None)]
    a, b = frange(f); i = a
    while i < b:
        sz = 1
        if i in slow: sz = len(ops([i])); grow[slow[i] + ' op%x' % (W[i] >> 26)] += sz - 1
        if br[i] and (widebranch(i) or need_sync(i)): grow['branch wide' if widebranch(i) else 'sync at call or return'] += 12 if widebranch(i) else len(sync(need_sync(i)))
        i += 1
print('growth in words:', grow.most_common(16))
for f in done3:                                # the old entries lead to the new code
    a = (f - B) // 4
    if not target(a + 1): final[a] = 2 << 26 | moved[f] >> 2 & 0x3ffffff; final[a + 1] = 0
    else: why['old entry kept'] += 1
struct.pack_into('<%dI' % N, img, 0, *final); nd = 0
for at in g['good']:                           # class tables, function pointers, switch tables
    if at >= B + N * 4:
        v = struct.unpack_from('<I', raw, at - B)[0]
        if v in moved and struct.unpack_from('<I', img, at - B)[0] == v + DELTA: struct.pack_into('<I', img, at - B, moved[v]); nd += 1
open(out + '/image.bin', 'wb').write(img); open(out + '/hot.bin', 'wb').write(struct.pack('<%dI' % len(hot), *hot))
json.dump({'functions': [[f, HOT + p * 4, HOT + (p + len(c)) * 4] for f, (p, c, _, _) in done3.items()], 'marks': sorted(hotmap.items())}, open(out + '/hot.json', 'w'))
mk = [0] * len(hot)
for a_, o_ in hotmap.items(): mk[(a_ - HOT) // 4] = o_
open(out + '/hotmap.bin', 'wb').write(struct.pack('<%dI' % len(mk), *mk))
print('relayout: %d of %d functions, %.0f KB (originally %.0f KB), %d pointers in the data; left out:' % (len(done3), len(want), pos * 4 / 1024, sum(frange(f)[1] - frange(f)[0] for f in done3) * 4 / 1024, nd), dict(why))
