# Run in stage2.py before relayout.py, with its names.  Liveness of registers inside the hot functions, and better code from it:
#   * scratch registers of a replacement are registers nobody reads any more: no saving and restoring
#   * the upper half (HI, TAG) and the upper 64 bits (Q) of a register go to the context only when somebody reads them later;
#     copies of structures (ldl/ldr/sdl/sdr, lq/sq, ld/sd) stay in registers altogether
#   * unaligned halves become lw/sw where the address is known to be a multiple of four
# A set is one number: bit r = low word of r, bit 32+r = its upper half, bit 64+r = its upper 64 bits.
ALLB = (1 << 96) - 1; FIX = sum(1 << r for r in (0, 26, 27, 28, 29)); SREG = [16, 17, 18, 19, 20, 21, 22, 23, 30]; AREG = range(4, 12)
bits = lambda rs, k=0: sum(1 << 32 * k + r for r in rs)
RET = FIX | bits(SREG + [2, 3, 31]) | bits(SREG + [2, 3], 1) | bits(SREG, 2)
CALL = FIX | bits(SREG) | bits(AREG) | bits(SREG, 1) | bits(SREG, 2)
pair_of = {}; second = set()                   # first half of an unaligned access -> the other half
def low(i):
    """(registers read, registers written) of the low words; None: anything"""
    w = W[i]; o, rs, rt, rd, f = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
    if o == 0:
        if f in (12, 13): return None
        if f in (0, 2, 3) or f >= 0x38: return {rt}, {rd}
        if f in (10, 11): return {rs, rt, rd}, set()
        if f == 8: return {rs}, set()
        if f == 9: return {rs}, {rd}
        if f in (16, 18, 0x28): return set(), {rd}
        if f in (17, 19, 0x29): return {rs}, set()
        if f == 15: return set(), set()
        if f in (26, 27) or 0x30 <= f < 0x38: return {rs, rt}, set()
        return {rs, rt}, {rd}
    if o == 1: return {rs}, {31} if rt >> 4 & 1 and rt < 24 else set()
    if o == 2: return set(), set()
    if o == 3: return set(), {31}
    if o in (4, 5, 20, 21): return {rs, rt}, set()
    if o in (6, 7, 22, 23): return {rs}, set()
    if o == 15: return set(), {rt}
    if o < 15 or o in (0x18, 0x19): return {rs}, {rt}
    if o in (0x1a, 0x1b, 0x22, 0x26): return {rs, rt}, {rt} if i in pair_of else set()
    if 0x20 <= o <= 0x27 or o in (0x37, 0x1e): return {rs}, {rt}
    if o in (0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x3f, 0x1f): return {rs, rt}, set()
    if o in (0x2f, 0x33, 0x31, 0x39, 0x36, 0x3e): return {rs}, set()
    if o == 0x10: return (set(), {rt}) if rs == 0 else ({rt}, set())
    if o == 0x11: return (set(), {rt}) if rs in (0, 2) else ({rt}, set()) if rs in (4, 6) else (set(), set())
    if o == 0x12: return (set(), {rt}) if rs in (1, 2) else ({rt}, set()) if rs in (5, 6) else (set(), set())
    if o == 0x1c: return {rs, rt}, {rd}
    return None
def effect(i):
    """(used, killed) sets of instruction i"""
    if i in second: return 0, 0
    z = low(i)
    if z is None: return ALLB, 0
    u, d = z; w = W[i]; o = w >> 26; rt = w >> 16 & 31; kd = slow.get(i)
    if i in pair_of and o < 32: u = {w >> 21 & 31}
    use = bits(u); kill = bits(d) | bits(d, 1)
    if kd in ('gen', 'mem', 'move'):
        inl = kd != 'gen' or can_inline(i)
        use |= bits([r for r in u if not inl or state(i, r) > 1], 1)
        if kd == 'gen' and (o in (0x1f, 0x1c) or o == 0x12 and w >> 21 & 31 == 5 or not inl): use |= bits(u, 2)
        if kd == 'gen' and inl and (o in (0x1e, 0x1c) or o == 0x12 and w >> 21 & 31 == 1): kill |= bits(d, 2)
        if not inl: use |= bits(d, 1) | bits(d, 2)          # the C helper works on the context
    if br[i] == 'b' and widebranch(i): use |= bits(u, 1)
    s = need_sync(i)
    return use & ~1, kill & ~1
