"""Which registers carry more than 32 significant bits, across calls? Lattice per register: 1 = sign-extended
32-bit value, 2 = wide (upper half kept in the thread context), 3 = either (checked at run time)."""
import struct, bisect
from collections import Counter, defaultdict
B = 0x100000; TEXT = 4872160; S, WD, M = 1, 2, 3
ARGS = range(4, 12); CALLER = [1, 2, 3] + list(range(4, 16)) + [24, 25, 31]
def sx(v): return (v & 0xffff ^ 0x8000) - 0x8000
def branch(w):
    o = w >> 26; f = w & 63; rt = w >> 16 & 31
    if o == 0 and f in (8, 9): return 'jr' if f == 8 else 'jalr'
    if o == 2: return 'j'
    if o == 3: return 'jal'
    if o in (4,5,6,7,20,21,22,23): return 'b'
    if o == 1 and rt in (0,1,2,3): return 'b'
    if o == 1 and rt in (16,17,18,19): return 'bal'
    if o in (17, 18) and w >> 21 & 31 == 8: return 'b'
SAVED = {16,17,18,19,20,21,22,23,28,30,31}
ALU64 = {0x14,0x16,0x17,0x2c,0x2d,0x2e,0x2f,0x38,0x3a,0x3b,0x3c,0x3e,0x3f}
def info(w):
    """-> (wide register reads, destination, kind) ; kind: 'S' 32-bit result, 'W' wide result, 'copy' of reg, None"""
    o, rs, rt, rd, f = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
    if o == 0:
        if f == 0x2d and (rs == 0 or rt == 0): return (), rd, ('copy', rs or rt)
        if f in ALU64:
            if f == 0x3f: return (rt,), rd, 'S'                          # dsra32 gives a sign-extended word
            if f == 0x3c and w >> 6 & 31 == 0: return (), rd, 'W'         # dsll32 by 0 only needs the low half
            return ((rt,) if f >= 0x38 or f in (0x14,0x16,0x17) else (rs, rt)), rd, 'W'
        if f in (0x24,0x25,0x26,0x27,0x2a,0x2b): return ('logic', rs, rt), rd, 'logic' if f < 0x2a else 'S'
        if f in (10, 11): return ('cmp', rt), rd, ('cmov', rs)
        if f in (8, 9, 12, 13, 15, 17, 19, 0x29) or f in (0x1a, 0x1b): return (), 31 if f == 9 else 0, 'S'
        return (), rd, 'S'
    if o in (0x18, 0x19): return (rs,), rt, 'W'
    if o in (12, 13, 14): return ('logic', rs), rt, 'S' if o == 12 else 'logic'
    if o in (10, 11): return ('cmp', rs), rt, 'S'
    if o in (8, 9, 15) or 0x20 <= o <= 0x26: return (), rt, 'S'
    if o == 0x27: return (), rt, 'W'
    if o in (0x37, 0x1a, 0x1b, 0x1e): return ((rt,) if o in (0x1a, 0x1b) else ()), rt, 'W'
    if o in (0x3f, 0x2c, 0x2d, 0x1f): return (rt,), 0, None
    if o == 0x1c and f in (0, 1): return (), rd, 'S'
    if o == 0x1c: return (rs, rt), rd, 'W'
    if o in (0x10, 0x11) and rs in (0, 2): return (), rt, 'S'
    if o == 0x12 and rs in (1, 2): return (), rt, 'W'
    if o == 0x12 and rs == 5: return (rt,), 0, None
    return (), 0, None
