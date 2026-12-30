# Stage 3, run at the end of stage2.py with its names: the functions that take the time (hot.txt) are written once more, one after the
# other and with the code of the stubs in place. Half of the time on the real PSP was waiting for memory: 16 KB instruction cache, and
# every stub is a jump into another line. The old code stays valid (jumps into the middle of a function from elsewhere end there).
# hot.bin: word 0 = number of pieces of functions, then (old address, new start, new end) each, then code.  hot.json: new address -> old address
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
# TRACE=1 (PPSSPP only): every piece of code without jumps notes its number when it is entered -> trace.bin, read by main.c; tools/analysis/icache.py
TR = 0x0aae0000; TRBUF = 0x0ab80000; tracing = []; tr_ids = []; blocks_of = {}
def trace(c, i):
    if not os.environ.get('TRACE'): return
    k = len(tr_ids); tr_ids.append(B + i * 4); assert k < 65536; at = TR + len(tracing) * 4; c.append((2 << 26 | at >> 2 & 0x3ffffff, None)); c.append((0, None))
    tracing.extend([sw(1, -8, 29), sw(25, -12, 29), sw(24, -16, 29), R(15, 0, 1, TRBUF >> 16), lw(25, 0, 1), lw(24, 4, 1), A3(0x21, 24, 25, 24), sw(24, 0, 1), R(13, 0, 24, k), R(41, 25, 24, 0),
                    lw(24, -16, 29), lw(25, -12, 29), lw(1, -8, 29), ('back', c, len(c)), 0])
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
    i = a; blocks = []; fresh = True
    while i < b:
        lab[i] = len(c)
        if fresh or i in lbl: blocks.append((i, len(c))); trace(c, i)
        fresh = bool(br[i])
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
    for d in late: lab[d] = len(c); blocks.append((d, len(c))); trace(c, d); marks.append((len(c), d)); raw_helper_safe(ops([d])); emit([J(B + d * 4 + 4), 0])
    blocks_of[f] = blocks; return c, lab, marks
# Where the code goes.  layout.json (tools/run/layout_all.sh: trace of some pictures, search for few cache misses) names the pieces that run at
# all and an order of the functions.  Those pieces lie together, functions in that order; what never ran (error messages, rare cases) lies in
# front of them for the first half of the functions and behind them for the second half, so that every branch reaches it.
LAY = os.path.join(here, 'layout.json'); layout = json.load(open(LAY)) if os.path.exists(LAY) and not os.environ.get('TRACE') and not os.environ.get('NOLAYOUT') else None
ran = {int(a_, 16) for a_ in layout['used'].split()} if layout else None
done3 = {}
for f in R3:
    analyse(f); hot_now = 'low' in globals()
    try: done3[f] = relay(f)
    except Bad as e: why[str(e)] += 1; continue
    finally: hot_now = False
def falls(c, q0, q1):
    """does the piece go on into the one behind it?"""
    if q1 - q0 < 2: return True
    w = c[q1 - 2][0]; o = w >> 26; return not (o == 2 or o == 0 and w & 0x1fffff == 8 or w >> 16 == 0x1000)
def cut(f):
    """the pieces of f -> two lists of (word, fixup), new place of every old position: (part, position)"""
    c, lab, marks = done3[f]; bl = sorted(blocks_of[f], key=lambda z: z[1]); q = [z[1] for z in bl] + [len(c)]; parts = ([], []); to = {}; pieces = []
    side = [0 if ran is None or B + i * 4 in ran else 1 for i, _ in bl]
    for k, (i, q0) in enumerate(bl):
        P_ = parts[side[k]]; start = len(P_)
        for n in range(q0, q[k + 1]): to[n] = (side[k], len(P_)); P_.append(c[n])
        later = next((m for m in range(k + 1, len(bl)) if side[m] == side[k]), None)
        if falls(c, q0, q[k + 1]) and k + 1 < len(bl) and later != k + 1: P_.append((2 << 26, ('q', q[k + 1]))); P_.append((0, None)); why['pieces joined by a jump'] += 1
        pieces.append((i, side[k], start, len(P_)))
    return parts, to, pieces