entry_ = {}
def entry_live(t):
    """what function t reads of its caller's registers"""
    if t not in entry_:
        entry_[t] = CALL | bits(AREG, 1)
        if t in set_F: a, b = frange_(t); entry_[t] = CALL | bits(x.arg.get(t, ()), 1) | flow(a, b)[0]
    return entry_[t]
def frange_(f): k = bisect.bisect_right(F, f); return (f - B) // 4, (F[k] - B) // 4 if k < len(F) else N
def flow(a, b, deep=False):
    """live sets before the instructions a..b-1"""
    for i in range(a, b):
        if W[i] >> 26 in (0x1a, 0x1b, 0x2c, 0x2d) and i not in second:
            m = first_half(i)
            if m is not None and m < b: pair_of[i] = m; second.add(m)
    ef = [effect(i) for i in range(a, b)]; L = [0] * (b - a + 1); L[b - a] = ALLB
    at = lambda t: L[t - a] if a <= t < b else ALLB
    end = {}                                   # delay slot -> fixed part of what follows it
    for i in range(a, b):
        k = br[i]
        if k in (None, '', False, 'b'): continue
        w = W[i]; t = (w & 0x3ffffff) << 2
        if k == 'jal': end[i + 1] = entry_live(t) if deep else CALL | bits(AREG, 1) | bits(AREG, 2)
        elif k == 'jalr': end[i + 1] = CALL | bits(AREG, 1) | bits([25])
        elif k == 'jr' and w >> 21 & 31 == 31: end[i + 1] = RET | (bits([2, 3], 2) if owner[i] in x.ret else 0)
        elif k == 'j' and a <= (t - B) // 4 < b: end[i + 1] = 0
        else: end[i + 1] = ALLB
    n = 0; change = True
    while change:
        change = False; n += 1
        for i in range(b - 1, a - 1, -1):
            out_ = L[i + 1 - a]; k = br[i]
            if k == 'b':
                w = W[i]; o = w >> 26
                if o in (20, 21, 22, 23) or o == 1 and w >> 17 & 1 or o in (17, 18) and w >> 17 & 1: out_ |= at(i + 2)
            elif i > a and br[i - 1]:
                w = W[i - 1]; out_ |= end.get(i, 0)
                if br[i - 1] == 'b': out_ |= at(i + sx(w))
                elif br[i - 1] == 'j': out_ |= at(((w & 0x3ffffff) * 4 - B) // 4)
            u, kl = ef[i - a]; v = u | out_ & ~kl
            if v != L[i - a]: L[i - a] = v; change = True
    return L
live_in = {}; live_out = {}
def analyse(f):
    a, b = frange_(f); L = flow(a, b, True); at = lambda t: L[t - a] if a <= t < b else ALLB
    for i in range(a, b):
        live_in[i] = L[i - a]
        u, kl = effect(i); v = L[i + 1 - a]    # what is read behind instruction i, on every way
        if br[i] == 'b': v |= at(i + 2)
        if i > a and br[i - 1]:
            w = W[i - 1]; k = br[i - 1]; t = (w & 0x3ffffff) << 2
            if k == 'b': v |= at(i + sx(w))
            elif k == 'jal': v |= entry_live(t)
            elif k == 'jalr': v |= CALL | bits(AREG, 1) | bits([25])
            elif k == 'jr' and w >> 21 & 31 == 31: v |= RET | (bits([2, 3], 2) if owner[i] in x.ret else 0)
            elif k == 'j': v |= at((t - B) // 4)
            else: v = ALLB
        live_out[i] = v
hot_now = False                                # set by relayout.py while it writes hot code
POOL = (1, 25, 24, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2)
def dead_regs(first, last):
    """registers free from the first to the last instruction, without looking at the registers these instructions name"""
    v = live_out[last]
    if br[last] == 'b': v |= live_in[last]
    keep = set()
    if first and br[first - 1]: keep = (low(first - 1) or [set()])[0] | {1, 31}       # the delay slot is executed before the jump
    return [r for r in POOL if not v >> r & 1 and r not in keep]
class NoWay(Exception): pass
def aligned(i, b, off, lo_, hi_):
    """is b + off at instruction i a multiple of four?  Seen from word accesses through b in the same straight piece of code"""
    if b == 29: return off & 3 == 0
    j = i - 1
    while j >= lo_:
        w = W[j]; z = low(j)
        if z and b in z[1]:
            if w >> 26 == 9 and w >> 21 & 31 == 29: return w + off & 3 == 0
            if w >> 26 == 9 and W[j - 1] >> 26 == 15 and j - 1 >= lo_ and W[j - 1] >> 16 & 31 == w >> 21 & 31: return w + off & 3 == 0
            break
        if w >> 26 in (0x23, 0x2b, 0x31, 0x39) and w >> 21 & 31 == b: return w - off & 3 == 0
        j -= 1
    for j in range(i, hi_):
        w = W[j]; z = low(j)
        if w >> 26 in (0x23, 0x2b, 0x31, 0x39) and w >> 21 & 31 == b: return w - off & 3 == 0
        if z is None or b in z[1]: break
    return False
def simple(i):
    """may instruction i stand in a piece written by copy_piece?"""
    kd = slow.get(i); w = W[i]; o = w >> 26; z = low(i)
    if br[i] or z is None or 29 in z[1] or 26 in z[0] or 26 in z[1]: return False
    if kd is None: return True
    if kd == 'mem': return i in pair_of or i in second or o in (0x37, 0x3f) and w >> 16 & 31 != 26
    return kd in ('move', 'sdef', 'mult3', 'madd3') or kd == 'gen' and o in (0x1e, 0x1f)
def copy_piece(seq, lo_, hi_):
    named = {0, 26, 27, 28, 29, 31}
    for i in seq: z = low(i); named |= z[0] | z[1] | uses(W[i])
    dead = [r for r in dead_regs(seq[0], seq[-1]) if r not in named]; spare = [r for r in POOL if r not in named and r not in dead]
    if len(seq) == 1 and seq[0] and br[seq[0] - 1]: spare = [r for r in spare if r not in (low(seq[0] - 1) or [set()])[0] | {1}]
    free = dead + spare[:4]; c = []; val = {}; ctx = [None]; used = set()              # val: (register, word 1..3) -> scratch register
    order = {r: k for k, r in enumerate(free)}
    def alloc():
        if not free: raise NoWay
        free.sort(key=order.get); r = free.pop(0); used.add(r); return r
    def release(r):
        if r and r not in val.values() and r not in free: free.append(r)
    def C():
        if ctx[0] is None: ctx[0] = alloc(); c.append(lw(ctx[0], 0, 26))
        return ctx[0]
    def drop(r, k):
        h = val.pop((r, k), None)
        if h: release(h)
    AT = lambda r, k: HI(r) if k == 1 else Q2(r) if k == 2 else Q3(r)
    def flush(r, k):
        if (r, k) in val:
            c.append(sw(val[r, k], AT(r, k), C()))
            if k == 1: c.append(sw(r, TAG(r), C()))
            drop(r, k)
    def word(i, r, k):
        """register with word k of r, and whether it has to be released"""
        if r == 0: return 0, 0
        if (r, k) in val: return val[r, k], 0
        if k == 1 and state(i, r) == S: h = alloc(); c.append(sra31(h, r)); return h, h
        p = C(); h = alloc()
        if k > 1 or state(i, r) == WD: c.append(lw(h, AT(r, k), p)); return h, h
        c.extend([lw(h, TAG(r), p), R(20, h, r, 2), lw(h, HI(r), p), sra31(h, r)]); return h, h
    def define(i, r, hs):
        """r has got new upper words"""
        for k in (1, 2, 3):
            if k in hs: drop(r, k)
        for k, h in hs.items(): val[r, k] = h
    def address(b, off):
        if b == 29 and off & 15 == 0: return 29, off, 0
        h = alloc(); c.extend([R(9, b, h, off), 0x1f << 26 | h << 16 | 3 << 11 | 4]); return h, 0, h
    for i in seq:
        w = W[i]; o, b, r, off = w >> 26, w >> 21 & 31, w >> 16 & 31, sx(w); kd = slow.get(i); d = low(i)[1] - {0}
        if i in second: pass
        elif kd in (None, 'mult3', 'madd3', 'sdef'):
            c.extend([w & ~0xf800, (w >> 11 & 31) << 11 | 18] if kd == 'mult3' else [w & 0x3ff0000 | 0x1c | w & 1, (w >> 11 & 31) << 11 | 18] if kd == 'madd3' else [native[i]])
            for q in d: drop(q, 1)
            if kd == 'sdef':
                for q in d:
                    if live_out[i] >> 32 + q & 1: h = alloc(); c.extend([sra31(h, q), sw(h, HI(q), C()), sw(q, TAG(q), ctx[0])]); release(h)
        elif kd == 'move':
            s_ = info(w)[2][1]; q = w >> 11 & 31
            if q:
                if live_out[i] >> 32 + q & 1: h, t = word(i, s_, 1)
                else: h = None
                if q != s_: c.append(native_move(q, s_))
                if h is not None:
                    if q != s_: drop(q, 1)
                    if h: val[q, 1] = h
                    else: c.extend([sw(0, HI(q), C()), sw(q, TAG(q), ctx[0])])
                elif q != s_: drop(q, 1)
        elif o in (0x1a, 0x1b, 0x37):
            lo = off - 7 if o == 0x1a else off
            if r:
                al = o == 0x37 or aligned(i, b, lo, lo_, hi_); wide = live_out[i] >> 32 + r & 1
                drop(r, 1); h = alloc() if wide else 0
                if wide: c.extend([lw(h, lo + 4, b)] if al else [lwr(h, lo + 4, b), lwl(h, lo + 7, b)])
                if al: c.append(lw(r, lo, b))
                elif r == b: raise NoWay
                else: c.extend([lwr(r, lo, b), lwl(r, lo + 3, b)])
                if wide: val[r, 1] = h
        elif o in (0x2c, 0x2d, 0x3f):
            lo = off - 7 if o == 0x2c else off; al = o == 0x3f or aligned(i, b, lo, lo_, hi_); h, t = word(i, r, 1)
            c.extend([sw(r, lo, b), sw(h, lo + 4, b)] if al else [swr(r, lo, b), swl(r, lo + 3, b), swr(h, lo + 4, b), swl(h, lo + 7, b)])
            if t: release(t)
        elif o == 0x1e:
            if r == 0: continue
            for k in (1, 2, 3): drop(r, k)
            p, q, t = address(b, off); got = {}
            for k in (1, 2, 3):
                if live_out[i] >> 32 * min(k, 2) + r & 1: h = alloc(); c.append(lw(h, q + 4 * k, p)); got[k] = h
            c.append(lw(r, q, p))
            for k, h in got.items(): val[r, k] = h
            if t: release(t)
        elif o == 0x1f:
            p, q, t = address(b, off); c.append(sw(r, q, p))
            for k in (1, 2, 3):
                h, u = word(i, r, k); c.append(sw(h, q + 4 * k, p))
                if u: release(u)
            if t: release(t)
        for (q, k) in list(val):               # nobody reads it any more
            if not live_out[i] >> 32 * min(k, 2) + q & 1: drop(q, k)
    for q, k in sorted(val): flush(q, k)
    sp_ = [r for r in spare if r in used]
    return [sw(r, SPILL(k), 29) for k, r in enumerate(sp_)] + c + [lw(r, SPILL(k), 29) for k, r in enumerate(sp_)]
old_ops = ops
def ops(seq):
    if not hot_now or not any(i in slow for i in seq): return old_ops(seq)
    c = []; p = 0; end_ = seq[-1] + 1
    while p < len(seq):
        i = seq[p]
        if i not in slow: c.append(native[i]); p += 1; continue
        if not simple(i): 
            q = p + 1
            while q < len(seq) and seq[q] in slow and not simple(seq[q]): q += 1
            c += old_ops(seq[p:q]); p = q; continue
        q = p
        while q < len(seq) and simple(seq[q]) and q - p < 48: q += 1
        ends = [k for k in range(q, p, -1) if seq[k - 1] in slow and not any(m in pair_of and pair_of[m] >= seq[k - 1] + 1 for m in seq[p:k])]
        best = None
        for k in ends:
            try: best = copy_piece(seq[p:k], seq[0], end_), k; break
            except NoWay: st['piece shorter'] += 1
        if best is None: k = p + 1; st['piece old'] += 1; c += old_ops(seq[p:k]); p = k; continue
        st['pieces'] += 1; c += best[0]; p = best[1]
    return c
if os.environ.get('LIVEMASK'):                 # for tests/diff.c: the low words that matter before every original instruction
    mask = [0xffffffff] * N
    for f in F:
        a, b = frange_(f); L = flow(a, b, True)
        for i in range(a, b): mask[i] = L[i - a] & 0xffffffff
    open(out + '/live.bin', 'wb').write(struct.pack('<%dI' % N, *mask))