LANES = [sum(1 << (32 * l + r) for l in range(9)) for r in range(32)]
class Width:
    def __init__(s, W, F, ptrs):
        s.W, s.F, s.ptrs = W, F, ptrs
        s.ret = set(); s.arg = defaultdict(set); s.res = {}; s.callers = defaultdict(set)
        s.saves = s.save_slots()
        s.varargs = set()                                                   # functions that store at least 3 argument registers first
        for f in F:
            k = (f - B) // 4
            if sum(w >> 26 == 0x3f and w >> 21 & 31 == 29 and w >> 16 & 31 in ARGS for w in W[k:min(k + 40, (s.end(f) - B) // 4)]) >= 3: s.varargs.add(f)
        for i, w in enumerate(W):
            if w >> 26 in (2, 3): s.callers[(w & 0x3ffffff) << 2].add(s.fn(B + i * 4))
    def fn(s, a): return s.F[bisect.bisect_right(s.F, a) - 1]
    def end(s, f): k = bisect.bisect_right(s.F, f); return s.F[k] if k < len(s.F) else B + TEXT
    def save_slots(s):
        """(function, register, offset) of callee-saved registers stored before the function changes them"""
        out = set(); f = None; k = 0
        for i, w in enumerate(s.W):
            a = B + i * 4
            if k < len(s.F) and s.F[k] <= a:
                while k < len(s.F) and s.F[k] <= a: f = s.F[k]; k += 1
                written = set()
            o, rt = w >> 26, w >> 16 & 31
            if o in (0x3f, 0x1f, 0x2b) and w >> 21 & 31 == 29:
                if rt in SAVED and rt not in written: out.add((f, rt, w & 0xffff))
                continue
            d, kk = info(w)[1:]
            if d and kk and not (o in (0x37, 0x1e, 0x23) and w >> 21 & 31 == 29 and (f, d, w & 0xffff) in out): written.add(d)
        return out
    def is_save(s, i):
        w = s.W[i]; return (s.fn(B + i * 4), w >> 16 & 31, w & 0xffff) in s.saves
    def seeds(s):
        out = set()
        for i, w in enumerate(s.W):
            o = w >> 26
            if o in (0x37, 0x1e) and (w >> 21 & 31 != 29 or not s.is_save(i)) or o in (0x1a, 0x1b, 0x1c, 0x18, 0x19, 0x27, 0x12) or \
               o == 0x3f and w >> 21 & 31 == 29 and w >> 16 & 31 in ARGS or \
               o == 0 and w & 63 in ALU64 and info(w)[2] == 'W': out.add(s.fn(B + i * 4))
        return out
    def run(s):
        todo = s.seeds(); s.seeded = len(todo); n = 0
        while todo:
            f = todo.pop(); n += 1; r, ret, arg = s.func(f); s.res[f] = r
            if ret and f not in s.ret: s.ret.add(f); todo |= s.callers[f]
            if arg - s.arg[f]: s.arg[f] |= arg; todo |= s.callers[f] | {f}
        s.runs = n; return s
    def func(s, f):
        W = s.W; lo = (f - B) // 4; hi = (s.end(f) - B) // 4; IN = {}
        st0 = [S] * 32
        # a caller through a pointer does not refresh the upper half: let the run-time tag decide (3)
        for r in ARGS: st0[r] = (M if f in s.ptrs else WD) if r in s.arg[f] else S
        # low word: registers still holding their entry value; lane k-3 above it: registers holding argument k
        ent0 = 0x00ff0ff0 | 1 << 30 | 1 << 31 | sum(1 << (32 * (k - 3) + k) for k in ARGS)                               # registers still holding the entry value
        work = [(lo, tuple(st0), ent0)]
        for i in range(lo, hi):
            if B + i * 4 in s.ptrs and i != lo: work.append((i, tuple(st0), 0))
        ret = False; arg = set(); at = {}
        def origin(ent, r): return [k for k in ARGS if ent >> (32 * (k - 3) + r) & 1]
        def kill(ent, regs):
            for r in regs: ent &= ~LANES[r]
            return ent
        def step(i, st, ent):
            nonlocal ret
            w = W[i]; rd, d, k = info(w); rd = [x for x in rd if isinstance(x, int)]
            p = at.get(i); cur = tuple(st); at[i] = tuple(a | b for a, b in zip(p, cur)) if p else cur
            sp = w >> 26 in (0x3f, 0x1f) and w >> 21 & 31 == 29
            if w >> 26 == 0x3f and sp and w >> 16 & 31 in ARGS and ent >> (w >> 16 & 31) & 1: arg.add(w >> 16 & 31)   # doubles and varargs go to the stack first
            if info(w)[0] and not sp and w >> 26 in (0,0x18,0x19,0x2c,0x2d,0x3f,0x1c) and info(w)[0][0] not in ('logic','cmp'):
                for r in rd: arg.update(origin(ent, r))
            if d and k:
                if k == 'S': v = S
                elif k == 'W': v = WD
                elif k == 'logic': v = max(st[r] for r in rd) if any(st[r] > 1 for r in rd) else S; v = WD if v > 1 else S
                elif k[0] == 'copy': v = st[k[1]]
                else: v = st[d] | st[k[1]]
                if w >> 26 in (0x37, 0x1e) and w >> 21 & 31 == 29: v = S if s.is_save(i) else WD
                org = origin(ent, k[1]) if k[0] == 'copy' else []
                st[d] = v; ent = kill(ent, [d])
                for q in org: ent |= 1 << (32 * (q - 3) + d)
            if sp:
                r = w >> 16 & 31
                if not ent >> r & 1 or r in ARGS: s.slot[w & 0xffff] = s.slot.get(w & 0xffff, 0) | st[r]
            return ent
        s.slot = {}
        for _ in range(2):                                                  # the second pass sees all stack slots
            IN.clear(); wl = list(work)
            while wl:
                i, st, ent = wl.pop()
                if not lo <= i < hi: continue
                o = IN.get(i)
                if o:
                    n = tuple(a | b for a, b in zip(o[0], st)); e = o[1] & ent
                    if (n, e) == o: continue
                    st, ent = n, e
                IN[i] = (tuple(st), ent); st = list(st)
                while i < hi:
                    w = W[i]; b = branch(w)
                    if not b:
                        ent = step(i, st, ent); i += 1
                        if i in IN: wl.append((i, tuple(st), ent)); break
                        continue
                    at[i] = tuple(x | y for x, y in zip(at.get(i, (0,) * 32), st))
                    pre = tuple(st), ent
                    if i + 1 < hi and not branch(W[i + 1]): ent = step(i + 1, st, ent)
                    if b == 'b':
                        likely = w >> 26 in (20,21,22,23) or w >> 26 == 1 and w >> 16 & 31 in (2, 3) or w >> 26 in (17, 18) and w >> 17 & 1
                        wl.append((i + 1 + sx(w), tuple(st), ent)); wl.append((i + 2,) + (pre if likely else (tuple(st), ent)))
                        break
                    t = (w & 0x3ffffff) << 2 if b in ('j', 'jal') else 0
                    # a printf-like callee stores all argument registers; what a function called through a pointer
                    # leaves untouched in them is not an argument it was given
                    if not (f in s.ptrs and (t in s.varargs or {9, 10, 11} <= s.arg.get(t, set()))):
                        for r in s.arg.get(t, ()): arg.update(origin(ent, r))          # handed on to a function that wants it wide
                    if b == 'j' and f <= t < s.end(f): wl.append(((t - B) // 4, tuple(st), ent)); break
                    if b in ('j', 'jr'):
                        if b == 'j' and t in s.ret or b == 'jr' and w >> 21 & 31 == 31 and st[2] > 1: ret = True
                        break
                    for r in CALLER: st[r] = S
                    ent = kill(ent, CALLER)
                    if t in s.ret: st[2] = WD
                    wl.append((i + 2, tuple(st), ent)); break
        return at, ret, arg