cuts = {f: cut(f) for f in done3}
rank = {int(a_, 16): k for k, a_ in enumerate(layout['order'].split())} if layout else {}
seq3 = sorted(done3, key=lambda f: rank.get(f, 1 << 30)) if layout else list(done3); hotsize = sum(len(cuts[f][0][0]) for f in seq3)
pos = 1 + 6 * len(want); at3 = {}; half = 0; first3 = []
for f in seq3:                                 # the first half
    if 2 * half >= hotsize: break
    half += len(cuts[f][0][0]); first3.append(f)
for f in first3: at3[f, 1] = pos; pos += len(cuts[f][0][1])
if layout: pos = (pos + 2047 + HOT // 4 & ~2047) - HOT // 4     # the search counts from a multiple of 8 KB
for f in seq3: at3[f, 0] = pos; pos += len(cuts[f][0][0])
for f in seq3[len(first3):]: at3[f, 1] = pos; pos += len(cuts[f][0][1])
assert pos * 4 <= HOT_SIZE
if os.environ.get('TRACE'):
    where = {id(done3[f][0]): f for f in done3}
    def back(w):
        f = where.get(id(w[1])); return 2 << 26 if f is None else 2 << 26 | (HOT + (at3[f, 0] + w[2]) * 4) >> 2 & 0x3ffffff
    tw = [back(w) if isinstance(w, tuple) else w for w in tracing]; assert TR + len(tw) * 4 <= TRBUF
    open(out + '/trace.bin', 'wb').write(struct.pack('<%dI' % len(tw), *tw)); json.dump(tr_ids, open(out + '/trace.json', 'w')); print('trace: %d places, %.0f KB' % (len(tr_ids), len(tw) / 256))
hot = [0] * pos; hotmap = {}; moved = {}; ranges = []
def spot(f, q): s_, n = cuts[f][1][q]; return at3[f, s_] + n        # word of hot.bin for position q of the code of f
for f in done3:
    for i, q in done3[f][1].items(): moved[B + i * 4] = HOT + spot(f, q) * 4      # places inside, for jumps of the function itself and switch tables
for f in seq3:
    a, b = frange(f); lab = done3[f][1]
    for s_ in (0, 1):
        p = at3[f, s_]; P_ = cuts[f][0][s_]
        if P_ or not s_: ranges.append((f, HOT + p * 4, HOT + (p + len(P_)) * 4))
        for n, (w, fx) in enumerate(P_):
            if fx:
                t = fx[1]
                if fx[0] == 'q': w |= (HOT + spot(f, t) * 4) >> 2 & 0x3ffffff
                elif fx[0] == 'j':
                    own = a <= (t - B) // 4 < b
                    to = moved[t] if t in moved and (own or t in done3) else t + DELTA; w = (w & 0xfc000000) | to >> 2 & 0x3ffffff
                else:
                    off = spot(f, lab[t]) - (p + n + 1); assert -32768 <= off < 32768, 'branch too far'; w |= off & 0xffff
            hot[p + n] = w
    for q, i in done3[f][2]:
        if q in cuts[f][1]: hotmap[HOT + spot(f, q) * 4] = B + i * 4
ranges.sort(key=lambda r: r[1] != moved[r[0]])                                  # the part with the entry first: hooks.c takes the first one
hot[0] = len(ranges)
for k, (f, s_, e_) in enumerate(ranges): hot[1 + 3 * k:4 + 3 * k] = [f + DELTA, s_, e_]
print({k: v for k, v in st.items() if 'piece' in k})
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
json.dump({'functions': ranges, 'marks': sorted(hotmap.items()), 'blocks': {f: [(B + i * 4, HOT + (at3[f, s_] + q0) * 4, (q1 - q0) * 4) for i, s_, q0, q1 in cuts[f][2]] for f in done3}}, open(out + '/hot.json', 'w'))
mk = [0] * len(hot)
for a_, o_ in hotmap.items(): mk[(a_ - HOT) // 4] = o_
open(out + '/hotmap.bin', 'wb').write(struct.pack('<%dI' % len(mk), *mk))
print('relayout: %d of %d functions, %.0f KB (originally %.0f KB), %d pointers in the data; left out:' % (len(done3), len(want), pos * 4 / 1024, sum(frange(f)[1] - frange(f)[0] for f in done3) * 4 / 1024, nd), dict(why))
